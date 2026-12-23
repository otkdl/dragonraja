#include <cassert>
#include <cstdio>
#include <cstring>
#include <initializer_list>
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

static void TestWorkRateHelpers()
{
    int value = 0;
    // Work skill experience: half-up, zero stays zero, saturates safely.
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
    assert(!ScaleOperationsGoldDrop(1, 1001, value));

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
    // Missing file/keys default every key to 100.
    assert(LoadOperationsRatesFromIni(path, rates));
    assert(rates.experiencePercent == 100 && rates.dropPercent == 100 &&
        rates.goldDropPercent == 100 && rates.workSkillExpPercent == 100 &&
        rates.workSuccessPercent == 100 && rates.workOutputPercent == 100 &&
        rates.workSpeedPercent == 100);

    const WCHAR* keys[] = { L"CombatExperiencePercent", L"NpcDropDrawPercent", L"GoldDropPercent",
        L"WorkSkillExpPercent", L"WorkSuccessPercent", L"WorkOutputPercent", L"WorkSpeedPercent" };
    const WCHAR* values[] = { L"10", L"1000", L"111", L"222", L"333", L"444", L"555" };
    for (int i = 0; i < 7; ++i) assert(WritePrivateProfileStringW(L"Operations", keys[i], values[i], path));
    assert(LoadOperationsRatesFromIni(path, rates));
    assert(rates.experiencePercent == 10 && rates.dropPercent == 1000 &&
        rates.goldDropPercent == 111 && rates.workSkillExpPercent == 222 &&
        rates.workSuccessPercent == 333 && rates.workOutputPercent == 444 &&
        rates.workSpeedPercent == 555);

    // One invalid/missing-value key blocks the entire load without partial commit.
    OperationsRates saved = rates;
    for (const WCHAR* bad : { L"9", L"1001", L"12x", L"-5", L"1.5" }) {
        assert(WritePrivateProfileStringW(L"Operations", L"WorkSpeedPercent", bad, path));
        assert(!LoadOperationsRatesFromIni(path, rates));
        assert(rates.workSpeedPercent == saved.workSpeedPercent && rates.experiencePercent == 10);
    }
    assert(WritePrivateProfileStringW(L"Operations", L"CombatExperiencePercent", L"1000junk", path));
    assert(!LoadOperationsRatesFromIni(path, rates));
    assert(rates.experiencePercent == saved.experiencePercent);

    // Restore all valid and verify loaded JSON keeps legacy names and all seven names.
    for (int i = 0; i < 7; ++i) assert(WritePrivateProfileStringW(L"Operations", keys[i], values[i], path));
    assert(LoadOperationsRatesFromIni(path, rates));
    char json[512] = {};
    assert(BuildOperationsLoadedJson(json, sizeof(json), rates, 4321) > 0);
    assert(std::strstr(json, "\"ProcessId\":4321") != nullptr);
    assert(std::strstr(json, "\"ExperiencePercent\":10") != nullptr);
    assert(std::strstr(json, "\"DropPercent\":1000") != nullptr);
    assert(std::strstr(json, "\"CombatExperiencePercent\":10") != nullptr);
    assert(std::strstr(json, "\"NpcDropDrawPercent\":1000") != nullptr);
    assert(std::strstr(json, "\"GoldDropPercent\":111") != nullptr);
    assert(std::strstr(json, "\"WorkSkillExpPercent\":222") != nullptr);
    assert(std::strstr(json, "\"WorkSuccessPercent\":333") != nullptr);
    assert(std::strstr(json, "\"WorkOutputPercent\":444") != nullptr);
    assert(std::strstr(json, "\"WorkSpeedPercent\":555") != nullptr);
    assert(BuildOperationsLoadedJson(json, 8, rates, 4321) < 0);
    DeleteFileW(path);
    std::puts("OperationsRates defaults/bounds/invalid/helpers/JSON passed");
}

int main()
{
    TestExistingRates();
    TestWorkRateHelpers();
    TestIniAndLoadedJson();
    return 0;
}
