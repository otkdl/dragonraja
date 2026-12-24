// Task-71: compile-time/runtime contract test for the backward-compatible
// t_server_npc_add level tail (legacy 16 bytes + WORD nLevel + WORD reserved).
#include <cstdio>
#include <cstring>
#include <cstddef>
#include "../Library/Shared/NpcLevelSyncProtocol.h"

typedef unsigned int DWORD;
typedef unsigned short WORD;

// Mirrors the legacy layout exactly (4 DWORD bitfield groups = 16 bytes).
struct LegacyNpcAdd
{
    DWORD nX:15;
    DWORD nY:15;
    DWORD nStatus:2;
    DWORD nHomeX:10;
    DWORD nHomeY:10;
    DWORD nSprNo:9;
    DWORD nEventNpc:1;
    DWORD nAIType:1;
    DWORD nRecall:1;
    DWORD idNpc:16;
    DWORD nNameNo:13;
    DWORD nMutant:3;
    DWORD nViewType:4;
    DWORD nAttr:4;
    DWORD nRace:4;
};

// Mirrors the new server layout: legacy prefix followed by the optional tail.
struct NpcAddV2
{
    DWORD nX:15;
    DWORD nY:15;
    DWORD nStatus:2;
    DWORD nHomeX:10;
    DWORD nHomeY:10;
    DWORD nSprNo:9;
    DWORD nEventNpc:1;
    DWORD nAIType:1;
    DWORD nRecall:1;
    DWORD idNpc:16;
    DWORD nNameNo:13;
    DWORD nMutant:3;
    DWORD nViewType:4;
    DWORD nAttr:4;
    DWORD nRace:4;
    WORD nLevel;
    WORD nLevelReserved;
};

static_assert(sizeof(LegacyNpcAdd) == NPC_LEVEL_ADD_LEGACY_SIZE, "legacy NPC add must be 16 bytes");
static_assert(sizeof(NpcAddV2) == NPC_LEVEL_ADD_FULL_SIZE, "new NPC add must be 20 bytes");
static_assert(offsetof(NpcAddV2, nLevel) == NPC_LEVEL_ADD_LEGACY_SIZE, "nLevel tail offset must be 16");
static_assert(offsetof(NpcAddV2, nLevelReserved) == NPC_LEVEL_ADD_LEGACY_SIZE + 2, "reserved offset must be 18");

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL: %s (line %d)\n", #cond, __LINE__); ++failures; } } while (0)

int main()
{
    LegacyNpcAdd oldpkt;
    NpcAddV2 newpkt;
    std::memset(&oldpkt, 0, sizeof(oldpkt));
    std::memset(&newpkt, 0, sizeof(newpkt));

    // Fill legacy fields identically; first 16 bytes must be byte-identical.
    oldpkt.nX = 123; oldpkt.nY = 456; oldpkt.nStatus = 1;
    oldpkt.nHomeX = 33; oldpkt.nHomeY = 44; oldpkt.nSprNo = 7;
    oldpkt.nEventNpc = 0; oldpkt.nAIType = 1; oldpkt.nRecall = 0;
    oldpkt.idNpc = 10005; oldpkt.nNameNo = 9; oldpkt.nMutant = 0;
    oldpkt.nViewType = 2; oldpkt.nAttr = 3; oldpkt.nRace = 1;
    newpkt.nX = oldpkt.nX; newpkt.nY = oldpkt.nY; newpkt.nStatus = oldpkt.nStatus;
    newpkt.nHomeX = oldpkt.nHomeX; newpkt.nHomeY = oldpkt.nHomeY; newpkt.nSprNo = oldpkt.nSprNo;
    newpkt.nEventNpc = oldpkt.nEventNpc; newpkt.nAIType = oldpkt.nAIType; newpkt.nRecall = oldpkt.nRecall;
    newpkt.idNpc = oldpkt.idNpc; newpkt.nNameNo = oldpkt.nNameNo; newpkt.nMutant = oldpkt.nMutant;
    newpkt.nViewType = oldpkt.nViewType; newpkt.nAttr = oldpkt.nAttr; newpkt.nRace = oldpkt.nRace;
    newpkt.nLevel = 12; newpkt.nLevelReserved = 0;

    CHECK(std::memcmp(&oldpkt, &newpkt, NPC_LEVEL_ADD_LEGACY_SIZE) == 0);
    CHECK(newpkt.nLevel == 12);
    CHECK(newpkt.nLevelReserved == 0);

    // Actual-level encoder: only 1..1000 are valid; everything else is unknown.
    CHECK(NpcLevelSyncEncode(-1) == 0);
    CHECK(NpcLevelSyncEncode(0) == 0);
    CHECK(NpcLevelSyncEncode(1) == 1);
    CHECK(NpcLevelSyncEncode(12) == 12);
    CHECK(NpcLevelSyncEncode(200) == 200);
    CHECK(NpcLevelSyncEncode(1000) == 1000);
    CHECK(NpcLevelSyncEncode(1001) == 0);
    CHECK(NpcLevelSyncEncode(65536) == 0);
    CHECK(NpcLevelSyncIsValid(1) && NpcLevelSyncIsValid(1000));
    CHECK(!NpcLevelSyncIsValid(0) && !NpcLevelSyncIsValid(1001));

    if (failures == 0)
    {
        std::printf("NpcLevelSyncTest PASS legacy=%d full=%d tailOffset=%d\n",
                    (int)sizeof(LegacyNpcAdd), (int)sizeof(NpcAddV2), (int)offsetof(NpcAddV2, nLevel));
        return 0;
    }
    return 1;
}
