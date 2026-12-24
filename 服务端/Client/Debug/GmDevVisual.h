#pragma once
// GM_DEV_BUILD only: M2.2c visual layer (GM name tag + Santa costume).
// Purely local/self visual: no packet, name string, DB or gameplay changes.
#ifdef GM_DEV_BUILD

class CCharacter;

bool GmDevVisual_SelfOn();
bool GmDevVisual_GetCustomEnabled();
void GmDevVisual_SetCustomEnabled(bool on);
bool GmDevVisual_ActiveFor(CCharacter *ch);
int  GmDevVisual_NamePrefixWidth(CCharacter *ch);
void GmDevVisual_DrawNamePrefix(int x, int y, CCharacter *ch);
bool GmDevVisual_SuppressNativeCounselorTag(CCharacter *ch);
bool GmDevVisual_ShouldOverride(CCharacter *ch);
void GmDevVisual_DrawSanta(CCharacter *ch, int x, int y, int dir, int sprc);
void GmDevVisual_Reload();

#endif
