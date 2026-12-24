// Task-73 integration smoke test for the real InitializeOperationsRates() path:
// reads MapServer.ini beside this exe, validates key-specific bounds, writes
// operations-loaded.json. Run in separate valid/invalid directories.
#include <cstdio>
#include <cstring>
#include "../Library/Shared/OperationsRates.h"

int main(int argc, char** argv)
{
    const bool expectOk = !(argc > 1 && std::strcmp(argv[1], "invalid") == 0);
    const bool ok = InitializeOperationsRates();
    const OperationsRates& r = CurrentOperationsRates();
    std::printf("init=%d expected=%d error=%s combat=%d drop=%d gold=%d workExp=%d workSuccess=%d workOutput=%d workSpeed=%d cap=%d reported=%d\n",
                ok ? 1 : 0, expectOk ? 1 : 0, OperationsRatesLastError(),
                r.experiencePercent, r.dropPercent, r.goldDropPercent, r.workSkillExpPercent,
                r.workSuccessPercent, r.workOutputPercent, r.workSpeedPercent, r.dropDrawsSafetyCap,
                r.reported ? 1 : 0);
    if (expectOk)
    {
        if (!ok) return 1;
        if (r.experiencePercent != 10000 || r.dropPercent != 10000 || r.goldDropPercent != 10000) return 2;
        if (r.workSkillExpPercent != 1000 || r.workSuccessPercent != 1000 ||
            r.workOutputPercent != 1000 || r.workSpeedPercent != 1000) return 3;
        if (r.dropDrawsSafetyCap != 0) return 4;
        if (!r.reported) return 5;
        return 0;
    }
    if (ok) return 10;
    if (std::strstr(OperationsRatesLastError(), "WorkSkillExpPercent") == nullptr) return 11;
    return 0;
}
