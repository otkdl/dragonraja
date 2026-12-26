// GmDevMercVisual.cpp -- task-132 (MERC-ART-2001; integration from task-128)
//
// Original class artwork for the mercenary system, compiled in EVERY build.
//   * Four brand-new characters generated 2026-12-26 with Seedance
//     (model zhenzhen-image-nb-3-lowprice, 1k, 8-direction turnaround sheets)
//     in the 2001 Dragon Raja style: mature adult pretty-realism, semi-realistic
//     dark-fantasy digital painting, steel / bronze / leather materials, ember
//     orange accents; the 2001 key visual was used ONLY as a style/palette
//     reference and each class idle sheet as its character reference.  Composed
//     by D:\BuildTools\merc-art-2001-assets\scripts\compose_sheets_2001.py into
//     768x768 raw RGBA sheets.  NO old monster / NPC / Santa pixels are read or
//     copied here; nothing on the server changes.
//   * Bar NPCs ("独酌·战士"/"法师"/"祭司"/"盗贼") -> ONE stable seated frame
//     from <cls>_bar (task-134).  The 2001 build alternated <cls>_bar <->
//     <cls>_bardrink every 650 ms, but those two sheets were generated
//     INDEPENDENTLY (two Seedance prompts / two sheets): the shared anchor only
//     pins the lowest row, while the stool legs/seat, hips, knees, arms and mug
//     are different drawings in each sheet.  Measured at 66px: 50-77% of the
//     sprite's pixels change every toggle and the silhouette bbox jumps up to
//     1.3px vertically / 2.5px horizontally (raw cell bbox up to 9.3px) - the
//     user-visible "stool and character both jump".  A drink frame can only be
//     animated safely when it is derived from the SAME fixed base (stool, hips,
//     feet and body pixels identical; only arm/mug/head allowed to change).
//     With only the two independently generated sheets available, the stable
//     single frame is the honest fix: all bar phases draw the same
//     gm_merc_<cls>_bar sheet at the same anchor / scale / shadow.
//     Set env DR_MERC_BAR_ANIM=1 to reproduce the old alternating loop (A/B
//     evidence / rollback switch, default OFF).
//   * Hired mercenary entities ("Merc-Warrior" .. "Merc-Rogue") ->
//     idle / walk / battle / attack1 / attack2 with the same action mapping as
//     the GM Santa layer (walking: [walk, idle, walk, idle]; attack windup ->
//     attack1, strike -> attack2, last frame -> battle; battle idle -> battle).
//   * Class window portrait -> idle d0 BUST crop (head + shoulders, task-132:
//     a 250px full-body figure in a 168x196 card had an ~18px face; the bust
//     crop shows the pretty-realism face / hair / armour detail).  GM panel
//     class card (56x106) keeps the full-body idle d0.
//
// Sheet contract (produced by compose_sheets_2001.py):
//   768x768 RGBA (2,359,296 bytes, raw, no header), 4 cols x 2 rows, 192x384
//   cells, direction d -> col=d%4,row=d/4:
//     d0 front, d1 front-right, d2 right, d3 back-right,
//     d4 back, d5 back-left, d6 left, d7 front-left.
//   Every cell shares the same ground anchor (96, 362) = foot centre / lowest
//   boot or stool row, and a per-class body scale (idle bbox height 250px), so
//   turn / peace<->battle / walk / attack never shift the feet on screen.
//   task-134 scale: kWorldH=76 (was 66).  Reference: native default players
//   at 1280x720 are 1:1 sprites, male 39x66 / female 24x65 px (full frame);
//   the 2001 merc body was 66px incl. weapon tips and only ~61px of body, i.e.
//   narrower/smaller than the default hero in the same scene.  76px makes the
//   body read at the default player's mass (head ~10px, shoulders ~26px) and
//   the bar NPC 240/250*76 = 73px incl. stool (was 63px), 4 classes equal.
//   task-134 clarity: the raw sheets deployed with this build are processed by
//   D:\BuildTools\merc-art-scale-assets\scripts\enhance_sheets.py - a second
//   post-compose green-fringe despill (54,488 green edge px -> 0), unsharp
//   (r=1.8, 90%) and +6% saturation; alpha/anchors are byte-identical to
//   MERC-ART-2001, so all footCx/bottom checks still hold.
//   task-132 anchor fix: footCx is now measured as the midpoint of the thick
//   ground-support columns over the bottom 60 rows, re-measured on the FINAL
//   rescaled cell and shifted to 96 (task-128's median-of-bottom-30-rows rule
//   left 203 footCx FAILs, extreme cells off by up to ~59px).  All 224 cells
//   now sit at 96 +-1 / 362 +-1 and no cell alpha touches its border.
//   Our own soft ground shadow is drawn in the early shadow pass (the native
//   NPC shadow is skipped for these two character kinds).
//
// Rollback: set env DR_MERC_NEWART=0 or remove ./data/gm_merc_*.rgba; then
// GmDevMercVisual_ShouldOverride() returns false and the legacy sprite path is
// used unchanged.
#include "stdafx.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "GmDevMercVisual.h"
#include "GmDevMerc.h"
#include "Char.h"
#include "dragon.h"
#include "RGB565Target.h"

namespace {

const int kSheetW = 768;
const int kSheetH = 768;
const int kCellW = 192;
const int kCellH = 384;
const int kAnchorX = 96;         // cell px, foot centre x (all cells)
const int kAnchorY = 362;        // cell px, lowest boot / stool row
const double kIdleCellH = 250.0; // composed idle bbox height (cell px)
const double kWorldH = 76.0;     // task-134: logical screen height of the idle body (was 66)
const double kWorldScale = kWorldH / kIdleCellH;

enum { ST_IDLE = 0, ST_WALK, ST_BATTLE, ST_ATTACK1, ST_ATTACK2, ST_BAR, ST_BARDRINK, ST_COUNT };

const char *kStateStem[ST_COUNT] = {"idle", "walk", "battle", "attack1", "attack2", "bar", "bardrink"};
const char *kClassStem[5] = {"", "warrior", "mage", "priest", "rogue"};
const char *kClassAscii[5] = {"", "Warrior", "Mage", "Priest", "Rogue"};
// GBK / UTF-8 "战士","法师","祭司","盗贼" (same encodings as GmDevMerc.cpp)
const char *kClsGbk[5] = {"", "\xD5\xBD\xCA\xBF", "\xB7\xA8\xCA\xA6", "\xBC\xC0\xCB\xBE", "\xB5\xC1\xD4\xF4"};
const char *kClsUtf[5] = {"", "\xE6\x88\x98\xE5\xA3\xAB", "\xE6\xB3\x95\xE5\xB8\x88",
                          "\xE7\xA5\xAD\xE5\x8F\xB8", "\xE7\x9B\x97\xE8\xB4\xBC"};

unsigned char *g_sheet[5][ST_COUNT];
bool g_tried[5][ST_COUNT];
int g_envState = -1; // -1 unknown, 0 disabled, 1 enabled

// ---- class / state detection ------------------------------------------------

int ClassFromName(const char *name, bool bar)
{
    if (!name || !name[0]) return 0;
    for (int i = 1; i <= 4; ++i)
    {
        if (strstr(name, kClsGbk[i]) != NULL || strstr(name, kClsUtf[i]) != NULL) return i;
    }
    if (!bar && _strnicmp(name, "Merc-", 5) == 0)
    {
        const char *suf = name + 5;
        for (int i = 1; i <= 4; ++i)
            if (_stricmp(suf, kClassAscii[i]) == 0) return i;
    }
    if (!bar && strstr(name, "Merc-") != NULL)
    {
        for (int i = 1; i <= 4; ++i)
            if (strstr(name, kClassAscii[i]) != NULL) return i;
    }
    return 0;
}

// Returns 1..4 when the character is a bar NPC or a hired mercenary and the
// class can be identified purely from its name.  No other monster/NPC matches.
int ClassFromChar(CCharacter *ch)
{
    if (!ch || !ch->name[0]) return 0;
    if (ch->type != SPRITETYPE_NPC && ch->type != SPRITETYPE_MONSTER) return 0;
    if (GmDevMercIsBarNpc(ch)) return ClassFromName(ch->name, true);
    return ClassFromName(ch->name, false);
}

bool EnvEnabled()
{
    if (g_envState < 0)
    {
        g_envState = 1;
        const char *e = getenv("DR_MERC_NEWART");
        if (e && e[0] == '0') g_envState = 0;
    }
    return g_envState != 0;
}

// task-134: opt-in A/B switch to reproduce the old bar<->bardrink loop.
// Default OFF -> ST_BAR single fixed base (no jump).  Read once, like EnvEnabled.
bool BarAlternateEnabled()
{
    static int s = -1;
    if (s < 0)
    {
        const char *e = getenv("DR_MERC_BAR_ANIM");
        s = (e && e[0] == '1') ? 1 : 0;
    }
    return s == 1;
}

unsigned char *LoadSheet(int cls, int state)
{
    if (cls < 1 || cls > 4 || state < 0 || state >= ST_COUNT) return 0;
    if (g_tried[cls][state]) return g_sheet[cls][state];
    g_tried[cls][state] = true;
    const size_t bytes = (size_t)kSheetW * kSheetH * 4u;
    char p1[256], p2[256];
    snprintf(p1, sizeof(p1), "./data/gm_merc_%s_%s.rgba", kClassStem[cls], kStateStem[state]);
    snprintf(p2, sizeof(p2), "./gm_merc_%s_%s.rgba", kClassStem[cls], kStateStem[state]);
    const char *paths[2] = {p1, p2};
    unsigned char *buf = (unsigned char *)malloc(bytes);
    if (!buf) return 0;
    for (int i = 0; i < 2; ++i)
    {
        FILE *fp = fopen(paths[i], "rb");
        if (!fp) continue;
        fseek(fp, 0, SEEK_END);
        long total = ftell(fp);
        fseek(fp, 0, SEEK_SET);
        if (total == (long)(bytes + 512)) fseek(fp, 512, SEEK_SET);
        size_t got = fread(buf, 1, bytes, fp);
        fclose(fp);
        if (got == bytes)
        {
            g_sheet[cls][state] = buf;
            return buf;
        }
    }
    free(buf);
    return 0;
}

// Soft dark oval to ground the actor; drawn in the early shadow pass so the
// tile/roof/front layers still occlude it exactly like native NPC shadows.
void DrawGroundShadow(drt::RGB565View &view, int centerX, int footY, int targetW)
{
    int rx = targetW * 3 / 5;
    if (rx < 10) rx = 10;
    if (rx > 22) rx = 22;
    int ry = 4;
    int cy = footY - 2;
    for (int dy = -ry; dy <= ry; ++dy)
    {
        int y = cy + dy;
        if (y < 0 || y >= view.height) continue;
        unsigned short *row = drt::Row565(view, y);
        double v = (double)dy / (double)ry;
        for (int dx = -rx; dx <= rx; ++dx)
        {
            int x = centerX + dx;
            if (x < 0 || x >= view.width) continue;
            double u = (double)dx / (double)rx;
            double q = u * u + v * v;
            if (q >= 1.0) continue;
            int a = (int)(96.0 * (1.0 - q) + 0.5);
            if (a <= 0) continue;
            unsigned short dst = row[x];
            int dr = ((dst >> 11) & 31) * 255 / 31;
            int dg = ((dst >> 5) & 63) * 255 / 63;
            int db = (dst & 31) * 255 / 31;
            int rr = (12 * a + dr * (255 - a)) / 255;
            int gg = (10 * a + dg * (255 - a)) / 255;
            int bb = (8 * a + db * (255 - a)) / 255;
            row[x] = (unsigned short)(((rr >> 3) << 11) | ((gg >> 2) << 5) | (bb >> 3));
        }
    }
}

// Draws one direction cell of a 768x768 sheet with the shared foot anchor.
// 3x3 box-supersampled alpha blending; clip rect restricts output to a panel.
void BlendCell(const unsigned char *sheet, int d, drt::RGB565View &view,
               double anchorX, double anchorY, double scale, int bob,
               int clipX0, int clipY0, int clipX1, int clipY1)
{
    if (!sheet) return;
    if (d < 0 || d > 7) d = 0;
    const int col = d % 4, row = d / 4;
    const double cellX = anchorX - kAnchorX * scale;
    const double cellY = anchorY - kAnchorY * scale - (double)bob;
    int x0 = (int)(cellX); if (x0 < 0) x0 = 0;
    int y0 = (int)(cellY); if (y0 < 0) y0 = 0;
    int x1 = (int)(cellX + kCellW * scale) + 1; if (x1 > view.width) x1 = view.width;
    int y1 = (int)(cellY + kCellH * scale) + 1; if (y1 > view.height) y1 = view.height;
    if (clipX0 > x0) x0 = clipX0;
    if (clipY0 > y0) y0 = clipY0;
    if (clipX1 < x1) x1 = clipX1;
    if (clipY1 < y1) y1 = clipY1;
    if (x0 >= x1 || y0 >= y1) return;
    const double inv = 1.0 / scale;
    const double sub = inv / 3.0;
    const int rowBase = row * kCellH;
    for (int py = y0; py < y1; ++py)
    {
        unsigned short *dstRow = drt::Row565(view, py);
        double vc = ((double)py + 0.5 - cellY) * inv;
        for (int px = x0; px < x1; ++px)
        {
            double uc = ((double)px + 0.5 - cellX) * inv;
            int sumA = 0, sumR = 0, sumG = 0, sumB = 0;
            for (int j = -1; j <= 1; ++j)
            {
                int sy = (int)(vc + j * sub);
                if (sy < 0) sy = 0; else if (sy >= kCellH) sy = kCellH - 1;
                const unsigned char *srow = sheet + ((size_t)(rowBase + sy) * kSheetW + col * kCellW) * 4u;
                for (int i = -1; i <= 1; ++i)
                {
                    int sx = (int)(uc + i * sub);
                    if (sx < 0) sx = 0; else if (sx >= kCellW) sx = kCellW - 1;
                    const unsigned char *p = srow + sx * 4;
                    int a = p[3];
                    if (!a) continue;
                    sumA += a;
                    sumR += p[0] * a;
                    sumG += p[1] * a;
                    sumB += p[2] * a;
                }
            }
            if (sumA <= 0) continue;
            // coverage = sumA / (9*255); colour = alpha-weighted mean
            int a = sumA / 9;
            if (a <= 0) continue;
            int sr = sumR / sumA, sg = sumG / sumA, sb = sumB / sumA;
            unsigned short dst = dstRow[px];
            int dr = ((dst >> 11) & 31) * 255 / 31;
            int dg = ((dst >> 5) & 63) * 255 / 63;
            int db = (dst & 31) * 255 / 31;
            int rr = (sr * a + dr * (255 - a)) / 255;
            int gg = (sg * a + dg * (255 - a)) / 255;
            int bb = (sb * a + db * (255 - a)) / 255;
            if (rr > 255) rr = 255; if (gg > 255) gg = 255; if (bb > 255) bb = 255;
            dstRow[px] = (unsigned short)(((rr >> 3) << 11) | ((gg >> 2) << 5) | (bb >> 3));
        }
    }
}

// First opaque row of the idle d0 cell (top of the character's head).  Used to
// crop the class-window portrait bust without hard-coding a per-class height.
int IdleTop(const unsigned char *sheet)
{
    if (!sheet) return (int)(kAnchorY - kIdleCellH);
    for (int y = 0; y < kCellH; ++y)
    {
        const unsigned char *row = sheet + (size_t)y * kSheetW * 4u; // d0: col 0, row 0
        for (int x = 0; x < kCellW; ++x)
            if (row[x * 4 + 3] > 64) return y;
    }
    return (int)(kAnchorY - kIdleCellH);
}

// Like BlendCell but draws a sub-rectangle [sx0,sx1) x [sy0,sy1) of cell d,
// scaled to fit and bottom-anchored at (anchorX, bottomY).  Used for the
// class-window bust portrait (head + shoulders) of the pretty-realism art.
void BlendCrop(const unsigned char *sheet, int d, drt::RGB565View &view,
               double anchorX, double bottomY, double scale,
               int sx0, int sy0, int sx1, int sy1,
               int clipX0, int clipY0, int clipX1, int clipY1)
{
    if (!sheet || scale <= 0.0) return;
    if (d < 0 || d > 7) d = 0;
    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > kCellW) sx1 = kCellW;
    if (sy1 > kCellH) sy1 = kCellH;
    if (sx1 <= sx0 || sy1 <= sy0) return;
    const int col = d % 4, row = d / 4;
    const double w = (double)(sx1 - sx0) * scale;
    const double h = (double)(sy1 - sy0) * scale;
    const double dstX = anchorX - w * 0.5;
    const double dstY = bottomY - h;
    int x0 = (int)dstX; if (x0 < 0) x0 = 0;
    int y0 = (int)dstY; if (y0 < 0) y0 = 0;
    int x1 = (int)(dstX + w) + 1; if (x1 > view.width) x1 = view.width;
    int y1 = (int)(dstY + h) + 1; if (y1 > view.height) y1 = view.height;
    if (clipX0 > x0) x0 = clipX0;
    if (clipY0 > y0) y0 = clipY0;
    if (clipX1 < x1) x1 = clipX1;
    if (clipY1 < y1) y1 = clipY1;
    if (x0 >= x1 || y0 >= y1) return;
    const double inv = 1.0 / scale;
    const double sub = inv / 3.0;
    const int rowBase = row * kCellH;
    for (int py = y0; py < y1; ++py)
    {
        unsigned short *dstRow = drt::Row565(view, py);
        const double vc = (double)sy0 + ((double)py + 0.5 - dstY) * inv;
        for (int px = x0; px < x1; ++px)
        {
            const double uc = (double)sx0 + ((double)px + 0.5 - dstX) * inv;
            int sumA = 0, sumR = 0, sumG = 0, sumB = 0;
            for (int j = -1; j <= 1; ++j)
            {
                int sy = (int)(vc + j * sub);
                if (sy < sy0) sy = sy0; else if (sy >= sy1) sy = sy1 - 1;
                const unsigned char *srow = sheet + ((size_t)(rowBase + sy) * kSheetW + col * kCellW) * 4u;
                for (int i = -1; i <= 1; ++i)
                {
                    int sx = (int)(uc + i * sub);
                    if (sx < sx0) sx = sx0; else if (sx >= sx1) sx = sx1 - 1;
                    const unsigned char *p = srow + sx * 4;
                    int a = p[3];
                    if (!a) continue;
                    sumA += a;
                    sumR += p[0] * a;
                    sumG += p[1] * a;
                    sumB += p[2] * a;
                }
            }
            if (sumA <= 0) continue;
            int a = sumA / 9;
            if (a <= 0) continue;
            int sr = sumR / sumA, sg = sumG / sumA, sb = sumB / sumA;
            unsigned short dst = dstRow[px];
            int dr = ((dst >> 11) & 31) * 255 / 31;
            int dg = ((dst >> 5) & 63) * 255 / 63;
            int db = (dst & 31) * 255 / 31;
            int rr = (sr * a + dr * (255 - a)) / 255;
            int gg = (sg * a + dg * (255 - a)) / 255;
            int bb = (sb * a + db * (255 - a)) / 255;
            if (rr > 255) rr = 255; if (gg > 255) gg = 255; if (bb > 255) bb = 255;
            dstRow[px] = (unsigned short)(((rr >> 3) << 11) | ((gg >> 2) << 5) | (bb >> 3));
        }
    }
}

bool IsWalkingAction(int action)
{
    switch (action)
    {
        case ACTION_BASIC_WALK:
        case ACTION_BATTLE_WALK_OWNHAND:
        case ACTION_RUN:
        case ACTION_BATTLE_WALK_TWOHAND:
            return true;
        default:
            return false;
    }
}

bool IsAttackAction(int action)
{
    switch (action)
    {
        case ACTION_ATTACK_ONESWORD1:
        case ACTION_ATTACK_ONESWORD2:
        case ACTION_ATTACK_BONG_DOWN:
        case ACTION_ATTACK_BONG_JJIRKI:
        case ACTION_ATTACK_BONG_ROUND:
        case ACTION_ATTACK_BOW:
        case ACTION_ATTACK_PENSWORD2:
        case ACTION_ATTACK_PENSING1:
        case ACTION_ATTACK_PENSING2:
        case ACTION_THROW:
        case ACTION_MAGIC_BEFORE:
        case ACTION_MAGIC_CASTING:
        case ACTION_MAGIC_CASTING2:
            return true;
        default:
            return false;
    }
}

// Pick the sheet + gait bob for a hired mercenary entity (same mapping rules
// as the GM Santa layer in GmDevVisual.cpp).
int MercPose(CCharacter *ch, int *bob)
{
    *bob = 0;
    const int action = (int)ch->nCurrentAction;
    if (IsWalkingAction(action))
    {
        int cnt = 12;
        if (action >= 0 && action < MAX_ANIMATION)
        {
            int n = ch->AnimationTable[action].nCount;
            if (n >= 4) cnt = n;
        }
        int cf = ch->nCurrentFrame;
        if (cf < 0) cf = 0;
        if (cf >= cnt) cf = cnt - 1;
        int phase = (cf * 4) / cnt;
        if (phase < 0) phase = 0;
        if (phase > 3) phase = 3;
        if (phase == 0 || phase == 2) { *bob = 1; return ST_WALK; }
        return ST_IDLE;
    }
    if (IsAttackAction(action))
    {
        int cnt = 8;
        if (action >= 0 && action < MAX_ANIMATION)
        {
            int n = ch->AnimationTable[action].nCount;
            if (n >= 3) cnt = n;
        }
        int cf = ch->nCurrentFrame;
        if (cf < 0) cf = 0;
        if (cf >= cnt) cf = cnt - 1;
        if (cf <= 0) return ST_ATTACK1;           // windup
        if (cf >= cnt - 1) return ST_BATTLE;      // recover / back to guard
        return ST_ATTACK2;                        // strike
    }
    if (action == ACTION_BATTLE_NONE || action == ACTION_BATTLE_NONE_TWOHAND) return ST_BATTLE;
    return ST_IDLE;
}

} // namespace

const char *GmDevMercVisual_ClassStem(int cls)
{
    return (cls >= 1 && cls <= 4) ? kClassStem[cls] : "";
}

void GmDevMercVisual_Reload()
{
    for (int c = 1; c <= 4; ++c)
        for (int s = 0; s < ST_COUNT; ++s)
        {
            if (g_sheet[c][s]) { free(g_sheet[c][s]); g_sheet[c][s] = 0; }
            g_tried[c][s] = false;
        }
    g_envState = -1;
}

bool GmDevMercVisual_ShouldOverride(CCharacter *ch)
{
    if (!EnvEnabled()) return false;
    int cls = ClassFromChar(ch);
    if (!cls) return false;
    // Only override when the new idle sheet is actually present: a missing
    // deployment silently falls back to the legacy sprite.
    return LoadSheet(cls, ST_IDLE) != 0;
}

void GmDevMercVisual_DrawNpc(CCharacter *ch, int x, int y, int shadow)
{
    if (!EnvEnabled()) return;
    int cls = ClassFromChar(ch);
    if (!cls) return;
    if (!LoadSheet(cls, ST_IDLE)) return;
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;

    int dir = (int)ch->direction;
    if (dir < 0 || dir > 7) dir = 0;
    // Ground line matches the legacy NPC draw: h_DisplayNPC passes x = ch->x-Mapx,
    // y = ch->y-Mapy and subtracts ch->height before drawing the body.
    int centerX = x;
    int footY = y - ch->height + 1;

    int state = ST_IDLE;
    int bob = 0;
    int shadowW = 30;
    const bool isBar = GmDevMercIsBarNpc(ch) != 0;
    if (isBar)
    {
        // task-134: STABLE single seated frame.  Every bar NPC (all 4 classes,
        // every direction, every phase) draws the SAME gm_merc_<cls>_bar cell
        // at the SAME anchor (96,362), scale and shadow, so consecutive frames
        // are pixel-identical and the stool/hips/feet/body cannot jump.
        // (Optional A/B switch: DR_MERC_BAR_ANIM=1 restores the old 650 ms
        // bar<->bardrink alternation that the user reported as jumping.)
        state = ST_BAR;
        if (BarAlternateEnabled())
        {
            DWORD now = GetTickCount();
            int phase = (int)((now / 650) % 4);
            state = (phase >= 2) ? ST_BARDRINK : ST_BAR;
        }
        shadowW = 40;
    }
    else
    {
        state = MercPose(ch, &bob);
    }

    if (shadow == 0)
    {
        DrawGroundShadow(view, centerX, footY, shadowW);
        return;
    }
    unsigned char *sheet = LoadSheet(cls, state);
    if (!sheet) sheet = LoadSheet(cls, ST_IDLE);
    if (!sheet) return;
    DrawGroundShadow(view, centerX, footY, shadowW);
    BlendCell(sheet, dir, view, (double)centerX, (double)footY, kWorldScale, bob,
              0, 0, view.width, view.height);
}

bool GmDevMercVisual_DrawPortrait(int cls, int lx, int ly, int lw, int lh, int style)
{
    if (cls < 1 || cls > 4) return false;
    unsigned char *sheet = LoadSheet(cls, ST_IDLE);
    if (!sheet) return false;
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return false;
    if (lw <= 0 || lh <= 0) return false;
    int x0 = (int)((long)lx * view.width / 1280);
    int y0 = (int)((long)ly * view.height / 720);
    int x1 = (int)((long)(lx + lw) * view.width / 1280);
    int y1 = (int)((long)(ly + lh) * view.height / 720);
    if (x1 <= x0 || y1 <= y0) return false;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > view.width) x1 = view.width;
    if (y1 > view.height) y1 = view.height;

    GdiFlush(); // make sure pending GDI text/fills are already in the canvas

    // class-tinted backing card (task-132: 2001 palette — steel+crimson,
    // bronze+cold cyan, ivory+pale gold, black leather+ember orange)
    static const int kBg[5][3] = {
        {0, 0, 0}, {32, 27, 27}, {25, 29, 29}, {35, 36, 29}, {29, 24, 21}};
    static const int kAcc[5][3] = {
        {0, 0, 0}, {176, 62, 44}, {68, 158, 190}, {212, 184, 120}, {208, 116, 50}};
    for (int y = y0; y < y1; ++y)
    {
        unsigned short *row = drt::Row565(view, y);
        double ty = (double)(y - y0) / (double)(y1 - y0);
        for (int x = x0; x < x1; ++x)
        {
            double tx = (double)(x - x0) / (double)(x1 - x0);
            double d = (tx - 0.5) * (tx - 0.5) * 2.2 + (ty - 0.62) * (ty - 0.62) * 1.7;
            double g = 1.0 - d;
            if (g < 0) g = 0;
            int r = (int)(kBg[cls][0] * (0.72 + 0.28 * ty) + kAcc[cls][0] * 0.30 * g * g);
            int gg = (int)(kBg[cls][1] * (0.72 + 0.28 * ty) + kAcc[cls][1] * 0.30 * g * g);
            int b = (int)(kBg[cls][2] * (0.72 + 0.28 * ty) + kAcc[cls][2] * 0.30 * g * g);
            if (r > 255) r = 255; if (gg > 255) gg = 255; if (b > 255) b = 255;
            row[x] = (unsigned short)(((r >> 3) << 11) | ((gg >> 2) << 5) | (b >> 3));
        }
    }
    // gold border (2 logical px on the big class-window card, 1px on GM cards)
    int bw = (style == 1) ? 2 : 1;
    for (int k = 0; k < bw; ++k)
    {
        for (int x = x0 + k; x < x1 - k; ++x)
        {
            if (y0 + k < view.height) drt::Row565(view, y0 + k)[x] = (unsigned short)((146 >> 3) << 11 | (110 >> 2) << 5 | (58 >> 3));
            if (y1 - 1 - k >= 0) drt::Row565(view, y1 - 1 - k)[x] = (unsigned short)((74 >> 3) << 11 | (54 >> 2) << 5 | (30 >> 3));
        }
        for (int y = y0 + k; y < y1 - k; ++y)
        {
            drt::Row565(view, y)[x0 + k] = (unsigned short)((146 >> 3) << 11 | (110 >> 2) << 5 | (58 >> 3));
            drt::Row565(view, y)[x1 - 1 - k] = (unsigned short)((146 >> 3) << 11 | (110 >> 2) << 5 | (58 >> 3));
        }
    }

    // sprite: idle d0.
    int inset = (style == 1) ? 10 : 4;
    int availW = x1 - x0 - 2 * inset;
    int availH = y1 - y0 - 2 * inset;
    double anchorX = (double)(x0 + x1) / 2.0;
    if (style == 1)
    {
        // class-window portrait: idle d0 BUST crop (head + shoulders) so the
        // pretty-realism face / hair / armour detail stays readable in the card.
        int top = IdleTop(sheet);
        int sx0 = kAnchorX - 60, sx1 = kAnchorX + 60;
        int sy0 = top - 8; if (sy0 < 0) sy0 = 0;
        int sy1 = sy0 + 120; if (sy1 > kCellH) sy1 = kCellH;
        double sH = (double)availH / (double)(sy1 - sy0);
        double sW = (double)availW / (double)(sx1 - sx0);
        double s = sH < sW ? sH : sW;
        double bottomY = (double)(y1 - inset + 2);
        BlendCrop(sheet, 0, view, anchorX, bottomY, s, sx0, sy0, sx1, sy1, x0 + bw, y0 + bw, x1 - bw, y1 - bw);
        return true;
    }
    // GM panel class card (56x106): full-body idle d0, anchored bottom-centre.
    double sH = (double)availH / 330.0;
    double sW = (double)availW / 192.0;
    double s = sH < sW ? sH : sW;
    double anchorY = (double)(y1 - inset + 2);
    BlendCell(sheet, 0, view, anchorX, anchorY, s, 0, x0 + bw, y0 + bw, x1 - bw, y1 - bw);
    return true;
}
