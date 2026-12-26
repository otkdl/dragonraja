// GmDevClient.cpp -- GM_DEV_BUILD only: loopback GM command client.
// Wire format (one request per TCP connection, 127.0.0.1 only):
//   GM\t<token>\t<PING|STATUS|WHO>\n
// Reply: OK\t... or ERR\t<CODE>[\t<detail>]
// The token is never written to logs, files or UI.
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "GmDevConfig.h"
#include "GmDevClient.h"

#pragma comment(lib, "Ws2_32.lib")

namespace {

const int GM_IO_TIMEOUT_MS = 900;

bool EnsureWinsock()
{
    static bool started = false;
    static bool ok = false;
    if (!started)
    {
        WSADATA wsa;
        ok = (WSAStartup(MAKEWORD(2, 2), &wsa) == 0);
        started = true;
    }
    return ok;
}

std::string TrimStr(const std::string &s)
{
    size_t a = 0, b = s.size();
    while (a < b && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) a++;
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) b--;
    return s.substr(a, b - a);
}

int Base64Value(char c)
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
        int a = Base64Value(in[i]);
        int b = Base64Value(in[i + 1]);
        if (a < 0 || b < 0) return false;
        int c = in[i + 2] == '=' ? -2 : Base64Value(in[i + 2]);
        int d = in[i + 3] == '=' ? -2 : Base64Value(in[i + 3]);
        if (c == -1 || d == -1 || (c == -2 && d != -2)) return false;
        if ((c == -2 || d == -2) && i + 4 != in.size()) return false;
        out += (char)((a << 2) | (b >> 4));
        if (c != -2) out += (char)(((b & 15) << 4) | (c >> 2));
        if (d != -2) out += (char)(((c & 3) << 6) | d);
    }
    return true;
}

std::vector<std::string> SplitTabs(const std::string &s)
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

bool SendLine(int port, const std::string &line, std::string &reply, std::string &errorCode)
{
    reply.clear();
    errorCode.clear();
    if (!EnsureWinsock()) { errorCode = "WINSOCK"; return false; }
    if (port <= 0 || port > 65535) { errorCode = "BAD_PORT"; return false; }

    SOCKET s = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) { errorCode = "SOCKET"; return false; }

    DWORD timeout = (DWORD)GM_IO_TIMEOUT_MS;
    setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, (const char *)&timeout, sizeof(timeout));
    setsockopt(s, SOL_SOCKET, SO_SNDTIMEO, (const char *)&timeout, sizeof(timeout));

    sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((u_short)port);
    addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(s, (sockaddr *)&addr, sizeof(addr)) != 0)
    {
        errorCode = "UNREACHABLE";
        closesocket(s);
        return false;
    }

    size_t sent = 0;
    while (sent < line.size())
    {
        int n = send(s, line.data() + sent, (int)(line.size() - sent), 0);
        if (n <= 0) { errorCode = "SEND_FAILED"; closesocket(s); return false; }
        sent += (size_t)n;
    }

    std::string data;
    char buf[512];
    while (data.size() < 8192)
    {
        int n = recv(s, buf, sizeof(buf), 0);
        if (n <= 0) break;
        data.append(buf, (size_t)n);
        if (data.find('\n') != std::string::npos) break;
    }
    closesocket(s);

    data = TrimStr(data);
    if (data.empty()) { errorCode = "NO_REPLY"; return false; }
    reply = data;
    return true;
}

// Extracts OK payload fields or ERR code.  Returns true only for OK.
bool ClassifyReply(const std::string &reply, std::vector<std::string> &fields, std::string &errorCode)
{
    fields = SplitTabs(reply);
    if (fields.size() >= 2 && fields[0] == "OK") return true;
    if (fields.size() >= 2 && fields[0] == "ERR")
    {
        errorCode = fields[1];
        return false;
    }
    errorCode = "BAD_REPLY";
    return false;
}

bool GmSend(int port, const std::string &op, std::string &reply, std::string &errorCode)
{
    const GmDevConfig &cfg = GmDevGetConfig();
    if (!cfg.gmEnabled) { errorCode = "GM_DISABLED"; return false; }
    if (!cfg.hasToken) { errorCode = "NO_TOKEN"; return false; }
    std::string line = "GM\t" + cfg.token + "\t" + op + "\n";
    return SendLine(port, line, reply, errorCode);
}

void ParseKeyValues(const std::string &text, std::vector<std::pair<std::string, std::string> > &out)
{
    out.clear();
    size_t pos = 0;
    while (pos <= text.size())
    {
        size_t end = text.find('\n', pos);
        std::string line = (end == std::string::npos) ? text.substr(pos) : text.substr(pos, end - pos);
        pos = (end == std::string::npos) ? text.size() + 1 : end + 1;
        line = TrimStr(line);
        size_t eq = line.find('=');
        if (eq == std::string::npos) continue;
        out.push_back(std::make_pair(TrimStr(line.substr(0, eq)), TrimStr(line.substr(eq + 1))));
    }
}

} // namespace

bool GmDevAdminOp(int port, const std::string &op, std::string &reply, std::string &errorCode)
{
    if (port <= 0) { errorCode = "NO_PORT"; return false; }
    return GmSend(port, op, reply, errorCode);
}

GmPortProbe::GmPortProbe()
    : port(0), reachable(false), pingOk(false), players(0), preview(0),
      ownPort(0), gmEnabled(false), auditSeq(0)
{
}

bool GmDevProbePort(int port, bool wantWho, GmPortProbe &out)
{
    out = GmPortProbe();
    out.port = port;

    std::string reply, err;
    if (!GmSend(port, "PING", reply, err))
    {
        out.errorCode = err;
        out.reachable = (err != "UNREACHABLE");
        return false;
    }
    out.reachable = true;
    std::vector<std::string> fields;
    if (!ClassifyReply(reply, fields, err))
    {
        out.errorCode = err;
        return false;
    }
    out.pingOk = true;
    if (fields.size() >= 3) out.mapName = fields[2];
    if (fields.size() >= 4) out.ownPort = atoi(fields[3].c_str());

    if (GmSend(port, "STATUS", reply, err) && ClassifyReply(reply, fields, err) && fields.size() >= 2)
    {
        std::string statusText;
        if (Base64Decode(fields[1], statusText))
        {
            std::vector<std::pair<std::string, std::string> > kv;
            ParseKeyValues(statusText, kv);
            for (size_t i = 0; i < kv.size(); ++i)
            {
                if (kv[i].first == "map") out.mapName = kv[i].second;
                else if (kv[i].first == "mapfile") out.mapfile = kv[i].second;
                else if (kv[i].first == "players") out.players = atoi(kv[i].second.c_str());
                else if (kv[i].first == "preview") out.preview = atoi(kv[i].second.c_str());
                else if (kv[i].first == "gm_enabled") out.gmEnabled = (atoi(kv[i].second.c_str()) != 0);
                else if (kv[i].first == "audit_seq") out.auditSeq = atoi(kv[i].second.c_str());
            }
        }
    }

    if (wantWho)
    {
        std::string whoReply, whoErr;
        if (GmSend(port, "WHO", whoReply, whoErr) && ClassifyReply(whoReply, fields, whoErr) && fields.size() >= 2)
        {
            std::string names;
            if (Base64Decode(fields[1], names)) out.who = names;
        }
        else
        {
            out.whoError = whoErr;
        }
    }
    return out.pingOk;
}

void GmDevProbeAll(bool wantWho, std::vector<GmPortProbe> &out)
{
    out.clear();
    const GmDevConfig &cfg = GmDevGetConfig();
    if (!cfg.adminHostValid) return;
    for (size_t i = 0; i < cfg.adminPorts.size(); ++i)
    {
        GmPortProbe p;
        GmDevProbePort(cfg.adminPorts[i], wantWho, p);
        out.push_back(p);
    }
}

#endif // GM_DEV_BUILD
