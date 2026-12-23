#include "stdafx.h"
#include "dragon.h"
#include "RGB565Target.h"
#include "WideStartUi.h"
#include "directdraw.h"
#include "Hong_Sprite.h"
#include <stdio.h>
#include <string.h>

static bool g_WideStartActive = false;
static int g_WideStartSavedW = 0;
static int g_WideStartSavedH = 0;
static unsigned short g_WideStage[800 * 600];
static char g_WideBackdropKey[48] = {0};
bool g_WideFullscreenRequested = false;
bool g_WideFullscreenActive = false;
static RECT g_WideWindowRect = {0,0,0,0};
static LONG_PTR g_WideWindowStyle = 0;
static bool g_WideHaveWindowPlacement = false;

void WideDisplay_EnableDpiAwareness()
{
	typedef BOOL (WINAPI *SetDpiCtx)(HANDLE);
	HMODULE user = GetModuleHandleA("user32.dll");
	SetDpiCtx setCtx = user ? (SetDpiCtx)GetProcAddress(user, "SetProcessDpiAwarenessContext") : NULL;
	if( setCtx ) setCtx((HANDLE)(LONG_PTR)-4); // PER_MONITOR_AWARE_V2
	else SetProcessDPIAware();
}

bool WideDisplay_IsFullscreen() { return g_WideFullscreenActive; }

void WideStartUi_GetTargetSize(int* w, int* h)
{
	if( w ) *w = g_WideStartActive ? g_WideStartSavedW : g_ClientLayout.width;
	if( h ) *h = g_WideStartActive ? g_WideStartSavedH : g_ClientLayout.height;
}

void WideDisplay_ApplyMonitorLayout(HWND hwnd, bool fullscreen)
{
	HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
	MONITORINFO mi; mi.cbSize = sizeof(mi);
	if( !GetMonitorInfoA(mon, &mi) ) return;
	if( fullscreen )
	{
		g_ClientLayout.width = mi.rcMonitor.right - mi.rcMonitor.left;
		g_ClientLayout.height = mi.rcMonitor.bottom - mi.rcMonitor.top;
	}
	else
	{
		g_ClientLayout.width = CLIENT_BASE_WIDTH;
		g_ClientLayout.height = CLIENT_BASE_HEIGHT;
	}
	g_ClientLayout.worldWidth = g_ClientLayout.width;
	g_ClientLayout.worldHeight = g_ClientLayout.height;
}

void WideDisplay_ToggleFullscreen(HWND hwnd)
{
	if( hwnd == NULL || !IsWindow(hwnd) ) return;
	const bool wantFull = !g_WideFullscreenActive;
	const bool wasStart = WideStartUi_IsActive();
	int oldW = 0, oldH = 0;
	WideStartUi_GetTargetSize(&oldW, &oldH);
	if( wasStart ) WideStartUi_Leave();
	HMONITOR mon = MonitorFromWindow(hwnd, MONITOR_DEFAULTTOPRIMARY);
	MONITORINFO mi; mi.cbSize = sizeof(mi);
	if( !GetMonitorInfoA(mon, &mi) ) return;
	if( wantFull )
	{
		if( !g_WideHaveWindowPlacement )
		{
			g_WideWindowStyle = (LONG_PTR)GetWindowLong(hwnd, GWL_STYLE);
			GetWindowRect(hwnd, &g_WideWindowRect);
			g_WideHaveWindowPlacement = true;
		}
	}
	CleanupDirectDraw(&g_DirectDrawInfo);
	WideDisplay_ApplyMonitorLayout(hwnd, wantFull);
	WideHud_Retarget(oldW, oldH, g_ClientLayout.width, g_ClientLayout.height);
	if( !DRT_ResizeCPUCanvas() )
	{
		if( wasStart ) WideStartUi_Enter();
		return;
	}
	if( wantFull )
	{
		SetWindowLong(hwnd, GWL_STYLE, WS_POPUP);
		SetWindowPos(hwnd, HWND_TOPMOST, mi.rcMonitor.left, mi.rcMonitor.top,
			mi.rcMonitor.right - mi.rcMonitor.left, mi.rcMonitor.bottom - mi.rcMonitor.top,
			SWP_FRAMECHANGED | SWP_SHOWWINDOW);
	}
	else
	{
		RECT target;
		if( g_WideHaveWindowPlacement ) target = g_WideWindowRect;
		else
		{
			RECT work = mi.rcWork;
			int cw = CLIENT_BASE_WIDTH, ch = CLIENT_BASE_HEIGHT;
			RECT rc = {0, 0, cw, ch};
			AdjustWindowRectEx(&rc, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX, FALSE, 0);
			cw = rc.right - rc.left; ch = rc.bottom - rc.top;
			target.left = (work.left + work.right - cw) / 2;
			target.top = (work.top + work.bottom - ch) / 2;
			target.right = target.left + cw; target.bottom = target.top + ch;
			g_WideWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
		}
		SetWindowLong(hwnd, GWL_STYLE, (LONG)g_WideWindowStyle);
		SetWindowPos(hwnd, HWND_NOTOPMOST, target.left, target.top,
			target.right - target.left, target.bottom - target.top,
			SWP_FRAMECHANGED | SWP_SHOWWINDOW);
	}
	g_WideFullscreenActive = wantFull;
	if( !InitDirectDraw(hwnd, &g_DirectDrawInfo) )
	{
		if( wasStart ) WideStartUi_Enter();
		return;
	}
	g_DestBackBuf = GetSurfacePointer(g_DirectDrawInfo.lpDirectDrawSurfaceBack);
	g_pointMouseX = (g_ClientLayout.width) / 2;
	g_pointMouseY = (g_ClientLayout.height) / 2;
	if( wasStart ) WideStartUi_Enter();
}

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
