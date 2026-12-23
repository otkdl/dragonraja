// GmDevMenu.h -- GM_DEV_BUILD only: new top-level GM menu handlers.
// The old SystemMenuProcess is NOT re-enabled; these handlers only cover the
// new IDR_GM_DEV menu (read-only status/self-test/about/open-folder in M1).
#pragma once

#ifdef GM_DEV_BUILD
#include <windows.h>

bool GmDevMenuProcess(WPARAM wParam);
void GmDevMenuOnInitMenu(HMENU hMenu);
#endif // GM_DEV_BUILD
