// GmDevMap.cpp -- M4a in-game GM map editor (GM_DEV_BUILD only).
//
// Editor model: server-authoritative overlay.  On entering (F10) the client
// pulls the overlay text (attrs / tile overrides / warps / opaque visual-object
// commands) in <=2048-byte chunks, reloads its untouched base map via
// MapReadFile() and applies the overlay to TileMap/Mo[].  Edits are sent over
// the token-HMAC CMD_GM_DEV_MAP channel; after each ACK the client re-syncs.
// The shared client map/object assets are never written.
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <windows.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <stdlib.h>
#include <ctype.h>
#include <map>
#include <vector>
#include <string>
#include "GmDevMap.h"
#include "GmDevConfig.h"
#include "GmDevSelf.h"
#include "GmDevPanel.h"
#include "dragon.h"
#include "map.h"
#include "char.h"
#include "object.h"
#include "Network2.h"
#include "Menu.h"
#include "WideStartUi.h"
#include "RGB565Target.h"
#include "../../Library/Shared/GmDevSelfProtocol.h"
#include "../../Library/Shared/GmDevMapProtocol.h"

namespace {

const int kMaxDim = 720;
const int kAttrDont = 1, kAttrNoBattle = 2, kAttrCanMatch = 4, kAttrNoAttack = 8, kAttrNoMagic = 16;

enum MapMode { MODE_ATTR = 0, MODE_TILE = 1, MODE_OBJ = 2, MODE_WARP = 3, MODE_COUNT = 4 };
static const char *kModeName[MODE_COUNT] = { "属性", "地块", "物件", "传送点" };

// editable attribute groups (bits in server overlay mask)
static const unsigned char kLayerBit[5] = { 1, 8, 16, 2, 4 };
static const char *kLayerShort[5] = { "禁行", "禁攻", "禁魔", "原禁战", "决斗区" };
static const COLORREF kLayerColor[5] = {
    RGB(255, 74, 64), RGB(255, 158, 44), RGB(196, 110, 255), RGB(242, 216, 76), RGB(72, 214, 230)
};
static const int kLayerHatch[5] = { HS_BDIAGONAL, HS_FDIAGONAL, HS_CROSS, HS_HORIZONTAL, HS_VERTICAL };

struct WarpRec { int id, x, y, w, h, tx, ty; std::string map, name; };
struct TargetPreset { const char *map; int x, y; };
static const TargetPreset kPresets[3] = {
    { "MA-IN", 216, 65 },
    { "RENES_C", 222, 208 },
    { "BARANTAN", 410, 176 }
};

bool g_active = false;
int g_mode = MODE_ATTR;
int g_layer = 0;
int g_brush = 3;
int g_targetPreset = 0;
bool g_targetCustom = false;
char g_targetMap[40] = "MA-IN";
int g_targetX = 216, g_targetY = 65;
int g_tileSrcX = -1, g_tileSrcY = -1;
int g_cursorX = -1, g_cursorY = -1;
int g_dragBtn = 0; // 1 left, 2 right
int g_dragSx = 0, g_dragSy = 0, g_dragEx = 0, g_dragEy = 0;
int g_selObj = -1;
int g_selWarp = -1;
char g_enterMap[40] = {0};
LPCHARACTER g_enterHero = NULL;
int g_enterMapEpoch = 0;
DWORD g_hotkeyGuardUntil = 0;
static int g_menuPendingRevert = 0;

std::map<int, unsigned char> g_attr;
std::map<int, unsigned long long> g_tiles;
std::vector<WarpRec> g_warps;
std::vector<std::string> g_objLines;
unsigned char g_noAttack[kMaxDim][kMaxDim];
unsigned char g_noMagic[kMaxDim][kMaxDim];

std::vector<MAPOBJECT> g_baseMo;
int g_baseObjCount = 0;
std::string g_baseObjMap;
LPCHARACTER g_baseObjHero = NULL;
bool g_baseObjValid = false;

bool g_pending = false;
unsigned int g_pendingNonce = 0, g_pendingOp = 0, g_pendingSeq = 0;
DWORD g_pendingAt = 0;
bool g_syncing = false;
bool g_syncComplete = false;
bool g_wantResync = false;
DWORD g_lastSyncTry = 0;
std::string g_syncBuf;
unsigned int g_syncTotal = 0;
std::string g_status = "按 F10 进入地图编辑";
DWORD g_statusAt = 0;
unsigned int g_nonceCounter = 0;

void Trace(const char *fmt, ...)
{
    char buf[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    WideTrace("GM_MAP", buf);
}

void SetStatus(const char *fmt, ...)
{
    char buf[240];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    g_status = buf;
    g_statusAt = GetTickCount();
}

int ClampInt(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }

unsigned int NextNonce()
{
    ++g_nonceCounter;
    unsigned int n = (unsigned int)(GetTickCount() * 2654435761u) ^
                     (g_nonceCounter * 2246822519u) ^ ((unsigned int)GetCurrentProcessId() << 16);
    LARGE_INTEGER qpc;
    if (QueryPerformanceCounter(&qpc)) n ^= (unsigned int)(qpc.QuadPart ^ (qpc.QuadPart >> 32));
    if (n == 0) n = 0x4D415001u;
    return n;
}

int MapW() { return g_Map.file.wWidth; }
int MapH() { return g_Map.file.wHeight; }

bool TokenReady()
{
    const GmDevConfig &cfg = GmDevGetConfig();
    return cfg.loaded && cfg.gmEnabled && cfg.hasToken && !cfg.token.empty() &&
           GmDevSelfGet().gmMode == 1;
}

bool InMap(int x, int y) { return x >= 0 && y >= 0 && x < MapW() && y < MapH(); }

// ---- overlay effective attributes -------------------------------------------
unsigned char EffectiveMask(int x, int y)
{
    if (!InMap(x, y)) return 0;
    const int idx = y * MapW() + x;
    std::map<int, unsigned char>::const_iterator it = g_attr.find(idx);
    if (it != g_attr.end()) return it->second;
    const TILE &t = TileMap[x][y];
    unsigned char m = 0;
    if (t.attr_dont) m |= 1;
    if (t.attr_no_battle) m |= 2;
    if (t.canmatch) m |= 4;
    if (x < kMaxDim && y < kMaxDim)
    {
        if (g_noAttack[x][y]) m |= 8;
        if (g_noMagic[x][y]) m |= 16;
    }
    return m;
}

void ResetMasks()
{
    memset(g_noAttack, 0, sizeof(g_noAttack));
    memset(g_noMagic, 0, sizeof(g_noMagic));
}

// ---- drawing helpers (GDI on the existing D3D/DDraw RGB565 back buffer) -----
HFONT g_font = NULL, g_fontBold = NULL;
int g_fontH = 0;

void EnsureFonts(int vh)
{
    int h = -(15 * vh / 720);
    if (h > -11) h = -11;
    if (g_fontH == h && g_font && g_fontBold) return;
    if (g_font) DeleteObject(g_font);
    if (g_fontBold) DeleteObject(g_fontBold);
    g_fontH = h;
    g_font = CreateFontW(h, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                         OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                         DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
    g_fontBold = CreateFontW(h, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                             OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
                             DEFAULT_PITCH | FF_SWISS, L"Microsoft YaHei");
}

void FillHud(int lx, int ly, int lw, int lh, COLORREF c)
{
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    int x0 = (int)((long)lx * v.width / 1280), y0 = (int)((long)ly * v.height / 720);
    int x1 = (int)((long)(lx + lw) * v.width / 1280), y1 = (int)((long)(ly + lh) * v.height / 720);
    x0 = ClampInt(x0, 0, v.width); x1 = ClampInt(x1, 0, v.width);
    y0 = ClampInt(y0, 0, v.height); y1 = ClampInt(y1, 0, v.height);
    if (x1 <= x0 || y1 <= y0) return;
    HBRUSH br = CreateSolidBrush(c);
    if (!br) return;
    RECT r; r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void TextHud(HDC hdc, const drt::RGB565View &v, int lx, int ly, const char *u8, COLORREF c, bool bold)
{
    if (!hdc || !u8 || !u8[0]) return;
    wchar_t wbuf[512];
    int n = MultiByteToWideChar(CP_ACP, 0, u8, -1, wbuf, 511);
    if (n <= 0) return;
    int x = (int)((long)lx * v.width / 1280), y = (int)((long)ly * v.height / 720);
    HFONT f = bold ? g_fontBold : g_font;
    HFONT old = f ? (HFONT)SelectObject(hdc, f) : NULL;
    SetTextColor(hdc, c);
    SetBkMode(hdc, TRANSPARENT);
    TextOutW(hdc, x, y, wbuf, n - 1);
    if (old) SelectObject(hdc, old);
}

void FillWorld(int x, int y, int w, int h, COLORREF c)
{
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    int x0 = ClampInt(x, 0, v.width), y0 = ClampInt(y, 0, v.height);
    int x1 = ClampInt(x + w, 0, v.width), y1 = ClampInt(y + h, 0, v.height);
    if (x1 <= x0 || y1 <= y0) return;
    HBRUSH br = CreateSolidBrush(c);
    if (!br) return;
    RECT r; r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void HatchedWorld(int x, int y, int w, int h, COLORREF c, int style)
{
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    int x0 = ClampInt(x, 0, v.width), y0 = ClampInt(y, 0, v.height);
    int x1 = ClampInt(x + w, 0, v.width), y1 = ClampInt(y + h, 0, v.height);
    if (x1 <= x0 || y1 <= y0) return;
    HBRUSH br = CreateHatchBrush(style, c);
    if (!br) return;
    int oldBk = SetBkMode(hdc, TRANSPARENT);
    COLORREF oldTc = SetTextColor(hdc, c);
    HGDIOBJ oldBr = SelectObject(hdc, br);
    RECT r; r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
    FillRect(hdc, &r, br);
    SelectObject(hdc, oldBr);
    SetTextColor(hdc, oldTc);
    SetBkMode(hdc, oldBk);
    DeleteObject(br);
}

void FrameWorld(int x, int y, int w, int h, int thickness, COLORREF c)
{
    FillWorld(x, y, w, thickness, c);
    FillWorld(x, y + h - thickness, w, thickness, c);
    FillWorld(x, y, thickness, h, c);
    FillWorld(x + w - thickness, y, thickness, h, c);
}

void WorldToTile(int lx, int ly, int &tx, int &ty)
{
    tx = (lx + Mapx) / TILE_SIZE;
    ty = (ly + Mapy) / TILE_SIZE;
}

// ---- base/overlay application ------------------------------------------------
void ClearObjectBase()
{
    g_baseMo.clear();
    g_baseObjCount = 0;
    g_baseObjValid = false;
    g_baseObjHero = NULL;
    g_baseObjMap.clear();
}

void ClearOverlayState()
{
    g_attr.clear();
    g_tiles.clear();
    g_warps.clear();
    g_objLines.clear();
    ResetMasks();
    g_selObj = -1;
    g_selWarp = -1;
    g_syncBuf.clear();
    g_syncTotal = 0;
    g_syncing = false;
    g_syncComplete = false;
}

void CaptureBaseObjects()
{
    if (g_baseObjValid && g_baseObjHero == Hero && g_baseObjMap == MapName) return;
    g_baseMo.clear();
    g_baseObjCount = (int)TotalMapObject;
    if (g_baseObjCount < 0) g_baseObjCount = 0;
    if (g_baseObjCount > MAX_MAPOBJECT_) g_baseObjCount = MAX_MAPOBJECT_;
    g_baseMo.resize((size_t)g_baseObjCount);
    for (int i = 0; i < g_baseObjCount; ++i) g_baseMo[i] = Mo[i];
    g_baseObjHero = Hero;
    g_baseObjMap = MapName;
    g_baseObjValid = true;
}

bool ParseInt(const std::string &s, int &v)
{
    if (s.empty()) return false;
    char *e = NULL;
    long x = strtol(s.c_str(), &e, 10);
    if (!e || *e != '\0') return false;
    v = (int)x; return true;
}

bool ParseHex16(const std::string &s, unsigned long long &v)
{
    if (s.size() != 16) return false;
    v = 0;
    for (size_t i = 0; i < 16; ++i)
    {
        int c = tolower((unsigned char)s[i]);
        int d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1);
        if (d < 0) return false;
        v = (v << 4) | (unsigned long long)d;
    }
    return true;
}

TILE TileFromBits(unsigned long long v)
{
    TILE t; memset(&t, 0, sizeof(t)); memcpy(&t, &v, 8); return t;
}

void ReplayObjectOps()
{
    for (size_t k = 0; k < g_objLines.size(); ++k)
    {
        const std::string &line = g_objLines[k];
        char cmd = line.empty() ? '?' : line[0];
        int a = 0, b = 0, c = 0;
        if (cmd == 'D')
        {
            if (sscanf(line.c_str(), "%*c %d", &a) != 1) continue;
            if (a >= 0 && a < (int)TotalMapObject)
            {
                for (int i = a; i + 1 < (int)TotalMapObject; ++i) Mo[i] = Mo[i + 1];
                TotalMapObject--;
            }
            continue;
        }
        if (sscanf(line.c_str(), "%*c %d %d %d", &a, &b, &c) < 3) continue;
        if (cmd == 'M')
        {
            if (a >= 0 && a < (int)TotalMapObject) { Mo[a].x = b; Mo[a].y = c; }
        }
        else if (cmd == 'C')
        {
            if (a >= 0 && a < (int)TotalMapObject && TotalMapObject < MAX_MAPOBJECT_)
            {
                Mo[TotalMapObject] = Mo[a];
                Mo[TotalMapObject].x = b;
                Mo[TotalMapObject].y = c;
                TotalMapObject++;
            }
        }
    }
}

bool ResetRuntimeFromBase()
{
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/map/%s.map", GetCurrentWorkingDirectory(), MapName);
    if (!MapReadFile(&g_Map.file, path)) return false;
    const int w = MapW(), h = MapH();
    if (w <= 0 || h <= 0 || w > kMaxDim || h > kMaxDim) return false;
    for (int y = 0; y < h; ++y)
    for (int x = 0; x < w; ++x)
    {
        TileMap[x][y].show_roof = 0;
        TileMap[x][y].occupied = 0;
    }
    ResetMasks();
    if (g_baseObjValid)
    {
        TotalMapObject = (WORD)g_baseObjCount;
        for (int i = 0; i < g_baseObjCount; ++i) Mo[i] = g_baseMo[i];
    }
    for (std::map<int, unsigned long long>::const_iterator it = g_tiles.begin(); it != g_tiles.end(); ++it)
    {
        int idx = it->first;
        if (idx < 0 || idx >= w * h) continue;
        TileMap[idx % w][idx / w] = TileFromBits(it->second);
    }
    for (std::map<int, unsigned char>::const_iterator it = g_attr.begin(); it != g_attr.end(); ++it)
    {
        int idx = it->first;
        if (idx < 0 || idx >= w * h) continue;
        int x = idx % w, y = idx / w;
        unsigned char m = it->second;
        TileMap[x][y].attr_dont = (m & 1) ? 1 : 0;
        TileMap[x][y].attr_no_battle = (m & 2) ? 1 : 0;
        TileMap[x][y].canmatch = (m & 4) ? 1 : 0;
        g_noAttack[x][y] = (m & 8) ? 1 : 0;
        g_noMagic[x][y] = (m & 16) ? 1 : 0;
    }
    ReplayObjectOps();
    if (g_selObj < 0 || g_selObj >= (int)TotalMapObject || Mo[g_selObj].objectoritem != 0) g_selObj = -1;
    if (g_selWarp < 0 || g_selWarp >= (int)g_warps.size()) g_selWarp = -1;
    return true;
}

bool ParseSyncText(const std::string &text)
{
    g_attr.clear(); g_tiles.clear(); g_warps.clear(); g_objLines.clear();
    const char *p = text.c_str();
    while (*p)
    {
        const char *e = p;
        while (*e && *e != '\n') ++e;
        std::string line(p, (size_t)(e - p));
        if (!line.empty() && line[line.size() - 1] == '\r') line.resize(line.size() - 1);
        p = *e ? e + 1 : e;
        if (line.empty()) continue;
        if (line[0] == 'A' && line.size() > 2)
        {
            int idx = 0, mask = 0;
            if (sscanf(line.c_str(), "A %d %d", &idx, &mask) == 2 && idx >= 0 && idx < kMaxDim * kMaxDim)
                g_attr[idx] = (unsigned char)(mask & 31);
        }
        else if (line[0] == 'T' && line.size() > 2)
        {
            char hx[32] = {0};
            int idx = 0;
            if (sscanf(line.c_str(), "T %d %31s", &idx, hx) == 2)
            {
                unsigned long long bits = 0;
                if (ParseHex16(hx, bits)) g_tiles[idx] = bits;
            }
        }
        else if (line[0] == 'W' && line.size() > 2)
        {
            char mp[64] = {0}, nm[64] = {0};
            WarpRec w;
            if (sscanf(line.c_str(), "W %d %d %d %d %d %63s %d %d %63s",
                       &w.id, &w.x, &w.y, &w.w, &w.h, mp, &w.tx, &w.ty, nm) == 10)
            {
                w.map = mp; w.name = nm;
                if (w.w < 1) w.w = 1; if (w.h < 1) w.h = 1;
                g_warps.push_back(w);
            }
        }
        else if (line[0] == 'O' && line.size() > 2)
        {
            g_objLines.push_back(line.substr(2));
        }
        else if (line[0] == 'E' && line.size() == 1)
        {
            break;
        }
    }
    if (!ResetRuntimeFromBase())
    {
        SetStatus("应用 overlay 失败（MapReadFile 失败）");
        Trace("apply overlay failed: base MapReadFile failed");
        return false;
    }
    return true;
}

void SendSyncChunk(unsigned int offset)
{
    if (g_pending) return;
    const GmDevConfig &cfg = GmDevGetConfig();
    unsigned char buf[sizeof(GmDevMapReqHeader) + GMDEV_MAP_HMAC_SIZE + 8];
    unsigned int nonce = NextNonce();
    unsigned int ts = (unsigned int)time(NULL);
    size_t n = gmdevmap::BuildPacket(GMDEV_MAP_OP_SYNC, nonce, ts, offset, 0, NULL, 0, cfg.token.c_str(), buf, sizeof(buf));
    if (!n) { SetStatus("组包失败"); return; }
    CallServer(CMD_GM_DEV_MAP, buf, (int)n);
    g_pending = true;
    g_pendingNonce = nonce; g_pendingOp = GMDEV_MAP_OP_SYNC; g_pendingSeq = offset; g_pendingAt = GetTickCount();
    g_lastSyncTry = g_pendingAt;
}

void StartSync(bool initial)
{
    if (!TokenReady()) { SetStatus("请先开启 GM 模式"); return; }
    if (g_pending) { g_wantResync = true; return; }
    g_syncBuf.clear();
    g_syncTotal = 0;
    g_syncing = true;
    if (initial) g_syncComplete = false;
    SendSyncChunk(0);
}

void SendMutation(unsigned short op, const char *payload)
{
    if (!TokenReady()) { SetStatus("GM 模式未开启"); return; }
    if (g_pending) { SetStatus("请稍候，上一个请求仍在等待回执…"); return; }
    if (g_syncing) { SetStatus("地图 overlay 同步中，请稍候…"); return; }
    if (!g_syncComplete) { SetStatus("地图 overlay 尚未同步完成"); return; }
    const GmDevConfig &cfg = GmDevGetConfig();
    unsigned char buf[sizeof(GmDevMapReqHeader) + GMDEV_MAP_HMAC_SIZE + GMDEV_MAP_MAX_DATA];
    unsigned int nonce = NextNonce();
    unsigned int ts = (unsigned int)time(NULL);
    unsigned int len = (unsigned int)strlen(payload);
    if (len > GMDEV_MAP_MAX_DATA) { SetStatus("请求过长"); return; }
    size_t n = gmdevmap::BuildPacket(op, nonce, ts, 0, 0, payload, len, cfg.token.c_str(), buf, sizeof(buf));
    if (!n) { SetStatus("组包失败"); return; }
    CallServer(CMD_GM_DEV_MAP, buf, (int)n);
    g_pending = true;
    g_pendingNonce = nonce; g_pendingOp = op; g_pendingSeq = 0; g_pendingAt = GetTickCount();
    SetStatus("提交编辑…");
    Trace("send op=%u payload=%s", (unsigned)op, payload);
}

void ExitEditor();

bool EnsureEnter()
{
    if (!GmDevSelfCanSend()) return false;
    if (GmDevSelfGet().gmMode != 1)
    {
        g_hotkeyGuardUntil = GetTickCount() + 500;
        MessageBoxA(g_hwndMain, "请先在 GM 面板 (F9) 开启 GM 模式，再使用 F10 地图编辑。", "GM 地图编辑", MB_OK | MB_ICONINFORMATION);
        return false;
    }
    g_active = true;
    if (GmDevPanelVisible()) GmDevPanelToggle();
    g_mode = MODE_ATTR;
    g_layer = 0;
    g_brush = 3;
    g_dragBtn = 0;
    g_selObj = -1;
    g_selWarp = -1;
    g_tileSrcX = g_tileSrcY = -1;
    g_cursorX = g_cursorY = -1;
    strncpy(g_enterMap, MapName, sizeof(g_enterMap) - 1);
    g_enterMap[sizeof(g_enterMap) - 1] = 0;
    g_enterHero = Hero;
    g_enterMapEpoch = g_MapBuildEpoch;
    CaptureBaseObjects();
    g_wantResync = false;
    ClearOverlayState();
    g_pending = false;
    SetStatus("正在同步地图 overlay…");
    StartSync(true);
    WideTrace("GM_MAP", "editor enter");
    Trace("enter map=%s hero=%s", MapName, Hero && Hero->name[0] ? Hero->name : "?");
    return true;
}

void ExitEditor()
{
    if (!g_active) return;
    g_active = false;
    g_hotkeyGuardUntil = GetTickCount() + 500;
    g_dragBtn = 0;
    g_pending = false;
    g_syncing = false;
    g_wantResync = false;
    g_menuPendingRevert = 0;
    ReleaseCapture();
    SetStatus("已退出地图编辑");
    WideTrace("GM_MAP", "editor exit");
    Trace("exit");
}

void SendAttr(int x0, int y0, int x1, int y1, int mode)
{
    char b[128];
    snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%u", x0, y0, x1, y1, mode, (unsigned)kLayerBit[g_layer]);
    SendMutation(GMDEV_MAP_OP_ATTR, b);
}

void SendTile(int sx, int sy, int x0, int y0, int x1, int y1)
{
    char b[128];
    snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%d", sx, sy, x0, y0, x1, y1);
    SendMutation(GMDEV_MAP_OP_TILE, b);
}

void SendObjectCmd(const char *cmd)
{
    SendMutation(GMDEV_MAP_OP_OBJ, cmd);
}

void SendWarpCmd(const char *cmd)
{
    SendMutation(GMDEV_MAP_OP_WARP, cmd);
}

int SelectedWarpId()
{
    return (g_selWarp >= 0 && g_selWarp < (int)g_warps.size()) ? g_warps[g_selWarp].id : -1;
}

void ApplyTargetPreset()
{
    if (g_targetCustom) return;
    int p = g_targetPreset % 3;
    strncpy(g_targetMap, kPresets[p].map, sizeof(g_targetMap) - 1);
    g_targetMap[sizeof(g_targetMap) - 1] = 0;
    g_targetX = kPresets[p].x;
    g_targetY = kPresets[p].y;
}

void SendWarpTarget()
{
    int id = SelectedWarpId();
    if (id < 0) return;
    char b[160];
    snprintf(b, sizeof(b), "target %d %s %d %d", id, g_targetMap, g_targetX, g_targetY);
    SendWarpCmd(b);
}

void PickTile(int tx, int ty)
{
    if (!InMap(tx, ty)) return;
    g_tileSrcX = tx; g_tileSrcY = ty;
    SetStatus("源格 = (%d,%d)；左键拖动绘制，右键可重新吸取", tx, ty);
}

void DoObjectSelect(int lx, int ly)
{
    int best = -1; int bestD = 14 * 14;
    for (int i = 0; i < (int)TotalMapObject; ++i)
    {
        if (Mo[i].objectoritem != 0) continue;
        int px = Mo[i].x + Mo[i].offx - Mapx;
        int py = Mo[i].y + Mo[i].offy - Mapy;
        int dx = lx - px, dy = ly - py;
        int d = dx * dx + dy * dy;
        if (d <= bestD) { bestD = d; best = i; }
    }
    g_selObj = best;
    if (best >= 0) SetStatus("已选物件 #%d（视觉物件）", best);
    else SetStatus("未命中视觉物件");
}

void DoWarpSelect(int lx, int ly)
{
    int best = -1;
    for (int i = (int)g_warps.size() - 1; i >= 0; --i)
    {
        int x = g_warps[i].x * TILE_SIZE - Mapx;
        int y = g_warps[i].y * TILE_SIZE - Mapy;
        int w = g_warps[i].w * TILE_SIZE, h = g_warps[i].h * TILE_SIZE;
        if (lx >= x - 4 && ly >= y - 4 && lx < x + w + 4 && ly < y + h + 4) { best = i; break; }
    }
    g_selWarp = best;
    if (best >= 0)
    {
        const WarpRec &wr = g_warps[best];
        strncpy(g_targetMap, wr.map.c_str(), sizeof(g_targetMap) - 1);
        g_targetMap[sizeof(g_targetMap) - 1] = 0;
        g_targetX = wr.tx; g_targetY = wr.ty; g_targetCustom = true;
        SetStatus("已选传送点 #%d -> %s (%d,%d)", wr.id, wr.map.c_str(), wr.tx, wr.ty);
    }
    else SetStatus("未命中传送点");
}

void ComputeRectFromDrag(int &x0, int &y0, int &x1, int &y1)
{
    x0 = g_dragSx; y0 = g_dragSy; x1 = g_dragEx; y1 = g_dragEy;
    if (x0 > x1) { int t = x0; x0 = x1; x1 = t; }
    if (y0 > y1) { int t = y0; y0 = y1; y1 = t; }
    int r = (g_brush - 1) / 2;
    x0 -= r; y0 -= r; x1 += r; y1 += r;
    x0 = ClampInt(x0, 0, MapW() - 1); y0 = ClampInt(y0, 0, MapH() - 1);
    x1 = ClampInt(x1, 0, MapW() - 1); y1 = ClampInt(y1, 0, MapH() - 1);
}

void OnMouseDown(bool left, int tx, int ty)
{
    if (g_pointMouseY <= 122 || g_pointMouseY >= 690) return;
    if (!g_syncComplete)
    {
        if (g_pending) SetStatus("同步中，请稍候…");
        return;
    }
    if (left)
    {
        if (g_mode == MODE_ATTR)
        {
            g_dragBtn = 1; g_dragSx = g_dragEx = tx; g_dragSy = g_dragEy = ty;
            SetCapture(g_hwndMain);
        }
        else if (g_mode == MODE_TILE)
        {
            if (!InMap(g_tileSrcX, g_tileSrcY)) { PickTile(tx, ty); return; }
            g_dragBtn = 1; g_dragSx = g_dragEx = tx; g_dragSy = g_dragEy = ty;
            SetCapture(g_hwndMain);
        }
        else if (g_mode == MODE_OBJ) DoObjectSelect((int)g_pointMouseX, (int)g_pointMouseY);
        else if (g_mode == MODE_WARP) DoWarpSelect((int)g_pointMouseX, (int)g_pointMouseY);
    }
    else
    {
        if (g_mode == MODE_ATTR)
        {
            g_dragBtn = 2; g_dragSx = g_dragEx = tx; g_dragSy = g_dragEy = ty;
            SetCapture(g_hwndMain);
        }
        else if (g_mode == MODE_TILE) PickTile(tx, ty);
        else if (g_mode == MODE_OBJ)
        {
            if (g_selObj >= 0 && g_selObj < (int)TotalMapObject)
            {
                char b[96];
                snprintf(b, sizeof(b), "M %d %d %d", g_selObj, tx * TILE_SIZE + TILE_SIZE / 2, ty * TILE_SIZE + TILE_SIZE / 2);
                SendObjectCmd(b);
            }
            else SetStatus("先左键选择一个物件");
        }
        else if (g_mode == MODE_WARP)
        {
            int id = SelectedWarpId();
            if (id >= 0) { char b[96]; snprintf(b, sizeof(b), "move %d %d %d", id, tx, ty); SendWarpCmd(b); }
            else SetStatus("先左键选择一个传送点，或按 N 新增");
        }
    }
}

void OnMouseUp(bool left, int tx, int ty)
{
    if (g_dragBtn == 0) return;
    if ((left && g_dragBtn != 1) || (!left && g_dragBtn != 2)) return;
    g_dragEx = tx; g_dragEy = ty;
    int x0, y0, x1, y1; ComputeRectFromDrag(x0, y0, x1, y1);
    ReleaseCapture();
    const int btn = g_dragBtn;
    g_dragBtn = 0;
    if (g_mode == MODE_ATTR)
    {
        SendAttr(x0, y0, x1, y1, btn == 1 ? 0 : 1);
    }
    else if (g_mode == MODE_TILE && btn == 1)
    {
        if (InMap(g_tileSrcX, g_tileSrcY)) SendTile(g_tileSrcX, g_tileSrcY, x0, y0, x1, y1);
    }
}

void RenderWorldOverlay()
{
    if (!g_active || !Hero || !Hero->name[0]) return;
    const int w = MapW(), h = MapH();
    if (w <= 0 || h <= 0) return;
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    GdiFlush();
    int tx0 = ClampInt(Mapx / TILE_SIZE, 0, w - 1);
    int ty0 = ClampInt(Mapy / TILE_SIZE, 0, h - 1);
    int tx1 = ClampInt((Mapx + v.width) / TILE_SIZE, 0, w - 1);
    int ty1 = ClampInt((Mapy + v.height) / TILE_SIZE, 0, h - 1);

    // Editable attribute zones (hatch fills) and read-only corner dots.
    for (int ty = ty0; ty <= ty1; ++ty)
    for (int tx = tx0; tx <= tx1; ++tx)
    {
        int sx = tx * TILE_SIZE - Mapx;
        int sy = ty * TILE_SIZE - Mapy;
        unsigned char m = EffectiveMask(tx, ty);
        for (int l = 0; l < 5; ++l)
        {
            if (m & kLayerBit[l])
                HatchedWorld(sx, sy, TILE_SIZE, TILE_SIZE, kLayerColor[l], kLayerHatch[l]);
        }
        const TILE &t = TileMap[tx][ty];
        if (t.attr_inside)  FillWorld(sx + 2, sy + 2, 5, 5, RGB(70, 130, 255));
        if (t.attr_river)   FillWorld(sx + 25, sy + 2, 5, 5, RGB(40, 150, 255));
        if (t.attr_light)   FillWorld(sx + 2, sy + 25, 5, 5, RGB(235, 235, 235));
        if (t.attr_map)     FillWorld(sx + 25, sy + 25, 5, 5, RGB(110, 235, 110));
        if (t.attr_skill)   FillWorld(sx + 13, sy + 2, 5, 5, RGB(180, 230, 80));
        if (t.attr_magic)   FillWorld(sx + 13, sy + 25, 5, 5, RGB(245, 120, 210));
        if (t.attr_room)    FillWorld(sx + 13, sy + 13, 5, 5, RGB(80, 210, 190));
    }

    // Tile source + brush preview.
    if (g_mode == MODE_TILE && InMap(g_tileSrcX, g_tileSrcY))
    {
        int sx = g_tileSrcX * TILE_SIZE - Mapx;
        int sy = g_tileSrcY * TILE_SIZE - Mapy;
        FrameWorld(sx, sy, TILE_SIZE, TILE_SIZE, 2, RGB(255, 245, 170));
    }
    if ((g_mode == MODE_ATTR || g_mode == MODE_TILE) && g_dragBtn != 0)
    {
        int x0, y0, x1, y1; ComputeRectFromDrag(x0, y0, x1, y1);
        int sx = x0 * TILE_SIZE - Mapx, sy = y0 * TILE_SIZE - Mapy;
        int sw = (x1 - x0 + 1) * TILE_SIZE, sh = (y1 - y0 + 1) * TILE_SIZE;
        COLORREF c = g_mode == MODE_TILE ? RGB(255, 245, 170) : kLayerColor[g_layer];
        FrameWorld(sx, sy, sw, sh, 2, c);
    }
    if (InMap(g_cursorX, g_cursorY) && (g_mode == MODE_ATTR || g_mode == MODE_TILE) && g_dragBtn == 0)
    {
        int r = (g_brush - 1) / 2;
        int x0 = ClampInt(g_cursorX - r, 0, w - 1), y0 = ClampInt(g_cursorY - r, 0, h - 1);
        int x1 = ClampInt(g_cursorX + r, 0, w - 1), y1 = ClampInt(g_cursorY + r, 0, h - 1);
        int sx = x0 * TILE_SIZE - Mapx, sy = y0 * TILE_SIZE - Mapy;
        FrameWorld(sx, sy, (x1 - x0 + 1) * TILE_SIZE, (y1 - y0 + 1) * TILE_SIZE, 1, RGB(250, 250, 250));
    }

    // Visual MapObject markers (editing is limited to pure visual objects).
    if (g_mode == MODE_OBJ)
    {
        for (int i = 0; i < (int)TotalMapObject; ++i)
        {
            if (Mo[i].objectoritem != 0) continue;
            int px = Mo[i].x + Mo[i].offx - Mapx;
            int py = Mo[i].y + Mo[i].offy - Mapy;
            if (px < -20 || py < -20 || px > v.width + 20 || py > v.height + 20) continue;
            bool sel = (i == g_selObj);
            COLORREF c = sel ? RGB(255, 90, 90) : RGB(255, 205, 80);
            FrameWorld(px - 7, py - 7, 14, 14, sel ? 2 : 1, c);
            FrameWorld(px - 2, py - 2, 4, 4, 1, c);
        }
    }

    // GM warp trigger rectangles.
    if (g_mode == MODE_WARP)
    {
        for (int i = 0; i < (int)g_warps.size(); ++i)
        {
            const WarpRec &wr = g_warps[i];
            int sx = wr.x * TILE_SIZE - Mapx, sy = wr.y * TILE_SIZE - Mapy;
            int sw = wr.w * TILE_SIZE, sh = wr.h * TILE_SIZE;
            COLORREF c = (i == g_selWarp) ? RGB(255, 90, 90) : RGB(255, 200, 70);
            HatchedWorld(sx, sy, sw, sh, c, HS_CROSS);
            FrameWorld(sx, sy, sw, sh, 2, c);
        }
    }
    GdiFlush();
}

void RenderHudOverlay()
{
    if (!g_active) return;
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    GdiFlush();
    EnsureFonts(v.height);
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SelectClipRgn(hdc, NULL);

    const COLORREF cBg = RGB(18, 22, 28), cBorder = RGB(196, 160, 92);
    const COLORREF cGold = RGB(236, 208, 144), cText = RGB(234, 234, 226), cDim = RGB(160, 166, 174);
    const COLORREF cRed = RGB(244, 140, 126), cGreen = RGB(130, 226, 150);
    FillHud(4, 4, 1272, 118, cBg);
    FrameWorld(4, 4, 1272, 118, 1, cBorder); // same logical rectangle (HUD bar)
    FillHud(4, 122, 1272, 1, cBorder);

    char line[512];
    snprintf(line, sizeof(line), "GM 地图编辑  —  F10 / Esc 退出    Tab 切换模式: [%s]  地图 %s %dx%d  光标 (%d,%d)",
             kModeName[g_mode], MapName, MapW(), MapH(), g_cursorX, g_cursorY);
    TextHud(hdc, v, 18, 10, line, cGold, true);

    if (g_mode == MODE_ATTR)
    {
        snprintf(line, sizeof(line),
                 "属性笔刷: [1 禁行] [2 禁攻] [3 禁魔] [4 原禁战/有害魔法] [5 决斗区]  当前=%d %s  大小=%d  左键涂 / 右键擦  [ ] 大小  R 重新同步",
                 g_layer + 1, kLayerShort[g_layer], g_brush);
        TextHud(hdc, v, 18, 36, line, cText, false);
        TextHud(hdc, v, 18, 58, "属性图层: 红斜=禁行  橙斜=禁攻  紫交叉=禁魔  黄横=原禁战/有害魔法  青竖=决斗区", cGold, false);
        TextHud(hdc, v, 18, 80, "只读角标: 蓝=inside  深浅蓝=river  白=light  绿=event  黄绿=skill  粉=magic陷阱  青绿=room", cDim, false);
        TextHud(hdc, v, 18, 100, "提示: 只编辑 GM overlay；原 .map 未改。禁止行走直接约束寻路；禁攻/禁魔由服务端强制。", cDim, false);
    }
    else if (g_mode == MODE_TILE)
    {
        if (InMap(g_tileSrcX, g_tileSrcY))
            snprintf(line, sizeof(line), "地块绘制: 源格 (%d,%d)  左键拖动复制可视块；右键重新吸取源格；[ ] 笔刷大小=%d（只复制 back/front/roof 等，保留原属性）",
                     g_tileSrcX, g_tileSrcY, g_brush);
        else
            snprintf(line, sizeof(line), "地块绘制: 右键（或左键首次点击）吸取源格，再左键拖动复制；[ ] 笔刷大小=%d；仅复制可视块，不改属性", g_brush);
        TextHud(hdc, v, 18, 36, line, cText, false);
        TextHud(hdc, v, 18, 58, "说明: 源格取自当前地图已有图块；不会增加 .sou2 资源，也不写共享 map 原件。", cDim, false);
        TextHud(hdc, v, 18, 80, "属性请切到模式 1 编辑；地块绘制后 TileMap 下一帧立即重绘。", cDim, false);
        TextHud(hdc, v, 18, 100, "左键拖动=复制  右键=吸取   Tab=切模式   Esc/F10=退出", cDim, false);
    }
    else if (g_mode == MODE_OBJ)
    {
        snprintf(line, sizeof(line), "MapObject（仅 objectoritem=0 视觉物件，服务端碰撞/门/箱不改）: 左键选择  右键移动到此  C 复制到此  Delete 删除");
        TextHud(hdc, v, 18, 36, line, cText, false);
        if (g_selObj >= 0 && g_selObj < (int)TotalMapObject)
            snprintf(line, sizeof(line), "已选 #%d  id=%d  x=%d y=%d  当前 Mo 总数=%u", g_selObj, Mo[g_selObj].id, Mo[g_selObj].x, Mo[g_selObj].y, (unsigned)TotalMapObject);
        else
            snprintf(line, sizeof(line), "未选物件；当前 Mo 总数=%u。标记仅在物件模式显示，移动/复制/删除后服务端 overlay 立即重放。", (unsigned)TotalMapObject);
        TextHud(hdc, v, 18, 58, line, cGold, false);
        TextHud(hdc, v, 18, 80, "注意: 只编辑客户端视觉物件；新增=复制现有可见物件；服务端门/箱等物体仍需后续 M4a-2 支持。", cDim, false);
        TextHud(hdc, v, 18, 100, "左键=选择  右键=移动  C=复制到光标  Delete=删除  Tab=切模式", cDim, false);
    }
    else
    {
        snprintf(line, sizeof(line), "GM 传送点: 左键选择 右键移动到此  N 新增  T 切换目标预设  G 目标=当前图/当前角色位  Delete 删除");
        TextHud(hdc, v, 18, 36, line, cText, false);
        snprintf(line, sizeof(line), "新增/目标 = %s (%d,%d)   [预设%d; G=当前图 (%d,%d)]   当前传送点=%u",
                 g_targetMap, g_targetX, g_targetY, g_targetPreset + 1, MapW(), MapH(), (unsigned)g_warps.size());
        TextHud(hdc, v, 18, 58, line, cGold, false);
        if (g_selWarp >= 0 && g_selWarp < (int)g_warps.size())
        {
            const WarpRec &wr = g_warps[g_selWarp];
            snprintf(line, sizeof(line), "已选 #%d  触发格 (%d,%d) %dx%d  ->  %s (%d,%d)", wr.id, wr.x, wr.y, wr.w, wr.h, wr.map.c_str(), wr.tx, wr.ty);
        }
        else snprintf(line, sizeof(line), "踩入触发格后服务端 MapMove；跨图目标需目标 MapServer 已启动（当前隔离仅 SCHOLIUM2）。");
        TextHud(hdc, v, 18, 80, line, cDim, false);
        TextHud(hdc, v, 18, 100, "N=在光标新增   T=下一目标预设(MA-IN/RENES_C/BARANTAN)   G=当前图/角色格  右键=移动触发点   Delete=删除", cDim, false);
    }

    // bottom status bar
    FillHud(4, 690, 1272, 26, RGB(14, 18, 24));
    FrameWorld(4, 690, 1272, 26, 1, cBorder);
    COLORREF sc = g_pending ? cGold : (g_syncComplete ? cGreen : cRed);
    snprintf(line, sizeof(line), "状态: %s   |   %s   |   Z 还原上次 / Shift+Z 恢复原始", g_status.c_str(),
             g_pending ? "等待服务端回执…" : (g_syncComplete ? "已同步" : "同步中"));
    TextHud(hdc, v, 14, 695, line, sc, false);
    GdiFlush();
}

} // namespace

bool GmDevMapActive()
{
    if (g_active) return true;
    return GetTickCount() < g_hotkeyGuardUntil; // consume the F10 keyup/repeat frames after exit
}

bool GmDevMapOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    if (!g_active)
    {
        if (wParam == VK_F10 && (lParam & (1L << 30)) == 0)
        {
            if (!GmDevSelfCanSend()) return false;
            EnsureEnter();
            return true;
        }
        return false;
    }
    if (wParam == VK_F10 || wParam == VK_ESCAPE) { ExitEditor(); return true; }
    if (wParam == VK_F9 || wParam == VK_F11 || wParam == VK_F12) return false;
    if (wParam == VK_TAB)
    {
        g_mode = (g_mode + 1) % MODE_COUNT;
        g_dragBtn = 0; g_selObj = -1; g_selWarp = -1;
        SetStatus("模式: %s", kModeName[g_mode]);
        return true;
    }
    if (wParam >= '1' && wParam <= '5')
    {
        g_layer = (int)(wParam - '1');
        SetStatus("属性笔刷: %s", kLayerShort[g_layer]);
        return true;
    }
    if (wParam == VK_OEM_4 || wParam == VK_OEM_6) // [ ]
    {
        g_brush += (wParam == VK_OEM_4) ? -2 : 2;
        if (g_brush < 1) g_brush = 1;
        if (g_brush > 7) g_brush = 7;
        SetStatus("笔刷大小: %d", g_brush);
        return true;
    }
    if (g_mode == MODE_OBJ)
    {
        if (wParam == VK_DELETE)
        {
            if (g_selObj >= 0 && g_selObj < (int)TotalMapObject)
            {
                char b[64]; snprintf(b, sizeof(b), "D %d", g_selObj);
                g_selObj = -1;
                SendObjectCmd(b);
            }
            else SetStatus("先左键选择一个物件");
            return true;
        }
        if (wParam == 'C')
        {
            if (g_selObj >= 0 && g_selObj < (int)TotalMapObject && InMap(g_cursorX, g_cursorY))
            {
                char b[96];
                snprintf(b, sizeof(b), "C %d %d %d", g_selObj, g_cursorX * TILE_SIZE + TILE_SIZE / 2, g_cursorY * TILE_SIZE + TILE_SIZE / 2);
                g_selObj = -1;
                SendObjectCmd(b);
            }
            else SetStatus("先选中物件并把光标移到目标格");
            return true;
        }
    }
    if (g_mode == MODE_WARP)
    {
        if (wParam == 'N')
        {
            if (!InMap(g_cursorX, g_cursorY)) { SetStatus("光标不在有效地图格"); return true; }
            char b[192];
            snprintf(b, sizeof(b), "add %d %d 1 1 %s %d %d warp", g_cursorX, g_cursorY, g_targetMap, g_targetX, g_targetY);
            g_selWarp = -1;
            SendWarpCmd(b);
            return true;
        }
        if (wParam == 'T')
        {
            g_targetPreset = (g_targetPreset + 1) % 3;
            g_targetCustom = false;
            ApplyTargetPreset();
            if (g_selWarp >= 0) SendWarpTarget();
            else SetStatus("新增目标预设: %s (%d,%d)", g_targetMap, g_targetX, g_targetY);
            return true;
        }
        if (wParam == 'G')
        {
            if (!Hero || !Hero->name[0]) return true;
            strncpy(g_targetMap, MapName, sizeof(g_targetMap) - 1);
            g_targetMap[sizeof(g_targetMap) - 1] = 0;
            g_targetX = (int)(Hero->x >> 5);
            g_targetY = (int)(Hero->y >> 5);
            g_targetCustom = true;
            if (g_selWarp >= 0) SendWarpTarget();
            else SetStatus("新增目标=当前图 %s (%d,%d)", g_targetMap, g_targetX, g_targetY);
            return true;
        }
        if (wParam == VK_DELETE)
        {
            int id = SelectedWarpId();
            if (id >= 0)
            {
                char b[64]; snprintf(b, sizeof(b), "del %d", id);
                g_selWarp = -1;
                SendWarpCmd(b);
            }
            else SetStatus("先左键选择一个传送点");
            return true;
        }
    }
    if (wParam == 'Z')
    {
        const bool all = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (g_pending) { SetStatus("请稍候，上一个请求仍在等待回执…"); return true; }
        SendMutation(GMDEV_MAP_OP_REVERT, all ? "all" : "last");
        return true;
    }
    if (wParam == 'R')
    {
        if (g_pending) g_wantResync = true;
        else StartSync(true);
        return true;
    }
    return true;
}

bool GmDevMapMouse(UINT message, int lx, int ly)
{
    if (!g_active) return false;
    g_pointMouseX = lx; g_pointMouseY = ly;
    Mox = Mapx + lx; Moy = Mapy + ly;
    int tx, ty; WorldToTile(lx, ly, tx, ty);
    g_cursorX = InMap(tx, ty) ? tx : -1;
    g_cursorY = InMap(tx, ty) ? ty : -1;
    if (message == WM_LBUTTONDOWN) OnMouseDown(true, tx, ty);
    else if (message == WM_RBUTTONDOWN) OnMouseDown(false, tx, ty);
    else if (message == WM_LBUTTONUP) OnMouseUp(true, tx, ty);
    else if (message == WM_RBUTTONUP) OnMouseUp(false, tx, ty);
    else if (message == WM_MOUSEMOVE && g_dragBtn != 0)
    {
        if (InMap(tx, ty)) { g_dragEx = tx; g_dragEy = ty; }
    }
    return true;
}

bool GmDevMapOnWheel(short delta)
{
    if (!g_active) return false;
    g_brush += (delta > 0) ? 1 : -1;
    g_brush = ClampInt(g_brush, 1, 7);
    SetStatus("笔刷大小: %d", g_brush);
    return true;
}

void GmDevMapOnAck(const unsigned char *data, int size)
{
    if (!data || size < (int)sizeof(GmDevMapAckHeader)) return;
    GmDevMapAckHeader ack;
    memcpy(&ack, data, sizeof(ack));
    if (ack.magic != GMDEV_MAP_ACK_MAGIC || ack.version != GMDEV_MAP_VERSION) return;
    if (!g_pending || ack.nonce != g_pendingNonce || ack.op != g_pendingOp) return;
    const int bodyLen = ack.dataLen;
    if (bodyLen < 0 || size != (int)sizeof(ack) + bodyLen) return;
    std::string body;
    if (bodyLen) body.assign((const char *)(data + sizeof(ack)), (size_t)bodyLen);
    const unsigned short op = ack.op;
    g_pending = false;
    if (ack.result != GMDEV_MAP_OK)
    {
        SetStatus("编辑失败: %s", body.empty() ? "server error" : body.c_str());
        Trace("ack op=%u result=%d body=%s", (unsigned)op, ack.result, body.c_str());
        if (op == GMDEV_MAP_OP_SYNC) { g_syncing = false; g_wantResync = true; }
        else g_wantResync = true;
        return;
    }
    if (op == GMDEV_MAP_OP_SYNC)
    {
        if (ack.seq != (unsigned int)g_syncBuf.size())
        {
            Trace("sync ack seq mismatch: ack=%u have=%u", ack.seq, (unsigned)g_syncBuf.size());
            g_syncing = false; g_wantResync = true; return;
        }
        g_syncBuf += body;
        g_syncTotal = ack.total;
        if (g_syncBuf.size() >= g_syncTotal)
        {
            g_syncing = false;
            if (!ParseSyncText(g_syncBuf))
            {
                g_wantResync = true;
                return;
            }
            g_syncComplete = true;
            g_syncBuf.clear();
            SetStatus("地图 overlay 已同步: 属性 %u 格, 地块 %u 格, 传送点 %u, 物件命令 %u",
                      (unsigned)g_attr.size(), (unsigned)g_tiles.size(), (unsigned)g_warps.size(), (unsigned)g_objLines.size());
            Trace("sync complete attrs=%u tiles=%u warps=%u objs=%u", (unsigned)g_attr.size(), (unsigned)g_tiles.size(), (unsigned)g_warps.size(), (unsigned)g_objLines.size());
        }
        else
        {
            SendSyncChunk((unsigned int)g_syncBuf.size());
        }
        return;
    }
    if (!body.empty()) SetStatus("%s", body.c_str());
    else SetStatus("编辑已保存");
    g_wantResync = true;
    if (!g_pending) StartSync(false);
}

void GmDevMapTick()
{
    if (!g_active)
    {
        return;
    }
    if (!Hero || !Hero->name[0] || GmDevSelfGet().gmMode != 1)
    {
        ExitEditor();
        return;
    }
    if (Hero != g_enterHero || strcmp(MapName, g_enterMap) != 0)
    {
        ExitEditor();
        ClearOverlayState();
        ClearObjectBase();
        return;
    }
    if (g_MapBuildEpoch != g_enterMapEpoch)
    {
        // Same-map MapMove also reloads MapBuild()+LoadTOI(); re-apply the overlay.
        g_enterMapEpoch = g_MapBuildEpoch;
        if (ResetRuntimeFromBase()) SetStatus("地图已重载，overlay 已重放");
        else SetStatus("地图重载后 overlay 重放失败");
        return;
    }
    if (g_menuPendingRevert && !g_pending && !g_syncing && g_syncComplete)
    {
        const bool all = (g_menuPendingRevert == 2);
        g_menuPendingRevert = 0;
        SendMutation(GMDEV_MAP_OP_REVERT, all ? "all" : "last");
    }
    const DWORD now = GetTickCount();
    if (g_pending && now - g_pendingAt > 6000)
    {
        g_pending = false;
        Trace("request timeout op=%u", g_pendingOp);
        SetStatus("服务端回执超时（op=%u）", g_pendingOp);
        if (g_pendingOp == GMDEV_MAP_OP_SYNC) g_syncing = false;
        g_wantResync = true;
    }
    if (g_wantResync && !g_pending)
    {
        g_wantResync = false;
        StartSync(false);
    }
    else if (!g_syncComplete && !g_pending && !g_syncing && now - g_lastSyncTry > 3000)
    {
        StartSync(true);
    }
}

void GmDevMapMenuToggle()
{
    if (g_active) { ExitEditor(); return; }
    if (!GmDevSelfCanSend() || GmDevSelfGet().gmMode != 1)
    {
        MessageBoxA(g_hwndMain, "请先在 GM 面板 (F9) 开启 GM 模式，再使用地图编辑。", "GM 地图编辑", MB_OK | MB_ICONINFORMATION);
        return;
    }
    EnsureEnter();
}

void GmDevMapMenuRevert(bool all)
{
    if (!g_active)
    {
        if (!GmDevSelfCanSend() || GmDevSelfGet().gmMode != 1)
        {
            MessageBoxA(g_hwndMain, "请先在 GM 面板 (F9) 开启 GM 模式，再还原地图编辑。", "GM 地图编辑", MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (EnsureEnter()) g_menuPendingRevert = all ? 2 : 1;
        return;
    }
    if (g_pending) { g_menuPendingRevert = all ? 2 : 1; return; }
    SendMutation(GMDEV_MAP_OP_REVERT, all ? "all" : "last");
}

void GmDevMapRenderWorld() { RenderWorldOverlay(); }
void GmDevMapRenderHud() { RenderHudOverlay(); }
void GmDevMapExit() { ExitEditor(); }

#endif // GM_DEV_BUILD
