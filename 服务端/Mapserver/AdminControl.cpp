// RajaGM local admin control channel for MapServer.
// Loopback-only line protocol used by the RajaGM desktop tool:
//   PING
//   WHO
//   KICK\t<base64(utf8 character name)>
//   BROADCAST\t<base64(utf8 message)>
// Replies are one ASCII line: OK\t..., NOT_FOUND\t..., ERR\t...
// The listener thread only queues complete lines. Commands run on the MapServer
// main loop thread via AdminControlProcess(), so existing connection/chat code
// is called from the same thread that normally handles console commands.
//
// M1 GM_DEV shell (loopback only, token gated, audited):
//   [GmDev] Enabled=1
//   [GmDev] TokenFile=D:\DragonRajaGM\gm-client\gm-token.txt
//   [GmDev] AuditDir=D:\DragonRajaGM\audit
//   [GmDev] Operator=local-gm
//   [GmDev] AllowLegacyDebugCmd=0
//   GM\t<64hex token>\t<PING|STATUS|WHO>\n   -> OK\t... / ERR\t<CODE>
// Every GM request is appended to <AuditDir>\gm-server-audit-<map>.jsonl.
// Old unauthenticated debug CMDs are blocked in HandleUserCommand() unless
// AllowLegacyDebugCmd=1 (see GmDevShouldBlockLegacyCmd).
#include "stdafx.h"
#include <ws2tcpip.h>
#include <string>
#include <vector>
#include <wchar.h>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include <map>
#include <set>
#include "LowerLayers\mylog.h"
#include "Npclist.h"
#include "../Library/Shared/GmDevSelfProtocol.h"
#include "../Library/Shared/GmDevMapProtocol.h"
#include "HigherLayers\GmMapEditor.h"
#include "HigherLayers\GmSpawnEditor.h"
#include "HigherLayers\MercenaryManager.h"
#include "HigherLayers\MapInfo.h"
#include "LowerLayers\servertable.h"

extern void BroadCastBBS_Sub(char *msg, int len);
extern int ExistHe(char *name);
extern CHARLIST *CheckServerId(WORD id);
extern t_connection connections[DRAGON_MAX_CONNECTIONS_ + 1];
extern char MapName[MAX_PATH];
extern char GameServerDataPath[FILENAME_MAX];
extern int MapMove(int idUser, const char *pMapName, int nX, int nY);
extern void MovePc(short int cn, int x, int y);

namespace {

struct PendingAdminCommand
{
    SOCKET sock;
    std::string line;
};

std::atomic<bool> g_adminRunning(false);
SOCKET g_adminListen = INVALID_SOCKET;
std::thread g_adminThread;
std::mutex g_adminMutex;
std::deque<PendingAdminCommand> g_adminPending;
int g_adminPort = 0;

const char B64_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64Encode(const std::string &in)
{
    std::string out;
    out.reserve(((in.size() + 2) / 3) * 4);
    unsigned int i = 0;
    while (i + 2 < in.size())
    {
        unsigned int n = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8) | (unsigned char)in[i + 2];
        out += B64_CHARS[(n >> 18) & 63];
        out += B64_CHARS[(n >> 12) & 63];
        out += B64_CHARS[(n >> 6) & 63];
        out += B64_CHARS[n & 63];
        i += 3;
    }
    if (i < in.size())
    {
        unsigned int n = (unsigned char)in[i] << 16;
        int left = (int)in.size() - (int)i;
        if (left == 2) n |= (unsigned char)in[i + 1] << 8;
        out += B64_CHARS[(n >> 18) & 63];
        out += B64_CHARS[(n >> 12) & 63];
        out += left == 2 ? B64_CHARS[(n >> 6) & 63] : '=';
        out += '=';
    }
    return out;
}

int B64Value(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}

bool Base64Decode(const std::string &in, std::string &out)
{
    out.clear();
    if (in.empty() || (in.size() % 4) != 0) return false;
    for (size_t i = 0; i < in.size(); i += 4)
    {
        int a = B64Value(in[i]);
        int b = B64Value(in[i + 1]);
        if (a < 0 || b < 0) return false;
        int c = in[i + 2] == '=' ? -2 : B64Value(in[i + 2]);
        int d = in[i + 3] == '=' ? -2 : B64Value(in[i + 3]);
        if (c == -1 || d == -1 || (c == -2 && d != -2)) return false;
        if ((c == -2 || d == -2) && i + 4 != in.size()) return false;
        out += (char)((a << 2) | (b >> 4));
        if (c != -2) out += (char)(((b & 15) << 4) | (c >> 2));
        if (d != -2) out += (char)(((c & 3) << 6) | d);
    }
    return true;
}

bool Utf8ToWide(const std::string &in, std::wstring &out)
{
    out.clear();
    if (in.size() > 6000) return false;
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in.data(), (int)in.size(), NULL, 0);
    if (n <= 0) return false;
    out.assign(n, L'\0');
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, in.data(), (int)in.size(), &out[0], n) == n;
}

bool WideToGbk(const std::wstring &in, std::string &out)
{
    out.clear();
    int n = WideCharToMultiByte(936, 0, in.data(), (int)in.size(), NULL, 0, NULL, NULL);
    if (n <= 0) return false;
    out.assign(n, '\0');
    return WideCharToMultiByte(936, 0, in.data(), (int)in.size(), &out[0], n, NULL, NULL) == n;
}

std::string GbkToUtf8(const char *src, int length)
{
    std::string out;
    if (!src || length <= 0) return out;
    int n = MultiByteToWideChar(936, 0, src, length, NULL, 0);
    if (n <= 0) return out;
    std::wstring w(n, L'\0');
    if (MultiByteToWideChar(936, 0, src, length, &w[0], n) != n) return out;
    int u = WideCharToMultiByte(CP_UTF8, 0, w.data(), n, NULL, 0, NULL, NULL);
    if (u <= 0) return out;
    out.assign(u, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), n, &out[0], u, NULL, NULL);
    return out;
}

// ---------------------------------------------------------------------------
// M1 GM dev namespace: loopback only, token gated, per-map JSONL audit.
// The token is read from TokenFile on every request (hot rotation) and is
// never written to logs or audit lines.
// ---------------------------------------------------------------------------
bool g_gmEnabled = false;
bool g_gmAllowLegacyDebug = false;
std::string g_gmTokenFile;
std::string g_gmAuditDir = "D:\\DragonRajaGM\\audit";
std::string g_gmAuditPath;
std::string g_gmOperator = "local-gm";
std::string g_gmMapKey = "map";
int g_gmUserPort = 0;
unsigned int g_gmAuditSeq = 0;

// M2.0/M2.1 per-connection GM self state.  Keyed by the MapServer connection
// (cn) that sent the HMAC-signed CMD_GM_DEV_SELF packet; the client never
// chooses a target.  Cleared on session reset/disconnect; stale entries are
// also dropped when the character name at that cn changes.
struct GmDevSelfSession
{
    bool gmMode;
    bool hidden;                  // M2.2 independent gm_hidden (not GHOST/HP)
    std::string charName;
    std::set<unsigned int> nonces;
    // M2.2b: original character identity for native counselor appearance.
    // Saved on first GM_MODE_ON and masked from DB saves while GM mode is ON.
    DWORD savedNameStatus;
    int savedAccessory[4];
    bool hasSavedIdentity;
    GmDevSelfSession() : gmMode(false), hidden(false), savedNameStatus(0), hasSavedIdentity(false)
    {
        savedAccessory[0] = savedAccessory[1] = savedAccessory[2] = savedAccessory[3] = 0;
    }
};
std::map<int, GmDevSelfSession> g_gmSelfSessions;

std::string TrimField(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

bool IsHex64(const std::string &s)
{
    if (s.size() != 64) return false;
    for (size_t i = 0; i < s.size(); ++i)
    {
        char c = s[i];
        bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
        if (!ok) return false;
    }
    return true;
}

char LowerHexChar(char c)
{
    if (c >= 'A' && c <= 'F') return (char)(c - 'A' + 'a');
    return c;
}

bool ConstantTimeEqualsHex(const std::string &a, const std::string &b)
{
    if (a.size() != b.size()) return false;
    unsigned char diff = 0;
    for (size_t i = 0; i < a.size(); ++i)
        diff |= (unsigned char)(LowerHexChar(a[i]) ^ LowerHexChar(b[i]));
    return diff == 0;
}

bool IsValidOpName(const std::string &op)
{
    if (op.empty() || op.size() > 40) return false;
    for (size_t i = 0; i < op.size(); ++i)
    {
        char c = op[i];
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

std::string NormalizeMapKey(const char *mapName)
{
    std::string out;
    if (!mapName) return std::string("map");
    for (const char *p = mapName; *p && out.size() < 40; ++p)
    {
        char c = *p;
        if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) out += (c == '-' ? '_' : c);
        else if (c == '-' || c == ' ') out += '_';
    }
    if (out.empty()) out = "map";
    return out;
}

std::string JsonEscape(const std::string &in, size_t maxLen)
{
    std::string out;
    for (size_t i = 0; i < in.size() && out.size() < maxLen; ++i)
    {
        unsigned char c = (unsigned char)in[i];
        if (c == '"' || c == '\\') { out += '\\'; out += (char)c; }
        else if (c < 0x20 || c == 0x7F) { out += '?'; }
        else out += (char)c;
    }
    return out;
}

std::string FormatLocalTimestamp()
{
    SYSTEMTIME lt;
    GetLocalTime(&lt);
    TIME_ZONE_INFORMATION tzi;
    memset(&tzi, 0, sizeof(tzi));
    DWORD tz = GetTimeZoneInformation(&tzi);
    int bias = (int)tzi.Bias;
    if (tz == TIME_ZONE_ID_DAYLIGHT) bias += (int)tzi.DaylightBias;
    int offMin = -bias;
    char sign = '+';
    if (offMin < 0) { sign = '-'; offMin = -offMin; }
    char ts[64];
    sprintf(ts, "%04d-%02d-%02dT%02d:%02d:%02d.%03d%c%02d:%02d",
        lt.wYear, lt.wMonth, lt.wDay, lt.wHour, lt.wMinute, lt.wSecond, lt.wMilliseconds,
        sign, offMin / 60, offMin % 60);
    return std::string(ts);
}

std::vector<std::string> SplitByTab(const std::string &s)
{
    std::vector<std::string> out;
    size_t start = 0;
    while (true)
    {
        size_t tab = s.find('\t', start);
        if (tab == std::string::npos) { out.push_back(s.substr(start)); break; }
        out.push_back(s.substr(start, tab - start));
        start = tab + 1;
    }
    return out;
}

void BuildGmAuditPath()
{
    g_gmMapKey = NormalizeMapKey(MapName);
    g_gmAuditPath = g_gmAuditDir + "\\gm-server-audit-" + g_gmMapKey + ".jsonl";
}

bool AppendGmAudit(const std::string &op, const std::string &target, const std::string &args,
                   bool ok, const std::string &detail)
{
    if (g_gmAuditPath.empty()) BuildGmAuditPath();
    if (g_gmAuditPath.empty()) return false;
    g_gmAuditSeq++;
    char seqPart[32];
    sprintf(seqPart, "%u", g_gmAuditSeq);
    std::string line = "{\"ts\":\"" + FormatLocalTimestamp() + "\"";
    line += ",\"audit_seq\":" + std::string(seqPart);
    line += ",\"operator\":\"" + JsonEscape(g_gmOperator, 64) + "\"";
    line += ",\"remote\":\"127.0.0.1\"";
    line += ",\"map\":\"" + JsonEscape(std::string(MapName), 64) + "\"";
    line += ",\"mapfile\":\"" + JsonEscape(g_gmMapKey, 64) + "\"";
    char portPart[32];
    sprintf(portPart, "%d", g_adminPort);
    line += ",\"port\":" + std::string(portPart);
    line += ",\"op\":\"" + JsonEscape(op, 48) + "\"";
    line += ",\"target\":\"" + JsonEscape(target, 128) + "\"";
    line += ",\"args\":\"" + JsonEscape(args, 256) + "\"";
    line += ",\"result\":\"";
    line += ok ? "OK" : "ERR";
    line += "\",\"detail\":\"" + JsonEscape(detail, 512) + "\"}\n";

    FILE *fp = fopen(g_gmAuditPath.c_str(), "ab");
    if (!fp) return false;
    size_t n = fwrite(line.data(), 1, line.size(), fp);
    bool written = (n == line.size());
    if (written) fflush(fp);
    fclose(fp);
    return written;
}

std::string GmAuditReply(const std::string &op, const std::string &target, const std::string &args,
                         bool ok, const std::string &detail, const std::string &reply)
{
    if (!AppendGmAudit(op, target, args, ok, detail))
    {
        MyLog(LOG_IMPORTANT, "AdminControl: GM audit write failed (%s) op=%s", g_gmAuditPath.c_str(), op.c_str());
        return "ERR\tAUDIT_FAILED";
    }
    return reply;
}

int CountGmPlayers()
{
    int count = 0;
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (!ch) continue;
        if (ch->Name[0] != '\0') count++;
    }
    return count;
}

bool ReadGmToken(std::string &out, std::string &why)
{
    out.clear();
    why.clear();
    if (g_gmTokenFile.empty()) { why = "token file not configured"; return false; }
    FILE *fp = fopen(g_gmTokenFile.c_str(), "rb");
    if (!fp) { why = "token file unreadable"; return false; }
    char buf[256];
    size_t n = fread(buf, 1, sizeof(buf) - 1, fp);
    fclose(fp);
    buf[n] = '\0';
    std::string s = TrimField(std::string(buf, n));
    if (!IsHex64(s)) { why = "token file invalid"; return false; }
    for (size_t i = 0; i < s.size(); ++i) s[i] = LowerHexChar(s[i]);
    out = s;
    return true;
}

std::string ExecGmLine(const std::string &line)
{
    std::vector<std::string> fields = SplitByTab(line);
    std::string opRaw = (fields.size() >= 3) ? fields[2] : std::string();
    std::string opAudit = (opRaw.empty() || !IsValidOpName(opRaw)) ? std::string("-") : opRaw;
    std::string arg64 = (fields.size() >= 4) ? fields[3] : std::string();
    const std::string target = "-";

    if (!g_gmEnabled)
    {
        MyLog(LOG_IMPORTANT, "AdminControl: GM request refused (GM_DISABLED)");
        return "ERR\tGM_DISABLED";
    }
    if (fields.size() < 3 || fields.size() > 4 || !IsValidOpName(opRaw))
        return GmAuditReply(opAudit, target, arg64, false, "BAD_REQUEST", "ERR\tBAD_REQUEST");
    if (fields[1].empty() || !IsHex64(fields[1]))
        return GmAuditReply(opAudit, target, arg64, false, "AUTH_REQUIRED", "ERR\tAUTH_REQUIRED");

    std::string expected, why;
    if (!ReadGmToken(expected, why))
    {
        MyLog(LOG_IMPORTANT, "AdminControl: GM request '%s' refused: GM_NOT_CONFIGURED (%s)", opAudit.c_str(), why.c_str());
        return GmAuditReply(opAudit, target, arg64, false, std::string("GM_NOT_CONFIGURED ") + why, "ERR\tGM_NOT_CONFIGURED");
    }
    if (!ConstantTimeEqualsHex(expected, fields[1]))
    {
        MyLog(LOG_IMPORTANT, "AdminControl: GM request '%s' refused: AUTH_FAILED", opAudit.c_str());
        return GmAuditReply(opAudit, target, arg64, false, "AUTH_FAILED", "ERR\tAUTH_FAILED");
    }

    std::string arg;
    if (!arg64.empty())
    {
        if (!Base64Decode(arg64, arg) || arg.size() > 1024)
            return GmAuditReply(opAudit, target, arg64, false, "BAD_REQUEST args", "ERR\tBAD_REQUEST");
    }

    if (opRaw == "PING")
    {
        char detail[192];
        sprintf(detail, "PONG map=%s own_port=%d", MapName, g_gmUserPort);
        std::string reply = std::string("OK\tPONG\t") + MapName + "\t" + std::to_string(g_gmUserPort) + "\t" + std::to_string((long long)time(NULL));
        MyLog(LOG_NORMAL, "AdminControl: GM PING ok (map=%s)", MapName);
        return GmAuditReply(opAudit, target, arg64, true, detail, reply);
    }
    if (opRaw == "STATUS")
    {
        int players = CountGmPlayers();
        std::string status;
        status += "map=" + std::string(MapName) + "\n";
        status += "mapfile=" + g_gmMapKey + "\n";
        status += "port=" + std::to_string(g_adminPort) + "\n";
        status += "own_port=" + std::to_string(g_gmUserPort) + "\n";
        status += "players=" + std::to_string(players) + "\n";
        status += "preview=0\n";
        status += "gm_enabled=1\n";
        status += "audit_seq=" + std::to_string(g_gmAuditSeq + 1) + "\n";
        char detail[192];
        sprintf(detail, "STATUS players=%d preview=0", players);
        return GmAuditReply(opAudit, target, arg64, true, detail, "OK\t" + Base64Encode(status));
    }
    if (opRaw == "WHO")
    {
        std::string names;
        int count = 0;
        for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
        {
            CHARLIST *ch = CheckServerId((WORD)i);
            if (!ch) continue;
            int len = 0;
            while (len < 20 && ch->Name[len] != '\0') len++;
            if (len <= 0) continue;
            if (!names.empty()) names += "\n";
            names += GbkToUtf8(ch->Name, len);
            count++;
        }
        char detail[192];
        sprintf(detail, "WHO players=%d", count);
        return GmAuditReply(opAudit, target, arg64, true, detail, "OK\t" + Base64Encode(names));
    }
    if (opRaw == "MERC")
    {
        std::string mr = MercenaryAdminCommand(arg.c_str());
        bool okMerc = (mr.compare(0, 2, "OK") == 0);
        std::string detail = (mr.size() > 180) ? mr.substr(0, 180) : mr;
        return GmAuditReply(opAudit, target, arg64, okMerc, detail, std::string(okMerc ? "OK\t" : "ERR\t") + mr);
    }
    if (opRaw.compare(0, 6, "SPAWN_") == 0 || opRaw.compare(0, 4, "NPC_") == 0 ||
        opRaw.compare(0, 4, "MAP_") == 0 || opRaw.compare(0, 5, "CHAR_") == 0 ||
        opRaw.compare(0, 7, "REVERT_") == 0)
        return GmAuditReply(opAudit, target, arg64, false, "NOT_IMPLEMENTED", "ERR\tNOT_IMPLEMENTED");

    return GmAuditReply(opAudit, target, arg64, false, "UNKNOWN_OP", "ERR\tUNKNOWN_OP");
}

std::string ExecAdminLine(std::string line)
{
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
    // M1 GM namespace: only reachable with GM enabled + token + audit.  Legacy
    // PING/WHO/KICK/BROADCAST below stay unchanged for RajaGM compatibility.
    if (line == "GM" || line.compare(0, 3, "GM\t") == 0)
        return ExecGmLine(line);
    if (line == "PING") return "OK\tPONG";
    if (line == "WHO")
    {
        std::string names;
        for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
        {
            CHARLIST *ch = CheckServerId((WORD)i);
            if (!ch) continue;
            int len = 0;
            while (len < 20 && ch->Name[len] != '\0') len++;
            if (len <= 0) continue;
            if (!names.empty()) names += "\n";
            names += GbkToUtf8(ch->Name, len);
        }
        return "OK\t" + Base64Encode(names);
    }

    size_t tab = line.find('\t');
    std::string cmd = tab == std::string::npos ? line : line.substr(0, tab);
    std::string arg64 = tab == std::string::npos ? "" : line.substr(tab + 1);
    std::string argUtf8;
    if (cmd == "KICK" || cmd == "BROADCAST")
    {
        if (!Base64Decode(arg64, argUtf8)) return "ERR\tinvalid base64";
        std::wstring wide;
        if (!Utf8ToWide(argUtf8, wide)) return "ERR\tinvalid utf8";
        std::string gbk;
        if (!WideToGbk(wide, gbk)) return "ERR\tcannot convert to GBK";
        if (gbk.find('\0') != std::string::npos) return "ERR\tnull byte";
        if (cmd == "KICK")
        {
            if (gbk.empty() || gbk.size() > 19) return "ERR\tinvalid character name length";
            char name[32];
            memset(name, 0, sizeof(name));
            memcpy(name, gbk.data(), gbk.size());
            int who = ExistHe(name);
            CHARLIST *target = CheckServerId((WORD)who);
            if (!target) return "NOT_FOUND";
            closeconnection(connections, who, -33);
            return "OK\tKICKED\t" + gbk;
        }
        if (gbk.size() > 259) return "ERR\tmessage too long for CMD_BBS (max 259 GBK bytes)";
        char message[260];
        memset(message, 0, sizeof(message));
        memcpy(message, gbk.data(), gbk.size());
        BroadCastBBS_Sub(message, (int)gbk.size());
        return "OK\tBROADCASTED\t" + std::to_string((int)gbk.size());
    }
    return "ERR\tunknown command";
}

void SendAllBytes(SOCKET s, const std::string &reply)
{
    size_t sent = 0;
    while (sent < reply.size())
    {
        int n = send(s, reply.data() + sent, (int)(reply.size() - sent), 0);
        if (n <= 0) break;
        sent += (size_t)n;
    }
}

void AdminListenerThread()
{
    while (g_adminRunning.load())
    {
        fd_set readfds;
        FD_ZERO(&readfds);
        FD_SET(g_adminListen, &readfds);
        timeval tv;
        tv.tv_sec = 0;
        tv.tv_usec = 200000;
        int ready = select(0, &readfds, NULL, NULL, &tv);
        if (ready <= 0) continue;

        sockaddr_in peer;
        int peerLen = sizeof(peer);
        SOCKET client = accept(g_adminListen, (sockaddr *)&peer, &peerLen);
        if (client == INVALID_SOCKET) continue;
        if (peer.sin_addr.s_addr != htonl(INADDR_LOOPBACK))
        {
            closesocket(client);
            continue;
        }
        DWORD timeout = 1000;
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
        std::string line;
        char buf[1024];
        while (line.size() < 8192)
        {
            int n = recv(client, buf, sizeof(buf), 0);
            if (n <= 0) break;
            line.append(buf, (size_t)n);
            if (line.find('\n') != std::string::npos) break;
        }
        if (line.empty())
        {
            closesocket(client);
            continue;
        }
        std::lock_guard<std::mutex> guard(g_adminMutex);
        PendingAdminCommand item;
        item.sock = client;
        item.line = line;
        g_adminPending.push_back(item);
    }
}

} // namespace

// ---------------------------------------------------------------------------
// M2.0/M2.1 GM self-operation channel (own game connection, token HMAC).
// Request: CMD_GM_DEV_SELF with gmdev::GmDevSelfRequest.  Ack: CMD_GM_DEV_SELF_ACK
// with gmdev::GmDevSelfAck.  The operation is applied to the character bound
// to cn (the sending connection), never to a client-supplied target name.
// ---------------------------------------------------------------------------
static const char *GmDevSelfOpName(unsigned short op)
{
    switch (op)
    {
    case GMDEV_OP_GM_MODE_ON: return "GM_MODE_ON";
    case GMDEV_OP_GM_MODE_OFF: return "GM_MODE_OFF";
    case GMDEV_OP_GM_MODE_QUERY: return "GM_MODE_QUERY";
    case GMDEV_OP_GM_VISIBILITY_HIDE: return "GM_VISIBILITY_HIDE";
    case GMDEV_OP_GM_VISIBILITY_SHOW: return "GM_VISIBILITY_SHOW";
    case GMDEV_OP_GM_WHO: return "GM_WHO";
    case GMDEV_OP_GM_WHERE: return "GM_WHERE";
    default: return "GM_SELF";
    }
}

static const char *GmDevSelfReasonName(unsigned int reason)
{
    switch (reason)
    {
    case GMDEV_REASON_DEFAULT_ON: return "default-on";
    case GMDEV_REASON_MANUAL: return "manual";
    case GMDEV_REASON_QUERY: return "query";
    default: return "none";
    }
}

static std::string GmDevSelfCharNameUtf8(CHARLIST *ch)
{
    if (!ch) return std::string();
    int len = 0;
    while (len < 20 && ch->Name[len] != '\0') len++;
    if (len <= 0) return std::string();
    return GbkToUtf8(ch->Name, len);
}

static void GmDevSelfSendAck(int cn, const GmDevSelfAck &ack)
{
    t_packet packet;
    memset(&packet, 0, sizeof(packet));
    packet.h.header.type = CMD_GM_DEV_SELF_ACK;
    packet.h.header.size = (unsigned short)sizeof(ack);
    memcpy(packet.u.data, &ack, sizeof(ack));
    QueuePacket_(connections, cn, &packet, 1, (char *)__FILE__, __LINE__);
}

static void GmDevSelfRestoreIdentity(int cn, GmDevSelfSession &st)
{
    if (!st.hasSavedIdentity) return;
    if (cn >= 0 && cn < DRAGON_MAX_CONNECTIONS_ && connections[cn].chrlst.Name[0] != '\0')
    {
        memcpy(&connections[cn].chrlst.name_status, &st.savedNameStatus, sizeof(DWORD));
        for (int i = 0; i < 4; ++i)
            connections[cn].chrlst.accessory[i] = st.savedAccessory[i];
    }
    st.hasSavedIdentity = false;
}

void GmDevSelfResetSession(int cn)
{
    std::map<int, GmDevSelfSession>::iterator it = g_gmSelfSessions.find(cn);
    if (it == g_gmSelfSessions.end()) return;
    GmDevSelfRestoreIdentity(cn, it->second);
    g_gmSelfSessions.erase(it);
}

void GmDevSelfResetAll()
{
    for (std::map<int, GmDevSelfSession>::iterator it = g_gmSelfSessions.begin(); it != g_gmSelfSessions.end(); ++it)
        GmDevSelfRestoreIdentity(it->first, it->second);
    g_gmSelfSessions.clear();
}

// M2.2b save mask: while GM mode is ON, persistence must use the original
// character identity (nation DWORD and accessory slots), never the transient
// counselor/Santa values.  Returns true only when an original was saved.
bool GmDevSelfGetPersistedIdentity(int cn, DWORD *nameStatus, int accessory[4])
{
    std::map<int, GmDevSelfSession>::const_iterator it = g_gmSelfSessions.find(cn);
    if (it == g_gmSelfSessions.end() || !it->second.hasSavedIdentity) return false;
    if (nameStatus) *nameStatus = it->second.savedNameStatus;
    if (accessory) for (int i = 0; i < 4; ++i) accessory[i] = it->second.savedAccessory[i];
    return true;
}

bool GmDevSelfIsGmModeOn(int cn)
{
    std::map<int, GmDevSelfSession>::const_iterator it = g_gmSelfSessions.find(cn);
    return it != g_gmSelfSessions.end() && it->second.gmMode;
}

bool GmDevSelfIsHidden(int cn)
{
    std::map<int, GmDevSelfSession>::const_iterator it = g_gmSelfSessions.find(cn);
    if (it == g_gmSelfSessions.end() || !it->second.gmMode || !it->second.hidden) return false;
    // Never let a dead/stale cn keep the visibility filter active (e.g. raw
    // disconnect before CleanUpConnection has run, or cn reuse).
    CHARLIST *ch = CheckServerId((WORD)cn);
    if (!ch || ch->Name[0] == '\0' || it->second.charName != std::string(ch->Name)) return false;
    return true;
}

// M2.2: area helpers implemented in HigherLayers/Area.cpp; nearby count uses
// the same area table that drives entity visibility (PC entries only).
extern int GmDevAreaSetHidden(int cn, int hidden);
extern int GetConnectionAreaHighWater(int cn);

static int GmDevSelfNearbyCount(int cn)
{
    if (cn < 0 || cn > DRAGON_MAX_CONNECTIONS_) return 0;
    int n = 0;
    const int hi = GetConnectionAreaHighWater(cn);
    for (int i = 0; i < hi; ++i)
    {
        if (connections[cn].area_tbl[i].bAlive == TRUE && connections[cn].area_tbl[i].Type == 1)
            ++n;
    }
    return n;
}

static std::string GmDevSelfSanitizeText(const std::string &s)
{
    std::string out;
    for (size_t i = 0; i < s.size(); ++i)
    {
        unsigned char c = (unsigned char)s[i];
        out += (c == '\t' || c == '\n' || c == '\r' || c < 32) ? ' ' : (char)c;
    }
    return out;
}

static std::string GmDevSelfNameUtf8(CHARLIST *ch)
{
    if (!ch) return std::string();
    int len = 0;
    while (len < 20 && ch->Name[len] != '\0') len++;
    if (len <= 0) return std::string();
    return GmDevSelfSanitizeText(GbkToUtf8(ch->Name, len));
}

// Tab/newline text payload for GM_WHO.  Only the requesting GM (own game
// connection) receives this ACK; it never contains IP/password/token and the
// full list is not copied into the audit log (audit stores only counts).
static std::string GmDevSelfBuildWhoPayload(int cn, CHARLIST *self)
{
    char line[512];
    std::string p;
    int total = 0, shown = 0;
    const int MAX_SHOWN = 12;
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (!ch || ch->Name[0] == '\0') continue;
        total++;
        if (shown >= MAX_SHOWN) continue;
        std::string nm = GmDevSelfNameUtf8(ch);
        snprintf(line, sizeof(line), "player\t%s\t%d\t%d\t%d\t%d\n",
                 nm.c_str(), (int)ch->X, (int)ch->Y, i == cn ? 1 : 0,
                 GmDevSelfIsHidden(i) ? 1 : 0);
        p += line;
        shown++;
    }
    std::string out;
    snprintf(line, sizeof(line), "map\t%s\ncount\t%d\nshown\t%d\nself\t%s\t%d\t%d\t%d\n",
             GmDevSelfSanitizeText(MapName).c_str(), total, shown,
             GmDevSelfNameUtf8(self).c_str(), (int)self->X, (int)self->Y,
             GmDevSelfIsHidden(cn) ? 1 : 0);
    out += line;
    out += p;
    return out;
}

static std::string GmDevSelfBuildWherePayload(int cn, CHARLIST *self, const GmDevSelfSession &st)
{
    char line[512];
    std::string p;
    int total = 0;
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (ch && ch->Name[0] != '\0') total++;
    }
    snprintf(line, sizeof(line),
             "map\t%s\nmapfile\t%s\nself\t%s\nx\t%d\ny\t%d\ngm\t%d\nhidden\t%d\nnearby\t%d\nplayers\t%d\n",
             GmDevSelfSanitizeText(MapName).c_str(), GmDevSelfSanitizeText(g_gmMapKey).c_str(),
             GmDevSelfNameUtf8(self).c_str(), (int)self->X, (int)self->Y,
             st.gmMode ? 1 : 0, st.hidden ? 1 : 0, GmDevSelfNearbyCount(cn), total);
    p = line;
    return p;
}

// M2.2 (visibility), M2.3 (soul) and M2.4 (speed/attributes) attach their
// reversible effects here.  M2.1 only opens/records the character-level mode.
static int GmDevSelfClearNpcAggroTargets(int cn)
{
    // M2.2b: GM ON must not be chosen by monsters.  First drop existing locks
    // held by any NPC on this cn; AI.GetTarget()/NPC_IsWhoNearPC() also enforce
    // the same rule each tick, so OFF needs no stored per-NPC flag to restore.
    int cleared = 0;
    for (int i = 0; i < MAX_NPC_LIST; ++i)
    {
        if (NPCList[i].targetid == cn)
        {
            NPCList[i].targetid = -1;
            ++cleared;
        }
    }
    return cleared;
}

extern void CheckAndSendChangeEquip(CHARLIST *ch, int send);
extern int GmDevAreaRefreshUser(int cn);

// M2.2b: integrate the native counselor bit/appearance with GM mode.
// ON: save original name_status + accessory[0..3], set counselor=1 (preserve
// an existing 1/2), rebuild/broadcast native Santa equipment, refresh visible
// peers' USER_ADD so the native official nameplate appears.
// OFF: restore the exact original identity, broadcast normal equipment and
// refresh peers.  DB save paths mask the saved originals separately.
static void GmDevSelfApplyGmModeHook(int cn, CHARLIST *ch, bool on)
{
    const char *name = (ch && ch->Name[0]) ? ch->Name : "-";
    int cleared = 0;
    int refreshed = 0;
    std::map<int, GmDevSelfSession>::iterator it = g_gmSelfSessions.find(cn);
    if (ch && it != g_gmSelfSessions.end())
    {
        GmDevSelfSession &st = it->second;
        if (on)
        {
            if (!st.hasSavedIdentity)
            {
                memcpy(&st.savedNameStatus, &ch->name_status, sizeof(DWORD));
                for (int i = 0; i < 4; ++i) st.savedAccessory[i] = ch->accessory[i];
                st.hasSavedIdentity = true;
            }
            if (ch->name_status.counselor == 0) ch->name_status.counselor = 1;
            cleared = GmDevSelfClearNpcAggroTargets(cn);
        }
        else if (st.hasSavedIdentity)
        {
            memcpy(&ch->name_status, &st.savedNameStatus, sizeof(DWORD));
            for (int i = 0; i < 4; ++i) ch->accessory[i] = st.savedAccessory[i];
            st.hasSavedIdentity = false;
        }
        // SetShape() now returns 114/1 for an effective GM; send=1 also
        // rebroadcasts CMD_CHANGE_EQUIP to self and nearby players.
        CheckAndSendChangeEquip(ch, 1);
        if (!GmDevSelfIsHidden(cn)) refreshed = GmDevAreaRefreshUser(cn);
    }
    MyLog(LOG_IMPORTANT, "GmDev: GM mode %s (cn=%d char=%s) aggro_targets_cleared=%d identity_restore=%d useradd_refresh=%d [M2.2b]",
          on ? "ON" : "OFF", cn, name, cleared, on ? 0 : 1, refreshed);
}

void GmDevSelfHandlePacket(int cn, const unsigned char *data, int size)
{
    GmDevSelfAck ack;
    gmdev::InitAck(ack, 0, GMDEV_SELF_BAD_REQUEST, 0, 0, 0, "bad request");

    if (!data || size != (int)sizeof(GmDevSelfRequest))
    {
        GmDevSelfSendAck(cn, ack);
        return;
    }
    GmDevSelfRequest req;
    memcpy(&req, data, sizeof(req));
    ack.op = req.op;
    ack.nonce = req.nonce;
    if (req.magic != GMDEV_SELF_REQ_MAGIC || req.version != GMDEV_SELF_VERSION)
    {
        gmdev::InitAck(ack, req.op, GMDEV_SELF_BAD_REQUEST, req.nonce, 0, 0, "bad magic/version");
        GmDevSelfSendAck(cn, ack);
        return;
    }

    const char *opName = GmDevSelfOpName(req.op);
    const char *reason = GmDevSelfReasonName(req.arg);
    char argsBuf[64];
    snprintf(argsBuf, sizeof(argsBuf), "reason=%s", reason);
    std::string args = argsBuf;

    if (!g_gmEnabled)
    {
        gmdev::InitAck(ack, req.op, GMDEV_SELF_DISABLED, req.nonce, 0, 0, "gm disabled");
        GmDevSelfSendAck(cn, ack);
        return;
    }

    std::string token, why;
    if (!ReadGmToken(token, why))
    {
        AppendGmAudit(opName, "-", args, false, std::string("GM_NOT_CONFIGURED ") + why);
        gmdev::InitAck(ack, req.op, GMDEV_SELF_TOKEN_MISSING, req.nonce, 0, g_gmAuditSeq, "gm not configured");
        GmDevSelfSendAck(cn, ack);
        return;
    }
    if (!gmdev::VerifyRequest(req, token.c_str()))
    {
        AppendGmAudit(opName, "-", args, false, "AUTH_FAILED");
        MyLog(LOG_IMPORTANT, "GmDev: self request %s refused: AUTH_FAILED", opName);
        gmdev::InitAck(ack, req.op, GMDEV_SELF_AUTH_FAILED, req.nonce, 0, g_gmAuditSeq, "auth failed");
        GmDevSelfSendAck(cn, ack);
        return;
    }

    const long now = (long)time(NULL);
    const long skew = now - (long)req.ts;
    if (skew < -120 || skew > 120)
    {
        AppendGmAudit(opName, "-", args, false, "STALE");
        gmdev::InitAck(ack, req.op, GMDEV_SELF_STALE, req.nonce, 0, g_gmAuditSeq, "stale timestamp");
        GmDevSelfSendAck(cn, ack);
        return;
    }

    CHARLIST *ch = CheckServerId((WORD)cn);
    std::string charName = GmDevSelfCharNameUtf8(ch);
    if (!ch || charName.empty())
    {
        AppendGmAudit(opName, "-", args, false, "NO_CHAR");
        gmdev::InitAck(ack, req.op, GMDEV_SELF_NO_CHAR, req.nonce, 0, g_gmAuditSeq, "no character on connection");
        GmDevSelfSendAck(cn, ack);
        return;
    }

    GmDevSelfSession &st = g_gmSelfSessions[cn];
    std::string rawName(ch->Name);
    if (st.charName.empty()) st.charName = rawName;
    else if (st.charName != rawName)
    {
        // cn was reused by another character/session: drop old mode + nonces.
        st.gmMode = false;
        st.hidden = false;
        st.charName = rawName;
        st.nonces.clear();
    }

    if (st.nonces.find(req.nonce) != st.nonces.end())
    {
        AppendGmAudit(opName, charName, args, false, "REPLAY");
        gmdev::InitAck(ack, req.op, GMDEV_SELF_REPLAY, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "replay");
        GmDevSelfSendAck(cn, ack);
        return;
    }
    if (st.nonces.size() > 512) st.nonces.clear();
    st.nonces.insert(req.nonce);

    if (req.op == GMDEV_OP_GM_MODE_QUERY)
    {
        char detail[64];
        snprintf(detail, sizeof(detail), "gm_mode=%d hidden=%d", st.gmMode ? 1 : 0, st.hidden ? 1 : 0);
        if (!AppendGmAudit(opName, charName, args, true, detail))
        {
            gmdev::InitAck(ack, req.op, GMDEV_SELF_AUDIT_FAILED, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "audit failed");
            ack.hidden = st.hidden ? 1u : 0u;
            GmDevSelfSendAck(cn, ack);
            return;
        }
        gmdev::InitAck(ack, req.op, GMDEV_SELF_OK, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, detail);
        ack.hidden = st.hidden ? 1u : 0u;
        GmDevSelfSendAck(cn, ack);
        return;
    }

    if (req.op == GMDEV_OP_GM_MODE_ON || req.op == GMDEV_OP_GM_MODE_OFF)
    {
        const bool want = (req.op == GMDEV_OP_GM_MODE_ON);
        const bool wasHidden = st.hidden;
        char detail[96];
        snprintf(detail, sizeof(detail), "gm_mode=%d reason=%s hidden_cleared=%d",
                 want ? 1 : 0, reason, wasHidden ? 1 : 0);
        // Audit first; if the audit append fails the state does not change.
        if (!AppendGmAudit(opName, charName, args, true, detail))
        {
            gmdev::InitAck(ack, req.op, GMDEV_SELF_AUDIT_FAILED, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "audit failed");
            ack.hidden = st.hidden ? 1u : 0u;
            GmDevSelfSendAck(cn, ack);
            return;
        }
        if (wasHidden)
        {
            // M2.2: turning GM mode OFF restores visibility first; turning it
            // ON also clears a stale hidden flag left by a dead/reused session.
            st.hidden = false;
            GmDevAreaSetHidden(cn, 0);
        }
        st.gmMode = want;
        GmDevSelfApplyGmModeHook(cn, ch, want);
        MyLog(LOG_IMPORTANT, "GmDev: %s %s char=%s cn=%d audit_seq=%u", opName, want ? "ok" : "ok", charName.c_str(), cn, g_gmAuditSeq);
        gmdev::InitAck(ack, req.op, GMDEV_SELF_OK, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, detail);
        ack.hidden = st.hidden ? 1u : 0u;
        GmDevSelfSendAck(cn, ack);
        return;
    }

    // ---- M2.2: independent self visibility (gm_hidden) ------------------------
    // Only the character bound to cn can be affected; no target name/id is sent.
    // gm_hidden does not touch Hp/bAlive/viewtype and never uses GHOST paths.
    if (req.op == GMDEV_OP_GM_VISIBILITY_HIDE || req.op == GMDEV_OP_GM_VISIBILITY_SHOW)
    {
        const bool wantHidden = (req.op == GMDEV_OP_GM_VISIBILITY_HIDE);
        if (!st.gmMode)
        {
            AppendGmAudit(opName, charName, args, false, "NOT_IN_GM_MODE");
            gmdev::InitAck(ack, req.op, GMDEV_SELF_NOT_IN_GM_MODE, req.nonce, 0, g_gmAuditSeq, "gm mode is off");
            ack.hidden = 0;
            GmDevSelfSendAck(cn, ack);
            return;
        }
        if (st.hidden == wantHidden)
        {
            char d[64];
            snprintf(d, sizeof(d), "hidden=%d already", st.hidden ? 1 : 0);
            if (!AppendGmAudit(opName, charName, args, true, d))
            {
                gmdev::InitAck(ack, req.op, GMDEV_SELF_AUDIT_FAILED, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "audit failed");
                ack.hidden = st.hidden ? 1u : 0u;
                GmDevSelfSendAck(cn, ack);
                return;
            }
            gmdev::InitAck(ack, req.op, GMDEV_SELF_OK, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, d);
            ack.hidden = st.hidden ? 1u : 0u;
            GmDevSelfSendAck(cn, ack);
            return;
        }
        int nearby = GmDevSelfNearbyCount(cn);
        char detail[80];
        if (wantHidden)
            snprintf(detail, sizeof(detail), "hidden=1 nearby=%d", nearby);
        else
            snprintf(detail, sizeof(detail), "hidden=0 restoring=1 nearby_before=%d", nearby);
        // Audit first: if the audit append fails the visibility state does not change.
        if (!AppendGmAudit(opName, charName, args, true, detail))
        {
            gmdev::InitAck(ack, req.op, GMDEV_SELF_AUDIT_FAILED, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "audit failed");
            ack.hidden = st.hidden ? 1u : 0u;
            GmDevSelfSendAck(cn, ack);
            return;
        }
        st.hidden = wantHidden;
        const int affected = GmDevAreaSetHidden(cn, wantHidden ? 1 : 0);
        if (!wantHidden) nearby = GmDevSelfNearbyCount(cn);
        MyLog(LOG_IMPORTANT, "GmDev: %s char=%s cn=%d hidden=%d nearby=%d area=%d audit_seq=%u",
              opName, charName.c_str(), cn, st.hidden ? 1 : 0, nearby, affected, g_gmAuditSeq);
        gmdev::InitAck(ack, req.op, GMDEV_SELF_OK, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, detail);
        ack.hidden = st.hidden ? 1u : 0u;
        GmDevSelfSendAck(cn, ack);
        return;
    }

    // ---- M2.2: read-only self-channel WHO / WHERE (audited, no secrets) --------
    if (req.op == GMDEV_OP_GM_WHO || req.op == GMDEV_OP_GM_WHERE)
    {
        const bool who = (req.op == GMDEV_OP_GM_WHO);
        std::string payload = who ? GmDevSelfBuildWhoPayload(cn, ch)
                                  : GmDevSelfBuildWherePayload(cn, ch, st);
        if (payload.size() >= GMDEV_SELF_MAX_PAYLOAD) payload.resize(GMDEV_SELF_MAX_PAYLOAD - 1);
        char detail[96];
        int total = 0;
        for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
        {
            CHARLIST *c2 = CheckServerId((WORD)i);
            if (c2 && c2->Name[0] != '\0') total++;
        }
        if (who)
            snprintf(detail, sizeof(detail), "who count=%d shown=%d", total, total > 12 ? 12 : total);
        else
            snprintf(detail, sizeof(detail), "where x=%d y=%d hidden=%d", (int)ch->X, (int)ch->Y, st.hidden ? 1 : 0);
        if (!AppendGmAudit(opName, charName, args, true, detail))
        {
            gmdev::InitAck(ack, req.op, GMDEV_SELF_AUDIT_FAILED, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "audit failed");
            ack.hidden = st.hidden ? 1u : 0u;
            GmDevSelfSendAck(cn, ack);
            return;
        }
        gmdev::InitAck(ack, req.op, GMDEV_SELF_OK, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, detail);
        ack.hidden = st.hidden ? 1u : 0u;
        if (!payload.empty())
            memcpy(ack.payload, payload.data(), payload.size());
        GmDevSelfSendAck(cn, ack);
        return;
    }

    AppendGmAudit(opName, charName, args, false, "UNSUPPORTED_OP");
    gmdev::InitAck(ack, req.op, GMDEV_SELF_UNSUPPORTED, req.nonce, st.gmMode ? 1u : 0u, g_gmAuditSeq, "unsupported op");
    ack.hidden = st.hidden ? 1u : 0u;
    GmDevSelfSendAck(cn, ack);
}

// ---------------------------------------------------------------------------
// M4a GM map editor channel (own game connection, same token/HMAC as self ops,
// GM mode required for every map op).  The handler only touches state on the
// main thread.  Large sync text is pulled in <=2048-byte chunks by seq offset.
// ---------------------------------------------------------------------------
// ---------------------------------------------------------------------------
// GM map teleport (GMDEV_MAP_OP_TELEPORT): payload "<MAPFILE> <x> <y>" in tile
// coordinates.  Server-side validation: map exists, coordinates are inside the
// target .map, the target base tile is walkable, level / move-type gates, and
// the target map server is connected.  Same-map uses the existing MovePc();
// cross-map uses the existing MapMove() -> Agent change-map flow.  Only the
// sending connection's character is moved; the target map overlay is untouched.
// ---------------------------------------------------------------------------
static std::string GmDevTeleUpper(const std::string &s)
{
    std::string out = s;
    for (size_t i = 0; i < out.size(); ++i)
        if (out[i] >= 'a' && out[i] <= 'z') out[i] = (char)(out[i] - 'a' + 'A');
    return out;
}

static bool GmDevTeleReadMapDims(const std::string &mapfile, int &w, int &h, std::string &why)
{
    w = h = 0;
    char path[MAX_PATH * 2];
    snprintf(path, sizeof(path), "%s\\map\\%s.map", GameServerDataPath, mapfile.c_str());
    FILE *fp = fopen(path, "rb");
    if (!fp) { why = "map file unreadable"; return false; }
    unsigned int ver = 0;
    bool ok = false;
    if (fread(&ver, 4, 1, fp) == 1)
    {
        if (ver == 0xffff)
        {
            unsigned short hdr[3] = {0, 0, 0};
            if (fread(hdr, 2, 3, fp) == 3) { w = (int)hdr[1]; h = (int)hdr[2]; ok = true; }
        }
        else
        {
            unsigned short hdr[2] = {0, 0};
            if (fseek(fp, 2, SEEK_SET) == 0 && fread(hdr, 2, 2, fp) == 2) { w = (int)hdr[0]; h = (int)hdr[1]; ok = true; }
        }
    }
    fclose(fp);
    if (!ok) { why = "map header unreadable"; return false; }
    if (w <= 0 || h <= 0 || w > 720 || h > 720) { why = "bad map dimensions"; return false; }
    return true;
}

// Base-map walkability only (attr_dont).  GM overlay attrs are per-map runtime
// state and are not used to reject a destination on another map.
static bool GmDevTeleTileWalkable(const std::string &mapfile, int w, int x, int y, bool &readOk)
{
    readOk = false;
    char path[MAX_PATH * 2];
    snprintf(path, sizeof(path), "%s\\map\\%s.map", GameServerDataPath, mapfile.c_str());
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    unsigned int ver = 0;
    long tileOff = 6;
    bool ok = false;
    if (fread(&ver, 4, 1, fp) == 1)
    {
        if (ver == 0xffff) tileOff = 10;
        unsigned int dw = 0;
        long off = tileOff + ((long)y * (long)w + (long)x) * 8L;
        if (fseek(fp, off, SEEK_SET) == 0 && fread(&dw, 4, 1, fp) == 1)
        {
            readOk = true;
            ok = (((dw >> 26) & 1u) == 0); // attr_dont
        }
    }
    fclose(fp);
    return ok;
}

static bool GmDevTeleMapReachable(int port)
{
    if (port <= 0) return false;
    if (port == g_gmUserPort) return true; // defensive: own map
    if (!g_pServerTable) return false;
    SERVER_DATA *sd = g_pServerTable->GetServerData((WORD)port);
    if (!sd) return false;
    if (sd->dwServerType != SERVER_TYPE_MAP) return false;
    return sd->dwConnectionIndex != 0;
}

// Returns true when accepted (same-map moved or cross-map queued).  On failure
// `code` is an ASCII machine code mapped to Chinese by the GM client.
static bool GmDevTeleportApply(int cn, CHARLIST *ch, const std::string &payload,
                               std::string &code, std::string &args, std::string &detail)
{
    code = "BAD_REQUEST";
    std::vector<std::string> tok;
    {
        size_t i = 0;
        while (i < payload.size())
        {
            while (i < payload.size() && (payload[i] == ' ' || payload[i] == '\t')) ++i;
            if (i >= payload.size()) break;
            size_t j = i;
            while (j < payload.size() && payload[j] != ' ' && payload[j] != '\t') ++j;
            tok.push_back(payload.substr(i, j - i));
            i = j;
        }
    }
    if (tok.size() != 3 || tok[0].empty() || tok[0].size() > 24) return false;
    const std::string map = GmDevTeleUpper(tok[0]);
    for (size_t i = 0; i < map.size(); ++i)
    {
        char c = map[i];
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_'))
        {
            code = "BAD_MAP";
            return false;
        }
    }
    for (int k = 1; k <= 2; ++k)
    {
        const std::string &t = tok[(size_t)k];
        if (t.empty() || t.size() > 5) { code = "BAD_COORD"; return false; }
        for (size_t i = 0; i < t.size(); ++i)
            if (t[i] < '0' || t[i] > '9') { code = "BAD_COORD"; return false; }
    }
    int x = atoi(tok[1].c_str());
    int y = atoi(tok[2].c_str());
    LPMAPINFO mi = GetMapInfoByMapName(map.c_str());
    if (!mi || mi->port <= 0) { code = "BAD_MAP"; return false; }
    std::string why;
    int mw = 0, mh = 0;
    if (!GmDevTeleReadMapDims(map, mw, mh, why))
    {
        MyLog(LOG_IMPORTANT, "GmDev: teleport map data error map=%s why=%s", map.c_str(), why.c_str());
        code = "MAP_DATA";
        return false;
    }
    if (x < 0 || y < 0 || x >= mw || y >= mh) { code = "OUT_OF_RANGE"; return false; }
    bool tileRead = false;
    const bool walkable = GmDevTeleTileWalkable(map, mw, x, y, tileRead);
    if (!tileRead) { code = "MAP_DATA"; return false; }
    if (!walkable) { code = "BLOCKED"; return false; }

    const int fromX = (int)ch->MoveSx;
    const int fromY = (int)ch->MoveSy;
    const std::string fromMap(MapName);
    const std::string toMap(map);
    char buf[256];
    snprintf(buf, sizeof(buf), "from=%s:%d,%d to=%s:%d,%d", fromMap.c_str(), fromX, fromY,
             toMap.c_str(), x, y);
    args = buf;

    if (fromMap == toMap)
    {
        MovePc((short)cn, x, y);
        code = "OK";
        detail = "same_map=1";
        return true;
    }

    // Cross-map: apply the same gates as the native GotoMap() path before we
    // queue MapMove(), so a refusal never leaves the character in CONNECT_CHANGING_MAP.
    if (!ch->IsCounselor() && !ch->IsReporter())
    {
        if (mi->m_MoveType == MMT_FAIL || mi->m_MoveType == MMT_NOT_MOVE) { code = "MAP_NOT_MOVABLE"; return false; }
        const int lv = (int)ch->GetLevel();
        if ((mi->LvMin && lv < mi->LvMin) || (mi->LvMax && lv > mi->LvMax)) { code = "LEVEL_LIMIT"; return false; }
    }
    if (!GmDevTeleMapReachable(mi->port))
    {
        snprintf(buf, sizeof(buf), "from=%s:%d,%d to=%s:%d,%d target_port=%d", fromMap.c_str(), fromX, fromY,
                 toMap.c_str(), x, y, mi->port);
        args = buf;
        code = "MAP_OFFLINE";
        return false;
    }
    if (!MapMove(cn, map.c_str(), x, y)) { code = "FAILED"; return false; }
    snprintf(buf, sizeof(buf), "queued=1 port=%d", mi->port);
    detail = buf;
    code = "OK";
    return true;
}

static const char *GmDevMapOpName(unsigned short op)
{
    switch (op)
    {
    case GMDEV_MAP_OP_SYNC: return "MAP_SYNC";
    case GMDEV_MAP_OP_ATTR: return "MAP_ATTR_PAINT";
    case GMDEV_MAP_OP_TILE: return "MAP_TILE_PAINT";
    case GMDEV_MAP_OP_OBJ: return "MAP_OBJ_EDIT";
    case GMDEV_MAP_OP_WARP: return "MAP_WARP_EDIT";
    case GMDEV_MAP_OP_GROUND: return "MAP_GROUND_PAINT";
    case GMDEV_MAP_OP_SPAWN: return "MAP_SPAWN_EDIT";
    case GMDEV_MAP_OP_SPAWN_SYNC: return "MAP_SPAWN_SYNC";
    case GMDEV_MAP_OP_SPAWN_GLOBAL: return "MAP_SPAWN_GLOBAL";
    case GMDEV_MAP_OP_REVERT: return "MAP_REVERT";
    case GMDEV_MAP_OP_PING: return "MAP_PING";
    case GMDEV_MAP_OP_TELEPORT: return "MAP_TELEPORT";
    default: return "MAP_EDIT";
    }
}

static void GmDevMapSendAck(int cn, const GmDevMapAckHeader &ack, const std::string &body)
{
    if (body.size() > GMDEV_MAP_MAX_DATA) return;
    t_packet packet;
    memset(&packet, 0, sizeof(packet));
    packet.h.header.type = CMD_GM_DEV_MAP_ACK;
    packet.h.header.size = (unsigned short)(sizeof(ack) + body.size());
    memcpy(packet.u.data, &ack, sizeof(ack));
    if (!body.empty()) memcpy(packet.u.data + sizeof(ack), body.data(), body.size());
    QueuePacket_(connections, cn, &packet, 1, (char *)__FILE__, __LINE__);
}

void GmDevMapHandlePacket(int cn, const unsigned char *data, int size)
{
    GmDevMapAckHeader ack;
    gmdevmap::InitAck(ack, 0, GMDEV_MAP_BAD_REQUEST, 0, 0, 0, 0);
    if (!data || size < (int)(sizeof(GmDevMapReqHeader) + GMDEV_MAP_HMAC_SIZE))
    {
        GmDevMapSendAck(cn, ack, "bad request");
        return;
    }
    GmDevMapReqHeader req;
    memcpy(&req, data, sizeof(req));
    ack.op = req.op;
    ack.nonce = req.nonce;
    ack.seq = req.seq;
    if (req.magic != GMDEV_MAP_REQ_MAGIC || req.version != GMDEV_MAP_VERSION || req.dataLen > GMDEV_MAP_MAX_DATA)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_BAD_REQUEST, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "bad magic/version/size");
        return;
    }
    if ((size_t)size != sizeof(req) + (size_t)req.dataLen + GMDEV_MAP_HMAC_SIZE)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_BAD_REQUEST, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "size mismatch");
        return;
    }
    const char *opName = GmDevMapOpName(req.op);
    if (!g_gmEnabled)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_DISABLED, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "gm disabled");
        return;
    }
    std::string token, why;
    if (!ReadGmToken(token, why))
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_TOKEN_MISSING, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "gm not configured");
        return;
    }
    if (!gmdevmap::VerifyPacket(data, (size_t)size, token.c_str()))
    {
        AppendGmAudit(opName, "-", "auth", false, "AUTH_FAILED");
        MyLog(LOG_IMPORTANT, "GmDev: map request %s refused: AUTH_FAILED", opName);
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_AUTH_FAILED, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "auth failed");
        return;
    }
    const long now = (long)time(NULL);
    const long skew = now - (long)req.ts;
    if (skew < -120 || skew > 120)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_STALE, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "stale timestamp");
        return;
    }
    CHARLIST *ch = CheckServerId((WORD)cn);
    std::string charName = GmDevSelfCharNameUtf8(ch);
    if (!ch || charName.empty())
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_NO_CHAR, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "no character on connection");
        return;
    }
    GmDevSelfSession &st = g_gmSelfSessions[cn];
    std::string rawName(ch->Name);
    if (st.charName.empty()) st.charName = rawName;
    else if (st.charName != rawName) { st.gmMode = false; st.hidden = false; st.charName = rawName; st.nonces.clear(); }
    if (st.nonces.find(req.nonce) != st.nonces.end())
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_REPLAY, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "replay");
        return;
    }
    if (st.nonces.size() > 1024) st.nonces.clear();
    st.nonces.insert(req.nonce);
    if (!st.gmMode)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_NOT_GM_MODE, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "gm mode is off");
        return;
    }
    std::string payload;
    if (req.dataLen) payload.assign((const char *)(data + sizeof(req)), (size_t)req.dataLen);
    if (payload.find('\0') != std::string::npos)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_BAD_REQUEST, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "nul in payload");
        return;
    }

    // GM map teleport works even when the map editor overlay is not ready: it
    // only validates the target against the base .map and moves this character.
    if (req.op == GMDEV_MAP_OP_TELEPORT)
    {
        std::string code, args, detail;
        const bool ok = GmDevTeleportApply(cn, ch, payload, code, args, detail);
        const bool auditOk = AppendGmAudit(opName, charName, args.empty() ? "-" : args, ok,
                                           ok ? detail : code);
        if (ok && auditOk)
        {
            gmdevmap::InitAck(ack, req.op, GMDEV_MAP_OK, req.nonce, req.seq, (unsigned)detail.size(), (unsigned)detail.size());
            GmDevMapSendAck(cn, ack, detail);
        }
        else if (ok && !auditOk)
        {
            gmdevmap::InitAck(ack, req.op, GMDEV_MAP_AUDIT_FAILED, req.nonce, req.seq, 12, 12);
            GmDevMapSendAck(cn, ack, "AUDIT_FAILED");
        }
        else
        {
            gmdevmap::InitAck(ack, req.op, GMDEV_MAP_FAILED, req.nonce, req.seq, (unsigned)code.size(), (unsigned)code.size());
            GmDevMapSendAck(cn, ack, code);
        }
        MyLog(LOG_IMPORTANT, "GmDev: teleport ok=%d audit=%d char=%s code=%s args=%s detail=%s",
              ok ? 1 : 0, auditOk ? 1 : 0, charName.c_str(), code.c_str(), args.c_str(), detail.c_str());
        return;
    }

    if (!gmmap::IsReady())
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_FAILED, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "map editor not ready");
        return;
    }

    if (req.op == GMDEV_MAP_OP_SYNC)
    {
        std::string full = gmmap::BuildSyncText();
        const size_t off = (size_t)req.seq;
        if (off > full.size()) { gmdevmap::InitAck(ack, req.op, GMDEV_MAP_BAD_REQUEST, req.nonce, req.seq, (unsigned)full.size(), 0); GmDevMapSendAck(cn, ack, "bad seq"); return; }
        size_t n = full.size() - off;
        if (n > GMDEV_MAP_MAX_DATA) n = GMDEV_MAP_MAX_DATA;
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_OK, req.nonce, req.seq, (unsigned)full.size(), (unsigned)n);
        GmDevMapSendAck(cn, ack, full.substr(off, n));
        return;
    }
    if (req.op == GMDEV_MAP_OP_SPAWN_SYNC)
    {
        if (!gmspawn::IsReady())
        {
            gmdevmap::InitAck(ack, req.op, GMDEV_MAP_FAILED, req.nonce, req.seq, 0, 0);
            GmDevMapSendAck(cn, ack, "spawn editor not ready");
            return;
        }
        std::string full = gmspawn::BuildSyncText();
        const size_t off = (size_t)req.seq;
        if (off > full.size()) { gmdevmap::InitAck(ack, req.op, GMDEV_MAP_BAD_REQUEST, req.nonce, req.seq, (unsigned)full.size(), 0); GmDevMapSendAck(cn, ack, "bad seq"); return; }
        size_t n = full.size() - off;
        if (n > GMDEV_MAP_MAX_DATA) n = GMDEV_MAP_MAX_DATA;
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_OK, req.nonce, req.seq, (unsigned)full.size(), (unsigned)n);
        GmDevMapSendAck(cn, ack, full.substr(off, n));
        return;
    }
    if (req.op == GMDEV_MAP_OP_PING)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_OK, req.nonce, req.seq, 5, 5);
        GmDevMapSendAck(cn, ack, "MAPOK");
        return;
    }
    if (req.op != GMDEV_MAP_OP_ATTR && req.op != GMDEV_MAP_OP_TILE && req.op != GMDEV_MAP_OP_OBJ &&
        req.op != GMDEV_MAP_OP_WARP && req.op != GMDEV_MAP_OP_REVERT && req.op != GMDEV_MAP_OP_GROUND &&
        req.op != GMDEV_MAP_OP_SPAWN && req.op != GMDEV_MAP_OP_SPAWN_GLOBAL)
    {
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_UNSUPPORTED, req.nonce, req.seq, 0, 0);
        GmDevMapSendAck(cn, ack, "unsupported op");
        return;
    }
    std::string msg, args, detail;
    bool ok = false;
    if (req.op == GMDEV_MAP_OP_ATTR) ok = gmmap::ApplyAttr(payload, msg, args, detail);
    else if (req.op == GMDEV_MAP_OP_TILE) ok = gmmap::ApplyTile(payload, msg, args, detail);
    else if (req.op == GMDEV_MAP_OP_OBJ) ok = gmmap::ApplyObject(payload, msg, args, detail);
    else if (req.op == GMDEV_MAP_OP_WARP) ok = gmmap::ApplyWarp(payload, msg, args, detail);
    else if (req.op == GMDEV_MAP_OP_GROUND) ok = gmmap::ApplyGround(payload, msg, args, detail);
    else if (req.op == GMDEV_MAP_OP_SPAWN) ok = gmspawn::ApplyMutation(payload, msg, args, detail);
    else if (req.op == GMDEV_MAP_OP_SPAWN_GLOBAL) ok = gmspawn::ApplyGlobal(payload, msg, args, detail);
    else ok = gmmap::ApplyRevert(payload, msg, args, detail);
    const bool auditOk = AppendGmAudit(opName, charName, args.empty() ? "-" : args, ok, detail.empty() ? msg : detail);
    if (ok && auditOk)
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_OK, req.nonce, req.seq, (unsigned)msg.size(), (unsigned)msg.size());
    else if (ok && !auditOk)
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_AUDIT_FAILED, req.nonce, req.seq, 0, 0);
    else
        gmdevmap::InitAck(ack, req.op, GMDEV_MAP_FAILED, req.nonce, req.seq, 0, 0);
    if (!ok || !auditOk) msg = msg.empty() ? (auditOk ? "map edit failed" : "audit failed") : msg;
    GmDevMapSendAck(cn, ack, msg);
    MyLog(LOG_IMPORTANT, "GmDev: map op %s ok=%d audit=%d char=%s detail=%s", opName, ok ? 1 : 0, auditOk ? 1 : 0, charName.c_str(), detail.c_str());
}

// M1 legacy debug CMD gate.  Called for every packet that arrives through
// HandleUserCommand() (real player connections only; server-to-server packets
// call HandleCommand directly and are not affected).  Default: blocked.
// AllowLegacyDebugCmd=1 in [GmDev] restores the old behaviour for local dev.
bool GmDevShouldBlockLegacyCmd(int type)
{
    if (g_gmAllowLegacyDebug) return false;
    switch (type)
    {
    case CMD_DEBUG_CHANGE_SKILL_EXP:
    case CMD_CHAR_INFO_BASIC:
    case CMD_TOOL_PASSWORD:
    case CMD_USE_GM_TOOL:
    case CMD_BLOCK_ATTACK_START:
    case CMD_BLOCK_ATTACK_END:
    case CMD_BLOCK_MOVE_START:
    case CMD_BLOCK_MOVE_END:
    case CMD_BLOCK_MAGIC_START:
    case CMD_BLOCK_MAGIC_END:
    case CMD_BLOCK_SKILL_START:
    case CMD_BLOCK_SKILL_END:
    case CMD_ABSOLUTE_LOGOUT:
    case CMD_MAKE_GHOST:
    case CMD_GIVE_LIFE:
    case CMD_DIRECT_MAP_MOVE:
    case CMD_ABSOLUTE_MOVE_DUNGEON_KEEPER:
    case CMD_SEND_LOGOUT_CHAR:
    case CMD_OX_ANSER:
    case CMD_OX_SET_TIME:
    case CMD_RESET_VOTE_VALUE:
    case CMD_CHANGE_SCENARIO_TIME:
    case CMD_SERVER_ITEMTABLE_RELOAD:
    case CMD_SERVER_NPC_ACCESS_TABLE_RELOAD:
    case CMD_WAR_LOOP_TIME:
    case CMD_SEARCH_OTHER_CHAR:
    case CMD_SEARCH_OTHER_CHAR_MAP:
    case CMD_FIGHT_MAP_START:
    case CMD_FIGHT_MAP_END:
    case CMD_CREATE_ITEM:
    case CMD_BBS:
        return true;
    default:
        return false;
    }
}

void AdminControlStart(int port)
{
    if (g_adminRunning.load() || port < 1024 || port > 65535) return;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) return;
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { WSACleanup(); return; }
    BOOL reuse = TRUE;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, (const char *)&reuse, sizeof(reuse));
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    addr.sin_port = htons((u_short)port);
    if (::bind(s, (sockaddr *)&addr, sizeof(addr)) != 0 || listen(s, 8) != 0)
    {
        MyLog(LOG_IMPORTANT, "AdminControl: cannot listen on 127.0.0.1:%d (WSA %d)", port, WSAGetLastError());
        closesocket(s);
        WSACleanup();
        return;
    }
    g_adminListen = s;
    g_adminPort = port;
    g_adminRunning.store(true);
    g_adminThread = std::thread(AdminListenerThread);
    MyLog(LOG_NORMAL, "AdminControl: listening on 127.0.0.1:%d", port);
}

void AdminControlStartFromIni()
{
    // GetPrivateProfileInt does not resolve a relative file name against the
    // current directory, so make the MapServer.ini path absolute first.
    char iniPath[MAX_PATH] = {0};
    if (GetFullPathNameA("MapServer.ini", MAX_PATH, iniPath, NULL) == 0) return;
    int userPort = GetPrivateProfileIntA("server_info", "own_server_port_for_user", 0, iniPath);
    g_gmUserPort = userPort;
    int port = GetPrivateProfileIntA("admin", "ControlPort", 0, iniPath);
    if (port == 0 && userPort > 0 && userPort <= 55535) port = userPort + 10000;

    // M1 GM namespace configuration.  Missing [GmDev] section = GM disabled;
    // legacy PING/WHO/KICK/BROADCAST remain available to RajaGM unchanged.
    g_gmEnabled = (GetPrivateProfileIntA("GmDev", "Enabled", 0, iniPath) != 0);
    g_gmAllowLegacyDebug = (GetPrivateProfileIntA("GmDev", "AllowLegacyDebugCmd", 0, iniPath) != 0);
    char cfgBuf[MAX_PATH] = {0};
    GetPrivateProfileStringA("GmDev", "TokenFile", "", cfgBuf, MAX_PATH, iniPath);
    g_gmTokenFile = cfgBuf;
    cfgBuf[0] = '\0';
    GetPrivateProfileStringA("GmDev", "AuditDir", "D:\\DragonRajaGM\\audit", cfgBuf, MAX_PATH, iniPath);
    g_gmAuditDir = cfgBuf[0] ? cfgBuf : "D:\\DragonRajaGM\\audit";
    {
        std::string mercAudit = g_gmAuditDir + "\\merc-audit-" + NormalizeMapKey(MapName) + ".jsonl";
        MercenarySetAuditDir(mercAudit.c_str());
    }
    cfgBuf[0] = '\0';
    GetPrivateProfileStringA("GmDev", "Operator", "local-gm", cfgBuf, MAX_PATH, iniPath);
    g_gmOperator = cfgBuf[0] ? cfgBuf : "local-gm";
    g_gmAuditPath.clear();
    g_gmAuditSeq = 0;
    if (g_gmEnabled)
    {
        CreateDirectoryA(g_gmAuditDir.c_str(), NULL);
        BuildGmAuditPath();
        gmmap::LoadAtStartup(g_gmAuditDir);
        gmspawn::LoadAtStartup(g_gmAuditDir);
        MyLog(LOG_IMPORTANT, "GmDev: GM namespace enabled (map=%s audit=%s legacyDebug=%d)", MapName, g_gmAuditPath.c_str(), g_gmAllowLegacyDebug ? 1 : 0);
    }
    else
    {
        MyLog(LOG_NORMAL, "GmDev: GM namespace disabled; legacy debug CMDs blocked by default");
    }

    if (port > 0) AdminControlStart(port);
}

void AdminControlProcess()
{
    std::deque<PendingAdminCommand> local;
    {
        std::lock_guard<std::mutex> guard(g_adminMutex);
        local.swap(g_adminPending);
    }
    while (!local.empty())
    {
        PendingAdminCommand item = local.front();
        local.pop_front();
        try
        {
            std::string reply = ExecAdminLine(item.line);
            if (item.line.compare(0, 10, "BROADCAST\t") == 0 && reply.compare(0, 2, "OK") == 0)
                MyLog(LOG_NORMAL, "AdminControl: broadcast sent to this map");
            if (item.line.compare(0, 5, "KICK\t") == 0)
                MyLog(LOG_NORMAL, "AdminControl: kick result %s", reply.c_str());
            reply += "\n";
            SendAllBytes(item.sock, reply);
        }
        catch (...)
        {
            SendAllBytes(item.sock, "ERR\texception\n");
        }
        closesocket(item.sock);
    }
}

void AdminControlStop()
{
    if (!g_adminRunning.exchange(false)) return;
    if (g_adminListen != INVALID_SOCKET)
    {
        closesocket(g_adminListen);
        g_adminListen = INVALID_SOCKET;
    }
    if (g_adminThread.joinable()) g_adminThread.join();
    std::deque<PendingAdminCommand> local;
    {
        std::lock_guard<std::mutex> guard(g_adminMutex);
        local.swap(g_adminPending);
    }
    while (!local.empty())
    {
        closesocket(local.front().sock);
        local.pop_front();
    }
    WSACleanup();
}
