// GmDevPanel.h -- GM_DEV_BUILD only: M2.1 in-game GM overlay panel.
// Common GM actions live here (F9); the top-level GM menu is only an entry.
#pragma once

#ifdef GM_DEV_BUILD
#include <windows.h>

// Show/hide the overlay (also used by the GM menu "打开 GM 面板（F9）" item).
void GmDevPanelToggle();
bool GmDevPanelVisible();

// Mouse/keyboard hooks (logical 1280x720 coordinates; return true when the
// panel consumed the message and the legacy game input must not see it).
bool GmDevPanelMouse(UINT message, int lx, int ly);
bool GmDevPanelOnKeyDown(WPARAM wParam, LPARAM lParam);

// Called from GameProc: clamp/housekeeping and draw over the world frame.
void GmDevPanelTick();
void GmDevPanelRender();

// Dynamic top-level menu label includes the current GM mode state.
const char *GmDevPanelMenuLabel();

#endif // GM_DEV_BUILD
