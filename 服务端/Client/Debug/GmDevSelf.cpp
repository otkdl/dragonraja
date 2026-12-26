// GmDevSelf.cpp -- GM_DEV_BUILD only: M2.0 self-operation channel client.
// Sends token-HMAC signed GM_MODE_ON/OFF/QUERY over the player's own game
// connection (CallServer -> CMD_GM_DEV_SELF) and tracks the server ACK.
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include "GmDevSelf.h"
#include "GmDevConfig.h"
#include "Char.h"
#include "dragon.h"
#include "map.h"
#include "Menu.h"
#include "Network2.h"
#include "WideStartUi.h"
#include "../../Library/Shared/GmDevSelfProtocol.h"
using namespace gmdev;

namespace {

GmDevSelfSnapshot g_snap;
bool g_haveHero = false;
LPCHARACTER g_heroPtr = NULL;
char g_heroName[64] = {0};
char g_lastMap[64] = {0};   // mapfile of the last GM handshake (map change -> re-handshake, task-124)
bool g_pending = false;
unsigned int g_pendingNonce = 0;
unsigned int g_pendingOp = 0;
unsigned int g_nonceCounter = 0;
bool g_timeoutTraced = false;
bool g_haveSavedCounselor = false;
int  g_savedCounselor = 0;
LPCHARACTER g_counselorHero = NULL;

void Trace(const char *fmt, ...)
{
    char buf[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    WideTrace("GM_SELF", buf);
}

void ResetSnapshot()
{
    memset(&g_snap, 0, sizeof(g_snap));
    g_snap.state = GMDEV_SELF_STATE_UNKNOWN;
    g_snap.lastResult = 0;
    g_snap.gmMode = 0;
}

// Minimal native integration: the client owns only the local Hero's
// name_status.counselor bit so the existing native name renderer shows
// [龙族官方]/[向导]. The server owns armor/accessory (114/1), area broadcast,
// DB persistence and the actual GM protection rules.
void SyncHeroCounselor(int on)
{
    if (!Hero || !Hero->name[0]) return;
    if (on)
    {
        if (!g_haveSavedCounselor || g_counselorHero != Hero)
        {
            g_counselorHero = Hero;
            g_savedCounselor = Hero->name_status.counselor;
            g_haveSavedCounselor = true;
        }
        Hero->name_status.counselor = 1;
        Trace("hero counselor ON (saved=%d)", g_savedCounselor);
    }
    else
    {
        int restore = (g_haveSavedCounselor && g_counselorHero == Hero) ? g_savedCounselor : 0;
        Hero->name_status.counselor = restore;
        Trace("hero counselor OFF (restore=%d)", restore);
        g_haveSavedCounselor = false;
        g_counselorHero = NULL;
    }
}

void ForgetSavedCounselor()
{
    g_haveSavedCounselor = false;
    g_counselorHero = NULL;
}

bool UsableConfig(const GmDevConfig &cfg)
{
    return cfg.loaded && cfg.enableMenu && cfg.gmEnabled && cfg.adminHostValid &&
           cfg.hasToken && !cfg.token.empty();
}

const char *ConfigRefusal(const GmDevConfig &cfg)
{
    if (!cfg.loaded || !cfg.enableMenu) return "GM 壳未启用（缺 gm-dev.txt）";
    if (!cfg.gmEnabled) return "GM 未启用（gm_enabled=0）";
    if (!cfg.adminHostValid) return "admin_host 非 127.0.0.1";
    if (!cfg.hasToken || cfg.token.empty()) return "无有效 gm-token.txt";
    return "";
}

unsigned int NextNonce()
{
    ++g_nonceCounter;
    unsigned int n = (unsigned int)(GetTickCount() * 2654435761u) ^
                     (g_nonceCounter * 2246822519u) ^
                     ((unsigned int)GetCurrentProcessId() << 16);
    // Extra entropy: query the high-resolution counter when available.
    LARGE_INTEGER qpc;
    if (QueryPerformanceCounter(&qpc)) n ^= (unsigned int)(qpc.QuadPart ^ (qpc.QuadPart >> 32));
    if (n == 0) n = 0x474D0001u; // never reuse the all-zero default
    return n;
}

void RefuseLocally(const char *detail)
{
    g_pending = false;
    g_snap.state = GMDEV_SELF_STATE_UNKNOWN;
    g_snap.pendingOp = 0;
    g_snap.lastChange = GetTickCount();
    snprintf(g_snap.detail, sizeof(g_snap.detail), "%s", detail ? detail : "本地未启用");
    Trace("refuse: %s", detail ? detail : "");
}

bool SendOp(unsigned short op, unsigned int arg)
{
    const GmDevConfig &cfg = GmDevGetConfig();
    if (g_pending)
    {
        Trace("send skipped: pending op=%u", g_pendingOp);
        return false;
    }
    if (!GmDevSelfCanSend())
    {
        const char *why = ConfigRefusal(cfg);
        if (!why[0]) why = "尚未进入游戏世界";
        RefuseLocally(why);
        return false;
    }
    GmDevSelfRequest req;
    const unsigned int nonce = NextNonce();
    const unsigned int ts = (unsigned int)time(NULL);
    InitRequest(req, op, arg, nonce, ts, cfg.token.c_str());
    CallServer(CMD_GM_DEV_SELF, &req, (int)sizeof(req));
    g_pending = true;
    g_pendingNonce = nonce;
    g_pendingOp = op;
    g_timeoutTraced = false;
    g_snap.pendingOp = op;
    g_snap.pendingSince = GetTickCount();
    g_snap.lastChange = g_snap.pendingSince;
    g_snap.lastOp = op;
    g_snap.payload[0] = 0;
    g_snap.state = GMDEV_SELF_STATE_PENDING;
    snprintf(g_snap.detail, sizeof(g_snap.detail), "等待服务端回执…");
    Trace("send op=%u arg=%u nonce=%u ts=%u", (unsigned)op, arg, nonce, ts);
    return true;
}

} // namespace

const GmDevSelfSnapshot &GmDevSelfGet()
{
    return g_snap;
}

bool GmDevSelfCanSend()
{
    const GmDevConfig &cfg = GmDevGetConfig();
    if (!UsableConfig(cfg)) return false;
    if (!Hero || !Hero->name[0]) return false;
    return true;
}

bool GmDevSelfPending()
{
    return g_pending;
}

void GmDevSelfTick()
{
    const GmDevConfig &cfg = GmDevGetConfig();
    if (!Hero || !Hero->name[0])
    {
        if (g_haveHero || g_pending || g_snap.state != GMDEV_SELF_STATE_UNKNOWN)
        {
            g_haveHero = false;
            g_heroPtr = NULL;
            g_heroName[0] = 0;
            g_lastMap[0] = 0;
            g_pending = false;
            ResetSnapshot();
            ForgetSavedCounselor();
            Trace("leave world");
        }
        return;
    }

    if (!g_haveHero || g_heroPtr != Hero || strcmp(g_heroName, Hero->name) != 0)
    {
        g_haveHero = true;
        g_heroPtr = Hero;
        strncpy(g_heroName, Hero->name, sizeof(g_heroName) - 1);
        g_heroName[sizeof(g_heroName) - 1] = 0;
        strncpy(g_lastMap, MapName, sizeof(g_lastMap) - 1);
        g_lastMap[sizeof(g_lastMap) - 1] = 0;
        g_pending = false;
        ResetSnapshot();
        ForgetSavedCounselor();
        g_snap.lastChange = GetTickCount();
        Trace("enter world hero=%s default_on=%d can_send=%d", g_heroName,
              cfg.gmModeDefault ? 1 : 0, GmDevSelfCanSend() ? 1 : 0);
        if (cfg.gmModeDefault)
            SendOp(GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON);
        else
            SendOp(GMDEV_OP_GM_MODE_QUERY, GMDEV_REASON_QUERY);
        return;
    }

    // task-124: a cross-map teleport keeps the same Hero/name but moves the
    // connection to another MapServer, which has its own fresh GM session
    // (gmMode off).  Detect the mapfile change and repeat the default-on GM
    // handshake (or QUERY when default is off) so the next teleport/panel
    // action works on the new map too.
    if (g_lastMap[0] && MapName[0] && strcmp(g_lastMap, MapName) != 0)
    {
        strncpy(g_lastMap, MapName, sizeof(g_lastMap) - 1);
        g_lastMap[sizeof(g_lastMap) - 1] = 0;
        g_pending = false;
        ResetSnapshot();
        ForgetSavedCounselor();
        g_snap.lastChange = GetTickCount();
        Trace("map changed -> re-handshake map=%s default_on=%d", MapName, cfg.gmModeDefault ? 1 : 0);
        if (cfg.gmModeDefault)
            SendOp(GMDEV_OP_GM_MODE_ON, GMDEV_REASON_DEFAULT_ON);
        else
            SendOp(GMDEV_OP_GM_MODE_QUERY, GMDEV_REASON_QUERY);
        return;
    }

    if (g_pending && (GetTickCount() - g_snap.pendingSince) > 5000)
    {
        g_pending = false;
        g_snap.state = GMDEV_SELF_STATE_UNCONFIRMED;
        g_snap.pendingOp = 0;
        g_snap.lastChange = GetTickCount();
        snprintf(g_snap.detail, sizeof(g_snap.detail), "无回包（旧服务端/超时）");
        if (!g_timeoutTraced)
        {
            g_timeoutTraced = true;
            Trace("timeout op=%u nonce=%u", g_pendingOp, g_pendingNonce);
        }
    }
}

void GmDevSelfOnAck(const unsigned char *data, int size)
{
    // M2.2 append-only compatibility: the M2.1 ACK ends at offsetof(hidden).
    // Old servers send that prefix (we zero-fill hidden/payload); old clients
    // read that same prefix of our larger ACK.  Request layout is unchanged.
    const int legacySize = (int)offsetof(GmDevSelfAck, hidden);
    if (!data || size < legacySize)
    {
        Trace("ack bad size=%d", size);
        return;
    }
    GmDevSelfAck ack;
    memset(&ack, 0, sizeof(ack));
    memcpy(&ack, data, size < (int)sizeof(ack) ? size : (int)sizeof(ack));
    if (ack.magic != GMDEV_SELF_ACK_MAGIC || ack.version != GMDEV_SELF_VERSION ||
        ack.op < GMDEV_OP_GM_MODE_ON || ack.op > GMDEV_OP_GM_WHERE)
    {
        Trace("ack invalid magic/version/op");
        return;
    }
    if (!g_pending || ack.nonce != g_pendingNonce || ack.op != g_pendingOp)
    {
        Trace("ack ignored stale op=%u nonce=%u pending=%d", (unsigned)ack.op, ack.nonce, g_pending ? 1 : 0);
        return;
    }
    g_pending = false;
    g_snap.lastResult = ack.result;
    g_snap.gmMode = ack.gmMode ? 1 : 0;
    g_snap.hidden = ack.hidden ? 1 : 0;
    g_snap.lastOp = ack.op;
    g_snap.auditSeq = ack.auditSeq;
    g_snap.pendingOp = 0;
    g_snap.lastChange = GetTickCount();
    // Sanitise the server detail into our fixed buffer (no newlines/controls).
    size_t n = 0;
    for (; n + 1 < sizeof(g_snap.detail) && ack.detail[n]; ++n)
    {
        unsigned char c = (unsigned char)ack.detail[n];
        g_snap.detail[n] = (c >= 32 && c < 127) || c >= 0x80 ? (char)c : ' ';
    }
    g_snap.detail[n] = 0;
    // Copy the WHO/WHERE payload only when the ACK actually contains it.
    if (size > (int)offsetof(GmDevSelfAck, payload))
    {
        int pn = size - (int)offsetof(GmDevSelfAck, payload);
        if (pn > (int)sizeof(g_snap.payload) - 1) pn = (int)sizeof(g_snap.payload) - 1;
        if (pn > 0)
        {
            memcpy(g_snap.payload, ack.payload, pn);
            g_snap.payload[pn] = 0;
        }
    }
    else
        g_snap.payload[0] = 0;
    if (ack.result == GMDEV_SELF_OK)
    {
        g_snap.state = ack.gmMode ? GMDEV_SELF_STATE_ON : GMDEV_SELF_STATE_OFF;
        SyncHeroCounselor(ack.gmMode ? 1 : 0);
    }
    else
        g_snap.state = GMDEV_SELF_STATE_ERROR;
    Trace("ack op=%u result=%d gm=%u hidden=%u seq=%u detail=%s", (unsigned)ack.op,
          ack.result, (unsigned)ack.gmMode, (unsigned)ack.hidden, ack.auditSeq, g_snap.detail);
}

bool GmDevSelfRequestMode(bool on, unsigned int reason)
{
    if (!reason) reason = GMDEV_REASON_MANUAL;
    return SendOp(on ? GMDEV_OP_GM_MODE_ON : GMDEV_OP_GM_MODE_OFF, reason);
}

bool GmDevSelfQuery()
{
    return SendOp(GMDEV_OP_GM_MODE_QUERY, GMDEV_REASON_QUERY);
}

bool GmDevSelfRequestVisibility(bool hidden)
{
    return SendOp(hidden ? GMDEV_OP_GM_VISIBILITY_HIDE : GMDEV_OP_GM_VISIBILITY_SHOW,
                  GMDEV_REASON_MANUAL);
}

bool GmDevSelfRequestWho()
{
    return SendOp(GMDEV_OP_GM_WHO, GMDEV_REASON_QUERY);
}

bool GmDevSelfRequestWhere()
{
    return SendOp(GMDEV_OP_GM_WHERE, GMDEV_REASON_QUERY);
}

bool GmDevSelfHidden()
{
    return g_snap.hidden != 0;
}

const char *GmDevSelfStateShort()
{
    switch (g_snap.state)
    {
    case GMDEV_SELF_STATE_ON: return "开";
    case GMDEV_SELF_STATE_OFF: return "关";
    case GMDEV_SELF_STATE_PENDING: return "待确认";
    case GMDEV_SELF_STATE_UNCONFIRMED: return "未确认";
    case GMDEV_SELF_STATE_ERROR: return "出错";
    default: break;
    }
    const GmDevConfig &cfg = GmDevGetConfig();
    if (!UsableConfig(cfg) || !Hero || !Hero->name[0]) return "未启用";
    return "未确认";
}

const char *GmDevSelfStateText()
{
    switch (g_snap.state)
    {
    case GMDEV_SELF_STATE_ON: return "已开启";
    case GMDEV_SELF_STATE_OFF: return "已关闭";
    case GMDEV_SELF_STATE_PENDING: return "待确认";
    case GMDEV_SELF_STATE_UNCONFIRMED: return "未确认（无回包）";
    case GMDEV_SELF_STATE_ERROR: return "请求出错";
    default: break;
    }
    const GmDevConfig &cfg = GmDevGetConfig();
    if (!UsableConfig(cfg)) return "未启用";
    if (!Hero || !Hero->name[0]) return "未进入世界";
    return "未确认";
}

const char *GmDevSelfResultName(int result)
{
    switch (result)
    {
    case GMDEV_SELF_OK: return "成功";
    case GMDEV_SELF_DISABLED: return "服务端未启用 GM";
    case GMDEV_SELF_AUTH_FAILED: return "令牌校验失败";
    case GMDEV_SELF_BAD_REQUEST: return "请求无效";
    case GMDEV_SELF_STALE: return "请求过期";
    case GMDEV_SELF_REPLAY: return "重放被拒绝";
    case GMDEV_SELF_NO_CHAR: return "未绑定角色";
    case GMDEV_SELF_AUDIT_FAILED: return "审计失败，已拒绝";
    case GMDEV_SELF_UNSUPPORTED: return "服务端不支持";
    case GMDEV_SELF_TOKEN_MISSING: return "本地/服务端缺令牌";
    case GMDEV_SELF_NOT_IN_GM_MODE: return "GM 模式未开启";
    default: return "未知错误";
    }
}

#endif // GM_DEV_BUILD
