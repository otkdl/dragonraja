#include "stdafx.h"
#ifdef GM_DEV_BUILD
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "GmDevVisual.h"
#include "GmDevConfig.h"
#include "GmDevSelf.h"
#include "Char.h"
#include "Hong_Sprite.h"
#include "dragon.h"
#include "Hangul.h"
#include "RGB565Target.h"

// Custom visual layer for GM_DEV_BUILD (task-55/57 + task-59 battle/candy cane).
//  * gold [GM] prefix before native name line; never changes ch->name;
//  * battle stance (BATTLE_NONE actions) and candy-cane attack sequence
//    (ATTACK_*/THROW/MAGIC_*: windup->strike->recover) from 8-dir sheets;
//  * Seedance Santa full body, 8 directions x [walkA, idle, walkB, idle]
//    gait cycle (walkB is loaded automatically when gm_santa_v2_walkB.rgba
//    exists; without it walkA is used for both stride halves);
//  * SANTA-V2 (fix/santa-v2): battle/attack1/attack2 are rebuilt for ALL 8
//    directions on the per-direction idle cartoon body: the body gets a
//    stance transform (lean at the ankles / crouch, boots untouched), and the
//    candy cane is drawn in the palette, gripped exactly at the weapon glove
//    (the glove is composited on top of the shaft). battle = cane raised ready
//    beside the hat; attack1 = windup, cane high above the hat + lean back;
//    attack2 = strike, low sweep in front + lean/crouch. While raised the cane
//    passes behind the hat/face so it can never cover the face. See
//    D:\DragonRajaGM\tools\character-template\generate_template.py (skill:
//    character-template-generation).
//  * STANCE ANCHOR (fix/santa-v2): the ground anchor is the per-direction
//    idle FOOT centre (midpoint of both boots in the bottom 14% band), not
//    the body-bbox centre. Every state (idle/walk/walkB/battle/attack1/
//    attack2) is rendered with drawH = 65*bboxH/idleBBoxH[dir] and
//    anchorFrac = (idleFootCx - bboxLeft)/bboxW, so the boots stay at the
//    same screen x/y on turn and on peace<->battle/attack switches (measured
//    drift <=1px horizontal, 0px static / 1px gait bob vertical; the old
//    bbox-centre rule drifted 5.74px horizontally across directions).
//  * stable per-direction anchor from native idle reference frame and fixed
//    body height, so native per-frame ox/oy/yl variation cannot move/scale it;
//  * own soft oval ground shadow (native base shadow is suppressed for the
//    custom-drawn actor so there is no double shadow and no floating).
static const int kSheetW = 768;
static const int kSheetH = 768;
static const int kCellW = 192;
static const int kCellH = 384;
static const int kSantaHeight = 65; // fixed logical px, independent of anim frame
static const int kBoundsV1[2][4][4] = {
	{{21,41,175,361},{21,44,168,354},{26,41,167,361},{24,41,167,361}},
	{{10,40,185,354},{13,43,176,355},{15,41,176,354},{16,41,178,354}}
};
static unsigned char *g_IdleRGBA = 0;
static unsigned char *g_WalkARGBA = 0;
static unsigned char *g_WalkBRGBA = 0;
static unsigned char *g_BattleRGBA = 0;
static unsigned char *g_Attack1RGBA = 0;
static unsigned char *g_Attack2RGBA = 0;
static unsigned char *g_Attack3RGBA = 0;
static int g_BoundsIdle[8][4];
static int g_BoundsWalkA[8][4];
static int g_BoundsWalkB[8][4];
static int g_BoundsBattle[8][4];
static int g_BoundsAttack1[8][4];
static int g_BoundsAttack2[8][4];
static int g_BoundsAttack3[8][4];
// Ground anchor per direction: x centre of the two boots in the idle cell's
// bottom band (continuous cell px, pixel i spans [i,i+1]); computed from the
// idle sheet at load so it matches tools/character-template/verify_template.py.
static double g_IdleFootCx[8];
static int g_IdleBBoxH[8];
static bool g_HasWalkB = false;
static bool g_HasBattle = false;
static bool g_HasAttack1 = false;
static bool g_HasAttack2 = false;
static bool g_HasAttack3 = false;
static bool g_SantaTried = false;
static bool g_UseV2 = false;
static int g_VisualChoice = -1; // -1=gm_visual default; 0=native; 1=custom

void GmDevVisual_Reload()
{
	if( g_IdleRGBA ) { free(g_IdleRGBA); g_IdleRGBA = 0; }
	if( g_WalkARGBA ) { free(g_WalkARGBA); g_WalkARGBA = 0; }
	if( g_WalkBRGBA ) { free(g_WalkBRGBA); g_WalkBRGBA = 0; }
	if( g_BattleRGBA ) { free(g_BattleRGBA); g_BattleRGBA = 0; }
	if( g_Attack1RGBA ) { free(g_Attack1RGBA); g_Attack1RGBA = 0; }
	if( g_Attack2RGBA ) { free(g_Attack2RGBA); g_Attack2RGBA = 0; }
	if( g_Attack3RGBA ) { free(g_Attack3RGBA); g_Attack3RGBA = 0; }
	g_SantaTried = false;
	g_UseV2 = false;
	g_HasWalkB = false;
	g_HasBattle = false; g_HasAttack1 = false; g_HasAttack2 = false; g_HasAttack3 = false;
}

bool GmDevVisual_GetCustomEnabled()
{
	if (g_VisualChoice < 0) g_VisualChoice = GmDevGetConfig().gmVisual ? 1 : 0;
	return g_VisualChoice != 0;
}

void GmDevVisual_SetCustomEnabled(bool on)
{
	g_VisualChoice = on ? 1 : 0;
}

bool GmDevVisual_SelfOn()
{
	return GmDevVisual_GetCustomEnabled() && GmDevSelfGet().gmMode == 1;
}

static unsigned char *LoadRawFile(const char *const *paths, int npaths)
{
	const size_t bytes = (size_t)kSheetW * kSheetH * 4u;
	unsigned char *buf = (unsigned char*)malloc(bytes);
	if( !buf ) return 0;
	for( int i = 0; i < npaths; ++i )
	{
		FILE *fp = fopen(paths[i], "rb");
		if( !fp ) continue;
		fseek(fp, 0, SEEK_END);
		long total = ftell(fp);
		fseek(fp, 0, SEEK_SET);
		// Accept both raw 768x768 RGBA and the earlier 512-byte-header SGI-like wrapper.
		if( total == (long)(bytes + 512) )
			fseek(fp, 512, SEEK_SET);
		size_t got = fread(buf, 1, bytes, fp);
		fclose(fp);
		if( got == bytes ) return buf;
	}
	free(buf);
	return 0;
}

static bool ComputeBounds(const unsigned char *sheet, int bounds[8][4])
{
	if( !sheet ) return false;
	for( int d = 0; d < 8; ++d )
	{
		int cx = (d % 4) * kCellW, cy = (d / 4) * kCellH;
		int minx = kCellW, miny = kCellH, maxx = -1, maxy = -1;
		for( int y = 0; y < kCellH; ++y )
		{
			const unsigned char *p = sheet + ((size_t)(cy + y) * kSheetW + cx) * 4u;
			for( int x = 0; x < kCellW; ++x, p += 4 )
			{
				if( p[3] > 8 )
				{
					if( x < minx ) minx = x;
					if( x > maxx ) maxx = x;
					if( y < miny ) miny = y;
					if( y > maxy ) maxy = y;
				}
			}
		}
		if( maxx < 0 ) return false;
		bounds[d][0] = minx; bounds[d][1] = miny; bounds[d][2] = maxx + 1; bounds[d][3] = maxy + 1;
	}
	return true;
}

// SANTA-V2 ground anchor: midpoint of the two boot extents in the bottom 14%
// of the idle body bbox (min 8 rows, alpha>64). Deterministic and identical to
// foot_center() in tools/character-template/{generate,verify}_template.py.
static bool ComputeIdleAnchors()
{
	if( !g_IdleRGBA ) return false;
	for( int d = 0; d < 8; ++d )
	{
		const int *b = g_BoundsIdle[d];
		const int bh = b[3] - b[1];
		g_IdleBBoxH[d] = bh;
		int band = bh * 14 / 100;
		if( band < 8 ) band = 8;
		const int cx = (d % 4) * kCellW, cy = (d / 4) * kCellH;
		int minx = kCellW, maxx = -1;
		for( int y = b[3] - band; y < b[3]; ++y )
		{
			const unsigned char *p = g_IdleRGBA + ((size_t)(cy + y) * kSheetW + cx) * 4u;
			for( int x = b[0]; x < b[2]; ++x, p += 4 )
			{
				if( p[3] > 64 ) { if( x < minx ) minx = x; if( x > maxx ) maxx = x; }
			}
		}
		g_IdleFootCx[d] = (maxx >= 0) ? 0.5 * (double)(minx + maxx + 1) : 0.5 * (double)(b[0] + b[2]);
	}
	return true;
}

static bool LoadOptionalSheet(const char *suffix, unsigned char **sheet, int bounds[8][4])
{
	char p1[128], p2[128];
	snprintf(p1, sizeof(p1), "./data/gm_santa_v2_%s.rgba", suffix);
	snprintf(p2, sizeof(p2), "./gm_santa_v2_%s.rgba", suffix);
	const char *paths[] = { p1, p2 };
	*sheet = LoadRawFile(paths, 2);
	if( !*sheet ) return false;
	if( !ComputeBounds(*sheet, bounds) ) { free(*sheet); *sheet = 0; return false; }
	return true;
}

static bool GmDevVisual_Load()
{
	if( g_SantaTried ) return g_IdleRGBA != 0;
	g_SantaTried = true;
	const char *idlePaths[] = { "./data/gm_santa_v2_idle.rgba", "./gm_santa_v2_idle.rgba", "./data/gm_santa_v2_idle.rgba.bak" };
	const char *walkAPaths[] = { "./data/gm_santa_v2_walk.rgba", "./gm_santa_v2_walk.rgba", "./data/gm_santa_v2_walk.rgba.bak" };
	const char *walkBPaths[] = { "./data/gm_santa_v2_walkB.rgba", "./gm_santa_v2_walkB.rgba", "./data/gm_santa_v2_walkB.rgba.bak" };
	g_IdleRGBA = LoadRawFile(idlePaths, 3);
	g_WalkARGBA = LoadRawFile(walkAPaths, 3);
	if( g_IdleRGBA && g_WalkARGBA && ComputeBounds(g_IdleRGBA, g_BoundsIdle) && ComputeBounds(g_WalkARGBA, g_BoundsWalkA) && ComputeIdleAnchors() )
	{
		g_UseV2 = true;
		g_WalkBRGBA = LoadRawFile(walkBPaths, 3);
		g_HasWalkB = g_WalkBRGBA && ComputeBounds(g_WalkBRGBA, g_BoundsWalkB);
		if( !g_HasWalkB && g_WalkBRGBA ) { free(g_WalkBRGBA); g_WalkBRGBA = 0; }
		// Optional battle/attack sheets (task-59); missing items fall back safely.
		g_HasBattle = LoadOptionalSheet("battle", &g_BattleRGBA, g_BoundsBattle);
		g_HasAttack1 = LoadOptionalSheet("attack1", &g_Attack1RGBA, g_BoundsAttack1);
		g_HasAttack2 = LoadOptionalSheet("attack2", &g_Attack2RGBA, g_BoundsAttack2);
		g_HasAttack3 = LoadOptionalSheet("attack3", &g_Attack3RGBA, g_BoundsAttack3);
		return true;
	}
	if( g_IdleRGBA ) { free(g_IdleRGBA); g_IdleRGBA = 0; }
	if( g_WalkARGBA ) { free(g_WalkARGBA); g_WalkARGBA = 0; }
	if( g_WalkBRGBA ) { free(g_WalkBRGBA); g_WalkBRGBA = 0; }
	g_UseV2 = false;
	g_HasWalkB = false;
	g_HasBattle = false; g_HasAttack1 = false; g_HasAttack2 = false; g_HasAttack3 = false;
	const char *v1Paths[] = { "./data/gm_santa_v1.rgba", "./gm_santa_v1.rgba" };
	g_IdleRGBA = LoadRawFile(v1Paths, 2);
	return g_IdleRGBA != 0;
}

// Custom display is enabled per GM_DEV_BUILD client by F9 toggle (or gm_visual
// config default). Self: GM ON only. Other actors: native counselor bit (observer
// view in GM_DEV_BUILD clients). Native [official] label is NOT suppressed.
bool GmDevVisual_ActiveFor(CCharacter *ch)
{
	if( ch == 0 || !GmDevVisual_GetCustomEnabled() ) return false;
	if( ch == Hero ) return GmDevSelfGet().gmMode == 1;
	return ch->name_status.counselor != 0;
}

// The gold [GM] badge is independent of the Santa/native appearance toggle:
// it must remain visible in native (原版) appearance too, alongside [龙族官方].
static bool GmDevVisual_GmBadgeFor(CCharacter *ch)
{
	if( !ch ) return false;
	if( ch == Hero ) return GmDevSelfGet().gmMode == 1;
	return ch->name_status.counselor != 0;
}

int GmDevVisual_NamePrefixWidth(CCharacter *ch)
{
	return GmDevVisual_GmBadgeFor(ch) ? 28 : 0;
}

void GmDevVisual_DrawNamePrefix(int x, int y, CCharacter *ch)
{
	if( !GmDevVisual_GmBadgeFor(ch) ) return;
	::HprintBold(x, y, RGB(255, 206, 84), 0, "[GM]");
}

bool GmDevVisual_SuppressNativeCounselorTag(CCharacter *ch)
{
	(void)ch;
	return false; // coexist: native official tag remains visible
}

bool GmDevVisual_ShouldOverride(CCharacter *ch)
{
	return GmDevVisual_ActiveFor(ch) && GmDevVisual_Load();
}

static void DrawScaledRGBA(const unsigned char *sheet, const int *b, int col, int row,
	drt::RGB565View &view, int baseCenterX, int baseFootY, int targetH, int footBob, double anchorFrac)
{
	const int bw = b[2] - b[0], bh = b[3] - b[1];
	if( bw <= 0 || bh <= 0 || !sheet ) return;
	if( targetH < 40 ) targetH = 40;
	if( targetH > 110 ) targetH = 110;
	int targetW = (int)((bw * (double)targetH) / (double)bh + 0.5);
	int dstX = baseCenterX - (int)(anchorFrac * targetW + 0.5);
	int dstY = baseFootY - targetH + 1 - footBob;
	if( dstX >= view.width || dstY >= view.height || dstX + targetW <= 0 || dstY + targetH <= 0 ) return;
	for( int yy = 0; yy < targetH; ++yy )
	{
		int dy = dstY + yy;
		if( dy < 0 || dy >= view.height ) continue;
		unsigned short *outRow = drt::Row565(view, dy);
		double sy = b[1] + (yy + 0.5) * (double)bh / (double)targetH - 0.5;
		int y0 = (int)sy; double fy = sy - y0;
		if( y0 < 0 ) { y0 = 0; fy = 0; }
		int y1 = y0 + 1; if( y1 >= kSheetH ) y1 = kSheetH - 1;
		for( int xx = 0; xx < targetW; ++xx )
		{
			int dx = dstX + xx;
			if( dx < 0 || dx >= view.width ) continue;
			double sx = b[0] + (xx + 0.5) * (double)bw / (double)targetW - 0.5;
			int x0 = (int)sx; double fx = sx - x0;
			if( x0 < 0 ) { x0 = 0; fx = 0; }
			int x1 = x0 + 1; if( x1 >= kSheetW ) x1 = kSheetW - 1;
			const int sx0 = col * kCellW + x0, sx1 = col * kCellW + x1;
			const int sy0 = row * kCellH + y0, sy1 = row * kCellH + y1;
			const unsigned char *p00 = sheet + ((size_t)sx0 + (size_t)sy0 * kSheetW) * 4u;
			const unsigned char *p10 = sheet + ((size_t)sx1 + (size_t)sy0 * kSheetW) * 4u;
			const unsigned char *p01 = sheet + ((size_t)sx0 + (size_t)sy1 * kSheetW) * 4u;
			const unsigned char *p11 = sheet + ((size_t)sx1 + (size_t)sy1 * kSheetW) * 4u;
			double w00 = (1 - fx) * (1 - fy), w10 = fx * (1 - fy), w01 = (1 - fx) * fy, w11 = fx * fy;
			int a  = (int)(p00[3] * w00 + p10[3] * w10 + p01[3] * w01 + p11[3] * w11 + 0.5);
			if( a <= 0 ) continue;
			if( a > 255 ) a = 255;
			int r  = (int)(p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11 + 0.5);
			int g  = (int)(p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11 + 0.5);
			int bl = (int)(p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11 + 0.5);
			unsigned short dst = outRow[dx];
			int dr = ((dst >> 11) & 31) * 255 / 31;
			int dg = ((dst >> 5) & 63) * 255 / 63;
			int db = (dst & 31) * 255 / 31;
			int orr = (r * a + dr * (255 - a)) / 255;
			int og  = (g * a + dg * (255 - a)) / 255;
			int ob  = (bl * a + db * (255 - a)) / 255;
			outRow[dx] = (unsigned short)(((orr >> 3) << 11) | ((og >> 2) << 5) | (ob >> 3));
		}
	}
}

// Soft dark oval on the ground under Santa's boots. Drawn before the body;
// native base-shape shadow is suppressed for custom-drawn actors to avoid a
// second (smaller, misaligned) shadow and make contact with the ground clear.
static void DrawGroundShadow(drt::RGB565View &view, int centerX, int footY, int targetW)
{
	int rx = targetW * 3 / 5;
	if( rx < 11 ) rx = 11;
	if( rx > 24 ) rx = 24;
	int ry = 5;
	int cy = footY - 3;
	for( int dy = -ry; dy <= ry; ++dy )
	{
		int y = cy + dy;
		if( y < 0 || y >= view.height ) continue;
		unsigned short *row = drt::Row565(view, y);
		double v = (double)dy / (double)ry;
		for( int dx = -rx; dx <= rx; ++dx )
		{
			int x = centerX + dx;
			if( x < 0 || x >= view.width ) continue;
			double u = (double)dx / (double)rx;
			double q = u * u + v * v;
			if( q >= 1.0 ) continue;
			// alpha 84 at centre fading to 0 at rim; darken/blend a warm black.
			int a = (int)(84.0 * (1.0 - q) + 0.5);
			if( a <= 0 ) continue;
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

// Stable per-direction reference anchor: take the first non-empty native idle
// frame for this sprno/direction. Unlike ch->sp (which follows the current
// animation frame and changes ox/oy/yl every few frames), this reference does
// not vary while walking, so the custom sprite neither rescales nor bobs.
static const Spr *StableBaseRef(CCharacter *ch, int d)
{
	if( !ch || ch->sprno < 0 || ch->sprno >= MAX_CHARACTER_SPRITE_ ) return ch ? ch->sp : 0;
	for( int j = 0; j < 8; ++j )
	{
		const Spr *s = &CharSpr[ch->sprno].sp[d][j];
		if( s->xl > 0 && s->yl > 0 ) return s;
	}
	return ch->sp;
}

void GmDevVisual_DrawSanta(CCharacter *ch, int x, int y, int dir, int sprc)
{
	(void)sprc;
	if( !GmDevVisual_ShouldOverride(ch) ) return;
	drt::RGB565View view;
	if( !DRT_GetView(&view) || !view.valid() ) return;
	if( !ch->sp || ch->sp->xl <= 0 || ch->sp->yl <= 0 ) return;
	int d = ch->direction;
	if( d < 0 || d > 7 ) d = 0;

	int action = (int)ch->nCurrentAction;
	int walking = 0;
	switch( action )
	{
		case ACTION_BASIC_WALK:
		case ACTION_BATTLE_WALK_OWNHAND:
		case ACTION_RUN:
		case ACTION_BATTLE_WALK_TWOHAND:
			walking = 1; break;
		default: walking = 0; break;
	}
	// Battle stance actions -> battle sheet.
	const bool battleIdle = (action == ACTION_BATTLE_NONE || action == ACTION_BATTLE_NONE_TWOHAND);
	// All attack/ranged/magic actions -> shared candy-cane windup/strike/recover.
	bool attacking = false;
	switch( action )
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
			attacking = true; break;
		default: attacking = false; break;
	}

	// Stable baseline/centre from the native idle reference frame for this dir.
	const Spr *ref = StableBaseRef(ch, d);
	if( !ref ) return;
	int baseFootY = y - ref->oy + ref->yl;
	int baseCenterX = x - ref->ox + ref->xl / 2;

	// Fixed body height: no per-frame rescale with native walk frame yl.
	int targetH = kSantaHeight;

	// Gait sequence [walkA, idle, walkB, idle] driven by nCurrentFrame / nCount.
	// Without walkB yet: [walkA, idle, walkA, idle] (still removes the static
	// sliding look by inserting a feet-together recovery pose each half-cycle).
	int pose = 0; // 0=idle, 1=walkA, 2=walkB, 3=battle, 4=attack1, 5=attack2, 6=attack3
	int footBob = 0;
	if( walking )
	{
		int a = action;
		int cnt = 12;
		if( a >= 0 && a < MAX_ANIMATION )
		{
			int n = ch->AnimationTable[a].nCount;
			if( n >= 4 ) cnt = n;
		}
		int cf = ch->nCurrentFrame;
		if( cf < 0 ) cf = 0;
		if( cf >= cnt ) cf = cnt - 1;
		int phase = (cf * 4) / cnt;
		if( phase < 0 ) phase = 0;
		if( phase > 3 ) phase = 3;
		if( phase == 0 ) pose = 1;
		else if( phase == 2 ) pose = g_HasWalkB ? 2 : 1;
		else pose = 0;
		// 1px lift on stride poses only (feet stay planted on recovery poses).
		footBob = (pose == 1 || pose == 2) ? 1 : 0;
	}
	else if( attacking && (g_HasAttack1 || g_HasAttack2 || g_HasAttack3) )
	{
		// Windup -> strike -> recover over the action's frame count.
		// Real trace (task-59): ACTION_THROW=18 has nCount=8 in the table but
		// only cf=0..2 are actually rendered before returning to battle stance.
		// A cf*3/cnt mapping therefore stayed on attack1 (raised cane) for all
		// visible frames. Keep windup to the first frame only, let attack2
		// (downward strike) own the rest, and use optional attack3/battle only
		// on the last frame.
		int cnt = 8;
		if( action >= 0 && action < MAX_ANIMATION )
		{
			int n = ch->AnimationTable[action].nCount;
			if( n >= 3 ) cnt = n;
		}
		int cf = ch->nCurrentFrame;
		if( cf < 0 ) cf = 0;
		if( cf >= cnt ) cf = cnt - 1;
		if( cf <= 0 )
			pose = g_HasAttack1 ? 4 : (g_HasAttack2 ? 5 : (g_HasBattle ? 3 : 0));
		else if( g_HasAttack3 && cf >= cnt - 1 )
			pose = 6;
		else
			pose = g_HasAttack2 ? 5 : (g_HasAttack1 ? 4 : (g_HasBattle ? 3 : 0));
		footBob = 0;
	}
	else if( battleIdle && g_HasBattle )
	{
		pose = 3;
		footBob = 0;
	}

	const unsigned char *sheet = 0;
	const int *bounds = 0;
	int col = d % 4, row = d / 4;
	if( g_UseV2 )
	{
		if( pose == 0 ) { sheet = g_IdleRGBA; bounds = g_BoundsIdle[d]; }
		else if( pose == 1 || !g_HasWalkB ) { sheet = g_WalkARGBA; bounds = g_BoundsWalkA[d]; }
		else if( pose == 2 ) { sheet = g_WalkBRGBA; bounds = g_BoundsWalkB[d]; }
		else if( pose == 3 ) { sheet = g_BattleRGBA; bounds = g_BoundsBattle[d]; }
		else if( pose == 4 ) { sheet = g_Attack1RGBA; bounds = g_BoundsAttack1[d]; }
		else if( pose == 5 ) { sheet = g_Attack2RGBA; bounds = g_BoundsAttack2[d]; }
		else { sheet = g_Attack3RGBA; bounds = g_BoundsAttack3[d]; }
	}
	else
	{
		// v1 fallback: old 4-view mapping and row=walking.
		int col4 = (d == 2 || d == 1 || d == 3) ? 2 : ((d == 6 || d == 5 || d == 7) ? 3 : (d == 4 ? 1 : 0));
		int r4 = walking ? 1 : 0;
		sheet = g_IdleRGBA;
		bounds = kBoundsV1[r4][col4];
		col = col4; row = r4; pose = r4; footBob = 0;
	}
	if( !sheet || !bounds ) return;
	int bw = bounds[2] - bounds[0], bh = bounds[3] - bounds[1];
	// SANTA-V2: one rule for ALL 8 directions x ALL 6 states.
	//   drawH      = 65 * bboxH / idleBBoxH[dir]
	//                -> body scale never changes with the stride/pose; a crouch
	//                   (attack2 sy=0.93) or windup stretch (attack1 sy=1.03)
	//                   shows as a small, intentional height change only.
	//   anchorFrac = (idleFootCx - bboxLeft) / bboxW
	//                -> the per-direction idle FOOT centre lands on baseCenterX
	//                   in every state (turn / peace<->battle / attacks), no
	//                   matter how the cane or a stride widens the bbox.
	// (Only when v2 sheets are loaded; the v1 4-view fallback keeps 65/0.5.)
	int drawH = targetH;
	double anchorFrac = 0.5;
	int bodyW = 0;
	if( g_UseV2 )
	{
		int ibh = g_IdleBBoxH[d];
		if( ibh > 0 && bh > 0 && bw > 0 )
		{
			drawH = (int)(65.0 * (double)bh / (double)ibh + 0.5);
			anchorFrac = (g_IdleFootCx[d] - (double)bounds[0]) / (double)bw;
			if( anchorFrac < 0.05 ) anchorFrac = 0.05;
			if( anchorFrac > 0.95 ) anchorFrac = 0.95;
			int ibw = g_BoundsIdle[d][2] - g_BoundsIdle[d][0];
			bodyW = (int)((double)ibw * (double)drawH / (double)ibh + 0.5);
		}
	}
	if( drawH < 40 ) drawH = 40;
	if( drawH > 130 ) drawH = 130;
	int targetW = (bw > 0 && bh > 0) ? (int)((bw * (double)drawH) / (double)bh + 0.5) : 32;

	// Own soft ground shadow + body; native shadow was skipped in shadow pass.
	// Shadow width follows the idle body width (not a cane-widened bbox) so it
	// stays identical in size/position across peace, battle and attack states.
	DrawGroundShadow(view, baseCenterX, baseFootY, bodyW > 0 ? bodyW : targetW);
	DrawScaledRGBA(sheet, bounds, col, row, view, baseCenterX, baseFootY, drawH, footBob, anchorFrac);
}
#endif
