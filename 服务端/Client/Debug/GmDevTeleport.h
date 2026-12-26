// GmDevTeleport.h -- GM_DEV_BUILD only: F9 GM panel "地图传送" overlay.
// Lets the GM pick any map from the client MapInfo list (102 entries /
// 98 shared maps), enter tile x/y or click a quick destination, confirm, and
// teleport the current character through the token-HMAC CMD_GM_DEV_MAP channel
// (GMDEV_MAP_OP_TELEPORT, GM mode + audit required server side).
#pragma once

#ifdef GM_DEV_BUILD
#include <windows.h>

bool GmDevTeleportVisible();
void GmDevTeleportOpen();
void GmDevTeleportClose();

// Logical 1280x720 coordinates, like GmDevPanelMouse.  While the overlay is
// open every mouse/key message is consumed so the game never sees it.
bool GmDevTeleportMouse(UINT message, int lx, int ly);
bool GmDevTeleportOnKeyDown(WPARAM wParam, LPARAM lParam);
bool GmDevTeleportOnWheel(short delta);

void GmDevTeleportTick();
void GmDevTeleportRender();

// Returns true when the ACK belongs to the pending teleport request.
bool GmDevTeleportOnAck(const unsigned char *data, int size);

#endif // GM_DEV_BUILD
