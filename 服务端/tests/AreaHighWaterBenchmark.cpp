// Reproducible microbenchmark for the area-table high-water optimization.
// Build with the portable MSVC x64 toolchain at /O2, for example:
//   cl /nologo /EHsc /MT /O2 /std:c++17 /Fe:AreaHighWaterBenchmark.exe AreaHighWaterBenchmark.cpp
// It compares the old full-capacity scan (limit=8192) with the new bounded scan
// for the same table whose highest live entry is at highWater.  No server/DB is
// needed; the benchmark only uses the production inline helpers in the header.
#include "../Mapserver/HigherLayers/WideAreaPolicy.h"
#include <chrono>
#include <cstdio>

struct Entry
{
    int bAlive = 0;
    int Type = 0;
    int ID = 0;
};

using DragonWideArea::AreaTableCapacity;
using DragonWideArea::FindAreaEntryIndex;

using SearchFn = int (*)(const Entry*, int, int, int);
using CountFn = int (*)(const Entry*, int, int, int);

static Entry table[AreaTableCapacity];
static volatile SearchFn searchFn = &FindAreaEntryIndex<Entry>;

static __declspec(noinline) int CountMatches(const Entry* entries, int limit, int type, int id)
{
    int count = 0;
    for (int i = 0; i < limit; ++i)
        if (entries[i].bAlive != 0 && entries[i].Type == type && entries[i].ID == id)
            ++count;
    return count;
}
static volatile CountFn countFn = &CountMatches;

static double SearchNs(int limit, int rounds)
{
    volatile int sink = 0;
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < rounds; ++i)
        sink = sink + searchFn(table, limit, 99, 100000 + i); // absent type/id
    const auto end = std::chrono::steady_clock::now();
    if (sink == 1234567) std::puts("unreachable");
    return std::chrono::duration<double, std::nano>(end - begin).count() / rounds;
}

static double BroadcastNs(int limit, int rounds)
{
    volatile int sink = 0;
    const auto begin = std::chrono::steady_clock::now();
    for (int i = 0; i < rounds; ++i)
        sink = sink + countFn(table, limit, 99, 200000 + i); // absent type/id
    const auto end = std::chrono::steady_clock::now();
    if (sink == 1234567) std::puts("unreachable");
    return std::chrono::duration<double, std::nano>(end - begin).count() / rounds;
}

static double BestSearch(int limit, int rounds)
{
    double best = 1e100;
    for (int trial = 0; trial < 3; ++trial)
    {
        const double value = SearchNs(limit, rounds);
        if (value < best) best = value;
    }
    return best;
}

static double BestBroadcast(int limit, int rounds)
{
    double best = 1e100;
    for (int trial = 0; trial < 3; ++trial)
    {
        const double value = BroadcastNs(limit, rounds);
        if (value < best) best = value;
    }
    return best;
}

int main()
{
    for (int i = 0; i < AreaTableCapacity; ++i)
    {
        table[i].bAlive = 1;
        table[i].Type = 1;
        table[i].ID = i;
    }
    const int rounds = 20000;
    SearchNs(AreaTableCapacity, 2000); // warm caches and frequency scaling
    BroadcastNs(AreaTableCapacity, 2000);
    const double oldSearch = BestSearch(AreaTableCapacity, rounds);
    const double oldBroadcast = BestBroadcast(AreaTableCapacity, rounds);
    std::printf("capacity=%d rounds=%d\n", AreaTableCapacity, rounds);
    std::printf("%8s %14s %14s %10s %14s %14s %10s\n",
        "high", "search_old_ns", "search_new_ns", "speedup", "cast_old_ns", "cast_new_ns", "speedup");
    for (int high : {64, 256, 1024, 4096, 8192})
    {
        const double newSearch = BestSearch(high, rounds);
        const double newBroadcast = BestBroadcast(high, rounds);
        std::printf("%8d %14.2f %14.2f %9.2fx %14.2f %14.2f %9.2fx\n",
            high, oldSearch, newSearch, oldSearch / newSearch,
            oldBroadcast, newBroadcast, oldBroadcast / newBroadcast);
    }
    return 0;
}
