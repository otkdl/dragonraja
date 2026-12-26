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

// task-152 (owner stance rule, pure & offline-testable):
//   ownerMode        = GmDevMercOwnerMode(): 0 Follow, 1 Hold, 2 Stop, 3 Attack
//   ownerBattlePeace = GetBattlePeace(): 0 peace, 1 battle, 2 PK
//   ownerPeacests    = Hero->peacests (normalised to 0/1; 1 for both battle and PK)
// Follow / Hold / Stop mirror the owner's peace/battle/PK base stance; Attack keeps
// the battle stance in EVERY owner state (only one-shot attack/hurt/die override it,
// after which it returns to this base stance - never to peace idle).
// Returns 1 for battle stance (battle / battle_walk), 0 for peace stance (idle / walk).
inline int GmDevMercBaseStanceIsBattle(int ownerMode, int ownerBattlePeace, int ownerPeacests)
{
    if (ownerMode == 3) return 1;          // Attack mode: default battle stance
    if (ownerBattlePeace != 0) return 1;    // owner battle (1) or PK (2)
    return ownerPeacests != 0 ? 1 : 0;      // owner peace (0)
}

// ---- task-152: run trigger + wire action -> native visual state (pure, offline-testable) ----
// Native visual state ids; must match the ST_* enum order in GmDevMercVisual.cpp.
enum GmDevMercNativeState
{
    GMERC_ST_IDLE = 0, GMERC_ST_WALK = 1, GMERC_ST_BATTLE_WALK = 2, GMERC_ST_BATTLE = 3,
    GMERC_ST_RUN = 4, GMERC_ST_ATTACK = 5, GMERC_ST_HURT = 6, GMERC_ST_DIE = 7
};

// Run flag for a MOVING mercenary.  The mercenary entity is an NPC on the wire
// (ANIMATION_TYPE_MON1): the client's CharDoAni_Moving() always sets
// basicWalk = MON1_BATTLE_WALK (=1) and never ACTION_RUN.  The server calibrates the
// mercenary's MoveP to the OWNER's real per-tile delay (MercenaryManager.cpp:1021-1041
// MercRefDelayMs: owner walking -> 711 ms/tile, owner running -> 426 ms/tile; owner
// stationary + merc farther than 5 tiles -> run cadence).  The native hero itself plays
// ACTION_RUN while moving fast / on a long path (gameproc.cpp:1752-1763) and the native
// client treats an NPC path with pathcount > 5 as run (network.cpp:849-852).
// So the visual mirrors the native cadence: owner running -> run frames 44-49; owner
// walking -> walk frames 4-9; owner not moving -> long catch-up (>5) = run.
//   mercAction = ch->nCurrentAction, heroAction = Hero->nCurrentAction (0 if none),
//   pathcount = ch->pathcount.
inline int GmDevMercRunFlag(int mercAction, int heroAction, int pathcount)
{
    if (mercAction == 12) return 1;                              // ACTION_RUN (player-style path)
    if (heroAction == 12) return 1;                              // owner running -> merc run cadence
    if (heroAction == 1 || heroAction == 2 || heroAction == 20)  // owner walking (peace / battle / two-hand)
        return 0;
    return pathcount > 5 ? 1 : 0;                                // owner idle: far catch-up = run
}

// Pure wire-action -> native visual state mapping (mirrors DesiredNativeState()).
//   action        = ch->nCurrentAction (MON1_* for the mercenary NPC; player ACTION_* also accepted)
//   animTypeMon1  = 1 when ch->animationType == ANIMATION_TYPE_MON1
//   ownerBattle   = OwnerInBattle() (stance rule: Follow/Hold/Stop mirror owner peace/battle/PK;
//                   Attack mode = always battle)
//   running       = GmDevMercRunFlag(...) for a moving mercenary
// MON1 semantic values: 0 none, 1 battle_walk, 2 attacked, 3 die, 4 battle_attack, 5 magic,
// 6 standup, 7 casting, 8-10 attack2/attack3/just.  Player values: 1 BASIC_WALK, 2
// BATTLE_WALK_OWNHAND, ..., 12 ACTION_RUN, 13 ACTION_ATTACKED, 14 ACTION_DIE, 20
// BATTLE_WALK_TWOHAND, 4-11/15/16/18/22/23 attack / magic actions.
inline int GmDevMercNativeStateForAction(int action, int animTypeMon1, int ownerBattle, int running)
{
    if (action == 14 || action == 3) return GMERC_ST_DIE;      // ACTION_DIE=14 / MON1_DIE=3
    if (action == 13) return GMERC_ST_HURT;                    // ACTION_ATTACKED=13
    if (action == 2 && animTypeMon1) return GMERC_ST_HURT;     // MON1_ATTACKED=2 (== ACTION_BATTLE_WALK_OWNHAND)
    if (action == 12) return GMERC_ST_RUN;                     // ACTION_RUN=12
    if (action == 1 || action == 2 || action == 20)            // moving: BASIC_WALK / BATTLE_WALK_* (or MON1_BATTLE_WALK=1)
        return running ? GMERC_ST_RUN : (ownerBattle ? GMERC_ST_BATTLE_WALK : GMERC_ST_WALK);
    switch (action)
    {
        case 4: case 5: case 6: case 7: case 8: case 9: case 10: case 11:
        case 15: case 16: case 18: case 22: case 23:
            return GMERC_ST_ATTACK;                            // IsAttackAction() list
        default:
            break;
    }
    return ownerBattle ? GMERC_ST_BATTLE : GMERC_ST_IDLE;
}
