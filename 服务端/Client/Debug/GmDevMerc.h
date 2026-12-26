// GmDevMerc.h -- task-113 (M1) / task-123 / task-125 mercenary bar / panel /
// hospital UI.  Since task-125 the player-facing windows (per-class bar window
// + hospital window, opened by real NPC clicks) are compiled in EVERY build;
// only the GM three-in-one debug panel (/merc ui) stays GM_DEV_BUILD / env-only.
//
// The panel is self-contained (own drawing / hit-testing) and never replaces or
// changes the F9 GM overlay or the F10 map editor.  Data and actions use the
// existing loopback GM AdminControl channel (MERC DETAIL / HIRE / DISMISS /
// REVIVE / MODE); server-side NPC-distance, one-merc-per-owner and DB checks
// remain authoritative.
#pragma once

#include <windows.h>

// Full three-in-one GM debug panel (/merc ui in GM builds only).
void GmDevMercOpen();
// task-123: player-facing windows opened by real NPC clicks.
void GmDevMercOpenClass(int cls);
void GmDevMercOpenHospital();
void GmDevMercClose();
bool GmDevMercVisible();
// Called from CheckEventWith_NPC before the legacy NPC event is sent.
bool GmDevMercHandleNpcClick(const void* npc);
// task-125: name/host based predicates used by the tolerant click picker and
// by HeroActionProc (so a bar NPC click never becomes an attack or a walk).
bool GmDevMercIsBarNpc(const void* npc);
bool GmDevMercIsClickableNpc(const void* npc);
// Diagnostic log ("merc-click.log" in the client dir) when DR_MERC_DIAG is set.
bool GmDevMercDiagEnabled();
void GmDevMercDiag(const char* fmt, ...);
// task-130: player-protocol replies from MapServer (CHATTYPE_MERC_PROTOCOL_REPLY).
void GmDevMercHandleServerReply(const char* text, int length);

// Mouse/keyboard hooks (logical 1280x720 coordinates).  Return true when the
// panel consumed the message so legacy input does not see it.
bool GmDevMercMouse(UINT message, int lx, int ly);
bool GmDevMercOnKeyDown(WPARAM wParam, LPARAM lParam);

void GmDevMercTick();
void GmDevMercRender();

// task-152 (MERC-ANIM-NATIVE): owner's current mercenary mode, decoded from the
// latest DETAIL / MODE reply of the owner's own mercenary:
//   0 = Follow (跟随), 1 = Hold (停留), 2 = Stop (停手), 3 = FollowAttack (跟随+攻击, default)
// Used ONLY for the mercenary base stance (see GmDevMercBaseStanceIsBattle in
// GmDevMercVisual.h): Follow/Hold/Stop mirror the owner's peace/battle/PK state,
// FollowAttack (wire 3 = old Attack) keeps the battle stance in every owner state.
int GmDevMercOwnerMode();

// task-170: player-bag <-> mercenary equipment (normal player protocol).
// Called from Menu.cpp DoRButtonCheckOfMenu on Shift+Right-click of a native
// inventory cell (page/row/col = InvItemAttr p1,p2,p3).  Sends
// "EQUIP bag=<page>,<row>,<col>"; always consumes the gesture (returns true).
bool GmDevMercEquipFromBag(int page, int row, int col);
// Sends "EQUIP bag=<page>,<row>,<col> slot=<eqSlot1>" (explicit target slot,
// eqSlot1 = 1..8).  For drag/click UIs that pick a specific accessory slot.
// Returns false when the arguments are invalid (nothing is sent).
bool GmDevMercEquipToSlot(int page, int row, int col, int eqSlot1);
// Sends "UNEQUIP slot=<eqSlot1> [page=<page>]" (eqSlot1 = 1..8 = eq1..eq8).
void GmDevMercUnequipSlot(int eqSlot1, int page);
// Sends "UNEQUIP slot=<eqSlot1> bag=<page>,<row>,<col>" (explicit empty
// destination cell).  Returns false when the arguments are invalid.
bool GmDevMercUnequipToBag(int eqSlot1, int page, int row, int col);
// Legal equip-slot bitmask (bit0..bit7 = eq1..eq8) for a client-side item id,
// for drag/click slot highlighting; 0 = not a transferable equipment item.
int GmDevMercEquipSlotMaskForItem(int itemNo);
