// GmDevMerc.h -- GM_DEV_BUILD only: task-113 (M1) mercenary bar / panel / hospital UI.
//
// Entry: chat input "/merc ui" (client-side only; never sent to the server).
// The panel is self-contained (own drawing / hit-testing) and never replaces or
// changes the F9 GM overlay or the F10 map editor.  Data and actions use the
// existing loopback GM AdminControl channel (MERC DETAIL / HIRE / DISMISS /
// REVIVE / MODE); server-side NPC-distance, one-merc-per-owner and DB checks
// remain authoritative.
#pragma once

#ifdef GM_DEV_BUILD
#include <windows.h>

void GmDevMercOpen();
// task-123: player-facing windows opened by real NPC clicks.
void GmDevMercOpenClass(int cls);
void GmDevMercOpenHospital();
void GmDevMercClose();
bool GmDevMercVisible();
// Called from CheckEventWith_NPC before the legacy NPC event is sent.
bool GmDevMercHandleNpcClick(const void* npc);

// Mouse/keyboard hooks (logical 1280x720 coordinates).  Return true when the
// panel consumed the message so legacy input does not see it.
bool GmDevMercMouse(UINT message, int lx, int ly);
bool GmDevMercOnKeyDown(WPARAM wParam, LPARAM lParam);

void GmDevMercTick();
void GmDevMercRender();
#endif // GM_DEV_BUILD
