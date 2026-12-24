#include "stdafx.h"
#ifdef GM_DEV_BUILD
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "GmDevVisual.h"
#include "GmDevConfig.h"
#include "GmDevSelf.h"
#include "Char.h"
#include "dragon.h"
#include "Hangul.h"
#include "RGB565Target.h"

// Custom visual layer for GM_DEV_BUILD only (task-55):
//   * gold [GM] prefix before the native name line (never changes ch->name);
//   * Seedance Santa full-body replacement per 8 directions x idle/walk.
// Native counselor label/hat/immunity/aggro/DB logic stays untouched and is
// shown beside the custom [GM] (coexist mode, user decision 2026-12-24 18:xx).
//
// v2 sheets: 768x768 RGBA, 4 columns x 2 rows, cells 192x384.
// Direction order is row-major 0..7:
//   row0: 0 down/front, 1 down-left, 2 left, 3 up-left
//   row1: 4 up/back, 5 up-right, 6 right, 7 down-right
// idle and walk are two separate sheets with identical layout/order.
static const int kSheetW = 768;
static const int kSheetH = 768;
static const int kCellW = 192;
static const int kCellH = 384;
static const int kBoundsIdle[8][4] = {
	{7,46,185,346}, {18,47,175,351}, {32,49,166,351}, {23,52,168,349},
	{9,52,183,346}, {24,53,168,350}, {26,49,160,352}, {17,47,174,351}
};
static const int kBoundsWalk[8][4] = {
	{7,45,185,354}, {9,47,183,354}, {17,49,171,347}, {12,50,180,353},
	{7,49,183,353}, {12,50,179,354}, {21,49,175,348}, {9,47,184,354}
};
// Fallback v1 (4 columns: front/back/left/right x idle/walk rows).
static const int kBoundsV1[2][4][4] = {
	{{21,41,175,361},{21,44,168,354},{26,41,167,361},{24,41,167,361}},
	{{10,40,185,354},{13,43,176,355},{15,41,176,354},{16,41,178,354}}
};
static unsigned char *g_IdleRGBA = 0;
static unsigned char *g_WalkRGBA = 0;
static bool g_SantaTried = false;
static bool g_UseV2 = false;
static int g_VisualChoice = -1; // -1=gm_visual default; 0=native; 1=custom

void GmDevVisual_Reload()
{
	if( g_IdleRGBA ) { free(g_IdleRGBA); g_IdleRGBA = 0; }
	if( g_WalkRGBA ) { free(g_WalkRGBA); g_WalkRGBA = 0; }
	g_SantaTried = false;
	g_UseV2 = false;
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
		// The delivered v2 .rgba files carry a 512-byte header before the
		// 768x768 raw RGBA payload (file size = bytes + 512).
		fseek(fp, 0, SEEK_END);
		long total = ftell(fp);
		fseek(fp, 0, SEEK_SET);
		if( total == (long)(bytes + 512) )
			fseek(fp, 512, SEEK_SET);
		size_t got = fread(buf, 1, bytes, fp);
		fclose(fp);
		if( got == bytes ) return buf;
	}
	free(buf);
	return 0;
}

static bool GmDevVisual_Load()
{
	if( g_SantaTried ) return g_IdleRGBA != 0;
	g_SantaTried = true;
	const char *idlePaths[] = { "./data/gm_santa_v2_idle.rgba", "./gm_santa_v2_idle.rgba", "./data/gm_santa_v2_idle.rgba.bak" };
	const char *walkPaths[] = { "./data/gm_santa_v2_walk.rgba", "./gm_santa_v2_walk.rgba", "./data/gm_santa_v2_walk.rgba.bak" };
	g_IdleRGBA = LoadRawFile(idlePaths, 3);
	g_WalkRGBA = LoadRawFile(walkPaths, 3);
	if( g_IdleRGBA && g_WalkRGBA )
	{
		g_UseV2 = true;
		return true;
	}
	if( g_WalkRGBA ) { free(g_WalkRGBA); g_WalkRGBA = 0; }
	if( g_IdleRGBA ) { free(g_IdleRGBA); g_IdleRGBA = 0; }
	// Fallback: old 4-direction sheet is used for both poses.
	const char *v1Paths[] = { "./data/gm_santa_v1.rgba", "./gm_santa_v1.rgba" };
	g_IdleRGBA = LoadRawFile(v1Paths, 2);
	g_WalkRGBA = 0;
	g_UseV2 = false;
	return g_IdleRGBA != 0;
}

// Custom display is enabled per GM_DEV_BUILD client by the F9 toggle (or the
// gm_visual config default).  Self: only while GM mode is ON.  Other actors:
// native counselor bit -> custom look in observer GM clients as well.  Native
// [official] labels are NOT suppressed; [GM] and the official line coexist.
bool GmDevVisual_ActiveFor(CCharacter *ch)
{
	if( ch == 0 || !GmDevVisual_GetCustomEnabled() ) return false;
	if( ch == Hero ) return GmDevSelfGet().gmMode == 1;
	return ch->name_status.counselor != 0;
}

int GmDevVisual_NamePrefixWidth(CCharacter *ch)
{
	// 4 chars "[GM]" at the legacy HprintBold 6px pitch + small gap.
	return GmDevVisual_ActiveFor(ch) ? 28 : 0;
}

void GmDevVisual_DrawNamePrefix(int x, int y, CCharacter *ch)
{
	if( !GmDevVisual_ActiveFor(ch) ) return;
	::HprintBold(x, y, RGB(255, 206, 84), 0, "[GM]");
}

bool GmDevVisual_SuppressNativeCounselorTag(CCharacter *ch)
{
	// Coexist mode: native [official] tag is always drawn by the native path.
	(void)ch;
	return false;
}

bool GmDevVisual_ShouldOverride(CCharacter *ch)
{
	return GmDevVisual_ActiveFor(ch) && GmDevVisual_Load();
}

static void DrawScaledRGBA(const unsigned char *sheet, const int *b, int col, int row, drt::RGB565View &view, int baseCenterX, int baseFootY, int targetH)
{
	const int bw = b[2] - b[0], bh = b[3] - b[1];
	if( bw <= 0 || bh <= 0 || !sheet ) return;
	if( targetH < 40 ) targetH = 40;
	if( targetH > 110 ) targetH = 110;
	int targetW = (int)((bw * (double)targetH) / (double)bh + 0.5);
	int dstX = baseCenterX - targetW / 2;
	int dstY = baseFootY - targetH + 1;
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

void GmDevVisual_DrawSanta(CCharacter *ch, int x, int y, int dir, int sprc)
{
	(void)sprc;
	if( !GmDevVisual_ShouldOverride(ch) ) return;
	drt::RGB565View view;
	if( !DRT_GetView(&view) || !view.valid() ) return;
	if( !ch->sp || ch->sp->xl <= 0 || ch->sp->yl <= 0 ) return;
	int walking = 0;
	switch( ch->nCurrentAction )
	{
		case ACTION_BASIC_WALK:
		case ACTION_BATTLE_WALK_OWNHAND:
		case ACTION_RUN:
		case ACTION_BATTLE_WALK_TWOHAND:
			walking = 1; break;
		default: walking = 0; break;
	}
	// Align the generated full-body sprite feet to the actor base frame bottom,
	// and the body centre to the current base frame centre.
	int baseFootY = y - ch->sp->oy + ch->sp->yl;
	int baseCenterX = x - ch->sp->ox + ch->sp->xl / 2;
	int targetH = ch->sp->yl;
	if( g_UseV2 && g_WalkRGBA )
	{
		int d = ch->direction;
		if( d < 0 || d > 7 ) d = 0;
		const int *b = walking ? kBoundsWalk[d] : kBoundsIdle[d];
		DrawScaledRGBA(walking ? g_WalkRGBA : g_IdleRGBA, b, d % 4, d / 4, view, baseCenterX, baseFootY, targetH);
		return;
	}
	// Fallback v1: map 8-way facing onto 4 generated views (front/back/left/right).
	int d = ch->direction;
	int col;
	if( d == 2 || d == 1 || d == 3 ) col = 2;
	else if( d == 6 || d == 5 || d == 7 ) col = 3;
	else if( d == 4 ) col = 1;
	else col = 0;
	DrawScaledRGBA(g_IdleRGBA, kBoundsV1[walking ? 1 : 0][col], col, walking ? 1 : 0, view, baseCenterX, baseFootY, targetH);
}
#endif
