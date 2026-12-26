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
// task-141 (MERC-ART-TEMPLATE) additions:
//   * World art re-generated from ONE gender body template per class (default base body
//     001000.spr male / 000000.spr female, 8 dirs x 6 rows: idle/walk/battle/attack1/
//     attack2/bar) -> one Seedance repaint per class -> cut/crop with ONE shared class
//     scale -> 8dir x 6state raw.  No per-direction / per-state generation any more.
//   * task-150 shadow = GROUND PROJECTION (supersedes task-141/task-145 and the interim
//     Santa-oval clone): the user rejected every "translate an upright silhouette" variant
//     ("your shadows are all wrong"; a body-height dark shape to the right reads as a
//     second person).  The shadow is the object's projection onto the GROUND: it is rooted
//     at the boots (height h -> 0 offset), and every silhouette pixel at height h above the
//     ground is laid onto the ground at a fixed light direction scaled by h:
//         x = footX + (sx - anchorX)*scale*kSquashX + h*kLeanX
//         y = footY + 1 + h*kLeanY
//     kLeanX=0.45, kLeanY=0.42 -> the head's shadow lands ~(+34,-32) px UP-RIGHT of the
//     feet while the boots' shadow sits right under the boots.  DIRECTION CORRECTED TO
//     UP-RIGHT per the user's red-line annotation of the native guard shadow: in the real
//     screenshot the shadow starts at the boots and runs up-right (screen y DECREASES,
//     the dark band goes from the boots to hip height beside the body), ~45 deg, ~50 px
//     long, ~30 px tall.  So the shadow is a flattened, sheared ground projection that
//     starts AT the feet and extends UP-RIGHT - never an upright clone beside the body.
//     Shape follows the current frame's silhouette (current direction; idle/bar/run/hurt/die
//     included), direction is fixed (no rotation with 8 directions), pixel rule = native
//     `dst = (dst & 0xF7DE) >> 1` (hard edge, ~50% darkening), drawn in the early shadow
//     pass (shadow==0) so map foreground occludes it.  It does not grow with the pose:
//     a taller silhouette only reaches further along the same fixed projection ray.
//   * task-145 idle = native sequence 1,2,3,2 (267 ms/pose, 1.068 s; idle1==idle3),
//     natural upper-body sway + chest expansion (no whole-body vertical lift/scaling),
//     knees/boots rows >= 287 byte-identical.
//   * Bar: stable 2-frame breathing (bar <-> bar2, rows >= 270 = stool/seat/hips/feet
//     byte-identical, upper body +5 raw px); the old independently-drawn
//     bar<->bardrink toggle is removed.  DR_MERC_BAR_ANIM=0 -> static bar.
//   * Class-window portrait: gm_merc_<cls>_bust.rgba (168x196, 2001 key-art bust card),
//     independent of the in-world sprite; fallback = old idle d0 crop.
//   * Bar body scale: same template common scale, +7% to keep the seated body from
//     reading smaller than standing (generated sit rows came out ~6% shorter).
//   * EXT states (run/hurt/die) from a second one-shot repaint on native run(46,48) /
//     hurt(51,50) / die(53,51,50,52) body rows: ST_RUN/ST_RUN2 (ACTION_RUN loop),
//     ST_HURT/ST_HURT2 (ACTION_ATTACKED), ST_DIE1..ST_DIE4 (ACTION_DIE, last = lying).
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

// SmallMenu.cpp: the game's three-state peace/battle/PK selector (0 peace, 1 battle,
// 2 PK).  Hero->peacests is normalised to 0/1 by SettingBasicAction(), so PK is only
// visible through GetBattlePeace() (main_interface.data[IF_BATTLE_PEACE]).
extern int GetBattlePeace();

namespace {

const double kIdleCellH = 250.0; // composed idle bbox height (cell px)
const double kWorldH = 76.0;     // task-134: logical screen height of the idle body (was 66)
const double kWorldScale = kWorldH / kIdleCellH;
// task-150: foot-rooted ground projection (see header).  Fixed light direction UP-RIGHT
// (user red-line annotation of the native guard shadow; screen y decreases with height):
// a silhouette pixel h world-px above the ground is laid onto the ground h*kLeanX to the
// right and h*kLeanY UP from its foot-plane position; kSquashX foreshortens the width.
// Head (h=76) -> (+34.2, -31.9) px; boots (h~0) -> at the boots.  Native guard measured:
// boots -> far end ~(+37,-37) px (~-45 deg, ~52 px long, visible band ~36x33 px).
const double kShadowLeanX = 0.45;
const double kShadowLeanY = 0.42;
const double kShadowSquashX = 0.75;
const int kShadowMaskW = 144;
const int kShadowMaskH = 96;
const int kShadowMaskX0 = -48;   // mask origin relative to anchorX (world px); covers 384-wide action cells
const int kShadowMaskY0 = -40;   // mask origin relative to anchorY (world px)

// task-152 (MERC-ANIM-NATIVE): the mercenary now plays the DEFAULT PLAYER AniTable
// frame sequences tick-for-tick (idle 1/2/3/2 x4t, walk 4-9 x2t, battle_walk 10-15 x2t,
// battle 16-18/17 x3t, run 44-49 x2t, attack_sword1 19,21,22 / attack_bong_down
// 27-30 / attack_pensing2 41,42,40, hurt 51/50, die 53/51/50/52 male or
// 24/51/50/52 female).  Frames are the native player frames themselves (recoloured
// per class for the MVP), so poses, foot origins and timing are native by construction.
enum { ST_IDLE = 0, ST_WALK, ST_BATTLE_WALK, ST_BATTLE, ST_RUN, ST_ATTACK, ST_HURT, ST_DIE,
       ST_BAR, ST_BAR2, ST_BUST, ST_COUNT };

const char *kStateStem[ST_COUNT] = {"idle", "walk", "battle_walk", "battle", "run", "attack", "hurt", "die",
                                    "bar", "bar2", "bust"};

// Per-state raw sheet geometry.  The native animation frames are wider than the old
// single-pose cells, so the action sheets use wider cells (4 cols x 2 rows for 8 dirs):
//   idle/walk      768x768   cell 192x384  anchor(96,338)
//   battle_walk/battle/run/hurt  1024x768  cell 256x384  anchor per state (see below)
//   attack/die     1536x768  cell 384x384  anchor(192,305 / 192,265)
// bar/bar2 keep the ORIGINAL 768x768 / 192x384 / (96,362) geometry and files, untouched.
struct SheetGeom { int sw, sh, cw, ch, ax, ay; };
static const SheetGeom kGeom[ST_COUNT] = {
    {768, 768, 192, 384, 96, 338},    // ST_IDLE
    {768, 768, 192, 384, 96, 338},    // ST_WALK
    {1024, 768, 256, 384, 102, 330},  // ST_BATTLE_WALK
    {1024, 768, 256, 384, 102, 330},  // ST_BATTLE
    {1024, 768, 256, 384, 129, 330},  // ST_RUN
    {1536, 768, 384, 384, 192, 305},  // ST_ATTACK
    {1024, 768, 256, 384, 106, 330},  // ST_HURT
    {1536, 768, 384, 384, 192, 265},  // ST_DIE
    {768, 768, 192, 384, 96, 362},    // ST_BAR (old geometry, untouched)
    {768, 768, 192, 384, 96, 362},    // ST_BAR2 (old geometry, untouched)
    {0, 0, 0, 0, 0, 0},               // ST_BUST (special 168x196)
};
const char *kClassStem[5] = {"", "warrior", "mage", "priest", "rogue"};
const char *kClassAscii[5] = {"", "Warrior", "Mage", "Priest", "Rogue"};
// GBK / UTF-8 "战士","法师","祭司","盗贼" (same encodings as GmDevMerc.cpp)
const char *kClsGbk[5] = {"", "\xD5\xBD\xCA\xBF", "\xB7\xA8\xCA\xA6", "\xBC\xC0\xCB\xBE", "\xB5\xC1\xD4\xF4"};
const char *kClsUtf[5] = {"", "\xE6\x88\x98\xE5\xA3\xAB", "\xE6\xB3\x95\xE5\xB8\x88",
                          "\xE7\xA5\xAD\xE5\x8F\xB8", "\xE7\x9B\x97\xE8\xB4\xBC"};

const int kMaxSlots = 6; // most unique native frames in one action (walk / run = 6)
unsigned char *g_sheet[5][ST_COUNT][kMaxSlots];
bool g_tried[5][ST_COUNT][kMaxSlots];
unsigned char *g_bust[5];
bool g_bust_tried[5];
const int kBustW = 168;
const int kBustH = 196;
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

// task-141 (MERC-ART-TEMPLATE): deterministic idle breathing loop (4 frames: idle, idle1(+3 raw px),
// idle2(+6), idle3(+3), 267 ms each = 1068 ms cycle; native 4 tick @ 15fps = 4 poses 1/2/3/2).  All four sheets are derived from the SAME
// fixed idle base by a vertical warp that leaves every row below the knee (y>=287) byte-identical,
// so boots / foot anchor / body axis / shadow stay fixed.  DR_MERC_IDLE_ANIM=0 -> static idle.
bool IdleAnimEnabled()
{
    static int s = -1;
    if (s < 0)
    {
        const char *e = getenv("DR_MERC_IDLE_ANIM");
        s = (e && e[0] == '0') ? 0 : 1;
    }
    return s == 1;
}

// task-141: stable 2-frame bar breathing loop (bar <-> bar2, 534 ms each = 2 native idle ticks).  bar2 is NOT an
// independent drawing: it is the same bar base warped above the hip (rows y>=270, i.e. stool,
// seat, hips, thighs and boots, are byte-identical).  DR_MERC_BAR_ANIM=0 -> static bar frame.
// The old jumpy bar<->bardrink toggle (two independently generated drawings) is gone.
bool BarAnimEnabled()
{
    static int s = -1;
    if (s < 0)
    {
        const char *e = getenv("DR_MERC_BAR_ANIM");
        s = (e && e[0] == '0') ? 0 : 1;
    }
    return s == 1;
}

unsigned char *LoadSheet(int cls, int state, int slot)
{
    if (cls < 1 || cls > 4 || state < 0 || state >= ST_COUNT) return 0;
    if (state == ST_BUST || slot < 0 || slot >= kMaxSlots) return 0;
    if (g_tried[cls][state][slot]) return g_sheet[cls][state][slot];
    g_tried[cls][state][slot] = true;
    const SheetGeom &g = kGeom[state];
    if (g.sw <= 0 || g.sh <= 0) return 0;
    const size_t bytes = (size_t)g.sw * g.sh * 4u;
    char p1[256], p2[256];
    // bar / bar2 keep the original un-suffixed filenames (and geometry); all new native
    // frame sheets are gm_merc_<cls>_<state>_<slot>.rgba.
    if (state == ST_BAR || state == ST_BAR2)
    {
        snprintf(p1, sizeof(p1), "./data/gm_merc_%s_%s.rgba", kClassStem[cls], kStateStem[state]);
        snprintf(p2, sizeof(p2), "./gm_merc_%s_%s.rgba", kClassStem[cls], kStateStem[state]);
    }
    else
    {
        snprintf(p1, sizeof(p1), "./data/gm_merc_%s_%s_%d.rgba", kClassStem[cls], kStateStem[state], slot);
        snprintf(p2, sizeof(p2), "./gm_merc_%s_%s_%d.rgba", kClassStem[cls], kStateStem[state], slot);
    }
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
            g_sheet[cls][state][slot] = buf;
            return buf;
        }
    }
    free(buf);
    return 0;
}

// 2001 key-art portrait card: 168x196 RGBA, independent of the in-world sprite.  Missing file
// falls back to the old idle-d0 bust crop, so deployment without the bust raw still works.
unsigned char *LoadBust(int cls)
{
    if (cls < 1 || cls > 4) return 0;
    if (g_bust_tried[cls]) return g_bust[cls];
    g_bust_tried[cls] = true;
    const size_t bytes = (size_t)kBustW * kBustH * 4u;
    char p1[256], p2[256];
    snprintf(p1, sizeof(p1), "./data/gm_merc_%s_bust.rgba", kClassStem[cls]);
    snprintf(p2, sizeof(p2), "./gm_merc_%s_bust.rgba", kClassStem[cls]);
    const char *paths[2] = {p1, p2};
    unsigned char *buf = (unsigned char *)malloc(bytes);
    if (!buf) return 0;
    for (int i = 0; i < 2; ++i)
    {
        FILE *fp = fopen(paths[i], "rb");
        if (!fp) continue;
        size_t got = fread(buf, 1, bytes, fp);
        fclose(fp);
        if (got == bytes)
        {
            g_bust[cls] = buf;
            return buf;
        }
    }
    free(buf);
    return 0;
}

// ---- Foot-rooted ground-projection shadow (task-150) -----------------------
// User's corrected model (supersedes task-141/task-145 silhouette translation and
// the interim Santa-oval clone): a shadow is the object's projection ON THE GROUND,
// rooted at the boots, laid along a fixed light direction: UP-RIGHT on screen (user's
// red-line annotation of the native guard shadow; the earlier "lower-right" was a
// misread of the same screenshot - screen y DECREASES away from the boots).  It is NOT
// the upright figure translated sideways (V6 +38,+33 / V7 +24,+10 -> a body-height
// black clone beside the character, which the user rejected as "all wrong").
// Geometry in world px: a silhouette pixel at height h above the foot line lands at
//     x = anchorX + (sx - kAnchorX) * scale * kShadowSquashX + h * kShadowLeanX
//     y = anchorY + 1 - h * kShadowLeanY          (screen y DECREASES: up-right)
//     h = (kAnchorY - sy) * scale
// => boots (h ~ 0) stay on the foot line: the NEAR END touches the soles; the head
// (h = 76) lands (+34.2, -31.9) px up-right (~-43 deg, ~47 px), matching the measured
// native guard shadow (boots -> far end ~(+37,-37), ~-45 deg, ~52 px long) - with the
// whole silhouette FLATTENED onto the ground (shadow band ~32 px tall instead of a
// 76 px upright figure).  The shape follows the
// CURRENT drawn frame silhouette in the current direction (idle breathing / bar /
// run / hurt / die frames included), the light direction is fixed (never rotates
// with the 8 directions) and a taller pose only reaches further along the same
// fixed ray.  Pixels are accumulated into a mask first (overlapping source pixels
// must not be darkened twice), then darkened with the native rule
// dst = (dst & 0xF7DE) >> 1 (~50%, hard edge).  Drawn in the early shadow pass
// (shadow==0) so map foreground occludes it exactly like native shadows.
void BlendGroundShadow(const unsigned char *sheet, int d, drt::RGB565View &view,
                       double anchorX, double anchorY, double scale, const SheetGeom &g)
{
    if (!sheet) return;
    if (d < 0 || d > 7) d = 0;
    const int col = d % 4, row = d / 4;
    const int maskX0 = (int)anchorX + kShadowMaskX0;
    const int maskY0 = (int)anchorY + kShadowMaskY0;
    unsigned char mask[kShadowMaskH * kShadowMaskW];
    memset(mask, 0, sizeof(mask));
    const int rowBase = row * g.ch;
    for (int sy = 0; sy < g.ch; ++sy)
    {
        const unsigned char *srow = sheet + ((size_t)(rowBase + sy) * g.sw + col * g.cw) * 4u;
        const double h = (double)(g.ay - sy) * scale;
        const int iy = (int)(anchorY + 1.0 - h * kShadowLeanY) - maskY0;   // up-right: y decreases
        if (iy < 0 || iy >= kShadowMaskH) continue;
        unsigned char *mrow = mask + (size_t)iy * kShadowMaskW;
        for (int sx = 0; sx < g.cw; ++sx)
        {
            if (srow[sx * 4 + 3] == 0) continue;
            const double wx = anchorX
                + ((double)sx - (double)g.ax) * scale * kShadowSquashX
                + h * kShadowLeanX;
            const int ix = (int)wx - maskX0;
            if (ix < 0 || ix >= kShadowMaskW) continue;
            mrow[ix] = 1;
        }
    }
    for (int iy = 0; iy < kShadowMaskH; ++iy)
    {
        const int py = maskY0 + iy;
        if (py < 0 || py >= view.height) continue;
        const unsigned char *mrow = mask + (size_t)iy * kShadowMaskW;
        unsigned short *dstRow = 0;
        for (int ix = 0; ix < kShadowMaskW; ++ix)
        {
            if (!mrow[ix]) continue;
            const int px = maskX0 + ix;
            if (px < 0 || px >= view.width) continue;
            if (!dstRow) dstRow = drt::Row565(view, py);
            dstRow[px] = (unsigned short)((dstRow[px] & 0xF7DEu) >> 1);
        }
    }
}

// Draws one direction cell of a 768x768 sheet with the shared foot anchor.
// 3x3 box-supersampled alpha blending; clip rect restricts output to a panel.
void BlendCell(const unsigned char *sheet, int d, drt::RGB565View &view,
               double anchorX, double anchorY, double scale, int bob,
               int clipX0, int clipY0, int clipX1, int clipY1, const SheetGeom &g)
{
    if (!sheet) return;
    if (d < 0 || d > 7) d = 0;
    const int col = d % 4, row = d / 4;
    const double cellX = anchorX - g.ax * scale;
    const double cellY = anchorY - g.ay * scale - (double)bob;
    int x0 = (int)(cellX); if (x0 < 0) x0 = 0;
    int y0 = (int)(cellY); if (y0 < 0) y0 = 0;
    int x1 = (int)(cellX + g.cw * scale) + 1; if (x1 > view.width) x1 = view.width;
    int y1 = (int)(cellY + g.ch * scale) + 1; if (y1 > view.height) y1 = view.height;
    if (clipX0 > x0) x0 = clipX0;
    if (clipY0 > y0) y0 = clipY0;
    if (clipX1 < x1) x1 = clipX1;
    if (clipY1 < y1) y1 = clipY1;
    if (x0 >= x1 || y0 >= y1) return;
    const double inv = 1.0 / scale;
    const double sub = inv / 3.0;
    const int rowBase = row * g.ch;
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
                if (sy < 0) sy = 0; else if (sy >= g.ch) sy = g.ch - 1;
                const unsigned char *srow = sheet + ((size_t)(rowBase + sy) * g.sw + col * g.cw) * 4u;
                for (int i = -1; i <= 1; ++i)
                {
                    int sx = (int)(uc + i * sub);
                    if (sx < 0) sx = 0; else if (sx >= g.cw) sx = g.cw - 1;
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
    const SheetGeom &g = kGeom[ST_IDLE];
    if (!sheet) return (int)(g.ay - kIdleCellH);
    for (int y = 0; y < g.ch; ++y)
    {
        const unsigned char *row = sheet + (size_t)y * g.sw * 4u; // d0: col 0, row 0
        for (int x = 0; x < g.cw; ++x)
            if (row[x * 4 + 3] > 64) return y;
    }
    return (int)(g.ay - kIdleCellH);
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
    const SheetGeom &g = kGeom[ST_IDLE];
    if (sx1 > g.cw) sx1 = g.cw;
    if (sy1 > g.ch) sy1 = g.ch;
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
    const int rowBase = row * g.ch;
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
                const unsigned char *srow = sheet + ((size_t)(rowBase + sy) * g.sw + col * g.cw) * 4u;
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

// task-145 / task-152: owner stance mode for the mercenary base stance.
// The local player (Hero) is the mercenary's owner (one merc per owner, server enforced).
// The game's own peace/battle/PK state is main_interface.data[IF_BATTLE_PEACE]
// (GetBattlePeace(): 0 peace, 1 battle, 2 PK); char.cpp SettingBasicAction() sets it
// from the peace/battle button and normalises Hero->peacests to 0/1, then
// SettingBasicActionSub() maps it to basicAction / basicWalk:
//   peace  (0)   basicAction = ACTION_NONE,        basicWalk = ACTION_BASIC_WALK
//   battle (1)   basicAction = ACTION_BATTLE_NONE, basicWalk = ACTION_BATTLE_WALK_*
//   PK     (2)   same as battle (peacests == 1)
// Owner stance rule (user, 2026-12-26):
//   * Follow(0) / Hold(1) / Stop(2): base stance MIRRORS the owner's peace/battle/PK.
//   * Attack(3): base stance is ALWAYS battle (battle / battle_walk), even while the
//     owner is in peace mode; it only matches the battle/PK stance, never peace idle.
//   * attack / hurt / die one-shots always override the base stance; when they end the
//     merc returns to the mode-derived base stance above.
// The merc's base stance uses the owner's state (never its own attacked state).
bool OwnerInBattle()
{
    const int mode = GmDevMercOwnerMode();
    const int peacests = (Hero != 0) ? (int)Hero->peacests : 0;
    const int battlePeace = GetBattlePeace();
    return GmDevMercBaseStanceIsBattle(mode, battlePeace, peacests) != 0;
}

// ---- task-152: native player AniTable driven playback ------------------------------
// tick tables: index = tick, value = unique-frame slot of the state sheet.
static const int kIdleTicks[16] = {0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1};
static const int kWalkTicks[12] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
static const int kBattleWalkTicks[12] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
static const int kBattleTicks[12] = {0, 0, 0, 1, 1, 1, 2, 2, 2, 1, 1, 1};
static const int kRunTicks[12] = {0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5};
static const int kHurtTicks[6] = {0, 1, 1, 1, 0, 0};
// class attack sequences: the native player weapon action for the merc's class
// (8 ticks = 533 ms, exactly the native action nCount):
//   warrior  attack_sword1  (action 4)  cFrames 19,19,19,21,22,22,22,22
//   mage/priest attack_bong_down (action 6) cFrames 27,27,28,28,28,29,30,30
//   rogue    attack_pensing2 (action 11) cFrames 41,41,41,41,41,42,40,40
static const int kAttackSword1[8] = {0, 0, 0, 1, 2, 2, 2, 2};
static const int kAttackBongDown[8] = {0, 0, 1, 1, 1, 2, 3, 3};
static const int kAttackPensing2[8] = {0, 0, 0, 0, 0, 1, 2, 2};
// die: male 18 ticks (53x2, 51x3, 50x2, 52x11 held); female 14 ticks (24x4, 51x3, 50x4, 52x3 held)
static const int kDieMale[18] = {0, 0, 1, 1, 1, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3};
static const int kDieFemale[14] = {0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3};

static bool IsOneShotNative(int s)
{
    return s == ST_ATTACK || s == ST_HURT;
}

static int NativeTickCount(int state, int cls)
{
    switch (state)
    {
        case ST_IDLE: return 16;
        case ST_WALK: return 12;
        case ST_BATTLE_WALK: return 12;
        case ST_BATTLE: return 12;
        case ST_RUN: return 12;
        case ST_HURT: return 6;
        case ST_ATTACK: return 8;
        case ST_DIE: return (cls == 3 || cls == 4) ? 14 : 18;
        default: return 12;
    }
}

static const int *NativeTickTable(int state, int cls, int *len)
{
    switch (state)
    {
        case ST_IDLE: *len = 16; return kIdleTicks;
        case ST_WALK: *len = 12; return kWalkTicks;
        case ST_BATTLE_WALK: *len = 12; return kBattleWalkTicks;
        case ST_BATTLE: *len = 12; return kBattleTicks;
        case ST_RUN: *len = 12; return kRunTicks;
        case ST_HURT: *len = 6; return kHurtTicks;
        case ST_ATTACK:
            *len = 8;
            if (cls == 1) return kAttackSword1;
            if (cls == 4) return kAttackPensing2;
            return kAttackBongDown;
        case ST_DIE:
            if (cls == 3 || cls == 4) { *len = 14; return kDieFemale; }
            *len = 18; return kDieMale;
        default: *len = 16; return kIdleTicks;
    }
}

static int BaseStance()
{
    return OwnerInBattle() ? ST_BATTLE : ST_IDLE;
}

// Map the mercenary's wire action (ANIMATION_TYPE_MON1: 0 none, 1 battle_walk,
// 2 attacked, 3 die, 4 battle_attack, 5 magic, 6 standup, 7 casting, 8-10 attack2/3/just)
// onto the native player action timeline.  Player action codes are accepted too
// (ACTION_RUN=12 and ACTION_ATTACKED=13 never collide with the MON1 enum).
// Note: action 2 is BOTH MON1_ATTACKED and ACTION_BATTLE_WALK_OWNHAND; for MON1
// entities (all mercenaries are NPC/MON1 on the wire) it is a hurt flinch.
// The pure rule lives in GmDevMercVisual.h (GmDevMercNativeStateForAction /
// GmDevMercRunFlag) so it can be unit-tested offline (scripts/test_anim_rule.cpp).
static_assert(ST_IDLE == GMERC_ST_IDLE && ST_WALK == GMERC_ST_WALK && ST_BATTLE_WALK == GMERC_ST_BATTLE_WALK &&
              ST_BATTLE == GMERC_ST_BATTLE && ST_RUN == GMERC_ST_RUN && ST_ATTACK == GMERC_ST_ATTACK &&
              ST_HURT == GMERC_ST_HURT && ST_DIE == GMERC_ST_DIE,
              "GmDevMercNativeState must match the ST_* order");

static int DesiredNativeState(CCharacter *ch)
{
    const int action = (int)ch->nCurrentAction;
    const int mon1 = (ch->animationType == ANIMATION_TYPE_MON1) ? 1 : 0;
    const int ownerBattle = OwnerInBattle() ? 1 : 0;
    int running = 0;
    // Run trigger (task-152 follow-up): MON1 walk never carries ACTION_RUN; mirror the
    // owner's real movement cadence (run frames 44-49) instead of always playing walk.
    if (action == ACTION_RUN || action == ACTION_BASIC_WALK || action == 2 || action == ACTION_BATTLE_WALK_TWOHAND)
        running = GmDevMercRunFlag(action, (Hero != 0) ? (int)Hero->nCurrentAction : 0, (int)ch->pathcount);
    return GmDevMercNativeStateForAction(action, mon1, ownerBattle, running);
}

// Per-entity native clock: tick = elapsed * 15 / 1000 (66.67 ms/tick, the AniTable
// rate nCount/15.0 printed in char.cpp:2759).
// task-160 (MERC-ANIM-WARRIOR-FIX): the clock is reset ONLY by a state change.
// It must NOT be reset when the engine's nCurrentFrame returns to 0: for a MON1
// mercenary that counter loops on the mercenary's OWN 081/084/085/083AniTable counts
// (e.g. 081 action0 nCount=16 -> wraps every 16 engine frames, and also increments on
// skipped frames, CharProcFrameCount runs on the SKIP path too).  Resetting t0 on
// "cf == 0" restarted the native timeline at an arbitrary phase every wrap, so the
// 12-tick battle loop / 16-tick idle / 12-tick walk never got past their first ticks
// -> the user-visible "战斗姿态闲置是静态的 / 战士缺动画".  Loops now advance purely by
// the wall clock (idle 1067ms, battle 800ms, walk/run 800ms); attack/hurt finish
// their native 8/6 ticks even if the mercenary table's shorter action count has
// already returned to the base action; die holds its last frame.  A new one-shot
// after the previous one finished is a state change (base -> attack/hurt) and
// therefore restarts the clock.
struct MercAnimMemo { CCharacter *ch; int state; DWORD t0; };
static MercAnimMemo g_memo[16];

int MercPose(CCharacter *ch, int *slot)
{
    *slot = 0;
    const int cls = ClassFromChar(ch);
    const int want = DesiredNativeState(ch);
    const DWORD now = GetTickCount();
    const int cf = (int)ch->nCurrentFrame;
    MercAnimMemo *m = 0;
    for (int i = 0; i < 16; ++i) if (g_memo[i].ch == ch) { m = &g_memo[i]; break; }
    if (!m)
    {
        for (int i = 0; i < 16; ++i) if (g_memo[i].ch == 0) { m = &g_memo[i]; break; }
        if (!m) m = &g_memo[0];
        m->ch = ch; m->state = want; m->t0 = now;
    }
    if (m->state != want)
    {
        bool keep = false;
        if (IsOneShotNative(m->state))
        {
            const DWORD elapsed = now - m->t0;
            const int len = NativeTickCount(m->state, cls);
            if (elapsed < (DWORD)(len * 67)) keep = true; // let the full native one-shot play
        }
        if (!keep) { m->state = want; m->t0 = now; }
    }
    // task-160: deliberately NO nCurrentFrame==0 reset here (see comment above).

    const DWORD elapsed = now - m->t0;
    int tick = (int)(elapsed * 15u / 1000u);
    int state = m->state;
    const int len = NativeTickCount(state, cls);
    if (state == ST_DIE)
    {
        if (tick >= len) tick = len - 1; // hold the lying frame
    }
    else if (IsOneShotNative(state))
    {
        if (tick >= len)
        {
            state = BaseStance();
            m->state = state; m->t0 = now; tick = 0;
        }
    }
    if (tick < 0) tick = 0;
    int tlen = 0;
    const int *tab = NativeTickTable(state, cls, &tlen);
    if (tlen > 0) tick %= tlen;
    *slot = tab[tick];
    // ---- task-160 diagnostic (env DR_MERC_ANIM_DIAG=1; removed/shipped-off in final) ----
    {
        static int s_diag = -1;
        if (s_diag < 0) { const char *e = getenv("DR_MERC_ANIM_DIAG"); s_diag = (e && e[0] == '1') ? 1 : 0; }
        if (s_diag)
        {
            static FILE *fp = 0;
            if (!fp) fp = fopen("./merc-anim-diag.log", "a");
            if (fp)
            {
                static int lastKey = -1, call = 0;
                const int mode = GmDevMercOwnerMode();
                const int bp = GetBattlePeace();
                const int pa = (Hero != 0) ? (int)Hero->peacests : 0;
                const int ha = (Hero != 0) ? (int)Hero->nCurrentAction : 0;
                const int key = state * 100000 + tick * 1000 + (*slot) * 100 + cf * 10;
                ++call;
                if (key != lastKey || (call % 40) == 0)
                {
                    lastKey = key;
                    fprintf(fp, "t=%lu ch=%p cls=%d act=%d atype=%d cf=%d want=%d state=%d tick=%d slot=%d elapsed=%d mode=%d bp=%d peace=%d heroAct=%d path=%d\n",
                        (unsigned long)now, (void *)ch, cls, (int)ch->nCurrentAction, (int)ch->animationType,
                        cf, want, state, tick, *slot, (int)elapsed, mode, bp, pa, ha, (int)ch->pathcount);
                    fflush(fp);
                }
            }
        }
    }
    return state;
}

} // namespace

bool GmDevMercVisual_IsMercenary(CCharacter *ch)
{
    return ClassFromChar(ch) != 0 && !GmDevMercIsBarNpc(ch);
}

const char *GmDevMercVisual_ClassStem(int cls)
{
    return (cls >= 1 && cls <= 4) ? kClassStem[cls] : "";
}

void GmDevMercVisual_Reload()
{
    for (int c = 1; c <= 4; ++c)
    {
        for (int s = 0; s < ST_COUNT; ++s)
        {
            for (int k = 0; k < kMaxSlots; ++k)
            {
                if (g_sheet[c][s][k]) { free(g_sheet[c][s][k]); g_sheet[c][s][k] = 0; }
                g_tried[c][s][k] = false;
            }
        }
        if (g_bust[c]) { free(g_bust[c]); g_bust[c] = 0; }
        g_bust_tried[c] = false;
    }
    for (int i = 0; i < 16; ++i)
    {
        g_memo[i].ch = 0; g_memo[i].state = 0; g_memo[i].t0 = 0;
    }
    g_envState = -1;
}

bool GmDevMercVisual_ShouldOverride(CCharacter *ch)
{
    if (!EnvEnabled()) return false;
    int cls = ClassFromChar(ch);
    if (!cls) return false;
    // Only override when the new native idle sheet is actually present: a missing
    // deployment silently falls back to the legacy sprite.
    return LoadSheet(cls, ST_IDLE, 0) != 0;
}

void GmDevMercVisual_DrawNpc(CCharacter *ch, int x, int y, int shadow)
{
    if (!EnvEnabled()) return;
    int cls = ClassFromChar(ch);
    if (!cls) return;
    if (!LoadSheet(cls, ST_IDLE, 0)) return;
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;

    int dir = (int)ch->direction;
    if (dir < 0 || dir > 7) dir = 0;
    // Ground line matches the legacy NPC draw: h_DisplayNPC passes x = ch->x-Mapx,
    // y = ch->y-Mapy and subtracts ch->height before drawing the body.
    int centerX = x;
    int footY = y - ch->height + 1;

    int state = ST_IDLE;
    int slot = 0;
    const bool isBar = GmDevMercIsBarNpc(ch) != 0;
    if (isBar)
    {
        // task-141/152: bar stays EXACTLY as before (old sheets, old geometry 96/362,
        // stable 2-frame loop on one fixed seated base; DR_MERC_BAR_ANIM=0 -> static).
        state = ST_BAR;
        if (BarAnimEnabled() && LoadSheet(cls, ST_BAR2, 0))
        {
            const DWORD now = GetTickCount();
            if (((now / 534) & 1) != 0) state = ST_BAR2;
        }
    }
    else
    {
        // task-152: native player AniTable frame/tick timeline (idle 1/2/3/2, walk 4-9,
        // battle_walk 10-15, battle 16-18/17, run 44-49, full class attack, hurt, die).
        state = MercPose(ch, &slot);
    }

    // task-150: the shadow is the CURRENT drawn frame's silhouette projected ONTO THE GROUND
    // from the foot contact point along a fixed UP-RIGHT light direction (idle breathing /
    // bar 2nd frame / run / hurt / die included; never a base sheet).  No upright silhouette
    // translation: see BlendGroundShadow() above.  task-152: the shadow uses the CURRENT
    // native state cell/slot and its per-state anchor (wide action sheets keep their own feet).
    if (shadow == 0)
    {
        // Early shadow pass: foot-rooted ground projection of the current cell's silhouette
        // (hard 50% darkening, native 565 halving); map foreground occludes it.
        const SheetGeom *g = &kGeom[state];
        unsigned char *sh = LoadSheet(cls, state, slot);
        if (!sh) { sh = LoadSheet(cls, ST_IDLE, 0); g = &kGeom[ST_IDLE]; }
        if (!sh) return;
        BlendGroundShadow(sh, dir, view, (double)centerX, (double)footY, kWorldScale, *g);
        return;
    }
    const SheetGeom *g = &kGeom[state];
    unsigned char *sheet = LoadSheet(cls, state, slot);
    if (!sheet) { sheet = LoadSheet(cls, ST_IDLE, 0); g = &kGeom[ST_IDLE]; }
    if (!sheet) return;
    BlendCell(sheet, dir, view, (double)centerX, (double)footY, kWorldScale, 0,
              0, 0, view.width, view.height, *g);
}

bool GmDevMercVisual_DrawPortrait(int cls, int lx, int ly, int lw, int lh, int style)
{
    if (cls < 1 || cls > 4) return false;
    unsigned char *sheet = LoadSheet(cls, ST_IDLE, 0);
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

    // task-141: class-window (168x196) portrait = baked 2001 pretty-realism bust card
    // (gm_merc_<cls>_bust.rgba): head-and-shoulders from the 2001 key-art idle sheet,
    // class-tinted backdrop + gold border, 1:1 exact blit.  Deliberately independent
    // of the in-world sprite (user point 4).  Fallback below = old idle-d0 crop.
    if (style == 1)
    {
        unsigned char *bust = LoadBust(cls);
        if (bust)
        {
            const int dw = x1 - x0, dh = y1 - y0;
            for (int py = 0; py < dh; ++py)
            {
                unsigned short *row = drt::Row565(view, y0 + py);
                int sy = (int)((long)py * kBustH / dh);
                if (sy < 0) sy = 0; if (sy >= kBustH) sy = kBustH - 1;
                for (int px = 0; px < dw; ++px)
                {
                    int sx = (int)((long)px * kBustW / dw);
                    if (sx < 0) sx = 0; if (sx >= kBustW) sx = kBustW - 1;
                    const unsigned char *p = bust + ((size_t)sy * kBustW + sx) * 4u;
                    row[x0 + px] = (unsigned short)(((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3));
                }
            }
            return true;
        }
    }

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
        const SheetGeom &ig = kGeom[ST_IDLE];
        int sx0 = ig.ax - 60, sx1 = ig.ax + 60;
        int sy0 = top - 8; if (sy0 < 0) sy0 = 0;
        int sy1 = sy0 + 120; if (sy1 > ig.ch) sy1 = ig.ch;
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
    // native origin (geom.ay) sits above the lowest boot; for the small full-body card
    // anchor the boot line (old 362 row) to the card bottom so nothing is clipped.
    anchorY += (362.0 - (double)kGeom[ST_IDLE].ay) * s;
    BlendCell(sheet, 0, view, anchorX, anchorY, s, 0, x0 + bw, y0 + bw, x1 - bw, y1 - bw, kGeom[ST_IDLE]);
    return true;
}
