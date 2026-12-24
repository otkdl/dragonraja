// GmDevPanelLayout.h -- pure layout/hit-test math for the M2.1 in-game GM
// overlay panel.  No Windows/game dependencies so it can be unit-tested in
// isolation (1280x720 logical + 1920x1080 stretched client coordinates).
#pragma once

#ifdef GM_DEV_BUILD

namespace gmdevpanel
{

enum
{
    kPanelW = 520,
    kPanelH = 384,
    kDefaultX = 380,
    kDefaultY = 136,
    kTitleH = 30
};

struct Rect
{
    int x, y, w, h;
};

struct Layout
{
    int x, y, w, h;
    Rect title;
    Rect closeBtn;
    Rect modeBtn;
    Rect refreshBtn;
    Rect hideBtn;
    Rect visibilityRow;   // placeholder row (full width)
    Rect soulRow;
    Rect speedRow;
    Rect whoRow;
    Rect whoBtn;          // M2.2 WHO half-button (row 4)
    Rect whereBtn;        // M2.2 WHERE half-button (row 4)
};

enum Hit
{
    kHitNone = 0,
    kHitBody = 1,
    kHitTitle = 2,
    kHitClose = 3,
    kHitMode = 4,
    kHitRefresh = 5,
    kHitHide = 6,
    kHitVisibility = 7,   // M2.2 visible/hidden toggle (row 1)
    kHitWho = 8,          // M2.2 read-only WHO (row 4 left)
    kHitWhere = 9,        // M2.2 read-only WHERE (row 4 right)
    kHitAppearance = 10   // M2.2c appearance display toggle (soulRow reused)
};

inline bool Contains(const Rect &r, int x, int y)
{
    return x >= r.x && y >= r.y && x < r.x + r.w && y < r.y + r.h;
}

inline void ClampPosition(int &px, int &py)
{
    if (px < 0) px = 0;
    if (py < 0) py = 0;
    if (px > 1280 - kPanelW) px = 1280 - kPanelW;
    if (py > 720 - kPanelH) py = 720 - kPanelH;
}

inline Layout BuildLayout(int px, int py)
{
    ClampPosition(px, py);
    Layout L;
    L.x = px; L.y = py; L.w = kPanelW; L.h = kPanelH;
    L.title.x = px; L.title.y = py; L.title.w = kPanelW; L.title.h = kTitleH;
    L.closeBtn.x = px + kPanelW - 34; L.closeBtn.y = py + 5; L.closeBtn.w = 24; L.closeBtn.h = 20;
    // M2.1 layout: a full-width two-line mode button (label + last ACK detail)
    // and wider placeholder rows; vertical spacing avoids overlapping text.
    L.modeBtn.x = px + 24; L.modeBtn.y = py + 96; L.modeBtn.w = 472; L.modeBtn.h = 46;
    L.refreshBtn.x = px + 24; L.refreshBtn.y = py + 346; L.refreshBtn.w = 120; L.refreshBtn.h = 28;
    L.hideBtn.x = px + 376; L.hideBtn.y = py + 346; L.hideBtn.w = 120; L.hideBtn.h = 28;
    L.visibilityRow.x = px + 150; L.visibilityRow.y = py + 154; L.visibilityRow.w = 346; L.visibilityRow.h = 26;
    L.soulRow.x = px + 150; L.soulRow.y = py + 186; L.soulRow.w = 346; L.soulRow.h = 26;
    L.speedRow.x = px + 150; L.speedRow.y = py + 218; L.speedRow.w = 346; L.speedRow.h = 26;
    L.whoRow.x = px + 150; L.whoRow.y = py + 250; L.whoRow.w = 346; L.whoRow.h = 26;
    L.whoBtn.x = px + 150; L.whoBtn.y = py + 250; L.whoBtn.w = 170; L.whoBtn.h = 26;
    L.whereBtn.x = px + 326; L.whereBtn.y = py + 250; L.whereBtn.w = 170; L.whereBtn.h = 26;
    return L;
}

inline int HitTest(const Layout &L, int lx, int ly)
{
    if (Contains(L.closeBtn, lx, ly)) return kHitClose;
    if (Contains(L.modeBtn, lx, ly)) return kHitMode;
    if (Contains(L.refreshBtn, lx, ly)) return kHitRefresh;
    if (Contains(L.hideBtn, lx, ly)) return kHitHide;
    if (Contains(L.visibilityRow, lx, ly)) return kHitVisibility;
    if (Contains(L.whoBtn, lx, ly)) return kHitWho;
    if (Contains(L.whereBtn, lx, ly)) return kHitWhere;
    if (Contains(L.soulRow, lx, ly)) return kHitAppearance;
    if (Contains(L.title, lx, ly)) return kHitTitle;
    Rect panel = { L.x, L.y, L.w, L.h };
    if (Contains(panel, lx, ly)) return kHitBody;
    return kHitNone;
}

// Mirrors MapClientToLogic's stretch mapping for the logical 1280x720 canvas.
// Used by the unit test and documented here so 1920x1080 hit tests match the
// real mouse path (which calls MapClientToLogic before GmDevPanelMouse).
inline void MapClientToLogical(int cx, int cy, int clientW, int clientH, int &lx, int &ly)
{
    if (clientW <= 0) clientW = 1;
    if (clientH <= 0) clientH = 1;
    if (cx < 0) cx = 0;
    if (cy < 0) cy = 0;
    if (cx >= clientW) cx = clientW - 1;
    if (cy >= clientH) cy = clientH - 1;
    lx = (int)((long)cx * 1280 / clientW);
    ly = (int)((long)cy * 720 / clientH);
}

} // namespace gmdevpanel

#endif // GM_DEV_BUILD
