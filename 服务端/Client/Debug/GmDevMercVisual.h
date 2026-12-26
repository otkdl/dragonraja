#pragma once
// GmDevMercVisual.h -- task-128 (MERC-NEW-ART): original class artwork for the
// four mercenary classes (warrior / mage / priest / rogue).
//
// Compiled in EVERY client build (GM + normal).  Purely visual: no packet,
// DB, gameplay or server change.  The bar NPCs ("独酌·战士" .. "独酌·盗贼")
// and the hired mercenary entities ("Merc-Warrior" .. "Merc-Rogue") are drawn
// from brand-new 8-direction x 6-state raw RGBA sheets:
//     gm_merc_<class>_<idle|walk|battle|attack1|attack2>.rgba   (768x768)
//     gm_merc_<class>_<bar|bardrink>.rgba                       (768x768)
// plus the class-window / GM-panel portrait (drawn from the idle sheet).
// If the sheets are absent or className does not match, the legacy NPC /
// MONSTER sprite is used unchanged (rollback = remove the raw files or set
// DR_MERC_NEWART=0).  See docs/MERC-NEW-ART报告.md.
class CCharacter;

// True when the character is a bar NPC or a hired mercenary with loaded art.
bool GmDevMercVisual_ShouldOverride(CCharacter *ch);

// True when the character is a hired mercenary entity (Merc-Warrior..Merc-Rogue),
// not a bar NPC.  Used by the client corpse lifecycle: a dead mercenary keeps its
// lying body on screen (gameproc) and is removed at once when the server removes it
// on REVIVE/DISMISS (network).
bool GmDevMercVisual_IsMercenary(CCharacter *ch);

// Draws the bar NPC / mercenary entity.  x,y are the NPC screen position from
// h_DisplayNPC (already Mapx/Mapy-subtracted; ch->height is applied here).
// shadow!=0 -> body pass; shadow==0 -> the early shadow pass (soft oval).
void GmDevMercVisual_DrawNpc(CCharacter *ch, int x, int y, int shadow);

// Draws the new class portrait (idle d0 cell) inside a logical 1280x720 rect
// (lx,ly,lw,lh).  style 1 = framed class-window card, 2 = compact GM card.
// Returns true when the sheet was loaded and the portrait was drawn.
bool GmDevMercVisual_DrawPortrait(int cls, int lx, int ly, int lw, int lh, int style);

// Drops all loaded sheets (they are reloaded on next use).
void GmDevMercVisual_Reload();

// Short ASCII file stem ("warrior".."rogue"), or "" for an invalid class.
const char *GmDevMercVisual_ClassStem(int cls);
