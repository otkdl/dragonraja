// MercenaryModePolicyTest.cpp -- task-168 (MERC-DEFAULT-MODE) offline policy test.
// Pure header test (no server/DB/client): compiles the shared MercenaryModePolicy.h
// and verifies the default, the explicit-override priority and the
// "attack before follow when a target exists / follow when none" decision table.
//
// Build (portable x64 MSVC, from 服务端\tests):
//   cl /nologo /EHsc /std:c++17 /utf-8 /Fe:MercenaryModePolicyTest.exe /Fo:... MercenaryModePolicyTest.cpp
#include <cstdio>
#include "../Library/Shared/MercenaryModePolicy.h"

using namespace MercenaryModePolicy;

static int g_pass = 0;
static int g_fail = 0;

static void check(const char *name, bool ok)
{
    if (ok) { ++g_pass; printf("PASS %s\n", name); }
    else { ++g_fail; printf("FAIL %s\n", name); }
}

// Decision mirror of MercenaryManager.cpp MercenaryTick / FindCombatTarget:
//   1. stop short-circuits before target search (no target, no follow, no skill)
//   2. otherwise a valid target is attacked before following (for every mode)
//   3. with no target: Follow / FollowAttack follow, Hold stays, Stop halted
struct Decision
{
    bool stopped;
    bool attacksTarget;
    bool followsWhenNoTarget;
    bool activeSeek;
};

static Decision decide(int mode, bool hasTarget)
{
    Decision d;
    d.stopped = StopsAll(mode);
    d.activeSeek = !d.stopped && AllowsActiveSeek(mode);
    d.attacksTarget = !d.stopped && hasTarget && AllowsTarget(mode);
    d.followsWhenNoTarget = !d.stopped && !hasTarget && FollowsWhenNoTarget(mode);
    return d;
}

int main()
{
    // --- constants / default ---
    check("P01 wire ids frozen: follow=0 hold=1 stop=2 attack=3",
          Follow == 0 && Hold == 1 && Stop == 2 && FollowAttack == 3);
    check("P02 default mode is 3 (跟随+攻击, wire id = old attack)", Default == 3 && Default == FollowAttack);
    check("P03 valid stored 0/1/2/3 all preserved by Normalize (no silent upgrade)",
          Normalize(0) == 0 && Normalize(1) == 1 && Normalize(2) == 2 && Normalize(3) == 3);
    check("P04 invalid/NULL mode falls back to default 3",
          Normalize(-1) == 3 && Normalize(4) == 3 && Normalize(99) == 3 && Normalize(-999) == 3);
    check("P05 IsValid only 0..3", IsValid(0) && IsValid(1) && IsValid(2) && IsValid(3) &&
          !IsValid(-1) && !IsValid(4));

    // --- explicit override priority: stop > hold > follow > follow+attack(default) ---
    check("P06 override priority stop > hold > follow > follow+attack(default)",
          OverridePriority(Stop) == 4 && OverridePriority(Hold) == 3 &&
          OverridePriority(Follow) == 2 && OverridePriority(FollowAttack) == 1 &&
          OverridePriority(Stop) > OverridePriority(Hold) &&
          OverridePriority(Hold) > OverridePriority(Follow) &&
          OverridePriority(Follow) > OverridePriority(FollowAttack));
    check("P07 invalid mode in priority normalizes to default layer",
          OverridePriority(99) == OverridePriority(Default));

    // --- per-mode predicates ---
    check("P08 stop: no target/no seek/no follow anywhere",
          StopsAll(Stop) && !AllowsTarget(Stop) && !AllowsActiveSeek(Stop) && !FollowsWhenNoTarget(Stop));
    check("P09 hold: engages targets but never seeks and never follows",
          !StopsAll(Hold) && AllowsTarget(Hold) && !AllowsActiveSeek(Hold) && !FollowsWhenNoTarget(Hold));
    check("P10 follow: engages targets, no active seek, follows when no target",
          !StopsAll(Follow) && AllowsTarget(Follow) && !AllowsActiveSeek(Follow) && FollowsWhenNoTarget(Follow));
    check("P11 follow+attack(default): engages, active seek, follows when no target",
          !StopsAll(FollowAttack) && AllowsTarget(FollowAttack) && AllowsActiveSeek(FollowAttack) &&
          FollowsWhenNoTarget(FollowAttack));
    check("P12 only default follow+attack actively seeks neutral monsters",
          AllowsActiveSeek(FollowAttack) && !AllowsActiveSeek(Follow) &&
          !AllowsActiveSeek(Hold) && !AllowsActiveSeek(Stop));
    check("P13 attack-before-follow rule", AttackBeforeFollowWhenTarget());

    // --- decision table: default follow+attack ---
    {
        Decision none = decide(Default, false);
        check("D01 default + no target => follow (not stopped, no attack)", !none.stopped && !none.attacksTarget &&
              none.followsWhenNoTarget && none.activeSeek);
        Decision tgt = decide(Default, true);
        check("D02 default + target => attack first (not follow)", !tgt.stopped && tgt.attacksTarget &&
              !tgt.followsWhenNoTarget && tgt.activeSeek);
    }
    // --- decision table: follow ---
    {
        Decision none = decide(Follow, false);
        check("D03 follow + no target => follow, no active seek", !none.stopped && !none.attacksTarget &&
              none.followsWhenNoTarget && !none.activeSeek);
        Decision tgt = decide(Follow, true);
        check("D04 follow + target (owner target / engaged) => attack, never seeks neutral", !tgt.stopped &&
              tgt.attacksTarget && !tgt.followsWhenNoTarget && !tgt.activeSeek);
    }
    // --- decision table: hold ---
    {
        Decision none = decide(Hold, false);
        check("D05 hold + no target => stay (no attack, no follow, no seek)", !none.stopped &&
              !none.attacksTarget && !none.followsWhenNoTarget && !none.activeSeek);
        Decision tgt = decide(Hold, true);
        check("D06 hold + engaged target => attack it (existing defensive behaviour)", !tgt.stopped &&
              tgt.attacksTarget && !tgt.followsWhenNoTarget && !tgt.activeSeek);
    }
    // --- decision table: stop (highest override) ---
    for (int t = 0; t <= 1; ++t)
    {
        const bool tgt = t != 0;
        Decision s = decide(Stop, tgt);
        check(tgt ? "D07 stop + target => halted (no attack, no follow, no seek)"
                  : "D08 stop + no target => halted (no attack, no follow, no seek)",
              s.stopped && !s.attacksTarget && !s.followsWhenNoTarget && !s.activeSeek);
    }
    // --- explicit mode persistence semantics mirrored by the server source contract ---
    // new hire: default 3; archive/dismiss/death/revive: stored mode kept verbatim.
    {
        int newHire = Default;
        check("D09 new hire => 3 (跟随+攻击)", newHire == FollowAttack && newHire == 3);
        int savedFollow = Normalize(0), savedHold = Normalize(1), savedStop = Normalize(2), savedAttack = Normalize(3);
        check("D10 archive/restore keeps explicit 0/1/2/3 verbatim",
              savedFollow == 0 && savedHold == 1 && savedStop == 2 && savedAttack == 3);
        int restored = Normalize(savedFollow); // old archive mode=0: not silently upgraded
        check("D11 old archive mode=0 restores as follow (never silently upgraded to 3)", restored == Follow);
    }

    printf("\n=== MercenaryModePolicyTest: %d passed, %d failed ===\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
