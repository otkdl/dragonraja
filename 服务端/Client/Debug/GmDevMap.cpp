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
#include <algorithm>
#include <string>
#include <math.h>
#include "GmDevMap.h"
#include "GmDevConfig.h"
#include "GmDevSelf.h"
#include "GmDevPanel.h"
#include "dragon.h"
#include "map.h"
#include "char.h"
#include "object.h"
extern int LoadMapObjectCSP(int id, LPMAPOBJECTIMAGE mi);
#include "Network2.h"
#include "Menu.h"
#include "WideStartUi.h"
#include "RGB565Target.h"
#include "../../Library/Shared/GmDevSelfProtocol.h"
#include "../../Library/Shared/GmDevMapProtocol.h"

namespace {

const int kMaxDim = 720;
const int kAttrDont = 1, kAttrNoBattle = 2, kAttrCanMatch = 4, kAttrNoAttack = 8, kAttrNoMagic = 16;

// MAP-EDITOR-V2 (D): the back-only "地表纹理" (ground) mode is removed from the
// UI.  Whole-tile "地块" already writes back+front+roof (strict superset), so
// the two modes were duplicated.  Tab now cycles exactly 5 modes.  The old G
// overlay lines, client parse/apply, server ApplyGround and legacy PK_TILE
// picker remain intact for old overlays / compatibility.
enum MapMode { MODE_ATTR = 0, MODE_TILE = 1, MODE_OBJ = 2, MODE_WARP = 3, MODE_SPAWN = 4, MODE_COUNT = 5 };
static const char *kModeName[MODE_COUNT] = { "属性", "地块", "物件", "传送点", "刷怪点" };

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
// OBJECT FIX (selection): set by SendObjectCmd for F/M/R so replay preserves
// the current selection instead of re-selecting the last A object.
static bool g_objKeepSel = false;
int g_selWarp = -1;
char g_enterMap[40] = {0};
LPCHARACTER g_enterHero = NULL;
int g_enterMapEpoch = 0;
DWORD g_hotkeyGuardUntil = 0;
static int g_menuPendingRevert = 0;
static int g_camPanX = 0, g_camPanY = 0;

std::map<int, unsigned char> g_attr;
std::map<int, unsigned long long> g_tiles;
std::map<int, unsigned short> g_ground;
std::vector<WarpRec> g_warps;
std::vector<std::string> g_objLines;

// ---- M4b catalogs, modal picker and ground brush ----
enum PickerKind { PK_NONE = 0, PK_OBJECT = 1, PK_TILE = 2, PK_MONSTER = 3, PK_TILEBRUSH = 4 };
struct PickerItem { int id; std::string zh, en, sub; bool selectable; };
struct PickerState { int kind; int ctx; char query[48]; int scroll; int sel; int hover; bool onlyUsed; int cat; };
static PickerState g_picker = { PK_NONE, 0, {0}, 0, 0, -1, true, -1 };
// MAP-UX-NAV: scrollbar thumb drag state.  Kept beside the picker state so the
// picker layout/initialiser stay untouched; reset in PickerOpen/PickerClose.
bool g_pickerScrollDrag = false;
int g_pickerScrollGrab = 0;
static std::vector<PickerItem> g_pickItems;
static std::vector<PickerItem> g_objCatalog, g_tileCatalog, g_monsterCatalog;
static bool g_objCatLoaded = false, g_tileCatLoaded = false, g_monCatLoaded = false;
static std::map<int, HBITMAP> g_thumbCache;
static int g_groundSel = -1;
// MAP-UX-1: full-TILE brush library (back+front+roof+...), distinct from the
// back-only ground texture picker.  Catalog is generated per map by
// tools/tilebrush/gen_tilebrush.py (TSV + 64x64 BMPs under data/gm-thumbs/brush).
struct BrushItem { int id, cat, back, front, roof, empty1, rooftype, show, fo, uses, sx, sy; std::string zh, en, sub; };
static std::vector<BrushItem> g_brushCatalog;
static bool g_brushCatLoaded = false;
static std::string g_brushCatMap;
static int g_tileBrushIdx = -1;          // selected catalog entry, -1 = none / ad-hoc
static unsigned long long g_tileBrushBits = 0; // full TILE visual bits currently held by the brush
static int g_tileBrushUses = 0;
// MAP-EDITOR-V2 (A): persistent left-docked tile-brush library panel.  The
// catalog is the same 8166-entry TSV as the old modal picker; the panel adds
// search + 5 category buttons + a 4-column 64px thumbnail grid and, most
// importantly, multi-select (up to 8) with per-cell random stamping.
static bool g_tilePanelOpen = true;
static bool g_tilePanelSearchFocus = false;
static char g_tilePanelQuery[48] = {0};
static int g_tilePanelCat = -1;          // -1 all, 0..3 ground/front/roof/composite
static int g_tilePanelScroll = 0;        // first visible row
static int g_tilePanelHover = -1;        // index into g_tilePanelItems
static bool g_tilePanelScrollDrag = false;
static int g_tilePanelScrollGrab = 0;
static bool g_tilePanelDirty = true;
static std::vector<int> g_tileBrushSel;  // catalog indices (max 8)
static std::vector<int> g_tilePanelItems; // filtered catalog indices
// MAP-EDITOR-V2 (B): arrow-key camera pan speed (8..32 px/frame, default 10).
static int g_camSpeed = 10;
static bool g_camSpeedDrag = false;
// MAP-EDITOR-V2 (C): warp editor panel state.
static const int WARP_NONE = 0, WARP_MAP = 1, WARP_NAME = 2, WARP_TX = 3, WARP_TY = 4;
static int g_warpFieldFocus = WARP_NONE;
static char g_warpEditMap[44] = {0};
static char g_warpEditName[28] = {0};
static char g_warpEditX[14] = "0";
static char g_warpEditY[14] = "0";
static bool g_warpEditDirty = false;
static bool g_warpFieldFresh = false;
static int g_warpScroll = 0;
static int g_warpWantSel = -1;
static std::string g_warpFeedback;
static bool g_warpFeedbackErr = false;
static int g_warpHoverBtn = -1;
// MAP-UX-1: object placement mode (0 = off, else CSP id being placed).
static int g_placeObjId = 0;
// MAP-OBJ-PANEL: floating object action panel state.  g_objPanelAnchored is only
// set by an explicit left-click selection (or a panel copy that re-selects the
// new copy) so auto-selection after A/C/D/undo never pops the panel on its own.
enum ObjPanelBtn { OPB_ADD = 0, OPB_EDIT, OPB_DEL, OPB_FRAME, OPB_COPY, OPB_UNDO, OPB_RESTORE, OPB_RESYNC, OPB_COUNT };
static bool g_objPanelAnchored = false;
static int g_objPanelHover = -1;
static int g_objPanelWantSel = -1; // object index to select after the next overlay replay (panel copy)
static int g_spawnNpcPick = 30;
struct SpawnPoint { int id, npc, x, y, count, range, respawn, enabled, editable, origin, edited; };
struct SpawnGlobal { int enabled, defCount, defRange, defRespawn, maxCount, maxRange, maxTotal; };
static std::vector<SpawnPoint> g_spawn;
static SpawnGlobal g_spawnGlobal = { 1, 1, 0, 60, 20, 10, 480 };
static int g_spawnBaseCount = 0, g_spawnCustomCount = 0, g_spawnNextId = 100001;
static bool g_spawnLoaded = false, g_spawnWantResync = false;
static std::string g_spawnSyncBuf;
static unsigned g_spawnSyncTotal = 0;
static int g_selSpawn = -1; // selected spawn point id (not index)
static int g_spawnScroll = 0;
static bool g_spawnGlobalOpen = false;
static SpawnGlobal g_gsDraft = { 1, 1, 0, 60, 20, 10, 480 };
bool SpawnOnAck(unsigned short op, const GmDevMapAckHeader &ack, const std::string &body);
bool SpawnPanelMouse(UINT message, int lx, int ly);
bool SpawnOnWheel(short delta);
void RenderSpawnPanel(HDC hdc, const drt::RGB565View &v);
void RenderSpawnWorld();
void SpawnSyncStart(bool initial);
void SpawnSendMutation(const char *payload);
bool SpawnOnKeyDown(WPARAM wParam, LPARAM lParam);
void SpawnSelectAt(int lx, int ly);
SpawnPoint *SpawnSelected();
bool PKInRect(int x, int y, int rx, int ry, int rw, int rh);
void PickerOpen(int kind, int ctx);
void PickerClose();
void PickerEnsureVisible();
bool PickerOnKeyDown(WPARAM wParam, LPARAM lParam);
bool PickerOnMouse(UINT message, int lx, int ly);
bool PickerOnWheel(short delta);
void RenderPicker(HDC hdc, const drt::RGB565View &v);
HBITMAP PickerThumb(int kind, int id);
void PickerDrawThumb(HDC hdc, const drt::RGB565View &v, int kind, int id, int lx, int ly, int size);
void PickTile(int tx, int ty);
void SpawnApplyMonster(int npc);
void SpawnApplyNewMonster(int npc);
// MAP-EDITOR-V2 helpers (defined after the panel renderers below).
void TilePanelEnsure();
void EditorTakeKeyboardFocus();
bool TilePanelAvailable();
void TilePanelRebuild();
void TilePanelResetState();
void TilePanelBlurState();
void TilePanelToggleFocus();
bool TilePanelOnKeyDown(WPARAM wParam);
bool TilePanelMouse(UINT message, int lx, int ly);
bool TilePanelOnWheel(short delta);
void RenderTilePanel(HDC hdc, const drt::RGB565View &v);
bool CamSpeedMouse(UINT message, int lx, int ly);
void RenderCamSpeed(HDC hdc, const drt::RGB565View &v);
void WarpEditLoadFromSelection();
void WarpPanelAfterSync();
void WarpPanelFeedback(const char *msg, bool err);
void WarpPanelSelectIndex(int idx);
void WarpEnsureVisible();
void WarpPanelAfterSync();
void WarpApplyEdit();
void WarpAddAtCursor();
void WarpDeleteSelected();
void WarpStepCoord(int which, int delta);
void WarpLocateSelected();
bool WarpPanelOnKeyDown(WPARAM wParam, LPARAM lParam);
bool WarpPanelMouse(UINT message, int lx, int ly);
void RenderWarpPanel(HDC hdc, const drt::RGB565View &v);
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
    g_ground.clear();
    g_warps.clear();
    g_objLines.clear();
    ResetMasks();
    g_selObj = -1;
    g_selWarp = -1;
    g_syncBuf.clear();
    g_syncTotal = 0;
    g_syncing = false;
    g_syncComplete = false;
    g_placeObjId = 0;
    g_tileBrushIdx = -1;
    g_tileBrushBits = 0;
    g_tileBrushUses = 0;
    PickerClose();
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

unsigned long long TileBitsOf(const TILE &t)
{
    unsigned long long v = 0;
    memcpy(&v, &t, 8);
    return v;
}

void ReplayObjectOps()
{
    // OBJECT FIX (selection): previously every A line overwrote g_selObj, so
    // after any mutation resync (F/M/R/...) the selection jumped to the last A
    // object and a following F/M/E acted on the wrong object when several A
    // objects exist.  Collect the last A here; F/M/R keep the current selection
    // across replay (g_objKeepSel), all other paths keep the old auto-select.
    int lastA = -1;
    for (size_t k = 0; k < g_objLines.size(); ++k)
    {
        const std::string &line = g_objLines[k];
        char cmd = line.empty() ? '?' : line[0];
        int a = 0, b = 0, c = 0;
        if (cmd == 'R' || cmd == 'F')
        {
            int idx = 0, val = 0;
            if (sscanf(line.c_str(), "%*c %d %d", &idx, &val) != 2) continue;
            if (idx < 0 || idx >= (int)TotalMapObject) continue;
            if (cmd == 'R')
            {
                int nid = val;
                if (nid <= 0 || nid > MAX_MAPOBJECTIMAGE * 10) continue;
                if (MoImage[nid - 1].spr[0].img == NULL)
                {
                    int fr = LoadMapObjectCSP(nid, &MoImage[nid - 1]);
                    if (fr) MoImage[nid - 1].nFrameCount = fr;
                }
                Mo[idx].id = (WORD)nid;
                Mo[idx].curframe = 0;
                Mo[idx].anidir = 0;
            }
            else
            {
                int total = MoImage[Mo[idx].id - 1].nFrameCount;
                if (total > 0)
                {
                    if (val < 0) val = 0;
                    if (val >= total) val = total - 1;
                    Mo[idx].curframe = (char)val;
                    // OBJECT FIX (F): freeze on the chosen frame.  OBJECTANI_NO (1)
                    // is "no animation"; 0 matches no case in DisplayMapObject() and
                    // therefore drew nothing.  For base+overlay (1_*) objects remember
                    // the original type in the otherwise unused status byte so
                    // DisplayMapObject() still draws the base frame underneath.
                    BYTE was = Mo[idx].animationType;
                    if (was == OBJECTANI_1_LOOP || was == OBJECTANI_1_RETURNLOOP) Mo[idx].status = was;
                    else if (was != OBJECTANI_NO) Mo[idx].status = 0;
                    Mo[idx].animationType = (BYTE)OBJECTANI_NO; // freeze so the chosen frame stays visible
                }
            }
            continue;
        }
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
        if (cmd == 'A')
        {
            // MAP-UX-1: add a brand new pure-visual object.
            // "A <cspId> <pixelX> <pixelY>" (server stores O lines opaque).
            int nid = 0, px = 0, py = 0;
            if (sscanf(line.c_str(), "A %d %d %d", &nid, &px, &py) != 3) continue;
            if (nid <= 0 || nid > MAX_MAPOBJECTIMAGE * 10) continue;
            if (TotalMapObject >= MAX_MAPOBJECT_) continue;
            if (MoImage[nid - 1].spr[0].img == NULL)
            {
                int fr = LoadMapObjectCSP(nid, &MoImage[nid - 1]);
                if (fr) MoImage[nid - 1].nFrameCount = fr;
            }
            int idx = (int)TotalMapObject;
            MAPOBJECT mo;
            memset(&mo, 0, sizeof(mo));
            mo.id = (WORD)nid;
            mo.x = px;
            mo.y = py;
            // OBJECT FIX (A): DisplayMapObject() only draws animationType 1..6;
            // the zero-initialised 0 matched no case, so a placed object was
            // never drawn (only the editor's marker/ghost).  Use a real draw
            // layer + OBJECTANI_NO(1) by default, and when this CSP is already on
            // the base map copy an instance's attr/attr1/animationType so the new
            // object looks/animates like existing instances (e.g. 1_LOOP campfire
            // = base frame + flame overlay frames).
            BYTE anim = (BYTE)OBJECTANI_NO, attr = OBJECTATTR_FRONT_ABOVE, attr1 = OBJECTSPRITE_NORMAL;
            for (int bi = 0; bi < g_baseObjCount; ++bi)
            {
                if (g_baseMo[bi].id != (WORD)nid) continue;
                BYTE ba = g_baseMo[bi].attr, bn = g_baseMo[bi].animationType;
                if ((ba == OBJECTATTR_BACK_ABOVE || ba == OBJECTATTR_BACK_BELOW || ba == OBJECTATTR_FRONT_ABOVE) &&
                    bn >= OBJECTANI_NO && bn <= OBJECTANI_TOGGLE_ANI)
                {
                    attr = ba; attr1 = g_baseMo[bi].attr1; anim = bn;
                    break;
                }
            }
            mo.attr = attr;
            mo.attr1 = attr1;
            mo.attr2 = 0;
            mo.animationType = anim;
            mo.curframe = 0;
            mo.anidir = 0;
            mo.objectoritem = 0;
            mo.offx = 0;
            mo.offy = 0;
            Mo[idx] = mo;
            TotalMapObject++;
            lastA = idx;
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
    // Usually auto-select the last A object (old behaviour: enter, A, C, D,
    // revert).  F/M/R keep the user's current selection instead of snapping to
    // the last A object, so chained operations act on the object they chose.
    // MAP-OBJ-PANEL: a panel Copy re-selects the newly appended copy; the old
    // auto-selection never anchors the floating panel (explicit click only).
    if (g_objPanelWantSel >= 0)
    {
        int want = g_objPanelWantSel;
        g_objPanelWantSel = -1;
        if (want >= 0 && want < (int)TotalMapObject && Mo[want].objectoritem == 0)
        {
            g_selObj = want;
            g_objPanelAnchored = true;
        }
    }
    // NOTE: each mutation triggers two overlay syncs; a panel-anchored click
    // selection must survive both replays (like g_objKeepSel), otherwise the
    // second replay would snap back to the last A and close the panel after a
    // panel Copy.  All auto-select paths (A/C/D/undo) clear g_objPanelAnchored
    // first, so their historical 'select last A' behaviour is unchanged.
    else if (!g_objKeepSel && !g_objPanelAnchored && lastA >= 0 && lastA < (int)TotalMapObject)
    {
        g_selObj = lastA;
        g_objPanelAnchored = false;
    }
    g_objPanelHover = -1;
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
    for (std::map<int, unsigned short>::const_iterator it = g_ground.begin(); it != g_ground.end(); ++it)
    {
        int idx = it->first;
        if (idx < 0 || idx >= w * h) continue;
        TileMap[idx % w][idx / w].back = it->second;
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
    g_attr.clear(); g_tiles.clear(); g_ground.clear(); g_warps.clear(); g_objLines.clear();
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
        else if (line[0] == 'G' && line.size() > 2)
        {
            int idx = 0, back = 0;
            if (sscanf(line.c_str(), "G %d %d", &idx, &back) == 2 && idx >= 0 && idx < kMaxDim * kMaxDim && back >= 0 && back < 4096)
                g_ground[idx] = (unsigned short)back;
        }
        else if (line[0] == 'W' && line.size() > 2)
        {
            char mp[64] = {0}, nm[64] = {0};
            WarpRec w;
            // 9 conversions: id x y w h map tx ty name (the "W" tag is literal,
            // not a conversion).  The old ==10 check made every W line fail to
            // parse, so a warp added/edited on the server never appeared in the
            // panel after the post-ACK resync (v3 "0/64" root cause).
            if (sscanf(line.c_str(), "W %d %d %d %d %d %63s %d %d %63s",
                       &w.id, &w.x, &w.y, &w.w, &w.h, mp, &w.tx, &w.ty, nm) == 9)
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
    // Non-object ops (tile/attr/warp/revert/...) return to the old auto-select
    // rule; only object F/M/R keep the explicit selection across replay.
    if (op != GMDEV_MAP_OP_OBJ)
    {
        g_objKeepSel = false;
        g_objPanelAnchored = false; g_objPanelHover = -1; g_objPanelWantSel = -1;
    }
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
    g_camPanX = g_camPanY = 0;
    if (GmDevPanelVisible()) GmDevPanelToggle();
    g_mode = MODE_ATTR;
    g_layer = 0;
    g_brush = 3;
    g_dragBtn = 0;
    g_selObj = -1;
    g_objKeepSel = false;
    g_objPanelAnchored = false; g_objPanelHover = -1; g_objPanelWantSel = -1;
    g_selWarp = -1;
    g_tileSrcX = g_tileSrcY = -1;
    g_placeObjId = 0;
    g_cursorX = g_cursorY = -1;
    TilePanelResetState();
    g_camSpeed = 10;
    g_camSpeedDrag = false;
    g_warpWantSel = -1;
    g_warpScroll = 0;
    g_warpHoverBtn = -1;
    g_warpFieldFocus = WARP_NONE;
    g_warpFeedback.clear();
    g_warpFeedbackErr = false;
    g_warpEditDirty = false;
    WarpEditLoadFromSelection();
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
    g_camPanX = g_camPanY = 0;
    g_placeObjId = 0;
    g_objPanelAnchored = false; g_objPanelHover = -1; g_objPanelWantSel = -1;
    TilePanelBlurState();
    g_tilePanelSearchFocus = false;
    g_camSpeedDrag = false;
    g_warpFieldFocus = WARP_NONE;
    g_warpHoverBtn = -1;
    PickerClose();
    if (Hero) StartSetView(Hero);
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
    char b[320];
    // MAP-EDITOR-V2 (A): multi-select random stamping.  When 2..8 catalog
    // brushes are selected the 8th comma field carries the palette of 16-hex
    // TILE bits separated by '|'.  The server (GmMapEditor::ApplyTile) picks one
    // palette entry per target cell inside the SAME undoable request, so one Z
    // reverts the whole stroke.  Single selection / ad-hoc keeps the old 7-field
    // payload byte-for-byte (and old servers simply ignore the 8th field).
    if (g_tileBrushSel.size() >= 2)
    {
        if (!InMap(sx, sy)) { sx = x0; sy = y0; }
        std::string pal;
        for (size_t i = 0; i < g_tileBrushSel.size(); ++i)
        {
            int ci = g_tileBrushSel[i];
            if (ci < 0 || ci >= (int)g_brushCatalog.size()) continue;
            const BrushItem &bi = g_brushCatalog[ci];
            TILE t; memset(&t, 0, sizeof(t));
            t.back = (DWORD)bi.back; t.front = (DWORD)bi.front; t.roof = (DWORD)bi.roof;
            t.empty__1 = (DWORD)bi.empty1; t.rooftype = (DWORD)bi.rooftype;
            t.show_roof = (DWORD)bi.show; t.frontoffset = (DWORD)bi.fo;
            char hx[32]; snprintf(hx, sizeof(hx), "%016llx", TileBitsOf(t));
            if (!pal.empty()) pal += "|";
            pal += hx;
        }
        if (pal.find('|') != std::string::npos)
        {
            snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%d,%016llx,%s", sx, sy, x0, y0, x1, y1, g_tileBrushBits, pal.c_str());
            Trace("tile multi random n=%u rect=%d,%d-%d,%d", (unsigned)g_tileBrushSel.size(), x0, y0, x1, y1);
            SendMutation(GMDEV_MAP_OP_TILE, b);
            return;
        }
    }
    if (g_tileBrushBits)
        snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%d,%016llx", sx, sy, x0, y0, x1, y1, g_tileBrushBits);
    else
        snprintf(b, sizeof(b), "%d,%d,%d,%d,%d,%d", sx, sy, x0, y0, x1, y1);
    SendMutation(GMDEV_MAP_OP_TILE, b);
}

void SendGround(int x0, int y0, int x1, int y1, int back)
{
    char b[96];
    snprintf(b, sizeof(b), "%d,%d,%d,%d,%d", x0, y0, x1, y1, back);
    SendMutation(GMDEV_MAP_OP_GROUND, b);
}

void SendObjectCmd(const char *cmd)
{
    // F/M/R operate on the object the user selected: keep that selection after
    // the ACK resync.  A/C/D keep the historical "select last A" behaviour.
    g_objKeepSel = (cmd && (cmd[0] == 'F' || cmd[0] == 'M' || cmd[0] == 'R'));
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

const char *kBrushCatZh[4] = { "地面", "前景", "屋顶", "复合" };
const char *kBrushCatEn[4] = { "Ground", "Front", "Roof", "Composite" };

void SetTileBrush(int idx)
{
    if (idx < 0 || idx >= (int)g_brushCatalog.size()) return;
    const BrushItem &b = g_brushCatalog[idx];
    g_tileBrushIdx = idx;
    TILE t; memset(&t, 0, sizeof(t));
    t.back = (DWORD)b.back; t.front = (DWORD)b.front; t.roof = (DWORD)b.roof;
    t.empty__1 = (DWORD)b.empty1; t.rooftype = (DWORD)b.rooftype;
    t.show_roof = (DWORD)b.show; t.frontoffset = (DWORD)b.fo;
    g_tileBrushBits = TileBitsOf(t);
    g_tileBrushUses = b.uses;
    g_tileSrcX = b.sx; g_tileSrcY = b.sy;
    SetStatus("当前笔刷: %s；左键拖动落笔（整块 TILE），右键吸取", b.zh.c_str());
}

void PickTile(int tx, int ty)
{
    if (!InMap(tx, ty)) return;
    g_tileSrcX = tx; g_tileSrcY = ty;
    g_tileBrushBits = TileBitsOf(TileMap[tx][ty]);
    g_tileBrushIdx = -1;
    g_tileBrushUses = 1;
    TILE gt = TileFromBits(g_tileBrushBits);
    for (size_t i = 0; i < g_brushCatalog.size(); ++i)
    {
        const BrushItem &b = g_brushCatalog[i];
        if (b.back == (int)gt.back && b.front == (int)gt.front && b.roof == (int)gt.roof &&
            b.empty1 == (int)gt.empty__1 && b.rooftype == (int)gt.rooftype &&
            b.show == (int)gt.show_roof && b.fo == (int)gt.frontoffset)
        { g_tileBrushIdx = (int)i; g_tileBrushUses = b.uses; break; }
    }
    // MAP-EDITOR-V2 (A): right-click pick also updates the multi-select set.
    g_tileBrushSel.clear();
    if (g_tileBrushIdx >= 0) g_tileBrushSel.push_back(g_tileBrushIdx);
    SetStatus("已吸取 (%d,%d) 整块地块: back=%d front=%d roof=%d；左键拖动落笔", tx, ty,
              (int)gt.back, (int)gt.front, (int)gt.roof);
}

// ===================== MAP-OBJ-PANEL: floating icon action panel =====================
// F10 object mode: after an explicit left-click selection a compact dark/gold
// floating panel anchors next to the selected visual object.  Every control is a
// GDI-vector icon button (no emoji glyph, no external image assets), with hover
// highlight and a Chinese hint + shortcut.  The top toolbar stays untouched.
struct ObjPanelGeom { int x, y, w, h; int bx[OPB_COUNT], by[OPB_COUNT]; };

const int OP_W = 228, OP_H = 140;
const int OP_BTN_W = 50, OP_BTN_H = 40, OP_BTN_GAP = 4;
const int OP_BTN_X0 = 8, OP_BTN_Y0 = 28;

static const char *kObjPanelHint[OPB_COUNT] = {
    "新增：选素材后落位（N）",
    "编辑：替换为其它素材（E）",
    "删除选中物件（Delete）",
    "换帧：切到下一帧（F）",
    "复制到旁侧地块（C）",
    "撤销上一步（Z）",
    "恢复全部原始（Shift+Z）",
    "重新同步 overlay（R）"
};

// Exact on-screen footprint of a visual object: the selection marker box (the
// legacy 14px hit anchor) unioned with the current CSP frame and, for frozen
// base+overlay (1_*) objects, the base frame drawn underneath.
void ObjPanelVisualBounds(int i, int &l, int &t, int &r, int &b)
{
    if (i < 0 || i >= (int)TotalMapObject) { l = t = r = b = 0; return; }
    const MAPOBJECT &mo = Mo[i];
    int px = mo.x + mo.offx - Mapx;
    int py = mo.y + mo.offy - Mapy;
    l = px - 12; t = py - 12; r = px + 12; b = py + 12;
    if (mo.id < 1 || mo.id > MAX_MAPOBJECTIMAGE) return;
    int frames = MoImage[mo.id - 1].nFrameCount;
    if (frames <= 0) frames = 1;
    if (frames > ITEM_FRAME_MAX_) frames = ITEM_FRAME_MAX_;
    int f = (int)mo.curframe;
    if (f < 0) f = 0;
    if (f >= frames) f = frames - 1;
    const Spr &sp = MoImage[mo.id - 1].spr[f];
    if (sp.xl > 0 && sp.yl > 0)
    {
        int x0 = px - (int)sp.ox, y0 = py - (int)sp.oy;
        if (x0 < l) l = x0;
        if (y0 < t) t = y0;
        if (x0 + (int)sp.xl > r) r = x0 + (int)sp.xl;
        if (y0 + (int)sp.yl > b) b = y0 + (int)sp.yl;
    }
    if (mo.animationType == OBJECTANI_1_LOOP || mo.animationType == OBJECTANI_1_RETURNLOOP ||
        mo.status == OBJECTANI_1_LOOP || mo.status == OBJECTANI_1_RETURNLOOP)
    {
        const Spr &b0 = MoImage[mo.id - 1].spr[0];
        if (b0.xl > 0 && b0.yl > 0 && f != 0)
        {
            int x0 = px - (int)b0.ox, y0 = py - (int)b0.oy;
            if (x0 < l) l = x0;
            if (y0 < t) t = y0;
            if (x0 + (int)b0.xl > r) r = x0 + (int)b0.xl;
            if (y0 + (int)b0.yl > b) b = y0 + (int)b0.yl;
        }
    }
}

bool ObjPanelVisible()
{
    return g_active && g_mode == MODE_OBJ && g_picker.kind == PK_NONE && g_placeObjId <= 0 &&
           g_objPanelAnchored && g_selObj >= 0 && g_selObj < (int)TotalMapObject &&
           Mo[g_selObj].objectoritem == 0;
}

// Pick the panel position from four candidates (right / above / below / left),
// clamped inside the safe band [8,1272]x[128,684] so it never touches the top
// toolbar or the bottom status bar.  A candidate overlapping the selected
// object's own silhouette is rejected first; then candidates covering another
// object's click anchor are demoted so neighbouring objects stay clickable.
bool ObjPanelCompute(ObjPanelGeom &g)
{
    g.x = 8; g.y = 128; g.w = OP_W; g.h = OP_H;
    if (!ObjPanelVisible()) return false;
    const MAPOBJECT &mo = Mo[g_selObj];
    int ax = mo.x + mo.offx - Mapx;
    int ay = mo.y + mo.offy - Mapy;
    if (ax < 0 || ax > 1280 || ay < 124 || ay > 690) return false; // anchor scrolled off the view
    int l, t, r, b;
    ObjPanelVisualBounds(g_selObj, l, t, r, b);
    const int minX = 8, maxX = 1280 - 8 - OP_W;
    const int minY = 128, maxY = 684 - OP_H;
    const int candX[4] = { r + 12, ax - OP_W / 2, ax - OP_W / 2, l - 12 - OP_W };
    const int candY[4] = { ay - OP_H / 2, t - 12 - OP_H, b + 12, ay - OP_H / 2 };
    long long bestScore = -1;
    int bestX = minX, bestY = minY;
    for (int k = 0; k < 4; ++k)
    {
        int x = ClampInt(candX[k], minX, maxX);
        int y = ClampInt(candY[k], minY, maxY);
        int ox0 = x > l ? x : l, ox1 = (x + OP_W) < r ? (x + OP_W) : r;
        int oy0 = y > t ? y : t, oy1 = (y + OP_H) < b ? (y + OP_H) : b;
        int selOverlap = (ox1 > ox0 ? ox1 - ox0 : 0) * (oy1 > oy0 ? oy1 - oy0 : 0);
        int coveredAnchors = 0;
        for (int i = 0; i < (int)TotalMapObject; ++i)
        {
            if (i == g_selObj || Mo[i].objectoritem != 0) continue;
            int px = Mo[i].x + Mo[i].offx - Mapx;
            int py = Mo[i].y + Mo[i].offy - Mapy;
            if (px >= x - 12 && px <= x + OP_W + 12 && py >= y - 12 && py <= y + OP_H + 12) ++coveredAnchors;
        }
        long long score = (long long)k;
        score += (long long)coveredAnchors * 100000LL;
        if (selOverlap > 0) score += 1000000000LL + (long long)selOverlap * 1000LL;
        if (bestScore < 0 || score < bestScore) { bestScore = score; bestX = x; bestY = y; }
    }
    g.x = bestX; g.y = bestY;
    for (int i = 0; i < OPB_COUNT; ++i)
    {
        g.bx[i] = g.x + OP_BTN_X0 + (i % 4) * (OP_BTN_W + OP_BTN_GAP);
        g.by[i] = g.y + OP_BTN_Y0 + (i / 4) * (OP_BTN_H + OP_BTN_GAP);
    }
    return true;
}

bool ObjPanelPointIn(const ObjPanelGeom &g, int lx, int ly)
{
    return lx >= g.x && ly >= g.y && lx < g.x + g.w && ly < g.y + g.h;
}

int ObjPanelButtonAt(const ObjPanelGeom &g, int lx, int ly)
{
    for (int i = 0; i < OPB_COUNT; ++i)
        if (lx >= g.bx[i] && ly >= g.by[i] && lx < g.bx[i] + OP_BTN_W && ly < g.by[i] + OP_BTN_H) return i;
    return -1;
}

// ----- GDI vector icons (logical 1280x720 coordinates, scaled to the surface) -----
int ObjPanelSX(const drt::RGB565View &v, int x) { return (int)((long)x * v.width / 1280); }
int ObjPanelSY(const drt::RGB565View &v, int y) { return (int)((long)y * v.height / 720); }
int ObjPanelSW(const drt::RGB565View &v, int n) { int s = (int)((long)n * v.width / 1280 + 0.5); return s < 1 ? 1 : s; }

void ObjPanelIconLine(HDC hdc, const drt::RGB565View &v, int x0, int y0, int x1, int y1, COLORREF c, int w)
{
    HPEN pen = CreatePen(PS_SOLID, ObjPanelSW(v, w), c);
    HGDIOBJ old = SelectObject(hdc, pen);
    MoveToEx(hdc, ObjPanelSX(v, x0), ObjPanelSY(v, y0), NULL);
    LineTo(hdc, ObjPanelSX(v, x1), ObjPanelSY(v, y1));
    SelectObject(hdc, old);
    DeleteObject(pen);
}

void ObjPanelIconPoly(HDC hdc, const drt::RGB565View &v, const int *xy, int n, COLORREF outline, COLORREF fill, int ow)
{
    POINT pts[12];
    if (n > 12) n = 12;
    for (int i = 0; i < n; ++i) { pts[i].x = ObjPanelSX(v, xy[i * 2]); pts[i].y = ObjPanelSY(v, xy[i * 2 + 1]); }
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, ObjPanelSW(v, ow), outline);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    Polygon(hdc, pts, n);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

void ObjPanelIconArc(HDC hdc, const drt::RGB565View &v, int cx, int cy, int r, int a0, int a1, COLORREF c, int w)
{
    HPEN pen = CreatePen(PS_SOLID, ObjPanelSW(v, w), c);
    HGDIOBJ old = SelectObject(hdc, pen);
    const int steps = 16;
    for (int i = 0; i <= steps; ++i)
    {
        double a = (a0 + (a1 - a0) * i / steps) * 3.14159265358979 / 180.0;
        int x = cx + (int)(r * cos(a) + (a >= 0 ? 0.5 : -0.5));
        int y = cy + (int)(r * sin(a) + (a >= 0 ? 0.5 : -0.5));
        if (i == 0) MoveToEx(hdc, ObjPanelSX(v, x), ObjPanelSY(v, y), NULL);
        else LineTo(hdc, ObjPanelSX(v, x), ObjPanelSY(v, y));
    }
    SelectObject(hdc, old);
    DeleteObject(pen);
}

void ObjPanelIconRound(HDC hdc, const drt::RGB565View &v, int x0, int y0, int x1, int y1, int rad, COLORREF c, int w)
{
    HPEN pen = CreatePen(PS_SOLID, ObjPanelSW(v, w), c);
    HGDIOBJ op = SelectObject(hdc, pen);
    HGDIOBJ ob = SelectObject(hdc, GetStockObject(NULL_BRUSH));
    RoundRect(hdc, ObjPanelSX(v, x0), ObjPanelSY(v, y0), ObjPanelSX(v, x1), ObjPanelSY(v, y1),
              ObjPanelSW(v, rad), ObjPanelSW(v, rad));
    SelectObject(hdc, op);
    SelectObject(hdc, ob);
    DeleteObject(pen);
}

// icon = ObjPanelBtn index.  (cx,cy) = logical icon centre, bg = current button fill
// so occluding parts (pencil band, play cut-out, stacked sheets) blend in.
void ObjPanelDrawIcon(HDC hdc, const drt::RGB565View &v, int icon, int cx, int cy, COLORREF c, COLORREF bg)
{
    switch (icon)
    {
    case OPB_ADD:
        ObjPanelIconRound(hdc, v, cx - 11, cy - 11, cx + 11, cy + 11, 6, c, 2);
        ObjPanelIconLine(hdc, v, cx, cy - 6, cx, cy + 6, c, 3);
        ObjPanelIconLine(hdc, v, cx - 6, cy, cx + 6, cy, c, 3);
        break;
    case OPB_EDIT:
    {
        const int body[] = { cx - 4, cy + 8, cx + 10, cy - 6, cx + 6, cy - 10, cx - 8, cy + 4 };
        ObjPanelIconPoly(hdc, v, body, 4, c, c, 1);
        const int tip[] = { cx - 11, cy + 11, cx - 4, cy + 8, cx - 8, cy + 4 };
        ObjPanelIconPoly(hdc, v, tip, 3, c, c, 1);
        ObjPanelIconLine(hdc, v, cx - 7, cy + 3, cx - 3, cy + 7, bg, 1);
        break;
    }
    case OPB_DEL:
    {
        ObjPanelIconLine(hdc, v, cx - 10, cy - 7, cx + 10, cy - 7, c, 2);
        ObjPanelIconLine(hdc, v, cx - 4, cy - 7, cx - 4, cy - 10, c, 2);
        ObjPanelIconLine(hdc, v, cx - 4, cy - 10, cx + 4, cy - 10, c, 2);
        ObjPanelIconLine(hdc, v, cx + 4, cy - 10, cx + 4, cy - 7, c, 2);
        const int body[] = { cx - 7, cy - 4, cx + 7, cy - 4, cx + 5, cy + 11, cx - 5, cy + 11 };
        ObjPanelIconPoly(hdc, v, body, 4, c, c, 1);
        ObjPanelIconLine(hdc, v, cx - 2, cy, cx - 2, cy + 7, bg, 2);
        ObjPanelIconLine(hdc, v, cx + 2, cy, cx + 2, cy + 7, bg, 2);
        break;
    }
    case OPB_FRAME:
    {
        ObjPanelIconLine(hdc, v, cx - 11, cy - 9, cx + 1, cy - 9, c, 2);
        ObjPanelIconLine(hdc, v, cx - 11, cy - 9, cx - 11, cy + 2, c, 2);
        ObjPanelIconLine(hdc, v, cx - 11, cy + 2, cx + 1, cy + 2, c, 2);
        const int front[] = { cx - 4, cy - 3, cx + 11, cy - 3, cx + 11, cy + 10, cx - 4, cy + 10 };
        ObjPanelIconPoly(hdc, v, front, 4, c, c, 1);
        const int tri[] = { cx - 1, cy, cx - 1, cy + 7, cx + 5, cy + 3 };
        ObjPanelIconPoly(hdc, v, tri, 3, bg, bg, 1);
        break;
    }
    case OPB_COPY:
    {
        ObjPanelIconLine(hdc, v, cx - 10, cy - 10, cx + 2, cy - 10, c, 2);
        ObjPanelIconLine(hdc, v, cx - 10, cy - 10, cx - 10, cy + 2, c, 2);
        ObjPanelIconLine(hdc, v, cx + 2, cy - 10, cx + 2, cy + 2, c, 2);
        ObjPanelIconLine(hdc, v, cx - 10, cy + 2, cx + 2, cy + 2, c, 2);
        const int front[] = { cx - 3, cy - 3, cx + 10, cy - 3, cx + 10, cy + 10, cx - 3, cy + 10 };
        ObjPanelIconPoly(hdc, v, front, 4, c, bg, 2);
        break;
    }
    case OPB_UNDO:
    {
        ObjPanelIconArc(hdc, v, cx, cy + 1, 8, -10, -170, c, 2);
        const int head[] = { cx - 12, cy + 2, cx - 5, cy - 3, cx - 5, cy + 6 };
        ObjPanelIconPoly(hdc, v, head, 3, c, c, 1);
        break;
    }
    case OPB_RESTORE:
    {
        ObjPanelIconLine(hdc, v, cx - 10, cy - 7, cx - 10, cy + 8, c, 2);
        const int t1[] = { cx - 6, cy - 8, cx - 6, cy + 8, cx + 1, cy };
        const int t2[] = { cx + 2, cy - 8, cx + 2, cy + 8, cx + 9, cy };
        ObjPanelIconPoly(hdc, v, t1, 3, c, c, 1);
        ObjPanelIconPoly(hdc, v, t2, 3, c, c, 1);
        break;
    }
    case OPB_RESYNC:
    {
        ObjPanelIconArc(hdc, v, cx, cy, 8, -160, -20, c, 2);
        ObjPanelIconArc(hdc, v, cx, cy, 8, 20, 160, c, 2);
        const int h1[] = { cx + 10, cy + 2, cx + 4, cy - 2, cx + 11, cy - 4 };
        const int h2[] = { cx - 10, cy - 2, cx - 4, cy + 2, cx - 11, cy + 4 };
        ObjPanelIconPoly(hdc, v, h1, 3, c, c, 1);
        ObjPanelIconPoly(hdc, v, h2, 3, c, c, 1);
        break;
    }
    default:
        break;
    }
}

void ObjPanelRender(HDC hdc, const drt::RGB565View &v)
{
    ObjPanelGeom g;
    if (!ObjPanelCompute(g)) return;
    const COLORREF cGold = RGB(236, 208, 144), cBorder = RGB(196, 160, 92);
    FillHud(g.x - 2, g.y - 2, g.w + 4, g.h + 4, RGB(8, 10, 14)); // drop shadow
    FillHud(g.x, g.y, g.w, g.h, RGB(18, 22, 28));
    FrameWorld(g.x, g.y, g.w, g.h, 1, cBorder);
    FrameWorld(g.x + 1, g.y + 1, g.w - 2, g.h - 2, 1, RGB(56, 50, 38));
    FillHud(g.x + 8, g.y + 25, g.w - 16, 1, RGB(74, 64, 44));
    FillHud(g.x + 8, g.y + 114, g.w - 16, 1, RGB(74, 64, 44));

    char title[96];
    snprintf(title, sizeof(title), "物件 #%d  ·  id=%d", g_selObj, (int)Mo[g_selObj].id);
    TextHud(hdc, v, g.x + 10, g.y + 6, title, cGold, true);

    const bool frameOk = (g_selObj >= 0 && g_selObj < (int)TotalMapObject &&
                          Mo[g_selObj].id >= 1 && Mo[g_selObj].id <= MAX_MAPOBJECTIMAGE &&
                          MoImage[Mo[g_selObj].id - 1].nFrameCount > 1);
    for (int i = 0; i < OPB_COUNT; ++i)
    {
        const bool hov = (i == g_objPanelHover);
        const COLORREF fill = hov ? RGB(64, 80, 102) : RGB(32, 40, 50);
        FillHud(g.bx[i], g.by[i], OP_BTN_W, OP_BTN_H, fill);
        FrameWorld(g.bx[i], g.by[i], OP_BTN_W, OP_BTN_H, hov ? 2 : 1,
                   hov ? RGB(250, 214, 140) : RGB(84, 76, 58));
        COLORREF ic;
        if (i == OPB_DEL) ic = hov ? RGB(255, 178, 150) : RGB(236, 140, 128);
        else if (i == OPB_FRAME && !frameOk) ic = RGB(104, 108, 114);
        else ic = hov ? RGB(255, 240, 200) : RGB(226, 198, 138);
        ObjPanelDrawIcon(hdc, v, i, g.bx[i] + OP_BTN_W / 2, g.by[i] + OP_BTN_H / 2, ic, fill);
    }

    const char *hint = "点击图标操作 · 右键移动";
    if (g_objPanelHover >= 0 && g_objPanelHover < OPB_COUNT) hint = kObjPanelHint[g_objPanelHover];
    TextHud(hdc, v, g.x + 10, g.y + 119, hint, g_objPanelHover >= 0 ? RGB(250, 226, 170) : RGB(154, 160, 168), false);
}

// Execute one panel button.  Reuses the exact keyboard/toolbar paths (F / Z /
// Shift+Z / R / picker / D / C) so selection-preserve and replay semantics stay
// identical; the panel only adds anchoring + auto-close on invalidation.
void ObjPanelActivate(int btn)
{
    if (btn < 0 || btn >= OPB_COUNT) return;
    if (g_selObj < 0 || g_selObj >= (int)TotalMapObject) return;
    const int idx = g_selObj;
    if (btn != OPB_COPY) g_objPanelWantSel = -1;
    switch (btn)
    {
    case OPB_ADD:
        g_placeObjId = 0;
        g_objPanelHover = -1;
        PickerOpen(PK_OBJECT, 1);
        break;
    case OPB_EDIT:
        g_objPanelHover = -1;
        PickerOpen(PK_OBJECT, 0);
        break;
    case OPB_DEL:
        if (g_pending || g_syncing || !g_syncComplete) { SetStatus("请稍候，上一个请求仍在等待回执…"); return; }
        {
            char b[64];
            snprintf(b, sizeof(b), "D %d", idx);
            g_selObj = -1;
            g_objPanelAnchored = false;
            g_objPanelHover = -1;
            SendObjectCmd(b);
            Trace("panel delete idx=%d", idx);
        }
        break;
    case OPB_FRAME:
        GmDevMapOnKeyDown('F', 1);
        break;
    case OPB_COPY:
        if (g_pending || g_syncing || !g_syncComplete) { SetStatus("请稍候，上一个请求仍在等待回执…"); return; }
        {
            int tx = (Mo[idx].x + Mo[idx].offx) / TILE_SIZE;
            int ty = (Mo[idx].y + Mo[idx].offy) / TILE_SIZE;
            static const int dxs[4] = { 1, -1, 0, 0 };
            static const int dys[4] = { 0, 0, 1, -1 };
            int dx = -1, dy = -1;
            for (int k = 0; k < 4; ++k)
                if (InMap(tx + dxs[k], ty + dys[k])) { dx = tx + dxs[k]; dy = ty + dys[k]; break; }
            if (dx < 0) { SetStatus("物件旁没有可放置副本的地块"); return; }
            char b[96];
            snprintf(b, sizeof(b), "C %d %d %d", idx, dx * TILE_SIZE + TILE_SIZE / 2, dy * TILE_SIZE + TILE_SIZE / 2);
            g_objPanelWantSel = (int)TotalMapObject; // new copy index after replay
            g_selObj = -1;
            g_objPanelAnchored = false;
            g_objPanelHover = -1;
            SendObjectCmd(b);
            Trace("panel copy idx=%d -> tile(%d,%d) want=%d", idx, dx, dy, g_objPanelWantSel);
        }
        break;
    case OPB_UNDO:
        if (g_pending) { SetStatus("请稍候，上一个请求仍在等待回执…"); return; }
        g_objPanelAnchored = false;
        g_objPanelHover = -1;
        SendMutation(GMDEV_MAP_OP_REVERT, "last");
        break;
    case OPB_RESTORE:
        if (g_pending) { SetStatus("请稍候，上一个请求仍在等待回执…"); return; }
        g_objPanelAnchored = false;
        g_objPanelHover = -1;
        SendMutation(GMDEV_MAP_OP_REVERT, "all");
        break;
    case OPB_RESYNC:
        GmDevMapOnKeyDown('R', 1);
        break;
    default:
        break;
    }
}

void DoObjectSelect(int lx, int ly)
{
    // 1) legacy hit rule: nearest object anchor within 14px (unchanged).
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
    // 2) MAP-OBJ-PANEL: clicking anywhere on a visible sprite body (not just the
    //    small anchor marker) now selects that object, so a painter can simply
    //    click the cabinet/flower and get the floating action panel.  The frame
    //    rectangle is inset 10% (max 10px) to ignore transparent sprite margins;
    //    among overlapping bodies the smallest one wins (most specific).
    if (best < 0)
    {
        int bestArea = 0x7fffffff, bestDist = 0x7fffffff;
        for (int i = 0; i < (int)TotalMapObject; ++i)
        {
            if (Mo[i].objectoritem != 0) continue;
            int l, t, r, b;
            ObjPanelVisualBounds(i, l, t, r, b);
            int w = r - l, h = b - t;
            int ix = w / 10; if (ix > 10) ix = 10;
            int iy = h / 10; if (iy > 10) iy = 10;
            if (lx < l + ix || lx >= r - ix || ly < t + iy || ly >= b - iy) continue;
            int px = Mo[i].x + Mo[i].offx - Mapx, py = Mo[i].y + Mo[i].offy - Mapy;
            int dx = lx - px, dy = ly - py;
            int d = dx * dx + dy * dy;
            int area = w * h;
            if (area < bestArea || (area == bestArea && d < bestDist)) { bestArea = area; bestDist = d; best = i; }
        }
    }
    g_selObj = best;
    g_objPanelAnchored = (best >= 0);
    g_objPanelHover = -1;
    if (best >= 0) SetStatus("已选物件 #%d（id=%d，视觉物件）— 浮动面板可新增/编辑/删除", best, (int)Mo[best].id);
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
    g_warpFieldFocus = WARP_NONE;
    g_warpFieldFresh = false;
    g_warpEditDirty = false;
    g_warpFeedback.clear();
    g_warpFeedbackErr = false;
    WarpEditLoadFromSelection();
    if (best >= 0)
    {
        const WarpRec &wr = g_warps[best];
        strncpy(g_targetMap, wr.map.c_str(), sizeof(g_targetMap) - 1);
        g_targetMap[sizeof(g_targetMap) - 1] = 0;
        g_targetX = wr.tx; g_targetY = wr.ty; g_targetCustom = true;
        WarpEnsureVisible();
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
        if (g_mode == MODE_SPAWN)
        {
            SpawnSelectAt((int)g_pointMouseX, (int)g_pointMouseY);
        }
        else if (g_mode == MODE_ATTR)
        {
            g_dragBtn = 1; g_dragSx = g_dragEx = tx; g_dragSy = g_dragEy = ty;
            SetCapture(g_hwndMain);
        }
        else if (g_mode == MODE_TILE)
        {
            if (!g_tileBrushBits && !InMap(g_tileSrcX, g_tileSrcY)) { PickTile(tx, ty); return; }
            g_dragBtn = 1; g_dragSx = g_dragEx = tx; g_dragSy = g_dragEy = ty;
            SetCapture(g_hwndMain);
        }
        else if (g_mode == MODE_OBJ)
        {
            if (g_placeObjId > 0)
            {
                if (!InMap(tx, ty)) { SetStatus("光标不在有效地图格"); return; }
                if (g_pending || g_syncing) { SetStatus("上一个请求仍在处理，请稍候再落位…"); return; }
                char b[96];
                snprintf(b, sizeof(b), "A %d %d %d", g_placeObjId, tx * TILE_SIZE + TILE_SIZE / 2, ty * TILE_SIZE + TILE_SIZE / 2);
                SetStatus("放置 物件 #%d 于 (%d,%d)，可继续左键连续放置；右键/Esc 取消", g_placeObjId, tx, ty);
                SendObjectCmd(b);
            }
            else DoObjectSelect((int)g_pointMouseX, (int)g_pointMouseY);
        }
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
            if (g_placeObjId > 0)
            {
                g_placeObjId = 0;
                SetStatus("已取消放置模式；左键选择 / 右键移动 / E 替换 / Delete 删除");
                return;
            }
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
            if (id >= 0 && !g_pending && !g_syncing)
            {
                char b[96]; snprintf(b, sizeof(b), "move %d %d %d", id, tx, ty);
                g_warpFieldFocus = WARP_NONE;
                g_warpFieldFresh = false;
                WarpPanelFeedback("已提交移动触发格，等待回执并重同步…", false);
                SendWarpCmd(b);
            }
            else if (id >= 0) WarpPanelFeedback("上一个请求仍在处理，请稍候…", true);
            else { WarpPanelFeedback("先左键选择一个传送点，或把光标移到地图上按 A/N 新增", true); }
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
    // MAP-UX-1 (B): attribute overlays are strictly limited to the attribute mode.
    if (g_mode == MODE_ATTR)
    {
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
    }

    // Tile source + brush preview (TILE mode only; ground mode never shows it).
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
    // MAP-UX-1 (A): in placement mode show a ghost preview at the cursor + anchor.
    if (g_mode == MODE_OBJ)
    {
        if (g_placeObjId > 0 && InMap(g_cursorX, g_cursorY))
        {
            int cx = g_cursorX * TILE_SIZE + TILE_SIZE / 2 - Mapx;
            int cy = g_cursorY * TILE_SIZE + TILE_SIZE / 2 - Mapy;
            HBITMAP bmp = PickerThumb(PK_OBJECT, g_placeObjId);
            if (bmp)
            {
                HDC mem = CreateCompatibleDC(hdc);
                HGDIOBJ old = SelectObject(mem, bmp);
                SetStretchBltMode(hdc, COLORONCOLOR);
                StretchBlt(hdc, cx - 32, cy - 32, 64, 64, mem, 0, 0, 64, 64, SRCCOPY);
                SelectObject(mem, old);
                DeleteDC(mem);
            }
            FrameWorld(cx - 12, cy - 12, 24, 24, 2, RGB(20, 16, 10));
            FrameWorld(cx - 10, cy - 10, 20, 20, 2, RGB(130, 255, 160));
            FillWorld(cx - 1, cy - 1, 3, 3, RGB(255, 255, 255));
        }
        for (int i = 0; i < (int)TotalMapObject; ++i)
        {
            if (Mo[i].objectoritem != 0) continue;
            int px = Mo[i].x + Mo[i].offx - Mapx;
            int py = Mo[i].y + Mo[i].offy - Mapy;
            if (px < -20 || py < -20 || px > v.width + 20 || py > v.height + 20) continue;
            bool sel = (i == g_selObj);
            COLORREF c = sel ? RGB(255, 90, 90) : RGB(255, 205, 80);
            FrameWorld(px - 9, py - 9, 18, 18, 2, RGB(20, 16, 10));
            FrameWorld(px - 7, py - 7, 14, 14, sel ? 2 : 1, c);
            FrameWorld(px - 2, py - 2, 4, 4, 1, c);
        }
    }

    if (g_mode == MODE_SPAWN) RenderSpawnWorld();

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

    if (g_picker.kind != PK_NONE) { RenderPicker(hdc, v); return; }
    const COLORREF cBg = RGB(18, 22, 28), cBorder = RGB(196, 160, 92);
    const COLORREF cGold = RGB(236, 208, 144), cText = RGB(234, 234, 226), cDim = RGB(160, 166, 174);
    const COLORREF cRed = RGB(244, 140, 126), cGreen = RGB(130, 226, 150);
    FillHud(4, 4, 1272, 118, cBg);
    FrameWorld(4, 4, 1272, 118, 1, cBorder); // same logical rectangle (HUD bar)
    FillHud(4, 122, 1272, 1, cBorder);

    char line[512];
    snprintf(line, sizeof(line), "GM 地图编辑  —  方向键移动镜头  ·  F10 / Esc 退出  ·  Tab 切换模式: [%s]  地图 %s %dx%d  光标 (%d,%d)",
             kModeName[g_mode], MapName, MapW(), MapH(), g_cursorX, g_cursorY);
    TextHud(hdc, v, 18, 10, line, cGold, true);
    RenderCamSpeed(hdc, v);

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
        char bdesc[128] = "（未选择：左侧点选或右键吸取）";
        if (g_tileBrushBits)
        {
            TILE bt = TileFromBits(g_tileBrushBits);
            snprintf(bdesc, sizeof(bdesc), "back=%d front=%d roof=%d", (int)bt.back, (int)bt.front, (int)bt.roof);
        }
        snprintf(line, sizeof(line), "地块绘制: 整块 TILE 笔刷 [%s] · 使用 %d 格 · 笔刷大小=%d · 已选 %u/8%s · 左键拖动落笔 / 右键吸取",
                 bdesc, g_tileBrushUses, g_brush, (unsigned)g_tileBrushSel.size(),
                 g_tileBrushSel.size() >= 2 ? "（随机）" : "");
        TextHud(hdc, v, 18, 36, line, cText, false);
        TextHud(hdc, v, 18, 58, "左侧常驻笔刷库：搜索（英文/数字/ID）+ 全部/地面/前景/屋顶/复合 分类 + 4 列 64px 缩略图（滚轮/滚动条/上下键）", cGold, false);
        TextHud(hdc, v, 18, 80, "单击缩略图多选切换（最多 8 个，编号 1-8）：选多个 = 每个目标格随机抽一个落笔，整笔一次撤销；单选 = 固定", cDim, false);
        TextHud(hdc, v, 18, 100, "左键拖动=落笔  右键=吸取并同步选择  E/B=搜索聚焦/收起  [ ]=大小  Z=撤销  Shift+Z=恢复全部  R=重同步  Tab=切模式", cDim, false);
        // Current brush preview + action buttons (TILE mode only).
        int prevKind = PK_TILE, prevId = 0;
        if (g_tileBrushBits)
        {
            if (g_tileBrushIdx >= 0 && g_tileBrushIdx < (int)g_brushCatalog.size()) { prevKind = PK_TILEBRUSH; prevId = g_brushCatalog[g_tileBrushIdx].id; }
            else prevId = (int)TileFromBits(g_tileBrushBits).back;
            PickerDrawThumb(hdc, v, prevKind, prevId, 1000, 32, 40);
            FrameWorld(1000, 32, 40, 40, 1, cGreen);
        }
        else { FillHud(1000, 32, 40, 40, RGB(30, 36, 44)); FrameWorld(1000, 32, 40, 40, 1, cDim); }
        FillHud(1050, 32, 100, 26, RGB(34, 48, 60)); FrameWorld(1050, 32, 100, 26, 1, cBorder);
        TextHud(hdc, v, 1060, 36, "搜索 B", cGold, true);
        FillHud(1154, 32, 106, 26, RGB(34, 48, 60)); FrameWorld(1154, 32, 106, 26, 1, cBorder);
        TextHud(hdc, v, 1166, 36, "撤销 Z", cText, false);
        FillHud(1050, 62, 100, 26, RGB(34, 48, 60)); FrameWorld(1050, 62, 100, 26, 1, cBorder);
        TextHud(hdc, v, 1058, 66, "恢复全部", cText, false);
        FillHud(1154, 62, 106, 26, RGB(34, 48, 60)); FrameWorld(1154, 62, 106, 26, 1, cBorder);
        TextHud(hdc, v, 1166, 66, "重新同步 R", cText, false);
    }
    else if (g_mode == MODE_OBJ)
    {
        if (g_placeObjId > 0)
        {
            snprintf(line, sizeof(line), "放置模式: 将添加物件 #%d  —  左键点击地图落位（可连续放置）  右键 / Esc 取消  Tab 取消并切模式", g_placeObjId);
            TextHud(hdc, v, 18, 36, line, cGreen, true);
            TextHud(hdc, v, 18, 58, "光标处 = 物件缩略图预览 + 绿色锚点框（锚点即落位中心）；落位写入 overlay「O A <id> <x> <y>」", cGold, false);
            TextHud(hdc, v, 18, 80, "新物件为纯视觉物件：落位后右键/Esc 退出放置，再左键选择，可替换 E / 换帧 F / 移动 / 复制 / 删除 Delete", cDim, false);
            TextHud(hdc, v, 18, 100, "Z 撤销上一步 / Shift+Z 恢复全部；R 重同步；F10 重新进入后新物件仍在（overlay 重放）", cDim, false);
        }
        else
        {
            snprintf(line, sizeof(line), "视觉物件: 左键选择  右键移动  C 复制  Delete 删除  E 替换（缩略图列表）  F 切换帧（多帧物件）  + 新增物件");
            TextHud(hdc, v, 18, 36, line, cText, false);
            if (g_selObj >= 0 && g_selObj < (int)TotalMapObject)
                snprintf(line, sizeof(line), "已选 #%d  id=%d  x=%d y=%d  当前 Mo 总数=%u", g_selObj, Mo[g_selObj].id, Mo[g_selObj].x, Mo[g_selObj].y, (unsigned)TotalMapObject);
            else
                snprintf(line, sizeof(line), "未选物件；当前 Mo 总数=%u。标记仅在物件模式显示，移动/复制/删除后服务端 overlay 立即重放。", (unsigned)TotalMapObject);
            TextHud(hdc, v, 18, 58, line, cGold, false);
            TextHud(hdc, v, 18, 80, "替换 E / 新增：列表带缩略图、中文+英文名、可搜索；替换/新增/删除只写 overlay O 行，不改原 .toi2 与服务端碰撞。", cDim, false);
            TextHud(hdc, v, 18, 100, "E=替换物件  N=新增物件  F=切换帧  左键=选择  右键=移动  C=复制  Delete=删除  Tab=切模式", cDim, false);
        }
        FillHud(1000, 34, 140, 26, g_placeObjId > 0 ? RGB(38, 92, 60) : RGB(36, 62, 48));
        FrameWorld(1000, 34, 140, 26, 1, g_placeObjId > 0 ? cGreen : cGold);
        TextHud(hdc, v, 1010, 38, g_placeObjId > 0 ? "+ 新增物件(放置中)" : "+ 新增物件", cGold, true);
        FillHud(1000, 62, 78, 24, RGB(34, 48, 60)); FrameWorld(1000, 62, 78, 24, 1, cBorder);
        TextHud(hdc, v, 1008, 65, "替换 E", cGold, false);
        FillHud(1082, 62, 78, 24, RGB(34, 48, 60)); FrameWorld(1082, 62, 78, 24, 1, cBorder);
        TextHud(hdc, v, 1090, 65, "换帧 F", cText, false);
        FillHud(1164, 62, 100, 24, RGB(34, 48, 60)); FrameWorld(1164, 62, 100, 24, 1, cBorder);
        TextHud(hdc, v, 1172, 65, "删除 Del", cText, false);
        FillHud(1000, 90, 78, 24, RGB(34, 48, 60)); FrameWorld(1000, 90, 78, 24, 1, cBorder);
        TextHud(hdc, v, 1008, 93, "撤销 Z", cText, false);
        FillHud(1082, 90, 78, 24, RGB(34, 48, 60)); FrameWorld(1082, 90, 78, 24, 1, cBorder);
        TextHud(hdc, v, 1090, 93, "恢复全部", cText, false);
        FillHud(1164, 90, 100, 24, RGB(34, 48, 60)); FrameWorld(1164, 90, 100, 24, 1, cBorder);
        TextHud(hdc, v, 1172, 93, "重新同步 R", cText, false);
    }
    else if (g_mode == MODE_SPAWN)
    {
        snprintf(line, sizeof(line), "刷怪点编辑: 地图/清单左键选点  E 换怪物  A 光标新增  X 启停  Delete 重置/删除  G 全局设置  Z 撤销  Shift+Z 恢复原始  R 重同步");
        TextHud(hdc, v, 18, 36, line, cText, false);
        TextHud(hdc, v, 18, 58, "共 326 个 SKB 生成点（266 可编辑野生怪 + 60 只读守卫/假人/功能 NPC）；新点可自定义怪物、数量、范围、刷新秒", cGold, false);
        TextHud(hdc, v, 18, 80, "保护点只读；修改即生效（清该点活体并按新值补位）；新增点/新增怪物遵守全局总数上限。", cDim, false);
        TextHud(hdc, v, 18, 100, "方向键=移动镜头   Tab=切模式   Esc/F10=退出。右侧面板可点选清单、按钮与滑块。", cDim, false);
    }
    else
    {
        snprintf(line, sizeof(line), "传送点编辑: 右侧面板选点/编辑目标地图·X·Y·名称(类型标签) → 应用修改；A/N 光标新增；Delete 删除；T 预设；G 当前图；Z/Shift+Z；R 重同步");
        TextHud(hdc, v, 18, 36, line, cText, false);
        snprintf(line, sizeof(line), "当前传送点=%u（overlay W 行；基础 .map 无独立传送点表 → 无 base 行）  新增默认目标 = %s (%d,%d)  [预设%d; G=当前图 (%d,%d)]",
                 (unsigned)g_warps.size(),
                 g_targetMap, g_targetX, g_targetY, g_targetPreset + 1, MapW(), MapH());
        TextHud(hdc, v, 18, 58, line, cGold, false);
        if (g_selWarp >= 0 && g_selWarp < (int)g_warps.size())
        {
            const WarpRec &wr = g_warps[g_selWarp];
            snprintf(line, sizeof(line), "已选 #%d 名称=%s  触发格 (%d,%d) %dx%d  ->  %s (%d,%d)  修改后写 overlay W 行 + audit；Z/Shift+Z 可撤销/恢复",
                     wr.id, wr.name.c_str(), wr.x, wr.y, wr.w, wr.h, wr.map.c_str(), wr.tx, wr.ty);
        }
        else snprintf(line, sizeof(line), "踩入触发格后服务端 Tick() 调 MapMove；跨图目标需目标 MapServer 已启动（当前隔离仅 SCHOLIUM2）。");
        TextHud(hdc, v, 18, 80, line, cDim, false);
        TextHud(hdc, v, 18, 100, "左键=选点/选清单  右键地图=移动触发格  A/N=光标新增 1×1  T=预设(MA-IN/RENES_C/BARANTAN)  G=当前图/角色位  Delete=删除", cDim, false);
    }

    // bottom status bar
    FillHud(4, 690, 1272, 26, RGB(14, 18, 24));
    FrameWorld(4, 690, 1272, 26, 1, cBorder);
    COLORREF sc = g_pending ? cGold : (g_syncComplete ? cGreen : cRed);
    const char *opHint = "";
    if (g_mode == MODE_ATTR) opHint = "属性模式 · Z 撤销上一步 / Shift+Z 恢复原始";
    else if (g_mode == MODE_TILE) opHint = "地块模式 · B/E 笔刷库 · Z 撤销上一步 / Shift+Z 恢复全部 · R 重同步";
    else if (g_mode == MODE_OBJ) opHint = g_placeObjId > 0 ? "物件模式 · 放置中（左键落位 / 右键·Esc 取消）" : "物件模式 · N 新增 · E 替换 · Z 撤销 / Shift+Z 恢复全部";
    else if (g_mode == MODE_WARP) opHint = "传送点模式 · Z 撤销上一步 / Shift+Z 恢复全部";
    else opHint = "刷怪点模式 · Z 撤销 / Shift+Z 恢复原始";
    snprintf(line, sizeof(line), "状态: %s   |   %s   |   [%s] %s", g_status.c_str(),
             g_pending ? "等待服务端回执…" : (g_syncComplete ? "已同步" : "同步中"), kModeName[g_mode], opHint);
    TextHud(hdc, v, 14, 695, line, sc, false);
    if (g_mode == MODE_SPAWN) RenderSpawnPanel(hdc, v);
    if (g_mode == MODE_OBJ) ObjPanelRender(hdc, v);
    if (g_mode == MODE_TILE) RenderTilePanel(hdc, v);
    if (g_mode == MODE_WARP) RenderWarpPanel(hdc, v);
    GdiFlush();
}


// ===================== M4b modal catalog picker =====================
const int PK_X = 60, PK_Y = 64, PK_W = 1160, PK_H = 606;
const int PK_LIST_Y = 150, PK_ROW_H = 46, PK_ROWS = 9;
// MAP-UX-ICON: the "+ 新增物件" picker (PK_OBJECT, ctx==1) uses 80x80
// thumbnails (2x the 40x40 used elsewhere) with taller rows.  Five 92px rows
// occupy 460px: list 150..610, footer at 638 -> fits 1280x720 without clipping.
const int PK_ADD_THUMB = 80, PK_ADD_ROW_H = 92, PK_ADD_ROWS = 5;
const int PK_SEARCH_X = 80, PK_SEARCH_Y = 102, PK_SEARCH_W = 640, PK_SEARCH_H = 30;
const int PK_TOGGLE_X = 740, PK_TOGGLE_Y = 102, PK_TOGGLE_W = 250, PK_TOGGLE_H = 30;
const int PK_CLOSE_X = PK_X + PK_W - 100, PK_CLOSE_Y = PK_Y + 12, PK_CLOSE_W = 76, PK_CLOSE_H = 26;
// Brush-library preview strip + undo buttons (bottom of the picker).
const int PK_BR_UNDO_X = PK_X + PK_W - 258, PK_BR_UNDO_Y = PK_Y + PK_H - 98, PK_BR_UNDO_W = 110, PK_BR_UNDO_H = 42;
const int PK_BR_ALL_X = PK_X + PK_W - 140, PK_BR_ALL_Y = PK_Y + PK_H - 98, PK_BR_ALL_W = 120, PK_BR_ALL_H = 42;

bool PKInRect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

// MAP-UX-ICON: layout selector.  Only the add-object context is enlarged; the
// replace-object picker, tile/ground/monster/brush pickers stay on the
// original 40px-thumb / 46px-row / 9-row geometry.
bool PickerAddObject() { return g_picker.kind == PK_OBJECT && g_picker.ctx == 1; }
int PickerRows() { return PickerAddObject() ? PK_ADD_ROWS : PK_ROWS; }
int PickerRowH() { return PickerAddObject() ? PK_ADD_ROW_H : PK_ROW_H; }
int PickerThumbPx() { return PickerAddObject() ? PK_ADD_THUMB : 40; }
int PickerListH() { return PickerRows() * PickerRowH(); }

std::string LowerStr(const std::string &in)
{
    std::string out;
    out.reserve(in.size());
    for (size_t i = 0; i < in.size(); ++i) out.push_back((char)tolower((unsigned char)in[i]));
    out.push_back(' ');
    return out;
}

bool ReadGbkLines(const char *rel, std::vector<std::string> &out)
{
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/%s", GetCurrentWorkingDirectory(), rel);
    FILE *fp = fopen(path, "rb");
    if (!fp) return false;
    char line[1024];
    while (fgets(line, sizeof(line), fp))
    {
        int n = (int)strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
        if (n > 0) out.push_back(std::string(line));
    }
    fclose(fp);
    return true;
}

std::vector<std::string> SplitTab(const std::string &line)
{
    std::vector<std::string> out;
    size_t s = 0;
    for (;;)
    {
        size_t p = line.find('\t', s);
        if (p == std::string::npos) { out.push_back(line.substr(s)); break; }
        out.push_back(line.substr(s, p - s));
        s = p + 1;
    }
    return out;
}

bool EnsureObjectCatalog()
{
    if (g_objCatLoaded) return !g_objCatalog.empty();
    g_objCatLoaded = true;
    std::vector<std::string> lines;
    if (!ReadGbkLines("data/gm-objects.tsv", lines)) return false;
    for (size_t i = 1; i < lines.size(); ++i)
    {
        std::vector<std::string> t = SplitTab(lines[i]);
        if (t.size() < 6) continue;
        PickerItem it;
        it.id = atoi(t[0].c_str());
        if (it.id <= 0) continue;
        it.zh = t[1]; it.en = t[2];
        char sub[160];
        snprintf(sub, sizeof(sub), "#%d · 帧 %s · %sx%s", it.id, t[3].c_str(), t[4].c_str(), t[5].c_str());
        it.sub = sub;
        g_objCatalog.push_back(it);
    }
    return !g_objCatalog.empty();
}

bool EnsureTileCatalog()
{
    if (g_tileCatLoaded) return !g_tileCatalog.empty();
    g_tileCatLoaded = true;
    std::vector<std::string> lines;
    if (!ReadGbkLines("data/gm-thumbs/gm-ground-tiles.tsv", lines)) return false;
    for (size_t i = 1; i < lines.size(); ++i)
    {
        std::vector<std::string> t = SplitTab(lines[i]);
        if (t.size() < 6) continue;
        PickerItem it;
        it.id = atoi(t[0].c_str());
        if (it.id <= 0) continue;
        it.zh = t[1]; it.en = t[2];
        char sub[160];
        snprintf(sub, sizeof(sub), "#%d · 源包 %s · 本图使用 %s 格", it.id, t[4].c_str(), t[3].c_str());
        it.sub = sub;
        g_tileCatalog.push_back(it);
    }
    return !g_tileCatalog.empty();
}

// MAP-UX-1 full-TILE brush library.  TSV (UTF-8/ASCII, tab separated):
//   id cat back front roof empty1 rooftype show fo uses sx sy map
// thumbnails: data/gm-thumbs/brush/<id>.bmp (64x64).
bool EnsureBrushCatalog()
{
    if (g_brushCatLoaded) return !g_brushCatalog.empty();
    g_brushCatLoaded = true;
    std::vector<std::string> lines;
    if (!ReadGbkLines("data/gm-thumbs/gm-tilebrush.tsv", lines)) return false;
    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (lines[i].empty() || lines[i][0] == '#') continue;
        std::vector<std::string> t = SplitTab(lines[i]);
        if (t.size() < 13) continue;
        BrushItem b;
        b.id = atoi(t[0].c_str()); b.cat = atoi(t[1].c_str());
        b.back = atoi(t[2].c_str()); b.front = atoi(t[3].c_str()); b.roof = atoi(t[4].c_str());
        b.empty1 = atoi(t[5].c_str()); b.rooftype = atoi(t[6].c_str()); b.show = atoi(t[7].c_str());
        b.fo = atoi(t[8].c_str()); b.uses = atoi(t[9].c_str());
        b.sx = atoi(t[10].c_str()); b.sy = atoi(t[11].c_str());
        g_brushCatMap = t[12];
        if (b.id <= 0 || b.cat < 0 || b.cat > 3) continue;
        char nm[96];
        if (b.cat == 0)
            snprintf(nm, sizeof(nm), "地面·back %d", b.back);
        else if (b.cat == 1)
            snprintf(nm, sizeof(nm), "前景·back %d + front %d", b.back, b.front);
        else if (b.cat == 2)
            snprintf(nm, sizeof(nm), "屋顶·back %d + roof %d", b.back, b.roof);
        else
            snprintf(nm, sizeof(nm), "复合·back %d + front %d + roof %d", b.back, b.front, b.roof);
        b.zh = nm;
        b.en = kBrushCatEn[b.cat];
        char sb[200];
        snprintf(sb, sizeof(sb), "%s · back=%d front=%d roof=%d · 使用 %d 格 · 源格 (%d,%d)",
                 kBrushCatZh[b.cat], b.back, b.front, b.roof, b.uses, b.sx, b.sy);
        b.sub = sb;
        g_brushCatalog.push_back(b);
    }
    return !g_brushCatalog.empty();
}

bool EnsureMonsterCatalog()
{
    if (g_monCatLoaded) return !g_monsterCatalog.empty();
    g_monCatLoaded = true;
    std::vector<std::string> lines;
    if (!ReadGbkLines("data/gm-monsters.tsv", lines)) return false;
    for (size_t i = 1; i < lines.size(); ++i)
    {
        std::vector<std::string> t = SplitTab(lines[i]);
        if (t.size() < 5) continue;
        PickerItem it;
        it.id = atoi(t[0].c_str());
        if (it.id <= 0) continue;
        it.zh = t[1]; it.en = t[2];
        it.selectable = (t[4] == "monster");
        char sub[160];
        snprintf(sub, sizeof(sub), "Lv.%s · 模板 #%d · %s", t[3].c_str(), it.id, it.selectable ? "怪物" : "NPC");
        it.sub = sub;
        g_monsterCatalog.push_back(it);
    }
    return !g_monsterCatalog.empty();
}

void BuildPickerItems()
{
    g_pickItems.clear();
    const int kind = g_picker.kind;
    const std::string q = LowerStr(g_picker.query);
    std::map<int, int> used;
    for (int i = 0; i < (int)TotalMapObject; ++i) used[Mo[i].id]++;
    auto matches = [&](const PickerItem &it) -> bool {
        if (q.size() <= 1) return true;
        std::string hay = LowerStr(it.zh + " " + it.en + " " + it.sub);
        return hay.find(q) != std::string::npos;
    };
    if (kind == PK_OBJECT)
    {
        std::vector<PickerItem> list;
        for (size_t i = 0; i < g_objCatalog.size(); ++i)
        {
            const PickerItem &it = g_objCatalog[i];
            if (g_picker.onlyUsed && used.find(it.id) == used.end()) continue;
            if (!matches(it)) continue;
            list.push_back(it);
        }
        if (g_picker.onlyUsed)
            std::stable_sort(list.begin(), list.end(), [&](const PickerItem &a, const PickerItem &b) {
                int ca = used[a.id], cb = used[b.id];
                if (ca != cb) return ca > cb;
                return a.id < b.id;
            });
        g_pickItems.swap(list);
    }
    else if (kind == PK_TILE)
    {
        for (size_t i = 0; i < g_tileCatalog.size(); ++i)
            if (matches(g_tileCatalog[i])) g_pickItems.push_back(g_tileCatalog[i]);
    }
    else if (kind == PK_TILEBRUSH)
    {
        for (size_t i = 0; i < g_brushCatalog.size(); ++i)
        {
            const BrushItem &b = g_brushCatalog[i];
            if (g_picker.cat >= 0 && b.cat != g_picker.cat) continue;
            PickerItem it;
            it.id = b.id; it.zh = b.zh; it.en = b.en; it.sub = b.sub; it.selectable = true;
            if (matches(it)) g_pickItems.push_back(it);
        }
    }
    else if (kind == PK_MONSTER)
    {
        for (size_t i = 0; i < g_monsterCatalog.size(); ++i)
            if (g_monsterCatalog[i].selectable && matches(g_monsterCatalog[i])) g_pickItems.push_back(g_monsterCatalog[i]);
    }
    int maxScroll = (int)g_pickItems.size() - PickerRows();
    if (maxScroll < 0) maxScroll = 0;
    if (g_picker.scroll > maxScroll) g_picker.scroll = maxScroll;
    if (g_picker.scroll < 0) g_picker.scroll = 0;
    if (g_picker.sel >= (int)g_pickItems.size()) g_picker.sel = (int)g_pickItems.size() - 1;
    if (g_picker.sel < 0) g_picker.sel = 0;
}

void PickerClose()
{
    g_picker.kind = PK_NONE;
    g_picker.query[0] = 0;
    g_picker.scroll = 0;
    g_picker.sel = 0;
    g_picker.hover = -1;
    if (g_pickerScrollDrag) { g_pickerScrollDrag = false; ReleaseCapture(); }
    g_pickItems.clear();
    g_objPanelHover = -1;
}

void PickerOpen(int kind, int ctx)
{
    bool ok = false;
    if (kind == PK_OBJECT) ok = EnsureObjectCatalog();
    else if (kind == PK_TILE) ok = EnsureTileCatalog();
    else if (kind == PK_MONSTER) ok = EnsureMonsterCatalog();
    else if (kind == PK_TILEBRUSH)
    {
        ok = EnsureBrushCatalog();
        if (ok && g_brushCatMap != MapName)
        {
            SetStatus("地块笔刷库预生成于 %s，当前地图 %s 暂无笔刷库；仍可右键吸取绘制", g_brushCatMap.c_str(), MapName);
            return;
        }
    }
    if (!ok)
    {
        SetStatus("缺少笔刷/素材目录文件；请检查 data/gm-* 与 data/gm-thumbs 下的目录与缩略图");
        return;
    }
    g_picker.kind = kind;
    g_picker.ctx = ctx;
    g_picker.query[0] = 0;
    g_picker.scroll = 0;
    g_picker.sel = 0;
    g_picker.hover = -1;
    g_pickerScrollDrag = false;
    g_pickerScrollGrab = 0;
    g_picker.onlyUsed = (kind == PK_OBJECT && ctx != 1); // add-object defaults to 全部 3209
    g_picker.cat = -1;
    BuildPickerItems();
    // Put the currently relevant entry under the cursor so opening a picker
    // starts at the current object / texture / monster instead of the top.
    int wantId = -1;
    if (kind == PK_OBJECT)
    {
        if (ctx == 1 && g_placeObjId > 0) wantId = g_placeObjId;
        else if (g_selObj >= 0 && g_selObj < (int)TotalMapObject) wantId = Mo[g_selObj].id;
    }
    else if (kind == PK_TILE) wantId = g_groundSel;
    else if (kind == PK_TILEBRUSH && g_tileBrushIdx >= 0 && g_tileBrushIdx < (int)g_brushCatalog.size()) wantId = g_brushCatalog[g_tileBrushIdx].id;
    else if (kind == PK_MONSTER)
    {
        if (ctx == 1)
        {
            SpawnPoint *sp = SpawnSelected();
            if (sp) wantId = sp->npc;
        }
        else wantId = g_spawnNpcPick;
    }
    if (wantId > 0)
    {
        for (size_t i = 0; i < g_pickItems.size(); ++i)
            if (g_pickItems[i].id == wantId) { g_picker.sel = (int)i; break; }
        PickerEnsureVisible();
    }
}

void ApplyPickerSelection(int id)
{
    const int kind = g_picker.kind;
    const int ctx = g_picker.ctx;
    PickerClose();
    if (kind == PK_OBJECT)
    {
        if (ctx == 1)
        {
            g_placeObjId = id;
            g_selObj = -1;
            g_objPanelAnchored = false; g_objPanelHover = -1; g_objPanelWantSel = -1;
            SetStatus("放置模式: 物件 #%d；左键点击地图落位（可连续），右键/Esc 取消", id);
            return;
        }
        if (g_selObj < 0 || g_selObj >= (int)TotalMapObject) { SetStatus("先左键选择一个物件再替换"); return; }
        char b[64]; snprintf(b, sizeof(b), "R %d %d", g_selObj, id);
        SendObjectCmd(b);
    }
    else if (kind == PK_TILE)
    {
        g_groundSel = id;
        SetStatus("已选地表纹理 #%d；左键拖动绘制，右键吸取", id);
    }
    else if (kind == PK_TILEBRUSH)
    {
        for (size_t i = 0; i < g_brushCatalog.size(); ++i)
            if (g_brushCatalog[i].id == id) { SetTileBrush((int)i); break; }
    }
    else if (kind == PK_MONSTER)
    {
        g_spawnNpcPick = id;
        if (ctx == 1) SpawnApplyMonster(id);
        else if (ctx == 2) SpawnApplyNewMonster(id);
        else SetStatus("已选怪物模板 #%d", id);
    }
}

void PickerEnsureVisible()
{
    if (g_picker.sel < g_picker.scroll) g_picker.scroll = g_picker.sel;
    if (g_picker.sel >= g_picker.scroll + PickerRows()) g_picker.scroll = g_picker.sel - PickerRows() + 1;
    int maxScroll = (int)g_pickItems.size() - PickerRows();
    if (maxScroll < 0) maxScroll = 0;
    if (g_picker.scroll > maxScroll) g_picker.scroll = maxScroll;
    if (g_picker.scroll < 0) g_picker.scroll = 0;
}

// ---- MAP-UX-NAV picker navigation / scroll helpers --------------------------
// Root cause of the dead navigation reported by task-88: CEditWndMgr::SetTxt()
// sends a synthetic WM_KEYDOWN(VK_END, lParam=0) to EDIT children to move the
// caret.  The M2.1 EDIT-window key forwarding routes that message into
// PickerOnKeyDown, which treated it as a real End key and jumped sel/scroll to
// the last item several times a second.  Every user key (real keyboard,
// keybd_event, PostMessage/SendMessage) carries a non-zero repeat count in
// lParam, so lParam==0 is the synthetic caret key and must not move the list.
struct PickerScrollbarGeom { int trackX, trackY, trackW, trackH, thumbY, thumbH, maxScroll; };

// Shared by drawing and hit-testing so the visible thumb and the click/drag
// math always describe the same scroll range.  Returns false when the list fits
// and there is nothing to scroll.
bool PickerScrollbarGeomOf(PickerScrollbarGeom &sb)
{
    const int total = (int)g_pickItems.size();
    const int vis = PickerRows();
    sb.trackX = PK_X + PK_W - 30;
    sb.trackY = PK_LIST_Y;
    sb.trackW = 12;
    sb.trackH = PickerListH();
    sb.maxScroll = total - vis;
    if (sb.maxScroll < 0) sb.maxScroll = 0;
    sb.thumbY = sb.trackY;
    sb.thumbH = 0;
    if (total <= vis || sb.maxScroll <= 0) return false;
    int th = sb.trackH * vis / total;
    if (th < 24) th = 24;
    if (th > sb.trackH) th = sb.trackH;
    sb.thumbH = th;
    sb.thumbY = sb.trackY + (sb.trackH - th) * g_picker.scroll / sb.maxScroll;
    return true;
}

void PickerClampScroll()
{
    int maxScroll = (int)g_pickItems.size() - PickerRows();
    if (maxScroll < 0) maxScroll = 0;
    if (g_picker.scroll > maxScroll) g_picker.scroll = maxScroll;
    if (g_picker.scroll < 0) g_picker.scroll = 0;
}

// Select idx (clamped to the list) and scroll it into the visible page.
void PickerSelectIndex(int idx)
{
    const int n = (int)g_pickItems.size();
    if (n <= 0) { g_picker.sel = 0; PickerClampScroll(); return; }
    if (idx < 0) idx = 0;
    if (idx >= n) idx = n - 1;
    g_picker.sel = idx;
    PickerEnsureVisible();
}

// After a wheel / scrollbar scroll, keep the highlighted row inside the page
// instead of letting the selection silently disappear out of view.
void PickerKeepSelVisible()
{
    const int n = (int)g_pickItems.size();
    const int vis = PickerRows();
    if (n <= 0) { g_picker.sel = 0; PickerClampScroll(); return; }
    if (g_picker.sel < g_picker.scroll) g_picker.sel = g_picker.scroll;
    if (g_picker.sel >= g_picker.scroll + vis) g_picker.sel = g_picker.scroll + vis - 1;
    if (g_picker.sel >= n) g_picker.sel = n - 1;
    if (g_picker.sel < 0) g_picker.sel = 0;
}

// Convert a desired thumb top position into a scroll row (nearest row).
int PickerScrollForThumbTop(const PickerScrollbarGeom &sb, int thumbTop)
{
    const int travel = sb.trackH - sb.thumbH;
    if (travel <= 0) return 0;
    int ty = thumbTop - sb.trackY;
    if (ty < 0) ty = 0;
    if (ty > travel) ty = travel;
    return (int)(((long long)ty * sb.maxScroll + travel / 2) / travel);
}

bool PickerOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    if (g_picker.kind == PK_NONE) return false;
    if (lParam == 0)
    {
        // Synthetic caret VK_END from CEditWndMgr::SetTxt - never a user key.
        static DWORD lastSyntheticLog = 0;
        if (GetTickCount() - lastSyntheticLog > 1000)
        {
            lastSyntheticLog = GetTickCount();
            Trace("picker ignore synthetic caret key w=%u (lParam=0)", (unsigned)wParam);
        }
        return true;
    }
    Trace("picker key w=%u l=%ld sel=%d scroll=%d n=%u", (unsigned)wParam, (long)lParam, g_picker.sel, g_picker.scroll, (unsigned)g_pickItems.size());
    if (wParam == VK_ESCAPE || wParam == VK_F10) { PickerClose(); SetStatus("已取消选择"); return true; }
    if (wParam == VK_RETURN)
    {
        if (g_picker.sel >= 0 && g_picker.sel < (int)g_pickItems.size()) ApplyPickerSelection(g_pickItems[g_picker.sel].id);
        return true;
    }
    if (wParam == VK_UP) { PickerSelectIndex(g_picker.sel - 1); return true; }
    if (wParam == VK_DOWN) { PickerSelectIndex(g_picker.sel + 1); return true; }
    if (wParam == VK_PRIOR) { PickerSelectIndex(g_picker.sel - PickerRows()); return true; }
    if (wParam == VK_NEXT) { PickerSelectIndex(g_picker.sel + PickerRows()); return true; }
    if (wParam == VK_HOME) { PickerSelectIndex(0); return true; }
    if (wParam == VK_END) { PickerSelectIndex((int)g_pickItems.size() - 1); return true; }
    if (wParam == VK_TAB)
    {
        if (g_picker.kind == PK_OBJECT) { g_picker.onlyUsed = !g_picker.onlyUsed; g_picker.scroll = 0; g_picker.sel = 0; BuildPickerItems(); }
        else if (g_picker.kind == PK_TILEBRUSH)
        {
            g_picker.cat++;
            if (g_picker.cat > 3) g_picker.cat = -1;
            g_picker.scroll = 0; g_picker.sel = 0; BuildPickerItems();
        }
        return true;
    }
    if (wParam == VK_BACK)
    {
        size_t n = strlen(g_picker.query);
        if (n > 0) { g_picker.query[n - 1] = 0; g_picker.scroll = 0; g_picker.sel = 0; BuildPickerItems(); }
        return true;
    }
    char add = 0;
    if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9')) add = (char)tolower((int)wParam);
    else if (wParam == VK_SPACE) add = ' ';
    else if (wParam == VK_OEM_MINUS) add = '-';
    else if (wParam == VK_OEM_PERIOD || wParam == VK_DECIMAL) add = '.';
    if (add)
    {
        size_t n = strlen(g_picker.query);
        if (n + 1 < sizeof(g_picker.query)) { g_picker.query[n] = add; g_picker.query[n + 1] = 0; g_picker.scroll = 0; g_picker.sel = 0; BuildPickerItems(); }
    }
    return true;
}

bool PickerOnWheel(short delta)
{
    if (g_picker.kind == PK_NONE) return false;
    const int step = PickerAddObject() ? 2 : 3; // large 80px rows: 2 rows per notch
    g_picker.scroll -= (delta > 0) ? step : -step;
    PickerClampScroll();
    PickerKeepSelVisible();
    Trace("picker wheel delta=%d -> sel=%d scroll=%d n=%u", (int)delta, g_picker.sel, g_picker.scroll, (unsigned)g_pickItems.size());
    return true;
}

int PickerRowAt(int lx, int ly)
{
    if (lx < PK_X + 8 || lx >= PK_X + PK_W - 34) return -1;
    if (ly < PK_LIST_Y || ly >= PK_LIST_Y + PickerListH()) return -1;
    int r = (ly - PK_LIST_Y) / PickerRowH() + g_picker.scroll;
    if (r < 0 || r >= (int)g_pickItems.size()) return -1;
    return r;
}

bool PickerOnMouse(UINT message, int lx, int ly)
{
    if (g_picker.kind == PK_NONE) return false;
    if (message == WM_MOUSEMOVE)
    {
        if (g_pickerScrollDrag)
        {
            PickerScrollbarGeom sb;
            if (PickerScrollbarGeomOf(sb))
            {
                g_picker.scroll = PickerScrollForThumbTop(sb, ly - g_pickerScrollGrab);
                PickerClampScroll();
                PickerKeepSelVisible();
            }
            return true;
        }
        g_picker.hover = PickerRowAt(lx, ly);
        return true;
    }
    if (message == WM_LBUTTONUP)
    {
        if (g_pickerScrollDrag) { g_pickerScrollDrag = false; ReleaseCapture(); }
        return true;
    }
    if (message == WM_RBUTTONDOWN)
    {
        if (g_pickerScrollDrag) { g_pickerScrollDrag = false; ReleaseCapture(); }
        PickerClose(); SetStatus("已取消选择"); return true;
    }
    if (message == WM_LBUTTONDOWN)
    {
        Trace("picker click x=%d y=%d sel=%d scroll=%d n=%u", lx, ly, g_picker.sel, g_picker.scroll, (unsigned)g_pickItems.size());
        if (PKInRect(lx, ly, PK_CLOSE_X, PK_CLOSE_Y, PK_CLOSE_W, PK_CLOSE_H)) { PickerClose(); return true; }
        if (PKInRect(lx, ly, PK_TOGGLE_X, PK_TOGGLE_Y, PK_TOGGLE_W, PK_TOGGLE_H))
        {
            if (g_picker.kind == PK_OBJECT) { g_picker.onlyUsed = !g_picker.onlyUsed; g_picker.scroll = 0; g_picker.sel = 0; BuildPickerItems(); }
            else if (g_picker.kind == PK_TILEBRUSH)
            {
                g_picker.cat++;
                if (g_picker.cat > 3) g_picker.cat = -1;
                g_picker.scroll = 0; g_picker.sel = 0; BuildPickerItems();
            }
            return true;
        }
        if (g_picker.kind == PK_TILEBRUSH)
        {
            if (PKInRect(lx, ly, PK_BR_UNDO_X, PK_BR_UNDO_Y, PK_BR_UNDO_W, PK_BR_UNDO_H))
            {
                PickerClose();
                if (g_pending) { SetStatus("请稍候，上一个请求仍在等待回执…"); return true; }
                if (g_syncing || !g_syncComplete) { SetStatus("同步中，请稍候…"); return true; }
                SendMutation(GMDEV_MAP_OP_REVERT, "last");
                return true;
            }
            if (PKInRect(lx, ly, PK_BR_ALL_X, PK_BR_ALL_Y, PK_BR_ALL_W, PK_BR_ALL_H))
            {
                PickerClose();
                if (g_pending) { SetStatus("请稍候，上一个请求仍在等待回执…"); return true; }
                if (g_syncing || !g_syncComplete) { SetStatus("同步中，请稍候…"); return true; }
                SendMutation(GMDEV_MAP_OP_REVERT, "all");
                return true;
            }
        }
        // Scrollbar: press on the thumb to drag it, or click the track to jump
        // the thumb there (then keep dragging until the button is released).
        PickerScrollbarGeom sb;
        if (PickerScrollbarGeomOf(sb) && lx >= PK_X + PK_W - 40 && lx <= PK_X + PK_W - 14 &&
            ly >= PK_LIST_Y && ly < PK_LIST_Y + PickerListH())
        {
            if (ly >= sb.thumbY && ly < sb.thumbY + sb.thumbH)
            {
                g_pickerScrollGrab = ly - sb.thumbY;
            }
            else
            {
                // Centre the thumb on the click so track clicks land where expected.
                g_picker.scroll = PickerScrollForThumbTop(sb, ly - sb.thumbH / 2);
                PickerClampScroll();
                PickerKeepSelVisible();
                g_pickerScrollGrab = sb.thumbH / 2;
            }
            g_pickerScrollDrag = true;
            SetCapture(g_hwndMain);
            return true;
        }
        int r = PickerRowAt(lx, ly);
        if (r >= 0) { g_picker.sel = r; ApplyPickerSelection(g_pickItems[r].id); return true; }
        return true;
    }
    return true;
}

HBITMAP PickerThumb(int kind, int id)
{
    int key = kind * 1000000 + id;
    std::map<int, HBITMAP>::iterator it = g_thumbCache.find(key);
    if (it != g_thumbCache.end()) return it->second;
    if (g_thumbCache.size() > 500)
    {
        for (std::map<int, HBITMAP>::iterator i = g_thumbCache.begin(); i != g_thumbCache.end(); ++i)
            if (i->second) DeleteObject(i->second);
        g_thumbCache.clear();
    }
    char path[FILENAME_MAX];
    snprintf(path, sizeof(path), "%s/data/gm-thumbs/%s/%d.bmp", GetCurrentWorkingDirectory(),
             kind == PK_OBJECT ? "obj" : (kind == PK_TILEBRUSH ? "brush" : "tile"), id);
    HBITMAP bmp = (HBITMAP)LoadImageA(NULL, path, IMAGE_BITMAP, 0, 0, LR_LOADFROMFILE | LR_CREATEDIBSECTION);
    g_thumbCache[key] = bmp;
    return bmp;
}

void PickerDrawThumb(HDC hdc, const drt::RGB565View &v, int kind, int id, int lx, int ly, int size)
{
    int x = (int)((long)lx * v.width / 1280), y = (int)((long)ly * v.height / 720);
    int w = (int)((long)size * v.width / 1280), h = (int)((long)size * v.height / 720);
    if (kind == PK_MONSTER)
    {
        FillHud(lx, ly, size, size, RGB(28, 34, 44));
        char lb[32]; snprintf(lb, sizeof(lb), "#%d", id);
        TextHud(hdc, v, lx + 6, ly + 12, lb, RGB(190, 200, 210), false);
        return;
    }
    HBITMAP bmp = PickerThumb(kind, id);
    if (!bmp) { FillHud(lx, ly, size, size, RGB(30, 33, 38)); return; }
    HDC mem = CreateCompatibleDC(hdc);
    HGDIOBJ old = SelectObject(mem, bmp);
    if (kind == PK_OBJECT && size >= PK_ADD_THUMB - 8)
    {
        // MAP-UX-ICON: 64x64 source -> 80x80 display (1.25x upscale).  HALFTONE
        // averages source pixels into the destination instead of COLORONCOLOR's
        // blocky pixel replication, so the enlarged item/object thumbnails stay
        // smooth and legible.  The 40px (other pickers) and 56px (brush preview)
        // paths keep the original COLORONCOLOR behaviour.
        SetStretchBltMode(hdc, HALFTONE);
        SetBrushOrgEx(hdc, 0, 0, NULL);
    }
    else
    {
        SetStretchBltMode(hdc, COLORONCOLOR);
    }
    StretchBlt(hdc, x, y, w, h, mem, 0, 0, 64, 64, SRCCOPY);
    SelectObject(mem, old);
    DeleteDC(mem);
}

void RenderPicker(HDC hdc, const drt::RGB565View &v)
{
    {
        static int tSel = -1, tScroll = -1, tN = -1;
        int tn = (int)g_pickItems.size();
        if (tSel != g_picker.sel || tScroll != g_picker.scroll || tN != tn)
        {
            tSel = g_picker.sel; tScroll = g_picker.scroll; tN = tn;
            Trace("picker render sel=%d scroll=%d n=%d", tSel, tScroll, tN);
        }
    }
    const COLORREF bg = RGB(12, 16, 22), border = RGB(196, 160, 92), gold = RGB(240, 214, 150);
    const COLORREF text = RGB(232, 232, 224), dim = RGB(150, 158, 168), selbg = RGB(42, 66, 86), hoverbg = RGB(28, 40, 52);
    FillHud(PK_X, PK_Y, PK_W, PK_H, bg);
    FrameWorld(PK_X, PK_Y, PK_W, PK_H, 2, border);
    const char *title = "选择物件（替换当前物件）";
    if (g_picker.kind == PK_TILE) title = "选择地表纹理（缩略图素材）";
    else if (g_picker.kind == PK_TILEBRUSH) title = "地块笔刷库（整块 TILE：back+front+roof）";
    else if (g_picker.kind == PK_OBJECT && g_picker.ctx == 1) title = "选择要添加的物件（选中后进入放置模式）";
    else if (g_picker.kind == PK_MONSTER) title = g_picker.ctx == 2 ? "选择怪物（新增刷怪点）" : "选择怪物（替换该刷怪点模板）";
    char head[256];
    snprintf(head, sizeof(head), "%s   共 %u 项", title, (unsigned)g_pickItems.size());
    TextHud(hdc, v, PK_X + 20, PK_Y + 14, head, gold, true);
    FillHud(PK_CLOSE_X, PK_CLOSE_Y, PK_CLOSE_W, PK_CLOSE_H, RGB(40, 46, 56));
    FrameWorld(PK_CLOSE_X, PK_CLOSE_Y, PK_CLOSE_W, PK_CLOSE_H, 1, border);
    TextHud(hdc, v, PK_CLOSE_X + 14, PK_CLOSE_Y + 5, "关闭 Esc", text, false);

    // search box
    FillHud(PK_SEARCH_X, PK_SEARCH_Y, PK_SEARCH_W, PK_SEARCH_H, RGB(24, 30, 40));
    FrameWorld(PK_SEARCH_X, PK_SEARCH_Y, PK_SEARCH_W, PK_SEARCH_H, 1, RGB(120, 140, 160));
    char sch[128];
    snprintf(sch, sizeof(sch), "搜索: %s_", g_picker.query);
    TextHud(hdc, v, PK_SEARCH_X + 10, PK_SEARCH_Y + 6, sch, text, false);

    // filter toggle / info
    FillHud(PK_TOGGLE_X, PK_TOGGLE_Y, PK_TOGGLE_W, PK_TOGGLE_H, RGB(30, 38, 48));
    FrameWorld(PK_TOGGLE_X, PK_TOGGLE_Y, PK_TOGGLE_W, PK_TOGGLE_H, 1, border);
    char tg[128];
    if (g_picker.kind == PK_OBJECT)
        snprintf(tg, sizeof(tg), "范围: %s（Tab 切换）", g_picker.onlyUsed ? "本图已用" : "全部物件");
    else if (g_picker.kind == PK_TILE)
        snprintf(tg, sizeof(tg), "本图已用 435 种地表（全部带缩略图）");
    else if (g_picker.kind == PK_TILEBRUSH)
        snprintf(tg, sizeof(tg), "分类: %s（Tab / 点击切换）", g_picker.cat < 0 ? "全部" : kBrushCatZh[g_picker.cat]);
    else
        snprintf(tg, sizeof(tg), "仅显示可作刷怪模板的怪物（293 项，含狂暴/附魔变体）");
    TextHud(hdc, v, PK_TOGGLE_X + 10, PK_TOGGLE_Y + 7, tg, text, false);

    // rows
    const int rowH = PickerRowH();
    const int rowCount = PickerRows();
    const int thumb = PickerThumbPx();
    const bool addObj = PickerAddObject();
    for (int row = 0; row < rowCount; ++row)
    {
        int idx = g_picker.scroll + row;
        if (idx < 0 || idx >= (int)g_pickItems.size()) break;
        int y = PK_LIST_Y + row * rowH;
        const PickerItem &it = g_pickItems[idx];
        COLORREF rc = (idx == g_picker.sel) ? selbg : ((idx == g_picker.hover) ? hoverbg : bg);
        if (rc != bg) FillHud(PK_X + 12, y, PK_W - 54, rowH - 2, rc);
        if (idx == g_picker.sel) FrameWorld(PK_X + 12, y, PK_W - 54, rowH - 2, 1, gold);
        PickerDrawThumb(hdc, v, g_picker.kind, it.id, PK_X + 22, y + (rowH - thumb) / 2, thumb);
        char line[512];
        snprintf(line, sizeof(line), "%s  /  %s", it.zh.c_str(), it.en.c_str());
        // 80px rows: text block starts beside the icon (x=178) and is vertically
        // centred on the 80px thumbnail (lines at y+26 / y+50).  The original
        // 40px rows keep their exact old baselines (y+4 / y+24, x=134).
        const int textX = addObj ? (PK_X + 22 + PK_ADD_THUMB + 16) : (PK_X + 74);
        const int lineY = addObj ? (y + 26) : (y + 4);
        const int subY = addObj ? (y + 50) : (y + 24);
        TextHud(hdc, v, textX, lineY, line, text, idx == g_picker.sel);
        TextHud(hdc, v, textX, subY, it.sub.c_str(), dim, false);
    }
    if (g_pickItems.empty())
        TextHud(hdc, v, PK_X + 40, PK_LIST_Y + 30,
                g_picker.kind == PK_TILEBRUSH ? "无匹配笔刷：Backspace 删除搜索字，或 Tab 切换分类（全部/地面/前景/屋顶/复合）。"
                                              : "无匹配结果：Backspace 删除搜索字，或 Tab 切换「全部物件」范围。", dim, false);

    // scrollbar (track = visible list height: 460px for the 5 big rows, 414px otherwise);
    // shared geometry helper keeps the painted thumb in sync with click/drag/wheel.
    PickerScrollbarGeom sb;
    FillHud(PK_X + PK_W - 30, PK_LIST_Y, 12, PickerListH(), RGB(26, 32, 40));
    if (PickerScrollbarGeomOf(sb))
        FillHud(sb.trackX + 1, sb.thumbY, 10, sb.thumbH, gold);

    if (g_picker.kind == PK_TILEBRUSH)
    {
        // Current brush preview + description (bottom strip).
        FillHud(PK_X + 12, PK_Y + PK_H - 104, PK_W - 24, 68, RGB(22, 28, 36));
        FrameWorld(PK_X + 12, PK_Y + PK_H - 104, PK_W - 24, 68, 1, RGB(90, 110, 130));
        if (g_picker.sel >= 0 && g_picker.sel < (int)g_pickItems.size())
        {
            const PickerItem &pit = g_pickItems[g_picker.sel];
            PickerDrawThumb(hdc, v, PK_TILEBRUSH, pit.id, PK_X + 22, PK_Y + PK_H - 98, 56);
            char pv[320];
            snprintf(pv, sizeof(pv), "当前笔刷: %s  /  %s", pit.zh.c_str(), pit.en.c_str());
            TextHud(hdc, v, PK_X + 90, PK_Y + PK_H - 98, pv, gold, true);
            TextHud(hdc, v, PK_X + 90, PK_Y + PK_H - 74, pit.sub.c_str(), text, false);
            TextHud(hdc, v, PK_X + 90, PK_Y + PK_H - 52, "点击行 / Enter 选用 · 左键拖动落笔 · 右键吸取 · 撤销/恢复在右侧", dim, false);
        }
        FillHud(PK_BR_UNDO_X, PK_BR_UNDO_Y, PK_BR_UNDO_W, PK_BR_UNDO_H, RGB(46, 58, 70));
        FrameWorld(PK_BR_UNDO_X, PK_BR_UNDO_Y, PK_BR_UNDO_W, PK_BR_UNDO_H, 1, border);
        TextHud(hdc, v, PK_BR_UNDO_X + 14, PK_BR_UNDO_Y + 11, "撤销 Z", text, true);
        FillHud(PK_BR_ALL_X, PK_BR_ALL_Y, PK_BR_ALL_W, PK_BR_ALL_H, RGB(46, 58, 70));
        FrameWorld(PK_BR_ALL_X, PK_BR_ALL_Y, PK_BR_ALL_W, PK_BR_ALL_H, 1, border);
        TextHud(hdc, v, PK_BR_ALL_X + 8, PK_BR_ALL_Y + 11, "恢复全部", text, true);
        TextHud(hdc, v, PK_X + 20, PK_Y + PK_H - 32,
                "搜索英文/数字/ID（如 复合、back 8、front 12）· ↑↓/PgUp/PgDn/滚轮 · 单击行/Enter 选笔刷 · Tab 切分类 · Esc 关闭（笔刷保留）",
                dim, false);
    }
    else
    {
        // footer
        TextHud(hdc, v, PK_X + 20, PK_Y + PK_H - 32,
                "输入英文/数字/ID 搜索（不支持中文输入）；↑↓ 选择 · PgUp/PgDn · 滚轮 · 单击行/Enter 应用 · Esc 取消 · Tab 本图/全部",
                dim, false);
    }
}


// ===================== M4b spawn point editor =====================
const int SP_X = 858, SP_Y = 128, SP_W = 414, SP_H = 540;
const int SP_LIST_Y = 384, SP_ROW_H = 27, SP_ROWS = 9;
const int SP_BTN_GLOBAL_X = SP_X + SP_W - 96, SP_BTN_GLOBAL_Y = SP_Y + 6;
const int SP_BTN_ADD_X = SP_X + SP_W - 170, SP_BTN_ADD_Y = SP_Y + 6;
const int SP_BTN_MON_X = SP_X + 330, SP_BTN_MON_Y = SP_Y + 52;
const int SP_BTN_CNT_M_X = SP_X + 248, SP_BTN_CNT_M_Y = SP_Y + 84;
const int SP_BTN_CNT_P_X = SP_X + 282, SP_BTN_CNT_P_Y = SP_Y + 84;
const int SP_BTN_RNG_M_X = SP_X + 248, SP_BTN_RNG_M_Y = SP_Y + 112;
const int SP_BTN_RNG_P_X = SP_X + 282, SP_BTN_RNG_P_Y = SP_Y + 112;
const int SP_BTN_RES_M_X = SP_X + 248, SP_BTN_RES_M_Y = SP_Y + 140;
const int SP_BTN_RES_P_X = SP_X + 282, SP_BTN_RES_P_Y = SP_Y + 140;
const int SP_BTN_TOG_X = SP_X + 18, SP_BTN_TOG_Y = SP_Y + 178;
const int SP_BTN_RST_X = SP_X + 128, SP_BTN_RST_Y = SP_Y + 178;
const int SP_SCROLL_UP_Y = SP_LIST_Y - 24;
const int SP_SCROLL_DN_Y = SP_LIST_Y + SP_ROWS * SP_ROW_H;
const int SP_BTN_W = 28, SP_BTN_H = 22;

int SpawnFind(int id)
{
    for (size_t i = 0; i < g_spawn.size(); ++i) if (g_spawn[i].id == id) return (int)i;
    return -1;
}

SpawnPoint *SpawnSelected()
{
    int i = SpawnFind(g_selSpawn);
    if (i < 0) return NULL;
    return &g_spawn[i];
}

std::string SpawnNpcName(int npc)
{
    EnsureMonsterCatalog();
    for (size_t i = 0; i < g_monsterCatalog.size(); ++i)
        if (g_monsterCatalog[i].id == npc) return g_monsterCatalog[i].zh + " / " + g_monsterCatalog[i].en;
    char b[48]; snprintf(b, sizeof(b), "未知模板 #%d", npc);
    return b;
}

std::string SpawnStatus(const SpawnPoint &p)
{
    if (!p.enabled) return p.origin == 0 ? "已禁用" : "已禁用";
    if (p.origin == 1) return "新增";
    return p.edited ? "已定制" : "默认";
}

void SpawnEnsureVisible()
{
    int i = SpawnFind(g_selSpawn);
    if (i < 0) return;
    if (i < g_spawnScroll) g_spawnScroll = i;
    if (i >= g_spawnScroll + SP_ROWS) g_spawnScroll = i - SP_ROWS + 1;
    int maxScroll = (int)g_spawn.size() - SP_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (g_spawnScroll > maxScroll) g_spawnScroll = maxScroll;
    if (g_spawnScroll < 0) g_spawnScroll = 0;
}

bool SpawnParseSync(const std::string &text)
{
    g_spawn.clear();
    g_spawnBaseCount = 0; g_spawnCustomCount = 0; g_spawnNextId = 100001;
    bool sawEnd = false;
    const char *p = text.c_str();
    while (*p)
    {
        const char *e = p;
        while (*e && *e != '\n') ++e;
        std::string line(p, (size_t)(e - p));
        if (!line.empty() && line[line.size() - 1] == '\r') line.resize(line.size() - 1);
        p = *e ? e + 1 : e;
        if (line.empty()) continue;
        if (line[0] == 'G')
        {
            SpawnGlobal g = g_spawnGlobal;
            if (sscanf(line.c_str(), "G %d %d %d %d %d %d %d", &g.enabled, &g.defCount, &g.defRange, &g.defRespawn, &g.maxCount, &g.maxRange, &g.maxTotal) == 7)
                g_spawnGlobal = g;
        }
        else if (line[0] == 'C')
        {
            sscanf(line.c_str(), "C %d %d %d", &g_spawnBaseCount, &g_spawnCustomCount, &g_spawnNextId);
        }
        else if (line[0] == 'P')
        {
            SpawnPoint q;
            memset(&q, 0, sizeof(q));
            if (sscanf(line.c_str(), "P %d %d %d %d %d %d %d %d %d %d %d", &q.id, &q.npc, &q.x, &q.y, &q.count, &q.range, &q.respawn, &q.enabled, &q.editable, &q.origin, &q.edited) == 11)
                g_spawn.push_back(q);
        }
        else if (line[0] == 'E') { sawEnd = true; break; }
    }
    g_spawnLoaded = sawEnd || !g_spawn.empty();
    g_spawnWantResync = false;
    if (SpawnFind(g_selSpawn) < 0) g_selSpawn = -1;
    SpawnEnsureVisible();
    int maxScroll = (int)g_spawn.size() - SP_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (g_spawnScroll > maxScroll) g_spawnScroll = maxScroll;
    if (g_spawnScroll < 0) g_spawnScroll = 0;
    int editable = 0, edited = 0;
    for (size_t i = 0; i < g_spawn.size(); ++i) { if (g_spawn[i].editable) editable++; if (g_spawn[i].edited) edited++; }
    Trace("spawn sync points=%u base=%d custom=%d editable=%d edited=%d", (unsigned)g_spawn.size(), g_spawnBaseCount, g_spawnCustomCount, editable, edited);
    if (g_spawn.empty()) SetStatus("刷怪点同步返回为空");
    else SetStatus("刷怪点已同步：共 %u 点，可编辑 %d，已定制 %d", (unsigned)g_spawn.size(), editable, edited);
    return g_spawnLoaded;
}

void SendSpawnSyncChunk(unsigned int offset)
{
    if (g_pending) return;
    if (!TokenReady()) { SetStatus("请先开启 GM 模式"); return; }
    const GmDevConfig &cfg = GmDevGetConfig();
    unsigned char buf[sizeof(GmDevMapReqHeader) + GMDEV_MAP_HMAC_SIZE + 8];
    unsigned int nonce = NextNonce();
    unsigned int ts = (unsigned int)time(NULL);
    size_t n = gmdevmap::BuildPacket(GMDEV_MAP_OP_SPAWN_SYNC, nonce, ts, offset, 0, NULL, 0, cfg.token.c_str(), buf, sizeof(buf));
    if (!n) { SetStatus("刷怪同步组包失败"); return; }
    CallServer(CMD_GM_DEV_MAP, buf, (int)n);
    g_pending = true;
    g_pendingNonce = nonce; g_pendingOp = GMDEV_MAP_OP_SPAWN_SYNC; g_pendingSeq = offset; g_pendingAt = GetTickCount();
    g_pendingSeq = offset;
}

void SpawnSyncStart(bool initial)
{
    if (!TokenReady()) { SetStatus("请先开启 GM 模式"); return; }
    if (g_pending) { g_spawnWantResync = true; return; }
    if (initial) { g_spawnSyncBuf.clear(); g_spawnSyncTotal = 0; g_spawnLoaded = false; }
    SendSpawnSyncChunk((unsigned int)g_spawnSyncBuf.size());
}

void SpawnSendMutation(const char *payload)
{
    if (!TokenReady()) { SetStatus("请先开启 GM 模式"); return; }
    if (g_pending) { SetStatus("等待上一请求回执…"); return; }
    if (!g_syncComplete) { SetStatus("地图 overlay 尚未同步完成"); return; }
    SendMutation(GMDEV_MAP_OP_SPAWN, payload);
    Trace("spawn send payload=%s", payload);
}

bool SpawnOnAck(unsigned short op, const GmDevMapAckHeader &ack, const std::string &body)
{
    if (op == GMDEV_MAP_OP_SPAWN_SYNC)
    {
        if (ack.result != GMDEV_MAP_OK)
        {
            SetStatus("刷怪点同步失败: %s", body.empty() ? "server error" : body.c_str());
            g_spawnWantResync = true;
            return true;
        }
        if (ack.seq != (unsigned int)g_spawnSyncBuf.size())
        {
            Trace("spawn sync ack seq mismatch ack=%u have=%u", ack.seq, (unsigned)g_spawnSyncBuf.size());
            g_spawnWantResync = true;
            return true;
        }
        g_spawnSyncBuf += body;
        g_spawnSyncTotal = ack.total;
        if (g_spawnSyncBuf.size() >= g_spawnSyncTotal)
        {
            std::string text = g_spawnSyncBuf;
            g_spawnSyncBuf.clear(); g_spawnSyncTotal = 0;
            SpawnParseSync(text);
        }
        else SendSpawnSyncChunk((unsigned int)g_spawnSyncBuf.size());
        return true;
    }
    if (ack.result != GMDEV_MAP_OK)
    {
        SetStatus("刷怪编辑失败: %s", body.empty() ? "server error" : body.c_str());
        Trace("spawn ack failed op=%u result=%d body=%s", (unsigned)op, ack.result, body.c_str());
        g_spawnWantResync = true;
        return true;
    }
    if (!body.empty()) SetStatus("%s", body.c_str());
    else SetStatus("刷怪编辑已提交");
    Trace("spawn ack ok op=%u body=%s", (unsigned)op, body.c_str());
    g_spawnWantResync = true;
    return true;
}

void SpawnSendGlobal(const SpawnGlobal &g)
{
    char b[256];
    snprintf(b, sizeof(b), "enabled=%d default_count=%d default_range=%d default_respawn=%d", g.enabled, g.defCount, g.defRange, g.defRespawn);
    if (!TokenReady()) { SetStatus("请先开启 GM 模式"); return; }
    if (g_pending) { SetStatus("等待上一请求回执…"); return; }
    if (!g_syncComplete) { SetStatus("地图 overlay 尚未同步完成"); return; }
    SendMutation(GMDEV_MAP_OP_SPAWN_GLOBAL, b);
    Trace("spawn global send payload=%s", b);
}

void SpawnApplyMonster(int npc)
{
    int idx = SpawnFind(g_selSpawn);
    if (idx < 0)
    {
        g_spawnNpcPick = npc;
        SetStatus("已选怪物模板 #%d；在光标处按 A 新增刷怪点", npc);
        return;
    }
    const SpawnPoint &p = g_spawn[idx];
    char b[160];
    if (p.origin == 0) snprintf(b, sizeof(b), "base %d npc=%d", p.id, npc);
    else snprintf(b, sizeof(b), "set %d npc=%d", p.id, npc);
    g_spawnNpcPick = npc;
    SpawnSendMutation(b);
}

void SpawnApplyNewMonster(int npc)
{
    g_spawnNpcPick = npc;
    if (InMap(g_cursorX, g_cursorY))
    {
        char b[128]; snprintf(b, sizeof(b), "add %d %d %d", npc, g_cursorX, g_cursorY);
        SpawnSendMutation(b);
    }
    else SetStatus("已选怪物模板 #%d；点击地图定位后按 A 新增", npc);
}

void SpawnAddAtCursor()
{
    if (!InMap(g_cursorX, g_cursorY)) { SetStatus("光标不在有效地图格内"); return; }
    char b[128]; snprintf(b, sizeof(b), "add %d %d %d", g_spawnNpcPick, g_cursorX, g_cursorY);
    SpawnSendMutation(b);
}

void SpawnEditField(int field, int delta)
{
    SpawnPoint *p = SpawnSelected();
    if (!p) return;
    if (!p->editable) { SetStatus("该点为受保护 NPC/功能点，只读"); return; }
    int nv = 0;
    const char *name = "";
    if (field == 0) { nv = p->count + delta; if (nv < 1) nv = 1; if (nv > g_spawnGlobal.maxCount) nv = g_spawnGlobal.maxCount; name = "count"; }
    else if (field == 1) { nv = p->range + delta; if (nv < 0) nv = 0; if (nv > g_spawnGlobal.maxRange) nv = g_spawnGlobal.maxRange; name = "range"; }
    else
    {
        if (p->respawn <= 0) nv = (delta > 0) ? 60 : 5;
        else nv = p->respawn + delta * 15;
        if (nv < 5) nv = 5;
        if (nv > 3600) nv = 3600;
        name = "respawn";
    }
    char b[160];
    if (p->origin == 0) snprintf(b, sizeof(b), "base %d %s=%d", p->id, name, nv);
    else snprintf(b, sizeof(b), "set %d %s=%d", p->id, name, nv);
    SpawnSendMutation(b);
}

void SpawnToggleEnabled()
{
    SpawnPoint *p = SpawnSelected();
    if (!p) { SetStatus("先选择一个刷怪点"); return; }
    if (!p->editable) { SetStatus("该点为受保护 NPC/功能点，只读"); return; }
    char b[96];
    if (p->origin == 0) snprintf(b, sizeof(b), "%s %d", p->enabled ? "baseoff" : "baseon", p->id);
    else snprintf(b, sizeof(b), "%s %d", p->enabled ? "disable" : "enable", p->id);
    SpawnSendMutation(b);
}

void SpawnResetSelected()
{
    SpawnPoint *p = SpawnSelected();
    if (!p) { SetStatus("先选择一个刷怪点"); return; }
    if (!p->editable) { SetStatus("该点为受保护 NPC/功能点，只读"); return; }
    char b[96];
    if (p->origin == 0) snprintf(b, sizeof(b), "basereset %d", p->id);
    else snprintf(b, sizeof(b), "del %d", p->id);
    SpawnSendMutation(b);
}

void SpawnSelectAt(int lx, int ly)
{
    if (!g_spawnLoaded) { SetStatus("刷怪点同步中…"); return; }
    int best = -1; int bestD = 14 * 14;
    for (size_t i = 0; i < g_spawn.size(); ++i)
    {
        int px = g_spawn[i].x * TILE_SIZE - Mapx + TILE_SIZE / 2;
        int py = g_spawn[i].y * TILE_SIZE - Mapy + TILE_SIZE / 2;
        int dx = lx - px, dy = ly - py;
        int d = dx * dx + dy * dy;
        if (d <= bestD) { bestD = d; best = (int)i; }
    }
    if (best >= 0)
    {
        g_selSpawn = g_spawn[best].id;
        SpawnEnsureVisible();
        const SpawnPoint &p = g_spawn[best];
        SetStatus("已选刷怪点 #%d：%s (%d,%d)  %s", p.id, SpawnNpcName(p.npc).c_str(), p.x, p.y, SpawnStatus(p).c_str());
    }
    else SetStatus("未点中刷怪点（靠近标记点击，或从右侧清单选择）");
}

bool SpawnOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    (void)lParam;
    if (g_spawnGlobalOpen)
    {
        if (wParam == VK_ESCAPE || wParam == 'G') { g_spawnGlobalOpen = false; return true; }
        return true;
    }
    if (wParam == 'E')
    {
        PickerOpen(PK_MONSTER, SpawnSelected() ? 1 : 2);
        return true;
    }
    if (wParam == 'A') { SpawnAddAtCursor(); return true; }
    if (wParam == 'X') { SpawnToggleEnabled(); return true; }
    if (wParam == VK_DELETE) { SpawnResetSelected(); return true; }
    if (wParam == 'G') { g_gsDraft = g_spawnGlobal; g_spawnGlobalOpen = true; return true; }
    if (wParam == 'Z')
    {
        bool all = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        if (g_pending) { SetStatus("等待上一请求回执…"); return true; }
        SpawnSendMutation(all ? "revert all" : "revert last");
        return true;
    }
    if (wParam == 'R')
    {
        if (g_pending) g_spawnWantResync = true;
        else SpawnSyncStart(false);
        return true;
    }
    if (wParam == VK_UP || wParam == VK_DOWN)
    {
        if (g_spawn.empty()) return true;
        int i = SpawnFind(g_selSpawn);
        if (i < 0) i = 0;
        else i = ClampInt(i + (wParam == VK_DOWN ? 1 : -1), 0, (int)g_spawn.size() - 1);
        g_selSpawn = g_spawn[i].id;
        SpawnEnsureVisible();
        return true;
    }
    return false;
}

bool SpawnOnWheel(short delta)
{
    if (g_spawnGlobalOpen) return true;
    g_spawnScroll -= (delta > 0) ? 3 : -3;
    int maxScroll = (int)g_spawn.size() - SP_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (g_spawnScroll > maxScroll) g_spawnScroll = maxScroll;
    if (g_spawnScroll < 0) g_spawnScroll = 0;
    return true;
}

void RenderSpawnWorld()
{
    if (!g_active || !g_spawnLoaded) return;
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return;
    for (size_t i = 0; i < g_spawn.size(); ++i)
    {
        const SpawnPoint &p = g_spawn[i];
        int px = p.x * TILE_SIZE - Mapx + TILE_SIZE / 2;
        int py = p.y * TILE_SIZE - Mapy + TILE_SIZE / 2;
        if (px < -16 || py < -16 || px > v.width + 16 || py > v.height + 16) continue;
        COLORREF c;
        if (!p.editable) c = RGB(150, 150, 150);
        else if (!p.enabled) c = RGB(130, 90, 90);
        else if (p.id == g_selSpawn) c = RGB(255, 80, 80);
        else if (p.edited) c = RGB(255, 205, 80);
        else if (p.origin == 1) c = RGB(100, 220, 240);
        else c = RGB(120, 240, 140);
        if (p.id == g_selSpawn)
        {
            FrameWorld(px - 9, py - 9, 18, 18, 2, c);
            char lb[48]; snprintf(lb, sizeof(lb), "#%d", p.id);
            TextHud(DRT_GetGDI(), v, px - 60, py - 30, lb, c, true);
        }
        else { FillWorld(px - 4, py - 4, 8, 8, c); FrameWorld(px - 5, py - 5, 10, 10, 1, RGB(15, 18, 22)); }
    }
    GdiFlush();
}

void RenderSpawnGlobalModal(HDC hdc, const drt::RGB565View &v)
{
    const COLORREF bg = RGB(14, 18, 26), border = RGB(196, 160, 92), gold = RGB(240, 214, 150), text = RGB(232, 232, 224), dim = RGB(150, 158, 168);
    const int x = 330, y = 170, w = 620, h = 410;
    FillHud(x, y, w, h, bg); FrameWorld(x, y, w, h, 2, border);
    TextHud(hdc, v, x + 24, y + 18, "全局刷怪设置", gold, true);
    TextHud(hdc, v, x + 24, y + 46, "全局值用于新增点与未显式设置的字段；已有定制点保存自己的值。", dim, false);
    char b[256];
    int yy = y + 84;
    snprintf(b, sizeof(b), "全局刷怪开关（overlay 总开关）: %s", g_gsDraft.enabled ? "开" : "关");
    TextHud(hdc, v, x + 30, yy, b, text, false);
    FillHud(x + 430, yy - 4, 140, 26, RGB(34, 44, 56)); FrameWorld(x + 430, yy - 4, 140, 26, 1, border);
    TextHud(hdc, v, x + 444, yy + 1, "点击切换", text, false);
    yy += 46;
    snprintf(b, sizeof(b), "默认数量（1..%d）: %d", g_gsDraft.maxCount, g_gsDraft.defCount);
    TextHud(hdc, v, x + 30, yy, b, text, false);
    FillHud(x + 390, yy - 4, 30, 26, RGB(34, 44, 56)); FillHud(x + 430, yy - 4, 30, 26, RGB(34, 44, 56));
    TextHud(hdc, v, x + 399, yy + 1, "-", gold, true); TextHud(hdc, v, x + 441, yy + 1, "+", gold, true);
    yy += 40;
    snprintf(b, sizeof(b), "默认范围（0..%d）: %d", g_gsDraft.maxRange, g_gsDraft.defRange);
    TextHud(hdc, v, x + 30, yy, b, text, false);
    FillHud(x + 390, yy - 4, 30, 26, RGB(34, 44, 56)); FillHud(x + 430, yy - 4, 30, 26, RGB(34, 44, 56));
    TextHud(hdc, v, x + 399, yy + 1, "-", gold, true); TextHud(hdc, v, x + 441, yy + 1, "+", gold, true);
    yy += 40;
    snprintf(b, sizeof(b), "默认刷新秒（5..3600）: %d", g_gsDraft.defRespawn);
    TextHud(hdc, v, x + 30, yy, b, text, false);
    FillHud(x + 390, yy - 4, 30, 26, RGB(34, 44, 56)); FillHud(x + 430, yy - 4, 30, 26, RGB(34, 44, 56));
    TextHud(hdc, v, x + 399, yy + 1, "-", gold, true); TextHud(hdc, v, x + 441, yy + 1, "+", gold, true);
    yy += 54;
    TextHud(hdc, v, x + 30, yy, "更改 enabled 会立即重建本图 overlay 活体；默认值对之后的 add / 未显式字段生效。", dim, false);
    TextHud(hdc, v, x + 30, yy + 20, "全局文件：gm-spawn-overlay/_spawn-global.gm-spawn.txt；其他地图在重启/重载后读取。", dim, false);
    TextHud(hdc, v, x + 30, yy + 40, "已定制地图清单：当前地图 已定制点见右侧清单（编辑=已定制/默认/新增/禁用）。", dim, false);
    FillHud(x + 260, y + h - 56, 150, 32, RGB(50, 80, 70)); FrameWorld(x + 260, y + h - 56, 150, 32, 1, border);
    TextHud(hdc, v, x + 295, y + h - 48, "保存并应用", text, true);
    FillHud(x + 430, y + h - 56, 110, 32, RGB(44, 50, 60)); FrameWorld(x + 430, y + h - 56, 110, 32, 1, border);
    TextHud(hdc, v, x + 462, y + h - 48, "取消", text, false);
}

void RenderSpawnPanel(HDC hdc, const drt::RGB565View &v)
{
    if (g_spawnGlobalOpen) { RenderSpawnGlobalModal(hdc, v); return; }
    const COLORREF bg = RGB(12, 16, 22), border = RGB(196, 160, 92), gold = RGB(240, 214, 150), text = RGB(232, 232, 224), dim = RGB(150, 158, 168), green = RGB(130, 226, 150), red = RGB(244, 140, 126);
    FillHud(SP_X, SP_Y, SP_W, SP_H, bg); FrameWorld(SP_X, SP_Y, SP_W, SP_H, 2, border);
    int editable = 0, edited = 0;
    for (size_t i = 0; i < g_spawn.size(); ++i) { if (g_spawn[i].editable) editable++; if (g_spawn[i].edited) edited++; }
    char b[512];
    snprintf(b, sizeof(b), "刷怪点  %u · 可编辑 %d · 定制 %d", (unsigned)g_spawn.size(), editable, edited);
    TextHud(hdc, v, SP_X + 10, SP_Y + 8, b, gold, true);
    FillHud(SP_BTN_ADD_X, SP_BTN_ADD_Y, 64, 22, RGB(38, 52, 62)); FrameWorld(SP_BTN_ADD_X, SP_BTN_ADD_Y, 64, 22, 1, border);
    TextHud(hdc, v, SP_BTN_ADD_X + 8, SP_BTN_ADD_Y + 3, "+ 新增", text, false);
    FillHud(SP_BTN_GLOBAL_X, SP_BTN_GLOBAL_Y, 86, 22, RGB(38, 52, 62)); FrameWorld(SP_BTN_GLOBAL_X, SP_BTN_GLOBAL_Y, 86, 22, 1, border);
    TextHud(hdc, v, SP_BTN_GLOBAL_X + 8, SP_BTN_GLOBAL_Y + 3, "全局设置", text, false);

    SpawnPoint *sp = SpawnSelected();
    if (!g_spawnLoaded)
    {
        TextHud(hdc, v, SP_X + 16, SP_Y + 44, "正在发送 SPAWN_SYNC，拉取刷怪点…", dim, false);
    }
    else if (!sp)
    {
        TextHud(hdc, v, SP_X + 16, SP_Y + 44, "左键点地图刷怪点或清单选择。", text, false);
        TextHud(hdc, v, SP_X + 16, SP_Y + 64, "E=选怪  A=光标新增  X=启停", text, false);
        TextHud(hdc, v, SP_X + 16, SP_Y + 88, "绿=默认 橙=定制 青=新增 灰=只读 红=已选", dim, false);
        TextHud(hdc, v, SP_X + 16, SP_Y + 110, "只读点（守卫/假人/商店）不可改。", dim, false);
        TextHud(hdc, v, SP_X + 16, SP_Y + 134, "Z=撤销  Shift+Z=还原  R=同步  G=全局", dim, false);
    }
    else
    {
        std::string nm = SpawnNpcName(sp->npc);
        snprintf(b, sizeof(b), "#%d  %s  @(%d,%d)  [%s]", sp->id, nm.c_str(), sp->x, sp->y, SpawnStatus(*sp).c_str());
        TextHud(hdc, v, SP_X + 12, SP_Y + 38, b, sp->id == g_selSpawn ? gold : text, true);
        snprintf(b, sizeof(b), "怪物: #%d  %s", sp->npc, nm.c_str());
        TextHud(hdc, v, SP_X + 12, SP_Y + 60, b, text, false);
        FillHud(SP_BTN_MON_X, SP_BTN_MON_Y, 68, 22, sp->editable ? RGB(38, 52, 62) : RGB(34, 34, 38)); FrameWorld(SP_BTN_MON_X, SP_BTN_MON_Y, 68, 22, 1, border);
        TextHud(hdc, v, SP_BTN_MON_X + 8, SP_BTN_MON_Y + 3, sp->editable ? "更换 E" : "只读", sp->editable ? text : dim, false);

        snprintf(b, sizeof(b), "数量: %d", sp->count);
        TextHud(hdc, v, SP_X + 12, SP_Y + 88, b, text, false);
        snprintf(b, sizeof(b), "范围: %d 格", sp->range);
        TextHud(hdc, v, SP_X + 12, SP_Y + 116, b, text, false);
        if (sp->respawn <= 0) snprintf(b, sizeof(b), "刷新: 经典（旧死亡时序）");
        else snprintf(b, sizeof(b), "刷新: %d 秒", sp->respawn);
        TextHud(hdc, v, SP_X + 12, SP_Y + 144, b, text, false);

        for (int f = 0; f < 3; ++f)
        {
            int by = SP_Y + 84 + f * 28;
            FillHud(SP_X + 248, by, 28, 22, sp->editable ? RGB(38, 52, 62) : RGB(32, 32, 36));
            FillHud(SP_X + 282, by, 28, 22, sp->editable ? RGB(38, 52, 62) : RGB(32, 32, 36));
            FrameWorld(SP_X + 248, by, 28, 22, 1, border); FrameWorld(SP_X + 282, by, 28, 22, 1, border);
            TextHud(hdc, v, SP_X + 256, by + 2, "-", sp->editable ? gold : dim, true);
            TextHud(hdc, v, SP_X + 291, by + 2, "+", sp->editable ? gold : dim, true);
        }
        FillHud(SP_BTN_TOG_X, SP_BTN_TOG_Y, 100, 24, RGB(38, 52, 62)); FrameWorld(SP_BTN_TOG_X, SP_BTN_TOG_Y, 100, 24, 1, border);
        TextHud(hdc, v, SP_BTN_TOG_X + 10, SP_BTN_TOG_Y + 4, sp->enabled ? "禁用 X" : "启用 X", text, false);
        FillHud(SP_BTN_RST_X, SP_BTN_RST_Y, 112, 24, RGB(38, 52, 62)); FrameWorld(SP_BTN_RST_X, SP_BTN_RST_Y, 112, 24, 1, border);
        TextHud(hdc, v, SP_BTN_RST_X + 10, SP_BTN_RST_Y + 4, sp->origin == 0 ? "还原 Del" : "删除 Del", text, false);
        if (!sp->editable)
            TextHud(hdc, v, SP_X + 18, SP_Y + 206, "受保护只读点（守卫/假人/功能 NPC）", red, false);
        else if (sp->edited)
            TextHud(hdc, v, SP_X + 18, SP_Y + 206, "已定制：写入 gm-spawn-overlay", green, false);
        else
            TextHud(hdc, v, SP_X + 18, SP_Y + 206, "SKB 默认点（尚未定制）", dim, false);
    }

    // list header & rows
    int maxScroll = (int)g_spawn.size() - SP_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    snprintf(b, sizeof(b), "清单  %d-%d / %u", g_spawnScroll + 1, g_spawnScroll + (maxScroll > 0 ? SP_ROWS : (int)g_spawn.size()), (unsigned)g_spawn.size());
    TextHud(hdc, v, SP_X + 12, SP_LIST_Y - 22, b, gold, false);
    FillHud(SP_X + 288, SP_LIST_Y - 24, 46, 20, RGB(34, 44, 56)); FrameWorld(SP_X + 288, SP_LIST_Y - 24, 46, 20, 1, border);
    TextHud(hdc, v, SP_X + 293, SP_LIST_Y - 22, "撤销", text, false);
    FillHud(SP_X + 338, SP_LIST_Y - 24, 46, 20, RGB(34, 44, 56)); FrameWorld(SP_X + 338, SP_LIST_Y - 24, 46, 20, 1, border);
    TextHud(hdc, v, SP_X + 343, SP_LIST_Y - 22, "同步", text, false);
    FillHud(SP_X + SP_W - 28, SP_SCROLL_UP_Y, 22, 20, RGB(34, 44, 56)); FrameWorld(SP_X + SP_W - 28, SP_SCROLL_UP_Y, 22, 20, 1, border);
    TextHud(hdc, v, SP_X + SP_W - 22, SP_SCROLL_UP_Y + 1, "^", gold, true);
    FillHud(SP_X + SP_W - 28, SP_SCROLL_DN_Y, 22, 20, RGB(34, 44, 56)); FrameWorld(SP_X + SP_W - 28, SP_SCROLL_DN_Y, 22, 20, 1, border);
    TextHud(hdc, v, SP_X + SP_W - 22, SP_SCROLL_DN_Y + 1, "v", gold, true);

    for (int row = 0; row < SP_ROWS; ++row)
    {
        int idx = g_spawnScroll + row;
        if (idx < 0 || idx >= (int)g_spawn.size()) break;
        int y = SP_LIST_Y + row * SP_ROW_H;
        const SpawnPoint &q = g_spawn[idx];
        bool sel = (q.id == g_selSpawn);
        if (sel) { FillHud(SP_X + 8, y, SP_W - 16, SP_ROW_H - 1, RGB(42, 66, 86)); FrameWorld(SP_X + 8, y, SP_W - 16, SP_ROW_H - 1, 1, gold); }
        else if (!q.enabled) FillHud(SP_X + 8, y, SP_W - 16, SP_ROW_H - 1, RGB(22, 22, 26));
        char nm[128];
        std::string full = SpawnNpcName(q.npc);
        size_t cut = full.find(" / ");
        std::string shortn = cut == std::string::npos ? full : full.substr(0, cut);
        snprintf(nm, sizeof(nm), "#%d %s  (%d,%d)  x%d r%d %s", q.id, shortn.c_str(), q.x, q.y, q.count, q.range, q.respawn > 0 ? "" : "经典");
        TextHud(hdc, v, SP_X + 14, y + 2, nm, q.editable ? text : dim, sel);
        const char *st = SpawnStatus(q).c_str();
        COLORREF sc = !q.enabled ? RGB(140, 120, 120) : (q.origin == 1 ? RGB(100, 220, 240) : (q.edited ? RGB(255, 205, 80) : RGB(120, 220, 140)));
        int sw = 54;
        TextHud(hdc, v, SP_X + SP_W - 82, y + 2, st, sc, false);
        (void)sw;
    }

    TextHud(hdc, v, SP_X + 12, SP_Y + SP_H - 20, "滚轮翻清单 · E换怪 · A新增 · X启停 · Del重置 · Z撤销", dim, false);
}

bool SpawnPanelMouse(UINT message, int lx, int ly)
{
    if (g_spawnGlobalOpen)
    {
        const int x = 330, y = 170, w = 620, h = 410;
        if (message == WM_LBUTTONDOWN)
        {
            if (PKInRect(lx, ly, x + 430, y + 80, 140, 26)) g_gsDraft.enabled = !g_gsDraft.enabled;
            else if (PKInRect(lx, ly, x + 390, y + 122, 30, 26)) { g_gsDraft.defCount--; if (g_gsDraft.defCount < 1) g_gsDraft.defCount = 1; }
            else if (PKInRect(lx, ly, x + 430, y + 122, 30, 26)) { g_gsDraft.defCount++; if (g_gsDraft.defCount > g_gsDraft.maxCount) g_gsDraft.defCount = g_gsDraft.maxCount; }
            else if (PKInRect(lx, ly, x + 390, y + 162, 30, 26)) { g_gsDraft.defRange--; if (g_gsDraft.defRange < 0) g_gsDraft.defRange = 0; }
            else if (PKInRect(lx, ly, x + 430, y + 162, 30, 26)) { g_gsDraft.defRange++; if (g_gsDraft.defRange > g_gsDraft.maxRange) g_gsDraft.defRange = g_gsDraft.maxRange; }
            else if (PKInRect(lx, ly, x + 390, y + 202, 30, 26)) { g_gsDraft.defRespawn -= 15; if (g_gsDraft.defRespawn < 5) g_gsDraft.defRespawn = 5; }
            else if (PKInRect(lx, ly, x + 430, y + 202, 30, 26)) { g_gsDraft.defRespawn += 15; if (g_gsDraft.defRespawn > 3600) g_gsDraft.defRespawn = 3600; }
            else if (PKInRect(lx, ly, x + 260, y + h - 56, 150, 32)) { SpawnSendGlobal(g_gsDraft); g_spawnGlobalOpen = false; }
            else if (PKInRect(lx, ly, x + 430, y + h - 56, 110, 32)) { g_spawnGlobalOpen = false; }
            return true;
        }
        return true;
    }
    if (message == WM_LBUTTONDOWN)
    {
        if (PKInRect(lx, ly, SP_BTN_GLOBAL_X, SP_BTN_GLOBAL_Y, 86, 22)) { g_gsDraft = g_spawnGlobal; g_spawnGlobalOpen = true; return true; }
        if (PKInRect(lx, ly, SP_BTN_ADD_X, SP_BTN_ADD_Y, 64, 22)) { SpawnAddAtCursor(); return true; }
        SpawnPoint *sp = SpawnSelected();
        if (sp)
        {
            if (PKInRect(lx, ly, SP_BTN_MON_X, SP_BTN_MON_Y, 68, 22)) { PickerOpen(PK_MONSTER, 1); return true; }
            if (PKInRect(lx, ly, SP_BTN_CNT_M_X, SP_BTN_CNT_M_Y, SP_BTN_W, SP_BTN_H)) { SpawnEditField(0, -1); return true; }
            if (PKInRect(lx, ly, SP_BTN_CNT_P_X, SP_BTN_CNT_P_Y, SP_BTN_W, SP_BTN_H)) { SpawnEditField(0, 1); return true; }
            if (PKInRect(lx, ly, SP_BTN_RNG_M_X, SP_BTN_RNG_M_Y, SP_BTN_W, SP_BTN_H)) { SpawnEditField(1, -1); return true; }
            if (PKInRect(lx, ly, SP_BTN_RNG_P_X, SP_BTN_RNG_P_Y, SP_BTN_W, SP_BTN_H)) { SpawnEditField(1, 1); return true; }
            if (PKInRect(lx, ly, SP_BTN_RES_M_X, SP_BTN_RES_M_Y, SP_BTN_W, SP_BTN_H)) { SpawnEditField(2, -1); return true; }
            if (PKInRect(lx, ly, SP_BTN_RES_P_X, SP_BTN_RES_P_Y, SP_BTN_W, SP_BTN_H)) { SpawnEditField(2, 1); return true; }
            if (PKInRect(lx, ly, SP_BTN_TOG_X, SP_BTN_TOG_Y, 100, 24)) { SpawnToggleEnabled(); return true; }
            if (PKInRect(lx, ly, SP_BTN_RST_X, SP_BTN_RST_Y, 112, 24)) { SpawnResetSelected(); return true; }
        }
        if (PKInRect(lx, ly, SP_X + 288, SP_LIST_Y - 24, 46, 20)) { if (!g_pending) SpawnSendMutation("revert last"); return true; }
        if (PKInRect(lx, ly, SP_X + 338, SP_LIST_Y - 24, 46, 20)) { if (g_pending) g_spawnWantResync = true; else SpawnSyncStart(false); return true; }
        int maxScroll = (int)g_spawn.size() - SP_ROWS;
        if (maxScroll < 0) maxScroll = 0;
        if (PKInRect(lx, ly, SP_X + SP_W - 28, SP_SCROLL_UP_Y, 22, 20)) { g_spawnScroll -= 3; if (g_spawnScroll < 0) g_spawnScroll = 0; return true; }
        if (PKInRect(lx, ly, SP_X + SP_W - 28, SP_SCROLL_DN_Y, 22, 20)) { g_spawnScroll += 3; if (g_spawnScroll > maxScroll) g_spawnScroll = maxScroll; return true; }
        if (ly >= SP_LIST_Y && ly < SP_LIST_Y + SP_ROWS * SP_ROW_H && lx >= SP_X + 8 && lx < SP_X + SP_W - 8)
        {
            int idx = g_spawnScroll + (ly - SP_LIST_Y) / SP_ROW_H;
            if (idx >= 0 && idx < (int)g_spawn.size()) { g_selSpawn = g_spawn[idx].id; SpawnEnsureVisible(); }
        }
        return true;
    }
    if (message == WM_RBUTTONDOWN) return true;
    return true;
}

// ===================== MAP-EDITOR-V2 (A): left-docked tile brush library =====================
// Geometry follows the user's red box: x=20..385, y=150..600 at 1280x720.
const int TP_X = 20, TP_Y = 150, TP_W = 365, TP_H = 450;
const int TP_SEARCH_X = TP_X + 10, TP_SEARCH_Y = TP_Y + 32, TP_SEARCH_W = TP_W - 20, TP_SEARCH_H = 28;
const int TP_CAT_Y = TP_Y + 66, TP_CAT_H = 38, TP_CAT_X0 = TP_X + 6, TP_CAT_W = 68, TP_CAT_GAP = 3;
const int TP_STATUS_Y = TP_Y + 110;
const int TP_GRID_Y = TP_Y + 128, TP_COLS = 4, TP_CELL_W = 82, TP_CELL_H = 80, TP_ROWS = 4;
const int TP_GRID_X = TP_X + 8;
const int TP_SCROLL_X = TP_X + TP_W - 19, TP_SCROLL_W = 11;
const int TP_SCROLL_H = TP_ROWS * TP_CELL_H;
const int TP_MAX_SEL = 8;

void HudFrameL(int x, int y, int w, int h, int t, COLORREF c)
{
    FillHud(x, y, w, t, c);
    FillHud(x, y + h - t, w, t, c);
    FillHud(x, y, t, h, c);
    FillHud(x + w - t, y, t, h, c);
}

COLORREF TileCatColor(int cat)
{
    if (cat == 0) return RGB(120, 220, 140);
    if (cat == 1) return RGB(110, 205, 235);
    if (cat == 2) return RGB(240, 170, 90);
    return RGB(190, 150, 240);
}

bool TilePanelAvailable()
{
    return g_brushCatLoaded && !g_brushCatalog.empty() && g_brushCatMap == MapName;
}

int TilePanelCountForCat(int cat)
{
    if (!g_brushCatLoaded) return 0;
    if (cat < 0) return (int)g_brushCatalog.size();
    int n = 0;
    for (size_t i = 0; i < g_brushCatalog.size(); ++i)
        if (g_brushCatalog[i].cat == cat) ++n;
    return n;
}

int TilePanelMaxScroll()
{
    int totalRows = ((int)g_tilePanelItems.size() + TP_COLS - 1) / TP_COLS;
    int m = totalRows - TP_ROWS;
    return m < 0 ? 0 : m;
}

void TilePanelScrollMetrics(int &maxScroll, int &thumbH, int &thumbY)
{
    int n = (int)g_tilePanelItems.size();
    int totalRows = (n + TP_COLS - 1) / TP_COLS;
    maxScroll = totalRows - TP_ROWS;
    if (maxScroll < 0) maxScroll = 0;
    if (totalRows <= 0) { thumbH = TP_SCROLL_H; thumbY = TP_GRID_Y; return; }
    thumbH = TP_SCROLL_H * TP_ROWS / totalRows;
    if (thumbH < 24) thumbH = 24;
    if (thumbH > TP_SCROLL_H) thumbH = TP_SCROLL_H;
    thumbY = TP_GRID_Y + (maxScroll > 0 ? (TP_SCROLL_H - thumbH) * g_tilePanelScroll / maxScroll : 0);
}

void TilePanelRebuild()
{
    g_tilePanelItems.clear();
    if (!g_brushCatLoaded || g_brushCatalog.empty()) { g_tilePanelScroll = 0; g_tilePanelHover = -1; return; }
    const std::string q = LowerStr(g_tilePanelQuery);
    for (int i = 0; i < (int)g_brushCatalog.size(); ++i)
    {
        const BrushItem &b = g_brushCatalog[i];
        if (g_tilePanelCat >= 0 && b.cat != g_tilePanelCat) continue;
        if (q.size() > 1)
        {
            char idbuf[64];
            snprintf(idbuf, sizeof(idbuf), "#%d id=%d %s %s", b.id, b.id, kBrushCatEn[b.cat], kBrushCatZh[b.cat]);
            std::string hay = LowerStr(b.zh + " " + b.en + " " + b.sub + " " + idbuf);
            if (hay.find(q) == std::string::npos) continue;
        }
        g_tilePanelItems.push_back(i);
    }
    int maxScroll = TilePanelMaxScroll();
    if (g_tilePanelScroll > maxScroll) g_tilePanelScroll = maxScroll;
    if (g_tilePanelScroll < 0) g_tilePanelScroll = 0;
    g_tilePanelHover = -1;
}

void TilePanelEnsure()
{
    if (!g_brushCatLoaded) EnsureBrushCatalog();
    if (g_tilePanelDirty) { TilePanelRebuild(); g_tilePanelDirty = false; }
}

void TilePanelResetState()
{
    g_tilePanelOpen = true;
    g_tilePanelSearchFocus = false;
    g_tilePanelQuery[0] = 0;
    g_tilePanelCat = -1;
    g_tilePanelScroll = 0;
    g_tilePanelHover = -1;
    g_tilePanelScrollDrag = false;
    g_tilePanelDirty = true;
    g_tileBrushSel.clear();
    g_tileBrushIdx = -1;
    g_tileBrushBits = 0;
    g_tileBrushUses = 0;
    g_tileSrcX = g_tileSrcY = -1;
}

void TilePanelBlurState()
{
    g_tilePanelSearchFocus = false;
    g_tilePanelHover = -1;
    if (g_tilePanelScrollDrag) { g_tilePanelScrollDrag = false; ReleaseCapture(); }
}

// MAP-EDITOR-V2: when the editor consumes a click it must also take keyboard
// focus away from the in-game chat EDIT (which otherwise keeps receiving
// letters/Tab/Z).  SetChatMode(CM_COMMAND,true) closes the chat box cleanly and
// SetFocus(g_hwndMain) routes subsequent WM_KEYDOWN to the game window, where
// GmDevMapOnKeyDown runs before chat shortcuts.
void EditorTakeKeyboardFocus()
{
    if (IsChatBoxActive()) SetChatMode(CM_COMMAND, true);
    if (GetFocus() != g_hwndMain) SetFocus(g_hwndMain);
}

void TilePanelSetBrush(int ci)
{
    if (ci < 0 || ci >= (int)g_brushCatalog.size()) return;
    const BrushItem &b = g_brushCatalog[ci];
    g_tileBrushIdx = ci;
    TILE t; memset(&t, 0, sizeof(t));
    t.back = (DWORD)b.back; t.front = (DWORD)b.front; t.roof = (DWORD)b.roof;
    t.empty__1 = (DWORD)b.empty1; t.rooftype = (DWORD)b.rooftype;
    t.show_roof = (DWORD)b.show; t.frontoffset = (DWORD)b.fo;
    g_tileBrushBits = TileBitsOf(t);
    g_tileBrushUses = b.uses;
    g_tileSrcX = b.sx; g_tileSrcY = b.sy;
}

void TilePanelClearSelection()
{
    g_tileBrushSel.clear();
    g_tileBrushIdx = -1;
    g_tileBrushBits = 0;
    g_tileBrushUses = 0;
    g_tileSrcX = g_tileSrcY = -1;
    SetStatus("已清空笔刷选择；单击左侧缩略图或右键地图吸取");
    Trace("tilebrush cleared");
}

void TilePanelToggleIdx(int ci)
{
    if (ci < 0 || ci >= (int)g_brushCatalog.size()) return;
    int pos = -1;
    for (size_t i = 0; i < g_tileBrushSel.size(); ++i) if (g_tileBrushSel[i] == ci) { pos = (int)i; break; }
    if (pos >= 0)
    {
        g_tileBrushSel.erase(g_tileBrushSel.begin() + pos);
        if (g_tileBrushSel.empty())
        {
            g_tileBrushIdx = -1; g_tileBrushBits = 0; g_tileBrushUses = 0; g_tileSrcX = g_tileSrcY = -1;
            SetStatus("已取消选择；单击缩略图重新选择，或右键地图吸取");
        }
        else
        {
            if (g_tileBrushIdx == ci) TilePanelSetBrush(g_tileBrushSel.back());
            if (g_tileBrushSel.size() == 1)
                SetStatus("当前笔刷: %s（固定）；可继续点选其它缩略图多选（最多8个）", g_brushCatalog[g_tileBrushSel[0]].zh.c_str());
            else
                SetStatus("已选 %u/8 · 随机落笔：每个目标格从已选中独立随机抽取", (unsigned)g_tileBrushSel.size());
        }
    }
    else
    {
        if ((int)g_tileBrushSel.size() >= TP_MAX_SEL)
        {
            SetStatus("最多同时选择 %d 个笔刷；先取消一个或点「清空」", TP_MAX_SEL);
            return;
        }
        g_tileBrushSel.push_back(ci);
        TilePanelSetBrush(ci);
        if (g_tileBrushSel.size() == 1)
            SetStatus("当前笔刷: %s（固定）；再点其它缩略图可多选随机", g_brushCatalog[ci].zh.c_str());
        else
            SetStatus("已选 %u/8 · 随机落笔：每个目标格从已选中独立随机抽取", (unsigned)g_tileBrushSel.size());
    }
    Trace("tilebrush sel=%u cur=%d last=%d", (unsigned)g_tileBrushSel.size(), g_tileBrushIdx, ci);
}

void TilePanelToggleFocus()
{
    // Typing into the panel needs the main window (not the chat EDIT) to own
    // keyboard focus; otherwise letters leak into chat and Tab/Z are swallowed.
    EditorTakeKeyboardFocus();
    if (!g_tilePanelOpen)
    {
        g_tilePanelOpen = true;
        g_tilePanelSearchFocus = true;
        SetStatus("笔刷库面板: 已展开并聚焦搜索（可输入英文/数字/ID；Esc 退出搜索）");
    }
    else if (g_tilePanelSearchFocus)
    {
        g_tilePanelSearchFocus = false;
        SetStatus("笔刷库面板: 搜索框已失焦；再按 B/E 收起面板");
    }
    else
    {
        g_tilePanelOpen = false;
        SetStatus("笔刷库面板: 已收起（B/E 重新展开并聚焦搜索）；右键地图仍可吸取");
    }
    Trace("tilepanel open=%d focus=%d", g_tilePanelOpen ? 1 : 0, g_tilePanelSearchFocus ? 1 : 0);
}

void TilePanelScrollKey(WPARAM wParam)
{
    int maxScroll = TilePanelMaxScroll();
    if (wParam == VK_UP) g_tilePanelScroll -= 1;
    else if (wParam == VK_DOWN) g_tilePanelScroll += 1;
    else if (wParam == VK_PRIOR) g_tilePanelScroll -= TP_ROWS;
    else if (wParam == VK_NEXT) g_tilePanelScroll += TP_ROWS;
    else if (wParam == VK_HOME) g_tilePanelScroll = 0;
    else if (wParam == VK_END) g_tilePanelScroll = maxScroll;
    g_tilePanelScroll = ClampInt(g_tilePanelScroll, 0, maxScroll);
    g_tilePanelHover = -1;
}

int TilePanelHoverIndex(int lx, int ly)
{
    if (lx < TP_GRID_X || lx >= TP_GRID_X + TP_COLS * TP_CELL_W) return -1;
    if (ly < TP_GRID_Y || ly >= TP_GRID_Y + TP_ROWS * TP_CELL_H) return -1;
    int col = (lx - TP_GRID_X) / TP_CELL_W;
    int row = (ly - TP_GRID_Y) / TP_CELL_H;
    int fi = (g_tilePanelScroll + row) * TP_COLS + col;
    if (fi < 0 || fi >= (int)g_tilePanelItems.size()) return -1;
    return fi;
}

bool TilePanelOnKeyDown(WPARAM wParam)
{
    if (g_mode != MODE_TILE) return false;
    TilePanelEnsure();
    if (wParam == 'B' || wParam == 'E')
    {
        if (g_tilePanelSearchFocus) { /* fall through: type the letter into the search box */ }
        else { TilePanelToggleFocus(); return true; }
    }
    if (!g_tilePanelOpen) return false;
    if (g_tilePanelSearchFocus)
    {
        if (wParam == VK_ESCAPE)
        {
            g_tilePanelSearchFocus = false;
            SetStatus("已退出搜索；查询「%s」保留（%u 项）", g_tilePanelQuery, (unsigned)g_tilePanelItems.size());
            return true;
        }
        if (wParam == VK_RETURN)
        {
            g_tilePanelSearchFocus = false;
            SetStatus("笔刷库搜索「%s」: %u 项；单击缩略图选择", g_tilePanelQuery, (unsigned)g_tilePanelItems.size());
            return true;
        }
        if (wParam == VK_BACK)
        {
            size_t n = strlen(g_tilePanelQuery);
            if (n > 0)
            {
                g_tilePanelQuery[n - 1] = 0;
                g_tilePanelScroll = 0;
                g_tilePanelDirty = true;
                TilePanelEnsure();
                Trace("tilepanel search q=%s n=%u", g_tilePanelQuery, (unsigned)g_tilePanelItems.size());
            }
            return true;
        }
        if (wParam == VK_UP || wParam == VK_DOWN || wParam == VK_PRIOR || wParam == VK_NEXT || wParam == VK_HOME || wParam == VK_END)
        {
            TilePanelScrollKey(wParam);
            return true;
        }
        if (wParam == VK_TAB) { g_tilePanelSearchFocus = false; return false; }
        char add = 0;
        if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9')) add = (char)tolower((int)wParam);
        else if (wParam == VK_SPACE) add = ' ';
        else if (wParam == VK_OEM_MINUS) add = '-';
        else if (wParam == VK_OEM_PERIOD || wParam == VK_DECIMAL) add = '.';
        else if (wParam == VK_OEM_2) add = '/';
        else if (wParam == VK_OEM_PLUS) add = '+';
        else if (wParam == VK_OEM_3) add = '#';
        if (add)
        {
            size_t n = strlen(g_tilePanelQuery);
            if (n + 1 < sizeof(g_tilePanelQuery))
            {
                g_tilePanelQuery[n] = add;
                g_tilePanelQuery[n + 1] = 0;
                g_tilePanelScroll = 0;
                g_tilePanelDirty = true;
                TilePanelEnsure();
                Trace("tilepanel search q=%s n=%u", g_tilePanelQuery, (unsigned)g_tilePanelItems.size());
            }
            return true;
        }
        return true; // swallow other hotkeys while typing; Esc leaves search first
    }
    if (wParam == VK_UP || wParam == VK_DOWN || wParam == VK_PRIOR || wParam == VK_NEXT || wParam == VK_HOME || wParam == VK_END)
    {
        TilePanelScrollKey(wParam);
        return true;
    }
    return false;
}

bool TilePanelMouse(UINT message, int lx, int ly)
{
    if (g_mode != MODE_TILE || !g_tilePanelOpen) return false;
    TilePanelEnsure();
    const bool inPanel = PKInRect(lx, ly, TP_X, TP_Y, TP_W, TP_H);
    if (message == WM_MOUSEMOVE)
    {
        if (g_tilePanelScrollDrag)
        {
            int maxScroll, thumbH, thumbY;
            TilePanelScrollMetrics(maxScroll, thumbH, thumbY);
            int trackH = TP_SCROLL_H - thumbH;
            int top = ly - g_tilePanelScrollGrab - TP_GRID_Y;
            int ns = trackH > 0 ? (int)((long)top * maxScroll / trackH + (top >= 0 ? 0.5 : -0.5)) : 0;
            g_tilePanelScroll = ClampInt(ns, 0, maxScroll);
            return true;
        }
        if (inPanel) { g_tilePanelHover = TilePanelHoverIndex(lx, ly); return true; }
        g_tilePanelHover = -1;
        return false;
    }
    if (message == WM_LBUTTONUP)
    {
        if (g_tilePanelScrollDrag) { g_tilePanelScrollDrag = false; ReleaseCapture(); return true; }
        return inPanel;
    }
    if (message == WM_RBUTTONDOWN || message == WM_RBUTTONUP) return inPanel;
    if (message != WM_LBUTTONDOWN) return inPanel;
    if (!inPanel) { g_tilePanelSearchFocus = false; return false; }
    // collapse button
    if (PKInRect(lx, ly, TP_X + TP_W - 68, TP_Y + 5, 60, 22))
    {
        g_tilePanelOpen = false;
        g_tilePanelSearchFocus = false;
        SetStatus("笔刷库面板: 已收起（B/E 重新展开）");
        Trace("tilepanel collapsed");
        return true;
    }
    // search box (+ clear button)
    if (PKInRect(lx, ly, TP_SEARCH_X, TP_SEARCH_Y, TP_SEARCH_W, TP_SEARCH_H))
    {
        if (PKInRect(lx, ly, TP_SEARCH_X + TP_SEARCH_W - 30, TP_SEARCH_Y + 3, 26, 22))
        {
            g_tilePanelQuery[0] = 0;
            g_tilePanelScroll = 0;
            g_tilePanelDirty = true;
            TilePanelEnsure();
        }
        g_tilePanelSearchFocus = true;
        return true;
    }
    g_tilePanelSearchFocus = false;
    // 5 category buttons
    for (int i = 0; i < 5; ++i)
    {
        int bx = TP_CAT_X0 + i * (TP_CAT_W + TP_CAT_GAP);
        if (PKInRect(lx, ly, bx, TP_CAT_Y, TP_CAT_W, TP_CAT_H))
        {
            g_tilePanelCat = i - 1;
            g_tilePanelScroll = 0;
            g_tilePanelDirty = true;
            TilePanelEnsure();
            SetStatus("笔刷分类: %s（%d 项）", i == 0 ? "全部" : kBrushCatZh[i - 1], (int)g_tilePanelItems.size());
            Trace("tilepanel cat=%d n=%u", g_tilePanelCat, (unsigned)g_tilePanelItems.size());
            return true;
        }
    }
    // clear selection
    if (PKInRect(lx, ly, TP_X + 104, TP_STATUS_Y - 2, 46, 22))
    {
        TilePanelClearSelection();
        return true;
    }
    // scrollbar track / thumb
    if (lx >= TP_SCROLL_X - 4 && lx <= TP_SCROLL_X + TP_SCROLL_W + 6 && ly >= TP_GRID_Y && ly < TP_GRID_Y + TP_SCROLL_H)
    {
        int maxScroll, thumbH, thumbY;
        TilePanelScrollMetrics(maxScroll, thumbH, thumbY);
        if (ly >= thumbY && ly < thumbY + thumbH) g_tilePanelScrollGrab = ly - thumbY;
        else
        {
            int trackH = TP_SCROLL_H - thumbH;
            int top = ly - TP_GRID_Y - thumbH / 2;
            g_tilePanelScroll = trackH > 0 ? (int)((long)top * maxScroll / trackH + (top >= 0 ? 0.5 : -0.5)) : 0;
            g_tilePanelScroll = ClampInt(g_tilePanelScroll, 0, maxScroll);
            g_tilePanelScrollGrab = thumbH / 2;
        }
        g_tilePanelScrollDrag = true;
        SetCapture(g_hwndMain);
        return true;
    }
    int hi = TilePanelHoverIndex(lx, ly);
    if (hi >= 0 && hi < (int)g_tilePanelItems.size())
    {
        g_tilePanelHover = hi;
        TilePanelToggleIdx(g_tilePanelItems[hi]);
        return true;
    }
    return true;
}

bool TilePanelOnWheel(short delta)
{
    if (g_mode != MODE_TILE || !g_tilePanelOpen) return false;
    if (!PKInRect(g_pointMouseX, g_pointMouseY, TP_X, TP_Y, TP_W, TP_H)) return false;
    TilePanelEnsure();
    int maxScroll = TilePanelMaxScroll();
    g_tilePanelScroll += (delta > 0) ? -1 : 1;
    g_tilePanelScroll = ClampInt(g_tilePanelScroll, 0, maxScroll);
    g_tilePanelHover = -1;
    return true;
}

void TilePanelDrawCatIcon(int x, int y, int cat, COLORREF c)
{
    if (cat < 0)
    {
        for (int i = 0; i < 2; ++i)
        for (int j = 0; j < 2; ++j) FillHud(x + j * 7, y + i * 7, 5, 5, (i + j) % 2 ? c : RGB(120, 140, 160));
        return;
    }
    if (cat == 0) { FillHud(x, y + 2, 12, 2, c); FillHud(x, y + 6, 12, 2, c); FillHud(x, y + 10, 12, 2, c); }
    else if (cat == 1) { FillHud(x + 1, y + 1, 4, 11, c); FillHud(x + 6, y + 4, 5, 8, c); }
    else if (cat == 2)
    {
        FillHud(x + 1, y + 6, 11, 2, c);
        FillHud(x + 3, y + 4, 7, 2, c);
        FillHud(x + 5, y + 2, 3, 2, c);
        FillHud(x + 5, y + 8, 3, 4, c);
    }
    else { FillHud(x, y + 1, 12, 3, c); FillHud(x, y + 6, 12, 2, c); FillHud(x, y + 10, 12, 2, c); }
}

void RenderTilePanel(HDC hdc, const drt::RGB565View &v)
{
    if (g_mode != MODE_TILE || !g_tilePanelOpen) return;
    TilePanelEnsure();
    const COLORREF bg = RGB(12, 16, 22), border = RGB(196, 160, 92), gold = RGB(240, 214, 150);
    const COLORREF text = RGB(232, 232, 224), dim = RGB(150, 158, 168), green = RGB(130, 226, 150);
    const bool avail = TilePanelAvailable();
    FillHud(TP_X, TP_Y, TP_W, TP_H, bg);
    HudFrameL(TP_X, TP_Y, TP_W, TP_H, 2, border);
    HudFrameL(TP_X + 2, TP_Y + 2, TP_W - 4, TP_H - 4, 1, RGB(62, 74, 88));
    char b[320];
    if (avail) snprintf(b, sizeof(b), "地块笔刷库  %d 项", (int)g_brushCatalog.size());
    else snprintf(b, sizeof(b), "地块笔刷库");
    TextHud(hdc, v, TP_X + 10, TP_Y + 8, b, gold, true);
    FillHud(TP_X + TP_W - 68, TP_Y + 5, 60, 22, RGB(38, 48, 58));
    HudFrameL(TP_X + TP_W - 68, TP_Y + 5, 60, 22, 1, border);
    TextHud(hdc, v, TP_X + TP_W - 58, TP_Y + 8, "收起 E", text, false);

    // search box
    FillHud(TP_SEARCH_X, TP_SEARCH_Y, TP_SEARCH_W, TP_SEARCH_H, RGB(24, 30, 40));
    HudFrameL(TP_SEARCH_X, TP_SEARCH_Y, TP_SEARCH_W, TP_SEARCH_H, g_tilePanelSearchFocus ? 2 : 1,
              g_tilePanelSearchFocus ? gold : RGB(110, 130, 150));
    char sch[160];
    if (g_tilePanelQuery[0]) snprintf(sch, sizeof(sch), "搜索: %s%s", g_tilePanelQuery, g_tilePanelSearchFocus ? "_" : "");
    else snprintf(sch, sizeof(sch), "%s", g_tilePanelSearchFocus ? "搜索: _" : "搜索: 英文/数字/ID（如 back 8 / #123）");
    TextHud(hdc, v, TP_SEARCH_X + 8, TP_SEARCH_Y + 6, sch, g_tilePanelQuery[0] ? text : dim, false);
    if (g_tilePanelQuery[0])
    {
        FillHud(TP_SEARCH_X + TP_SEARCH_W - 30, TP_SEARCH_Y + 3, 26, 22, RGB(40, 48, 60));
        HudFrameL(TP_SEARCH_X + TP_SEARCH_W - 30, TP_SEARCH_Y + 3, 26, 22, 1, border);
        TextHud(hdc, v, TP_SEARCH_X + TP_SEARCH_W - 24, TP_SEARCH_Y + 6, "清", dim, false);
    }

    // 5 category buttons with vector icon + label + count + selected state
    for (int i = 0; i < 5; ++i)
    {
        int bx = TP_CAT_X0 + i * (TP_CAT_W + TP_CAT_GAP);
        bool sel = (g_tilePanelCat == i - 1);
        FillHud(bx, TP_CAT_Y, TP_CAT_W, TP_CAT_H, sel ? RGB(46, 64, 56) : RGB(26, 32, 42));
        HudFrameL(bx, TP_CAT_Y, TP_CAT_W, TP_CAT_H, sel ? 2 : 1, sel ? gold : RGB(84, 96, 110));
        TilePanelDrawCatIcon(bx + 5, TP_CAT_Y + 6, i - 1, sel ? gold : RGB(150, 162, 176));
        TextHud(hdc, v, bx + 19, TP_CAT_Y + 4, i == 0 ? "全部" : kBrushCatZh[i - 1], sel ? gold : text, sel);
        snprintf(b, sizeof(b), "%d", TilePanelCountForCat(i - 1));
        TextHud(hdc, v, bx + 19, TP_CAT_Y + 21, b, sel ? green : dim, false);
    }

    // selection status row: 已选 N/8 + 清空 + mode tag + B/E hint
    snprintf(b, sizeof(b), "已选 %u/8", (unsigned)g_tileBrushSel.size());
    TextHud(hdc, v, TP_X + 10, TP_STATUS_Y, b, g_tileBrushSel.empty() ? dim : gold, true);
    FillHud(TP_X + 104, TP_STATUS_Y - 2, 46, 22, RGB(34, 44, 56));
    HudFrameL(TP_X + 104, TP_STATUS_Y - 2, 46, 22, 1, border);
    TextHud(hdc, v, TP_X + 113, TP_STATUS_Y + 1, "清空", g_tileBrushSel.empty() ? dim : text, false);
    if (g_tileBrushSel.size() >= 2) TextHud(hdc, v, TP_X + 158, TP_STATUS_Y, "随机落笔", green, true);
    else if (g_tileBrushSel.size() == 1) TextHud(hdc, v, TP_X + 158, TP_STATUS_Y, "固定笔刷", text, false);
    else if (g_tileBrushBits) TextHud(hdc, v, TP_X + 158, TP_STATUS_Y, "吸取(未入册)", dim, false);
    else TextHud(hdc, v, TP_X + 158, TP_STATUS_Y, "未选择", dim, false);
    TextHud(hdc, v, TP_X + 286, TP_STATUS_Y, "B/E 搜索", dim, false);

    if (!avail)
    {
        TextHud(hdc, v, TP_X + 16, TP_GRID_Y + 16, "当前地图暂无预生成笔刷库（gm-tilebrush.tsv 属于其它地图）。", dim, false);
        TextHud(hdc, v, TP_X + 16, TP_GRID_Y + 40, "仍可右键地图格吸取整块 TILE 后左键绘制。", dim, false);
        TextHud(hdc, v, TP_X + 16, TP_GRID_Y + 64, "按 B/E 可重新展开/收起面板。", dim, false);
        return;
    }
    if (g_tilePanelItems.empty())
    {
        TextHud(hdc, v, TP_X + 16, TP_GRID_Y + 16, "无匹配笔刷。", dim, false);
        TextHud(hdc, v, TP_X + 16, TP_GRID_Y + 40, "Backspace 删搜索字，或点分类按钮（全部/地面/前景/屋顶/复合）。", dim, false);
    }
    for (int row = 0; row < TP_ROWS; ++row)
    for (int col = 0; col < TP_COLS; ++col)
    {
        int fi = (g_tilePanelScroll + row) * TP_COLS + col;
        if (fi < 0 || fi >= (int)g_tilePanelItems.size()) continue;
        int ci = g_tilePanelItems[fi];
        if (ci < 0 || ci >= (int)g_brushCatalog.size()) continue;
        const BrushItem &bi = g_brushCatalog[ci];
        int cx = TP_GRID_X + col * TP_CELL_W, cy = TP_GRID_Y + row * TP_CELL_H;
        int ix = cx + 9, iy = cy + 1;
        int selPos = -1;
        for (size_t s = 0; s < g_tileBrushSel.size(); ++s)
            if (g_tileBrushSel[s] == ci) { selPos = (int)s; break; }
        if (selPos >= 0)
        {
            FillHud(cx + 2, cy, TP_CELL_W - 4, 68, RGB(40, 58, 52));
            HudFrameL(cx + 2, cy, TP_CELL_W - 4, 68, 2, gold);
        }
        else if (fi == g_tilePanelHover)
        {
            FillHud(cx + 2, cy, TP_CELL_W - 4, 68, RGB(30, 40, 52));
        }
        PickerDrawThumb(hdc, v, PK_TILEBRUSH, bi.id, ix, iy, 64);
        if (fi == g_tilePanelHover && selPos < 0) HudFrameL(ix, iy, 64, 64, 1, RGB(150, 170, 190));
        // category colour strip + selection order badge on the 64px thumbnail
        FillHud(ix, iy + 61, 64, 3, TileCatColor(bi.cat));
        if (selPos >= 0)
        {
            FillHud(ix + 1, iy + 1, 18, 16, gold);
            char nb[8]; snprintf(nb, sizeof(nb), "%d", selPos + 1);
            TextHud(hdc, v, ix + 6, iy + 1, nb, RGB(20, 22, 24), true);
        }
        char idb[32]; snprintf(idb, sizeof(idb), "#%d", bi.id);
        TextHud(hdc, v, cx + 8, cy + 65, idb, selPos >= 0 ? gold : RGB(176, 184, 194), selPos >= 0);
    }
    // scrollbar
    int maxScroll, thumbH, thumbY;
    TilePanelScrollMetrics(maxScroll, thumbH, thumbY);
    FillHud(TP_SCROLL_X, TP_GRID_Y, TP_SCROLL_W, TP_SCROLL_H, RGB(24, 30, 38));
    if (g_tilePanelItems.size() > (size_t)(TP_ROWS * TP_COLS))
        FillHud(TP_SCROLL_X + 1, thumbY, TP_SCROLL_W - 2, thumbH, gold);
}

// ===================== MAP-EDITOR-V2 (B): camera pan speed slider =====================
// Sits on the top HUD title row so it is available in every mode and never
// overlaps the map drawing area (map clicks are already ignored for y<=122).
const int CS_X = 902, CS_W = 220;

void CamSpeedSetFromX(int lx)
{
    int v = 8 + (int)((long)(lx - CS_X) * 24 / CS_W + 0.5);
    v = ClampInt(v, 8, 32);
    if (v != g_camSpeed)
    {
        g_camSpeed = v;
        SetStatus("镜头速度: %d px/帧（Shift ×2.4 = %d px/帧）", g_camSpeed, g_camSpeed * 12 / 5);
        Trace("cam speed=%d", g_camSpeed);
    }
}

bool CamSpeedMouse(UINT message, int lx, int ly)
{
    if (!g_active) return false;
    const bool hit = (lx >= CS_X - 8 && lx <= CS_X + CS_W + 8 && ly >= 4 && ly <= 32);
    if (message == WM_LBUTTONDOWN && hit)
    {
        g_camSpeedDrag = true;
        SetCapture(g_hwndMain);
        CamSpeedSetFromX(lx);
        return true;
    }
    if (g_camSpeedDrag)
    {
        if (message == WM_MOUSEMOVE) { CamSpeedSetFromX(lx); return true; }
        if (message == WM_LBUTTONUP) { CamSpeedSetFromX(lx); g_camSpeedDrag = false; ReleaseCapture(); return true; }
    }
    return false;
}

void RenderCamSpeed(HDC hdc, const drt::RGB565View &v)
{
    if (!g_active) return;
    const COLORREF gold = RGB(240, 214, 150), text = RGB(232, 232, 224), dim = RGB(150, 158, 168);
    TextHud(hdc, v, 836, 11, "镜头速度", gold, true);
    FillHud(CS_X, 16, CS_W, 6, RGB(44, 52, 64));
    HudFrameL(CS_X, 15, CS_W, 8, 1, RGB(96, 108, 124));
    int kx = CS_X + (g_camSpeed - 8) * CS_W / 24;
    FillHud(kx - 2, 11, 5, 16, RGB(30, 36, 44));
    FillHud(kx - 1, 12, 3, 14, gold);
    char b[64];
    snprintf(b, sizeof(b), "%d px/帧", g_camSpeed);
    TextHud(hdc, v, 1132, 11, b, text, true);
    snprintf(b, sizeof(b), "Shift %d", g_camSpeed * 12 / 5);
    TextHud(hdc, v, 1204, 11, b, dim, false);
}

// ===================== MAP-EDITOR-V2 (C): warp point editor panel =====================
// Right-docked panel (same footprint as the spawn panel: 858..1272 x 128..668).
// Data model is the existing overlay W line: id x y w h target tx ty name.
// There is NO base-map warp table in the current MapServer (GmMapEditor only
// loads W lines from the overlay), so the list is the full set of active
// warp records; no synthetic "base" rows are invented.  New server command
// "set id map tx ty name" updates target+name in one undoable step.
const int WP_X = 858, WP_Y = 128, WP_W = 414, WP_H = 540;
const int WP_LIST_Y = WP_Y + 56, WP_ROW_H = 24, WP_ROWS = 6;
const int WP_DETAIL_Y = WP_Y + 204;
const int WP_MAP_Y = WP_Y + 230, WP_X_Y = WP_Y + 264, WP_Y_Y = WP_Y + 298, WP_NAME_Y = WP_Y + 332, WP_RECT_Y = WP_Y + 368;
const int WP_BTN_Y = WP_Y + 398, WP_BTN_H = 28;
const int WP_FEED_Y = WP_Y + 434;
const int WP_FLD_X = WP_X + 96, WP_FLD_MAP_W = 200, WP_FLD_NUM_W = 100, WP_FLD_NAME_W = 286;
const int WP_BTN_MX = WP_X + 202, WP_BTN_PX = WP_X + 234, WP_STEP_W = 28;
const int WP_BTN_PRESET_X = WP_X + 302, WP_BTN_PRESET_W = 82;
const int WP_BTN_SYNC_X = WP_X + WP_W - 140, WP_BTN_SYNC_W = 64, WP_BTN_SYNC_Y = WP_Y + 6, WP_BTN_SYNC_H = 22;
const int WP_BTN_UNDO_X = WP_X + WP_W - 70, WP_BTN_UNDO_W = 62, WP_BTN_UNDO_Y = WP_Y + 6, WP_BTN_UNDO_H = 22;
const int WP_BOTTOM_Y = WP_Y + 490;

int WarpListMaxScroll()
{
    int m = (int)g_warps.size() - WP_ROWS;
    return m < 0 ? 0 : m;
}

void WarpEnsureVisible()
{
    if (g_selWarp < 0) return;
    if (g_selWarp < g_warpScroll) g_warpScroll = g_selWarp;
    if (g_selWarp >= g_warpScroll + WP_ROWS) g_warpScroll = g_selWarp - WP_ROWS + 1;
    int maxScroll = WarpListMaxScroll();
    if (g_warpScroll > maxScroll) g_warpScroll = maxScroll;
    if (g_warpScroll < 0) g_warpScroll = 0;
}

void WarpPanelFeedback(const char *msg, bool err)
{
    g_warpFeedback = msg ? msg : "";
    g_warpFeedbackErr = err;
    if (err && !g_warpFeedback.empty()) SetStatus("传送点: %s", g_warpFeedback.c_str());
    Trace("warppanel %s %s", err ? "ERR" : "INFO", msg ? msg : "");
}

void WarpEditLoadFromSelection()
{
    if (g_selWarp >= 0 && g_selWarp < (int)g_warps.size())
    {
        const WarpRec &w = g_warps[g_selWarp];
        strncpy(g_warpEditMap, w.map.c_str(), sizeof(g_warpEditMap) - 1);
        g_warpEditMap[sizeof(g_warpEditMap) - 1] = 0;
        strncpy(g_warpEditName, w.name.c_str(), sizeof(g_warpEditName) - 1);
        g_warpEditName[sizeof(g_warpEditName) - 1] = 0;
        snprintf(g_warpEditX, sizeof(g_warpEditX), "%d", w.tx);
        snprintf(g_warpEditY, sizeof(g_warpEditY), "%d", w.ty);
    }
    else
    {
        strncpy(g_warpEditMap, g_targetMap, sizeof(g_warpEditMap) - 1);
        g_warpEditMap[sizeof(g_warpEditMap) - 1] = 0;
        strncpy(g_warpEditName, "warp", sizeof(g_warpEditName) - 1);
        g_warpEditName[sizeof(g_warpEditName) - 1] = 0;
        snprintf(g_warpEditX, sizeof(g_warpEditX), "%d", g_targetX);
        snprintf(g_warpEditY, sizeof(g_warpEditY), "%d", g_targetY);
    }
}

void WarpPanelSelectIndex(int idx)
{
    if (idx < 0 || idx >= (int)g_warps.size()) return;
    g_selWarp = idx;
    g_warpFieldFocus = WARP_NONE;
    g_warpFieldFresh = false;
    g_warpEditDirty = false;
    g_warpFeedback.clear();
    g_warpFeedbackErr = false;
    WarpEnsureVisible();
    WarpEditLoadFromSelection();
    const WarpRec &w = g_warps[idx];
    strncpy(g_targetMap, w.map.c_str(), sizeof(g_targetMap) - 1);
    g_targetMap[sizeof(g_targetMap) - 1] = 0;
    g_targetX = w.tx; g_targetY = w.ty; g_targetCustom = true;
    SetStatus("已选传送点 #%d -> %s (%d,%d) 名称=%s", w.id, w.map.c_str(), w.tx, w.ty, w.name.c_str());
    Trace("warp select idx=%d id=%d", idx, w.id);
}

void WarpPanelAfterSync()
{
    if (g_warpWantSel >= 0)
    {
        for (size_t i = 0; i < g_warps.size(); ++i)
            if (g_warps[i].id == g_warpWantSel) { g_selWarp = (int)i; break; }
        g_warpWantSel = -1;
    }
    if (g_selWarp < 0 || g_selWarp >= (int)g_warps.size()) g_selWarp = -1;
    if (g_selWarp >= 0) WarpEnsureVisible();
    int maxScroll = WarpListMaxScroll();
    if (g_warpScroll > maxScroll) g_warpScroll = maxScroll;
    if (g_warpScroll < 0) g_warpScroll = 0;
    g_warpFieldFresh = false;
    if (g_warpFieldFocus == WARP_NONE) WarpEditLoadFromSelection();
    if (!g_warpFeedbackErr && g_selWarp >= 0)
    {
        const WarpRec &w = g_warps[g_selWarp];
        char fb[200];
        snprintf(fb, sizeof(fb), "已选 #%d → %s (%d,%d) 名称=%s", w.id, w.map.c_str(), w.tx, w.ty, w.name.c_str());
        WarpPanelFeedback(fb, false);
    }
    Trace("warppanel sync n=%u sel=%d scroll=%d", (unsigned)g_warps.size(), g_selWarp, g_warpScroll);
}

const char *WarpValidateFields(int &tx, int &ty)
{
    std::string m(g_warpEditMap), nm(g_warpEditName);
    if (m.empty()) return "目标地图不能为空";
    if (m.size() > 40) return "目标地图过长（最多 40 字符）";
    for (size_t i = 0; i < m.size(); ++i)
    {
        unsigned char c = (unsigned char)m[i];
        if (!(isalnum(c) || c == '_' || c == '-' || c == '.')) return "目标地图非法：仅限字母/数字/_/-/.（不含空格）";
    }
    if (nm.empty()) return "名称不能为空";
    if (nm.size() > 24) return "名称过长（最多 24 字符）";
    for (size_t i = 0; i < nm.size(); ++i)
    {
        unsigned char c = (unsigned char)nm[i];
        if (!(isalnum(c) || c == '_' || c == '-' || c == '.')) return "名称非法：仅限字母/数字/_/-/.（W 行按空格分列）";
    }
    const std::string sx(g_warpEditX), sy(g_warpEditY);
    if (sx.empty() || sx.size() > 5 || sy.empty() || sy.size() > 5) return "目标 X/Y 需为 0..4096 的整数";
    for (size_t i = 0; i < sx.size(); ++i) if (!isdigit((unsigned char)sx[i])) return "目标 X 需为 0..4096 的整数";
    for (size_t i = 0; i < sy.size(); ++i) if (!isdigit((unsigned char)sy[i])) return "目标 Y 需为 0..4096 的整数";
    tx = atoi(sx.c_str()); ty = atoi(sy.c_str());
    if (tx < 0 || tx > 4096 || ty < 0 || ty > 4096) return "目标 X/Y 需在 0..4096 范围内";
    if (m == MapName && (tx >= MapW() || ty >= MapH())) return "目标为当前地图时 X/Y 需在当前地图范围内";
    return NULL;
}

void WarpApplyEdit()
{
    g_warpFieldFresh = false;
    if (g_selWarp < 0 || g_selWarp >= (int)g_warps.size())
    {
        WarpPanelFeedback("请先在清单或地图上选择一个传送点（新增请用 A/N 或下方提示）", true);
        return;
    }
    if (g_pending || g_syncing) { WarpPanelFeedback("上一个请求仍在处理，请稍候…", true); return; }
    if (!g_syncComplete) { WarpPanelFeedback("overlay 尚未同步完成，请稍候…", true); return; }
    int tx = 0, ty = 0;
    const char *err = WarpValidateFields(tx, ty);
    if (err) { WarpPanelFeedback(err, true); return; }
    const WarpRec &w = g_warps[g_selWarp];
    if (w.map == g_warpEditMap && w.tx == tx && w.ty == ty && w.name == g_warpEditName)
    {
        WarpPanelFeedback("无修改：目标地图/坐标/名称均与当前一致", false);
        g_warpFieldFocus = WARP_NONE;
        return;
    }
    char b[256];
    snprintf(b, sizeof(b), "set %d %s %d %d %s", w.id, g_warpEditMap, tx, ty, g_warpEditName);
    g_warpFieldFocus = WARP_NONE;
    g_warpEditDirty = false;
    WarpPanelFeedback("已提交修改，等待服务端回执并重同步…", false);
    SetStatus("修改传送点 #%d → %s (%d,%d) 名称=%s", w.id, g_warpEditMap, tx, ty, g_warpEditName);
    SendWarpCmd(b);
}

void WarpAddAtCursor()
{
    g_warpFieldFocus = WARP_NONE;
    g_warpFieldFresh = false;
    if (g_pending || g_syncing) { WarpPanelFeedback("上一个请求仍在处理，请稍候…", true); return; }
    if (!g_syncComplete) { WarpPanelFeedback("overlay 尚未同步完成，请稍候…", true); return; }
    if (!InMap(g_cursorX, g_cursorY))
    {
        WarpPanelFeedback("光标不在有效地图格：请先把鼠标移到地图上，再按 A/N（或用地图按钮）", true);
        return;
    }
    if (g_warps.size() >= 64) { WarpPanelFeedback("传送点已达上限 64 条，请先删除不需要的条目", true); return; }
    int tx = 0, ty = 0;
    const char *err = WarpValidateFields(tx, ty);
    if (err) { WarpPanelFeedback(err, true); return; }
    int maxId = 0;
    for (size_t i = 0; i < g_warps.size(); ++i) if (g_warps[i].id > maxId) maxId = g_warps[i].id;
    g_warpWantSel = maxId + 1;
    strncpy(g_targetMap, g_warpEditMap, sizeof(g_targetMap) - 1);
    g_targetMap[sizeof(g_targetMap) - 1] = 0;
    g_targetX = tx; g_targetY = ty; g_targetCustom = true;
    char b[256];
    snprintf(b, sizeof(b), "add %d %d 1 1 %s %d %d %s", g_cursorX, g_cursorY, g_warpEditMap, tx, ty, g_warpEditName);
    WarpPanelFeedback("已提交新增（光标处 1×1 触发格），等待服务端回执…", false);
    SetStatus("新增传送点 @(%d,%d) 1×1 → %s (%d,%d) 名称=%s", g_cursorX, g_cursorY, g_warpEditMap, tx, ty, g_warpEditName);
    SendWarpCmd(b);
}

void WarpDeleteSelected()
{
    int id = SelectedWarpId();
    if (id < 0) { WarpPanelFeedback("请先选择一个传送点再删除", true); return; }
    if (g_pending || g_syncing) { WarpPanelFeedback("上一个请求仍在处理，请稍候…", true); return; }
    char b[64]; snprintf(b, sizeof(b), "del %d", id);
    g_selWarp = -1;
    g_warpWantSel = -1;
    g_warpFieldFocus = WARP_NONE;
    g_warpFieldFresh = false;
    g_warpEditDirty = false;
    g_warpFeedbackErr = false;
    WarpEditLoadFromSelection();
    WarpPanelFeedback("已提交删除，等待回执；可按 Z 撤销恢复", false);
    SetStatus("删除传送点 #%d（Z 可撤销）", id);
    SendWarpCmd(b);
}

void WarpStepCoord(int which, int delta)
{
    char *buf = (which == 0) ? g_warpEditX : g_warpEditY;
    int v = atoi(buf);
    v = ClampInt(v + delta, 0, 4096);
    snprintf(buf, sizeof(g_warpEditX), "%d", v);
    g_warpEditDirty = true;
    g_warpFieldFocus = WARP_NONE;
    g_warpFieldFresh = false;
    g_warpFeedback.clear();
    g_warpFeedbackErr = false;
}

void WarpLocateSelected()
{
    g_warpFieldFocus = WARP_NONE;
    g_warpFieldFresh = false;
    if (g_selWarp < 0 || g_selWarp >= (int)g_warps.size())
    {
        WarpPanelFeedback("请先选择一个传送点再定位", true);
        return;
    }
    const WarpRec &w = g_warps[g_selWarp];
    if (w.map != MapName)
    {
        WarpPanelFeedback("目标地图不是当前地图，无法在当前视图定位目标点；已定位触发格", false);
    }
    int cx = w.x * TILE_SIZE + w.w * TILE_SIZE / 2;
    int cy = w.y * TILE_SIZE + w.h * TILE_SIZE / 2;
    int wantX = cx - SCREEN_WIDTH / 2;
    int wantY = cy - SCREEN_HEIGHT / 2;
    g_camPanX = wantX - Mapx;
    g_camPanY = wantY - Mapy;
    g_cursorX = w.x; g_cursorY = w.y;
    SetStatus("定位传送点 #%d：触发格 (%d,%d) %dx%d（不修改 overlay）", w.id, w.x, w.y, w.w, w.h);
    Trace("warp locate id=%d tile=%d,%d", w.id, w.x, w.y);
}

void WarpFocusField(int which)
{
    g_warpFieldFocus = which;
    g_warpFieldFresh = true;
    g_warpFeedback.clear();
    g_warpFeedbackErr = false;
    SetStatus("编辑传送点字段: 直接输入（首次输入替换原值）；Enter/应用修改 提交，Esc/取消 还原");
}

bool WarpPanelOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    (void)lParam;
    if (g_mode != MODE_WARP) return false;
    if (g_warpFieldFocus != WARP_NONE)
    {
        if (wParam == VK_ESCAPE)
        {
            g_warpFieldFocus = WARP_NONE;
            g_warpFieldFresh = false;
            WarpEditLoadFromSelection();
            WarpPanelFeedback("已取消字段编辑，恢复为当前传送点数值", false);
            return true;
        }
        if (wParam == VK_RETURN) { g_warpFieldFocus = WARP_NONE; g_warpFieldFresh = false; WarpApplyEdit(); return true; }
        if (wParam == VK_TAB) { g_warpFieldFocus = WARP_NONE; g_warpFieldFresh = false; return false; }
        char *buf = NULL; size_t cap = 0; bool numeric = false;
        if (g_warpFieldFocus == WARP_MAP) { buf = g_warpEditMap; cap = sizeof(g_warpEditMap); }
        else if (g_warpFieldFocus == WARP_NAME) { buf = g_warpEditName; cap = sizeof(g_warpEditName); }
        else if (g_warpFieldFocus == WARP_TX) { buf = g_warpEditX; cap = sizeof(g_warpEditX); numeric = true; }
        else if (g_warpFieldFocus == WARP_TY) { buf = g_warpEditY; cap = sizeof(g_warpEditY); numeric = true; }
        if (!buf) return true;
        if (wParam == VK_BACK)
        {
            if (g_warpFieldFresh) { buf[0] = 0; g_warpFieldFresh = false; }
            else { size_t n = strlen(buf); if (n > 0) buf[n - 1] = 0; }
            g_warpEditDirty = true;
            return true;
        }
        char add = 0;
        if (numeric)
        {
            if (wParam >= '0' && wParam <= '9') add = (char)wParam;
        }
        else
        {
            if ((wParam >= 'A' && wParam <= 'Z') || (wParam >= '0' && wParam <= '9')) add = (char)wParam;
            else if (wParam >= VK_NUMPAD0 && wParam <= VK_NUMPAD9) add = (char)('0' + (wParam - VK_NUMPAD0));
            else if (wParam == VK_OEM_MINUS) add = '-';
            else if (wParam == VK_OEM_PERIOD || wParam == VK_DECIMAL) add = '.';
            else if (wParam == VK_OEM_2) add = '/';
            else if (wParam == VK_OEM_PLUS) add = '+';
        }
        if (add)
        {
            if (g_warpFieldFresh) { buf[0] = 0; g_warpFieldFresh = false; }
            size_t n = strlen(buf);
            size_t maxLen = numeric ? 5 : (g_warpFieldFocus == WARP_MAP ? 40 : 24);
            if (n < maxLen && n + 1 < cap) { buf[n] = add; buf[n + 1] = 0; g_warpEditDirty = true; }
            return true;
        }
        return true; // swallow remaining keys while a field has focus
    }
    if (wParam == 'N' || wParam == 'A') { WarpAddAtCursor(); return true; }
    if (wParam == 'T')
    {
        g_targetPreset = (g_targetPreset + 1) % 3;
        g_targetCustom = false;
        ApplyTargetPreset();
        if (g_selWarp >= 0) { SendWarpTarget(); }
        else { WarpEditLoadFromSelection(); SetStatus("新增目标预设: %s (%d,%d)", g_targetMap, g_targetX, g_targetY); }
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
        else { WarpEditLoadFromSelection(); SetStatus("新增目标=当前图 %s (%d,%d)", g_targetMap, g_targetX, g_targetY); }
        return true;
    }
    if (wParam == VK_DELETE) { WarpDeleteSelected(); return true; }
    if (wParam == VK_RETURN && g_selWarp >= 0) { WarpApplyEdit(); return true; }
    return false; // Z/Shift+Z/R/Tab/Esc handled by the shared editor keys
}

bool WarpPanelMouse(UINT message, int lx, int ly)
{
    if (g_mode != MODE_WARP) return false;
    if (message != WM_LBUTTONDOWN) return true;
    // list rows
    if (lx >= WP_X + 8 && lx < WP_X + WP_W - 16 && ly >= WP_LIST_Y && ly < WP_LIST_Y + WP_ROWS * WP_ROW_H)
    {
        int idx = g_warpScroll + (ly - WP_LIST_Y) / WP_ROW_H;
        if (idx >= 0 && idx < (int)g_warps.size()) WarpPanelSelectIndex(idx);
        return true;
    }
    if (PKInRect(lx, ly, WP_BTN_SYNC_X, WP_BTN_SYNC_Y, WP_BTN_SYNC_W, WP_BTN_SYNC_H)) { GmDevMapOnKeyDown('R', 1); return true; }
    if (PKInRect(lx, ly, WP_BTN_UNDO_X, WP_BTN_UNDO_Y, WP_BTN_UNDO_W, WP_BTN_UNDO_H)) { GmDevMapOnKeyDown('Z', 1); return true; }
    // field focus
    if (PKInRect(lx, ly, WP_FLD_X - 2, WP_MAP_Y - 2, WP_FLD_MAP_W + 4, 30)) { WarpFocusField(WARP_MAP); return true; }
    if (PKInRect(lx, ly, WP_BTN_PRESET_X, WP_MAP_Y - 1, WP_BTN_PRESET_W, 28)) { g_warpFieldFocus = WARP_NONE; g_warpFieldFresh = false; GmDevMapOnKeyDown('T', 1); return true; }
    if (PKInRect(lx, ly, WP_FLD_X - 2, WP_X_Y - 2, WP_FLD_NUM_W + 4, 28)) { WarpFocusField(WARP_TX); return true; }
    if (PKInRect(lx, ly, WP_BTN_MX, WP_X_Y - 1, WP_STEP_W, 26)) { WarpStepCoord(0, -1); return true; }
    if (PKInRect(lx, ly, WP_BTN_PX, WP_X_Y - 1, WP_STEP_W, 26)) { WarpStepCoord(0, 1); return true; }
    if (PKInRect(lx, ly, WP_FLD_X - 2, WP_Y_Y - 2, WP_FLD_NUM_W + 4, 28)) { WarpFocusField(WARP_TY); return true; }
    if (PKInRect(lx, ly, WP_BTN_MX, WP_Y_Y - 1, WP_STEP_W, 26)) { WarpStepCoord(1, -1); return true; }
    if (PKInRect(lx, ly, WP_BTN_PX, WP_Y_Y - 1, WP_STEP_W, 26)) { WarpStepCoord(1, 1); return true; }
    if (PKInRect(lx, ly, WP_FLD_X - 2, WP_NAME_Y - 2, WP_FLD_NAME_W + 4, 30)) { WarpFocusField(WARP_NAME); return true; }
    // action row: apply / cancel / locate / delete
    if (PKInRect(lx, ly, WP_X + 14, WP_BTN_Y, 120, WP_BTN_H)) { g_warpFieldFocus = WARP_NONE; g_warpFieldFresh = false; WarpApplyEdit(); return true; }
    if (PKInRect(lx, ly, WP_X + 140, WP_BTN_Y, 104, WP_BTN_H)) { g_warpFieldFocus = WARP_NONE; g_warpFieldFresh = false; WarpEditLoadFromSelection(); WarpPanelFeedback("已还原字段为当前传送点数值", false); return true; }
    if (PKInRect(lx, ly, WP_X + 250, WP_BTN_Y, 72, WP_BTN_H)) { WarpLocateSelected(); return true; }
    if (PKInRect(lx, ly, WP_X + 328, WP_BTN_Y, 76, WP_BTN_H)) { WarpDeleteSelected(); return true; }
    // bottom: restore all / resync
    if (PKInRect(lx, ly, WP_X + 14, WP_BOTTOM_Y, 150, 26))
    {
        if (g_pending) WarpPanelFeedback("请稍候，上一个请求仍在等待回执…", true);
        else { g_warpFieldFocus = WARP_NONE; g_warpFieldFresh = false; SendMutation(GMDEV_MAP_OP_REVERT, "all"); }
        return true;
    }
    if (PKInRect(lx, ly, WP_X + 170, WP_BOTTOM_Y, 96, 26)) { GmDevMapOnKeyDown('R', 1); return true; }
    return true; // clicks on panel background are consumed (never fall through to map)
}

void WarpDrawField(HDC hdc, const drt::RGB565View &v, int x, int y, int w, int h, const char *txt, bool focused)
{
    const COLORREF gold = RGB(240, 214, 150);
    FillHud(x, y, w, h, RGB(24, 30, 40));
    HudFrameL(x, y, w, h, focused ? 2 : 1, focused ? gold : RGB(110, 130, 150));
    char buf[160];
    snprintf(buf, sizeof(buf), "%s%s", txt, focused ? "_" : "");
    TextHud(hdc, v, x + 7, y + 5, buf, focused ? RGB(255, 244, 214) : RGB(232, 232, 224), false);
}

void RenderWarpPanel(HDC hdc, const drt::RGB565View &v)
{
    if (g_mode != MODE_WARP) return;
    const COLORREF bg = RGB(12, 16, 22), border = RGB(196, 160, 92), gold = RGB(240, 214, 150), text = RGB(232, 232, 224);
    const COLORREF dim = RGB(150, 158, 168), green = RGB(130, 226, 150), red = RGB(244, 140, 126);
    FillHud(WP_X, WP_Y, WP_W, WP_H, bg);
    HudFrameL(WP_X, WP_Y, WP_W, WP_H, 2, border);
    HudFrameL(WP_X + 2, WP_Y + 2, WP_W - 4, WP_H - 4, 1, RGB(62, 74, 88));
    char b[320];
    snprintf(b, sizeof(b), "传送点编辑  %u / 64", (unsigned)g_warps.size());
    TextHud(hdc, v, WP_X + 10, WP_Y + 8, b, gold, true);
    FillHud(WP_BTN_SYNC_X, WP_BTN_SYNC_Y, WP_BTN_SYNC_W, WP_BTN_SYNC_H, RGB(38, 52, 62)); HudFrameL(WP_BTN_SYNC_X, WP_BTN_SYNC_Y, WP_BTN_SYNC_W, WP_BTN_SYNC_H, 1, border);
    TextHud(hdc, v, WP_BTN_SYNC_X + 8, WP_BTN_SYNC_Y + 3, "同步 R", text, false);
    FillHud(WP_BTN_UNDO_X, WP_BTN_UNDO_Y, WP_BTN_UNDO_W, WP_BTN_UNDO_H, RGB(38, 52, 62)); HudFrameL(WP_BTN_UNDO_X, WP_BTN_UNDO_Y, WP_BTN_UNDO_W, WP_BTN_UNDO_H, 1, border);
    TextHud(hdc, v, WP_BTN_UNDO_X + 8, WP_BTN_UNDO_Y + 3, "撤销 Z", text, false);

    // list
    int maxScroll = WarpListMaxScroll();
    int last = g_warpScroll + (maxScroll > 0 ? WP_ROWS : (int)g_warps.size());
    snprintf(b, sizeof(b), "清单 %d-%d / %u · 滚轮翻页 · overlay W 行", g_warps.empty() ? 0 : g_warpScroll + 1, last, (unsigned)g_warps.size());
    TextHud(hdc, v, WP_X + 12, WP_LIST_Y - 20, b, gold, false);
    if (g_warps.empty())
    {
        TextHud(hdc, v, WP_X + 14, WP_LIST_Y + 8, "当前地图还没有 overlay 传送点（W 行）。", dim, false);
        TextHud(hdc, v, WP_X + 14, WP_LIST_Y + 32, "把鼠标移到地图上，再按 A/N 或用「应用修改」上方字段作为新增默认值。", dim, false);
        TextHud(hdc, v, WP_X + 14, WP_LIST_Y + 56, "说明：当前服务端传送点只来自 overlay；基础 .map 无传送点表。", dim, false);
    }
    for (int row = 0; row < WP_ROWS; ++row)
    {
        int idx = g_warpScroll + row;
        if (idx < 0 || idx >= (int)g_warps.size()) break;
        int y = WP_LIST_Y + row * WP_ROW_H;
        const WarpRec &w = g_warps[idx];
        bool sel = (idx == g_selWarp);
        if (sel) { FillHud(WP_X + 8, y, WP_W - 30, WP_ROW_H - 1, RGB(42, 66, 86)); HudFrameL(WP_X + 8, y, WP_W - 30, WP_ROW_H - 1, 1, gold); }
        snprintf(b, sizeof(b), "#%d %s @(%d,%d) %dx%d -> %s (%d,%d)", w.id, w.name.c_str(), w.x, w.y, w.w, w.h, w.map.c_str(), w.tx, w.ty);
        TextHud(hdc, v, WP_X + 14, y + 2, b, sel ? gold : text, sel);
    }
    if (maxScroll > 0)
    {
        FillHud(WP_X + WP_W - 16, WP_LIST_Y, 6, WP_ROWS * WP_ROW_H, RGB(24, 30, 38));
        int thumbH = WP_ROWS * WP_ROW_H * WP_ROWS / (int)g_warps.size();
        if (thumbH < 20) thumbH = 20;
        int thumbY = WP_LIST_Y + (WP_ROWS * WP_ROW_H - thumbH) * g_warpScroll / maxScroll;
        FillHud(WP_X + WP_W - 15, thumbY, 4, thumbH, gold);
    }

    // detail / edit form
    const bool hasSel = (g_selWarp >= 0 && g_selWarp < (int)g_warps.size());
    if (hasSel)
    {
        const WarpRec &w = g_warps[g_selWarp];
        snprintf(b, sizeof(b), "已选 #%d  —  改字段后点「应用修改」写 overlay + audit", w.id);
        TextHud(hdc, v, WP_X + 12, WP_DETAIL_Y, b, gold, true);
    }
    else
    {
        TextHud(hdc, v, WP_X + 12, WP_DETAIL_Y, "未选传送点：点清单/地图触发框；下方字段为新增默认值", dim, false);
    }
    // target map row
    TextHud(hdc, v, WP_X + 14, WP_MAP_Y + 4, "目标地图", text, false);
    WarpDrawField(hdc, v, WP_FLD_X, WP_MAP_Y, WP_FLD_MAP_W, 26, g_warpEditMap, g_warpFieldFocus == WARP_MAP);
    FillHud(WP_BTN_PRESET_X, WP_MAP_Y, WP_BTN_PRESET_W, 26, RGB(38, 52, 62)); HudFrameL(WP_BTN_PRESET_X, WP_MAP_Y, WP_BTN_PRESET_W, 26, 1, border);
    TextHud(hdc, v, WP_BTN_PRESET_X + 10, WP_MAP_Y + 4, "预设 T", text, false);
    // target X row
    TextHud(hdc, v, WP_X + 14, WP_X_Y + 3, "目标 X", text, false);
    WarpDrawField(hdc, v, WP_FLD_X, WP_X_Y, WP_FLD_NUM_W, 24, g_warpEditX, g_warpFieldFocus == WARP_TX);
    FillHud(WP_BTN_MX, WP_X_Y, WP_STEP_W, 24, RGB(38, 52, 62)); HudFrameL(WP_BTN_MX, WP_X_Y, WP_STEP_W, 24, 1, border);
    TextHud(hdc, v, WP_BTN_MX + 8, WP_X_Y + 2, "-", gold, true);
    FillHud(WP_BTN_PX, WP_X_Y, WP_STEP_W, 24, RGB(38, 52, 62)); HudFrameL(WP_BTN_PX, WP_X_Y, WP_STEP_W, 24, 1, border);
    TextHud(hdc, v, WP_BTN_PX + 8, WP_X_Y + 2, "+", gold, true);
    TextHud(hdc, v, WP_X + 272, WP_X_Y + 3, "0..4096", dim, false);
    // target Y row
    TextHud(hdc, v, WP_X + 14, WP_Y_Y + 3, "目标 Y", text, false);
    WarpDrawField(hdc, v, WP_FLD_X, WP_Y_Y, WP_FLD_NUM_W, 24, g_warpEditY, g_warpFieldFocus == WARP_TY);
    FillHud(WP_BTN_MX, WP_Y_Y, WP_STEP_W, 24, RGB(38, 52, 62)); HudFrameL(WP_BTN_MX, WP_Y_Y, WP_STEP_W, 24, 1, border);
    TextHud(hdc, v, WP_BTN_MX + 8, WP_Y_Y + 2, "-", gold, true);
    FillHud(WP_BTN_PX, WP_Y_Y, WP_STEP_W, 24, RGB(38, 52, 62)); HudFrameL(WP_BTN_PX, WP_Y_Y, WP_STEP_W, 24, 1, border);
    TextHud(hdc, v, WP_BTN_PX + 8, WP_Y_Y + 2, "+", gold, true);
    TextHud(hdc, v, WP_X + 272, WP_Y_Y + 3, "0..4096", dim, false);
    // name / type tag row
    TextHud(hdc, v, WP_X + 14, WP_NAME_Y + 4, "名称/类型", text, false);
    WarpDrawField(hdc, v, WP_FLD_X, WP_NAME_Y, WP_FLD_NAME_W, 26, g_warpEditName, g_warpFieldFocus == WARP_NAME);
    // trigger rect row (read-only; right-click on map moves it)
    if (hasSel)
    {
        const WarpRec &w = g_warps[g_selWarp];
        snprintf(b, sizeof(b), "触发格 @(%d,%d) %dx%d（只读；右键地图移动）", w.x, w.y, w.w, w.h);
    }
    else snprintf(b, sizeof(b), "触发格：新增时=光标处 1×1（右键地图可移动已选触发格）");
    TextHud(hdc, v, WP_X + 14, WP_RECT_Y + 3, b, dim, false);
    // action buttons
    FillHud(WP_X + 14, WP_BTN_Y, 120, WP_BTN_H, RGB(46, 72, 58)); HudFrameL(WP_X + 14, WP_BTN_Y, 120, WP_BTN_H, 1, gold);
    TextHud(hdc, v, WP_X + 30, WP_BTN_Y + 6, "应用修改 Enter", text, true);
    FillHud(WP_X + 140, WP_BTN_Y, 104, WP_BTN_H, RGB(40, 48, 60)); HudFrameL(WP_X + 140, WP_BTN_Y, 104, WP_BTN_H, 1, border);
    TextHud(hdc, v, WP_X + 156, WP_BTN_Y + 6, "取消修改", text, false);
    FillHud(WP_X + 250, WP_BTN_Y, 72, WP_BTN_H, RGB(40, 48, 60)); HudFrameL(WP_X + 250, WP_BTN_Y, 72, WP_BTN_H, 1, border);
    TextHud(hdc, v, WP_X + 266, WP_BTN_Y + 6, "定位", text, false);
    FillHud(WP_X + 328, WP_BTN_Y, 76, WP_BTN_H, hasSel ? RGB(64, 40, 40) : RGB(34, 34, 38)); HudFrameL(WP_X + 328, WP_BTN_Y, 76, WP_BTN_H, 1, hasSel ? RGB(190, 120, 100) : border);
    TextHud(hdc, v, WP_X + 340, WP_BTN_Y + 6, "删除 Del", hasSel ? text : dim, false);
    // feedback line
    if (g_warpFeedback.empty())
        TextHud(hdc, v, WP_X + 14, WP_FEED_Y, "字段校验：地图/名称限 A-Z a-z 0-9 _ - .；X/Y 0..4096；非法输入不会发送", dim, false);
    else
        TextHud(hdc, v, WP_X + 14, WP_FEED_Y, g_warpFeedback.c_str(), g_warpFeedbackErr ? red : green, true);
    // hints
    TextHud(hdc, v, WP_X + 14, WP_FEED_Y + 24, "A/N=在光标处新增 1×1（用上方目标/名称）；T=下一预设；G=当前图/角色位；T 选中时立即改目标", dim, false);
    TextHud(hdc, v, WP_X + 14, WP_FEED_Y + 42, "Z 撤销上一步 · Shift+Z 恢复全部 · R 重同步 · 右键地图=移动触发格 · Esc 取消字段", dim, false);
    // bottom buttons
    FillHud(WP_X + 14, WP_BOTTOM_Y, 150, 26, RGB(40, 48, 60)); HudFrameL(WP_X + 14, WP_BOTTOM_Y, 150, 26, 1, border);
    TextHud(hdc, v, WP_X + 26, WP_BOTTOM_Y + 5, "恢复全部 Shift+Z", text, false);
    FillHud(WP_X + 170, WP_BOTTOM_Y, 96, 26, RGB(40, 48, 60)); HudFrameL(WP_X + 170, WP_BOTTOM_Y, 96, 26, 1, border);
    TextHud(hdc, v, WP_X + 184, WP_BOTTOM_Y + 5, "重同步 R", text, false);
    TextHud(hdc, v, WP_X + 276, WP_BOTTOM_Y + 5, "base 表=无（仅 overlay）", dim, false);
    // footer: field legend
    TextHud(hdc, v, WP_X + 14, WP_Y + WP_H - 18, "W 行字段: id x y w h -> map tx ty name；无独立 type 字段，name 兼作标签", dim, false);
}

} // namespace

bool GmDevMapActive()
{
    if (g_active) return true;
    return GetTickCount() < g_hotkeyGuardUntil; // consume the F10 keyup/repeat frames after exit
}

// MAP-UX-1 (B): one entry point for every mode switch (Tab / menu).  Clears all
// transient interaction state so nothing from the previous mode lingers.
void EditorSwitchMode(int mode)
{
    if (mode < 0 || mode >= MODE_COUNT) mode = MODE_ATTR;
    g_mode = mode;
    if (g_dragBtn != 0) { g_dragBtn = 0; ReleaseCapture(); }
    g_selObj = -1;
    g_selWarp = -1;
    g_placeObjId = 0;
    g_objPanelAnchored = false; g_objPanelHover = -1; g_objPanelWantSel = -1;
    TilePanelBlurState();
    g_camSpeedDrag = false;
    g_warpFieldFocus = WARP_NONE;
    g_warpHoverBtn = -1;
    g_warpEditDirty = false;
    PickerClose();
    g_spawnGlobalOpen = false;
    g_cursorX = -1; g_cursorY = -1;
    if (g_mode == MODE_TILE) { TilePanelEnsure(); }
    if (g_mode == MODE_WARP) { g_warpScroll = 0; WarpEditLoadFromSelection(); }
    if (g_mode == MODE_SPAWN) g_spawnWantResync = true;
    SetStatus("模式: %s", kModeName[g_mode]);
}

bool GmDevMapOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    if (g_picker.kind != PK_NONE) return PickerOnKeyDown(wParam, lParam);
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
    // MAP-EDITOR-V2 (A): the left brush panel owns its own typing (search) and
    // scroll keys first, so Esc leaves search instead of exiting the editor.
    if (g_mode == MODE_TILE && TilePanelOnKeyDown(wParam)) return true;
    if (wParam == VK_ESCAPE && g_mode == MODE_OBJ && g_placeObjId > 0)
    {
        g_placeObjId = 0;
        SetStatus("已取消放置模式；左键选择 / 右键移动 / E 替换 / Delete 删除");
        return true;
    }
    if (wParam == VK_F10 || wParam == VK_ESCAPE) { ExitEditor(); return true; }
    if (wParam == VK_F9 || wParam == VK_F11 || wParam == VK_F12) return false;
    if (wParam == VK_TAB)
    {
        EditorSwitchMode((g_mode + 1) % MODE_COUNT);
        return true;
    }
    if (wParam >= '1' && wParam <= '5' && g_mode == MODE_ATTR)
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
    if (g_mode == MODE_SPAWN && SpawnOnKeyDown(wParam, lParam)) return true;
    if (g_mode == MODE_OBJ)
    {
        if (wParam == 'E' || wParam == VK_RETURN) { g_placeObjId = 0; PickerOpen(PK_OBJECT, 0); return true; }
        if (wParam == 'N' || wParam == VK_INSERT) { g_placeObjId = 0; PickerOpen(PK_OBJECT, 1); return true; }
        if (wParam == 'F')
        {
            if (g_selObj >= 0 && g_selObj < (int)TotalMapObject)
            {
                int total = MoImage[Mo[g_selObj].id - 1].nFrameCount;
                if (total > 1)
                {
                    int next = ((int)Mo[g_selObj].curframe + 1) % total;
                    char b[64]; snprintf(b, sizeof(b), "F %d %d", g_selObj, next);
                    SendObjectCmd(b);
                }
                else SetStatus("该物件只有 1 帧，无帧可切换");
            }
            else SetStatus("先左键选择一个物件");
            return true;
        }
        if (wParam == VK_DELETE)
        {
            if (g_selObj >= 0 && g_selObj < (int)TotalMapObject)
            {
                char b[64]; snprintf(b, sizeof(b), "D %d", g_selObj);
                g_selObj = -1;
                g_objPanelAnchored = false; g_objPanelHover = -1;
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
                g_objPanelAnchored = false; g_objPanelHover = -1;
                SendObjectCmd(b);
            }
            else SetStatus("先选中物件并把光标移到目标格");
            return true;
        }
    }
    if (g_mode == MODE_WARP)
    {
        if (WarpPanelOnKeyDown(wParam, lParam)) return true;
    }
    if (wParam == 'Z')
    {
        const bool all = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        Trace("key Z all=%d pending=%d syncing=%d syncComplete=%d tileSearch=%d",
              all ? 1 : 0, g_pending ? 1 : 0, g_syncing ? 1 : 0, g_syncComplete ? 1 : 0,
              (g_mode == MODE_TILE && g_tilePanelSearchFocus) ? 1 : 0);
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

bool MapButtonClick(int lx, int ly)
{
    if (ly > 120) return false;
    if (g_mode == MODE_OBJ)
    {
        if (PKInRect(lx, ly, 1000, 34, 140, 26)) { g_placeObjId = 0; PickerOpen(PK_OBJECT, 1); return true; }
        if (PKInRect(lx, ly, 1000, 62, 78, 24)) { GmDevMapOnKeyDown('E', 1); return true; }
        if (PKInRect(lx, ly, 1082, 62, 78, 24)) { GmDevMapOnKeyDown('F', 1); return true; }
        if (PKInRect(lx, ly, 1164, 62, 100, 24)) { GmDevMapOnKeyDown(VK_DELETE, 1); return true; }
        if (PKInRect(lx, ly, 1000, 90, 78, 24)) { GmDevMapOnKeyDown('Z', 1); return true; }
        if (PKInRect(lx, ly, 1082, 90, 78, 24)) { if (!g_pending) SendMutation(GMDEV_MAP_OP_REVERT, "all"); return true; }
        if (PKInRect(lx, ly, 1164, 90, 100, 24)) { GmDevMapOnKeyDown('R', 1); return true; }
    }
    else if (g_mode == MODE_TILE)
    {
        if (PKInRect(lx, ly, 1050, 32, 100, 26))
        {
            g_tilePanelOpen = true;
            g_tilePanelSearchFocus = true;
            SetStatus("笔刷库: 在左侧搜索框输入英文/数字/ID（如 back 8、#123）；B/E 收起/展开");
            return true;
        }
        if (PKInRect(lx, ly, 1154, 32, 106, 26)) { GmDevMapOnKeyDown('Z', 1); return true; }
        if (PKInRect(lx, ly, 1050, 62, 100, 26)) { if (!g_pending) SendMutation(GMDEV_MAP_OP_REVERT, "all"); else SetStatus("请稍候，上一个请求仍在等待回执…"); return true; }
        if (PKInRect(lx, ly, 1154, 62, 106, 26)) { GmDevMapOnKeyDown('R', 1); return true; }
    }
    return false;
}

bool GmDevMapMouse(UINT message, int lx, int ly)
{
    if (g_picker.kind != PK_NONE)
    {
        g_pointMouseX = lx; g_pointMouseY = ly;
        return PickerOnMouse(message, lx, ly);
    }
    if (!g_active) return false;
    g_pointMouseX = lx; g_pointMouseY = ly;
    // Any left click on the editor UI / map (but not on the chat input row at
    // the bottom-left) pulls keyboard focus from the chat EDIT to the main
    // window so the panel search, Tab mode switch and Z/Shift+Z work at once.
    if (message == WM_LBUTTONDOWN && !(lx < 720 && ly >= 640)) EditorTakeKeyboardFocus();
    if (g_mode == MODE_SPAWN && (g_spawnGlobalOpen || lx >= 858)) return SpawnPanelMouse(message, lx, ly);
    // MAP-EDITOR-V2 (C): the warp editor panel owns the right dock (x>=858).
    if (g_mode == MODE_WARP && lx >= WP_X && ly >= 122) return WarpPanelMouse(message, lx, ly);
    // MAP-EDITOR-V2 (B): camera-speed slider lives on the HUD title row; it is
    // hit-tested before map buttons/drawing in every mode so it never paints.
    if (CamSpeedMouse(message, lx, ly))
    {
        // A click on the HUD slider is outside the brush panel: drop the
        // search text focus so Z/Tab/letters go back to the editor shortcuts
        // (otherwise Z would be typed into the still-focused search box).
        if (message == WM_LBUTTONDOWN) g_tilePanelSearchFocus = false;
        return true;
    }
    // MAP-EDITOR-V2 (A): persistent tile brush panel.  While a drag-paint is in
    // progress (g_dragBtn != 0) mouse events bypass the panel so the stroke can
    // finish anywhere; otherwise the panel consumes hits inside its rect only.
    if (g_mode == MODE_TILE && g_tilePanelOpen && g_dragBtn == 0)
    {
        const bool inPanel = PKInRect(lx, ly, TP_X, TP_Y, TP_W, TP_H);
        if (message == WM_LBUTTONDOWN && !inPanel) g_tilePanelSearchFocus = false;
        if (TilePanelMouse(message, lx, ly)) return true;
    }
    if (message == WM_LBUTTONDOWN && MapButtonClick(lx, ly)) return true;
    Mox = Mapx + lx; Moy = Mapy + ly;
    int tx, ty; WorldToTile(lx, ly, tx, ty);
    g_cursorX = InMap(tx, ty) ? tx : -1;
    g_cursorY = InMap(tx, ty) ? ty : -1;
    // MAP-OBJ-PANEL: the floating panel lives inside the map area, so it must be
    // hit-tested before OnMouseDown (buttons consume the event; never moves or
    // selects through the panel).  Hover is refreshed on every mouse move,
    // including the synthetic moves gameproc sends while the camera pans.
    if (g_mode == MODE_OBJ && g_picker.kind == PK_NONE)
    {
        ObjPanelGeom pg;
        if (ObjPanelCompute(pg))
        {
            int ph = ObjPanelButtonAt(pg, lx, ly);
            if (ph >= 0)
            {
                if (message == WM_MOUSEMOVE) g_objPanelHover = ph;
                else if (message == WM_LBUTTONDOWN) { g_objPanelHover = ph; ObjPanelActivate(ph); }
                return true;
            }
            if (ObjPanelPointIn(pg, lx, ly))
            {
                if (message == WM_MOUSEMOVE || message == WM_LBUTTONDOWN) g_objPanelHover = -1;
                return (message == WM_MOUSEMOVE || message == WM_LBUTTONDOWN ||
                        message == WM_LBUTTONUP || message == WM_RBUTTONDOWN || message == WM_RBUTTONUP);
            }
            if (message == WM_MOUSEMOVE) g_objPanelHover = -1;
        }
        else g_objPanelHover = -1;
    }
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
    if (g_picker.kind != PK_NONE) return PickerOnWheel(delta);
    if (!g_active) return false;
    if (g_mode == MODE_SPAWN) return SpawnOnWheel(delta);
    if (g_mode == MODE_WARP)
    {
        int maxScroll = WarpListMaxScroll();
        g_warpScroll -= (delta > 0) ? 1 : -1;
        g_warpScroll = ClampInt(g_warpScroll, 0, maxScroll);
        return true;
    }
    if (g_mode == MODE_TILE && TilePanelOnWheel(delta)) return true;
    if (g_mode != MODE_ATTR && g_mode != MODE_TILE) return false;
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
    if (op == GMDEV_MAP_OP_SPAWN || op == GMDEV_MAP_OP_SPAWN_SYNC || op == GMDEV_MAP_OP_SPAWN_GLOBAL)
    {
        SpawnOnAck(op, ack, body);
        return;
    }
    if (ack.result != GMDEV_MAP_OK)
    {
        SetStatus("编辑失败: %s", body.empty() ? "server error" : body.c_str());
        Trace("ack op=%u result=%d body=%s", (unsigned)op, ack.result, body.c_str());
        if (op == GMDEV_MAP_OP_SYNC) { g_syncing = false; g_wantResync = true; }
        else g_wantResync = true;
        g_objPanelWantSel = -1;
        if (g_mode == MODE_WARP)
        {
            g_warpWantSel = -1;
            g_warpFieldFresh = false;
            WarpPanelFeedback(body.empty() ? "server error" : body.c_str(), true);
        }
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
            if (g_mode == MODE_WARP) WarpPanelAfterSync();
            SetStatus("地图 overlay 已同步: 属性 %u 格, 地块 %u 格, 地表 %u 格, 传送点 %u, 物件命令 %u",
                      (unsigned)g_attr.size(), (unsigned)g_tiles.size(), (unsigned)g_ground.size(), (unsigned)g_warps.size(), (unsigned)g_objLines.size());
            Trace("sync complete attrs=%u tiles=%u ground=%u warps=%u objs=%u", (unsigned)g_attr.size(), (unsigned)g_tiles.size(), (unsigned)g_ground.size(), (unsigned)g_warps.size(), (unsigned)g_objLines.size());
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
    // MAP-EDITOR-V2 P0 (focus): keep keyboard focus on the game main window for
    // as long as the editor is open.  Clicking the HUD / speed slider / panels,
    // or an IME / edit child holding focus, could otherwise leave the OS focus
    // away from g_hwndMain, so Z / Shift+Z / Tab / letter keys were swallowed
    // before GmDevMapOnKeyDown ever saw them (v3: first Z did nothing, while a
    // later Z reached the game's DirectInput quick keys instead).  Only re-take
    // focus while we are the foreground window, so we never steal it from the
    // user's other applications.
    if (GetForegroundWindow() == g_hwndMain && GetFocus() != g_hwndMain)
        SetFocus(g_hwndMain);
    if (g_MapBuildEpoch != g_enterMapEpoch)
    {
        // Same-map MapMove also reloads MapBuild()+LoadTOI(); re-apply the overlay.
        g_enterMapEpoch = g_MapBuildEpoch;
        g_camPanX = g_camPanY = 0;
        if (ResetRuntimeFromBase()) SetStatus("地图已重载，overlay 已重放");
        else SetStatus("地图重载后 overlay 重放失败");
        return;
    }
    if (g_mode == MODE_SPAWN && g_syncComplete && !g_pending && !g_syncing)
    {
        if (g_spawnWantResync || !g_spawnLoaded) { g_spawnWantResync = false; SpawnSyncStart(!g_spawnLoaded); }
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
        if (g_pendingOp == GMDEV_MAP_OP_SPAWN_SYNC) g_spawnWantResync = true;
        if (g_pendingOp == GMDEV_MAP_OP_SPAWN || g_pendingOp == GMDEV_MAP_OP_SPAWN_GLOBAL) g_spawnWantResync = true;
        if (g_pendingOp != GMDEV_MAP_OP_SPAWN && g_pendingOp != GMDEV_MAP_OP_SPAWN_SYNC && g_pendingOp != GMDEV_MAP_OP_SPAWN_GLOBAL) g_wantResync = true;
        g_objPanelWantSel = -1;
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

    // Editor camera pan: arrow keys move the view independently of the hero.
    if (GetForegroundWindow() == g_hwndMain)
    {
        // MAP-EDITOR-V2 (B): slider-controlled speed (8..32, default 10 px/frame);
        // Shift keeps the old 2.4x boost (10 -> 24, identical to the old default).
        const bool fast = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        int step = fast ? (g_camSpeed * 12 / 5) : g_camSpeed;
        int dx = 0, dy = 0;
        if (GetAsyncKeyState(VK_LEFT) & 0x8000) dx -= step;
        if (GetAsyncKeyState(VK_RIGHT) & 0x8000) dx += step;
        if (GetAsyncKeyState(VK_UP) & 0x8000) dy -= step;
        if (GetAsyncKeyState(VK_DOWN) & 0x8000) dy += step;
        if (dx || dy) { g_camPanX += dx; g_camPanY += dy; }
    }
}

void GmDevMapMenuOpenMode(int mode)
{
    if (!g_active)
    {
        if (!GmDevSelfCanSend() || GmDevSelfGet().gmMode != 1)
        {
            MessageBoxA(g_hwndMain, "请先在 GM 面板 (F9) 开启 GM 模式，再使用地图编辑。", "GM 地图编辑", MB_OK | MB_ICONINFORMATION);
            return;
        }
        if (!EnsureEnter()) return;
    }
    if (mode < 0 || mode >= MODE_COUNT) mode = MODE_ATTR;
    EditorSwitchMode(mode);
    Trace("menu open mode=%d", mode);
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

void GmDevMapApplyCamera(int &mapx, int &mapy)
{
    if (!g_active) return;
    const int w = MapW() * TILE_SIZE, h = MapH() * TILE_SIZE;
    const int maxX = (w > SCREEN_WIDTH) ? (w - SCREEN_WIDTH) : 0;
    const int maxY = (h > SCREEN_HEIGHT) ? (h - SCREEN_HEIGHT) : 0;
    int x = mapx + g_camPanX;
    int y = mapy + g_camPanY;
    if (x < 0) x = 0;
    if (x > maxX) x = maxX;
    if (y < 0) y = 0;
    if (y > maxY) y = maxY;
    // Normalize the offset so switching from hero-follow to free pan doesn't drift.
    g_camPanX = x - mapx;
    g_camPanY = y - mapy;
    mapx = x;
    mapy = y;
}

void GmDevMapRenderWorld() { RenderWorldOverlay(); }
void GmDevMapRenderHud() { RenderHudOverlay(); }
void GmDevMapExit() { ExitEditor(); }

#endif // GM_DEV_BUILD
