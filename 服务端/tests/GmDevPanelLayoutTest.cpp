// GmDevPanelLayoutTest.cpp -- M2.1 overlay panel pure-layout unit test (x86/x64).
// Builds without any game/Windows dependency: /DGM_DEV_BUILD.
#include <stdio.h>
#include <string.h>
#include "../Client/Debug/GmDevPanelLayout.h"

using namespace gmdevpanel;

static int g_failures = 0;
static int g_checks = 0;

#define CHECK(cond, msg) do { ++g_checks; if (!(cond)) { ++g_failures; printf("FAIL: %s (line %d)\n", msg, __LINE__); } } while (0)

static void CheckRect(const Rect &r, int x, int y, int w, int h, const char *name)
{
    char msg[200];
    snprintf(msg, sizeof(msg), "%s rect mismatch: got (%d,%d,%d,%d) want (%d,%d,%d,%d)",
             name, r.x, r.y, r.w, r.h, x, y, w, h);
    CHECK(r.x == x && r.y == y && r.w == w && r.h == h, msg);
}

static void TestDefaultLayout()
{
    Layout L = BuildLayout(kDefaultX, kDefaultY);
    CHECK(L.x == 380 && L.y == 136 && L.w == 520 && L.h == 384, "default panel rect");
    CheckRect(L.title, 380, 136, 520, 30, "title");
    CheckRect(L.closeBtn, 866, 141, 24, 20, "close");
    CheckRect(L.modeBtn, 404, 232, 472, 46, "mode");
    CheckRect(L.refreshBtn, 404, 482, 120, 28, "refresh");
    CheckRect(L.hideBtn, 756, 482, 120, 28, "hide");
    CheckRect(L.visibilityRow, 530, 290, 346, 26, "visibility");
    CheckRect(L.soulRow, 530, 322, 346, 26, "soul");
    CheckRect(L.speedRow, 530, 354, 346, 26, "speed");
    CheckRect(L.whoRow, 530, 386, 346, 26, "who");
    CheckRect(L.whoBtn, 530, 386, 170, 26, "whoBtn");
    CheckRect(L.whereBtn, 706, 386, 170, 26, "whereBtn");

    CHECK(HitTest(L, 640, 145) == kHitTitle, "title hit");
    CHECK(HitTest(L, 876, 150) == kHitClose, "close hit (wins over title)");
    CHECK(HitTest(L, 640, 240) == kHitMode, "mode hit");
    CHECK(HitTest(L, 450, 490) == kHitRefresh, "refresh hit");
    CHECK(HitTest(L, 810, 490) == kHitHide, "hide hit");
    CHECK(HitTest(L, 640, 310) == kHitVisibility, "visibility hit");
    CHECK(HitTest(L, 640, 335) == kHitBody, "body hit");
    CHECK(HitTest(L, 600, 398) == kHitWho, "who hit");
    CHECK(HitTest(L, 800, 398) == kHitWhere, "where hit");
    CHECK(HitTest(L, 379, 136) == kHitNone, "outside left edge");
    CHECK(HitTest(L, 900, 520) == kHitNone, "outside bottom-right");
    CHECK(HitTest(L, 900, 136) == kHitNone, "outside right edge");
}

static void TestBordersAndEdges()
{
    Layout L = BuildLayout(kDefaultX, kDefaultY);
    CHECK(HitTest(L, L.x, L.y) == kHitTitle, "top-left is title");
    CHECK(HitTest(L, L.x + L.w - 1, L.y) == kHitTitle, "top-right title, close is lower");
    CHECK(HitTest(L, L.x + L.w - 1, L.y + L.h - 1) == kHitBody, "bottom-right body");
    CHECK(HitTest(L, L.x + L.w, L.y) == kHitNone, "right of panel");
    CHECK(HitTest(L, L.x, L.y + L.h) == kHitNone, "below panel");
    CHECK(HitTest(L, L.closeBtn.x, L.closeBtn.y) == kHitClose, "close top-left");
    CHECK(HitTest(L, L.closeBtn.x + L.closeBtn.w - 1, L.closeBtn.y + L.closeBtn.h - 1) == kHitClose, "close bottom-right");
    CHECK(HitTest(L, L.closeBtn.x + L.closeBtn.w, L.closeBtn.y) == kHitTitle, "right of close is title");
    CHECK(HitTest(L, L.modeBtn.x, L.modeBtn.y) == kHitMode, "mode top-left");
    CHECK(HitTest(L, L.modeBtn.x + L.modeBtn.w - 1, L.modeBtn.y + L.modeBtn.h - 1) == kHitMode, "mode bottom-right");
    CHECK(HitTest(L, L.refreshBtn.x + L.refreshBtn.w, L.refreshBtn.y) == kHitBody, "right of refresh is body");
    CHECK(HitTest(L, L.hideBtn.x + L.hideBtn.w - 1, L.hideBtn.y + L.hideBtn.h - 1) == kHitHide, "hide bottom-right");
}

static void TestClamping()
{
    int x = -50, y = -20;
    ClampPosition(x, y);
    CHECK(x == 0 && y == 0, "clamp negative");
    x = 5000; y = 5000;
    ClampPosition(x, y);
    CHECK(x == 760 && y == 336, "clamp max (1280-520, 720-384)");
    Layout L = BuildLayout(9999, 9999);
    CHECK(L.x == 760 && L.y == 336, "BuildLayout clamps");
    CHECK(L.x + L.w == 1280 && L.y + L.h == 720, "clamped panel fully inside");
    CHECK(HitTest(L, 760 + 520 - 1, 336 + 384 - 1) == kHitBody, "clamped bottom-right hit");
}

static void TestCoordinateMapping()
{
    int lx = 0, ly = 0;
    // 1280x720 identity.
    MapClientToLogical(640, 360, 1280, 720, lx, ly);
    CHECK(lx == 640 && ly == 360, "1280x720 identity center");
    MapClientToLogical(650, 390, 1280, 720, lx, ly);
    CHECK(lx == 650 && ly == 390, "1280x720 identity account field");
    MapClientToLogical(1279, 719, 1280, 720, lx, ly);
    CHECK(lx == 1279 && ly == 719, "1280x720 identity bottom-right");
    // 1920x1080 stretch (1.5x) mapping.
    MapClientToLogical(960, 540, 1920, 1080, lx, ly);
    CHECK(lx == 640 && ly == 360, "1920x1080 center -> 640,360");
    MapClientToLogical(1919, 1079, 1920, 1080, lx, ly);
    CHECK(lx == 1279 && ly == 719, "1920x1080 bottom-right -> 1279,719");
    MapClientToLogical(-5, -5, 1920, 1080, lx, ly);
    CHECK(lx == 0 && ly == 0, "clamp negative client coords");
    MapClientToLogical(5000, 5000, 1920, 1080, lx, ly);
    CHECK(lx == 1279 && ly == 719, "clamp beyond client coords");
    // Button centers at 1920x1080 hit the same logical controls.
    Layout L = BuildLayout(kDefaultX, kDefaultY);
    int cx = (L.modeBtn.x + L.modeBtn.w / 2) * 3 / 2;
    int cy = (L.modeBtn.y + L.modeBtn.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(lx >= L.modeBtn.x && lx < L.modeBtn.x + L.modeBtn.w && ly >= L.modeBtn.y && ly < L.modeBtn.y + L.modeBtn.h, "1920x1080 mode center maps");
    CHECK(HitTest(L, lx, ly) == kHitMode, "1920x1080 mode hit");
    cx = (L.closeBtn.x + L.closeBtn.w / 2) * 3 / 2;
    cy = (L.closeBtn.y + L.closeBtn.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitClose, "1920x1080 close hit");
    cx = (L.hideBtn.x + L.hideBtn.w / 2) * 3 / 2;
    cy = (L.hideBtn.y + L.hideBtn.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitHide, "1920x1080 hide hit");
    cx = (L.refreshBtn.x + L.refreshBtn.w / 2) * 3 / 2;
    cy = (L.refreshBtn.y + L.refreshBtn.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitRefresh, "1920x1080 refresh hit");
    // Title drag: logical (L.x+100,L.y+10) maps from 1920 coords and remains title.
    MapClientToLogical((L.x + 100) * 3 / 2, (L.y + 10) * 3 / 2, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitTitle, "1920x1080 title drag hit");
    cx = (L.whoBtn.x + L.whoBtn.w / 2) * 3 / 2;
    cy = (L.whoBtn.y + L.whoBtn.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitWho, "1920x1080 who hit");
    cx = (L.whereBtn.x + L.whereBtn.w / 2) * 3 / 2;
    cy = (L.whereBtn.y + L.whereBtn.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitWhere, "1920x1080 where hit");
    cx = (L.visibilityRow.x + L.visibilityRow.w / 2) * 3 / 2;
    cy = (L.visibilityRow.y + L.visibilityRow.h / 2) * 3 / 2;
    MapClientToLogical(cx, cy, 1920, 1080, lx, ly);
    CHECK(HitTest(L, lx, ly) == kHitVisibility, "1920x1080 visibility hit");
}

static void TestRowPlaceholders()
{
    Layout L = BuildLayout(kDefaultX, kDefaultY);
    // M2.2: visibility row + WHO/WHERE halves are clickable; soul/speed are placeholders.
    CHECK(HitTest(L, L.visibilityRow.x + 10, L.visibilityRow.y + 10) == kHitVisibility, "visibility row clickable");
    CHECK(HitTest(L, L.soulRow.x + 10, L.soulRow.y + 10) == kHitBody, "soul row body");
    CHECK(HitTest(L, L.speedRow.x + 10, L.speedRow.y + 10) == kHitBody, "speed row body");
    CHECK(HitTest(L, L.whoBtn.x + 10, L.whoBtn.y + 10) == kHitWho, "who btn hit");
    CHECK(HitTest(L, L.whereBtn.x + 10, L.whereBtn.y + 10) == kHitWhere, "where btn hit");
    CHECK(HitTest(L, L.whoBtn.x + L.whoBtn.w + 2, L.whoRow.y + 10) == kHitBody, "who/where gap is body");
}

int main()
{
    TestDefaultLayout();
    TestBordersAndEdges();
    TestClamping();
    TestCoordinateMapping();
    TestRowPlaceholders();
    printf("GmDevPanelLayoutTest: checks=%d failures=%d\n", g_checks, g_failures);
    if (g_failures == 0) printf("PASS\n");
    return g_failures == 0 ? 0 : 1;
}
