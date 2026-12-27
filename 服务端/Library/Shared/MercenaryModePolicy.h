#pragma once
// MercenaryModePolicy.h -- task-168 (MERC-DEFAULT-MODE).
//
// Single source of truth for the mercenary combat-mode ids, the default and the
// explicit-override / attack-before-follow priority.  Pure inline header shared
// by the MapServer (MercenaryManager.cpp), the client (GmDevMerc.cpp) and the
// offline tests (tools/mercenary/test-merc-mode-default.py + tests/MercenaryModePolicyTest.cpp).
//
// Wire ids are FROZEN (DB rows, admin tool, client protocol, /merc tokens):
//   0 = follow        follow the owner; only assist the owner's target / already
//                     engaged (or attacking the merc) monsters; NEVER starts on
//                     a neutral monster and never pulls a neutral mob.
//   1 = hold          stay in place; never follows; only assists engaged
//                     monsters (existing defensive behaviour; may step to an
//                     already-engaged target as before).
//   2 = stop          full stop: no target, no seek, no follow, no skills,
//                     cancels the current target/path (highest override).
//   3 = attack        UI name "跟随+攻击": the DEFAULT.  While no valid monster
//                     target exists it follows the owner; when a valid target
//                     exists (owner target > engaged/retaliating > active seek
//                     inside AggroRangeTiles) ATTACK takes priority over follow.
//                     Monsters only - never PvP / friendly / NPC / other merc.
//
// Explicit-override priority (highest first):
//     stop(2) > hold(1) > follow(0) > follow+attack(3, default automatic layer)
// Every mode is an explicit user choice once stored (DB mode 0..3): the server
// never rewrites a valid stored mode (archive / dismiss / death / revive keep
// it).  Only a brand-new mercenary row (new hire / fresh table default) gets
// Default (3).  Old stored 0 ("follow") is indistinguishable from an explicit
// old choice, so it is preserved as 0 - never silently upgraded.
namespace MercenaryModePolicy
{
enum Mode
{
    Follow = 0,
    Hold = 1,
    Stop = 2,
    FollowAttack = 3,
    Default = FollowAttack
};

// Valid stored/explicit values are exactly 0..3 (old "attack" id 3 is kept).
inline bool IsValid(int mode) { return mode >= Follow && mode <= FollowAttack; }

// Out-of-range values (broken legacy DB rows / unknown input) fall back to the
// new default; valid old rows are NEVER upgraded (0/1/2 stay as stored).
inline int Normalize(int mode) { return IsValid(mode) ? mode : Default; }

// stop short-circuits before target search: no target, no movement, no skills.
inline bool StopsAll(int mode) { return Normalize(mode) == Stop; }

// Target evaluation happens for every mode except Stop.  Hold only sees
// already-engaged targets; Follow/FollowAttack also see the owner's target.
inline bool AllowsTarget(int mode) { return Normalize(mode) != Stop; }

// Active seek is only the default FollowAttack (old "attack").  Follow/Hold
// never pull a neutral monster.
inline bool AllowsActiveSeek(int mode) { return Normalize(mode) == FollowAttack; }

// With no target: Follow and FollowAttack go back to following.  Hold stays
// put, Stop is halted.
inline bool FollowsWhenNoTarget(int mode)
{
    const int m = Normalize(mode);
    return m == Follow || m == FollowAttack;
}

// When a valid target exists, attacking takes priority over following for
// every mode that reaches target evaluation (Stop never receives a target).
// Hold keeps its position unless it has an engaged target to assist;
// Follow/FollowAttack close in and attack.  This is the
// "有目标攻击优先于跟随，无目标回跟随" rule.
inline bool AttackBeforeFollowWhenTarget() { return true; }

// Explicit override order exposed for docs/tests: Stop > Hold > Follow > auto.
inline int OverridePriority(int mode)
{
    switch (Normalize(mode))
    {
    case Stop: return 4;
    case Hold: return 3;
    case Follow: return 2;
    default: return 1; // FollowAttack = default automatic layer
    }
}
} // namespace MercenaryModePolicy
