#pragma once
#include <winsock2.h>
#include <windows.h>
#include <cerrno>
#include <climits>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

struct OperationsRates {
    int experiencePercent = 100;   // CombatExperiencePercent
    int dropPercent = 100;         // NpcDropDrawPercent
    int goldDropPercent = 100;
    int workSkillExpPercent = 100;
    int workSuccessPercent = 100;
    int workOutputPercent = 100;
    int workSpeedPercent = 100;
    bool initialized = false;
    bool reported = false;
};

inline OperationsRates& CurrentOperationsRates()
{
    static OperationsRates rates;
    return rates;
}

inline bool ParseOperationsPercent(const WCHAR* value, int& percent)
{
    if (!value || !*value) return false;
    for (const WCHAR* cursor = value; *cursor; ++cursor) if (*cursor < L'0' || *cursor > L'9') return false;
    errno = 0;
    WCHAR* end = NULL;
    const long parsed = wcstol(value, &end, 10);
    if (errno == ERANGE || !end || *end || parsed < 10 || parsed > 1000) return false;
    percent = static_cast<int>(parsed);
    return true;
}

inline bool ScaleOperationsExperience(double base, int percent, int& awarded)
{
    const double value = base * percent / 100.0;
    if (percent < 10 || percent > 1000 || !std::isfinite(value) || base < 0 || value < 0 || value > INT_MAX) return false;
    awarded = static_cast<int>(value);
    return true;
}

// An integer number of full draws plus one Bernoulli draw preserves expected count.
// At 1x no extra random number is consumed by the caller.
inline bool ScaleOperationsDraws(int base, int percent, int randomPercent, int& draws)
{
    if (base < 0 || percent < 10 || percent > 1000 || randomPercent < 0 || randomPercent >= 100) return false;
    const __int64 hundredths = static_cast<__int64>(base) * percent;
    const __int64 scaled = hundredths / 100 + (randomPercent < hundredths % 100 ? 1 : 0);
    if (scaled > INT_MAX) return false;
    draws = static_cast<int>(scaled);
    return true;
}

inline bool ScaleOperationsWorkSkillExperience(int base, int percent, int& awarded)
{
    if (base < 0 || percent < 10 || percent > 1000) return false;
    __int64 scaled = (static_cast<__int64>(base) * percent + 50) / 100;
    if (scaled > INT_MAX) scaled = INT_MAX;
    awarded = static_cast<int>(scaled);
    return true;
}

inline bool ScaleOperationsWorkSuccess(int base, int percent, int& hitrate)
{
    if (base < 0 || percent < 10 || percent > 1000) return false;
    __int64 scaled = (static_cast<__int64>(base) * percent + 50) / 100;
    if (scaled < 0) scaled = 0;
    if (scaled > 100) scaled = 100;
    hitrate = static_cast<int>(scaled);
    return true;
}

// Positive base counts/amounts are rounded half-up and never become zero.  Zero
// stays zero.  Saturation protects downstream quantity fields from overflow.
inline bool ScaleOperationsPositiveQuantity(int base, int percent, int& scaled, int minimum)
{
    if (base < 0 || percent < 10 || percent > 1000 || minimum < 0) return false;
    if (base == 0) { scaled = 0; return true; }
    __int64 value = (static_cast<__int64>(base) * percent + 50) / 100;
    if (value < minimum) value = minimum;
    if (value > INT_MAX) value = INT_MAX;
    scaled = static_cast<int>(value);
    return true;
}

inline bool ScaleOperationsWorkOutput(int base, int percent, int& quantity)
{
    return ScaleOperationsPositiveQuantity(base, percent, quantity, 1);
}

inline bool ScaleOperationsGoldDrop(int base, int percent, int& money)
{
    return ScaleOperationsPositiveQuantity(base, percent, money, 1);
}

inline bool ScaleOperationsWorkDurationMs(unsigned long long baseMs, int percent, unsigned long long& scaledMs)
{
    if (percent < 10 || percent > 1000) return false;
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

inline bool LoadOperationsRatesFromIni(const WCHAR* configuration, OperationsRates& rates)
{
    if (!configuration || !*configuration) return false;
    static const WCHAR* keys[] = {
        L"CombatExperiencePercent", L"NpcDropDrawPercent", L"GoldDropPercent",
        L"WorkSkillExpPercent", L"WorkSuccessPercent", L"WorkOutputPercent", L"WorkSpeedPercent"
    };
    WCHAR values[7][32] = {};
    for (int i = 0; i < 7; ++i)
        GetPrivateProfileStringW(L"Operations", keys[i], L"100", values[i], 32, configuration);
    OperationsRates parsed;
    if (!ParseOperationsPercent(values[0], parsed.experiencePercent) ||
        !ParseOperationsPercent(values[1], parsed.dropPercent) ||
        !ParseOperationsPercent(values[2], parsed.goldDropPercent) ||
        !ParseOperationsPercent(values[3], parsed.workSkillExpPercent) ||
        !ParseOperationsPercent(values[4], parsed.workSuccessPercent) ||
        !ParseOperationsPercent(values[5], parsed.workOutputPercent) ||
        !ParseOperationsPercent(values[6], parsed.workSpeedPercent)) return false;
    rates.experiencePercent = parsed.experiencePercent;
    rates.dropPercent = parsed.dropPercent;
    rates.goldDropPercent = parsed.goldDropPercent;
    rates.workSkillExpPercent = parsed.workSkillExpPercent;
    rates.workSuccessPercent = parsed.workSuccessPercent;
    rates.workOutputPercent = parsed.workOutputPercent;
    rates.workSpeedPercent = parsed.workSpeedPercent;
    return true;
}

inline int BuildOperationsLoadedJson(char* body, int capacity, const OperationsRates& rates, DWORD processId)
{
    if (!body || capacity < 256) return -1;
    return sprintf_s(body, capacity,
        "{\"ProcessId\":%lu,\"ExperiencePercent\":%d,\"DropPercent\":%d,"
        "\"CombatExperiencePercent\":%d,\"NpcDropDrawPercent\":%d,\"GoldDropPercent\":%d,"
        "\"WorkSkillExpPercent\":%d,\"WorkSuccessPercent\":%d,\"WorkOutputPercent\":%d,"
        "\"WorkSpeedPercent\":%d}\n",
        static_cast<unsigned long>(processId),
        rates.experiencePercent, rates.dropPercent, rates.experiencePercent, rates.dropPercent,
        rates.goldDropPercent, rates.workSkillExpPercent, rates.workSuccessPercent,
        rates.workOutputPercent, rates.workSpeedPercent);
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
    if (!LoadOperationsRatesFromIni(configuration, rates)) return false;
    rates.initialized = true;
    char body[512] = {};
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
