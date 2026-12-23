#ifndef DRAGON_WIDE_START_UI_H
#define DRAGON_WIDE_START_UI_H

// Start/full-screen pages render in their original 800x600 pixel coordinate
// space, then the complete frame is placed at ((W-800)/2,(H-600)/2) on the
// native canvas. The margins are filled by a placeholder backdrop. Future
// full-bleed RGB565 raw assets use data/wide/<page>_1280x720.raw with page
// keys: loading, login, select_character, make_character, select_map,
// connecting, credits, info, start_logo. Until supplied, the procedural
// backdrop is used. No original UI pixel is scaled or moved inside the stage.
void WideStartUi_Enter();
void WideStartUi_Leave();
bool WideStartUi_IsActive();
void WideStartUi_GetOffset(int* x, int* y);
void WideStartUi_BeginFrame();
void WideStartUi_ComposeFrame();
// Future artist drop-in: raw RGB565 little-endian, W*H*2 bytes, row-major.
// Leave key null/empty to use the procedural placeholder.
void WideStartUi_SetBackdropAssetKey(const char* key);
void WideTrace(const char* tag, const char* detail);
void WideDisplay_EnableDpiAwareness();
void WideDisplay_ToggleFullscreen(HWND hwnd);
bool WideDisplay_IsFullscreen();
void WideStartUi_GetTargetSize(int* w, int* h);
void WideHud_Retarget(int oldW, int oldH, int newW, int newH);
void WideDisplay_LaunchWindowedOrFull(); // reads parsed startup mode, sets target layout before device init
extern bool g_WideFullscreenRequested;
extern bool g_WideFullscreenActive;
extern bool g_WideSnapViewPending;

#endif
