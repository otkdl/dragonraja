#pragma once
// MercenaryMagicPolicy.h -- task-157 (MERC-BUFF-MAGIC).
//
// A hired mercenary is a CHARLIST NPC entity.  Players may cast recovery /
// protection / assistance magic on it exactly like on another player, but a
// mercenary must NEVER become a target of harmful magic (curses 4x, attacks 5x)
// or of the extra 6x group (teleport / summon / ...).  The magic table encodes
// the group in magic_Type / 10:
//     1x recovery   (Healing, GreatHealing, RemoveCurse, ...)
//     2x protection (Protection, Shield, Bless, DragonScale, ...)
//     3x assistance (SpeedUp, EnchantWeapon, PrayPower, ...)
//     4x curses     (never a mercenary target)
//     5x attacks    (never a mercenary target)
//     6x extra      (teleport / summon / ...; keep the original NPC rules)
//
// Pure header so the MapServer gate and offline tests share one policy.
namespace MercenaryMagicPolicy
{
inline bool IsFriendlyMagicType(int nMagicType)
{
    const int nGroup = nMagicType / 10;
    return nGroup == 1 || nGroup == 2 || nGroup == 3;
}
}
