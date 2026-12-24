// GmDevAdminSelfTest.cpp -- M1 isolated self-test for the AdminControl GM
// namespace (no full MapServer / DB / shared service needed).
//
// It compiles the real AdminControl.cpp with tiny stubs for the few MapServer
// symbols it touches (connections, CheckServerId, MyLog, ...), starts the real
// loopback listener, sends raw GM/PING/WHO lines over 127.0.0.1 and checks:
//   * legacy PING/WHO still work (RajaGM compatibility)
//   * GM PING/STATUS/WHO work with a valid token
//   * missing/wrong token, unknown op, bad request, not implemented => ERR
//   * Enabled=0 => GM_DISABLED (legacy PING still OK)
//   * token rotation without restart (old token rejected, new accepted)
//   * audit JSONL: per-map file, append+flush, every GM request, no token leak
//   * audit write failure => ERR AUDIT_FAILED (fail-closed)
//   * GmDevShouldBlockLegacyCmd: default blocks old CMDs, normal CMDs pass,
//     AllowLegacyDebugCmd=1 restores old behaviour
//
// Build (portable x64, from D:\Dragonraja-worktrees\gm-dev-client\服务端):
//   cl /nologo /EHsc /MT /Od /std:c++17 /DNDEBUG /D_CONSOLE /D_MBCS
//      /D_CRT_SECURE_NO_WARNINGS /I Mapserver /I Mapserver\LowerLayers
//      /I Mapserver\HigherLayers tests\GmDevAdminSelfTest.cpp
//      Mapserver\AdminControl.cpp /Fe:...\GmDevAdminSelfTest.exe
#include "stdafx.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>

// ---- MapServer globals / functions stubbed for the AdminControl unit -------
char MapName[MAX_PATH] = "MA-IN";
t_connection connections[DRAGON_MAX_CONNECTIONS_ + 1];

// Minimal ctors/statics needed to link the t_connection array (normally from
// CharInfo.cpp / MagicState.cpp / ResistState.cpp / LottoSystem.cpp).
CCharInfo::CCharInfo() {}
CMagicState::CMagicState() {}
CResistState::CResistState() {}
CLottoSystem *CLottoSystem::m_pClass = NULL;

void MyLog(const int type, char *logmsg, ...)
{
    (void)type;
    va_list ap;
    va_start(ap, logmsg);
    vprintf(logmsg, ap);
    printf("\n");
    va_end(ap);
}
CHARLIST *CheckServerId(WORD id) { (void)id; return NULL; }
int ExistHe(char *name) { (void)name; return -1; }
void BroadCastBBS_Sub(char *msg, int len) { (void)msg; (void)len; }
void closeconnection(t_connection c[], int cn, int errnum, bool bUseDemon)
{
    (void)c; (void)cn; (void)errnum; (void)bUseDemon;
}
// M2 self-request handler references QueuePacket_; M1 AdminControl tests never
// exercise it, so a no-op stub keeps the M1 harness linkable unchanged.
int QueuePacket_(t_connection c[], int cn, t_packet *packet, int type, char *file, int line)
{
    (void)c; (void)cn; (void)packet; (void)type; (void)file; (void)line;
    return 0;
}

// From AdminControl.cpp
extern bool GmDevShouldBlockLegacyCmd(int type);
extern void AdminControlStartFromIni();
extern void AdminControlProcess();
extern void AdminControlStop();

namespace {

const int TEST_PORT = 27991;
int g_failures = 0;
std::string g_workdir;
std::string g_auditFile;
std::string g_tokenFile;

void Check(bool ok, const std::string &what)
{
    if (!ok) { g_failures++; printf("  FAIL: %s\n", what.c_str()); }
    else printf("  ok: %s\n", what.c_str());
}

std::string ReadFileText(const std::string &path)
{
    std::string out;
    FILE *fp = fopen(path.c_str(), "rb");
    if (!fp) return out;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) out.append(buf, n);
    fclose(fp);
    return out;
}

void WriteFileText(const std::string &path, const std::string &text)
{
    FILE *fp = fopen(path.c_str(), "wb");
    if (!fp) { printf("cannot write %s\n", path.c_str()); exit(2); }
    fwrite(text.data(), 1, text.size(), fp);
    fclose(fp);
}

void WriteIni(bool enabled, const std::string &tokenFile, const std::string &auditDir,
              int allowLegacy, const std::string &operatorName)
{
    std::string ini;
    ini += "[server_info]\r\n";
    ini += "own_server_port_for_user=5000\r\n";
    ini += "[admin]\r\n";
    ini += "ControlPort=" + std::to_string(TEST_PORT) + "\r\n";
    ini += "[GmDev]\r\n";
    ini += std::string("Enabled=") + (enabled ? "1" : "0") + "\r\n";
    ini += "TokenFile=" + tokenFile + "\r\n";
    ini += "AuditDir=" + auditDir + "\r\n";
    ini += std::string("AllowLegacyDebugCmd=") + (allowLegacy ? "1" : "0") + "\r\n";
    ini += "Operator=" + operatorName + "\r\n";
    WriteFileText(g_workdir + "\\MapServer.ini", ini);
}

bool SendRaw(int port, const std::string &line, std::string &reply)
{
    reply.clear();
    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) return false;
    DWORD timeout = 1500;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof(timeout));
    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((u_short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    bool connected = false;
    for (int attempt = 0; attempt < 30; ++attempt)
    {
        if (connect(s, (sockaddr *)&addr, sizeof(addr)) == 0) { connected = true; break; }
        Sleep(30);
    }
    if (!connected) { closesocket(s); return false; }
    std::string data = line + "\n";
    send(s, data.data(), (int)data.size(), 0);
    char buf[1024];
    std::string out;
    while (out.size() < 8192)
    {
        int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        out.append(buf, (size_t)n);
        if (out.find('\n') != std::string::npos) break;
    }
    closesocket(s);
    while (!out.empty() && (out[out.size() - 1] == '\r' || out[out.size() - 1] == '\n')) out.erase(out.size() - 1);
    reply = out;
    return !reply.empty();
}

struct PhaseResult
{
    std::vector<std::string> replies;
    bool ok;
    PhaseResult() : ok(true) {}
};

PhaseResult RunPhase(const std::vector<std::string> &commands)
{
    PhaseResult res;
    std::atomic<bool> done(false);
    std::thread client([&]() {
        for (size_t i = 0; i < commands.size(); ++i)
        {
            std::string r;
            if (!SendRaw(TEST_PORT, commands[i], r)) r = "<NO_REPLY>";
            res.replies.push_back(r);
        }
        done.store(true);
    });
    std::chrono::steady_clock::time_point deadline = std::chrono::steady_clock::now() + std::chrono::seconds(18);
    while (!done.load() && std::chrono::steady_clock::now() < deadline)
    {
        AdminControlProcess();
        Sleep(10);
    }
    AdminControlProcess();
    client.join();
    if (!done.load()) { res.ok = false; printf("  FAIL: phase timed out\n"); }
    return res;
}

bool StartsWith(const std::string &s, const std::string &p)
{
    return s.size() >= p.size() && s.compare(0, p.size(), p) == 0;
}
bool Contains(const std::string &s, const std::string &p)
{
    return s.find(p) != std::string::npos;
}

int Base64Val(char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
std::string Base64Dec(const std::string &in)
{
    std::string out;
    for (size_t i = 0; i + 3 < in.size(); i += 4)
    {
        int a = Base64Val(in[i]), b = Base64Val(in[i + 1]);
        int c = in[i + 2] == '=' ? -2 : Base64Val(in[i + 2]);
        int d = in[i + 3] == '=' ? -2 : Base64Val(in[i + 3]);
        if (a < 0 || b < 0) break;
        out += (char)((a << 2) | (b >> 4));
        if (c != -2) out += (char)(((b & 15) << 4) | (c >> 2));
        if (d != -2) out += (char)(((c & 3) << 6) | d);
    }
    return out;
}
std::string Field(const std::string &reply, int idx)
{
    int cur = 0;
    size_t start = 0;
    while (cur < idx)
    {
        size_t tab = reply.find('\t', start);
        if (tab == std::string::npos) return std::string();
        start = tab + 1;
        cur++;
    }
    size_t tab = reply.find('\t', start);
    return (tab == std::string::npos) ? reply.substr(start) : reply.substr(start, tab - start);
}

int CountLines(const std::string &s)
{
    int n = 0;
    for (size_t i = 0; i < s.size(); ++i) if (s[i] == '\n') n++;
    return n;
}

std::string Hex(const std::string &raw)
{
    static const char *h = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < raw.size(); ++i)
    {
        unsigned char c = (unsigned char)raw[i];
        out += h[c >> 4];
        out += h[c & 15];
    }
    return out;
}

void CheckGateDefaults(bool allowLegacy)
{
    // true = blocked
    const int legacy[] = {
        CMD_DEBUG_CHANGE_SKILL_EXP, CMD_CHAR_INFO_BASIC, CMD_TOOL_PASSWORD, CMD_USE_GM_TOOL,
        CMD_BLOCK_ATTACK_START, CMD_BLOCK_ATTACK_END, CMD_BLOCK_MOVE_START, CMD_BLOCK_MOVE_END,
        CMD_BLOCK_MAGIC_START, CMD_BLOCK_MAGIC_END, CMD_BLOCK_SKILL_START, CMD_BLOCK_SKILL_END,
        CMD_ABSOLUTE_LOGOUT, CMD_MAKE_GHOST, CMD_GIVE_LIFE, CMD_DIRECT_MAP_MOVE,
        CMD_ABSOLUTE_MOVE_DUNGEON_KEEPER, CMD_SEND_LOGOUT_CHAR, CMD_OX_ANSER, CMD_OX_SET_TIME,
        CMD_RESET_VOTE_VALUE, CMD_CHANGE_SCENARIO_TIME, CMD_SERVER_ITEMTABLE_RELOAD,
        CMD_SERVER_NPC_ACCESS_TABLE_RELOAD, CMD_WAR_LOOP_TIME, CMD_SEARCH_OTHER_CHAR,
        CMD_SEARCH_OTHER_CHAR_MAP, CMD_FIGHT_MAP_START, CMD_FIGHT_MAP_END,
        CMD_CREATE_ITEM, CMD_BBS
    };
    const char *names[] = {
        "DEBUG_CHANGE_SKILL_EXP", "CHAR_INFO_BASIC", "TOOL_PASSWORD", "USE_GM_TOOL",
        "BLOCK_ATTACK_START", "BLOCK_ATTACK_END", "BLOCK_MOVE_START", "BLOCK_MOVE_END",
        "BLOCK_MAGIC_START", "BLOCK_MAGIC_END", "BLOCK_SKILL_START", "BLOCK_SKILL_END",
        "ABSOLUTE_LOGOUT", "MAKE_GHOST", "GIVE_LIFE", "DIRECT_MAP_MOVE",
        "ABSOLUTE_MOVE_DUNGEON_KEEPER", "SEND_LOGOUT_CHAR", "OX_ANSER", "OX_SET_TIME",
        "RESET_VOTE_VALUE", "CHANGE_SCENARIO_TIME", "SERVER_ITEMTABLE_RELOAD",
        "SERVER_NPC_ACCESS_TABLE_RELOAD", "WAR_LOOP_TIME", "SEARCH_OTHER_CHAR",
        "SEARCH_OTHER_CHAR_MAP", "FIGHT_MAP_START", "FIGHT_MAP_END",
        "CREATE_ITEM", "BBS"
    };
    int count = (int)(sizeof(legacy) / sizeof(legacy[0]));
    bool allOk = true;
    for (int i = 0; i < count; ++i)
    {
        bool blocked = GmDevShouldBlockLegacyCmd(legacy[i]);
        if (blocked != !allowLegacy) { allOk = false; printf("  gate mismatch: %s blocked=%d\n", names[i], blocked ? 1 : 0); }
    }
    printf("  gate legacy list (%d CMDs) allowLegacy=%d => %s\n", count, allowLegacy ? 1 : 0, allOk ? "ok" : "FAIL");
    if (!allOk) g_failures++;
    bool normalOk = true;
    const int normal[] = { CMD_PING, CMD_ALL_READY, CMD_MOVE };
    for (int i = 0; i < 3; ++i) if (GmDevShouldBlockLegacyCmd(normal[i])) normalOk = false;
    Check(normalOk, "normal CMDs (CMD_PING/CMD_ALL_READY/CMD_MOVE) are NOT blocked");
}

} // namespace

int main(int argc, char **argv)
{
    g_workdir = (argc > 1) ? argv[1] : "D:\\DragonRajaBuild\\client-gm-x86\\evidence\\m1-admin-selftest";
    CreateDirectoryA(g_workdir.c_str(), NULL);
    g_tokenFile = g_workdir + "\\token.txt";
    std::string token1 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
    std::string token2 = "fedcba9876543210fedcba9876543210fedcba9876543210fedcba9876543210";
    std::string wrong = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
    WriteFileText(g_tokenFile, token1 + "\r\n");
    std::string auditDir = g_workdir + "\\audit";
    g_auditFile = auditDir + "\\gm-server-audit-ma_in.jsonl";
    DeleteFileA(g_auditFile.c_str());
    if (_chdir(g_workdir.c_str()) != 0) { printf("chdir failed\n"); return 2; }

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    printf("=== Phase 1: Enabled=1, AllowLegacyDebugCmd=0 ===\n");
    WriteIni(true, g_tokenFile, auditDir, 0, "selftest-gm");
    AdminControlStartFromIni();
    Sleep(200);
    {
        std::vector<std::string> cmds;
        cmds.push_back("PING");
        cmds.push_back("WHO");
        cmds.push_back("GM\t" + token1 + "\tPING");
        cmds.push_back("GM\t" + token1 + "\tSTATUS");
        cmds.push_back("GM\t" + token1 + "\tWHO");
        cmds.push_back("GM\t" + wrong + "\tPING");
        cmds.push_back("GM\t\tPING");
        cmds.push_back("GM\t" + token1 + "\tBOGUS");
        cmds.push_back("GM\t" + token1 + "\tSPAWN_PREVIEW");
        cmds.push_back("GM\t" + token1 + "\tPING\textra");
        cmds.push_back("GM\t" + token1);
        cmds.push_back("GM");
        PhaseResult r = RunPhase(cmds);
        const std::vector<std::string> &v = r.replies;
        Check(v.size() == 12, "got 12 replies");
        if (v.size() == 12)
        {
            Check(v[0] == "OK\tPONG", "legacy PING unchanged");
            Check(v[1] == "OK\t", "legacy WHO unchanged");
            Check(StartsWith(v[2], "OK\tPONG\tMA-IN\t5000\t"), "GM PING ok: " + v[2]);
            std::string status = (StartsWith(v[3], "OK\t")) ? Base64Dec(Field(v[3], 1)) : "";
            Check(Contains(status, "map=MA-IN\n") && Contains(status, "mapfile=ma_in\n") &&
                  Contains(status, "port=27991\n") && Contains(status, "players=0\n") &&
                  Contains(status, "preview=0\n") && Contains(status, "gm_enabled=1\n"),
                  "GM STATUS fields ok: " + status);
            Check(v[4] == "OK\t", "GM WHO ok (0 players)");
            Check(v[5] == "ERR\tAUTH_FAILED", "wrong token rejected");
            Check(v[6] == "ERR\tAUTH_REQUIRED", "empty token -> AUTH_REQUIRED");
            Check(v[7] == "ERR\tUNKNOWN_OP", "unknown op rejected");
            Check(v[8] == "ERR\tNOT_IMPLEMENTED", "future op -> NOT_IMPLEMENTED");
            Check(v[9] == "ERR\tBAD_REQUEST", "bad arg -> BAD_REQUEST");
            Check(v[10] == "ERR\tBAD_REQUEST", "missing op -> BAD_REQUEST");
            Check(v[11] == "ERR\tBAD_REQUEST", "bare GM -> BAD_REQUEST");
        }
        CheckGateDefaults(false);
        std::string audit = ReadFileText(g_auditFile);
        printf("  audit lines=%d token_leak=%d\n", CountLines(audit), Contains(audit, token1) ? 1 : 0);
        Check(CountLines(audit) == 10, "10 GM requests audited (legacy PING/WHO not audited)");
        Check(!Contains(audit, token1) && !Contains(audit, wrong), "audit contains no token");
        Check(Contains(audit, "\"op\":\"PING\"") && Contains(audit, "\"result\":\"OK\""), "audit has OK PING");
        Check(Contains(audit, "\"result\":\"ERR\"") && Contains(audit, "AUTH_FAILED"), "audit has ERR AUTH_FAILED");
        Check(Contains(audit, "\"operator\":\"selftest-gm\"") && Contains(audit, "\"remote\":\"127.0.0.1\""), "audit operator/remote");
        Check(Contains(audit, "\"map\":\"MA-IN\"") && Contains(audit, "\"port\":27991"), "audit map/port");
    }
    AdminControlStop();
    printf("=== Phase 2: Enabled=0 ===\n");
    WriteIni(false, g_tokenFile, auditDir, 0, "selftest-gm");
    AdminControlStartFromIni();
    Sleep(200);
    {
        std::vector<std::string> cmds;
        cmds.push_back("PING");
        cmds.push_back("GM\t" + token1 + "\tPING");
        cmds.push_back("WHO");
        PhaseResult r = RunPhase(cmds);
        Check(r.replies.size() == 3 && r.replies[0] == "OK\tPONG", "legacy PING works when GM disabled");
        Check(r.replies.size() == 3 && r.replies[1] == "ERR\tGM_DISABLED", "GM PING -> GM_DISABLED when Enabled=0");
        Check(r.replies.size() == 3 && r.replies[2] == "OK\t", "legacy WHO works when GM disabled");
        Check(CountLines(ReadFileText(g_auditFile)) == 10, "no audit lines added while GM disabled");
        CheckGateDefaults(false);
    }
    AdminControlStop();
    printf("=== Phase 3: Enabled=1, AllowLegacyDebugCmd=1 ===\n");
    WriteIni(true, g_tokenFile, auditDir, 1, "selftest-gm");
    AdminControlStartFromIni();
    Sleep(200);
    {
        std::vector<std::string> cmds;
        cmds.push_back("GM\t" + token1 + "\tPING");
        PhaseResult r = RunPhase(cmds);
        Check(r.replies.size() == 1 && StartsWith(r.replies[0], "OK\tPONG\t"), "GM PING ok with legacy allow=1");
        CheckGateDefaults(true);
        Check(CountLines(ReadFileText(g_auditFile)) == 11, "audit grows to 11");
    }
    AdminControlStop();
    printf("=== Phase 4: token rotation without restart ===\n");
    WriteFileText(g_tokenFile, token2 + "\r\n");
    WriteIni(true, g_tokenFile, auditDir, 0, "selftest-gm");
    AdminControlStartFromIni();
    Sleep(200);
    {
        std::vector<std::string> cmds;
        cmds.push_back("GM\t" + token1 + "\tPING");
        cmds.push_back("GM\t" + token2 + "\tPING");
        PhaseResult r = RunPhase(cmds);
        Check(r.replies.size() == 2 && r.replies[0] == "ERR\tAUTH_FAILED", "old token rejected after rotation");
        Check(r.replies.size() == 2 && StartsWith(r.replies[1], "OK\tPONG\t"), "new token accepted without MapServer restart");
        Check(CountLines(ReadFileText(g_auditFile)) == 13, "audit grows to 13");
    }
    AdminControlStop();
    printf("=== Phase 5: audit failure => fail-closed ===\n");
    std::string blockedDir = g_workdir + "\\audit-is-a-file";
    WriteFileText(blockedDir, "not a directory");
    WriteIni(true, g_tokenFile, blockedDir, 0, "selftest-gm");
    AdminControlStartFromIni();
    Sleep(200);
    {
        std::vector<std::string> cmds;
        cmds.push_back("PING");
        cmds.push_back("GM\t" + token2 + "\tPING");
        cmds.push_back("GM\t" + wrong + "\tPING");
        PhaseResult r = RunPhase(cmds);
        Check(r.replies.size() == 3 && r.replies[0] == "OK\tPONG", "legacy PING unaffected by audit failure");
        Check(r.replies.size() == 3 && r.replies[1] == "ERR\tAUDIT_FAILED", "valid GM PING -> AUDIT_FAILED when audit unwritable");
        Check(r.replies.size() == 3 && r.replies[2] == "ERR\tAUDIT_FAILED", "wrong token also fail-closed on audit failure");
        Check(CountLines(ReadFileText(g_auditFile)) == 13, "audit file untouched in fail-closed phase");
    }
    AdminControlStop();
    DeleteFileA(blockedDir.c_str());
    WSACleanup();

    printf("\n=== RESULT: %s (failures=%d) ===\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
