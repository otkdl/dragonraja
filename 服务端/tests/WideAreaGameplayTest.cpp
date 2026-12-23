#include "../Mapserver/HigherLayers/WideAreaPolicy.h"
#include <cassert>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>

#ifdef _MSC_VER
#define stricmp _stricmp
#endif

using std::list;

enum
{
    MAX_NPC_LIST = 16,
    MAX_PARTY_MEMBER = 6,
    ENABLE_PARTY_LEVEL = 35,
    MAX_CONNECTIONS = 16
};

struct PartyEntry
{
    bool On = false;
    const char* Name = nullptr;
};

struct CHARLIST
{
    int X = 0, Y = 0;
    int MoveSx = 0, MoveSy = 0;
    int serverId = 0, level = 0;
    bool dead = false;
    const char* Name = nullptr;
    PartyEntry party[MAX_PARTY_MEMBER];

    int GetServerID() const { return serverId; }
    int GetLevel() const { return level; }
    bool IsDead() const { return dead; }
};

struct SORT_DATA
{
    int ID = 0;
    int X = 0;
    int Y = 0;
};

static SORT_DATA PC_TABLE[MAX_CONNECTIONS];
static int PC_COUNT = 0;
static CHARLIST NPCList[MAX_NPC_LIST];
static CHARLIST players[MAX_CONNECTIONS];
static bool playerActive[MAX_CONNECTIONS] = {};
static struct { int dwAgentConnectionIndex = 1; } connections[MAX_CONNECTIONS];

static CHARLIST* CheckServerId(int id)
{
    if (id < 0 || id >= MAX_CONNECTIONS || !playerActive[id]) return nullptr;
    return &players[id];
}

class CQuestInMap
{
public:
    list<int> GetRoundUser(const int cn);
};

#include "WideAreaGameplayProduction.inc"

static void ClearFixture()
{
    PC_COUNT = 0;
    for (int i = 0; i < MAX_NPC_LIST; ++i) NPCList[i] = CHARLIST();
    for (int i = 0; i < MAX_CONNECTIONS; ++i)
    {
        players[i] = CHARLIST();
        playerActive[i] = false;
        connections[i].dwAgentConnectionIndex = 1;
        PC_TABLE[i] = SORT_DATA();
    }
}

static CHARLIST& AddPlayer(int id, int x, int y, int tileX, int tileY, int level)
{
    players[id] = CHARLIST();
    players[id].serverId = id;
    players[id].X = x;
    players[id].Y = y;
    players[id].MoveSx = tileX;
    players[id].MoveSy = tileY;
    players[id].level = level;
    playerActive[id] = true;
    return players[id];
}

static void AddRoster(int id)
{
    assert(PC_COUNT < MAX_CONNECTIONS);
    PC_TABLE[PC_COUNT].ID = id;
    PC_TABLE[PC_COUNT].X = 0;
    PC_TABLE[PC_COUNT].Y = 0;
    ++PC_COUNT;
}

static bool HasId(const list<int>& ids, int id)
{
    for (int value : ids) if (value == id) return true;
    return false;
}

static void TestRewardEligibility()
{
    ClearFixture();
    NPCList[5].X = 1000;
    NPCList[5].Y = 2000;
    AddPlayer(2, 1576, 2448, 49, 76, 10); // exact +576, +448
    AddPlayer(3, 424, 1552, 13, 48, 10);  // exact -576, -448
    AddPlayer(4, 1577, 2448, 49, 76, 10); // one pixel past +X
    AddPlayer(5, 1576, 2449, 49, 76, 10); // one pixel past +Y
    AddPlayer(6, 1000, 2000, 31, 62, 10); // in range, no agent binding
    connections[6].dwAgentConnectionIndex = 0;
    AddRoster(2);
    AddRoster(3);
    AddRoster(4);
    AddRoster(5);
    AddRoster(6);
    AddRoster(7); // stale roster id without a live player

    CQuestInMap quest;
    list<int> recipients = quest.GetRoundUser(5);
    assert(recipients.size() == 2 && HasId(recipients, 2) && HasId(recipients, 3));
    assert(!HasId(recipients, 4) && !HasId(recipients, 5) &&
        !HasId(recipients, 6) && !HasId(recipients, 7));

    // Fixed rule: points inside the new widescreen AOI but outside the original
    // reward rectangle must not receive the area reward.
    AddPlayer(8, 1964, 2372, 61, 74, 10); // +964, +372 (1280x720 worst case)
    AddPlayer(9, 2444, 2572, 76, 80, 10); // +1444, +572 (1920x1080 worst case)
    AddRoster(8);
    AddRoster(9);
    recipients = quest.GetRoundUser(5);
    assert(recipients.size() == 2 && !HasId(recipients, 8) && !HasId(recipients, 9));

    // Invalid NPC ids cannot read outside the array or award anyone.
    assert(quest.GetRoundUser(-1).empty());
    assert(quest.GetRoundUser(MAX_NPC_LIST).empty());
}

static void TestPartyExpEligibility()
{
    ClearFixture();
    CHARLIST& actor = AddPlayer(1, 100, 100, 100, 100, 50);
    actor.Name = "Actor";
    actor.party[0].On = true;
    actor.party[0].Name = "ExactUpper";
    actor.party[1].On = true;
    actor.party[1].Name = "ExactLower";
    actor.party[2].On = true;
    actor.party[2].Name = "TooHigh";
    actor.party[3].On = true;
    actor.party[3].Name = "DeadNear";
    actor.party[4].On = false;
    actor.party[4].Name = "OffMember";
    actor.party[5].On = true;
    actor.party[5].Name = "WrongRange";

    AddPlayer(2, 0, 0, 115, 115, 85).Name = "ExactUpper"; // +15,+15, level +35
    AddPlayer(3, 0, 0, 85, 85, 30).Name = "ExactLower";   // -15,-15
    AddPlayer(4, 0, 0, 116, 100, 50).Name = "WrongRange"; // +16 X
    AddPlayer(5, 0, 0, 100, 84, 50).Name = "WrongRange";  // -16 Y
    AddPlayer(6, 0, 0, 100, 115, 50).Name = "DeadNear";
    players[6].dead = true;
    AddPlayer(7, 0, 0, 100, 100, 50).Name = "Stranger";   // near, not in party
    AddPlayer(8, 0, 0, 100, 100, 86).Name = "TooHigh";    // level delta 36
    AddPlayer(9, 0, 0, 100, 100, 50).Name = "OffMember";  // party slot is off
    AddPlayer(10, 0, 0, 50, 50, 50).Name = "ExactUpper";  // eligible party, far outside box

    AddRoster(1); // actor itself is excluded even if listed
    AddRoster(2);
    AddRoster(3);
    AddRoster(4);
    AddRoster(5);
    AddRoster(6);
    AddRoster(7);
    AddRoster(8);
    AddRoster(9);
    AddRoster(10);
    AddRoster(2);  // duplicate roster entry must not award twice
    AddRoster(99); // stale roster id is ignored

    CHARLIST* selected[MAX_PARTY_MEMBER] = {};
    const int count = CollectPartyExpCandidates(&actor, selected, MAX_PARTY_MEMBER);
    assert(count == 2);
    assert((selected[0] == &players[2] && selected[1] == &players[3]) ||
        (selected[0] == &players[3] && selected[1] == &players[2]));

    // The helper respects a smaller output capacity without overflowing.
    CHARLIST* one[1] = {};
    assert(CollectPartyExpCandidates(&actor, one, 1) == 1);
    assert(CollectPartyExpCandidates(nullptr, selected, MAX_PARTY_MEMBER) == 0);
    assert(CollectPartyExpCandidates(&actor, nullptr, MAX_PARTY_MEMBER) == 0);
    assert(CollectPartyExpCandidates(&actor, selected, 0) == 0);
}

int main()
{
    TestRewardEligibility();
    TestPartyExpEligibility();
    std::puts("Production reward and party-EXP eligibility decoupled from AOI passed");
    return 0;
}
