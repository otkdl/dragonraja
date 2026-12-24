#pragma once
#include <winsock2.h>
#include <windows.h>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

static const int OPERATIONS_RATES_MIN_PERCENT = 10;
static const int OPERATIONS_RATES_DEFAULT_PERCENT = 100;
static const int OPERATIONS_RATES_COMBAT_MAX_PERCENT = 10000; // experience / npc drop draws / gold
static const int OPERATIONS_RATES_WORK_MAX_PERCENT = 1000;    // four work-skill keys
static const int OPERATIONS_RATES_DEFAULT_DROP_DRAWS_SAFETY_CAP = 10000;

struct OperationsRates {
    int experiencePercent = 100;   // CombatExperiencePercent (10..10000)
    int dropPercent = 100;         // NpcDropDrawPercent (10..10000)
    int goldDropPercent = 100;     // GoldDropPercent (10..10000)
    int workSkillExpPercent = 100; // 10..1000
    int workSuccessPercent = 100;  // 10..1000
    int workOutputPercent = 100;   // 10..1000
    int workSpeedPercent = 100;    // 10..1000
    int dropDrawsSafetyCap = OPERATIONS_RATES_DEFAULT_DROP_DRAWS_SAFETY_CAP; // 0 = disabled
    bool initialized = false;
    bool reported = false;
};

inline OperationsRates& CurrentOperationsRates()
{
    static OperationsRates rates;
    return rates;
}

// Key-specific limits: only combat experience, NPC drop draws and gold are 10..10000;
// all four work-skill keys remain 10..1000.
inline int OperationsRateMaxPercentForKey(const WCHAR* key)
{
    if (!key) return OPERATIONS_RATES_WORK_MAX_PERCENT;
    if (wcscmp(key, L"CombatExperiencePercent") == 0 ||
        wcscmp(key, L"NpcDropDrawPercent") == 0 ||
        wcscmp(key, L"GoldDropPercent") == 0)
        return OPERATIONS_RATES_COMBAT_MAX_PERCENT;
    return OPERATIONS_RATES_WORK_MAX_PERCENT;
}

inline bool ParseOperationsPercentWithMax(const WCHAR* value, int& percent, int maxPercent)
{
    if (!value || !*value) return false;
    if (maxPercent < OPERATIONS_RATES_MIN_PERCENT) maxPercent = OPERATIONS_RATES_MIN_PERCENT;
    for (const WCHAR* cursor = value; *cursor; ++cursor) if (*cursor < L'0' || *cursor > L'9') return false;
    errno = 0;
    WCHAR* end = NULL;
    const long parsed = wcstol(value, &end, 10);
    if (errno == ERANGE || !end || *end || parsed < OPERATIONS_RATES_MIN_PERCENT || parsed > maxPercent) return false;
    percent = static_cast<int>(parsed);
    return true;
}

// Backwards-compatible generic parser: keeps the legacy work-skill ceiling (1000).
inline bool ParseOperationsPercent(const WCHAR* value, int& percent)
{
    return ParseOperationsPercentWithMax(value, percent, OPERATIONS_RATES_WORK_MAX_PERCENT);
}

// Optional safety cap: 0 disables, any non-negative integer up to INT_MAX enables.
inline bool ParseOperationsNonNegativeInt(const WCHAR* value, int& parsedValue)
{
    if (!value || !*value) return false;
    for (const WCHAR* cursor = value; *cursor; ++cursor) if (*cursor < L'0' || *cursor > L'9') return false;
    errno = 0;
    WCHAR* end = NULL;
    const long long parsed = wcstoll(value, &end, 10);
    if (errno == ERANGE || !end || *end || parsed < 0 || parsed > INT_MAX) return false;
    parsedValue = static_cast<int>(parsed);
    return true;
}

inline bool ScaleOperationsExperience(double base, int percent, int& awarded)
{
    const double value = base * percent / 100.0;
    if (percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_COMBAT_MAX_PERCENT ||
        !std::isfinite(value) || base < 0 || value < 0 || value > INT_MAX) return false;
    awarded = static_cast<int>(value);
    return true;
}

// R-15: split a large scaled combat-experience total into safe chunks. The
// returned total is capped at MAXDWORD (UINT_MAX); any excess above that is
// reported separately as discarded. Call ApplyOperationsExperienceChunks()
// with the character's real level table to award it level by level.
inline bool ScaleOperationsExperienceTotal(double base, int percent,
                                           unsigned long long& total,
                                           unsigned long long& discardedOverMaxDword)
{
    total = 0;
    discardedOverMaxDword = 0;
    if (percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_COMBAT_MAX_PERCENT ||
        !std::isfinite(base) || base < 0) return false;
    const double value = base * percent / 100.0;
    if (!std::isfinite(value) || value < 0) return false;
    const double maxDword = static_cast<double>(0xFFFFFFFFULL);
    if (value > maxDword)
    {
        total = 0xFFFFFFFFULL;
        discardedOverMaxDword = static_cast<unsigned long long>(value - maxDword);
    }
    else
    {
        total = static_cast<unsigned long long>(value);
    }
    return true;
}

struct OperationsExperienceAwardResult {
    int chunks = 0;
    int levelUps = 0;
    unsigned long long awarded = 0;
    unsigned long long discarded = 0;
};

// R-15 game-flow helper. Adds the total in chunks that exactly reach the next
// level boundary, invoking the real level-up callback after each chunk so the
// existing level-up messages/log/save run per level. Remaining experience at
// MAX_EXP_LEVEL is discarded; the character's Exp never wraps/goes negative.
// The callback must update exp/level (the production callback is isLevelUp()).
template<class LevelTable, class LevelUpFn>
inline OperationsExperienceAwardResult ApplyOperationsExperienceChunks(
    unsigned long long total,
    unsigned long& exp,
    int& level,
    int maxLevel,
    const LevelTable& levels,
    LevelUpFn onLevelUp)
{
    OperationsExperienceAwardResult result;
    unsigned long long remaining = total;
    while (remaining > 0)
    {
        if (level < 0 || level >= maxLevel)
        {
            result.discarded += remaining;
            break;
        }
        const unsigned long long maxExp = static_cast<unsigned long long>(levels[level].nMaxExp);
        if (static_cast<unsigned long long>(exp) > maxExp)
        {
            const int beforeLevel = level;
            const unsigned long beforeExp = exp;
            if (!onLevelUp() || level == beforeLevel || exp == beforeExp)
            {
                result.discarded += remaining;
                break;
            }
            ++result.levelUps;
            continue;
        }
        const unsigned long long need = maxExp - static_cast<unsigned long long>(exp) + 1ULL;
        unsigned long long chunk = remaining < need ? remaining : need;
        if (chunk > static_cast<unsigned long long>(INT_MAX)) chunk = static_cast<unsigned long long>(INT_MAX);
        const unsigned long long newExp = static_cast<unsigned long long>(exp) + chunk;
        exp = newExp > maxExp ? static_cast<unsigned long>(maxExp + 1ULL) : static_cast<unsigned long>(newExp);
        remaining -= chunk;
        result.awarded += chunk;
        ++result.chunks;
        if (static_cast<unsigned long long>(exp) > maxExp)
        {
            const int beforeLevel = level;
            const unsigned long beforeExp = exp;
            if (onLevelUp() && level != beforeLevel && exp != beforeExp)
            {
                ++result.levelUps;
            }
            else
            {
                // Could not complete the level-up: keep the already-applied part
                // accounted for and discard the rest without wrapping.
                result.discarded += remaining;
                break;
            }
        }
    }
    return result;
}

// An integer number of full draws plus one Bernoulli draw preserves expected count.
// At 1x no extra random number is consumed by the caller.
inline bool ScaleOperationsDraws(int base, int percent, int randomPercent, int& draws)
{
    if (base < 0 || percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_COMBAT_MAX_PERCENT ||
        randomPercent < 0 || randomPercent >= 100) return false;
    const __int64 hundredths = static_cast<__int64>(base) * percent;
    const __int64 scaled = hundredths / 100 + (randomPercent < hundredths % 100 ? 1 : 0);
    if (scaled > INT_MAX) return false;
    draws = static_cast<int>(scaled);
    return true;
}

// R-16: same draw scaling, but with the optional per-kill safety cap applied
// to the expected count in 64-bit before converting to int. 0 disables the cap.
inline bool ScaleOperationsDrawsWithSafetyCap(int base, int percent, int randomPercent,
                                              int safetyCap, int& draws,
                                              unsigned long long& expectedDraws,
                                              bool& capped)
{
    draws = 0;
    expectedDraws = 0;
    capped = false;
    if (base < 0 || percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_COMBAT_MAX_PERCENT ||
        randomPercent < 0 || randomPercent >= 100 || safetyCap < 0) return false;
    const __int64 hundredths = static_cast<__int64>(base) * percent;
    const __int64 scaled = hundredths / 100 + (randomPercent < hundredths % 100 ? 1 : 0);
    if (scaled < 0) return false;
    expectedDraws = static_cast<unsigned long long>(scaled);
    if (safetyCap > 0 && scaled > static_cast<__int64>(safetyCap))
    {
        capped = true;
        draws = safetyCap;
        return true;
    }
    if (scaled > INT_MAX) return false; // cap disabled/too large for an int draw loop
    draws = static_cast<int>(scaled);
    return true;
}

inline bool ScaleOperationsWorkSkillExperience(int base, int percent, int& awarded)
{
    if (base < 0 || percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_WORK_MAX_PERCENT) return false;
    __int64 scaled = (static_cast<__int64>(base) * percent + 50) / 100;
    if (scaled > INT_MAX) scaled = INT_MAX;
    awarded = static_cast<int>(scaled);
    return true;
}

inline bool ScaleOperationsWorkSuccess(int base, int percent, int& hitrate)
{
    if (base < 0 || percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_WORK_MAX_PERCENT) return false;
    __int64 scaled = (static_cast<__int64>(base) * percent + 50) / 100;
    if (scaled < 0) scaled = 0;
    if (scaled > 100) scaled = 100;
    hitrate = static_cast<int>(scaled);
    return true;
}

// Shared positive-quantity helper with an explicit per-key ceiling. The legacy
// 4-argument overload remains work-output-compatible (max 1000); gold passes
// the combat ceiling (10000) explicitly so the two callers cannot be confused.
inline bool ScaleOperationsPositiveQuantityWithLimit(int base, int percent, int maxPercent,
                                                      int& scaled, int minimum)
{
    if (base < 0 || percent < OPERATIONS_RATES_MIN_PERCENT || maxPercent < OPERATIONS_RATES_MIN_PERCENT ||
        percent > maxPercent || minimum < 0) return false;
    if (base == 0) { scaled = 0; return true; }
    __int64 value = (static_cast<__int64>(base) * percent + 50) / 100;
    if (value < minimum) value = minimum;
    if (value > INT_MAX) value = INT_MAX;
    scaled = static_cast<int>(value);
    return true;
}

inline bool ScaleOperationsPositiveQuantity(int base, int percent, int& scaled, int minimum)
{
    return ScaleOperationsPositiveQuantityWithLimit(base, percent, OPERATIONS_RATES_WORK_MAX_PERCENT, scaled, minimum);
}

inline bool ScaleOperationsWorkOutput(int base, int percent, int& quantity)
{
    return ScaleOperationsPositiveQuantityWithLimit(base, percent, OPERATIONS_RATES_WORK_MAX_PERCENT, quantity, 1);
}

inline bool ScaleOperationsGoldDrop(int base, int percent, int& money)
{
    return ScaleOperationsPositiveQuantityWithLimit(base, percent, OPERATIONS_RATES_COMBAT_MAX_PERCENT, money, 1);
}

inline bool ScaleOperationsWorkDurationMs(unsigned long long baseMs, int percent, unsigned long long& scaledMs)
{
    if (percent < OPERATIONS_RATES_MIN_PERCENT || percent > OPERATIONS_RATES_WORK_MAX_PERCENT) return false;
    if (baseMs > ULLONG_MAX / 100ULL) return false;
    const unsigned long long numerator = baseMs * 100ULL;
    unsigned long long value = (numerator + static_cast<unsigned long long>(percent) / 2)
        / static_cast<unsigned long long>(percent);
    if (value < 100) value = 100;
    scaledMs = value;
    return true;
}

// R-04 scheme A: Time_judge/10 was the legacy integer-second base delay.
// Speed percentage raises speed, so divide by percent; half-up in integer ms.
inline bool ScaleOperationsWorkDelayMs(int baseSeconds, int percent, unsigned long long& delayMs)
{
    if (baseSeconds < 0) return false;
    return ScaleOperationsWorkDurationMs(
        static_cast<unsigned long long>(baseSeconds) * 1000ULL, percent, delayMs);
}

// Last load error (key name included) for startup diagnostics/tests.
inline char* OperationsRatesLastErrorBuffer()
{
    static char buffer[192] = {};
    return buffer;
}
inline const char* OperationsRatesLastError()
{
    return OperationsRatesLastErrorBuffer();
}

inline bool LoadOperationsRatesFromIni(const WCHAR* configuration, OperationsRates& rates,
                                       char* error = NULL, int errorCapacity = 0)
{
    if (error && errorCapacity > 0) error[0] = 0;
    if (!configuration || !*configuration) return false;
    static const WCHAR* keys[] = {
        L"CombatExperiencePercent", L"NpcDropDrawPercent", L"GoldDropPercent",
        L"WorkSkillExpPercent", L"WorkSuccessPercent", L"WorkOutputPercent", L"WorkSpeedPercent"
    };
    WCHAR values[7][32] = {};
    for (int i = 0; i < 7; ++i)
        GetPrivateProfileStringW(L"Operations", keys[i], L"100", values[i], 32, configuration);
    WCHAR safetyValue[32] = {};
    GetPrivateProfileStringW(L"Operations", L"DropDrawsSafetyCap", L"10000", safetyValue, 32, configuration);

    OperationsRates parsed;
    parsed.experiencePercent = 100; parsed.dropPercent = 100; parsed.goldDropPercent = 100;
    parsed.workSkillExpPercent = 100; parsed.workSuccessPercent = 100;
    parsed.workOutputPercent = 100; parsed.workSpeedPercent = 100;
    parsed.dropDrawsSafetyCap = OPERATIONS_RATES_DEFAULT_DROP_DRAWS_SAFETY_CAP;

    int* targets[] = { &parsed.experiencePercent, &parsed.dropPercent, &parsed.goldDropPercent,
                       &parsed.workSkillExpPercent, &parsed.workSuccessPercent,
                       &parsed.workOutputPercent, &parsed.workSpeedPercent };
    for (int i = 0; i < 7; ++i)
    {
        const int maxPercent = OperationsRateMaxPercentForKey(keys[i]);
        if (!ParseOperationsPercentWithMax(values[i], *targets[i], maxPercent))
        {
            const char* keyName = (i == 0) ? "CombatExperiencePercent" :
                (i == 1) ? "NpcDropDrawPercent" :
                (i == 2) ? "GoldDropPercent" :
                (i == 3) ? "WorkSkillExpPercent" :
                (i == 4) ? "WorkSuccessPercent" :
                (i == 5) ? "WorkOutputPercent" : "WorkSpeedPercent";
            const char* message = "Invalid Operations rate";
            if (error && errorCapacity > 0)
                _snprintf_s(error, errorCapacity, _TRUNCATE, "%s: %s (valid %d..%d)", message, keyName,
                            OPERATIONS_RATES_MIN_PERCENT, maxPercent);
            _snprintf_s(OperationsRatesLastErrorBuffer(), 192, _TRUNCATE, "%s: %s (valid %d..%d)", message, keyName,
                        OPERATIONS_RATES_MIN_PERCENT, maxPercent);
            return false;
        }
    }
    if (!ParseOperationsNonNegativeInt(safetyValue, parsed.dropDrawsSafetyCap))
    {
        const char* message = "Invalid Operations rate: DropDrawsSafetyCap (valid 0..INT_MAX)";
        if (error && errorCapacity > 0) _snprintf_s(error, errorCapacity, _TRUNCATE, "%s", message);
        _snprintf_s(OperationsRatesLastErrorBuffer(), 192, _TRUNCATE, "%s", message);
        return false;
    }
    if (error && errorCapacity > 0) error[0] = 0;
    OperationsRatesLastErrorBuffer()[0] = 0;
    rates.experiencePercent = parsed.experiencePercent;
    rates.dropPercent = parsed.dropPercent;
    rates.goldDropPercent = parsed.goldDropPercent;
    rates.workSkillExpPercent = parsed.workSkillExpPercent;
    rates.workSuccessPercent = parsed.workSuccessPercent;
    rates.workOutputPercent = parsed.workOutputPercent;
    rates.workSpeedPercent = parsed.workSpeedPercent;
    rates.dropDrawsSafetyCap = parsed.dropDrawsSafetyCap;
    return true;
}

inline int BuildOperationsLoadedJson(char* body, int capacity, const OperationsRates& rates, DWORD processId)
{
    if (!body || capacity < 256) return -1;
    return sprintf_s(body, capacity,
        "{\"ProcessId\":%lu,\"ExperiencePercent\":%d,\"DropPercent\":%d,"
        "\"CombatExperiencePercent\":%d,\"NpcDropDrawPercent\":%d,\"GoldDropPercent\":%d,"
        "\"WorkSkillExpPercent\":%d,\"WorkSuccessPercent\":%d,\"WorkOutputPercent\":%d,"
        "\"WorkSpeedPercent\":%d,\"DropDrawsSafetyCap\":%d}\n",
        static_cast<unsigned long>(processId),
        rates.experiencePercent, rates.dropPercent, rates.experiencePercent, rates.dropPercent,
        rates.goldDropPercent, rates.workSkillExpPercent, rates.workSuccessPercent,
        rates.workOutputPercent, rates.workSpeedPercent, rates.dropDrawsSafetyCap);
}

inline bool InitializeOperationsRates()
{
    WCHAR directory[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(NULL, directory, MAX_PATH);
    if (!length || length >= MAX_PATH) return false;
    WCHAR* separator = wcsrchr(directory, L'\\');
    if (!separator) return false;
    separator[1] = 0;
    WCHAR configuration[MAX_PATH] = {}, report[MAX_PATH] = {}, temporary[MAX_PATH] = {};
    if (swprintf_s(configuration, L"%sMapServer.ini", directory) < 0 ||
        swprintf_s(report, L"%soperations-loaded.json", directory) < 0 ||
        swprintf_s(temporary, L"%soperations-loaded.json.tmp", directory) < 0) return false;
    OperationsRates& rates = CurrentOperationsRates();
    char loadError[192] = {};
    if (!LoadOperationsRatesFromIni(configuration, rates, loadError, sizeof(loadError))) return false;
    rates.initialized = true;
    char body[640] = {};
    const int size = BuildOperationsLoadedJson(body, sizeof(body), rates, GetCurrentProcessId());
    HANDLE file = CreateFileW(temporary, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE && size > 0) {
        DWORD written = 0;
        const bool saved = WriteFile(file, body, size, &written, NULL) && written == static_cast<DWORD>(size) && FlushFileBuffers(file);
        CloseHandle(file);
        if (saved) rates.reported = MoveFileExW(temporary, report, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
        else DeleteFileW(temporary);
    }
    return true;
}
