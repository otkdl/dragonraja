#include "../Mapserver/HigherLayers/WideAreaPolicy.h"
#include <cassert>
#include <cstdio>
#include <cstring>

enum
{
    MAX_AREA_BUFFER = DragonWideArea::AreaTableCapacity,
    MAX_NPC_LIST = 8,
    NPC_LIST_START = 2,
    DRAGON_MAX_CONNECTIONS_ = 7,
    TRUE_VALUE = 1,
    FALSE_VALUE = 0
};
const int TRUE_ = TRUE_VALUE;
const int FALSE_ = FALSE_VALUE;
const int ADD_AREA_X = DragonWideArea::AoiAddHalfX;
const int ADD_AREA_Y = DragonWideArea::AoiAddHalfY;
const int REM_AREA_X = DragonWideArea::AoiRemoveHalfX;
const int REM_AREA_Y = DragonWideArea::AoiRemoveHalfY;
const int LOG_FATAL = 0;

struct AREA
{
    int bAlive;
    short Type;
    short ID;
};
struct CHARLIST
{
    int X = 0;
    int Y = 0;
    AREA area_tbl[MAX_AREA_BUFFER];
};
struct SORT_DATA
{
    int ID;
    int X;
    int Y;
};
struct t_connection
{
    CHARLIST chrlst;
    AREA area_tbl[MAX_AREA_BUFFER];
};
struct ItemEntry
{
    int x = 0;
    int y = 0;
};

static t_connection connections[8];
static CHARLIST NPCList[MAX_NPC_LIST];
static ItemEntry ItemList[8];
static SORT_DATA PC_TABLE[8];
static SORT_DATA NPC_TABLE[8];
static SORT_DATA ITEM_TABLE[8];
static int PC_COUNT = 0;
static int NPC_COUNT = 0;
static int ITEM_COUNT = 0;
static int addPackets = 0;
static int removePackets = 0;
static int logs = 0;
static int g_connectionAreaHigh[8] = {};
static int g_npcAreaHigh[MAX_NPC_LIST] = {};
static int GetConnectionAreaHighWater(int cn) { return g_connectionAreaHigh[cn]; }
static int NpcAreaHigh(int npc) { return g_npcAreaHigh[npc]; }

static int SendAddArea(t_connection c[], int cn, int type, int id)
{
    (void)c; (void)cn; (void)type; (void)id;
    ++addPackets;
    return 1;
}
static int SendRemoveArea(t_connection c[], int cn, int type, int id)
{
    (void)c; (void)cn; (void)type; (void)id;
    ++removePackets;
    return 1;
}
static void MyLog(int, const char*, ...) { ++logs; }

#define TRUE TRUE_
#define FALSE FALSE_
#include "AreaRelationshipProduction.inc"
#undef TRUE
#undef FALSE

static void ResetFixture()
{
    memset(connections, 0, sizeof(connections));
    memset(NPCList, 0, sizeof(NPCList));
    memset(ItemList, 0, sizeof(ItemList));
    memset(PC_TABLE, 0, sizeof(PC_TABLE));
    memset(NPC_TABLE, 0, sizeof(NPC_TABLE));
    memset(ITEM_TABLE, 0, sizeof(ITEM_TABLE));
    memset(g_connectionAreaHigh, 0, sizeof(g_connectionAreaHigh));
    memset(g_npcAreaHigh, 0, sizeof(g_npcAreaHigh));
    PC_COUNT = NPC_COUNT = ITEM_COUNT = 0;
    addPackets = removePackets = logs = 0;
}

static bool ConnectionEntry(int owner, int type, int id)
{
    return DragonWideArea::FindAreaEntryIndex(
        connections[owner].area_tbl, g_connectionAreaHigh[owner], type, id) >= 0;
}
static bool NpcEntry(int npc, int type, int id)
{
    return DragonWideArea::FindAreaEntryIndex(
        NPCList[npc].area_tbl, g_npcAreaHigh[npc], type, id) >= 0;
}

static void FillConnectionTable(int owner)
{
    for (int i = 0; i < MAX_AREA_BUFFER; ++i)
    {
        memset(&connections[owner].area_tbl[i], 0, sizeof(AREA));
        connections[owner].area_tbl[i].bAlive = TRUE_;
        connections[owner].area_tbl[i].Type = 1;
        connections[owner].area_tbl[i].ID = short(100 + i);
    }
    g_connectionAreaHigh[owner] = MAX_AREA_BUFFER;
}

static void TestNpcPairRollsBackBothHalves()
{
    ResetFixture();
    const int player = 1, npc = 3;
    connections[player].chrlst.X = 100;
    connections[player].chrlst.Y = 200;
    NPCList[npc].X = 100;
    NPCList[npc].Y = 200;
    FillConnectionTable(player);

    // Forward is full: reverse must be rolled back and no packet may be sent.
    assert(AddAreaTable(connections, player, 2, npc) == -1);
    assert(logs > 0 && addPackets == 0);
    assert(!ConnectionEntry(player, 2, npc));
    assert(!NpcEntry(npc, 1, player));
    assert(g_connectionAreaHigh[player] == MAX_AREA_BUFFER);
    assert(g_npcAreaHigh[npc] == 0);

    // A pre-existing reverse-only half from an older build is also cleaned.
    NPCList[npc].area_tbl[0].bAlive = TRUE_;
    NPCList[npc].area_tbl[0].Type = 1;
    NPCList[npc].area_tbl[0].ID = short(player);
    g_npcAreaHigh[npc] = 1;
    assert(AddAreaTable(connections, player, 2, npc) == -1);
    assert(!NpcEntry(npc, 1, player) && g_npcAreaHigh[npc] == 0);

    // With one slot available both directions are established exactly once.
    DragonWideArea::ClearAreaSlot(
        connections[player].area_tbl, g_connectionAreaHigh[player], 0);
    assert(AddAreaTable(connections, player, 2, npc) == 1);
    assert(ConnectionEntry(player, 2, npc) && NpcEntry(npc, 1, player));
    assert(addPackets == 1 && logs > 0);
    assert(g_npcAreaHigh[npc] == 1);
    assert(AddAreaTable(connections, player, 2, npc) == 0);
    assert(addPackets == 1 && g_npcAreaHigh[npc] == 1);
}

static void TestPlayerPairPreflightAndSymmetricRemove()
{
    ResetFixture();
    connections[1].chrlst.X = 1000;
    connections[1].chrlst.Y = 1000;
    connections[2].chrlst.X = 1000 + ADD_AREA_X;
    connections[2].chrlst.Y = 1000 + ADD_AREA_Y;
    FillConnectionTable(2);

    // The reverse table is full: do not create either forward edge.
    assert(CheckAreaPC(connections, 1, 2) == -1);
    assert(logs > 0 && addPackets == 0);
    assert(!ConnectionEntry(1, 1, 2) && !ConnectionEntry(2, 1, 1));
    assert(g_connectionAreaHigh[1] == 0);

    // A free reverse slot makes the pair succeed and stay idempotent.
    DragonWideArea::ClearAreaSlot(
        connections[2].area_tbl, g_connectionAreaHigh[2], 0);
    assert(CheckAreaPC(connections, 1, 2) == 1);
    assert(ConnectionEntry(1, 1, 2) && ConnectionEntry(2, 1, 1));
    assert(addPackets == 2 && g_connectionAreaHigh[1] == 1);
    assert(CheckAreaPC(connections, 1, 2) == 1 && addPackets == 2);

    // Moving A beyond REMOVE removes both player edges and their high-water.
    connections[2].chrlst.X = 1000;
    connections[2].chrlst.Y = 1000;
    connections[1].chrlst.X = 1000 + REM_AREA_X + 1;
    assert(RemoveAreaAllPC(connections, 1) == 1);
    assert(!ConnectionEntry(1, 1, 2) && !ConnectionEntry(2, 1, 1));
    assert(removePackets == 2 && g_connectionAreaHigh[1] == 0);
}

static void TestNpcMoveAndLogoutCleanBothDirections()
{
    ResetFixture();
    connections[1].chrlst.X = 1000;
    connections[1].chrlst.Y = 1000;
    connections[2].chrlst.X = 1100;
    connections[2].chrlst.Y = 1100;
    NPCList[3].X = 1000;
    NPCList[3].Y = 1000;
    assert(CheckAreaPC(connections, 1, 2) == 1);
    assert(AddAreaTable(connections, 1, 2, 3) == 1);
    assert(AddAreaTable(connections, 2, 2, 3) == 1);
    assert(ConnectionEntry(1, 2, 3) && NpcEntry(3, 1, 1));
    assert(ConnectionEntry(2, 2, 3) && NpcEntry(3, 1, 2));

    // A loses sight of NPC: both A->NPC and NPC->A must disappear.
    connections[1].chrlst.X = connections[2].chrlst.X + REM_AREA_X + 10;
    assert(RemoveAreaAllPC(connections, 1) == 1);
    assert(!ConnectionEntry(1, 2, 3) && !NpcEntry(3, 1, 1));
    assert(!ConnectionEntry(1, 1, 2) && !ConnectionEntry(2, 1, 1));
    assert(ConnectionEntry(2, 2, 3) && NpcEntry(3, 1, 2));

    // Disconnect B cleans its player pairs and all NPC reverse entries.
    PC_COUNT = 2;
    PC_TABLE[0].ID = 1;
    PC_TABLE[1].ID = 2;
    connections[1].chrlst.X = 1000;
    connections[1].chrlst.Y = 1000;
    connections[2].chrlst.X = 1000;
    connections[2].chrlst.Y = 1000;
    assert(CheckAreaPC(connections, 2, 1) == 1);
    assert(NpcEntry(3, 1, 2));
    RemoveAllPC(connections, 2);
    assert(!ConnectionEntry(1, 1, 2));
    assert(!NpcEntry(3, 1, 2) && g_npcAreaHigh[3] == 0);
}

static void TestNpcAndItemRemovalAndFailurePropagation()
{
    ResetFixture();
    connections[1].chrlst.X = 500;
    connections[1].chrlst.Y = 500;
    NPCList[3].X = 500;
    NPCList[3].Y = 500;
    assert(AddAreaTable(connections, 1, 2, 3) == 1);
    PC_COUNT = 1;
    PC_TABLE[0].ID = 1;
    RemoveAllNPC(connections, 3);
    assert(!ConnectionEntry(1, 2, 3) && !NpcEntry(3, 1, 1));
    assert(g_npcAreaHigh[3] == 0 && removePackets >= 1);

    // Item links have no reverse table; removing them trims the high-water.
    ItemList[4].x = 500;
    ItemList[4].y = 500;
    assert(AddAreaTable(connections, 1, 3, 4) == 1);
    assert(g_connectionAreaHigh[1] == 1 && ConnectionEntry(1, 3, 4));
    RemoveAllItem(connections, 4);
    assert(!ConnectionEntry(1, 3, 4) && g_connectionAreaHigh[1] == 0);

    // All three CheckAreaAll* entry points report overall failure when a
    // destination table is full, and leave no NPC half-pair behind.
    ResetFixture();
    connections[1].chrlst.X = 500;
    connections[1].chrlst.Y = 500;
    NPCList[3].X = 500;
    NPCList[3].Y = 500;
    ItemList[4].x = 500;
    ItemList[4].y = 500;
    FillConnectionTable(1);
    PC_COUNT = 1;
    PC_TABLE[0].ID = 1;
    NPC_COUNT = 1;
    NPC_TABLE[0].ID = 3;
    NPC_TABLE[0].X = 500;
    NPC_TABLE[0].Y = 500;
    ITEM_COUNT = 1;
    ITEM_TABLE[0].ID = 4;
    ITEM_TABLE[0].X = 500;
    ITEM_TABLE[0].Y = 500;
    assert(CheckAreaAllPC(connections, 1) == -1);
    assert(!NpcEntry(3, 1, 1) && !ConnectionEntry(1, 2, 3));
    assert(!ConnectionEntry(1, 3, 4));
    assert(CheckAreaAllNPC(connections, 3) == -1);
    assert(!NpcEntry(3, 1, 1) && !ConnectionEntry(1, 2, 3));
    assert(CheckAreaAllItem(connections, 4) == -1);
    assert(!ConnectionEntry(1, 3, 4));
}

static void TestConnectionAreaResetAndReuse()
{
    ResetFixture();
    connections[1].chrlst.X = 500;
    connections[1].chrlst.Y = 500;
    ItemList[4].x = 500;
    ItemList[4].y = 500;
    NPCList[3].X = 500;
    NPCList[3].Y = 500;
    assert(AddAreaTable(connections, 1, 3, 4) == 1);
    assert(AddAreaTable(connections, 1, 3, 5) == 1);
    assert(AddAreaTable(connections, 1, 2, 3) == 1);
    assert(g_connectionAreaHigh[1] == 3);
    assert(ConnectionEntry(1, 3, 4) && ConnectionEntry(1, 2, 3));

    // This is the production helper called by CleanUpConnection after its
    // whole-connection memset.  It must clear the table and high-water together.
    ResetConnectionAreaState(1);
    assert(g_connectionAreaHigh[1] == 0);
    for (int i = 0; i < 3; ++i) assert(connections[1].area_tbl[i].bAlive == 0);
    assert(!ConnectionEntry(1, 3, 4) && !ConnectionEntry(1, 2, 3));
    // Bounds guard leaves unrelated slots untouched.
    assert(g_connectionAreaHigh[2] == 0);
    connections[2].area_tbl[0].bAlive = 1;
    g_connectionAreaHigh[2] = 1;
    ResetConnectionAreaState(-1);
    ResetConnectionAreaState(DRAGON_MAX_CONNECTIONS_ + 1);
    assert(g_connectionAreaHigh[2] == 1 && connections[2].area_tbl[0].bAlive == 1);

    // Reusing the connection after reset starts again from a clean prefix and
    // can add normally (the NPC reverse entry is cleaned by RemoveAllPC during
    // the normal disconnect path; AddAreaTable also tolerates its presence).
    ResetConnectionAreaState(2);
    assert(AddAreaTable(connections, 1, 3, 4) == 1);
    assert(g_connectionAreaHigh[1] == 1 && ConnectionEntry(1, 3, 4));
    assert(AddAreaTable(connections, 1, 3, 5) == 1);
    assert(g_connectionAreaHigh[1] == 2 && ConnectionEntry(1, 3, 5));
    assert(AddAreaTable(connections, 1, 3, 4) == 0 && g_connectionAreaHigh[1] == 2);
}

int main()
{
    TestNpcPairRollsBackBothHalves();
    TestPlayerPairPreflightAndSymmetricRemove();
    TestNpcMoveAndLogoutCleanBothDirections();
    TestNpcAndItemRemovalAndFailurePropagation();
    TestConnectionAreaResetAndReuse();
    std::puts("Production area relationship rollback, propagation and symmetry passed");
    return 0;
}
