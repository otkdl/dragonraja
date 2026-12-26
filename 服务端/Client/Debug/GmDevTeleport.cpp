// GmDevTeleport.cpp -- GM_DEV_BUILD only: F9 GM panel "地图传送" overlay.
//
// Entry: F9 GM panel -> "地图传送" button (GmDevPanel.cpp).  The overlay lists
// every entry of the client MapInfo table (data/map_info.bin; 102 rows / 98
// shared maps), supports search by map ID / mapfile, wheel + keyboard scroll,
// x/y tile input, quick destinations, two-step confirm, and sends
// GMDEV_MAP_OP_TELEPORT ("<MAPFILE> <x> <y>") over the existing token-HMAC
// CMD_GM_DEV_MAP channel.  Server side requires GM mode ON and audits every
// attempt; the target map server must be online for cross-map teleports.
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "GmDevTeleport.h"
#include "GmDevConfig.h"
#include "GmDevSelf.h"
#include "GmDevMap.h"
#include "dragon.h"
#include "map.h"
#include "MapInfo.h"
#include "Char.h"
#include "Network2.h"
#include "Menu.h"
#include "WideStartUi.h"
#include "RGB565Target.h"
#include "../../Library/Shared/GmDevSelfProtocol.h"
#include "../../Library/Shared/GmDevMapProtocol.h"

namespace {

// ---- layout (logical 1280x720, scaled like GmDevPanel / GmDevMerc) ----------
const int kPX = 196, kPY = 48, kPW = 888, kPH = 604;
const int kListX = kPX + 20, kListY = kPY + 116, kListW = 500, kListH = 352;
const int kRowH = 20, kVisibleRows = 17;
const int kRx = kPX + 540;              // right column x (736)
const int kRightW = kPW - 540 - 24;     // 324

enum Hit
{
    kHitNone = 0,
    kHitClose = 1,
    kHitSearch = 2,
    kHitX = 3,
    kHitY = 4,
    kHitQuickBase = 10,   // 10..15
    kHitConfirm = 20,
    kHitCloseBtn = 21,
    kHitRowBase = 1000,   // 1000 + index into the filtered list
    kQuickCount = 6
};

struct QuickDest
{
    const char *label;
    const char *mapfile;
    int x;
    int y;
    const char *source;
};

// Verified against the base .map tile attr_dont bit (offset 6 + (y*w+x)*8,
// bit 26 of the first DWORD) and the existing server warp destinations.
const QuickDest kQuick[kQuickCount] = {
    { "新手村·出生点", "SCHOLIUM2", 119, 143, "宽屏追踪记录的真实出生点" },
    { "新手村·酒吧",   "SCHOLIUM2", 143, 45,  "V4 酒吧 NPC 圆桌正下方 2 格（独酌 142–145,43；base.map 可走且实测可站立/雇佣）" },
    { "新手村·医院",   "SCHOLIUM2", 108, 16,  "佣兵医院 NPC#79 所在格（MERC-M1-DEPLOY 附录 A）" },
    { "贺坦特村",      "MA-IN",     245, 115, "服务端 NationSys/LTSSupport 既有传送坐标" },
    { "雷诺斯市",      "RENES_C",   210, 175, "服务端 NationSys/LTSSupport 既有传送坐标" },
    { "巴拉坦",        "BARANTAN",  325, 98,  "服务端 NationSys/LTSSupport 既有传送坐标" }
};

enum Focus { kFocusNone = 0, kFocusSearch = 1, kFocusX = 2, kFocusY = 3 };

bool g_open = false;
int g_sel = 0;
std::string g_search;
char g_x[8] = "0";
char g_y[8] = "0";
int g_focus = kFocusNone;
bool g_freshSearch = false, g_freshX = false, g_freshY = false;
int g_scroll = 0;
bool g_confirm = false;
bool g_pending = false;
unsigned int g_nonce = 0;
DWORD g_pendingAt = 0;
DWORD g_okAt = 0;
DWORD g_closeAt = 0;
DWORD g_openAt = 0;
bool g_crossOk = false;
std::string g_targetMap;
std::string g_openMap;
std::string g_msg;
int g_msgKind = 0;              // 0 normal, 1 error, 2 ok, 3 warn
int g_pressed = kHitNone;
int g_hover = kHitNone;
int g_dimSel = -1;
int g_dimW = 0, g_dimH = 0;
int g_lastHoverQuick = -1;

void Trace(const char *fmt, ...)
{
    char buf[400];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    WideTrace("GM_TELEPORT", buf);
}

void SetMsg(const std::string &s, int kind)
{
    g_msg = s;
    g_msgKind = kind;
    Trace("msg kind=%d text=%s", kind, s.c_str());
}

bool IsDigits(const char *s, int len)
{
    if (!s || len <= 0) return false;
    for (int i = 0; i < len; ++i)
        if (s[i] < '0' || s[i] > '9') return false;
    return true;
}

int MapCount()
{
    int n = 0;
    for (int i = 0; i < MAX_MAP_ && MapInfo[i].mapfile[0]; ++i) ++n;
    return n;
}

int FindMapIndex(const char *mapfile)
{
    for (int i = 0; i < MAX_MAP_; ++i)
    {
        if (!MapInfo[i].mapfile[0]) break;
        if (_stricmp(MapInfo[i].mapfile, mapfile) == 0) return i;
    }
    return -1;
}

// Read wWidth/wHeight from ./map/<map>.map (same header rules as MapReadFile).
bool ReadMapDims(const char *mapfile, int &w, int &h)
{
    w = h = 0;
    char path[300];
    snprintf(path, sizeof(path), "./map/%s.map", mapfile);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    unsigned int ver = 0;
    bool ok = false;
    if (fread(&ver, 4, 1, fp) == 1)
    {
        if (ver == 0xffff)
        {
            unsigned short hd[3] = {0, 0, 0};
            if (fread(hd, 2, 3, fp) == 3) { w = (int)hd[1]; h = (int)hd[2]; ok = true; }
        }
        else
        {
            unsigned short hd[2] = {0, 0};
            if (fseek(fp, 2, SEEK_SET) == 0 && fread(hd, 2, 2, fp) == 2) { w = (int)hd[0]; h = (int)hd[1]; ok = true; }
        }
    }
    fclose(fp);
    return ok && w > 0 && h > 0 && w <= 720 && h <= 720;
}

void EnsureDims()
{
    if (g_dimSel == g_sel) return;
    g_dimSel = g_sel;
    g_dimW = g_dimH = 0;
    if (g_sel >= 0 && g_sel < MAX_MAP_ && MapInfo[g_sel].mapfile[0])
        ReadMapDims(MapInfo[g_sel].mapfile, g_dimW, g_dimH);
}

std::string LowerAscii(const std::string &s)
{
    std::string o = s;
    for (size_t i = 0; i < o.size(); ++i)
        if (o[i] >= 'A' && o[i] <= 'Z') o[i] = (char)(o[i] - 'A' + 'a');
    return o;
}

void BuildFilter(std::vector<int> &out)
{
    out.clear();
    const std::string q = LowerAscii(g_search);
    for (int i = 0; i < MAX_MAP_ && MapInfo[i].mapfile[0]; ++i)
    {
        if (q.empty()) { out.push_back(i); continue; }
        char id[16];
        snprintf(id, sizeof(id), "%d", i);
        std::string mf = LowerAscii(std::string(MapInfo[i].mapfile));
        std::string mn = LowerAscii(std::string(MapInfo[i].mapname));
        if (std::string(id).find(q) != std::string::npos ||
            mf.find(q) != std::string::npos ||
            mn.find(q) != std::string::npos)
            out.push_back(i);
    }
}

void ClampScroll()
{
    std::vector<int> f;
    BuildFilter(f);
    int maxScroll = (int)f.size() - kVisibleRows;
    if (maxScroll < 0) maxScroll = 0;
    if (g_scroll < 0) g_scroll = 0;
    if (g_scroll > maxScroll) g_scroll = maxScroll;
}

void SelectMapIndex(int idx); // defined below; used by search normalization

void NormalizeSelectionToFilter()
{
    std::vector<int> f;
    BuildFilter(f);
    if (f.empty()) { ClampScroll(); return; }
    bool found = false;
    for (size_t i = 0; i < f.size(); ++i) if (f[i] == g_sel) { found = true; break; }
    if (!found)
    {
        // Searching re-targets the first match: also refresh dims + default
        // coordinates (otherwise a stale x/y from the previous map would be
        // sent against the newly selected map).
        SelectMapIndex(f[0]);
        return;
    }
    ClampScroll();
}

void EnsureVisible(int sel)
{
    std::vector<int> f;
    BuildFilter(f);
    for (size_t i = 0; i < f.size(); ++i)
    {
        if (f[i] != sel) continue;
        if ((int)i < g_scroll) g_scroll = (int)i;
        if ((int)i >= g_scroll + kVisibleRows) g_scroll = (int)i - kVisibleRows + 1;
        break;
    }
    ClampScroll();
}

void SelectMapIndex(int idx)
{
    if (idx < 0 || idx >= MAX_MAP_ || !MapInfo[idx].mapfile[0]) return;
    Trace("select-map idx=%d file=%s", idx, MapInfo[idx].mapfile);
    g_sel = idx;
    g_dimSel = -1;
    g_confirm = false;
    EnsureDims();
    if (g_dimW > 0 && g_dimH > 0)
    {
        int dx = (int)MapInfo[idx].nSaveX;
        int dy = (int)MapInfo[idx].nSaveY;
        if (dx <= 0 || dy <= 0 || dx >= g_dimW || dy >= g_dimH) { dx = g_dimW / 2; dy = g_dimH / 2; }
        snprintf(g_x, sizeof(g_x), "%d", dx);
        snprintf(g_y, sizeof(g_y), "%d", dy);
    }
    g_freshX = g_freshY = false;
    EnsureVisible(g_sel);
    Trace("select map=%s(%d) %s coords=%s,%s", MapInfo[idx].mapfile, idx, MapInfo[idx].mapname, g_x, g_y);
}

void MoveSelection(int delta)
{
    Trace("move-sel delta=%d", delta);
    std::vector<int> f;
    BuildFilter(f);
    if (f.empty()) return;
    int pos = 0;
    for (size_t i = 0; i < f.size(); ++i) if (f[i] == g_sel) { pos = (int)i; break; }
    pos += delta;
    if (pos < 0) pos = 0;
    if (pos >= (int)f.size()) pos = (int)f.size() - 1;
    const bool changed = (f[pos] != g_sel);
    g_sel = f[pos];
    g_dimSel = -1;
    g_confirm = false;
    if (changed) SelectMapIndex(g_sel); // also resets coords + scroll
    else EnsureVisible(g_sel);
}

void ApplyQuick(int qi)
{
    if (qi < 0 || qi >= kQuickCount) return;
    int idx = FindMapIndex(kQuick[qi].mapfile);
    if (idx < 0)
    {
        SetMsg(std::string("快捷目的地地图不在本客户端地图表中：") + kQuick[qi].mapfile, 1);
        return;
    }
    g_search.clear();
    g_freshSearch = false;
    g_focus = kFocusNone;
    g_scroll = 0;
    SelectMapIndex(idx);
    snprintf(g_x, sizeof(g_x), "%d", kQuick[qi].x);
    snprintf(g_y, sizeof(g_y), "%d", kQuick[qi].y);
    g_freshX = g_freshY = false;
    g_confirm = false;
    char buf[300];
    snprintf(buf, sizeof(buf), "已选择快捷目的地：%s（%s 坐标 %d,%d）；来源：%s。点击「确认传送」后再次点击执行。",
             kQuick[qi].label, kQuick[qi].mapfile, kQuick[qi].x, kQuick[qi].y, kQuick[qi].source);
    SetMsg(buf, 0);
}

struct Rect { int x, y, w, h; };

bool InRect(const Rect &r, int lx, int ly)
{
    return lx >= r.x && ly >= r.y && lx < r.x + r.w && ly < r.y + r.h;
}

Rect QuickRect(int i)
{
    Rect r;
    r.x = kRx + (i % 2) * 165;
    r.y = kPY + 286 + (i / 2) * 30;
    r.w = 155;
    r.h = 26;
    return r;
}

int HitTest(int lx, int ly)
{
    const int count = MapCount();
    (void)count;
    Rect closeR = { kPX + kPW - 34, kPY + 6, 24, 20 };
    if (InRect(closeR, lx, ly)) return kHitClose;
    Rect searchR = { kPX + 72, kPY + 63, 350, 28 };
    if (InRect(searchR, lx, ly)) return kHitSearch;
    Rect xR = { kRx + 18, kPY + 207, 86, 28 };
    Rect yR = { kRx + 140, kPY + 207, 86, 28 };
    if (InRect(xR, lx, ly)) return kHitX;
    if (InRect(yR, lx, ly)) return kHitY;
    for (int i = 0; i < kQuickCount; ++i)
        if (InRect(QuickRect(i), lx, ly)) return kHitQuickBase + i;
    Rect confirmR = { kRx + 132, kPY + kPH - 56, 192, 32 };
    Rect closeR2 = { kRx, kPY + kPH - 56, 118, 32 };
    if (InRect(confirmR, lx, ly)) return kHitConfirm;
    if (InRect(closeR2, lx, ly)) return kHitCloseBtn;
    Rect listR = { kListX, kListY, kListW, kListH };
    if (InRect(listR, lx, ly))
    {
        const int top = kListY + 4;
        if (ly >= top && lx < kListX + kListW - 12)
        {
            const int vis = (ly - top) / kRowH;
            if (vis >= 0 && vis < kVisibleRows)
            {
                std::vector<int> f;
                BuildFilter(f);
                const int fi = g_scroll + vis;
                if (fi >= 0 && fi < (int)f.size()) return kHitRowBase + fi;
            }
        }
        return 90; // empty list area: consume, no action
    }
    return kHitNone;
}

bool TokenReady()
{
    return GmDevSelfCanSend() && GmDevSelfGet().gmMode == 1 &&
           GmDevSelfGet().state == GMDEV_SELF_STATE_ON;
}

unsigned int NextNonce()
{
    static unsigned int s = 0x1F3D5B79u;
    s = s * 1664525u + 1013904223u;
    unsigned int n = s ^ (unsigned int)GetTickCount();
    if (n == 0) n = 1;
    return n;
}

void SetFocus(int f)
{
    g_focus = f;
    g_freshSearch = (f == kFocusSearch);
    g_freshX = (f == kFocusX);
    g_freshY = (f == kFocusY);
    g_confirm = false;
}

void ResetAfterEdit()
{
    g_confirm = false;
    if (g_crossOk) g_crossOk = false;
}

// Validate current selection + x/y.  Returns true when a request could be sent.
bool ValidateTarget(std::string &err)
{
    if (g_sel < 0 || g_sel >= MAX_MAP_ || !MapInfo[g_sel].mapfile[0])
    {
        err = "请先在左侧列表选择目标地图。";
        return false;
    }
    EnsureDims();
    if (g_dimW <= 0 || g_dimH <= 0)
    {
        err = std::string("目标地图数据不可读（缺少 ./map/") + MapInfo[g_sel].mapfile + ".map）。";
        return false;
    }
    const size_t xl = strlen(g_x), yl = strlen(g_y);
    if (xl == 0 || xl > 5 || !IsDigits(g_x, (int)xl))
    {
        err = "X 坐标必须是非空整数（0 以上的数字，最多 5 位）。";
        return false;
    }
    if (yl == 0 || yl > 5 || !IsDigits(g_y, (int)yl))
    {
        err = "Y 坐标必须是非空整数（0 以上的数字，最多 5 位）。";
        return false;
    }
    const int x = atoi(g_x), y = atoi(g_y);
    char buf[220];
    if (x < 0 || x >= g_dimW)
    {
        snprintf(buf, sizeof(buf), "X 坐标 %d 超出地图范围：%s 宽度为 %d（合法 0..%d）。", x, MapInfo[g_sel].mapfile, g_dimW, g_dimW - 1);
        err = buf;
        return false;
    }
    if (y < 0 || y >= g_dimH)
    {
        snprintf(buf, sizeof(buf), "Y 坐标 %d 超出地图范围：%s 高度为 %d（合法 0..%d）。", y, MapInfo[g_sel].mapfile, g_dimH, g_dimH - 1);
        err = buf;
        return false;
    }
    return true;
}

void SendTeleport()
{
    g_crossOk = false;
    if (!GmDevSelfCanSend())
    {
        g_confirm = false;
        SetMsg("GM 通道不可用：缺少令牌/GM 未启用。请检查 gm-dev.txt 与 gm-token.txt，或重启登录器。", 1);
        return;
    }
    if (GmDevSelfGet().state != GMDEV_SELF_STATE_ON || GmDevSelfGet().gmMode != 1)
    {
        g_confirm = false;
        SetMsg("GM 模式未开启：请先按 F9 打开 GM 面板并开启 GM 模式，再回来传送。", 1);
        return;
    }
    if (g_pending)
    {
        SetMsg("上一个传送请求仍在等待服务端回执（最多 5 秒），请稍候…", 3);
        return;
    }
    std::string err;
    if (!ValidateTarget(err))
    {
        g_confirm = false;
        SetMsg(err, 1);
        return;
    }
    char payload[128];
    snprintf(payload, sizeof(payload), "%s %s %s", MapInfo[g_sel].mapfile, g_x, g_y);
    unsigned char buf[sizeof(GmDevMapReqHeader) + GMDEV_MAP_HMAC_SIZE + 128];
    const GmDevConfig &cfg = GmDevGetConfig();
    const unsigned int ts = (unsigned int)time(NULL);
    const unsigned int nonce = NextNonce();
    const unsigned int len = (unsigned int)strlen(payload);
    const size_t n = gmdevmap::BuildPacket(GMDEV_MAP_OP_TELEPORT, nonce, ts, 0, 0, payload, len,
                                           cfg.token.c_str(), buf, sizeof(buf));
    if (!n)
    {
        g_confirm = false;
        SetMsg("传送请求组包失败，请重试。", 1);
        return;
    }
    g_targetMap = MapInfo[g_sel].mapfile;
    CallServer(CMD_GM_DEV_MAP, buf, (int)n);
    g_pending = true;
    g_pendingAt = GetTickCount();
    g_nonce = nonce;
    g_confirm = false;
    g_closeAt = 0;
    char msg[260];
    snprintf(msg, sizeof(msg), "正在传送：%s（%s）坐标 (%s,%s)… 等待服务端回执（最多 5 秒）。",
             MapInfo[g_sel].mapname, MapInfo[g_sel].mapfile, g_x, g_y);
    SetMsg(msg, 3);
    Trace("send teleport map=%s x=%s y=%s nonce=%u", MapInfo[g_sel].mapfile, g_x, g_y, nonce);
}

void OnConfirmButton()
{
    if (g_pending)
    {
        SetMsg("正在等待服务端回执，请稍候…", 3);
        return;
    }
    if (g_confirm)
    {
        SendTeleport();
        return;
    }
    std::string err;
    if (!ValidateTarget(err))
    {
        SetMsg(err, 1);
        return;
    }
    EnsureDims();
    g_confirm = true;
    char msg[320];
    snprintf(msg, sizeof(msg), "请确认：传送到 %s（%s）坐标 (%s,%s)，地图尺寸 %d×%d。再次点击「确认传送」执行；按 Esc 或修改目标即取消。",
             MapInfo[g_sel].mapname, MapInfo[g_sel].mapfile, g_x, g_y, g_dimW, g_dimH);
    SetMsg(msg, 3);
}

void HandleClick(int hit)
{
    Trace("click hit=%d focus=%d scroll=%d sel=%d", hit, g_focus, g_scroll, g_sel);
    if (hit == kHitClose || hit == kHitCloseBtn) { GmDevTeleportClose(); return; }
    if (hit == kHitSearch) { SetFocus(kFocusSearch); return; }
    if (hit == kHitX) { SetFocus(kFocusX); return; }
    if (hit == kHitY) { SetFocus(kFocusY); return; }
    if (hit >= kHitQuickBase && hit < kHitQuickBase + kQuickCount) { ApplyQuick(hit - kHitQuickBase); return; }
    if (hit == kHitConfirm) { OnConfirmButton(); return; }
    if (hit >= kHitRowBase)
    {
        std::vector<int> f;
        BuildFilter(f);
        const int fi = hit - kHitRowBase;
        if (fi >= 0 && fi < (int)f.size())
        {
            SelectMapIndex(f[fi]);
            SetMsg(std::string("已选择目标地图：") + MapInfo[g_sel].mapname + "（" + MapInfo[g_sel].mapfile + "）；坐标已填入默认值，可修改或点快捷目的地。", 0);
        }
        return;
    }
}

void AppendSearchChar(char c)
{
    char up = c;
    if (up >= 'a' && up <= 'z') up = (char)(up - 'a' + 'A');
    const bool ok = (up >= 'A' && up <= 'Z') || (up >= '0' && up <= '9') || up == '-' || up == '_';
    if (!ok) return;
    if (g_freshSearch) { g_search.clear(); g_freshSearch = false; }
    if (g_search.size() < 20) g_search.push_back(up);
    NormalizeSelectionToFilter();
}

bool AppendCoordChar(char *buf, size_t cap, bool &fresh, char digit)
{
    if (fresh) { buf[0] = '\0'; fresh = false; g_confirm = false; }
    const size_t len = strlen(buf);
    if (len >= 4) return false;
    if (len == 0 && digit == '0') { /* allow 0 */ }
    if (len + 1 < cap) { buf[len] = digit; buf[len + 1] = '\0'; }
    return true;
}

void BackspaceCoord(char *buf, bool &fresh)
{
    g_confirm = false;
    if (fresh) { buf[0] = '\0'; fresh = false; return; }
    const size_t len = strlen(buf);
    if (len > 0) buf[len - 1] = '\0';
}

const char *AckChinese(int result, const std::string &body)
{
    static std::string out;
    out.clear();
    if (result == GMDEV_MAP_DISABLED) out = "GM 未启用：服务端 [GmDev] Enabled=0。";
    else if (result == GMDEV_MAP_AUTH_FAILED) out = "GM 鉴权失败：本机令牌与服务端不一致，请检查 gm-token.txt。";
    else if (result == GMDEV_MAP_BAD_REQUEST) out = "请求格式错误，请重试。";
    else if (result == GMDEV_MAP_STALE) out = "请求时间戳过期，请重试。";
    else if (result == GMDEV_MAP_REPLAY) out = "重复请求被拒绝，请重试。";
    else if (result == GMDEV_MAP_NO_CHAR) out = "当前连接未绑定角色，无法传送。";
    else if (result == GMDEV_MAP_AUDIT_FAILED) out = "GM 审计写入失败：传送未执行/已取消（服务端 fail-closed）。";
    else if (result == GMDEV_MAP_UNSUPPORTED) out = "服务端不支持地图传送：请部署新版 MapServer。";
    else if (result == GMDEV_MAP_TOKEN_MISSING) out = "GM 未配置：服务端缺少令牌文件。";
    else if (result == GMDEV_MAP_NOT_GM_MODE) out = "GM 模式未开启：请先按 F9 打开 GM 面板并开启 GM 模式。";
    else if (result == GMDEV_MAP_TOO_LARGE) out = "请求过大，已被服务端拒绝。";
    else if (result == GMDEV_MAP_IO_FAILED) out = "服务端读写失败，请重试。";
    else if (result == GMDEV_MAP_FAILED)
    {
        if (body == "BAD_MAP") out = "无效的目标地图：该地图不存在或未配置端口。";
        else if (body == "BAD_COORD") out = "坐标格式错误：X/Y 必须为非负整数。";
        else if (body == "OUT_OF_RANGE") out = "坐标超出目标地图范围：请重新输入 X/Y。";
        else if (body == "BLOCKED") out = "该位置不可行走（障碍物/边界）：请换一个坐标。";
        else if (body == "MAP_DATA") out = "目标地图数据文件不可读，无法校验落点。";
        else if (body == "MAP_NOT_MOVABLE") out = "目标地图不允许直接传送进入（非普通移动地图）。";
        else if (body == "LEVEL_LIMIT") out = "角色等级不满足目标地图的进入限制。";
        else if (body == "MAP_OFFLINE") out = "目标地图服务未启动或不可达：请先启动目标地图服务，或换一个目的地。";
        else if (body == "FAILED") out = "服务端拒绝传送（角色状态/地图服务异常），请重试。";
        else out = "传送失败（服务端返回：" + (body.empty() ? std::string("FAILED") : body) + "）。";
    }
    else out = "传送失败：未知错误（result=" + std::to_string(result) + "）。";
    return out.c_str();
}

// ---- drawing helpers (same GDI-in-order approach as GmDevPanel/GmDevMerc) ----
HFONT g_fontNormal = NULL;
HFONT g_fontBold = NULL;
int g_fontHeight = 0;

void EnsureFonts(int viewHeight)
{
    int fh = -(14 * viewHeight / 720);
    if (fh > -11) fh = -11;
    if (g_fontHeight == fh && g_fontNormal && g_fontBold) return;
    if (g_fontNormal) { DeleteObject(g_fontNormal); g_fontNormal = NULL; }
    if (g_fontBold) { DeleteObject(g_fontBold); g_fontBold = NULL; }
    g_fontHeight = fh;
    g_fontNormal = CreateFontA(fh, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontBold = CreateFontA(fh, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
}

void FillL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF c)
{
    if (!v.valid()) return;
    int x0 = (int)((long)lx * v.width / 1280);
    int y0 = (int)((long)ly * v.height / 720);
    int x1 = (int)((long)(lx + lw) * v.width / 1280);
    int y1 = (int)((long)(ly + lh) * v.height / 720);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > v.width) x1 = v.width;
    if (y1 > v.height) y1 = v.height;
    if (x1 <= x0 || y1 <= y0) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    HBRUSH br = CreateSolidBrush(c);
    if (!br) return;
    RECT r;
    r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void BoxL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF fill, COLORREF border)
{
    const int bw = (v.width > 1280) ? 2 : 1;
    FillL(v, lx, ly, lw, lh, border);
    if (lw > bw * 2 && lh > bw * 2)
        FillL(v, lx + bw, ly + bw, lw - bw * 2, lh - bw * 2, fill);
}

void TextL(HDC hdc, const drt::RGB565View &v, int lx, int ly, const char *text, COLORREF color, bool bold = false)
{
    if (!hdc || !text || !text[0]) return;
    int x = (int)((long)lx * v.width / 1280);
    int y = (int)((long)ly * v.height / 720);
    HFONT f = bold ? g_fontBold : g_fontNormal;
    HFONT old = f ? (HFONT)SelectObject(hdc, f) : NULL;
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, x, y, text, (int)strlen(text));
    if (old) SelectObject(hdc, old);
}

// Split a GBK/ASCII string into display units (one ASCII byte or a 2-byte GBK char).
void SplitUnits(const std::string &s, std::vector<std::string> &units)
{
    units.clear();
    size_t i = 0;
    while (i < s.size())
    {
        if (i + 1 < s.size() && (unsigned char)s[i] >= 0x81)
        {
            units.push_back(s.substr(i, 2));
            i += 2;
        }
        else
        {
            units.push_back(s.substr(i, 1));
            i += 1;
        }
    }
}

int TextWidthPx(HDC hdc, const std::string &s)
{
    if (!hdc || s.empty()) return 0;
    SIZE sz;
    sz.cx = 0; sz.cy = 0;
    if (GetTextExtentPoint32A(hdc, s.c_str(), (int)s.size(), &sz)) return (int)sz.cx;
    return (int)s.size() * 7;
}

// Wraps text to maxWidth logical pixels (at 1280 logical scale) and draws up to
// maxLines lines.  Returns the next y after the last line.
int DrawWrapped(HDC hdc, const drt::RGB565View &v, int lx, int ly, int maxLogicalW,
                int maxLines, const std::string &text, COLORREF color)
{
    HFONT oldFont = g_fontNormal ? (HFONT)SelectObject(hdc, g_fontNormal) : NULL;
    std::vector<std::string> units;
    SplitUnits(text, units);
    std::string line;
    int lineY = ly;
    int lines = 0;
    for (size_t i = 0; i < units.size() && lines < maxLines; ++i)
    {
        const std::string &u = units[i];
        if (u == "\n")
        {
            TextL(hdc, v, lx, lineY, line.c_str(), color);
            line.clear();
            lineY += 18;
            ++lines;
            continue;
        }
        std::string cand = line + u;
        if (!line.empty() && TextWidthPx(hdc, cand) > maxLogicalW * v.width / 1280)
        {
            TextL(hdc, v, lx, lineY, line.c_str(), color);
            line = u;
            lineY += 18;
            ++lines;
            if (lines >= maxLines) break;
        }
        else
        {
            line = cand;
        }
    }
    if (!line.empty() && lines < maxLines)
    {
        TextL(hdc, v, lx, lineY, line.c_str(), color);
        lineY += 18;
        ++lines;
    }
    if (oldFont) SelectObject(hdc, oldFont);
    return lineY;
}

} // namespace

// ---- public API ------------------------------------------------------------

bool GmDevTeleportVisible()
{
    return g_open;
}

void GmDevTeleportOpen()
{
    if (!Hero || !Hero->name[0]) return;
    if (GmDevTeleportVisible()) return;
    g_open = true;
    g_search.clear();
    g_freshSearch = false;
    g_focus = kFocusNone;
    g_scroll = 0;
    g_confirm = false;
    g_pending = false;
    g_crossOk = false;
    g_closeAt = 0;
    g_pressed = kHitNone;
    g_hover = kHitNone;
    g_openMap = MapName;
    g_targetMap.clear();
    g_openAt = GetTickCount();
    g_dimSel = -1;
    int sel = (MapNumber >= 0 && MapNumber < MAX_MAP_ && MapInfo[MapNumber].mapfile[0]) ? MapNumber : 0;
    g_sel = sel;
    EnsureDims();
    int hx = Hero->position.x, hy = Hero->position.y;
    if (hx < 0) hx = 0;
    if (hy < 0) hy = 0;
    snprintf(g_x, sizeof(g_x), "%d", hx);
    snprintf(g_y, sizeof(g_y), "%d", hy);
    g_freshX = g_freshY = false;
    EnsureVisible(g_sel);
    if (!TokenReady())
        SetMsg("提示：当前 GM 模式未开启。可先浏览地图/坐标，但发送前请按 F9 打开 GM 面板并开启 GM 模式，否则服务端会拒绝。", 3);
    else
        SetMsg("选择左侧目标地图 + 输入 X/Y（或点快捷目的地），点击「确认传送」后再次点击执行。", 0);
    Trace("open current=%s(%d,%d) sel=%s", MapName, hx, hy, MapInfo[g_sel].mapfile);
}

void GmDevTeleportClose()
{
    if (!g_open) return;
    g_open = false;
    g_pending = false;
    g_confirm = false;
    g_focus = kFocusNone;
    if (g_pressed != kHitNone) ReleaseCapture();
    g_pressed = kHitNone;
    g_hover = kHitNone;
    Trace("close");
}

bool GmDevTeleportMouse(UINT message, int lx, int ly)
{
    if (!g_open) return false;
    if (!Hero || !Hero->name[0]) { GmDevTeleportClose(); return false; }
    // The click that opened the overlay (F9 panel button) must not also hit a
    // list row / button in the overlay.  Swallow mouse input for a short guard
    // window after opening (covers both the direct click and any duplicated
    // mouse-up the game's polling path can produce).
    if ((DWORD)(GetTickCount() - g_openAt) < 350)
    {
        g_pressed = kHitNone;
        g_hover = kHitNone;
        return true;
    }
    const int hit = HitTest(lx, ly);
    if (message == WM_MOUSEMOVE)
    {
        g_hover = hit;
        return true;
    }
    if (message == WM_LBUTTONDOWN)
    {
        g_pressed = hit;
        if (hit != kHitNone) SetCapture(g_hwndMain);
        return true;
    }
    if (message == WM_LBUTTONUP)
    {
        const int pressed = g_pressed;
        g_pressed = kHitNone;
        if (pressed != kHitNone) ReleaseCapture();
        if (pressed != kHitNone && pressed == hit) HandleClick(pressed);
        return true;
    }
    // Consume all other mouse events (right click, double click) while open.
    return true;
}

bool GmDevTeleportOnWheel(short delta)
{
    if (!g_open) return false;
    g_scroll += (delta > 0) ? -3 : 3;
    ClampScroll();
    return true;
}

bool GmDevTeleportOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    if (!g_open) return false;
    const bool isRepeat = (lParam & (1L << 30)) != 0;
    if (wParam == VK_F9)
    {
        if (!isRepeat) GmDevTeleportClose();
        return true;
    }
    if (wParam == VK_ESCAPE)
    {
        if (isRepeat) return true;
        if (g_confirm)
        {
            g_confirm = false;
            SetMsg("已取消确认。可修改目标/坐标，或重新点击「确认传送」。", 0);
        }
        else
        {
            GmDevTeleportClose();
        }
        return true;
    }

    if (g_focus == kFocusSearch)
    {
        if (wParam == VK_BACK)
        {
            if (g_freshSearch) { g_search.clear(); g_freshSearch = false; }
            else if (!g_search.empty()) g_search.erase(g_search.size() - 1);
            NormalizeSelectionToFilter();
            g_confirm = false;
            return true;
        }
        if (wParam == VK_RETURN) { SetFocus(kFocusNone); return true; }
        if (wParam == VK_TAB) { SetFocus(kFocusX); return true; }
        if (wParam == VK_UP) { MoveSelection(-1); return true; }
        if (wParam == VK_DOWN) { MoveSelection(1); return true; }
        if (wParam == VK_PRIOR) { MoveSelection(-kVisibleRows); return true; }
        if (wParam == VK_NEXT) { MoveSelection(kVisibleRows); return true; }
        if (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9) { AppendSearchChar((char)('0' + (wParam - VK_NUMPAD0))); return true; }
        if (wParam >= 0x20 && wParam <= 0x7E)
        {
            AppendSearchChar((char)wParam);
        }
        return true;
    }

    if (g_focus == kFocusX || g_focus == kFocusY)
    {
        char *buf = (g_focus == kFocusX) ? g_x : g_y;
        bool &fresh = (g_focus == kFocusX) ? g_freshX : g_freshY;
        if (wParam == VK_BACK) { BackspaceCoord(buf, fresh); return true; }
        if (wParam == VK_RETURN) { SetFocus(kFocusNone); OnConfirmButton(); return true; }
        if (wParam == VK_TAB) { SetFocus(g_focus == kFocusX ? kFocusY : kFocusSearch); return true; }
        if (wParam >= '0' && wParam <= '9')
        {
            if (AppendCoordChar(buf, 8, fresh, (char)wParam)) ResetAfterEdit();
            return true;
        }
        if (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9)
        {
            if (AppendCoordChar(buf, 8, fresh, (char)('0' + (wParam - VK_NUMPAD0)))) ResetAfterEdit();
            return true;
        }
        return true;
    }

    switch (wParam)
    {
    case VK_UP: MoveSelection(-1); return true;
    case VK_DOWN: MoveSelection(1); return true;
    case VK_PRIOR: MoveSelection(-kVisibleRows); return true;
    case VK_NEXT: MoveSelection(kVisibleRows); return true;
    // NOTE: do not bind VK_HOME / VK_END here.  While the legacy chat input is
    // active (chat=1; it stays active after entering the world) the game keeps
    // re-posting VK_END key-down messages to the main window; binding it made
    // the list jump to the last map every frame.  Arrow/PgUp/PgDn/wheel cover
    // navigation and remain insensitive to that synthetic key.
    case VK_TAB: SetFocus(kFocusSearch); return true;
    case VK_RETURN: OnConfirmButton(); return true;
    default: break;
    }
    // Modal while open: swallow every other key so the game/map editor never
    // acts on it (chat, quick slots, F10 etc. resume after close).
    return true;
}

void GmDevTeleportTick()
{
    if (!g_open) return;
    if (!Hero || !Hero->name[0]) { GmDevTeleportClose(); return; }
    const DWORD now = GetTickCount();
    if (g_pending && (DWORD)(now - g_pendingAt) > 5000)
    {
        g_pending = false;
        SetMsg("服务端回执超时（5 秒）：请检查 GM 模式是否已开启、服务端是否为新版；角色未移动，可重试。", 1);
        return;
    }
    // The map really changed (cross-map accepted): close the overlay on the new map.
    if (MapName[0] && g_openMap != MapName)
    {
        Trace("map changed %s -> %s, closing", g_openMap.c_str(), MapName);
        GmDevTeleportClose();
        return;
    }
    if (!g_pending && g_crossOk && (DWORD)(now - g_okAt) > 4000)
    {
        g_crossOk = false;
        SetMsg("地图切换未完成（目标地图服务不可达/下线），角色仍在当前地图；请重试或换一个目的地。", 1);
        return;
    }
    if (g_closeAt && (DWORD)(now - g_closeAt) < 0x80000000u)
    {
        g_closeAt = 0;
        GmDevTeleportClose();
    }
}

bool GmDevTeleportOnAck(const unsigned char *data, int size)
{
    if (!data || size < (int)sizeof(GmDevMapAckHeader)) return false;
    GmDevMapAckHeader ack;
    memcpy(&ack, data, sizeof(ack));
    if (ack.magic != GMDEV_MAP_ACK_MAGIC || ack.version != GMDEV_MAP_VERSION) return false;
    if (ack.op != GMDEV_MAP_OP_TELEPORT) return false;
    if (!g_pending || ack.nonce != g_nonce) return false;
    if (ack.dataLen > GMDEV_MAP_MAX_DATA || size != (int)sizeof(ack) + (int)ack.dataLen) return false;
    std::string body;
    if (ack.dataLen) body.assign((const char *)(data + sizeof(ack)), (size_t)ack.dataLen);
    g_pending = false;
    Trace("ack result=%d body=%s target=%s", ack.result, body.c_str(), g_targetMap.c_str());
    if (ack.result == GMDEV_MAP_OK)
    {
        if (g_targetMap == std::string(MapName))
        {
            // Same-map MovePc already applied; close shortly so the result is readable.
            char msg[260];
            snprintf(msg, sizeof(msg), "传送成功：已到达 %s（%s）坐标 (%s,%s)。", MapInfo[g_sel].mapname,
                     MapInfo[g_sel].mapfile, g_x, g_y);
            SetMsg(msg, 2);
            g_crossOk = false;
            g_closeAt = GetTickCount() + 800;
        }
        else
        {
            char msg[320];
            snprintf(msg, sizeof(msg), "传送已受理：正在切换到 %s（%s）坐标 (%s,%s)… 等待地图加载，成功后此窗口自动关闭。",
                     MapInfo[g_sel].mapname, MapInfo[g_sel].mapfile, g_x, g_y);
            SetMsg(msg, 2);
            g_crossOk = true;
            g_okAt = GetTickCount();
        }
    }
    else
    {
        g_crossOk = false;
        SetMsg(AckChinese(ack.result, body), 1);
    }
    return true;
}

void GmDevTeleportRender()
{
    if (!g_open || !Hero || !Hero->name[0]) return;
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    EnsureFonts(view.height);
    GdiFlush();
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SetROP2(hdc, R2_COPYPEN);
    SelectClipRgn(hdc, NULL);

    const COLORREF cBg = RGB(24, 29, 36);
    const COLORREF cBg2 = RGB(32, 38, 48);
    const COLORREF cTitle = RGB(66, 48, 28);
    const COLORREF cBorder = RGB(196, 160, 92);
    const COLORREF cGold = RGB(236, 208, 144);
    const COLORREF cText = RGB(232, 232, 226);
    const COLORREF cDim = RGB(154, 158, 164);
    const COLORREF cGreen = RGB(130, 226, 150);
    const COLORREF cRed = RGB(244, 140, 126);
    const COLORREF cAmber = RGB(246, 198, 110);
    const COLORREF cBtn = RGB(58, 48, 32);
    const COLORREF cBtnHot = RGB(90, 72, 46);
    const COLORREF cRow = RGB(34, 40, 48);
    const COLORREF cRowHover = RGB(48, 56, 68);
    const COLORREF cRowSel = RGB(78, 64, 38);

    // Shadow + panel.
    FillL(view, kPX + 6, kPY + 6, kPW, kPH, RGB(8, 10, 14));
    BoxL(view, kPX, kPY, kPW, kPH, cBg, cBorder);

    // Title bar.
    FillL(view, kPX + 1, kPY + 1, kPW - 2, 31, cTitle);
    FillL(view, kPX + 1, kPY + 31, kPW - 2, 1, cBorder);
    TextL(hdc, view, kPX + 16, kPY + 7, "GM 地图传送", cGold, true);
    TextL(hdc, view, kPX + 140, kPY + 8, "选择目标地图 + 坐标 → 确认传送（仅 GM 模式；全部写审计）", cDim);
    {
        const bool hot = (g_hover == kHitClose || g_hover == kHitCloseBtn);
        BoxL(view, kPX + kPW - 34, kPY + 6, 24, 20, hot ? RGB(120, 60, 48) : RGB(52, 44, 34), cBorder);
        TextL(hdc, view, kPX + kPW - 28, kPY + 8, "X", hot ? cText : cGold, true);
    }

    // Current character / map / coords.
    {
        char cur[300];
        snprintf(cur, sizeof(cur), "角色：%s    当前地图：%s（%s）    坐标：(%d,%d)", Hero->name,
                 MapNumberName[0] ? MapNumberName : "-", MapName,
                 (int)Hero->position.x, (int)Hero->position.y);
        TextL(hdc, view, kPX + 22, kPY + 42, cur, cText);
    }

    // Search row.
    TextL(hdc, view, kPX + 22, kPY + 68, "搜索地图：", cDim);
    {
        const bool focus = (g_focus == kFocusSearch);
        BoxL(view, kPX + 72, kPY + 63, 350, 28, focus ? RGB(46, 54, 66) : cBg2, focus ? cGold : cBorder);
        std::string shown = g_search;
        if (focus) shown += "_";
        if (shown.empty()) shown = "输入地图 ID 或英文名（如 19 / RENES / SCHOLIUM）";
        TextL(hdc, view, kPX + 82, kPY + 68, shown.c_str(), g_search.empty() && !focus ? cDim : cText);
    }
    TextL(hdc, view, kPX + 434, kPY + 68, "↑↓/PgUp/PgDn/滚轮 滚动 · Tab 切换输入", cDim);

    // Count row.
    {
        std::vector<int> f;
        BuildFilter(f);
        char cnt[220];
        const int total = MapCount();
        snprintf(cnt, sizeof(cnt), "共 %d 张地图 · 匹配 %d 张 · 可见行 %d-%d（共 %d 行） · 当前 #%d",
                 total, (int)f.size(),
                 f.empty() ? 0 : g_scroll + 1,
                 f.empty() ? 0 : (g_scroll + kVisibleRows > (int)f.size() ? (int)f.size() : g_scroll + kVisibleRows),
                 (int)f.size(), g_sel);
        TextL(hdc, view, kPX + 22, kPY + 98, cnt, cDim);
    }

    // Map list.
    BoxL(view, kListX, kListY, kListW, kListH, cBg2, cBorder);
    {
        std::vector<int> f;
        BuildFilter(f);
        const int top = kListY + 4;
        for (int row = 0; row < kVisibleRows; ++row)
        {
            const int fi = g_scroll + row;
            if (fi < 0 || fi >= (int)f.size()) break;
            const int mi = f[fi];
            const int y = top + row * kRowH;
            const bool sel = (mi == g_sel);
            const bool hot = (g_hover == kHitRowBase + fi || g_pressed == kHitRowBase + fi);
            if (sel) FillL(view, kListX + 2, y, kListW - 14, kRowH - 1, cRowSel);
            else if (hot) FillL(view, kListX + 2, y, kListW - 14, kRowH - 1, cRowHover);
            char rowText[220];
            const bool isCur = (mi == MapNumber);
            snprintf(rowText, sizeof(rowText), "#%d  %s  [%s]%s", mi, MapInfo[mi].mapname,
                     MapInfo[mi].mapfile, isCur ? " (当前)" : "");
            TextL(hdc, view, kListX + 10, y + 2, rowText, sel ? cGold : cText, sel);
        }
        // Scrollbar.
        const int sbX = kListX + kListW - 11;
        const int sbY = kListY + 5, sbH = kListH - 10;
        FillL(view, sbX, sbY, 7, sbH, RGB(44, 50, 60));
        if (!f.empty())
        {
            int thumbH = sbH * kVisibleRows / (int)f.size();
            if (thumbH < 24) thumbH = 24;
            int maxScroll = (int)f.size() - kVisibleRows;
            int thumbY = sbY;
            if (maxScroll > 0) thumbY = sbY + (sbH - thumbH) * g_scroll / maxScroll;
            FillL(view, sbX, thumbY, 7, thumbH, cGold);
        }
        if (f.empty())
            TextL(hdc, view, kListX + 16, kListY + 16, "没有匹配的地图：请修改搜索关键字（ID 或英文名）。", cDim);
    }

    // Right column: target summary.
    EnsureDims();
    TextL(hdc, view, kRx, kPY + 118, "目标地图", cDim);
    {
        char t[260];
        if (g_sel >= 0 && g_sel < MAX_MAP_ && MapInfo[g_sel].mapfile[0])
        {
            snprintf(t, sizeof(t), "#%d  %s", g_sel, MapInfo[g_sel].mapname);
            TextL(hdc, view, kRx, kPY + 138, t, cGold, true);
            snprintf(t, sizeof(t), "mapfile: %s   尺寸: %d×%d   端口: %d", MapInfo[g_sel].mapfile,
                     g_dimW, g_dimH, MapInfo[g_sel].port);
            TextL(hdc, view, kRx, kPY + 158, t, cText);
        }
        else
        {
            TextL(hdc, view, kRx, kPY + 138, "（未选择地图）", cRed);
        }
    }

    // Coordinate inputs.
    TextL(hdc, view, kRx, kPY + 188, "目标坐标（tile）：", cDim);
    {
        const bool fx = (g_focus == kFocusX);
        const bool fy = (g_focus == kFocusY);
        TextL(hdc, view, kRx + 2, kPY + 212, "X", cText);
        BoxL(view, kRx + 18, kPY + 207, 86, 28, fx ? RGB(46, 54, 66) : cBg2, fx ? cGold : cBorder);
        std::string sx = g_x;
        if (fx) sx += "_";
        TextL(hdc, view, kRx + 28, kPY + 212, sx.c_str(), cText, true);
        TextL(hdc, view, kRx + 122, kPY + 212, "Y", cText);
        BoxL(view, kRx + 140, kPY + 207, 86, 28, fy ? RGB(46, 54, 66) : cBg2, fy ? cGold : cBorder);
        std::string sy = g_y;
        if (fy) sy += "_";
        TextL(hdc, view, kRx + 150, kPY + 212, sy.c_str(), cText, true);
        const std::string rangeHint = "(0.." + std::to_string(g_dimW > 0 ? g_dimW - 1 : 0) + ",0.." +
              std::to_string(g_dimH > 0 ? g_dimH - 1 : 0) + ")";
        TextL(hdc, view, kRx + 236, kPY + 212, rangeHint.c_str(), cDim);
    }
    TextL(hdc, view, kRx, kPY + 242, "Tab 切换 搜索/X/Y；Enter 确认；数字键输入", cDim);

    // Quick destinations.
    TextL(hdc, view, kRx, kPY + 266, "快捷目的地（点击自动填地图+坐标）", cDim);
    for (int i = 0; i < kQuickCount; ++i)
    {
        const Rect r = QuickRect(i);
        const bool hot = (g_hover == kHitQuickBase + i || g_pressed == kHitQuickBase + i);
        BoxL(view, r.x, r.y, r.w, r.h, hot ? cBtnHot : cRow, cBorder);
        TextL(hdc, view, r.x + 10, r.y + 4, kQuick[i].label, cGold, true);
    }

    // Status / error / confirmation area: up to 5 wrapped lines.
    {
        COLORREF mc = cText;
        if (g_msgKind == 1) mc = cRed;
        else if (g_msgKind == 2) mc = cGreen;
        else if (g_msgKind == 3) mc = cAmber;
        if (g_msg.empty()) mc = cDim;
        const std::string shown = g_msg.empty() ? std::string("就绪：请选择目标并点击「确认传送」。") : g_msg;
        DrawWrapped(hdc, view, kRx, kPY + 388, kRightW, 5, shown, mc);
    }

    // Bottom buttons.
    {
        const bool pend = g_pending;
        const bool hotC = (g_hover == kHitConfirm || g_pressed == kHitConfirm);
        const bool hotX = (g_hover == kHitCloseBtn || g_hover == kHitClose);
        const int by = kPY + kPH - 56;
        BoxL(view, kRx, by, 118, 32, hotX ? cBtnHot : cBtn, cBorder);
        TextL(hdc, view, kRx + 38, by + 8, "关闭", cGold, true);
        COLORREF fill = g_confirm ? RGB(38, 82, 52) : cBtn;
        if (pend) fill = RGB(74, 62, 32);
        if (hotC && !pend) fill = (g_confirm ? RGB(50, 100, 64) : cBtnHot);
        BoxL(view, kRx + 132, by, 192, 32, fill, g_confirm ? cGreen : cBorder);
        const char *label = pend ? "传送中…等待回执" : (g_confirm ? "确认传送（再次点击）" : "确认传送");
        TextL(hdc, view, kRx + 132 + 22, by + 8, label,
              pend ? cAmber : (g_confirm ? cGreen : cGold), true);
    }

    // Footer hint.
    TextL(hdc, view, kPX + 22, kPY + kPH - 18,
          "F9 / Esc 关闭 · ↑↓ PgUp PgDn 选图 · 滚轮滚动 · 跨图需目标地图服务在线 · 所有传送写 GM 审计（who/from/to/result）",
          cDim);

    GdiFlush();
    DRT_ReleaseGDI(hdc);
}

#endif // GM_DEV_BUILD
