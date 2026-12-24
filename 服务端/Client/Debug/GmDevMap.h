// GmDevMap.h -- M4a in-game GM map editor (GM_DEV_BUILD only).
// F10 opens an overlay editor over the current map: attribute display/paint,
// tile stamp, visual MapObject move/clone/delete, GM warp points, revert.
#pragma once

#ifdef GM_DEV_BUILD
#include <windows.h>

bool GmDevMapActive();
bool GmDevMapOnKeyDown(WPARAM wParam, LPARAM lParam);
bool GmDevMapMouse(UINT message, int lx, int ly);
bool GmDevMapOnWheel(short delta);
void GmDevMapTick();
void GmDevMapOnAck(const unsigned char *data, int size);
void GmDevMapRenderWorld();
void GmDevMapRenderHud();
void GmDevMapExit();
void GmDevMapMenuToggle();
void GmDevMapMenuRevert(bool all);
#endif
