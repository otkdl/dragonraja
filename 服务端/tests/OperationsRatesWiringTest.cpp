#include <cassert>
#include <cstdio>
#include "../Library/Shared/OperationsRates.h"

enum { MAX_SKILLMAIN = 100, SKILL_TAMING = 75 };
static struct { int MotherSkillType; } SkillTbl[MAX_SKILLMAIN];
#include "OperationsRatesWiringProduction.inc"

int main()
{
    SkillTbl[26].MotherSkillType = 8;  // Mining
    SkillTbl[34].MotherSkillType = 11; // Butchering
    SkillTbl[41].MotherSkillType = 11; // Shear
    SkillTbl[43].MotherSkillType = 15; // Blacksmithy
    SkillTbl[65].MotherSkillType = 24; // Snooping (excluded)
    SkillTbl[75].MotherSkillType = 27; // Taming (explicit work)
    SkillTbl[74].MotherSkillType = 26; // Makefire (excluded)
    assert(IsOperationsWorkSkill(26) && IsOperationsWorkSkill(43) && IsOperationsWorkSkill(75));
    assert(!IsOperationsWorkSkill(65) && !IsOperationsWorkSkill(74));
    assert(!IsOperationsWorkSkill(0) && !IsOperationsWorkSkill(-1) && !IsOperationsWorkSkill(MAX_SKILLMAIN));

    // Only non-100 work opts into millisecond deadline/start-gate; 100 keeps old path.
    assert(!OperationsWorkUsesMilliseconds(100));
    assert(OperationsWorkUsesMilliseconds(200) && OperationsWorkUsesMilliseconds(50));

    OperationsRates& rates = CurrentOperationsRates();
    rates.workSuccessPercent = 100;
    assert(ApplyOperationsWorkSuccess(26, 0) == 0);
    assert(ApplyOperationsWorkSuccess(26, 150) == 150); // 100% identity, even legacy >100
    assert(ApplyOperationsWorkSuccess(65, 33) == 33);
    // Butchering/Shear original inclusive r<=hitrate at 100%. h=0 can succeed on r=0.
    assert(OperationsWorkSpecialSuccess(34, 0, 0));
    assert(!OperationsWorkSpecialSuccess(34, 0, 1));
    assert(OperationsWorkSpecialSuccess(41, 50, 50));
    assert(!OperationsWorkSpecialSuccess(41, 50, 51));

    rates.workSuccessPercent = 150;
    // 33*150/100 = 49.5 => half-up 50; strict r<h: r=49 succeeds, r=50 fails.
    assert(ApplyOperationsWorkSuccess(34, 33) == 50);
    assert(OperationsWorkSpecialSuccess(34, 33, 49));
    assert(!OperationsWorkSpecialSuccess(34, 33, 50));
    // Effective 0 (h<=0) fails even at roll 0 (old > bug would allow roll 0 for base 0).
    assert(!OperationsWorkSpecialSuccess(34, 0, 0));
    assert(OperationsWorkSpecialSuccess(41, 1, 1)); // 1.5 rounds up to 2 at 150%
    rates.workSuccessPercent = 50;
    assert(ApplyOperationsWorkSuccess(41, 1) == 1); // round-half-up keeps 1
    assert(OperationsWorkSpecialSuccess(41, 1, 0));
    assert(!OperationsWorkSpecialSuccess(41, 1, 1));

    rates.workOutputPercent = 100;
    assert(ScaleOperationsWorkOutputForSkill(26, 0) == 0);
    assert(ScaleOperationsWorkOutputForSkill(26, 3) == 3);
    rates.workOutputPercent = 150;
    assert(ScaleOperationsWorkOutputForSkill(26, 3) == 5); // 4.5 half-up to 5
    assert(ScaleOperationsWorkOutputForSkill(26, 0) == 0);
    assert(ScaleOperationsWorkOutputForSkill(65, 3) == 3); // non-work untouched
    std::puts("Operations work-skill classifier/identity/strict-roll boundaries passed");
    return 0;
}
