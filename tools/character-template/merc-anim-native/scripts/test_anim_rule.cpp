// task-152 follow-up offline unit test: run trigger + wire action -> native visual state.
// Includes the real worktree header (GmDevMercVisual.h) and exercises the pure helpers
// used by DesiredNativeState():
//   GmDevMercRunFlag(mercAction, heroAction, pathcount)
//   GmDevMercNativeStateForAction(action, animTypeMon1, ownerBattle, running)
// Values mirror mytypes.h: ACTION_NONE=0, BASIC_WALK=1, BATTLE_WALK_OWNHAND=2,
// MON1_DIE=3, attack 4..11, ACTION_RUN=12, ACTION_ATTACKED=13, ACTION_DIE=14,
// action 15/16/18/22/23 magic/throw, ACTION_BATTLE_WALK_TWOHAND=20.
#include <stdio.h>
#include "GmDevMercVisual.h"

static int fails = 0, total = 0;
static const char *stname(int s)
{
    switch (s)
    {
        case GMERC_ST_IDLE: return "IDLE";
        case GMERC_ST_WALK: return "WALK";
        case GMERC_ST_BATTLE_WALK: return "BATTLE_WALK";
        case GMERC_ST_BATTLE: return "BATTLE";
        case GMERC_ST_RUN: return "RUN";
        case GMERC_ST_ATTACK: return "ATTACK";
        case GMERC_ST_HURT: return "HURT";
        case GMERC_ST_DIE: return "DIE";
        default: return "?";
    }
}
static void chk_run(const char *label, int mercAction, int heroAction, int pathcount, int exp)
{
    const int got = GmDevMercRunFlag(mercAction, heroAction, pathcount);
    ++total;
    if (got != exp) ++fails;
    printf("RUN  %-46s merc=%-2d hero=%-2d path=%-2d -> %d (expect %d) %s\n",
           label, mercAction, heroAction, pathcount, got, exp, got == exp ? "OK" : "FAIL");
}
static void chk_st(const char *label, int action, int mon1, int ob, int running, int exp)
{
    const int got = GmDevMercNativeStateForAction(action, mon1, ob, running);
    ++total;
    if (got != exp) ++fails;
    printf("MAP  %-46s act=%-2d mon1=%d battle=%d run=%d -> %-11s (expect %-11s) %s\n",
           label, action, mon1, ob, running, stname(got), stname(exp), got == exp ? "OK" : "FAIL");
}

int main()
{
    printf("MERC-ANIM-NATIVE task-152 follow-up: run trigger + action -> state mapping\n");
    printf("(pure helpers from worktree Client/Debug/GmDevMercVisual.h; run state = 12 ticks, native frames 44-49)\n\n");
    printf("-- GmDevMercRunFlag: when a MOVING mercenary plays RUN instead of WALK --\n");
    chk_run("merc gets ACTION_RUN directly", 12, 0, 0, 1);
    chk_run("merc ACTION_RUN, owner walking", 12, 1, 0, 1);
    chk_run("owner RUN -> merc run (short path)", 1, 12, 2, 1);
    chk_run("owner RUN -> merc run (long path)", 1, 12, 10, 1);
    chk_run("owner peace WALK -> merc walk (long path)", 1, 1, 10, 0);
    chk_run("owner battle WALK ownhand -> merc walk", 1, 2, 10, 0);
    chk_run("owner battle WALK twohand -> merc walk", 1, 20, 10, 0);
    chk_run("owner idle, catch-up path 6 -> run", 1, 0, 6, 1);
    chk_run("owner idle, catch-up path 5 -> walk", 1, 0, 5, 0);
    chk_run("owner attacking, merc path 8 -> run", 1, 4, 8, 1);
    chk_run("owner idle, short path 3 -> walk", 1, 0, 3, 0);
    printf("\n-- GmDevMercNativeStateForAction: wire action -> visual state --\n");
    chk_st("ACTION_RUN=12 -> RUN 12t (not walk)", 12, 1, 0, 1, GMERC_ST_RUN);
    chk_st("ACTION_RUN=12, battle -> RUN 12t", 12, 1, 1, 1, GMERC_ST_RUN);
    chk_st("MON1 walk + owner running -> RUN 12t", 1, 1, 0, 1, GMERC_ST_RUN);
    chk_st("MON1 walk + owner running (battle) -> RUN", 1, 1, 1, 1, GMERC_ST_RUN);
    chk_st("MON1 walk + owner walking peace -> WALK 12t", 1, 1, 0, 0, GMERC_ST_WALK);
    chk_st("MON1 walk + owner walking battle -> BATTLE_WALK 12t", 1, 1, 1, 0, GMERC_ST_BATTLE_WALK);
    chk_st("MON1_ATTACKED=2 -> HURT 6t (not walk)", 2, 1, 0, 0, GMERC_ST_HURT);
    chk_st("MON1_ATTACKED=2 battle -> HURT", 2, 1, 1, 1, GMERC_ST_HURT);
    chk_st("ACTION_ATTACKED=13 -> HURT", 13, 0, 0, 0, GMERC_ST_HURT);
    chk_st("MON1_DIE=3 -> DIE 18/14t", 3, 1, 0, 0, GMERC_ST_DIE);
    chk_st("ACTION_DIE=14 -> DIE", 14, 1, 1, 0, GMERC_ST_DIE);
    chk_st("MON1_BATTLE_ATTACK=4 -> ATTACK 8t", 4, 1, 0, 0, GMERC_ST_ATTACK);
    chk_st("MON1_BATTLE_MAGIC=5 -> ATTACK 8t", 5, 1, 0, 0, GMERC_ST_ATTACK);
    chk_st("MON1_STAND_UP=6 -> ATTACK (legacy list)", 6, 1, 0, 0, GMERC_ST_ATTACK);
    chk_st("attack_bow=8 -> ATTACK", 8, 1, 0, 0, GMERC_ST_ATTACK);
    chk_st("attack_bong_round=22 -> ATTACK", 22, 1, 0, 0, GMERC_ST_ATTACK);
    chk_st("MAGIC_BEFORE=15 -> ATTACK", 15, 1, 0, 0, GMERC_ST_ATTACK);
    chk_st("MON1_NONE=0 peace -> IDLE 16t", 0, 1, 0, 1, GMERC_ST_IDLE);
    chk_st("MON1_NONE=0 battle -> BATTLE 12t", 0, 1, 1, 0, GMERC_ST_BATTLE);
    chk_st("idle + running flag -> IDLE (flag ignored)", 0, 1, 0, 1, GMERC_ST_IDLE);
    chk_st("unmapped action 17 peace -> IDLE", 17, 1, 0, 0, GMERC_ST_IDLE);
    chk_st("unmapped action 17 battle -> BATTLE", 17, 1, 1, 0, GMERC_ST_BATTLE);
    chk_st("player BATTLE_WALK_OWNHAND=2 -> WALK", 2, 0, 0, 0, GMERC_ST_WALK);
    chk_st("player BATTLE_WALK_OWNHAND=2 battle -> BATTLE_WALK", 2, 0, 1, 0, GMERC_ST_BATTLE_WALK);
    chk_st("player BATTLE_WALK_TWOHAND=20 -> BATTLE_WALK", 20, 0, 1, 0, GMERC_ST_BATTLE_WALK);
    printf("\nRESULT: %s (%d/%d checks passed)\n", fails ? "FAIL" : "PASS", total - fails, total);
    return fails ? 1 : 0;
}
