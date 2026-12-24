// GmDevSelfProtocolTest.cpp -- M2.0/M2.1 isolated self-test for the GM
// self-operation protocol (token HMAC on own game connection) and the minimal
// server GM_MODE state/ack/audit path.  Compiles real AdminControl.cpp with
// tiny MapServer stubs; no full MapServer / DB / network needed.
//
// Build (portable x64, from D:\Dragonraja-worktrees\gm-dev-client\服务端):
//   cl /nologo /EHsc /MT /Od /std:c++14 /DNDEBUG /D_CONSOLE /D_MBCS
//      /D_CRT_SECURE_NO_WARNINGS /I Mapserver /I Mapserver\LowerLayers
//      /I Mapserver\HigherLayers tests\GmDevSelfProtocolTest.cpp
//      Mapserver\AdminControl.cpp ws2_32.lib user32.lib advapi32.lib
#include "stdafx.h"
#include <winsock2.h>
#include <ws2tcpip.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <string>
#include <vector>
#include <thread>
#include <atomic>
#include <chrono>

#include "../Library/Shared/GmDevSelfProtocol.h"

// ---- MapServer globals / functions stubbed for the AdminControl unit -------
char MapName[MAX_PATH] = "MA-IN";
t_connection connections[DRAGON_MAX_CONNECTIONS_ + 1];
int DRAGON_MAX_CONNECTIONS = DRAGON_MAX_CONNECTIONS_;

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
CHARLIST *CheckServerId(WORD id)
{
    if (id < DRAGON_CONNECTIONS_START || id >= DRAGON_MAX_CONNECTIONS) return NULL;
    if (connections[id].chrlst.Name[0] == '\0') return NULL;
    return &connections[id].chrlst;
}
int ExistHe(char *name) { (void)name; return -1; }
void BroadCastBBS_Sub(char *msg, int len) { (void)msg; (void)len; }
void closeconnection(t_connection c[], int cn, int errnum, bool bUseDemon)
{
    (void)c; (void)cn; (void)errnum; (void)bUseDemon;
}

// Capture the self-ack packet queued by the server handler.
t_packet g_ackPacket;
int g_ackCount = 0;
int g_ackCn = -1;
int g_ackType = 0;
int QueuePacket_(t_connection c[], int cn, t_packet *packet, int type, char *file, int line)
{
    (void)c; (void)file; (void)line;
    if (packet && type == 1)
    {
        memcpy(&g_ackPacket, packet, sizeof(t_packet));
        g_ackCount++;
        g_ackCn = cn;
        g_ackType = packet->h.header.type;
    }
    return 1;
}

// From AdminControl.cpp
extern bool GmDevShouldBlockLegacyCmd(int type);
extern void AdminControlStartFromIni();
extern void AdminControlStop();
extern void GmDevSelfHandlePacket(int cn, const unsigned char *data, int size);
extern void GmDevSelfResetSession(int cn);
extern bool GmDevSelfIsGmModeOn(int cn);
extern bool GmDevSelfIsHidden(int cn);

// M2.2 Area.cpp helpers stubbed for the AdminControl unit (record last calls).
int g_areaHiddenCalls = 0;
int g_areaHiddenLastCn = -1;
int g_areaHiddenLast = -1;
int GmDevAreaSetHidden(int cn, int hidden)
{
    g_areaHiddenCalls++;
    g_areaHiddenLastCn = cn;
    g_areaHiddenLast = hidden;
    return 1;
}
int GetConnectionAreaHighWater(int cn) { (void)cn; return 0; }

namespace {

const int TEST_PORT = 27993;
int g_failures = 0;
std::string g_workdir;
std::string g_auditFile;
std::string g_tokenFile;
const std::string TOKEN1 = "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef";
const int TEST_CN = DRAGON_CONNECTIONS_START + 1;
const int TEST_CN2 = DRAGON_CONNECTIONS_START + 2;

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
void WriteIni(bool enabled, const std::string &tokenFile, const std::string &auditDir)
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
    ini += "AllowLegacyDebugCmd=0\r\n";
    ini += "Operator=selftest-gm\r\n";
    WriteFileText(g_workdir + "\\MapServer.ini", ini);
}
int CountLines(const std::string &s)
{
    int n = 0;
    for (size_t i = 0; i < s.size(); ++i) if (s[i] == '\n') n++;
    return n;
}
bool Contains(const std::string &s, const std::string &p)
{
    return s.find(p) != std::string::npos;
}
void StartServer(bool enabled, const std::string &tokenFile, const std::string &auditDir)
{
    AdminControlStop();
    WriteIni(enabled, tokenFile, auditDir);
    AdminControlStartFromIni();
    Sleep(200);
}

GmDevSelfAck LastAck()
{
    GmDevSelfAck a;
    memset(&a, 0, sizeof(a));
    if (g_ackType == CMD_GM_DEV_SELF_ACK && g_ackPacket.h.header.size == sizeof(a))
        memcpy(&a, g_ackPacket.u.data, sizeof(a));
    return a;
}

GmDevSelfAck SendReq(int cn, unsigned short op, unsigned int arg, unsigned int nonce,
                            unsigned int ts, const std::string &token, bool tamperHmac)
{
    GmDevSelfRequest req;
    gmdev::InitRequest(req, op, arg, nonce, ts, token.c_str());
    if (tamperHmac) req.hmac[0] ^= 0x5A;
    g_ackCount = 0;
    g_ackCn = -1;
    g_ackType = 0;
    memset(&g_ackPacket, 0, sizeof(g_ackPacket));
    GmDevSelfHandlePacket(cn, (const unsigned char *)&req, (int)sizeof(req));
    return LastAck();
}

std::string HexBytes(const unsigned char *p, size_t n)
{
    static const char *h = "0123456789abcdef";
    std::string out;
    for (size_t i = 0; i < n; ++i) { out += h[p[i] >> 4]; out += h[p[i] & 15]; }
    return out;
}

} // namespace

int main(int argc, char **argv)
{
    g_workdir = (argc > 1) ? argv[1] : "D:\\DragonRajaBuild\\client-gm-x86\\evidence\\m2-self-selftest";
    CreateDirectoryA(g_workdir.c_str(), NULL);
    g_tokenFile = g_workdir + "\\token.txt";
    std::string auditDir = g_workdir + "\\audit";
    CreateDirectoryA(auditDir.c_str(), NULL);
    g_auditFile = auditDir + "\\gm-server-audit-ma_in.jsonl";
    DeleteFileA(g_auditFile.c_str());
    WriteFileText(g_tokenFile, TOKEN1 + "\r\n");
    if (_chdir(g_workdir.c_str()) != 0) { printf("chdir failed\n"); return 2; }

    WSADATA wsa;
    WSAStartup(MAKEWORD(2, 2), &wsa);

    memset(&connections, 0, sizeof(connections));
    strcpy(connections[TEST_CN].chrlst.Name, "GMTest");
    connections[TEST_CN].state = CONNECT_LOGIN;
    connections[TEST_CN].dwAgentConnectionIndex = 1;
    connections[TEST_CN2].state = CONNECT_LOGIN;
    connections[TEST_CN2].dwAgentConnectionIndex = 2; // no Name => NO_CHAR

    printf("=== Phase A: M2.0 crypto known vectors ===\n");
    {
        unsigned char d[32];
        gmdev::Sha256Sum("abc", 3, d);
        Check(HexBytes(d, 32) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256('abc') vector");
        gmdev::HmacSha256("key", 3, "The quick brown fox jumps over the lazy dog", 43, d);
        Check(HexBytes(d, 32) == "f7bc83f430538424b13298e6aa6fb143ef4d59a14946175997479dbc2d1a3cd8", "HMAC-SHA256 RFC4231 case 2");
        GmDevSelfRequest r;
        gmdev::InitRequest(r, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON, 77, (unsigned int)time(NULL), TOKEN1.c_str());
        Check(gmdev::VerifyRequest(r, TOKEN1.c_str()), "signed request verifies");
        r.arg ^= 1;
        Check(!gmdev::VerifyRequest(r, TOKEN1.c_str()), "tampered arg fails HMAC");
        Check(sizeof(GmDevSelfRequest) == 52 && sizeof(GmDevSelfAck) == 1120, "wire struct sizes packed");
        Check(sizeof(GmDevSelfRequest) <= MAX_PACKET_SIZE && sizeof(GmDevSelfAck) <= MAX_PACKET_SIZE, "wire structs fit t_packet");
    }

    printf("=== Phase B: Enabled=1, GM_MODE_ON/OFF (default-on reason), replay/auth/stale ===\n");
    StartServer(true, g_tokenFile, auditDir);
    const unsigned int now = (unsigned int)time(NULL);
    {
        GmDevSelfAck a = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON, 1001, now, TOKEN1, false);
        Check(g_ackCount == 1 && g_ackCn == TEST_CN && g_ackType == CMD_GM_DEV_SELF_ACK, "ack queued on CMD_GM_DEV_SELF_ACK to sender cn");
        Check(a.magic == GMDEV_SELF_ACK_MAGIC && a.version == 1 && a.op == GMDEV_OP_GM_MODE_ON && a.result == GMDEV_SELF_OK, "GM_MODE_ON ack OK");
        Check(a.nonce == 1001 && a.gmMode == 1 && a.auditSeq > 0, "ack echoes nonce/gmMode/auditSeq");
        Check(Contains(a.detail, "reason=default-on"), std::string("ack detail default-on: ") + a.detail);
        Check(GmDevSelfIsGmModeOn(TEST_CN), "server state gmMode=on for cn");
        std::string audit = ReadFileText(g_auditFile);
        Check(CountLines(audit) == 1, "one audited self request");
        Check(Contains(audit, "\"op\":\"GM_MODE_ON\"") && Contains(audit, "\"target\":\"GMTest\"") &&
              Contains(audit, "reason=default-on") && Contains(audit, "\"detail\":\"gm_mode=1 reason=default-on hidden_cleared=0\""),
              "audit GM_MODE_ON target/reason/detail");
        Check(!Contains(audit, TOKEN1), "audit has no token");
        Check(GmDevShouldBlockLegacyCmd(CMD_USE_GM_TOOL), "legacy CMD gate still default-closed");

        // Replay same nonce -> rejected, state unchanged.
        GmDevSelfRequest req;
        gmdev::InitRequest(req, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON, 1001, now, TOKEN1.c_str());
        g_ackCount = 0; GmDevSelfHandlePacket(TEST_CN, (const unsigned char *)&req, (int)sizeof(req));
        GmDevSelfAck rep = LastAck();
        Check(rep.result == GMDEV_SELF_REPLAY && rep.gmMode == 1 && GmDevSelfIsGmModeOn(TEST_CN), "replayed nonce rejected, state unchanged");
        Check(Contains(ReadFileText(g_auditFile), "\"detail\":\"REPLAY\""), "replay audited");

        // Tampered HMAC -> AUTH_FAILED, state unchanged; needs a fresh nonce.
        GmDevSelfAck au = SendReq(TEST_CN, GMDEV_OP_GM_MODE_OFF, GMDEV_REASON_MANUAL, 1002, (unsigned int)time(NULL), TOKEN1, true);
        Check(au.result == GMDEV_SELF_AUTH_FAILED && GmDevSelfIsGmModeOn(TEST_CN), "bad HMAC -> AUTH_FAILED, state unchanged");
        Check(Contains(ReadFileText(g_auditFile), "\"detail\":\"AUTH_FAILED\""), "auth failure audited (no token)");

        // Stale timestamp -> STALE, state unchanged.
        GmDevSelfAck st = SendReq(TEST_CN, GMDEV_OP_GM_MODE_OFF, GMDEV_REASON_MANUAL, 1003, now - 3600, TOKEN1, false);
        Check(st.result == GMDEV_SELF_STALE && GmDevSelfIsGmModeOn(TEST_CN), "stale timestamp rejected, state unchanged");
        Check(Contains(ReadFileText(g_auditFile), "\"detail\":\"STALE\""), "stale request audited");

        // No character bound to cn -> NO_CHAR.
        GmDevSelfAck nc = SendReq(TEST_CN2, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_MANUAL, 1004, (unsigned int)time(NULL), TOKEN1, false);
        Check(nc.result == GMDEV_SELF_NO_CHAR && !GmDevSelfIsGmModeOn(TEST_CN2), "no char on cn -> NO_CHAR");
        Check(Contains(ReadFileText(g_auditFile), "\"detail\":\"NO_CHAR\""), "NO_CHAR audited");

        // Valid OFF manual.
        GmDevSelfAck off = SendReq(TEST_CN, GMDEV_OP_GM_MODE_OFF, GMDEV_REASON_MANUAL, 1005, (unsigned int)time(NULL), TOKEN1, false);
        Check(off.result == GMDEV_SELF_OK && off.gmMode == 0 && !GmDevSelfIsGmModeOn(TEST_CN), "GM_MODE_OFF manual -> off");
        Check(Contains(ReadFileText(g_auditFile), "\"op\":\"GM_MODE_OFF\"") && Contains(ReadFileText(g_auditFile), "reason=manual"), "OFF manual audited");

        // QUERY reflects state; then ON again + session reset clears state.
        GmDevSelfAck q1 = SendReq(TEST_CN, GMDEV_OP_GM_MODE_QUERY, GMDEV_REASON_QUERY, 1006, (unsigned int)time(NULL), TOKEN1, false);
        Check(q1.result == GMDEV_SELF_OK && q1.gmMode == 0, "GM_MODE_QUERY -> off");
        GmDevSelfAck on2 = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_MANUAL, 1007, (unsigned int)time(NULL), TOKEN1, false);
        Check(on2.result == GMDEV_SELF_OK && on2.gmMode == 1 && GmDevSelfIsGmModeOn(TEST_CN), "GM_MODE_ON manual -> on");
        GmDevSelfResetSession(TEST_CN);
        Check(!GmDevSelfIsGmModeOn(TEST_CN), "session reset clears gmMode");
        GmDevSelfAck q2 = SendReq(TEST_CN, GMDEV_OP_GM_MODE_QUERY, GMDEV_REASON_QUERY, 1008, (unsigned int)time(NULL), TOKEN1, false);
        Check(q2.result == GMDEV_SELF_OK && q2.gmMode == 0, "after session reset QUERY -> off");

        // ---- M2.2: WHO/WHERE read-only + independent visibility -------------
        GmDevSelfAck v0 = SendReq(TEST_CN, GMDEV_OP_GM_VISIBILITY_HIDE, GMDEV_REASON_MANUAL, 1101, (unsigned int)time(NULL), TOKEN1, false);
        Check(v0.result == GMDEV_SELF_NOT_IN_GM_MODE && !GmDevSelfIsHidden(TEST_CN), "visibility refused when GM mode off");
        Check(Contains(ReadFileText(g_auditFile), "\"detail\":\"NOT_IN_GM_MODE\""), "NOT_IN_GM_MODE audited");
        GmDevSelfAck on3 = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_MANUAL, 1102, (unsigned int)time(NULL), TOKEN1, false);
        Check(on3.result == GMDEV_SELF_OK && on3.hidden == 0 && GmDevSelfIsGmModeOn(TEST_CN), "re-ON -> hidden=0");
        GmDevSelfAck who = SendReq(TEST_CN, GMDEV_OP_GM_WHO, GMDEV_REASON_QUERY, 1103, (unsigned int)time(NULL), TOKEN1, false);
        Check(who.result == GMDEV_SELF_OK && Contains(who.payload, "self\tGMTest\t0\t0\t0") &&
              Contains(who.payload, "player\tGMTest\t0\t0\t1\t0") && Contains(who.payload, "count\t1"),
              "WHO payload: self + player + count");
        Check(Contains(ReadFileText(g_auditFile), "\"op\":\"GM_WHO\"") && Contains(ReadFileText(g_auditFile), "who count=1"), "WHO audited by count only");
        GmDevSelfAck whe = SendReq(TEST_CN, GMDEV_OP_GM_WHERE, GMDEV_REASON_QUERY, 1104, (unsigned int)time(NULL), TOKEN1, false);
        Check(whe.result == GMDEV_SELF_OK && Contains(whe.payload, "map\tMA-IN") &&
              Contains(whe.payload, "self\tGMTest") && Contains(whe.payload, "x\t0") &&
              Contains(whe.payload, "hidden\t0") && Contains(whe.payload, "gm\t1"), "WHERE payload self/map/coords/state");
        Check(Contains(ReadFileText(g_auditFile), "\"op\":\"GM_WHERE\"") && Contains(ReadFileText(g_auditFile), "where x=0 y=0"), "WHERE audited");
        GmDevSelfAck hid = SendReq(TEST_CN, GMDEV_OP_GM_VISIBILITY_HIDE, GMDEV_REASON_MANUAL, 1105, (unsigned int)time(NULL), TOKEN1, false);
        Check(hid.result == GMDEV_SELF_OK && hid.hidden == 1 && GmDevSelfIsHidden(TEST_CN), "GM_VISIBILITY_HIDE -> hidden=1");
        Check(g_areaHiddenLastCn == TEST_CN && g_areaHiddenLast == 1, "area hide applied to sender cn only");
        Check(Contains(ReadFileText(g_auditFile), "\"op\":\"GM_VISIBILITY_HIDE\"") &&
              Contains(ReadFileText(g_auditFile), "hidden=1 nearby=0"), "visibility hide audited with nearby");
        GmDevSelfAck qh = SendReq(TEST_CN, GMDEV_OP_GM_MODE_QUERY, GMDEV_REASON_QUERY, 1106, (unsigned int)time(NULL), TOKEN1, false);
        Check(qh.result == GMDEV_SELF_OK && qh.hidden == 1 && qh.gmMode == 1, "QUERY reports hidden=1");
        GmDevSelfAck whoH = SendReq(TEST_CN, GMDEV_OP_GM_WHO, GMDEV_REASON_QUERY, 1107, (unsigned int)time(NULL), TOKEN1, false);
        Check(Contains(whoH.payload, "self\tGMTest\t0\t0\t1") && Contains(whoH.payload, "\t1\n"), "WHO marks hidden self");
        GmDevSelfAck dupH = SendReq(TEST_CN, GMDEV_OP_GM_VISIBILITY_HIDE, GMDEV_REASON_MANUAL, 1108, (unsigned int)time(NULL), TOKEN1, false);
        Check(dupH.result == GMDEV_SELF_OK && dupH.hidden == 1 && Contains(dupH.detail, "already"), "hide idempotent");
        GmDevSelfAck offH = SendReq(TEST_CN, GMDEV_OP_GM_MODE_OFF, GMDEV_REASON_MANUAL, 1109, (unsigned int)time(NULL), TOKEN1, false);
        Check(offH.result == GMDEV_SELF_OK && offH.hidden == 0 && !GmDevSelfIsHidden(TEST_CN), "GM_MODE_OFF auto-clears hidden");
        Check(g_areaHiddenLastCn == TEST_CN && g_areaHiddenLast == 0, "GM_MODE_OFF restores area visibility");
        Check(Contains(ReadFileText(g_auditFile), "hidden_cleared=1"), "OFF audit records hidden cleanup");
        GmDevSelfAck on4 = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_MANUAL, 1110, (unsigned int)time(NULL), TOKEN1, false);
        GmDevSelfAck hid2 = SendReq(TEST_CN, GMDEV_OP_GM_VISIBILITY_HIDE, GMDEV_REASON_MANUAL, 1111, (unsigned int)time(NULL), TOKEN1, false);
        Check(on4.result == GMDEV_SELF_OK && hid2.result == GMDEV_SELF_OK && GmDevSelfIsHidden(TEST_CN), "hide again before reset");
        GmDevSelfResetSession(TEST_CN);
        Check(!GmDevSelfIsHidden(TEST_CN) && !GmDevSelfIsGmModeOn(TEST_CN), "session reset clears hidden + gmMode");
        GmDevSelfAck unk = SendReq(TEST_CN, (unsigned short)99, 0, 1112, (unsigned int)time(NULL), TOKEN1, false);
        Check(unk.result == GMDEV_SELF_UNSUPPORTED && !GmDevSelfIsGmModeOn(TEST_CN), "unknown op rejected");
        Check(Contains(ReadFileText(g_auditFile), "\"detail\":\"UNSUPPORTED_OP\""), "unknown op audited");

        std::string audit2 = ReadFileText(g_auditFile);
        Check(!Contains(audit2, TOKEN1), "no token in accumulated audit");
        printf("  audit lines=%d\n", CountLines(audit2));
    }
    AdminControlStop();

    printf("=== Phase C: Enabled=0 -> GM_DISABLED, no audit ===\n");
    StartServer(false, g_tokenFile, auditDir);
    {
        std::string before = ReadFileText(g_auditFile);
        GmDevSelfAck a = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON, 2001, (unsigned int)time(NULL), TOKEN1, false);
        Check(a.result == GMDEV_SELF_DISABLED && !GmDevSelfIsGmModeOn(TEST_CN), "GM_MODE_ON -> GM_DISABLED when Enabled=0");
        Check(ReadFileText(g_auditFile) == before, "no audit line while GM disabled");
    }
    AdminControlStop();

    printf("=== Phase D: token file missing -> TOKEN_MISSING (fail-closed) ===\n");
    std::string missing = g_workdir + "\\missing-token.txt";
    DeleteFileA(missing.c_str());
    StartServer(true, missing, auditDir);
    {
        std::string before = ReadFileText(g_auditFile);
        GmDevSelfAck a = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON, 2002, (unsigned int)time(NULL), TOKEN1, false);
        Check(a.result == GMDEV_SELF_TOKEN_MISSING && !GmDevSelfIsGmModeOn(TEST_CN), "missing token -> TOKEN_MISSING");
        std::string after = ReadFileText(g_auditFile);
        Check(CountLines(after) == CountLines(before) + 1 && Contains(after, "GM_NOT_CONFIGURED"), "token-missing attempt audited fail-closed");
    }
    AdminControlStop();

    printf("=== Phase E: audit unwritable -> AUDIT_FAILED, state not changed ===\n");
    std::string blockedDir = g_workdir + "\\audit-is-a-file";
    WriteFileText(blockedDir, "not a directory");
    StartServer(true, g_tokenFile, blockedDir);
    {
        GmDevSelfAck a = SendReq(TEST_CN, GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON, 2003, (unsigned int)time(NULL), TOKEN1, false);
        Check(a.result == GMDEV_SELF_AUDIT_FAILED && !GmDevSelfIsGmModeOn(TEST_CN), "audit failure -> AUDIT_FAILED, gmMode stays off");
        Check(a.gmMode == 0, "ack gmMode=0 after audit failure");
    }
    AdminControlStop();
    DeleteFileA(blockedDir.c_str());

    WSACleanup();
    printf("\n=== RESULT: %s (failures=%d) ===\n", g_failures == 0 ? "PASS" : "FAIL", g_failures);
    return g_failures == 0 ? 0 : 1;
}
