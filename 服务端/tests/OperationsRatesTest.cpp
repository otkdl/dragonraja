#include <cassert>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
#include "../Library/Shared/OperationsRates.h"

static void TestExistingRates()
{
    int output = 0;
    assert(ParseOperationsPercent(L"100", output) && output == 100);
    assert(ParseOperationsPercent(L"10", output) && output == 10);
    assert(ParseOperationsPercent(L"1000", output) && output == 1000);
    assert(!ParseOperationsPercent(L"100junk", output));
    assert(!ParseOperationsPercent(L"99999999999999", output));
    assert(!ParseOperationsPercent(L"0", output));
    assert(!ParseOperationsPercent(L"9", output));
    assert(!ParseOperationsPercent(L"1001", output));
    assert(!ParseOperationsPercent(L"-100", output));
    assert(!ParseOperationsPercent(L"", output));
    assert(!ParseOperationsPercent(L" 100", output));
    assert(ScaleOperationsExperience(123, 100, output) && output == 123);
    assert(ScaleOperationsExperience(123, 200, output) && output == 246);
    assert(ScaleOperationsExperience(11.5, 150, output) && output == 17);
    assert(!ScaleOperationsExperience(INT_MAX, 200, output));
    assert(!ScaleOperationsExperience(std::numeric_limits<double>::quiet_NaN(), 100, output));
    assert(!ScaleOperationsExperience(-1, 100, output));
    assert(ScaleOperationsDraws(3, 100, 0, output) && output == 3);
    assert(ScaleOperationsDraws(3, 200, 99, output) && output == 6);
    assert(ScaleOperationsDraws(0, 200, 0, output) && output == 0);
    int total = 0;
    for (int random = 0; random < 100; ++random) {
        assert(ScaleOperationsDraws(3, 150, random, output));
        total += output;
    }
    assert(total == 450);
    assert(!ScaleOperationsDraws(INT_MAX, 1000, 99, output));
}

static void TestPerKeyPercentBounds()
{
    int output = 0;
    assert(OperationsRateMaxPercentForKey(L"CombatExperiencePercent") == 10000);
    assert(OperationsRateMaxPercentForKey(L"NpcDropDrawPercent") == 10000);
    assert(OperationsRateMaxPercentForKey(L"GoldDropPercent") == 10000);
    assert(OperationsRateMaxPercentForKey(L"WorkSkillExpPercent") == 1000);
    assert(OperationsRateMaxPercentForKey(L"WorkSuccessPercent") == 1000);
    assert(OperationsRateMaxPercentForKey(L"WorkOutputPercent") == 1000);
    assert(OperationsRateMaxPercentForKey(L"WorkSpeedPercent") == 1000);

    // Key-specific parser: 10000 is valid only for the three combat/drop/gold keys.
    assert(ParseOperationsPercentWithMax(L"10000", output, 10000) && output == 10000);
    assert(ParseOperationsPercentWithMax(L"1000", output, 10000) && output == 1000);
    assert(!ParseOperationsPercentWithMax(L"10001", output, 10000));
    assert(!ParseOperationsPercentWithMax(L"9", output, 10000));
    assert(ParseOperationsPercentWithMax(L"1000", output, 1000) && output == 1000);
    assert(!ParseOperationsPercentWithMax(L"1001", output, 1000));
    assert(!ParseOperationsPercent(L"10000", output)); // legacy generic overload remains 1000

    // Scaling: combat exp/draws/gold allow 10000; work output stays at 1000.
    assert(ScaleOperationsExperience(123, 10000, output) && output == 12300);
    assert(!ScaleOperationsExperience(123, 10001, output));
    assert(ScaleOperationsExperience(INT_MAX, 100, output) && output == INT_MAX);
    assert(!ScaleOperationsExperience(INT_MAX, 101, output));
    assert(ScaleOperationsDraws(3, 10000, 99, output) && output == 300);
    assert(!ScaleOperationsDraws(3, 10001, 99, output));
    assert(ScaleOperationsGoldDrop(3, 10000, output) && output == 300);
    assert(ScaleOperationsGoldDrop(INT_MAX, 10000, output) && output == INT_MAX); // saturated, no wrap/negative
    assert(!ScaleOperationsGoldDrop(3, 10001, output));
    assert(ScaleOperationsWorkOutput(3, 1000, output) && output == 30);
    assert(!ScaleOperationsWorkOutput(3, 1001, output));
    assert(!ScaleOperationsWorkOutput(3, 10000, output));
    assert(ScaleOperationsWorkOutput(INT_MAX, 1000, output) && output == INT_MAX);
}

static void TestDrawSafetyCap()
{
    int draws = 0;
    unsigned long long expected = 0;
    bool capped = false;
    assert(ScaleOperationsDrawsWithSafetyCap(101, 10000, 99, 10000, draws, expected, capped));
    assert(expected == 10100 && capped && draws == 10000);          // 101*100 = 10100 > cap
    assert(ScaleOperationsDrawsWithSafetyCap(100, 10000, 0, 10000, draws, expected, capped));
    assert(expected == 10000 && !capped && draws == 10000);        // exactly at cap is not capped
    assert(ScaleOperationsDrawsWithSafetyCap(101, 10000, 99, 0, draws, expected, capped));
    assert(expected == 10100 && !capped && draws == 10100);        // 0 disables
    assert(ScaleOperationsDrawsWithSafetyCap(INT_MAX, 10000, 0, 10000, draws, expected, capped));
    assert(capped && draws == 10000);                              // huge expected capped, no error
    assert(!ScaleOperationsDrawsWithSafetyCap(INT_MAX, 10000, 0, 0, draws, expected, capped)); // no cap, cannot fit int
    assert(!ScaleOperationsDrawsWithSafetyCap(3, 10001, 0, 10000, draws, expected, capped));
    assert(!ScaleOperationsDrawsWithSafetyCap(3, 100, 0, -1, draws, expected, capped));
}

static void TestExperienceSplitMath()
{
    unsigned long long total = 0, over = 0;
    assert(ScaleOperationsExperienceTotal(123.0, 10000, total, over));
    assert(total == 12300 && over == 0);
    assert(ScaleOperationsExperienceTotal(123.0, 100, total, over) && total == 123 && over == 0);
    assert(ScaleOperationsExperienceTotal(50000000.0, 10000, total, over));
    assert(total == 0xFFFFFFFFULL && over > 0);                    // total exceeds MAXDWORD: cap + discard
    assert(!ScaleOperationsExperienceTotal(-1.0, 10000, total, over));
    assert(!ScaleOperationsExperienceTotal(123.0, 10001, total, over));
    assert(!ScaleOperationsExperienceTotal(std::numeric_limits<double>::quiet_NaN(), 100, total, over));

    // Synthetic level table mirroring NPC_Lev_Ref.nMaxExp/minExp and the real
    // LevelUpAbility contract (level++, Exp=minExp[newLevel]).
    struct Level { int nMaxExp; int nMinExp; };
    const Level levels[4] = { {100, 0}, {200, 0}, {300, 0}, {400, 0} };
    unsigned long exp = 0;
    int level = 0;
    auto onLevelUp = [&]() -> bool {
        if (level < 0 || level >= 3) return false;
        if (exp <= static_cast<unsigned long>(levels[level].nMaxExp)) return false;
        ++level;
        exp = static_cast<unsigned long>(levels[level].nMinExp);
        return true;
    };

    // Normal single-level-crossing amount: one level, remainder carried to next level.
    exp = 0; level = 0;
    OperationsExperienceAwardResult r = ApplyOperationsExperienceChunks(350, exp, level, 3, levels, onLevelUp);
    assert(r.chunks == 3 && r.levelUps == 2 && r.awarded == 350 && r.discarded == 0);
    assert(level == 2 && exp == 48);

    // Exactly reaching the next boundary triggers one level-up, no loss.
    exp = 0; level = 0;
    r = ApplyOperationsExperienceChunks(101, exp, level, 3, levels, onLevelUp);
    assert(r.chunks == 1 && r.levelUps == 1 && r.awarded == 101 && r.discarded == 0);
    assert(level == 1 && exp == 0);

    // Below boundary: identical to a normal IncExperience call.
    exp = 10; level = 0;
    r = ApplyOperationsExperienceChunks(40, exp, level, 3, levels, onLevelUp);
    assert(r.chunks == 1 && r.levelUps == 0 && r.awarded == 40 && r.discarded == 0);
    assert(level == 0 && exp == 50);

    // Full/max level: all remaining experience is discarded; no wrap/negative.
    exp = 0; level = 0;
    r = ApplyOperationsExperienceChunks(1000, exp, level, 3, levels, onLevelUp);
    assert(r.levelUps == 3 && r.awarded == 603 && r.discarded == 397);
    assert(level == 3 && exp == 0);

    // Already at max level: nothing is applied, everything is discarded.
    exp = 0; level = 3;
    r = ApplyOperationsExperienceChunks(5000, exp, level, 3, levels, onLevelUp);
    assert(r.chunks == 0 && r.levelUps == 0 && r.awarded == 0 && r.discarded == 5000);
    assert(level == 3 && exp == 0);
}

static void TestWorkRateHelpers()
{
    int value = 0;
    // Work skill experience: half-up, zero stays zero, saturates safely; max 1000.
    assert(ScaleOperationsWorkSkillExperience(123, 100, value) && value == 123);
    assert(ScaleOperationsWorkSkillExperience(123, 200, value) && value == 246);
    assert(ScaleOperationsWorkSkillExperience(123, 50, value) && value == 62);
    assert(ScaleOperationsWorkSkillExperience(123, 150, value) && value == 185);
    assert(ScaleOperationsWorkSkillExperience(1, 50, value) && value == 1);
    assert(ScaleOperationsWorkSkillExperience(1, 10, value) && value == 0);
    assert(ScaleOperationsWorkSkillExperience(0, 1000, value) && value == 0);
    assert(ScaleOperationsWorkSkillExperience(INT_MAX, 1000, value) && value == INT_MAX);
    assert(!ScaleOperationsWorkSkillExperience(-1, 100, value));
    assert(!ScaleOperationsWorkSkillExperience(1, 9, value));
    assert(!ScaleOperationsWorkSkillExperience(1, 1001, value));

    // Work success: half-up and clamped to 0..100; 100% identity is done by callers.
    assert(ScaleOperationsWorkSuccess(55, 150, value) && value == 83);
    assert(ScaleOperationsWorkSuccess(55, 50, value) && value == 28);
    assert(ScaleOperationsWorkSuccess(1, 50, value) && value == 1);
    assert(ScaleOperationsWorkSuccess(1, 10, value) && value == 0);
    assert(ScaleOperationsWorkSuccess(100, 1000, value) && value == 100);
    assert(ScaleOperationsWorkSuccess(150, 100, value) && value == 100);
    assert(!ScaleOperationsWorkSuccess(-1, 100, value));
    assert(!ScaleOperationsWorkSuccess(10, 9, value));
    assert(!ScaleOperationsWorkSuccess(10, 1001, value));

    // Output/gold: positive values have minimum 1; zero stays zero; saturates.
    assert(ScaleOperationsWorkOutput(3, 100, value) && value == 3);
    assert(ScaleOperationsWorkOutput(3, 200, value) && value == 6);
    assert(ScaleOperationsWorkOutput(3, 50, value) && value == 2);
    assert(ScaleOperationsWorkOutput(1, 10, value) && value == 1);
    assert(ScaleOperationsWorkOutput(0, 1000, value) && value == 0);
    assert(ScaleOperationsWorkOutput(INT_MAX, 1000, value) && value == INT_MAX);
    assert(!ScaleOperationsWorkOutput(-5, 100, value));
    assert(ScaleOperationsGoldDrop(3, 100, value) && value == 3);
    assert(ScaleOperationsGoldDrop(3, 200, value) && value == 6);
    assert(ScaleOperationsGoldDrop(1, 10, value) && value == 1);
    assert(ScaleOperationsGoldDrop(0, 200, value) && value == 0);
    assert(ScaleOperationsGoldDrop(INT_MAX, 1000, value) && value == INT_MAX);
    assert(ScaleOperationsGoldDrop(1, 1001, value) && value == 10); // newly allowed (round half-up)
    assert(!ScaleOperationsGoldDrop(1, 10001, value));

    // Work speed: base is Time_judge/10 seconds; result is ms and min 100ms.
    unsigned long long delay = 0;
    assert(ScaleOperationsWorkDelayMs(1, 100, delay) && delay == 1000);
    assert(ScaleOperationsWorkDelayMs(1, 200, delay) && delay == 500);
    assert(ScaleOperationsWorkDelayMs(1, 50, delay) && delay == 2000);
    assert(ScaleOperationsWorkDelayMs(2, 150, delay) && delay == 1333);
    assert(ScaleOperationsWorkDelayMs(1, 10, delay) && delay == 10000);
    assert(ScaleOperationsWorkDelayMs(1, 1000, delay) && delay == 100);
    assert(ScaleOperationsWorkDelayMs(0, 100, delay) && delay == 100);
    assert(!ScaleOperationsWorkDelayMs(-1, 100, delay));
    assert(!ScaleOperationsWorkDelayMs(1, 9, delay));
    assert(!ScaleOperationsWorkDelayMs(1, 1001, delay));
    assert(ScaleOperationsWorkDurationMs(2000, 100, delay) && delay == 2000);
    assert(ScaleOperationsWorkDurationMs(2000, 200, delay) && delay == 1000);
    assert(ScaleOperationsWorkDurationMs(2000, 50, delay) && delay == 4000);
    assert(ScaleOperationsWorkDurationMs(2000, 150, delay) && delay == 1333);
    assert(ScaleOperationsWorkDurationMs(2000, 1000, delay) && delay == 200);
    assert(!ScaleOperationsWorkDurationMs(2000, 9, delay));
    assert(!ScaleOperationsWorkDurationMs(2000, 1001, delay));
}

static void TestIniAndLoadedJson()
{
    WCHAR directory[MAX_PATH] = {};
    WCHAR path[MAX_PATH] = {};
    assert(GetTempPathW(MAX_PATH, directory) > 0);
    assert(swprintf_s(path, L"%soperations-rates-test-%lu.ini", directory,
        static_cast<unsigned long>(GetCurrentProcessId())) > 0);
    DeleteFileW(path);

    OperationsRates rates;
    // Missing file/keys default every rate to 100 and safety cap to 10000.
    char error[192] = {};
    assert(LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
    assert(rates.experiencePercent == 100 && rates.dropPercent == 100 &&
        rates.goldDropPercent == 100 && rates.workSkillExpPercent == 100 &&
        rates.workSuccessPercent == 100 && rates.workOutputPercent == 100 &&
        rates.workSpeedPercent == 100);
    assert(rates.dropDrawsSafetyCap == 10000);

    const WCHAR* keys[] = { L"CombatExperiencePercent", L"NpcDropDrawPercent", L"GoldDropPercent",
        L"WorkSkillExpPercent", L"WorkSuccessPercent", L"WorkOutputPercent", L"WorkSpeedPercent" };
    const WCHAR* values[] = { L"10", L"1000", L"111", L"222", L"333", L"444", L"555" };
    for (int i = 0; i < 7; ++i) assert(WritePrivateProfileStringW(L"Operations", keys[i], values[i], path));
    assert(LoadOperationsRatesFromIni(path, rates));
    assert(rates.experiencePercent == 10 && rates.dropPercent == 1000 &&
        rates.goldDropPercent == 111 && rates.workSkillExpPercent == 222 &&
        rates.workSuccessPercent == 333 && rates.workOutputPercent == 444 &&
        rates.workSpeedPercent == 555);
    assert(rates.dropDrawsSafetyCap == 10000); // default when omitted

    // New 100x bounds: the three combat/drop/gold keys accept 10000; work keys cap at 1000.
    const WCHAR* newValues[] = { L"10000", L"10000", L"10000", L"1000", L"1000", L"1000", L"1000" };
    for (int i = 0; i < 7; ++i) assert(WritePrivateProfileStringW(L"Operations", keys[i], newValues[i], path));
    assert(LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
    assert(rates.experiencePercent == 10000 && rates.dropPercent == 10000 && rates.goldDropPercent == 10000);
    assert(rates.workSkillExpPercent == 1000 && rates.workSuccessPercent == 1000 &&
        rates.workOutputPercent == 1000 && rates.workSpeedPercent == 1000);
    assert(rates.dropDrawsSafetyCap == 10000);

    // One invalid/missing-value key blocks the entire load without partial commit, and names the key.
    OperationsRates saved = rates;
    const WCHAR* badWork[] = { L"9", L"1001", L"10000", L"12x", L"-5", L"1.5" };
    for (const WCHAR* bad : badWork) {
        error[0] = 0;
        assert(WritePrivateProfileStringW(L"Operations", L"WorkSkillExpPercent", bad, path));
        assert(!LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
        assert(std::strstr(error, "WorkSkillExpPercent") != nullptr);
        assert(rates.workSkillExpPercent == saved.workSkillExpPercent && rates.experiencePercent == 10000);
    }
    // Three combat keys reject 10001 / 99999 and name the key.
    const WCHAR* badCombatKeys[] = { L"CombatExperiencePercent", L"NpcDropDrawPercent", L"GoldDropPercent" };
    const char* badCombatNames[] = { "CombatExperiencePercent", "NpcDropDrawPercent", "GoldDropPercent" };
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) assert(WritePrivateProfileStringW(L"Operations", badCombatKeys[j], L"10000", path));
        assert(WritePrivateProfileStringW(L"Operations", badCombatKeys[i], L"10001", path));
        error[0] = 0;
        assert(!LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
        assert(std::strstr(error, badCombatNames[i]) != nullptr);
    }
    // Fix the three combat keys; verify legacy 1000 still works for all seven.
    for (int i = 0; i < 3; ++i) assert(WritePrivateProfileStringW(L"Operations", badCombatKeys[i], L"1000", path));
    assert(WritePrivateProfileStringW(L"Operations", L"WorkSkillExpPercent", L"1000", path));
    assert(LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
    assert(rates.experiencePercent == 1000 && rates.dropPercent == 1000 && rates.goldDropPercent == 1000 &&
        rates.workSkillExpPercent == 1000);

    // DropDrawsSafetyCap: explicit 0 disables; invalid values block load and name the key.
    assert(WritePrivateProfileStringW(L"Operations", L"DropDrawsSafetyCap", L"0", path));
    assert(LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
    assert(rates.dropDrawsSafetyCap == 0);
    const WCHAR* badCaps[] = { L"-1", L"abc", L"1.5", L"2147483648", L"" };
    for (const WCHAR* bad : badCaps) {
        assert(WritePrivateProfileStringW(L"Operations", L"DropDrawsSafetyCap", bad, path));
        error[0] = 0;
        assert(!LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
        assert(std::strstr(error, "DropDrawsSafetyCap") != nullptr);
        assert(rates.dropDrawsSafetyCap == 0); // unchanged on failed load
    }
    assert(WritePrivateProfileStringW(L"Operations", L"DropDrawsSafetyCap", L"25000", path));
    assert(LoadOperationsRatesFromIni(path, rates, error, sizeof(error)));
    assert(rates.dropDrawsSafetyCap == 25000);

    // Restore 10000 values and verify loaded JSON keeps legacy names, new names and safety cap.
    for (int i = 0; i < 7; ++i) assert(WritePrivateProfileStringW(L"Operations", keys[i], newValues[i], path));
    assert(WritePrivateProfileStringW(L"Operations", L"DropDrawsSafetyCap", L"10000", path));
    assert(LoadOperationsRatesFromIni(path, rates));
    char json[640] = {};
    assert(BuildOperationsLoadedJson(json, sizeof(json), rates, 4321) > 0);
    assert(std::strstr(json, "\"ProcessId\":4321") != nullptr);
    assert(std::strstr(json, "\"CombatExperiencePercent\":10000") != nullptr);
    assert(std::strstr(json, "\"NpcDropDrawPercent\":10000") != nullptr);
    assert(std::strstr(json, "\"GoldDropPercent\":10000") != nullptr);
    assert(std::strstr(json, "\"WorkSkillExpPercent\":1000") != nullptr);
    assert(std::strstr(json, "\"WorkSuccessPercent\":1000") != nullptr);
    assert(std::strstr(json, "\"WorkOutputPercent\":1000") != nullptr);
    assert(std::strstr(json, "\"WorkSpeedPercent\":1000") != nullptr);
    assert(std::strstr(json, "\"DropDrawsSafetyCap\":10000") != nullptr);
    assert(std::strstr(json, "\"ExperiencePercent\":10000") != nullptr);
    assert(std::strstr(json, "\"DropPercent\":10000") != nullptr);
    assert(BuildOperationsLoadedJson(json, 8, rates, 4321) < 0);
    DeleteFileW(path);
    std::puts("OperationsRates defaults/bounds/invalid/helpers/JSON/split/safety-cap passed");
}

int main()
{
    TestExistingRates();
    TestPerKeyPercentBounds();
    TestDrawSafetyCap();
    TestExperienceSplitMath();
    TestWorkRateHelpers();
    TestIniAndLoadedJson();
    return 0;
}
