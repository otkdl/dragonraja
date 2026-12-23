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
#include "stdafx.h"
#include <ws2tcpip.h>
#include <string>
#include <wchar.h>
#include <deque>
#include <mutex>
#include <thread>
#include <atomic>
#include "LowerLayers\mylog.h"

extern void BroadCastBBS_Sub(char *msg, int len);
extern int ExistHe(char *name);
extern CHARLIST *CheckServerId(WORD id);
extern t_connection connections[DRAGON_MAX_CONNECTIONS_ + 1];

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

std::string ExecAdminLine(std::string line)
{
    while (!line.empty() && (line.back() == '\r' || line.back() == '\n' || line.back() == ' ')) line.pop_back();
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
    int port = GetPrivateProfileIntA("admin", "ControlPort", 0, iniPath);
    if (port == 0 && userPort > 0 && userPort <= 55535) port = userPort + 10000;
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
