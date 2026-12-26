// MercenaryMagicPolicyTest.cpp -- task-157 (MERC-BUFF-MAGIC) offline policy test.
//
// The MapServer only lets a hired mercenary be targeted by the friendly magic
// groups (1x recovery / 2x protection / 3x assistance).  Attack (5x), curse
// (4x), extra (6x) and unknown groups must never become friendly mercenary
// targets.  This test pins that policy and the two gate hooks in the real
// BattleManager.cpp so a later change cannot silently re-open attack magic on
// mercenaries or close healing again.
#include "../Library/Shared/MercenaryMagicPolicy.h"
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

static int g_failures = 0;
static int g_checks = 0;

static void Expect(bool condition, const char* name)
{
    ++g_checks;
    if (!condition)
    {
        std::printf("FAIL %s\n", name);
        ++g_failures;
    }
    else
    {
        std::printf("PASS %s\n", name);
    }
}

static std::string ReadAll(const char* path)
{
    std::ifstream in(path, std::ios::binary);
    std::ostringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

int main()
{
    using MercenaryMagicPolicy::IsFriendlyMagicType;

    // Friendly groups a player casts on a mercenary.
    Expect(IsFriendlyMagicType(11), "Healing/GreatHeal/RemoveCurse group 1x");
    Expect(IsFriendlyMagicType(21), "Protection/Shield/Bless/DragonScale group 2x");
    Expect(IsFriendlyMagicType(22), "group 22 (Dispel etc.)");
    Expect(IsFriendlyMagicType(23), "group 23 (Complete sanctuary)");
    Expect(IsFriendlyMagicType(31), "SpeedUp group 3x");
    Expect(IsFriendlyMagicType(32), "EnchantWeapon/PrayPower group 3x");
    Expect(IsFriendlyMagicType(33), "MagicAmplify group 3x");
    Expect(IsFriendlyMagicType(34), "Transparency group 3x");
    Expect(IsFriendlyMagicType(35), "Light group 3x");

    // Never a friendly mercenary target: harmful and extra groups.
    Expect(!IsFriendlyMagicType(41), "curse group 41 rejected");
    Expect(!IsFriendlyMagicType(44), "curse group 44 rejected");
    Expect(!IsFriendlyMagicType(46), "freeze curse group 46 rejected");
    Expect(!IsFriendlyMagicType(51), "attack group 51 rejected");
    Expect(!IsFriendlyMagicType(53), "attack group 53 rejected");
    Expect(!IsFriendlyMagicType(54), "attack group 54 rejected");
    Expect(!IsFriendlyMagicType(59), "attack group 59 rejected");
    Expect(!IsFriendlyMagicType(61), "extra teleport/summon group 61 rejected");
    Expect(!IsFriendlyMagicType(64), "extra group 64 rejected");
    Expect(!IsFriendlyMagicType(0), "zero/unknown rejected");
    Expect(!IsFriendlyMagicType(9), "unknown group 9 rejected");
    Expect(!IsFriendlyMagicType(70), "unknown group 70 rejected");

    // Boundary matrix: only 10..39 (with the 1x/2x/3x decades) are accepted.
    for (int t = 0; t < 100; ++t)
    {
        const int group = t / 10;
        const bool expected = (group >= 1 && group <= 3);
        if (IsFriendlyMagicType(t) != expected)
        {
            std::printf("FAIL boundary magic_Type=%d expected=%d\n", t, expected ? 1 : 0);
            ++g_failures;
        }
        ++g_checks;
    }
    Expect(true, "boundary matrix 0..99");

    // Source gates: both the execute-stage FilterMagic and the result-stage
    // FilterPlayerMagicResult must route mercenaries through the policy.
    const std::string bm = ReadAll("../Mapserver/HigherLayers/BattleManager.cpp");
    const std::string effect = ReadAll("../Client/Debug/Effect.cpp");
    Expect(!bm.empty(), "read BattleManager.cpp");
    Expect(!effect.empty(), "read client Effect.cpp");
    Expect(bm.find("MercenaryMagicPolicy::IsFriendlyMagicType(Magic_Ref[nMagic].magic_Type)") != std::string::npos,
        "FilterMagic execute gate uses policy");
    Expect(bm.find("MercenaryIsEntity(pTarget)") != std::string::npos,
        "FilterMagic gate only applies to mercenary entities");
    Expect(bm.find("MercenaryMagicPolicy::IsFriendlyMagicType(nType)") != std::string::npos,
        "FilterPlayerMagicResult gate uses policy");
    Expect(bm.find("IsBugMon(pCaster, pTarget)") != std::string::npos,
        "dead mercenary still rejected by IsBugMon");
    Expect(effect.find("bMercFriendlyTarget") != std::string::npos &&
           effect.find("GmDevMercVisual_IsMercenary(g_GameInfo.lpcharacter)") != std::string::npos &&
           effect.find("nMercMagicType / 10 >= 1 && nMercMagicType / 10 <= 3") != std::string::npos,
        "client only lifts the 2-tile point-blank gate for friendly mercenary targets");

    std::printf("\n%d checks, %d failures\n", g_checks, g_failures);
    return g_failures == 0 ? 0 : 1;
}
