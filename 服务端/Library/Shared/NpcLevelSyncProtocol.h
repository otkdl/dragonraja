#ifndef NPC_LEVEL_SYNC_PROTOCOL_H
#define NPC_LEVEL_SYNC_PROTOCOL_H

// Task-71 / hover target level: backward-compatible extension of server NPC add.
//
// Legacy t_server_npc_add is 16 bytes.  The server appends 4 bytes at the end:
//   WORD nLevel;          // actual server entity level, 1..NPC_LEVEL_MAX_VALID
//                         // 0 = unknown / invalid (client must render "Lv.?")
//   WORD nLevelReserved;  // must be 0
// Total new size is 20 bytes.  Old clients read only the legacy 16-byte prefix
// and ignore the trailing bytes; new clients check the packet header size.
// This is a same-command extension (CMD_NPC_ADD), so no new command id is used.

#define NPC_LEVEL_ADD_LEGACY_SIZE 16
#define NPC_LEVEL_ADD_EXTRA_BYTES 4
#define NPC_LEVEL_ADD_FULL_SIZE 20
#define NPC_LEVEL_UNKNOWN 0
#define NPC_LEVEL_MAX_VALID 1000

static inline unsigned short NpcLevelSyncEncode(int actualLevel)
{
    if (actualLevel < 1 || actualLevel > NPC_LEVEL_MAX_VALID) return NPC_LEVEL_UNKNOWN;
    return (unsigned short)actualLevel;
}

static inline int NpcLevelSyncIsValid(int encodedLevel)
{
    return encodedLevel >= 1 && encodedLevel <= NPC_LEVEL_MAX_VALID;
}

#endif
