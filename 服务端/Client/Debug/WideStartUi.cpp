#include "stdafx.h"
#include "dragon.h"
#include "RGB565Target.h"
#include "WideStartUi.h"
#include <stdio.h>
#include <string.h>

static bool g_WideStartActive = false;
static int g_WideStartSavedW = 0;
static int g_WideStartSavedH = 0;
static unsigned short g_WideStage[800 * 600];
static char g_WideBackdropKey[48] = {0};

void WideStartUi_SetBackdropAssetKey(const char* key)
{
	if( key == NULL ) { g_WideBackdropKey[0] = 0; return; }
	strncpy(g_WideBackdropKey, key, sizeof(g_WideBackdropKey) - 1);
	g_WideBackdropKey[sizeof(g_WideBackdropKey) - 1] = 0;
}

void WideStartUi_Enter()
{
	if( g_WideStartActive ) return;
	g_WideStartSavedW = g_ClientLayout.width;
	g_WideStartSavedH = g_ClientLayout.height;
	// Legacy full-screen menus calculate their own centers from SCREEN_WIDTH
	// and SCREEN_HEIGHT. Render that page in its original 800x600 space.
	g_ClientLayout.width = 800;
	g_ClientLayout.height = 600;
	g_WideStartActive = true;
}

void WideStartUi_Leave()
{
	if( !g_WideStartActive ) return;
	g_ClientLayout.width = g_WideStartSavedW;
	g_ClientLayout.height = g_WideStartSavedH;
	g_WideStartActive = false;
}

bool WideStartUi_IsActive() { return g_WideStartActive; }

void WideStartUi_GetOffset(int* x, int* y)
{
	if( x ) *x = g_WideStartActive ? (g_WideStartSavedW - 800) / 2 : 0;
	if( y ) *y = g_WideStartActive ? (g_WideStartSavedH - 600) / 2 : 0;
}

void WideStartUi_BeginFrame()
{
	if( !g_WideStartActive ) return;
	drt::RGB565View view;
	if( !DRT_GetView(&view) || g_DestBackBuf != (char*)view.pixels ) return;
	// Legacy pages expect their own opaque 800x600 frame. Start each frame
	// from a quiet warm charcoal so transparent corners never retain prior UI.
	for( int yy = 0; yy < 600 && yy < view.height; ++yy )
	{
		unsigned short* row = drt::Row565(view, yy);
		for( int xx = 0; xx < 800 && xx < view.width; ++xx )
			row[xx] = (unsigned short)(((30 >> 3) << 11) | ((34 >> 2) << 5) | ((42 >> 3)));
	}
}

static bool WideStartUi_TryRawAsset(const drt::RGB565View& view, int ox, int oy)
{
	if( g_WideBackdropKey[0] == 0 ) return false;
	char path[160];
	sprintf(path, "./data/wide/%s_%dx%d.raw", g_WideBackdropKey, view.width, view.height);
	FILE* fp = fopen(path, "rb");
	if( !fp ) return false;
	bool ok = false;
	unsigned short* line = new unsigned short[view.width];
	if( line )
	{
		ok = true;
		for( int yy = 0; yy < view.height && ok; ++yy )
		{
			if( fread(line, 2, view.width, fp) != (size_t)view.width ) { ok = false; break; }
			memcpy(drt::Row565(view, yy), line, (size_t)view.width * 2);
		}
		delete[] line;
	}
	fclose(fp);
	return ok;
}

void WideStartUi_ComposeFrame()
{
	if( !g_WideStartActive ) return;
	drt::RGB565View view;
	if( !DRT_GetView(&view) || g_DestBackBuf != (char*)view.pixels ) return;
	if( view.width < 800 || view.height < 600 ) return;
	for( int yy = 0; yy < 600; ++yy )
		memcpy(g_WideStage + yy * 800, drt::Row565(view, yy), 800 * 2);

	int ox = 0, oy = 0;
	WideStartUi_GetOffset(&ox, &oy);
	if( !WideStartUi_TryRawAsset(view, ox, oy) )
	{
		// Procedural first-round placeholder: a restrained cool slate-to-teal
		// atmosphere with a soft glow behind the original page and fine grain.
		// It fills every pixel outside the protected 800x600 center stage.
		for( int yy = 0; yy < view.height; ++yy )
		{
			unsigned short* row = drt::Row565(view, yy);
			for( int xx = 0; xx < view.width; ++xx )
			{
				const int dx = xx - view.width / 2;
				const int dy = yy - view.height / 2;
				const int glow = (dx * dx + dy * dy) < (380 * 380) ? 8 : 0;
				const int grain = ((xx * 17 + yy * 11) % 11) - 5;
				int r = 24 + (yy * 10) / view.height + glow + grain;
				int g = 34 + (yy * 12) / view.height + glow + grain;
				int b = 42 + (yy * 16) / view.height + glow + grain;
				if( r < 0 ) r = 0; if( g < 0 ) g = 0; if( b < 0 ) b = 0;
				row[xx] = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
			}
		}
	}
	for( int yy = 0; yy < 600; ++yy )
		memcpy(drt::Row565(view, oy + yy) + ox, g_WideStage + yy * 800, 800 * 2);
}
