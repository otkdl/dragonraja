// task-152 offline unit test for the mercenary owner-stance rule.
// Includes the real worktree header (GmDevMercVisual.h) and exercises the pure
// helper GmDevMercBaseStanceIsBattle() used by OwnerInBattle().
//   mode: 0 Follow, 1 Hold, 2 Stop, 3 Attack
//   GetBattlePeace(): 0 peace, 1 battle, 2 PK   (peacests is normalised: 0 or 1; PK => 1)
#include <stdio.h>
#include "GmDevMercVisual.h"

int main()
{
    const char *mname[4] = {"Follow", "Hold", "Stop", "Attack"};
    const char *bname[3] = {"peace", "battle", "PK"};
    int fail = 0, total = 0;
    printf("MERC-ANIM-NATIVE task-152 owner stance rule (GmDevMercBaseStanceIsBattle)\n");
    printf("rule: Follow/Hold/Stop mirror owner peace/battle/PK; Attack = battle stance in every owner state\n\n");
    printf("%-7s %-8s %-8s %-10s %-10s %s\n", "mode", "owner", "peacests", "got", "expected", "check");
    for (int mode = 0; mode < 4; ++mode)
    {
        for (int bp = 0; bp < 3; ++bp)
        {
            const int peacests = (bp == 0) ? 0 : 1; // SettingBasicAction: 0->0, battle(1)/PK(2)->1
            const int got = GmDevMercBaseStanceIsBattle(mode, bp, peacests);
            const int exp = (mode == 3 || bp != 0) ? 1 : 0;
            ++total;
            if (got != exp) ++fail;
            printf("%-7s %-8s %-8d %-10s %-10s %s\n", mname[mode], bname[bp], peacests,
                   got ? "battle" : "peace", exp ? "battle" : "peace", got == exp ? "OK" : "FAIL");
        }
    }
    // Defensive: PK (GetBattlePeace()==2) must be battle even if Hero->peacests were stale 0.
    for (int mode = 0; mode < 4; ++mode)
    {
        const int got = GmDevMercBaseStanceIsBattle(mode, 2, 0);
        ++total;
        if (got != 1) ++fail;
#if defined(_MSC_VER)
        printf("stale-peacests PK  mode=%-6s -> %-6s %s\n", mname[mode], got ? "battle" : "peace", got == 1 ? "OK" : "FAIL");
#endif
    }
    printf("\nRESULT: %s (%d/%d checks passed)\n", fail ? "FAIL" : "PASS", total - fail, total);
    return fail ? 1 : 0;
}
