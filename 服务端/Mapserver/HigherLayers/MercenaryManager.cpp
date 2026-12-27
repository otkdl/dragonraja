// MercenaryManager.cpp -- task-79 first vertical slice.
// Server-only, isolated-DB oriented.  See MercenaryManager.h header comment.
#include "..\stdafx.h"
#include "MercenaryManager.h"
#include "Npclist.h"
#include "Npc_pattern.h"
#include "CharInfo.h"
#include "Area.h"
#include "BattleManager.h"
#include "Chatting.h"
#include "Map.h"
#include "CItem.h"
#include "../../Library/Shared/MercenaryModePolicy.h"
#include "../../Library/Shared/MercenaryEquipPolicy.h"

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>
#include <cstdarg>
#include <math.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>

extern t_connection connections[];
extern char MapName[];
extern char GameServerDataPath[];
extern int MapNumber;
extern CHARLIST *CheckServerId(WORD id);
extern int Querry_SQL(LPSTR szQuerry, HDBC hdbc);
extern HDBC hDBC;
extern void SendModifyPositionNPC(t_connection c[], int npc);
extern void killCharacter(CHARLIST *a, CHARLIST *d);
extern void SendCharacterCondition(CHARLIST *lpChar, int change_HP);
extern char MapName[MAX_PATH];
extern void TransArea(BYTE nType, CHARLIST *pTarget, int nX, int nY);
extern bool GmDevSelfIsGmModeOn(int cn);
extern void SendServerEachItem(const POS *pos, const ItemAttr *item, const int cn);

namespace {

const int MERC_CLASS_WARRIOR = 1;
const int MERC_CLASS_MAGE = 2;
const int MERC_CLASS_PRIEST = 3;
const int MERC_CLASS_ROGUE = 4;
const int MERC_STATE_NONE = 0;
const int MERC_STATE_ACTIVE = 1;
const int MERC_STATE_DEAD = 2;
// task-168: mode ids are the frozen wire/DB ids shared with the client and tools.
const int MERC_MODE_FOLLOW = MercenaryModePolicy::Follow;
const int MERC_MODE_HOLD = MercenaryModePolicy::Hold;
const int MERC_MODE_STOP = MercenaryModePolicy::Stop;
const int MERC_MODE_ATTACK = MercenaryModePolicy::FollowAttack; // wire id 3; UI name "跟随+攻击"
// task-168 default: a brand-new mercenary (or an invalid/out-of-range stored
// value) is "跟随+攻击" = follow when no target, attack first when a monster target exists.
// Valid stored 0/1/2/3 are explicit choices and are never rewritten.
const int MERC_MODE_DEFAULT = MercenaryModePolicy::Default;
const int MERC_MAX_LEVEL_HARD = 100;
// task-136: reference player gaits.  Sprite 000/001 AniTable: walk = 711 ms/tile,
// run = 426 ms/tile at player base move power 50 (GetMovePower for players = 50 + shoes).
const int kPlayerWalkMs = 711;
const int kPlayerRunMs = 426;

struct MercConfig
{
    int enabled = 1;
    int autoMigrate = 0;
    std::string dbName;        // optional separate DB on same isolated MySQL (e.g. merc_tmp)
    int expPercent = 25;       // % of owner base exp, independent; never 100x player rate
    int maxLevel = 100;
    int followGapTiles = 4;
    int followTeleportTiles = 10; // task-136: farther than this many tiles => instant relocate beside owner
    int followStopTiles = 2;      // task-136: preferred follow-slot radius around owner (side/back)
    int aggroRangeTiles = 10;
    int barNpcNo = 76;         // Master of store (SCHOLIUM2 has 73..80, no 72)
    int hospitalNpcNo = 79;    // Master of Alchemy acts as healer
    int interactRangeTiles = 8;
    int reviveCost = 0;
    int maxPerMap = 64;
    int attackIntervalMs = 1800;
    // task-123: "MAP:x1,y1,x2,y2,x3,y3,x4,y4;MAP:..." seated bar-NPC seats.
    // Empty => test location only (SCHOLIUM2 newbie village).  Main-city bar
    // placements are opt-in through mercenary.ini so no city is hard-coded.
    std::string barNpcMaps;
};

struct MercRow
{
    bool exists = false;
    int ownerCharId = 0;
    int mercClass = 0;
    std::string name;
    int level = 1;
    long long exp = 0;
    int state = MERC_STATE_NONE;
    int mode = MERC_MODE_DEFAULT; // task-168: new row default = "跟随+攻击"
    int hp = 0;
    int eq[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

struct OwnerState
{
    std::string ownerName;
    int ownerCn = -1;
    int ownerCharId = 0;
    MercRow row;                       // current view: active/dead row, else most recent archive
    std::map<int, MercRow> saved;      // task-129: archived rows by class (state=none), excluding row
    int npcId = -1;
    DWORD nextAttackTick = 0;
    DWORD lastPersistTick = 0;
    int lastTarget = -1;
    // task-136: follow-move bookkeeping (in-memory only).
    int followGoalX = -1, followGoalY = -1;
    int followOwnerX = -1, followOwnerY = -1;
    DWORD followPlanTick = 0;
    DWORD lastTeleportTick = 0;
    DWORD lastYieldTick = 0;
    bool dirty = false;
    bool loaded = false;
    // task-113 (M1): per-mercenary skill cooldowns and a small "energy" pool.
    // Energy regenerates 5/s up to 100; it is an in-memory M1 resource (not in DB).
    DWORD nextSkillTick[5] = {0, 0, 0, 0, 0};
    int energy = 100;
    DWORD lastEnergyTick = 0;
    DWORD skillNoticeTick = 0;
};

MercConfig g_cfg;
std::map<std::string, OwnerState> g_owners;
std::string g_auditPath;
DWORD g_lastInitTick = 0;
bool g_inited = false;
bool g_dbWarned = false;
bool g_schemaChecked = false;
bool g_schemaPerClass = false;
bool g_needReloadConfig = false;
DWORD g_lastAutoSaveTick = 0;

const char *kClassNames[5] = {"", "Warrior", "Mage", "Priest", "Rogue"};
const int kClassSprNo[5] = {1, 81, 84, 85, 83};
// Existing humanoid templates used only for the class sprite/name seed.  Stats
// (HP/attack/defence/level) are overridden per mercenary via the hooks above.
const int kClassNpcIndex[5] = {1, 381, 384, 385, 383};
const int kClassHpBonus[5] = {0, 40, -10, 0, 0};
const int kClassAtkBase[5] = {0, 9, 6, 5, 10};
const int kClassDefBonus[5] = {0, 4, 0, 1, 0};

// task-123: four seated mercenary-bar NPCs.  Default is the SCHOLIUM2 newbie-village
// TEST seat row next to NPC #76 (Master of store, tile 148,44).  Final city bars are
// configured per map through [mercenary] BarNpcMaps.  Class index == i+1; the NPC
// uses the class sprite/template and a chair (ChairNum 1, client chair sprite).
const int kBarNpcCount = 4;
const int kBarNpcDefaultX[4] = {142, 143, 144, 145};
const int kBarNpcDefaultY[4] = {43, 43, 43, 43};
const char *kBarNpcNames[5] = {"", "独酌·战士", "独酌·法师", "独酌·祭司", "独酌·盗贼"};
const char *kBarNpcHostName = "佣兵酒吧";
int g_barNpcSlots[4] = {-1, -1, -1, -1};
DWORD g_lastBarSpawnTry = 0;

struct BarMapPlacement
{
    std::string map;
    int x[4];
    int y[4];
    bool has[4];
};
std::vector<BarMapPlacement> g_barMaps;
std::string Trim(const std::string &s);
void LoadMercEquipAttrs();

void ParseBarNpcMaps(const std::string &raw)
{
    g_barMaps.clear();
    size_t start = 0;
    while (start <= raw.size())
    {
        size_t semi = raw.find(';', start);
        std::string entry = Trim(raw.substr(start, semi == std::string::npos ? std::string::npos : semi - start));
        if (!entry.empty())
        {
            size_t colon = entry.find(':');
            if (colon != std::string::npos)
            {
                BarMapPlacement bp;
                bp.map = Trim(entry.substr(0, colon));
                for (int k = 0; k < 4; ++k) { bp.x[k] = 0; bp.y[k] = 0; bp.has[k] = false; }
                int vals[8] = {0};
                int n = 0;
                const char *p = entry.c_str() + colon + 1;
                while (n < 8)
                {
                    char *end = 0;
                    long v = strtol(p, &end, 10);
                    if (end == p) break;
                    vals[n++] = (int)v;
                    p = end;
                    while (*p == ',' || *p == ' ' || *p == '\t') ++p;
                }
                for (int k = 0; k < 4; ++k)
                {
                    if (2 * k + 1 < n) { bp.x[k] = vals[2 * k]; bp.y[k] = vals[2 * k + 1]; bp.has[k] = true; }
                }
                if (!bp.map.empty() && bp.has[0]) g_barMaps.push_back(bp);
            }
        }
        if (semi == std::string::npos) break;
        start = semi + 1;
    }
    if (g_barMaps.empty())
    {
        // Built-in defaults.  First row = SCHOLIUM2 newbie-village TEST seats
        // (kept so QA can click immediately).  The city rows are anchored to the
        // "Master of Bar" (#72) NPC positions read from each city's .skb; they
        // are configuration defaults and NOT live-verified in task-123 (see
        // docs/MERC-GAME-UI报告.md).  BarNpcMaps in mercenary.ini overrides all.
        static const char *kDefaultBarMaps =
            "SCHOLIUM2:142,43,143,43,144,43,145,43;"
            "K_SUNG2:50,104,51,104,52,104,53,104;"
            "SUNG_TILE_00:149,191,150,191,151,191,152,191;"
            "RENES_C:113,130,114,130,115,130,116,130;"
            "IRAMUS:75,68,76,68,77,68,78,68;"
            "BIS_I:68,309,69,309,70,309,71,309;"
            "DEP:354,534,355,534,356,534,357,534;"
            "TYNEN:356,251,357,251,358,251,359,251;"
            "BARANTAN:277,228,278,228,279,228,280,228;"
            "HEGMONIA:18,478,19,478,20,478,21,478;"
            "JOLRAN:311,352,312,352,313,352,314,352";
        BarMapPlacement bp;
        const char *p = kDefaultBarMaps;
        while (*p)
        {
            const char *semi = strchr(p, ';');
            std::string entry(p, semi ? (size_t)(semi - p) : strlen(p));
            size_t colon = entry.find(':');
            if (colon != std::string::npos)
            {
                BarMapPlacement d;
                d.map = entry.substr(0, colon);
                for (int k = 0; k < 4; ++k) { d.x[k] = 0; d.y[k] = 0; d.has[k] = false; }
                int vals[8] = {0}; int n = 0;
                const char *q = entry.c_str() + colon + 1;
                while (n < 8)
                {
                    char *end = 0; long v = strtol(q, &end, 10);
                    if (end == q) break;
                    vals[n++] = (int)v; q = end;
                    while (*q == ',' || *q == ' ') ++q;
                }
                for (int k = 0; k < 4; ++k)
                    if (2 * k + 1 < n) { d.x[k] = vals[2 * k]; d.y[k] = vals[2 * k + 1]; d.has[k] = true; }
                if (d.has[0]) g_barMaps.push_back(d);
            }
            if (!semi) break;
            p = semi + 1;
        }
    }
}

const char *kSkillNames[5][5] = {
    {"", "", "", "", ""},
    {"Taunt", "ShieldWall", "BattleCry", "CrushingBlow", "IronGuardian"},
    {"MagicMissile", "FrostNova", "ArcaneShield", "ChainLightning", "Meteor"},
    {"Heal", "MassHeal", "HolyShield", "Purify", "HolyJudgement"},
    {"RangedShot", "Pickpocket", "PoisonArrow", "RapidFire", "ShadowStrike"},
};

std::string Trim(const std::string &s)
{
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

std::string Lower(std::string s)
{
    for (size_t i = 0; i < s.size(); ++i)
        if (s[i] >= 'A' && s[i] <= 'Z') s[i] = (char)(s[i] - 'A' + 'a');
    return s;
}

int ParseClass(const std::string &raw)
{
    std::string s = Lower(raw);
    if (s == "1" || s == "warrior" || s == "war" || s == "w") return MERC_CLASS_WARRIOR;
    if (s == "2" || s == "mage" || s == "mag" || s == "m") return MERC_CLASS_MAGE;
    if (s == "3" || s == "priest" || s == "pri" || s == "p") return MERC_CLASS_PRIEST;
    if (s == "4" || s == "rogue" || s == "rog" || s == "r") return MERC_CLASS_ROGUE;
    return 0;
}

std::string ClassName(int cls)
{
    return (cls >= 1 && cls <= 4) ? kClassNames[cls] : "?";
}

std::string MercName(int cls)
{
    return std::string("Merc-") + ClassName(cls);
}

std::string SqlEscape(const std::string &in)
{
    std::string out;
    out.reserve(in.size() + 8);
    for (size_t i = 0; i < in.size(); ++i)
    {
        char c = in[i];
        if (c == '\\' || c == '\'') out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

std::string MercTableName()
{
    // dbName is validated to [A-Za-z0-9_] only in LoadConfig; empty = current DB.
    return g_cfg.dbName.empty() ? std::string("mercenary") : (g_cfg.dbName + ".mercenary");
}

std::string TimestampNow()
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    char buf[64];
    sprintf(buf, "%04d-%02d-%02d %02d:%02d:%02d.%03d",
            st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, st.wMilliseconds);
    return buf;
}

void Audit(const std::string &op, const std::string &owner, const std::string &detail)
{
    if (g_auditPath.empty()) return;
    FILE *fp = fopen(g_auditPath.c_str(), "ab");
    if (!fp) return;
    fprintf(fp, "{\"ts\":\"%s\",\"op\":\"MERC_%s\",\"owner\":\"%s\",\"map\":\"%s\",\"detail\":\"%s\"}\n",
            TimestampNow().c_str(), op.c_str(), SqlEscape(owner).c_str(), SqlEscape(MapName).c_str(), SqlEscape(detail).c_str());
    fflush(fp);
    fclose(fp);
}

void Log(const char *fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    MyLog(LOG_NORMAL, "Mercenary: %s", buf);
}

struct SqlStmt
{
    SQLHSTMT h = NULL;
    bool ok = false;
    SqlStmt() { ok = (hDBC != NULL && SQLAllocStmt(hDBC, &h) == SQL_SUCCESS); }
    ~SqlStmt() { if (h) SQLFreeStmt(h, SQL_DROP); }
};

bool DbExec(const std::string &sql, bool quiet = false)
{
    if (!hDBC) { if (!quiet) Log("DB handle not ready"); return false; }
    SqlStmt s;
    if (!s.ok) return false;
    SQLRETURN r = SQLExecDirect(s.h, (SQLCHAR *)sql.c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(r))
    {
        if (!quiet && !g_dbWarned)
        {
            char state[8] = {0}, msg[512] = {0};
            SQLINTEGER native = 0;
            SQLSMALLINT diagLen = 0;
            SQLGetDiagRec(SQL_HANDLE_STMT, s.h, 1, (SQLCHAR *)state, &native, (SQLCHAR *)msg, sizeof(msg), &diagLen);
            Log("SQL failed (%s): %s", state, msg);
            g_dbWarned = true;
        }
        return false;
    }
    return true;
}

// task-129: one owner can now own several saved class records.  Load every row,
// ordered with the current (active/dead) row first; archived rows are state=none.
bool DbLoadRows(const std::string &owner, std::vector<MercRow> &rows)
{
    rows.clear();
    if (!hDBC) return false;
    char q[1200];
    snprintf(q, sizeof(q),
             "SELECT owner_char_id, merc_class, name, level, exp, state, mode, hp, eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8 "
             "FROM %s WHERE owner_name='%s' ORDER BY (CASE WHEN state<>0 THEN 0 ELSE 1 END), merc_class ASC",
             MercTableName().c_str(), SqlEscape(owner).c_str());
    SqlStmt s;
    if (!s.ok) return false;
    SQLRETURN r = SQLExecDirect(s.h, (SQLCHAR *)q, SQL_NTS);
    if (!SQL_SUCCEEDED(r))
    {
        if (!g_dbWarned)
        {
            char state[8] = {0}, msg[512] = {0};
            SQLINTEGER native = 0; SQLSMALLINT diagLen = 0;
            SQLGetDiagRec(SQL_HANDLE_STMT, s.h, 1, (SQLCHAR *)state, &native, (SQLCHAR *)msg, sizeof(msg), &diagLen);
            Log("DB load failed (%s): %s -- did you run sql/mercenary-schema.sql?", state, msg);
            g_dbWarned = true;
        }
        return false;
    }
    while (SQL_SUCCEEDED(r = SQLFetch(s.h)))
    {
        MercRow row;
        SQLLEN ind = 0;
        SQLINTEGER iv = 0;
        char buf[64] = {0};
        long long lv = 0;
#define GET_I(col, dst) do { iv = 0; ind = 0; if (SQL_SUCCEEDED(SQLGetData(s.h, col, SQL_C_SLONG, &iv, sizeof(iv), &ind)) && ind != SQL_NULL_DATA) (dst) = (int)iv; } while(0)
        GET_I(1, row.ownerCharId);
        GET_I(2, row.mercClass);
        memset(buf, 0, sizeof(buf));
        if (SQL_SUCCEEDED(SQLGetData(s.h, 3, SQL_C_CHAR, buf, sizeof(buf), &ind)) && ind != SQL_NULL_DATA) row.name = buf;
        GET_I(4, row.level);
        lv = 0; ind = 0;
        if (SQL_SUCCEEDED(SQLGetData(s.h, 5, SQL_C_SBIGINT, &lv, sizeof(lv), &ind)) && ind != SQL_NULL_DATA) row.exp = lv;
        GET_I(6, row.state);
        GET_I(7, row.mode);
        row.mode = MercenaryModePolicy::Normalize(row.mode); // task-168: valid stored 0..3 kept; bad/NULL -> default
        GET_I(8, row.hp);
        for (int i = 0; i < 8; ++i) GET_I(9 + i, row.eq[i]);
#undef GET_I
        row.exists = true;
        rows.push_back(row);
    }
    return true;
}

// Fill st.row (the single active/dead record, else one archived record for the
// legacy status view) and st.saved (all other archived class records).
void LoadOwnerRows(OwnerState &st)
{
    std::vector<MercRow> rows;
    st.row = MercRow();
    st.saved.clear();
    if (!DbLoadRows(st.ownerName, rows)) return;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        MercRow r = rows[i];
        const int key = (r.mercClass >= 1 && r.mercClass <= 4) ? r.mercClass : 1;
        if (!st.row.exists && r.state != MERC_STATE_NONE)
        {
            st.row = r;
        }
        else
        {
            // Defensive: a legacy/broken DB with two non-archived rows must never
            // give the owner two active mercenaries in memory.
            r.state = MERC_STATE_NONE;
            // task-168: archived rows keep their stored mode (restored verbatim).
            st.saved[key] = r;
        }
    }
    if (!st.row.exists && !st.saved.empty())
    {
        std::map<int, MercRow>::iterator it = st.saved.begin();
        st.row = it->second;
        st.saved.erase(it);
    }
}

// task-129: true when the mercenary table has the multi-class PK
// (owner_name, merc_class).  The old single-row-per-owner schema must not be used
// for a cross-class replace: its PK would overwrite the old mercenary row.
bool SchemaSupportsPerClass()
{
    if (g_schemaChecked) return g_schemaPerClass;
    g_schemaChecked = true;
    g_schemaPerClass = false;
    if (!hDBC) return false;
    char q[640];
    if (g_cfg.dbName.empty())
        snprintf(q, sizeof(q), "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA=DATABASE() AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class'");
    else
        snprintf(q, sizeof(q), "SELECT COUNT(*) FROM information_schema.STATISTICS WHERE TABLE_SCHEMA='%s' AND TABLE_NAME='mercenary' AND INDEX_NAME='PRIMARY' AND COLUMN_NAME='merc_class'", g_cfg.dbName.c_str());
    SqlStmt s;
    if (!s.ok) return false;
    if (!SQL_SUCCEEDED(SQLExecDirect(s.h, (SQLCHAR *)q, SQL_NTS))) return false;
    if (!SQL_SUCCEEDED(SQLFetch(s.h))) return false;
    SQLINTEGER cnt = 0;
    SQLLEN ind = 0;
    if (SQL_SUCCEEDED(SQLGetData(s.h, 1, SQL_C_SLONG, &cnt, sizeof(cnt), &ind)) && ind != SQL_NULL_DATA)
        g_schemaPerClass = (cnt > 0);
    Log("schema multi-class=%d (db=%s, PK has merc_class=%d)", g_schemaPerClass ? 1 : 0,
        g_cfg.dbName.empty() ? "(current)" : g_cfg.dbName.c_str(), (int)cnt);
    return g_schemaPerClass;
}

bool DbSaveRow(const std::string &owner, const MercRow &row)
{
    std::string sql;
    char head[512];
    // task-113: created_at set on first insert, dismissed_at reflects state (state=0 means
    // archived/dismissed; active/dead clears it), owner_char_id is written on first hire.
    const char *dismissed = (row.state == MERC_STATE_NONE) ? "NOW()" : "NULL";
    snprintf(head, sizeof(head), "INSERT INTO %s (owner_name, owner_char_id, merc_class, name, level, exp, state, mode, hp, eq1,eq2,eq3,eq4,eq5,eq6,eq7,eq8, created_at, updated_at, dismissed_at) VALUES ('%s', %d, %d, '%s', %d, %lld, %d, %d, %d, ",
             MercTableName().c_str(), SqlEscape(owner).c_str(), row.ownerCharId, row.mercClass, SqlEscape(row.name).c_str(), row.level, row.exp, row.state, row.mode, row.hp);
    sql = head;
    for (int i = 0; i < 8; ++i)
    {
        char b[24]; sprintf(b, "%d%s", row.eq[i], (i == 7) ? "" : ","); sql += b;
    }
    char tail[768];
    snprintf(tail, sizeof(tail),
             ", NOW(), NOW(), %s) ON DUPLICATE KEY UPDATE owner_char_id=VALUES(owner_char_id), merc_class=VALUES(merc_class), name=VALUES(name), level=VALUES(level), exp=VALUES(exp), state=VALUES(state), mode=VALUES(mode), hp=VALUES(hp), eq1=VALUES(eq1),eq2=VALUES(eq2),eq3=VALUES(eq3),eq4=VALUES(eq4),eq5=VALUES(eq5),eq6=VALUES(eq6),eq7=VALUES(eq7),eq8=VALUES(eq8), created_at=IFNULL(created_at,NOW()), dismissed_at=VALUES(dismissed_at), updated_at=NOW()",
             dismissed);
    sql += tail;
    return DbExec(sql, true);
}

void LoadConfig()
{
    char ini[MAX_PATH] = {0};
    snprintf(ini, sizeof(ini), "%s\\mercenary.ini", GameServerDataPath);
    g_cfg.enabled = GetPrivateProfileIntA("mercenary", "Enabled", 1, ini);
    g_cfg.autoMigrate = GetPrivateProfileIntA("mercenary", "AutoMigrate", 0, ini);
    char dbBuf[64] = {0};
    GetPrivateProfileStringA("mercenary", "DbName", "", dbBuf, sizeof(dbBuf), ini);
    g_cfg.dbName.clear();
    bool dbNameOk = true;
    for (size_t i = 0; dbBuf[i]; ++i)
    {
        char c = dbBuf[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_')) { dbNameOk = false; break; }
        g_cfg.dbName.push_back(c);
    }
    if (!dbNameOk || g_cfg.dbName.size() > 48) g_cfg.dbName.clear();
    g_cfg.expPercent = GetPrivateProfileIntA("mercenary", "ExpPercent", 25, ini);
    g_cfg.maxLevel = GetPrivateProfileIntA("mercenary", "MaxLevel", 100, ini);
    g_cfg.followGapTiles = GetPrivateProfileIntA("mercenary", "FollowGapTiles", 4, ini);
    g_cfg.followTeleportTiles = GetPrivateProfileIntA("mercenary", "FollowTeleportTiles", 10, ini);
    g_cfg.followStopTiles = GetPrivateProfileIntA("mercenary", "FollowStopTiles", 2, ini);
    g_cfg.aggroRangeTiles = GetPrivateProfileIntA("mercenary", "AggroRangeTiles", 10, ini);
    g_cfg.barNpcNo = GetPrivateProfileIntA("mercenary", "BarNpcNo", 76, ini);
    g_cfg.hospitalNpcNo = GetPrivateProfileIntA("mercenary", "HospitalNpcNo", 79, ini);
    g_cfg.interactRangeTiles = GetPrivateProfileIntA("mercenary", "InteractRangeTiles", 8, ini);
    g_cfg.reviveCost = GetPrivateProfileIntA("mercenary", "ReviveCost", 0, ini);
    g_cfg.maxPerMap = GetPrivateProfileIntA("mercenary", "MaxPerMap", 64, ini);
    g_cfg.attackIntervalMs = GetPrivateProfileIntA("mercenary", "AttackIntervalMs", 1800, ini);
    {
        char barBuf[1024] = {0};
        GetPrivateProfileStringA("mercenary", "BarNpcMaps", "", barBuf, sizeof(barBuf), ini);
        g_cfg.barNpcMaps = barBuf;
        ParseBarNpcMaps(g_cfg.barNpcMaps);
    }
    if (g_cfg.expPercent < 0) g_cfg.expPercent = 0;
    if (g_cfg.expPercent > 100) g_cfg.expPercent = 100; // independent of player 100x; keep sane
    if (g_cfg.maxLevel < 1) g_cfg.maxLevel = 1;
    if (g_cfg.maxLevel > MERC_MAX_LEVEL_HARD) g_cfg.maxLevel = MERC_MAX_LEVEL_HARD;
    if (g_cfg.followGapTiles < 1) g_cfg.followGapTiles = 1;
    if (g_cfg.followGapTiles > 8) g_cfg.followGapTiles = 8;
    if (g_cfg.followTeleportTiles < g_cfg.followGapTiles + 2) g_cfg.followTeleportTiles = g_cfg.followGapTiles + 2;
    if (g_cfg.followTeleportTiles > 30) g_cfg.followTeleportTiles = 30;
    if (g_cfg.followStopTiles < 1) g_cfg.followStopTiles = 1;
    if (g_cfg.followStopTiles > 3) g_cfg.followStopTiles = 3;
    if (g_cfg.aggroRangeTiles < 1) g_cfg.aggroRangeTiles = 1;
    if (g_cfg.maxPerMap < 1) g_cfg.maxPerMap = 1;
    if (g_cfg.attackIntervalMs < 300) g_cfg.attackIntervalMs = 300;
    g_schemaChecked = false; // task-129: re-probe the DB schema after a config reload
}

void EnsureInitialized()
{
    if (g_inited) return;
    g_inited = true;
    LoadConfig();
    if (g_auditPath.empty())
        g_auditPath = std::string(GameServerDataPath) + "\\mercenary-audit.jsonl";
    if (g_cfg.autoMigrate)
    {
        // task-129: fresh installs get the multi-class schema directly.  Existing
        // single-row-per-owner tables are upgraded in place by the two ALTERs below;
        // each ALTER fails harmlessly once the target shape is already present.
        std::string sql = std::string("CREATE TABLE IF NOT EXISTS ") + MercTableName() + " ("
            "owner_name VARCHAR(32) NOT NULL,"
            "owner_char_id INT NOT NULL DEFAULT 0,"
            "merc_class TINYINT UNSIGNED NOT NULL DEFAULT 1,"
            "name VARCHAR(32) NOT NULL DEFAULT '',"
            "level INT NOT NULL DEFAULT 1,"
            "exp BIGINT NOT NULL DEFAULT 0,"
            "state TINYINT NOT NULL DEFAULT 0,"
            "mode TINYINT NOT NULL DEFAULT 3," // task-168: fresh table default = 跟随+攻击 (old rows untouched)
            "hp INT NOT NULL DEFAULT 0,"
            "eq1 INT NOT NULL DEFAULT 0,eq2 INT NOT NULL DEFAULT 0,eq3 INT NOT NULL DEFAULT 0,eq4 INT NOT NULL DEFAULT 0,"
            "eq5 INT NOT NULL DEFAULT 0,eq6 INT NOT NULL DEFAULT 0,eq7 INT NOT NULL DEFAULT 0,eq8 INT NOT NULL DEFAULT 0,"
            "created_at DATETIME NULL, updated_at DATETIME NULL, dismissed_at DATETIME NULL,"
            "active_owner VARCHAR(32) GENERATED ALWAYS AS (CASE WHEN state IN (1,2) THEN owner_name ELSE NULL END) STORED,"
            "PRIMARY KEY (owner_name, merc_class),"
            "UNIQUE KEY uniq_merc_active_owner (active_owner)"
            ") ENGINE=InnoDB DEFAULT CHARSET=utf8mb4";
        DbExec(sql, false);
        const std::string tbl = MercTableName();
        if (DbExec("ALTER TABLE " + tbl + " DROP PRIMARY KEY, ADD PRIMARY KEY (owner_name, merc_class)", true))
            Log("AutoMigrate: upgraded PK to (owner_name, merc_class)");
        if (DbExec("ALTER TABLE " + tbl + " ADD COLUMN active_owner VARCHAR(32) GENERATED ALWAYS AS (CASE WHEN state IN (1,2) THEN owner_name ELSE NULL END) STORED, ADD UNIQUE KEY uniq_merc_active_owner (active_owner)", true))
            Log("AutoMigrate: added active_owner unique key (at most one active/dead mercenary per owner)");
        g_schemaChecked = false;
        Log("AutoMigrate=1: mercenary table ensure attempted (explicit sql/mercenary-schema.sql is preferred)");
    }
    Log("enabled=%d auto_migrate=%d db=%s exp_percent=%d max_level=%d bar_npc=%d hospital_npc=%d follow_gap=%d follow_teleport=%d follow_stop=%d aggro_range=%d",
        g_cfg.enabled, g_cfg.autoMigrate, g_cfg.dbName.empty() ? "(current)" : g_cfg.dbName.c_str(), g_cfg.expPercent, g_cfg.maxLevel,
        g_cfg.barNpcNo, g_cfg.hospitalNpcNo, g_cfg.followGapTiles, g_cfg.followTeleportTiles, g_cfg.followStopTiles, g_cfg.aggroRangeTiles);
    for (size_t i = 0; i < g_barMaps.size(); ++i)
        Log("bar placement map=%s seats=%d,%d %d,%d %d,%d %d,%d", g_barMaps[i].map.c_str(),
            g_barMaps[i].x[0], g_barMaps[i].y[0], g_barMaps[i].x[1], g_barMaps[i].y[1],
            g_barMaps[i].x[2], g_barMaps[i].y[2], g_barMaps[i].x[3], g_barMaps[i].y[3]);
    LoadMercEquipAttrs();
}

// ---------------------------------------------------------------------------
// task-170: real player-bag <-> mercenary equipment transfer.
//
// Slot map (must match the client kEqNames / DETAIL.eq / DB eq1..eq8 order):
//   0 eq1 武器   1 eq2 副手   2 eq3 头部   3 eq4 铠甲
//   4 eq5 项链   5 eq6 鞋子   6 eq7 饰品1  7 eq8 饰品2
// Legal slot(s) come from the item's existing wear_able field, the same rule
// the player equip path uses (OP_Inv.cpp equip_able):
//   2/10 -> weapon, 3 -> offhand, 4 -> head, 5 -> armor, 6 -> necklace,
//   7 -> shoes, 8 -> accessory (eq7 first, then eq8; eq7 when both are full).
// ---------------------------------------------------------------------------
const char *kMercEquipSlotNames[8] = {"武器", "副手", "头盔", "铠甲", "项链", "鞋子", "饰品1", "饰品2"};

int MercEquipSlotForWear(int wear)
{
    return MercenaryEquipPolicy::SlotForWear(wear);
}

// Item stat helpers.  The player equip path (OP_Inv.cpp EquipItemCalcAttackPower)
// stores damage as total*10000 + random, CalcNewAc() sums GetAR_or_DH() (armor
// AC) and CalcNewHealth() sums GetPlusLife().  The mercenary hooks use the same
// item fields: attack = Damage total/random, DEF = AR_or_DH, HP max = PlusLife.
struct MercEquipDamage { int total; int random; };

MercEquipDamage MercEquipDamageOf(CItem *t)
{
    MercEquipDamage d; d.total = 0; d.random = 0;
    if (!t) return d;
    const MercenaryEquipPolicy::Damage pd = MercenaryEquipPolicy::DecodeDamage(t->GetDamage());
    d.total = pd.total;
    d.random = pd.random;
    return d;
}

int MercEquipDefenceBonus(const MercRow &row)
{
    int sum = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (row.eq[i] <= 0) continue;
        CItem *t = ItemUnit(row.eq[i]);
        // task-170 fix: the player defense formula CCharInfo::CalcNewAc() sums
        // GetAR_or_DH() over equip[0..7].  GetDefense_power() is the mount/shoe
        // movement term (CharInfo.cpp GetMovePower) and is 0 for normal armor,
        // so it must NOT be used for DEF.
        if (t) sum += t->GetAR_or_DH();
    }
    return sum;
}

int MercEquipAttackTotal(const MercRow &row)
{
    int sum = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (row.eq[i] <= 0) continue;
        CItem *t = ItemUnit(row.eq[i]);
        if (t) sum += MercEquipDamageOf(t).total;
    }
    return sum;
}

int MercEquipAttackRandom(const MercRow &row)
{
    int sum = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (row.eq[i] <= 0) continue;
        CItem *t = ItemUnit(row.eq[i]);
        if (t) sum += MercEquipDamageOf(t).random;
    }
    if (sum < 0) sum = 0;
    return sum;
}

int MercEquipWeight(const MercRow &row)
{
    int sum = 0;
    for (int i = 0; i < 8; ++i)
    {
        if (row.eq[i] <= 0) continue;
        CItem *t = ItemUnit(row.eq[i]);
        if (t) sum += t->GetWeight();
    }
    return sum;
}

int MercEquipDefenceFor(const MercRow &row)
{
    const int cls = row.mercClass;
    return 2 + row.level + ((cls >= 1 && cls <= 4) ? kClassDefBonus[cls] : 0) + MercEquipDefenceBonus(row);
}

int MercEquipAttackFor(const MercRow &row)
{
    const int cls = row.mercClass;
    const int base = (cls >= 1 && cls <= 4) ? kClassAtkBase[cls] : 7;
    int atk = base + row.level * 2 + MercEquipAttackTotal(row);
    if (atk < 1) atk = 1;
    return atk;
}

int MaxHpFor(const MercRow &row)
{
    int base = 120 + row.level * 30 + ((row.mercClass >= 1 && row.mercClass <= 4) ? kClassHpBonus[row.mercClass] : 0);
    for (int i = 0; i < 8; ++i)
    {
        if (row.eq[i] <= 0) continue;
        CItem *t = ItemUnit(row.eq[i]);
        if (t) base += t->GetPlusLife();
    }
    if (base < 1) base = 1;
    return base;
}

// ---- task-170: exact ItemAttr sidecar ------------------------------------
// mercenary.eq1..eq8 are INT columns (item id only; schema must not change).
// The full ItemAttr (duration/limit/rare/durability,..., 28 bytes) is kept in
// memory + a small private sidecar file so equipping and unequipping/returning a
// used/enhanced item preserves its exact attributes.  DB mercenary.eqN stays the
// authoritative item id; a sidecar record is only accepted when its item_no
// matches eqN.  If the sidecar is missing (e.g. legacy eq data written before
// this feature), the returned item is reconstructed from the item table via
// GenerateItem(id) - the same defaults a fresh drop would have.
struct MercEquipAttrRec
{
    char owner[40];
    int mercClass;
    int slot;
    short itemNo;
    unsigned short reserved;
    unsigned int attr[6];
};

std::map<std::string, ItemAttr> g_mercEquipAttrs;
bool g_mercEquipAttrsLoaded = false;

std::string MercEquipAttrPath()
{
    return std::string(GameServerDataPath) + "\\mercenary-equip-attrs.dat";
}

std::string MercEquipKey(const std::string &owner, int cls, int slot)
{
    char suffix[24];
    snprintf(suffix, sizeof(suffix), "#%d#%d", cls, slot);
    return owner + suffix;
}

void LoadMercEquipAttrs()
{
    if (g_mercEquipAttrsLoaded) return;
    g_mercEquipAttrsLoaded = true;
    g_mercEquipAttrs.clear();
    FILE *fp = fopen(MercEquipAttrPath().c_str(), "rb");
    if (!fp) return;
    MercEquipAttrRec rec;
    int n = 0;
    while (fread(&rec, sizeof(rec), 1, fp) == 1)
    {
        char owner[40];
        memcpy(owner, rec.owner, sizeof(owner));
        owner[sizeof(owner) - 1] = 0;
        if (!owner[0] || rec.itemNo <= 0 || rec.slot < 0 || rec.slot > 7) continue;
        ItemAttr ia;
        memset(&ia, 0, sizeof(ia));
        ia.item_no = rec.itemNo;
        for (int i = 0; i < 6; ++i) ia.attr[i] = rec.attr[i];
        g_mercEquipAttrs[MercEquipKey(owner, rec.mercClass, rec.slot)] = ia;
        ++n;
    }
    fclose(fp);
    if (n > 0) Log("loaded %d saved equip item-attribute records", n);
}

void SaveMercEquipAttrs()
{
    const std::string path = MercEquipAttrPath();
    const std::string tmp = path + ".tmp";
    FILE *fp = fopen(tmp.c_str(), "wb");
    if (!fp) { Log("equip attr sidecar write failed (attrs kept in memory only)"); return; }
    for (std::map<std::string, ItemAttr>::const_iterator it = g_mercEquipAttrs.begin(); it != g_mercEquipAttrs.end(); ++it)
    {
        const std::string &k = it->first;
        const size_t s2 = k.rfind('#');
        if (s2 == std::string::npos || s2 == 0) continue;
        const size_t s1 = k.rfind('#', s2 - 1);
        if (s1 == std::string::npos) continue;
        MercEquipAttrRec rec;
        memset(&rec, 0, sizeof(rec));
        const std::string owner = k.substr(0, s1);
        strncpy(rec.owner, owner.c_str(), sizeof(rec.owner) - 1);
        rec.mercClass = atoi(k.substr(s1 + 1, s2 - s1 - 1).c_str());
        rec.slot = atoi(k.substr(s2 + 1).c_str());
        rec.itemNo = it->second.item_no;
        for (int i = 0; i < 6; ++i) rec.attr[i] = it->second.attr[i];
        fwrite(&rec, sizeof(rec), 1, fp);
    }
    fclose(fp);
    if (!MoveFileExA(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING))
        Log("equip attr sidecar rename failed err=%lu", (unsigned long)GetLastError());
}

bool MercEquipSidecarGet(const std::string &owner, int cls, int slot, int expectItemNo, ItemAttr &out)
{
    std::map<std::string, ItemAttr>::const_iterator it = g_mercEquipAttrs.find(MercEquipKey(owner, cls, slot));
    if (it == g_mercEquipAttrs.end()) return false;
    if (expectItemNo <= 0 || it->second.item_no != expectItemNo) return false;
    out = it->second;
    return true;
}

// Resolve the ItemAttr to give back to the player for an occupied merc slot.
// Returns false when a legacy/unknown id cannot be reconstructed - callers must
// then refuse the operation and keep the slot untouched (no item loss).
bool MercEquipResolveSlotAttr(const OwnerState &st, int slot, ItemAttr &out)
{
    memset(&out, 0, sizeof(out));
    const int id = st.row.eq[slot];
    if (id <= 0) return true;
    if (MercEquipSidecarGet(st.ownerName, st.row.mercClass, slot, id, out)) return true;
    ItemAttr gen = GenerateItem(id);
    if (gen.item_no == id) { out = gen; return true; }
    return false;
}

// Verify that the ItemAttr in a player bag cell is a transferable equipment item
// for this mercenary.  On success 'wearSlot' is the canonical slot for its
// wear_able; for accessories it is 6 (eq7; caller may pick eq8).
bool MercEquipValidateItem(const ItemAttr &item, const MercRow &row, int &wearSlot, std::string &reason, std::string &msg)
{
    wearSlot = -1;
    if (item.item_no <= 0) { reason = "empty_bag"; msg = "背包格为空。"; return false; }
    const int type = item.item_no / 1000;
    CItem *t = ItemUnit(item.item_no);
    if (!t || !MercenaryEquipPolicy::IsTransferableItemType(type))
    {
        // 6 weapon, 8 armor, 9 accessory, 10 wearable etc.  Type 7 (disposable/
        // arrows) is stack-count based and eqN is an id only -> reject safely.
        reason = "not_equipment";
        msg = "该物品不是可给佣兵穿戴的装备。";
        return false;
    }
    const int wear = t->GetWearAble();
    const int slot = MercEquipSlotForWear(wear);
    if (slot < 0)
    {
        reason = "not_equipment";
        msg = "该物品不可装备给佣兵（仅武器/副手/头/甲/项链/鞋/饰品）。";
        return false;
    }
    // Existing item flags: bound / non-movable / cannot-use / house / box / seal
    // items behave like bound/quest items and must never leave the player's bag.
    const unsigned int flags = item.attr[IATTR_ATTR] & (IA2_NOTMOVE | IA2_CANNOTUSE | IA2_HOUSE | IA2_BOX | IA2_SEAL_NOR | IA2_SEAL_SPC);
    if (flags != 0)
    {
        reason = "bound";
        msg = "绑定/任务/不可转移物品不能给佣兵。";
        return false;
    }
    if (t->GetRbutton() == DIVIDE_ITEM)
    {
        reason = "stackable";
        msg = "可堆叠物品不能给佣兵（避免数量丢失）。";
        return false;
    }
    const int needLv = t->GetNeed3Lv();
    if (needLv > 0 && row.level < needLv)
    {
        char buf[96];
        snprintf(buf, sizeof(buf), "佣兵等级不足：需要 Lv.%d（当前 Lv.%d）。", needLv, row.level);
        reason = "level";
        msg = buf;
        return false;
    }
    bool classOk = false;
    switch (row.mercClass)
    {
    case MERC_CLASS_WARRIOR: classOk = t->GetClassWarriorAble() != 0; break;
    case MERC_CLASS_MAGE:    classOk = t->GetClassWizardAble() != 0; break;
    case MERC_CLASS_PRIEST:  classOk = t->GetClassClericAble() != 0; break;
    case MERC_CLASS_ROGUE:   classOk = t->GetClassThiefAble() != 0; break;
    default: classOk = false; break;
    }
    if (!classOk)
    {
        reason = "class";
        msg = std::string("该装备不适用于") + ClassName(row.mercClass) + "佣兵（职业限制）。";
        return false;
    }
    wearSlot = slot;
    return true;
}

// Apply an equipment-caused HP cap change.  Same rule as SyncEntityStats (level
// up): keep the current damage taken, i.e. HP += (newMax - oldMax), clamped to
// [1, newMax].  A cap increase heals by the delta; a cap decrease can never
// leave HP above the new cap and never kills (min 1 for an alive mercenary).
void MercEquipApplyHpCap(OwnerState &st, int oldMax, int newMax, int oldEntHp, int oldEntMax)
{
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST)
    {
        CHARLIST *n = &NPCList[st.npcId];
        if (MercenaryIsEntity(n) && n->bAlive == ALIVE_)
        {
            const int hp = MercenaryEquipPolicy::ApplyHpCap(oldEntHp, oldEntMax, newMax);
            n->HpMax = newMax;
            n->Hp = hp;
            st.row.hp = hp;
            st.dirty = true;
            return;
        }
    }
    const int hp = MercenaryEquipPolicy::ApplyHpCap(st.row.hp, oldMax, newMax);
    st.row.hp = hp;
    st.dirty = true;
}

// Persist the changed player inventory blob + the mercenary eq1..eq8/hp row in
// ONE multi-table UPDATE (atomic on InnoDB for both tables; no DB schema change).
// The inventory bytes are the exact 3x3x8 ItemAttr array the normal player save
// (update_BinaryData_to_Chr_Info) writes.  A single statement means there is no
// window where the item exists in both places or in neither.
bool DbSaveEquipAndInventory(const std::string &owner, const MercRow &row, const CHARLIST *ch)
{
    if (!hDBC || !ch || !row.exists) return false;
    const unsigned char *raw = (const unsigned char *)&ch->inv[0][0][0];
    const size_t rawSize = sizeof(ch->inv);
    static const char *hexDigits = "0123456789ABCDEF";
    std::string hex;
    hex.reserve(rawSize * 2 + 64);
    for (size_t i = 0; i < rawSize; ++i)
    {
        hex.push_back(hexDigits[(raw[i] >> 4) & 0x0F]);
        hex.push_back(hexDigits[raw[i] & 0x0F]);
    }
    char head[1024];
    int n = snprintf(head, sizeof(head),
        "UPDATE %s m JOIN chr_info c ON c.name='%s' SET m.eq1=%d, m.eq2=%d, m.eq3=%d, m.eq4=%d, m.eq5=%d, m.eq6=%d, m.eq7=%d, m.eq8=%d, m.hp=%d, m.updated_at=NOW(), c.inventory=0x",
        MercTableName().c_str(), SqlEscape(owner).c_str(),
        row.eq[0], row.eq[1], row.eq[2], row.eq[3], row.eq[4], row.eq[5], row.eq[6], row.eq[7], row.hp);
    if (n <= 0 || n >= (int)sizeof(head)) { Log("equip save SQL head overflow"); return false; }
    std::string sql(head, (size_t)n);
    sql += hex;
    char tail[512];
    snprintf(tail, sizeof(tail),
        " WHERE m.owner_name='%s' AND m.merc_class=%d AND m.state IN (1,2) AND c.name='%s'",
        SqlEscape(owner).c_str(), row.mercClass, SqlEscape(owner).c_str());
    sql += tail;
    SqlStmt s;
    if (!s.ok) { Log("equip save: DB handle/stmt not ready"); return false; }
    SQLRETURN r = SQLExecDirect(s.h, (SQLCHAR *)sql.c_str(), SQL_NTS);
    if (!SQL_SUCCEEDED(r))
    {
        Log("equip save failed owner=%s", owner.c_str());
        return false;
    }
    SQLLEN cnt = -1;
    if (SQL_SUCCEEDED(SQLRowCount(s.h, &cnt)) && cnt == 0)
    {
        Log("equip save affected 0 rows owner=%s (mercenary row or chr_info row missing)", owner.c_str());
        return false;
    }
    return true;
}

// Core: bag cell -> merc slot.  Replacement sends the old slot item to the SAME
// bag cell (swap), so a full bag never blocks replacement and nothing is lost.
// On any failure the in-memory bag/row/entity/sidecar are restored exactly and
// no DB write happened (single atomic UPDATE) - or the UPDATE did not commit.
bool MercEquipFromBag(int cn, OwnerState &st, int p1, int p2, int p3, int reqSlot,
                      const std::string &via, std::string &msg, std::string &reason)
{
    reason = "unknown";
    CHARLIST *ch = CheckServerId((WORD)cn);
    if (!ch || !ch->Name[0]) { reason = "owner_offline"; msg = "未找到在线角色，请重新进入世界后再试。"; return false; }
    if (!st.row.exists || st.row.state != MERC_STATE_ACTIVE)
    {
        reason = (st.row.exists && st.row.state == MERC_STATE_DEAD) ? "merc_dead" : "no_active";
        msg = (st.row.exists && st.row.state == MERC_STATE_DEAD) ? "佣兵已阵亡，请先复活再换装备。" : "当前没有可操作的存活佣兵。";
        return false;
    }
    if (p1 < 0 || p1 > 2 || p2 < 0 || p2 > 2 || p3 < 0 || p3 > 7)
    {
        reason = "bad_bag_pos"; msg = "背包位置无效。"; return false;
    }
    // The protocol/admin/chat wire slot is 1-based (1=eq1 ... 8=eq8, -1=auto);
    // MercenaryEquipPolicy and row.eq[] use 0-based indices.  Convert ONCE here
    // so an explicit "slot=4" really targets eq4 (armor), not eq5.  The same
    // conversion is done in MercEquipUnequip below.
    int reqIndex = -1;
    if (reqSlot != -1)
    {
        if (!MercenaryEquipPolicy::ValidWireSlot(reqSlot))
        {
            reason = "bad_slot"; msg = "装备槽位无效（应为 1..8）。"; return false;
        }
        reqIndex = MercenaryEquipPolicy::WireToIndex(reqSlot);
    }
    ItemAttr src = ch->inv[p1][p2][p3];
    int wearSlot = -1;
    if (!MercEquipValidateItem(src, st.row, wearSlot, reason, msg)) return false;
    int slot = -1;
    if (!MercenaryEquipPolicy::ResolveTargetSlot(wearSlot, reqIndex, st.row.eq[6] != 0, st.row.eq[7] != 0, slot))
    {
        reason = "slot_mismatch";
        if (MercenaryEquipPolicy::IsAccessoryWear(ItemUnit(src.item_no) ? ItemUnit(src.item_no)->GetWearAble() : -1))
            msg = "饰品只能放入饰品1或饰品2槽。";
        else
            msg = std::string("装备类型不符：该物品只能放入「") + kMercEquipSlotNames[wearSlot] + "」槽。";
        return false;
    }
    CItem *newItem = ItemUnit(src.item_no);
    // Existing player rule: two-hand weapon and offhand cannot coexist.
    if (slot == 0 && newItem && newItem->GetWearAble() == 10 && st.row.eq[1] != 0)
    {
        reason = "twohand_offhand"; msg = "副手槽有装备，无法装备双手武器（请先卸下副手）。"; return false;
    }
    if (slot == 1 && st.row.eq[0] != 0)
    {
        CItem *mainItem = ItemUnit(st.row.eq[0]);
        if (mainItem && mainItem->GetWearAble() == 10)
        {
            reason = "twohand_offhand"; msg = "武器槽为双手武器，无法装备副手。"; return false;
        }
    }

    ItemAttr oldAttr;
    if (!MercEquipResolveSlotAttr(st, slot, oldAttr))
    {
        reason = "old_item_unresolved"; msg = "该槽旧装备数据无法识别，未替换（槽位保持原样）。"; return false;
    }

    // Snapshot everything needed for exact rollback.
    const MercRow oldRow = st.row;
    // Same item id + byte-identical attributes is already in the slot: the swap
    // would leave eq1..eq8 and the bag blob unchanged, so the single UPDATE would
    // affect 0 rows (a false "save failed").  Nothing to persist: report success.
    if (oldRow.eq[slot] == src.item_no && memcmp(&oldAttr, &src, sizeof(ItemAttr)) == 0)
    {
        reason = "ok";
        msg = std::string("该装备已在佣兵「") + kMercEquipSlotNames[slot] + "」槽中，无需更换。";
        return true;
    }
    const int oldMax = MaxHpFor(oldRow);
    int oldEntHp = 0, oldEntMax = 0;
    bool entAlive = false;
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && MercenaryIsEntity(&NPCList[st.npcId]) && NPCList[st.npcId].bAlive == ALIVE_)
    {
        entAlive = true;
        oldEntHp = NPCList[st.npcId].Hp;
        oldEntMax = NPCList[st.npcId].HpMax;
    }
    const std::string attrKey = MercEquipKey(st.ownerName, st.row.mercClass, slot);
    const bool hadSidecar = (g_mercEquipAttrs.find(attrKey) != g_mercEquipAttrs.end());
    const ItemAttr oldSidecar = hadSidecar ? g_mercEquipAttrs[attrKey] : ItemAttr();

    // Apply in memory.
    st.row.eq[slot] = src.item_no;
    const int newMax = MaxHpFor(st.row);
    MercEquipApplyHpCap(st, oldMax, newMax, oldEntHp, oldEntMax);
    ch->inv[p1][p2][p3] = oldAttr; // swap: old merc item (or empty) goes to the source bag cell
    g_mercEquipAttrs[attrKey] = src; // exact new item attrs by owner+class+slot
    SaveMercEquipAttrs();

    if (!DbSaveEquipAndInventory(st.ownerName, st.row, ch))
    {
        // Roll back memory + entity + sidecar; DB statement did not commit.
        ch->inv[p1][p2][p3] = src;
        st.row = oldRow;
        if (entAlive && st.npcId >= 0 && st.npcId < MAX_NPC_LIST)
        {
            NPCList[st.npcId].Hp = oldEntHp;
            NPCList[st.npcId].HpMax = oldEntMax;
        }
        if (hadSidecar) g_mercEquipAttrs[attrKey] = oldSidecar;
        else g_mercEquipAttrs.erase(attrKey);
        SaveMercEquipAttrs();
        reason = "db_failed";
        msg = "保存失败，装备未改动（请稍后重试）。";
        return false;
    }

    // The source bag cell is the only changed bag position (cleared or old item).
    {
        POS pos;
        SetItemPos(INV, p1, p2, p3, &pos);
        SendServerEachItem(&pos, &ch->inv[p1][p2][p3], cn);
    }
    st.dirty = false;
    st.lastPersistTick = timeGetTime();

    char buf[160];
    if (oldRow.eq[slot] > 0)
        snprintf(buf, sizeof(buf), "已更换佣兵%s：#%d → #%d，旧装备已放回背包。", kMercEquipSlotNames[slot], oldRow.eq[slot], src.item_no);
    else
        snprintf(buf, sizeof(buf), "已装备给佣兵：%s #%d。", kMercEquipSlotNames[slot], src.item_no);
    msg = buf;
    reason = "ok";
    Log("equip owner=%s via=%s bag=%d,%d,%d item=%d slot=%d old=%d hp=%d/%d def=%d atk=%d wt=%d",
        st.ownerName.c_str(), via.c_str(), p1, p2, p3, (int)src.item_no, slot + 1, oldRow.eq[slot],
        st.row.hp, newMax, MercEquipDefenceFor(st.row), MercEquipAttackFor(st.row), MercEquipWeight(st.row));
    return true;
}

// Core: merc slot -> first free bag cell (optional page preference).  Refuses
// when the whole 72-cell inventory is full, leaving everything untouched.
bool MercEquipUnequip(int cn, OwnerState &st, int wireSlot, int preferPage,
                      int targetP1, int targetP2, int targetP3,
                      const std::string &via, std::string &msg, std::string &reason)
{
    reason = "unknown";
    CHARLIST *ch = CheckServerId((WORD)cn);
    if (!ch || !ch->Name[0]) { reason = "owner_offline"; msg = "未找到在线角色，请重新进入世界后再试。"; return false; }
    if (!st.row.exists || st.row.state != MERC_STATE_ACTIVE)
    {
        reason = (st.row.exists && st.row.state == MERC_STATE_DEAD) ? "merc_dead" : "no_active";
        msg = (st.row.exists && st.row.state == MERC_STATE_DEAD) ? "佣兵已阵亡，请先复活再换装备。" : "当前没有可操作的存活佣兵。";
        return false;
    }
    // Wire slot is 1-based (1=eq1 ... 8=eq8); row.eq[] index is 0-based.
    if (!MercenaryEquipPolicy::ValidWireSlot(wireSlot)) { reason = "bad_slot"; msg = "装备槽位无效（应为 1..8）。"; return false; }
    const int slot = MercenaryEquipPolicy::WireToIndex(wireSlot);
    const int oldId = st.row.eq[slot];
    if (oldId <= 0) { reason = "empty_slot"; msg = std::string("佣兵「") + kMercEquipSlotNames[slot] + "」槽没有装备。"; return false; }
    ItemAttr back;
    if (!MercEquipResolveSlotAttr(st, slot, back))
    {
        reason = "item_unresolved"; msg = "该槽装备数据无法识别，未卸下（槽位保持原样）。"; return false;
    }
    int bp1 = -1, bp2 = -1, bp3 = -1;
    if (targetP1 >= 0 || targetP2 >= 0 || targetP3 >= 0)
    {
        // Optional explicit destination (drag-to-specific bag cell).  It must be
        // a valid EMPTY cell: never auto-stack/merge or overwrite another item.
        if (targetP1 < 0 || targetP1 > 2 || targetP2 < 0 || targetP2 > 2 || targetP3 < 0 || targetP3 > 7)
        {
            reason = "bad_bag_pos"; msg = "目标背包格无效。"; return false;
        }
        if (ch->inv[targetP1][targetP2][targetP3].item_no)
        {
            reason = "bag_target_occupied"; msg = "目标背包格已被占用，请选空背包格。"; return false;
        }
        bp1 = targetP1; bp2 = targetP2; bp3 = targetP3;
    }
    else
    {
        bool occupied[3][3][8];
        for (int a = 0; a < 3; ++a)
            for (int b = 0; b < 3; ++b)
                for (int c = 0; c < 8; ++c)
                    occupied[a][b][c] = (ch->inv[a][b][c].item_no != 0);
        MercenaryEquipPolicy::FindEmptyBagCell(occupied, preferPage, bp1, bp2, bp3);
    }
    if (bp1 < 0)
    {
        reason = "bag_full";
        msg = "背包已满（72/72），无法卸下装备；请先腾出 1 个空格。";
        return false;
    }

    const MercRow oldRow = st.row;
    const int oldMax = MaxHpFor(oldRow);
    int oldEntHp = 0, oldEntMax = 0;
    bool entAlive = false;
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && MercenaryIsEntity(&NPCList[st.npcId]) && NPCList[st.npcId].bAlive == ALIVE_)
    {
        entAlive = true;
        oldEntHp = NPCList[st.npcId].Hp;
        oldEntMax = NPCList[st.npcId].HpMax;
    }
    const std::string attrKey = MercEquipKey(st.ownerName, st.row.mercClass, slot);
    const bool hadSidecar = (g_mercEquipAttrs.find(attrKey) != g_mercEquipAttrs.end());
    const ItemAttr oldSidecar = hadSidecar ? g_mercEquipAttrs[attrKey] : ItemAttr();
    const ItemAttr oldBag = ch->inv[bp1][bp2][bp3];

    st.row.eq[slot] = 0;
    const int newMax = MaxHpFor(st.row);
    MercEquipApplyHpCap(st, oldMax, newMax, oldEntHp, oldEntMax);
    ch->inv[bp1][bp2][bp3] = back;
    g_mercEquipAttrs.erase(attrKey);
    SaveMercEquipAttrs();

    if (!DbSaveEquipAndInventory(st.ownerName, st.row, ch))
    {
        ch->inv[bp1][bp2][bp3] = oldBag;
        st.row = oldRow;
        if (entAlive && st.npcId >= 0 && st.npcId < MAX_NPC_LIST)
        {
            NPCList[st.npcId].Hp = oldEntHp;
            NPCList[st.npcId].HpMax = oldEntMax;
        }
        if (hadSidecar) g_mercEquipAttrs[attrKey] = oldSidecar;
        else g_mercEquipAttrs.erase(attrKey);
        SaveMercEquipAttrs();
        reason = "db_failed";
        msg = "保存失败，装备未改动（请稍后重试）。";
        return false;
    }
    {
        POS pos;
        SetItemPos(INV, bp1, bp2, bp3, &pos);
        SendServerEachItem(&pos, &ch->inv[bp1][bp2][bp3], cn);
    }
    st.dirty = false;
    st.lastPersistTick = timeGetTime();
    char buf[160];
    snprintf(buf, sizeof(buf), "已卸下佣兵%s #%d，放回背包。", kMercEquipSlotNames[slot], oldId);
    msg = buf;
    reason = "ok";
    Log("unequip owner=%s via=%s slot=%d item=%d bag=%d,%d,%d hp=%d/%d def=%d atk=%d wt=%d",
        st.ownerName.c_str(), via.c_str(), slot + 1, oldId, bp1, bp2, bp3,
        st.row.hp, newMax, MercEquipDefenceFor(st.row), MercEquipAttackFor(st.row), MercEquipWeight(st.row));
    return true;
}

// Token parsers shared by the player protocol, /merc chat and GM admin command:
//   bag=<page>,<row>,<col>  (player inventory position p1,p2,p3)
//   slot=<1..8>             (eq1..eq8; 1-based on the wire)
//   page=<0..2>             (optional preferred bag page for auto-unequip)
bool ParseBagCellToken(const std::string &rest, int &p1, int &p2, int &p3)
{
    return MercenaryEquipPolicy::ParseBagToken(rest, p1, p2, p3);
}

int ParseKeyIntToken(const std::string &rest, const char *key, int defVal)
{
    return MercenaryEquipPolicy::ParseKeyInt(rest, key, defVal);
}

long long NeedExpFor(int level)
{
    if (level < 1) level = 1;
    return (long long)level * 100;
}

__int64 SkillMaskFor(int level)
{
    __int64 mask = 0;
    const int lv[5] = {20, 40, 60, 80, 100};
    for (int i = 0; i < 5; ++i) if (level >= lv[i]) mask |= ((__int64)1 << i);
    return mask;
}

std::string SkillListFor(int cls, int level)
{
    std::string out;
    const int lv[5] = {20, 40, 60, 80, 100};
    for (int i = 0; i < 5; ++i)
    {
        if (level >= lv[i])
        {
            if (!out.empty()) out += ",";
            out += kSkillNames[cls][i];
        }
    }
    return out.empty() ? "(none)" : out;
}

CHARLIST *OwnerChar(const OwnerState &st)
{
    if (st.ownerCn < 0) return NULL;
    return CheckServerId((WORD)st.ownerCn);
}

int FindOwnerCnByName(const std::string &name)
{
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (ch && ch->Name[0] && name == ch->Name) return i;
    }
    return -1;
}

OwnerState *FindStateByOwner(const std::string &name)
{
    std::map<std::string, OwnerState>::iterator it = g_owners.find(name);
    return (it == g_owners.end()) ? NULL : &it->second;
}

OwnerState *FindStateByNpc(int npcId)
{
    if (npcId < 0) return NULL;
    for (std::map<std::string, OwnerState>::iterator it = g_owners.begin(); it != g_owners.end(); ++it)
        if (it->second.npcId == npcId) return &it->second;
    return NULL;
}

OwnerState *FindStateByOwnerChar(const CHARLIST *ch)
{
    if (!ch) return NULL;
    return FindStateByOwner(ch->Name);
}

// task-154: owner-only mercenary system prompt.  Delivered as CMD_CHAT_DATA with
// CHATTYPE_MERC_SYSTEM (15) to the owner's connection ONLY (QueuePacket unicast to
// cn; never broadcast / party / world).  The client renders it as transient yellow
// system text (same channel as PK / cast / battle notices): no player name, no
// speech bubble, not in the chat log.  Earlier it reused CHATTYPE_NORMAL, which
// made every merc state/skill line look like the player speaking in chat.
void SendNotice(int cn, const std::string &msg)
{
    if (cn < 0) return;
    t_packet p;
    memset(&p, 0, sizeof(p));
    std::string text = std::string("[Merc] ") + msg;
    if (text.size() > TEXT_LENGTH - 1) text.resize(TEXT_LENGTH - 1);
    p.h.header.type = CMD_CHAT_DATA;
    p.h.header.size = (WORD)(sizeof(t_server_chat_data) - TEXT_LENGTH + text.size() + 1);
    p.u.server_chat_data.server_id = (short)cn;
    p.u.server_chat_data.type = CHATTYPE_MERC_SYSTEM; // task-154: self-only system prompt (was CHATTYPE_NORMAL = player chat)
    p.u.server_chat_data.length = (unsigned char)text.size();
    memcpy(p.u.server_chat_data.text, text.c_str(), text.size());
    QueuePacket(connections, cn, &p, 1);
}

void SendMercName(int cn, int npcId, bool includeHost)
{
    if (cn < 0 || npcId < 0 || npcId >= MAX_NPC_LIST) return;
    CHARLIST *n = &NPCList[npcId];
    if (!MercenaryIsEntity(n)) return;
    t_packet p;
    memset(&p, 0, sizeof(p));
    p.h.header.type = CMD_TAME_NAME_CHANGE;
    p.h.header.size = sizeof(t_tame_name_change);
    p.u.tame_name_change.id = (short)(npcId + 10000);
    strncpy(p.u.tame_name_change.name, n->Name, NM_LENGTH - 1);
    p.u.tame_name_change.name[NM_LENGTH - 1] = 0;
    QueuePacket(connections, cn, &p, 1);
    if (includeHost && n->HostName[0])
    {
        t_packet h;
        memset(&h, 0, sizeof(h));
        h.h.header.type = CMD_TAME_HOST_NAME;
        h.h.header.size = sizeof(t_tame_host_name);
        h.u.tame_host_name.id = (short)(npcId + 10000);
        strncpy(h.u.tame_host_name.hostname, n->HostName, NM_LENGTH - 1);
        h.u.tame_host_name.hostname[NM_LENGTH - 1] = 0;
        QueuePacket(connections, cn, &h, 1);
    }
}

void BroadcastMercName(int npcId)
{
    if (npcId < 0 || npcId >= MAX_NPC_LIST) return;
    CHARLIST *n = &NPCList[npcId];
    if (!MercenaryIsEntity(n)) return;
    t_packet p;
    memset(&p, 0, sizeof(p));
    p.h.header.type = CMD_TAME_NAME_CHANGE;
    p.h.header.size = sizeof(t_tame_name_change);
    p.u.tame_name_change.id = (short)(npcId + 10000);
    strncpy(p.u.tame_name_change.name, n->Name, NM_LENGTH - 1);
    p.u.tame_name_change.name[NM_LENGTH - 1] = 0;
    CastNPC2Other(npcId, &p);
    if (n->HostName[0])
    {
        t_packet h;
        memset(&h, 0, sizeof(h));
        h.h.header.type = CMD_TAME_HOST_NAME;
        h.h.header.size = sizeof(t_tame_host_name);
        h.u.tame_host_name.id = (short)(npcId + 10000);
        strncpy(h.u.tame_host_name.hostname, n->HostName, NM_LENGTH - 1);
        h.u.tame_host_name.hostname[NM_LENGTH - 1] = 0;
        CastNPC2Other(npcId, &h);
    }
}

bool NearNpc(int cn, int npcNo, int rangeTiles, bool &anyInMap)
{
    anyInMap = false;
    if (npcNo <= 0) return true;
    CHARLIST *o = CheckServerId((WORD)cn);
    if (!o) return false;
    long long best = (long long)(TILE_SIZE * rangeTiles) * (TILE_SIZE * rangeTiles);
    for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
    {
        CHARLIST *n = &NPCList[i];
        if (n->bAlive != ALIVE_ || n->generationtype == GT_MERCENARY) continue;
        if (n->npc_index != npcNo) continue;
        anyInMap = true;
        long long dx = n->X - o->X, dy = n->Y - o->Y;
        if (dx * dx + dy * dy <= best) return true;
    }
    return false;
}

const char *StateName(int s)
{
    switch (s) { case MERC_STATE_ACTIVE: return "active"; case MERC_STATE_DEAD: return "dead"; default: return "none"; }
}
const char *ModeName(int m)
{
    switch (m)
    {
    case MERC_MODE_HOLD: return "hold";
    case MERC_MODE_STOP: return "stop";
    case MERC_MODE_FOLLOW: return "follow";
    case MERC_MODE_ATTACK: return "attack"; // task-168: wire token kept; UI name "跟随+攻击"
    default: return "attack"; // normalized default = 跟随+攻击
    }
}
// task-136: shared parser for chat "/merc attack", admin "MODE <owner> attack"
// and the player protocol "MODE attack"/"attack".
int ParseModeToken(const std::string &raw)
{
    std::string ms;
    for (size_t i = 0; i < raw.size(); ++i) ms.push_back((char)tolower((unsigned char)raw[i]));
    if (ms == "follow") return MERC_MODE_FOLLOW;
    if (ms == "hold") return MERC_MODE_HOLD;
    if (ms == "stop") return MERC_MODE_STOP;
    // task-168: "attack" stays the frozen wire token; accept the user-facing name too.
    if (ms == "attack" || ms == "followattack" || ms == "follow+attack" || ms == "follow_attack") return MERC_MODE_ATTACK;
    return -1;
}

std::string RowSummary(const MercRow &r)
{
    if (!r.exists || r.state == MERC_STATE_NONE) return "not hired";
    char buf[512];
    long long need = (r.level >= g_cfg.maxLevel) ? 0 : NeedExpFor(r.level);
    snprintf(buf, sizeof(buf), "name=%s class=%s level=%d exp=%lld/%lld state=%s mode=%s hp=%d/%d skills=%s",
             r.name.c_str(), ClassName(r.mercClass).c_str(), r.level, r.exp, need, StateName(r.state),
             ModeName(r.mode), r.hp, MaxHpFor(r), SkillListFor(r.mercClass, r.level).c_str());
    return buf;
}

std::string EqCsv(const MercRow &r)
{
    std::string out;
    for (int i = 0; i < 8; ++i)
    {
        if (i) out += ",";
        out += std::to_string(r.eq[i]);
    }
    return out;
}

// task-129: compact archive list for DETAIL, "class,level,exp,equipCount,hp" items
// separated by ';'.  Skills are derived from level, equipment ids stay in the DB
// row and are restored verbatim when the class is hired again.
std::string SavedToken(const OwnerState &st, bool includeArchivedCurrent)
{
    std::string out;
    for (std::map<int, MercRow>::const_iterator it = st.saved.begin(); it != st.saved.end(); ++it)
    {
        const MercRow &r = it->second;
        if (!r.exists) continue;
        int eqc = 0;
        for (int i = 0; i < 8; ++i) if (r.eq[i] > 0) ++eqc;
        char b[96];
        snprintf(b, sizeof(b), "%d,%d,%lld,%d,%d", r.mercClass, r.level, r.exp, eqc, r.hp);
        if (!out.empty()) out += ";";
        out += b;
    }
    if (includeArchivedCurrent && st.row.exists && st.row.state == MERC_STATE_NONE)
    {
        const MercRow &r = st.row;
        int eqc = 0;
        for (int i = 0; i < 8; ++i) if (r.eq[i] > 0) ++eqc;
        char b[96];
        snprintf(b, sizeof(b), "%d,%d,%lld,%d,%d", r.mercClass, r.level, r.exp, eqc, r.hp);
        if (!out.empty()) out += ";";
        out += b;
    }
    return out;
}

void PersistOwner(OwnerState &st, bool forceAudit = false)
{
    if (!st.row.exists || st.row.state == MERC_STATE_NONE) { st.dirty = false; return; }
    st.row.ownerCharId = st.ownerCharId;
    bool ok = DbSaveRow(st.ownerName, st.row);
    if (ok)
    {
        st.dirty = false;
        st.lastPersistTick = timeGetTime();
    }
    else
    {
        Log("persist failed owner=%s", st.ownerName.c_str());
    }
    (void)forceAudit;
}

// ---------------------------------------------------------------------------
// task-136: placement / follow-movement helpers.
//
// Why the old follow felt "floaty" (root causes measured from the code + the
// client/server animation tables):
//  1. Follow target was the owner's EXACT tile (and spawn fell back to it), so
//     the merc ended up stacked on the player after every catch-up / hire / revive.
//  2. Speed was whatever the class template's MoveP happened to be times the
//     class sprite's OWN walk table (sprite 081 = 1066 ms/tile, 084 = 362,
//     083/085 = 341 at MoveP 50) - unrelated to the player's 711 ms/tile walk /
//     426 ms/tile run, and different per class.  A full path also makes the
//     client switch to run animation while the 2001 walk sheet has no run gait,
//     which reads as sliding.
//  3. With a 600 ms control tick and a full-length stale path the merc either
//     lagged far behind (then sprinted to the old spot) or arrived on the player.
//  4. There was no far-distance relocate at all.
//
// Fix: (a) every follow/spawn/teleport target is a FREE SIDE/BACK tile 1-3
// tiles around the owner (never the owner tile, never an occupied tile);
// (b) per-move MoveP is calibrated so the server's desttime equals the player's
// own walk (711 ms/tile) or run (426 ms/tile) cadence - the client derives the
// mercenary's animation/step speed from desttime, so the gait matches the
// player instead of the class sprite's native table; (c) beyond
// FollowTeleportTiles the merc is relocated instantly (CMD_SERVER_MAGIC_POSITION
// via TransArea, nType=0) to a free side/back tile; (d) the merc yields
// (short relocate) when a player's next steps would land on its tile.
// ---------------------------------------------------------------------------

const int kMercDx[8] = {0, -1, -1, -1, 0, 1, 1, 1}; // same dir order as NPC_GetDir / MoveDirTbl
const int kMercDy[8] = {1, 1, 0, -1, -1, -1, 0, 1};

bool MapTileInBounds(int x, int y)
{
    if (x < 0 || y < 0) return false;
    if (x >= VILLAGE_SIZE || y >= VILLAGE_SIZE) return false;
    if (x >= g_Map.file.wWidth || y >= g_Map.file.wHeight) return false;
    return true;
}

// A tile is usable for the merc only when the map allows walking, no actor
// (player, NPC, other mercenary, bar NPC) stands on it, and it is not occupied.
// TileMap[].occupied alone is not enough: NPC_Create() marks its own tile
// unoccupied, so live actor positions are checked explicitly as well.
bool IsMercSlotTileFree(int x, int y, const CHARLIST *self, const CHARLIST *owner)
{
    if (!MapTileInBounds(x, y)) return false;
    if (TileMap[x][y].attr_dont) return false;
    if (TileMap[x][y].occupied) return false;
    if (owner && owner->MoveSx == x && owner->MoveSy == y) return false;
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (!ch || !ch->Name[0] || ch->bAlive >= DEAD_) continue;
        if (ch->MoveSx == x && ch->MoveSy == y) return false;
        if (ch->X / TILE_SIZE == x && ch->Y / TILE_SIZE == y) return false;
    }
    for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
    {
        CHARLIST *n = &NPCList[i];
        if (n->bAlive != ALIVE_) continue;
        if (n == self) continue;
        if (n->MoveSx == x && n->MoveSy == y) return false;
    }
    return true;
}

// Pick a free annular slot (Chebyshev radius minR..maxR) around the owner.
// Preference: behind the owner's movement/facing direction, side second, never
// front when avoidable.  escapeMerc=true rewards distance from the merc's
// current tile (used when the merc must get out of a player's way).
bool PickMercSlot(const CHARLIST *owner, const CHARLIST *merc, int minR, int maxR, bool escapeMerc, int &outX, int &outY)
{
    outX = -1; outY = -1;
    if (!owner) return false;
    int mdx = 0, mdy = 0;
    const bool ownerMoving = (owner->MoveLength > owner->MovePathCount);
    if (ownerMoving)
    {
        mdx = owner->MoveSx - owner->OldMoveSx;
        mdy = owner->MoveSy - owner->OldMoveSy;
        if (mdx == 0 && mdy == 0)
        {
            const int pc = owner->MovePathCount;
            if (pc >= 0 && (pc >> 1) < MAX_DIR_TABLE)
            {
                const int raw = (int)(unsigned char)owner->MoveDirTbl[pc >> 1];
                const int dir = (pc & 1) ? (raw & 0x0f) : ((raw >> 4) & 0x0f);
                if (dir >= 0 && dir < 8) { mdx = kMercDx[dir]; mdy = kMercDy[dir]; }
            }
        }
    }
    else
    {
        const int dir = (int)owner->Direction;
        if (dir >= 0 && dir < 8) { mdx = kMercDx[dir]; mdy = kMercDy[dir]; }
    }
    int best = -1000000;
    bool found = false;
    for (int r = minR; r <= maxR; ++r)
    {
        for (int dy = -r; dy <= r; ++dy)
        {
            for (int dx = -r; dx <= r; ++dx)
            {
                if ((std::max)(abs(dx), abs(dy)) != r) continue;
                const int tx = owner->MoveSx + dx, ty = owner->MoveSy + dy;
                if (!IsMercSlotTileFree(tx, ty, merc, owner)) continue;
                int score = 0;
                const int dot = dx * mdx + dy * mdy; // <0 behind, 0 side, >0 front
                if (dot < 0) score += 26 * (-dot);
                else if (dot == 0) score += 12;
                else score -= 40 * dot;
                if (merc)
                {
                    const int dist = abs(tx - merc->MoveSx) + abs(ty - merc->MoveSy);
                    score += escapeMerc ? (6 * dist) : (-3 * dist);
                }
                score -= 2 * r;
                if (score > best) { best = score; outX = tx; outY = ty; found = true; }
            }
        }
    }
    return found;
}

// True when any player (the owner with a 3-step look-ahead, others 2 steps) is
// already standing on the merc's tile or is about to step onto it.  The merc
// then side-steps out of the way so follow can never end stacked on a player.
bool AnyPlayerStepOnMerc(CHARLIST *owner, CHARLIST *merc)
{
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (!ch || !ch->Name[0] || ch->bAlive >= DEAD_) continue;
        if (ch->MoveSx == merc->MoveSx && ch->MoveSy == merc->MoveSy) return true;
        int remain = (int)ch->MoveLength - (int)ch->MovePathCount;
        if (remain <= 0) continue;
        int x = ch->MoveSx, y = ch->MoveSy;
        const int look = (ch == owner) ? 3 : 2;
        for (int k = 0; k < look && k < remain; ++k)
        {
            const int pc = (int)ch->MovePathCount + k;
            if (pc < 0 || (pc >> 1) >= MAX_DIR_TABLE) break;
            const int raw = (int)(unsigned char)ch->MoveDirTbl[pc >> 1];
            const int dir = (pc & 1) ? (raw & 0x0f) : ((raw >> 4) & 0x0f);
            if (dir < 0 || dir >= 8) break;
            x += kMercDx[dir]; y += kMercDy[dir];
            if (x == merc->MoveSx && y == merc->MoveSy) return true;
        }
    }
    return false;
}

// Reference per-tile delay: mirror the owner's real per-tile movement delay.
// Get_MoveDelayTime(owner) already folds in the owner's sprite, MoveType
// (walk / run / horse), MoveLength and CalcMovePower() (shoes / status), so the
// merc tracks the owner's actual cadence instead of a fixed 711 ms walk
// constant (task-136 real-run finding: a sprinting owner pulled away and the
// merc teleported every 1-2s).  Fall back to the player walk/run constants
// only when the engine returns 0 (e.g. owner not yet initialised).
int MercRefDelayMs(CHARLIST *owner, CHARLIST *merc, int targetX, int targetY)
{
    if (owner)
    {
        const DWORD ownerDelay = Get_MoveDelayTime(owner);
        if (ownerDelay > 0) return (int)ownerDelay;
    }
    bool run = false;
    if (owner && owner->MoveLength > owner->MovePathCount && owner->HorseNo <= 0 && owner->MoveType == 1) run = true;
    if (merc)
    {
        const int d = (std::max)(abs(targetX - merc->MoveSx), abs(targetY - merc->MoveSy));
        if (d > 5) run = true;
    }
    int power = 50;
    if (owner && owner->HorseNo <= 0)
    {
        const int p = owner->CalcMovePower();
        if (p > 50 && p <= 100) power = p;
    }
    return (run ? kPlayerRunMs : kPlayerWalkMs) * 50 / power;
}

// Get_MoveDelayTime() == K / MoveP for mercenary sprites (all four class sprites
// fall through the default branch of the switch).  Calibrate MoveP so the
// server's desttime - which the client also uses to pick walk speed - equals
// the wanted player cadence.  This removes the class-sprite / template MoveP
// dependence entirely.
void SetMercMovePowerForDelay(CHARLIST *merc, int wantedMs)
{
    if (!merc) return;
    if (wantedMs < 60) wantedMs = 60;
    int curP = (int)merc->MoveP;
    if (curP <= 0) curP = 20;
    const int curDelay = (int)Get_MoveDelayTime(merc);
    if (curDelay <= 0) { merc->MoveP = (short)curP; return; }
    int newP = (int)(((double)curP * (double)curDelay) / (double)wantedMs + 0.5);
    if (newP < 1) newP = 1;
    if (newP > 310) newP = 310;
    merc->MoveP = (short)newP;
}

// Build a fresh path to (tx,ty) at the wanted player cadence.  The caller may
// call this mid-walk (re-path): the old path counters are cleared first since
// NPC_MakePath() refuses a rebuild while MovePathCount >= 2.
bool PlanMercMoveTo(OwnerState &st, CHARLIST *owner, CHARLIST *merc, int tx, int ty, const char *why)
{
    if (!owner || !merc) return false;
    if (!MapTileInBounds(tx, ty)) return false;
    const bool wasMoving = (merc->MoveLength > merc->MovePathCount);
    const int delay = MercRefDelayMs(owner, merc, tx, ty);
    SetMercMovePowerForDelay(merc, delay);
    merc->MoveLength = 0;
    merc->MovePathCount = 0;
    merc->MoveGox = merc->X;
    merc->MoveGoy = merc->Y;
    if (!NPC_MakePath(merc, tx, ty, 2))
    {
        Log("follow plan failed owner=%s npc=%d from=(%d,%d) to=(%d,%d) why=%s moving=%d",
            st.ownerName.c_str(), st.npcId, merc->MoveSx, merc->MoveSy, tx, ty, why, wasMoving ? 1 : 0);
        if (wasMoving && MapTileInBounds(merc->MoveSx, merc->MoveSy))
        {
            TileMap[merc->MoveSx][merc->MoveSy].occupied = true;
            TransArea(0, merc, merc->MoveSx, merc->MoveSy);
            merc->OldMoveSx = merc->MoveSx; merc->OldMoveSy = merc->MoveSy;
            merc->WalkTime = global_time;
        }
        return false;
    }
    SendModifyPositionNPC(connections, merc->GetServerID());
    SendMoveNPCArea(connections, merc->GetServerID());
    st.followGoalX = tx; st.followGoalY = ty;
    st.followOwnerX = owner->MoveSx; st.followOwnerY = owner->MoveSy;
    st.followPlanTick = timeGetTime();
    Log("follow move owner=%s npc=%d from=(%d,%d) to=(%d,%d) path=%d movep=%d delay_ms=%d why=%s",
        st.ownerName.c_str(), st.npcId, merc->MoveSx, merc->MoveSy, tx, ty, (int)merc->MoveLength, (int)merc->MoveP, delay, why);
    return true;
}

// Instant relocate (far follow / yield / spawn recovery).  TransArea(0, ...)
// clears the path, releases old area data, updates the server tile and sends
// CMD_SERVER_MAGIC_POSITION so every nearby client snaps the merc to the new
// tile immediately (nType=0 = no teleport flash).
void TeleportMercTo(OwnerState &st, CHARLIST *owner, CHARLIST *merc, int tx, int ty, const char *why)
{
    if (!merc || !MapTileInBounds(tx, ty)) return;
    const int oldX = merc->MoveSx, oldY = merc->MoveSy;
    if (MapTileInBounds(oldX, oldY)) TileMap[oldX][oldY].occupied = false;
    merc->targetid = -1;
    st.lastTarget = -1;
    const DWORD now = timeGetTime();
    const long long dx = owner ? (owner->MoveSx - oldX) : 0;
    const long long dy = owner ? (owner->MoveSy - oldY) : 0;
    TransArea(0, merc, tx, ty);
    TileMap[tx][ty].occupied = true;
    merc->OldMoveSx = tx; merc->OldMoveSy = ty;
    merc->WalkTime = global_time;
    st.followGoalX = -1; st.followGoalY = -1;
    if (owner) { st.followOwnerX = owner->MoveSx; st.followOwnerY = owner->MoveSy; }
    st.followPlanTick = now;
    st.lastTeleportTick = now;
    const bool yielded = (why && strcmp(why, "yield") == 0);
    if (yielded) st.lastYieldTick = now;
    Log("teleport owner=%s npc=%d from=(%d,%d) to=(%d,%d) why=%s owner_dist_tiles=%.1f",
        st.ownerName.c_str(), st.npcId, oldX, oldY, tx, ty, why ? why : "?", sqrt((double)(dx * dx + dy * dy)));
    Audit(yielded ? "FOLLOW_YIELD" : "FOLLOW_TELEPORT", st.ownerName,
          "npc=" + std::to_string(st.npcId) + " from=" + std::to_string(oldX) + "," + std::to_string(oldY) +
          " to=" + std::to_string(tx) + "," + std::to_string(ty) + " why=" + (why ? why : "?"));
}

// Snap the merc to its current authoritative tile and stop any in-flight path
// (mode -> stop/hold, owner dead, plan failure).  TransArea clears moveFlag and
// pathcount on the client as well, so "停手" really stops on the spot.
void HaltMercMovement(CHARLIST *merc, const char *why)
{
    if (!merc) return;
    if (merc->MoveLength <= merc->MovePathCount)
    {
        merc->MoveLength = 0;
        merc->MovePathCount = 0;
        return;
    }
    const int tx = merc->MoveSx, ty = merc->MoveSy;
    if (!MapTileInBounds(tx, ty))
    {
        merc->MoveLength = 0;
        merc->MovePathCount = 0;
        return;
    }
    TileMap[tx][ty].occupied = true;
    TransArea(0, merc, tx, ty);
    merc->OldMoveSx = tx; merc->OldMoveSy = ty;
    merc->WalkTime = global_time;
    Log("halt npc=%d at=(%d,%d) why=%s", merc->GetServerID(), tx, ty, why ? why : "?");
}

// Common mode-switch side effects for chat / admin / player protocol.
void ApplyModeChange(OwnerState &st, int m, const char *why)
{
    st.row.mode = m;
    st.dirty = true;
    if (st.npcId < 0 || st.npcId >= MAX_NPC_LIST) return;
    CHARLIST *merc = &NPCList[st.npcId];
    if (!MercenaryIsEntity(merc)) return;
    if (m == MERC_MODE_STOP || m == MERC_MODE_HOLD)
    {
        merc->targetid = -1;
        st.lastTarget = -1;
        HaltMercMovement(merc, why);
    }
    else
    {
        // follow / follow+attack: replan immediately on the next tick
        st.followOwnerX = -1; st.followOwnerY = -1;
    }
}

void DespawnEntity(OwnerState &st)
{
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST)
    {
        CHARLIST *n = &NPCList[st.npcId];
        if (n->bAlive != REMOVE_ && MercenaryIsEntity(n))
            DeleteNpc(st.npcId);
    }
    st.npcId = -1;
}

bool SpawnEntity(OwnerState &st)
{
    if (!st.row.exists || st.row.state != MERC_STATE_ACTIVE) return false;
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && NPCList[st.npcId].bAlive == ALIVE_ && MercenaryIsEntity(&NPCList[st.npcId]))
        return true;
    CHARLIST *owner = OwnerChar(st);
    if (!owner) return false;
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && NPCList[st.npcId].bAlive != REMOVE_)
        DeleteNpc(st.npcId);
    st.npcId = -1;

    int slot = -1;
    for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
    {
        if (NPCList[i].bAlive == REMOVE_) { slot = i; break; }
    }
    if (slot < 0) { Log("no free NPC slot for owner=%s", st.ownerName.c_str()); return false; }

    // task-136: never fall back to the owner's tile.  Prefer a free side/back
    // slot 1-3 tiles around the owner, then widen to 4-6; if the map is truly
    // packed the spawn stays pending and retries next tick instead of overlapping.
    int tileX = -1, tileY = -1;
    if (!PickMercSlot(owner, NULL, 1, 3, false, tileX, tileY))
        PickMercSlot(owner, NULL, 4, 6, false, tileX, tileY);
    if (tileX < 0 || tileY < 0)
    {
        Log("no free spawn tile near owner=%s at=(%d,%d); spawn pending", st.ownerName.c_str(), owner->MoveSx, owner->MoveSy);
        return false;
    }

    int seedNpcIndex = (st.row.mercClass >= 1 && st.row.mercClass <= 4) ? kClassNpcIndex[st.row.mercClass] : 1;
    if (!NPC_Create(slot, seedNpcIndex, tileX, tileY, -1, 0, GT_MERCENARY))
    {
        Log("NPC_Create failed owner=%s slot=%d", st.ownerName.c_str(), slot);
        return false;
    }
    CHARLIST *n = &NPCList[slot];
    memset(n->Name, 0, sizeof(n->Name));
    strncpy(n->Name, st.row.name.c_str(), NM_LENGTH - 1);
    n->namenumber = 0;
    memset(n->HostName, 0, sizeof(n->HostName));
    strncpy(n->HostName, st.ownerName.c_str(), NM_LENGTH - 1);
    n->SetMaster((WORD)st.ownerCn);
    n->ctrlpc = st.ownerCn;
    n->SetTamed(false);
    n->SetSummonMonster(false);
    n->generationtype = GT_MERCENARY;
    n->patterntype = NPC_PATTERN_NO_MOVE_;
    n->oldpatterntype = NPC_PATTERN_NO_MOVE_;
    n->ChairNum = 0;
    n->fame = 0;
    n->fame_pk = 0;
    n->eventno = -1;
    n->SprNo = (st.row.mercClass >= 1 && st.row.mercClass <= 4) ? kClassSprNo[st.row.mercClass] : 81;
    n->npc_index = (short)seedNpcIndex;
    n->Race = HUMAN;
    n->SetLevel(st.row.level);
    n->HpMax = MaxHpFor(st.row);
    // task-113: restore the saved HP (clamped).  Previously every spawn/login reset to
    // full HP, which made the persisted DB hp meaningless; it is now authoritative.
    {
        int startHp = st.row.hp;
        if (startHp <= 0 || startHp > n->HpMax) startHp = n->HpMax;
        n->Hp = startHp;
        st.row.hp = startHp;
    }
    n->ManaMax = 100;
    n->Mana = 100;
    n->Money = 0;
    n->Exp = 0;
    n->Meat_amount = 0;
    n->Skin_amount = 0;
    n->Wool_amount = 0;
    n->BeeWax_amount = 0;
    n->Get_meat = 0;
    n->Get_skin = 0;
    n->Get_Wool = 0;
    n->Get_beewax = 0;
    n->MoveP = (n->MoveP > 0) ? n->MoveP : 20;
    // task-136: calibrate the spawn MoveP to the player's normal walk cadence so
    // the first follow move never uses the class-template speed.
    SetMercMovePowerForDelay(n, kPlayerWalkMs);
    // NPC_Create() leaves its own tile unoccupied; mark it so other pathing
    // (and our own slot search) treats the mercenary as an occupant.
    if (MapTileInBounds(tileX, tileY)) TileMap[tileX][tileY].occupied = true;
    // Keep the viewtype already broadcast by NPC_Create (normal standing NPC).
    n->targetid = -1;
    n->attacked = -1;
    n->bAlive = ALIVE_;
    n->SetState(CON_NORMAL);
    st.npcId = slot;
    st.row.hp = n->Hp;
    st.lastPersistTick = timeGetTime();
    st.dirty = true;
    st.nextAttackTick = 0;
    st.followGoalX = -1; st.followGoalY = -1;
    st.followOwnerX = owner->MoveSx; st.followOwnerY = owner->MoveSy;
    st.followPlanTick = timeGetTime();

    BroadcastMercName(slot);
    Log("spawned owner=%s cn=%d npc=%d name=%s class=%s lv=%d hp=%d tile=(%d,%d) owner_tile=(%d,%d) movep=%d",
        st.ownerName.c_str(), st.ownerCn, slot, st.row.name.c_str(), ClassName(st.row.mercClass).c_str(), st.row.level, n->Hp,
        tileX, tileY, owner->MoveSx, owner->MoveSy, (int)n->MoveP);
    Audit("SPAWN", st.ownerName, "npc=" + std::to_string(slot) + " name=" + st.row.name + " lv=" + std::to_string(st.row.level) +
          " tile=" + std::to_string(tileX) + "," + std::to_string(tileY) + " owner_tile=" + std::to_string(owner->MoveSx) + "," + std::to_string(owner->MoveSy));
    return true;
}

void UnlockSkills(OwnerState &st, int oldLevel, int newLevel)
{
    const int lv[5] = {20, 40, 60, 80, 100};
    for (int i = 0; i < 5; ++i)
    {
        if (oldLevel < lv[i] && newLevel >= lv[i])
        {
            std::string sk = kSkillNames[st.row.mercClass][i];
            Log("skill unlock owner=%s class=%s level=%d skill=%s", st.ownerName.c_str(), ClassName(st.row.mercClass).c_str(), lv[i], sk.c_str());
            Audit("SKILL_UNLOCK", st.ownerName, "skill=" + sk + " level=" + std::to_string(lv[i]) + " merc_lv=" + std::to_string(newLevel));
            SendNotice(st.ownerCn, std::string("skill unlocked: ") + sk + " (Lv." + std::to_string(lv[i]) + ")");
        }
    }
}

// task-118 (D1): HpMax is derived from class+level (MaxHpFor), but it used to be
// written only at SpawnEntity/HIRE/REVIVE.  A mercenary that levelled up kept the
// old Lv.1 entity cap, so the panel/DETAIL (row-based) and the live entity (used by
// combat and TryCastHeal) disagreed.  Re-derive the cap from the row and keep the
// current damage: the entity gains exactly the HpMax delta, clamped to the new cap.
void SyncEntityStats(OwnerState &st)
{
    if (st.npcId < 0 || st.npcId >= MAX_NPC_LIST) return;
    CHARLIST *n = &NPCList[st.npcId];
    if (!MercenaryIsEntity(n) || n->bAlive != ALIVE_) return;
    const int wantMax = MaxHpFor(st.row);
    n->SetLevel(st.row.level);
    if (n->HpMax <= 0) n->HpMax = wantMax;
    if (n->HpMax == wantMax) return;
    int hp = n->Hp + (wantMax - n->HpMax);
    if (hp < 1) hp = 1;
    if (hp > wantMax) hp = wantMax;
    Log("level stats sync owner=%s npc=%d lv=%d hp=%d->%d maxhp=%d->%d", st.ownerName.c_str(), st.npcId,
        st.row.level, n->Hp, hp, n->HpMax, wantMax);
    n->HpMax = wantMax;
    n->Hp = hp;
    st.row.hp = hp;
    st.dirty = true;
}

void GrantExp(OwnerState &st, long long gain, const char *reason)
{
    if (gain <= 0 || !st.row.exists || st.row.state != MERC_STATE_ACTIVE) return;
    if (st.row.level >= g_cfg.maxLevel)
    {
        st.row.exp = 0;
        return;
    }
    int oldLevel = st.row.level;
    st.row.exp += gain;
    while (st.row.level < g_cfg.maxLevel && st.row.exp >= NeedExpFor(st.row.level))
    {
        st.row.exp -= NeedExpFor(st.row.level);
        st.row.level++;
    }
    if (st.row.level >= g_cfg.maxLevel) st.row.exp = 0;
    st.dirty = true;
    Log("exp owner=%s +%lld (%s) -> lv=%d exp=%lld/%lld", st.ownerName.c_str(), gain, reason, st.row.level, st.row.exp, NeedExpFor(st.row.level));
    if (st.row.level != oldLevel)
    {
        Audit("LEVEL_UP", st.ownerName, "lv=" + std::to_string(st.row.level) + " reason=" + std::string(reason));
        SendNotice(st.ownerCn, std::string("level up: Lv.") + std::to_string(st.row.level) + " (" + st.row.name + ")");
        UnlockSkills(st, oldLevel, st.row.level);
        SyncEntityStats(st);
    }
}

bool IsMonsterForMerc(const CHARLIST *m)
{
    if (!m || m->bAlive != ALIVE_) return false;
    if (!m->IsNpc()) return false;
    if (MercenaryIsEntity(m)) return false;
    if (m->IsTamedNpc() || m->IsSummonMonster()) return false;
    if (m->generationtype == GT_MERCENARY || m->generationtype == GT_SKILL_SUMMON) return false;
    // Only ordinary monsters; never town NPCs/humans/guards/sealstones/guard towers.
    if (m->Race == HUMAN || m->Race == GUARD || m->Race == SEALSTONE) return false;
    if (m->Race == NORM_MON || m->Race == ANIMAL) return true;
    // HOBBIT/DWARF/ELF etc are NPC-like unless they are clearly hostile; keep them out in slice 1.
    return false;
}

// task-136: active-attack safety - never take a monster another player is
// already fighting (owner not involved) and never grab a monster whose current
// target is another player/other mercenary.  Only ordinary monsters pass
// IsMonsterForMerc(), so players / friendly NPCs / GM / pets are never targets.
bool OtherPlayerHuntingMonster(const CHARLIST *owner, const CHARLIST *monster)
{
    if (!owner || !monster) return false;
    const int wire = monster->GetServerID() + 10000;
    for (int i = DRAGON_CONNECTIONS_START; i < DRAGON_MAX_CONNECTIONS_; ++i)
    {
        CHARLIST *ch = CheckServerId((WORD)i);
        if (!ch || !ch->Name[0] || ch->bAlive >= DEAD_) continue;
        if (ch == owner) continue;
        if (ch->targetid == wire) return true;
    }
    return false;
}

int FindCombatTarget(OwnerState &st, CHARLIST *owner, CHARLIST *merc)
{
    const int aggroPx = g_cfg.aggroRangeTiles * TILE_SIZE;
    const long long aggro2 = (long long)aggroPx * aggroPx;
    // task-168: only the default "跟随+攻击" (wire id 3) actively seeks neutral monsters.
    const bool activeSeek = MercenaryModePolicy::AllowsActiveSeek(st.row.mode);
    // 1) explicit owner target (player attacking a monster)
    int best = -1;
    long long bestD = aggro2 + 1;
    if (owner && owner->targetid >= 10000)
    {
        int idx = owner->targetid - 10000;
        if (idx >= 0 && idx < MAX_NPC_LIST && IsMonsterForMerc(&NPCList[idx]))
        {
            long long dx = NPCList[idx].X - merc->X, dy = NPCList[idx].Y - merc->Y;
            long long d2 = dx * dx + dy * dy;
            if (d2 <= aggro2) { best = idx; bestD = d2; }
        }
    }
    // 2) monsters already targeting owner or this mercenary, or current target
    const int mercServerId = merc->GetServerID() + 10000;
    for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
    {
        CHARLIST *m = &NPCList[i];
        if (!IsMonsterForMerc(m)) continue;
        bool engaged = (m->targetid == (int)owner->GetServerID()) || (m->targetid == mercServerId) || (m->targetid == merc->GetServerID() + 10000);
        if (!engaged && st.lastTarget == i + 10000) engaged = true;
        if (!engaged && activeSeek)
        {
            // Attack mode: any whitelisted monster inside AggroRangeTiles of the
            // owner is a candidate, except a monster another player is fighting
            // or one that is already chasing somebody else.
            long long ox = m->X - owner->X, oy = m->Y - owner->Y;
            if (ox * ox + oy * oy > aggro2) continue;
            if (OtherPlayerHuntingMonster(owner, m)) continue;
            const int mt = m->targetid;
            if (mt >= 10000) { if (mt != mercServerId) continue; }
            else if (mt >= 0 && mt != (int)owner->GetServerID()) continue;
            engaged = true;
        }
        if (!engaged) continue;
        long long dx = m->X - owner->X, dy = m->Y - owner->Y;
        if (dx * dx + dy * dy > aggro2) continue;
        long long mx = m->X - merc->X, my = m->Y - merc->Y;
        long long d2 = mx * mx + my * my;
        if (d2 < bestD) { bestD = d2; best = i; }
    }
    return best >= 0 ? (best + 10000) : -1;
}

void MoveToward(CHARLIST *n, int tx, int ty)
{
    if (!n) return;
    if (n->MoveLength > 0 && n->MovePathCount < n->MoveLength) return; // already walking
    // task-136: chase at the player's cadence too (run for long paths, walk for
    // short ones) instead of the class template's native sprite speed.
    {
        const int d = (std::max)(abs(tx - n->MoveSx), abs(ty - n->MoveSy));
        SetMercMovePowerForDelay(n, d > 5 ? kPlayerRunMs : kPlayerWalkMs);
    }
    if (NPC_MakePath(n, tx, ty, 2))
    {
        SendModifyPositionNPC(connections, n->GetServerID());
        SendMoveNPCArea(connections, n->GetServerID());
    }
}

int MercAttackRangePx(const CHARLIST *merc)
{
    // M1: class attack ranges.  Warrior is melee; mage/rogue keep their distance;
    // priest stands mid-range.  The battle pipeline does not enforce a distance, so
    // extending this is sufficient for ranged auto attacks and skills.
    const OwnerState *st = FindStateByNpc(merc->GetServerID());
    if (st)
    {
        switch (st->row.mercClass)
        {
        case MERC_CLASS_MAGE: return TILE_SIZE * 7;
        case MERC_CLASS_ROGUE: return TILE_SIZE * 8;
        case MERC_CLASS_PRIEST: return TILE_SIZE * 4;
        default: break;
        }
    }
    return TILE_SIZE * 2 + 12;
}

bool ComputeHire(OwnerState &st, int cls, bool forceNpc, std::string &msg)
{
    if (!g_cfg.enabled) { msg = "mercenary system disabled"; return false; }
    if (cls < 1 || cls > 4) { msg = "class must be warrior|mage|priest|rogue"; return false; }
    // task-129: dead current mercenary still blocks a switch (revive or dismiss
    // first); same-class while active is an idempotent no-op that never resets data.
    if (st.row.exists && st.row.state == MERC_STATE_DEAD) { msg = "current mercenary is dead; /merc revive or dismiss first"; return false; }
    if (st.row.exists && st.row.state == MERC_STATE_ACTIVE && st.row.mercClass == cls)
    {
        msg = "already active " + st.row.name + " Lv." + std::to_string(st.row.level) + " (no change)";
        Audit("HIRE_NOOP", st.ownerName, "class=" + ClassName(cls) + " name=" + st.row.name + " lv=" + std::to_string(st.row.level) + " kept=1");
        return true;
    }
    if (!forceNpc)
    {
        // task-123: player must be near the bar: either the legacy BarNpcNo (#76)
        // or one of the seated GT_MERC_BAR mercenaries placed in this city's bar.
        bool nearOk = false;
        bool anyInMap = false;
        if (NearNpc(st.ownerCn, g_cfg.barNpcNo, g_cfg.interactRangeTiles, anyInMap)) nearOk = true;
        if (!nearOk)
        {
            CHARLIST *o = CheckServerId((WORD)st.ownerCn);
            if (o)
            {
                const long long best = (long long)(TILE_SIZE * g_cfg.interactRangeTiles) * (TILE_SIZE * g_cfg.interactRangeTiles);
                for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
                {
                    CHARLIST *n = &NPCList[i];
                    if (n->bAlive != ALIVE_ || n->generationtype != GT_MERC_BAR) continue;
                    const long long dx = n->X - o->X, dy = n->Y - o->Y;
                    if (dx * dx + dy * dy <= best) { nearOk = true; break; }
                }
            }
        }
        if (!nearOk) { msg = "too far from bar NPC; go near the bar (or use /merc help)"; return false; }
    }
    const bool haveCurrent = st.row.exists;
    // The old single-row-per-owner PK would turn the archive UPDATE into an
    // overwrite of the old mercenary.  Refuse BEFORE any write unless the DB has
    // the multi-class PK (sql/mercenary-schema.sql or AutoMigrate=1).
    if (haveCurrent && st.row.mercClass != cls && !SchemaSupportsPerClass())
    {
        msg = "mercenary table needs multi-class migration (sql/mercenary-schema.sql or AutoMigrate=1)";
        Audit("HIRE_FAIL_SCHEMA", st.ownerName, "old=" + st.row.name + " old_class=" + ClassName(st.row.mercClass) + " want=" + ClassName(cls) + " changed=0");
        return false;
    }

    // ---- build the new in-memory state on copies; nothing is touched on failure ----
    const MercRow oldRow = st.row;
    const bool replacedActive = haveCurrent && (oldRow.state == MERC_STATE_ACTIVE);
    std::map<int, MercRow> saved = st.saved;
    std::string oldDesc;
    if (haveCurrent)
    {
        // Archive the current record (all growth/equip/hp fields stay as-is).
        MercRow archived = oldRow;
        archived.state = MERC_STATE_NONE;
        // task-168: archive keeps the mode the player had selected (no reset to follow);
        // a later rehire restores it verbatim.
        saved[archived.mercClass] = archived;
        oldDesc = oldRow.name + " Lv." + std::to_string(oldRow.level);
    }

    MercRow target;
    bool restored = false;
    std::map<int, MercRow>::iterator sit = saved.find(cls);
    if (sit != saved.end())
    {
        target = sit->second;
        saved.erase(sit);
        restored = true;
    }
    else
    {
        target = MercRow();
        target.exists = true;
        target.mercClass = cls;
        target.name = MercName(cls);
        target.level = 1;
        target.exp = 0;
        target.mode = MERC_MODE_DEFAULT; // task-168: new hire defaults to "跟随+攻击"
    }
    target.exists = true;
    target.mercClass = cls;
    if (target.name.empty()) target.name = MercName(cls);
    target.ownerCharId = st.ownerCharId;
    target.state = MERC_STATE_ACTIVE;
    // task-168: restored records keep their stored mode (old 0 stays follow; not stolen);
    // new records already default to MERC_MODE_DEFAULT.  Only invalid values normalize.
    target.mode = MercenaryModePolicy::Normalize(target.mode);
    {
        // Saved HP is restored and clamped to the class/level cap; a new record or
        // an archive saved at 0 HP (dead then dismissed) starts at full HP (same as
        // the M1 dismiss+rehire rule).  level/exp/skills/eq[8] are never modified.
        const int maxhp = MaxHpFor(target);
        int hp = target.hp;
        if (hp <= 0 || hp > maxhp) hp = maxhp;
        target.hp = hp;
    }

    // ---- one DB transaction: archive current active row -> upsert target row ----
    if (hDBC)
    {
        if (!DbExec("START TRANSACTION", true))
        {
            msg = "DB transaction start failed; current mercenary unchanged";
            Audit("HIRE_ROLLBACK", st.ownerName, "want=" + ClassName(cls) + " reason=begin_failed changed=0");
            return false;
        }
        bool ok = true;
        if (replacedActive) ok = DbSaveRow(st.ownerName, saved[oldRow.mercClass]); // state=0 + dismissed_at=NOW()
        if (ok) ok = DbSaveRow(st.ownerName, target);
        if (ok) ok = DbExec("COMMIT", true);
        if (!ok)
        {
            DbExec("ROLLBACK", true);
            msg = "DB save failed (transaction rolled back; current mercenary unchanged)";
            Audit("HIRE_ROLLBACK", st.ownerName, "old=" + oldDesc + " want=" + ClassName(cls) + " reason=write_failed changed=0");
            return false;
        }
    }
    else
    {
        msg = "DB handle not ready; current mercenary unchanged";
        return false;
    }

    // ---- commit succeeded: swap in-memory state, respawn entity ----
    st.saved = saved;
    st.row = target;
    st.energy = 100;
    st.lastEnergyTick = 0;
    for (int i = 0; i < 5; ++i) st.nextSkillTick[i] = 0;
    st.lastTarget = -1;
    st.nextAttackTick = 0;
    st.skillNoticeTick = 0;
    st.dirty = true;
    DespawnEntity(st); // the old active entity disappears; saved records have no entity
    const bool spawned = SpawnEntity(st);
    const std::string newDesc = target.name + " Lv." + std::to_string(target.level);
    std::string op;
    if (replacedActive)
    {
        if (restored) { op = "HIRE_REPLACE_RESTORE"; msg = "replaced " + oldDesc + " -> restored " + newDesc + " (old archived; progress kept)"; }
        else { op = "HIRE_REPLACE_NEW"; msg = "replaced " + oldDesc + " -> new " + newDesc + " (old archived; progress kept)"; }
    }
    else if (restored)
    {
        op = "HIRE_RESTORE";
        msg = "restored " + newDesc + " (progress kept)";
    }
    else
    {
        op = "HIRE";
        msg = "hired " + newDesc + " (new)";
    }
    if (!spawned) msg += " (spawn pending)";
    std::string detail = "new_class=" + ClassName(cls) + " new=" + newDesc + " lv=" + std::to_string(target.level) +
                         " exp=" + std::to_string(target.exp) + " mode=" + ModeName(target.mode) + " eq=" + EqCsv(target) + " restored=" + (restored ? "1" : "0") +
                         " owner_char_id=" + std::to_string(target.ownerCharId) + " spawned=" + (spawned ? "1" : "0");
    if (haveCurrent)
        detail = "old=" + oldRow.name + " old_class=" + ClassName(oldRow.mercClass) + " old_lv=" + std::to_string(oldRow.level) +
                 " old_exp=" + std::to_string(oldRow.exp) + " old_hp=" + std::to_string(oldRow.hp) + " old_eq=" + EqCsv(oldRow) +
                 " old_archived=" + (replacedActive ? "1" : "0") + " " + detail;
    Audit(op, st.ownerName, detail);
    return true;
}

bool ComputeDismiss(OwnerState &st, std::string &msg)
{
    if (!st.row.exists || st.row.state == MERC_STATE_NONE) { msg = "no mercenary hired"; return false; }
    int lv = st.row.level; std::string nm = st.row.name;
    // task-129: explicit DISMISS keeps the whole row as an archive (state=0,
    // dismissed_at=NOW(), level/exp/eq/hp untouched).  Rehiring that class later
    // restores it.  DB write first so a failure leaves the live mercenary intact.
    MercRow archived = st.row;
    archived.state = MERC_STATE_NONE;
    // task-168: keep the selected mode with the archive (rehire restores it).
    if (!DbSaveRow(st.ownerName, archived))
    {
        msg = "DB save failed (dismiss rolled back; mercenary unchanged)";
        Audit("DISMISS_ROLLBACK", st.ownerName, "name=" + nm + " changed=0");
        return false;
    }
    DespawnEntity(st);
    st.row = archived;
    st.dirty = false;
    Audit("DISMISS", st.ownerName, "name=" + nm + " class=" + ClassName(archived.mercClass) + " lv=" + std::to_string(lv) +
          " exp=" + std::to_string(archived.exp) + " eq=" + EqCsv(archived) + " archive_kept=1");
    msg = std::string("dismissed ") + nm + " (archive kept; rehire same class restores)";
    return true;
}

// task-130: fail-closed hospital proximity.
// targetNpc > 0 = the exact healer the player clicked (server NPC slot, i.e.
// client wire id - 10000); otherwise any live hospital NPC counts.  SCHOLIUM2
// spawns six #79 healers around tile (140,36): the old "any #79 within 8 tiles"
// rule let a player 9.6 tiles from the clicked healer pass because another #79
// was closer.  Player actions now validate the clicked healer.  A map with no
// live hospital NPC is a hard reject (the old "any && !nearNpc" guard failed
// open when anyInMap was false).
bool HospitalNearOwner(OwnerState &st, int targetNpc, std::string &msg)
{
    CHARLIST *o = CheckServerId((WORD)st.ownerCn);
    if (!o) { msg = "owner not online"; return false; }
    const long long limit = (long long)(TILE_SIZE * g_cfg.interactRangeTiles);
    const long long limit2 = limit * limit;
    if (targetNpc > 0)
    {
        if (targetNpc < NPC_LIST_START || targetNpc >= MAX_NPC_LIST)
        {
            msg = "hospital NPC not found";
            Log("hospital reject owner=%s target=%d reason=bad_slot", st.ownerName.c_str(), targetNpc);
            return false;
        }
        CHARLIST *n = &NPCList[targetNpc];
        if (n->bAlive != ALIVE_ || !MercenaryIsHospitalNpc(n))
        {
            msg = "hospital NPC not found";
            Log("hospital reject owner=%s target=%d reason=not_hospital", st.ownerName.c_str(), targetNpc);
            return false;
        }
        const long long dx = n->X - o->X, dy = n->Y - o->Y;
        const long long d2 = dx * dx + dy * dy;
        if (d2 > limit2)
        {
            msg = "too far from hospital NPC; go to the healer first";
            Log("hospital reject owner=%s target=%d dist_px=%d limit_px=%d range_tiles=%d clicked=1",
                st.ownerName.c_str(), targetNpc, (int)sqrt((double)d2), (int)limit, g_cfg.interactRangeTiles);
            return false;
        }
        return true;
    }
    bool any = false;
    const bool ok = NearNpc(st.ownerCn, g_cfg.hospitalNpcNo, g_cfg.interactRangeTiles, any);
    if (!ok)
    {
        msg = any ? "too far from hospital NPC; go to the healer first" : "hospital NPC not found";
        Log("hospital reject owner=%s any_hospital_npc=%d range_tiles=%d clicked=0",
            st.ownerName.c_str(), any ? 1 : 0, g_cfg.interactRangeTiles);
    }
    return ok;
}

bool ComputeRevive(OwnerState &st, bool forceNpc, std::string &msg, int targetNpc = -1)
{
    if (!st.row.exists || st.row.state != MERC_STATE_DEAD) { msg = "mercenary is not dead"; return false; }
    if (!forceNpc)
    {
        if (!HospitalNearOwner(st, targetNpc, msg)) return false;
    }
    CHARLIST *owner = OwnerChar(st);
    if (g_cfg.reviveCost > 0)
    {
        if (!owner || owner->Money < g_cfg.reviveCost) { msg = "not enough money for revive"; return false; }
        owner->Money -= g_cfg.reviveCost;
    }
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && NPCList[st.npcId].bAlive != REMOVE_)
        DeleteNpc(st.npcId);
    st.npcId = -1;
    st.row.state = MERC_STATE_ACTIVE;
    // task-168: revive keeps the mode selected before death (no silent reset to follow).
    st.row.mode = MercenaryModePolicy::Normalize(st.row.mode);
    st.row.hp = MaxHpFor(st.row);
    st.energy = 100;
    st.lastEnergyTick = 0;
    for (int i = 0; i < 5; ++i) st.nextSkillTick[i] = 0;
    st.dirty = true;
    DbSaveRow(st.ownerName, st.row);
    bool spawned = SpawnEntity(st);
    Audit("REVIVE", st.ownerName, "name=" + st.row.name + " lv=" + std::to_string(st.row.level) + " exp=" + std::to_string(st.row.exp) +
          " state_kept=level,exp,skills,equip" + (spawned ? " spawned=1" : " spawned=0"));
    msg = std::string("revived ") + st.row.name + " Lv." + std::to_string(st.row.level) + " (level/exp/skills/equip kept)";
    return true;
}

// task-123: hospital services.  HEAL restores a living mercenary's HP to the
// class/level cap; REVIVE (existing) restores a dead one.  Both require proximity
// to HospitalNpcNo (#79) unless a GM/admin caller passes force.
bool ComputeHeal(OwnerState &st, bool forceNpc, std::string &msg, int targetNpc = -1)
{
    if (!st.row.exists || st.row.state == MERC_STATE_NONE) { msg = "no mercenary hired"; return false; }
    if (st.row.state == MERC_STATE_DEAD) { msg = "mercenary is dead; use revive at the hospital"; return false; }
    if (!forceNpc)
    {
        if (!HospitalNearOwner(st, targetNpc, msg)) return false;
    }
    const int maxhp = MaxHpFor(st.row);
    const int before = st.row.hp;
    st.row.hp = maxhp;
    if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && NPCList[st.npcId].bAlive == ALIVE_ && MercenaryIsEntity(&NPCList[st.npcId]))
    {
        CHARLIST *n = &NPCList[st.npcId];
        n->HpMax = maxhp;
        n->Hp = maxhp;
        SendCharacterCondition(n, n->Hp);
    }
    st.dirty = true;
    DbSaveRow(st.ownerName, st.row);
    Audit("HEAL", st.ownerName, "name=" + st.row.name + " hp=" + std::to_string(before) + "->" + std::to_string(maxhp) + " fee=0");
    msg = std::string("healed ") + st.row.name + " HP " + std::to_string(before) + " -> " + std::to_string(maxhp) + " (fee 0)";
    return true;
}

// task-123: keep the player's original heal/revive paths untouched; the hospital
// window also offers a real player treatment via the existing character-condition
// packet (restores HP to max).  Dead players keep using the original revive flow.
bool ComputeHealPlayer(OwnerState &st, bool forceNpc, std::string &msg, int targetNpc = -1)
{
    CHARLIST *owner = OwnerChar(st);
    if (!owner) { msg = "owner not online"; return false; }
    if (!forceNpc)
    {
        if (!HospitalNearOwner(st, targetNpc, msg)) return false;
    }
    if (owner->Hp <= 0) { msg = "player is dead; use the original revive flow"; return false; }
    const int before = owner->Hp;
    if (owner->Hp < owner->HpMax) owner->Hp = owner->HpMax;
    SendCharacterCondition(owner, owner->Hp);
    Audit("HEALPLAYER", st.ownerName, "hp=" + std::to_string(before) + "->" + std::to_string(owner->Hp) + " fee=0");
    msg = std::string("healed player HP ") + std::to_string(before) + " -> " + std::to_string(owner->Hp) + " (fee 0)";
    return true;
}

// ---- task-123: seated mercenary-bar NPC helpers --------------------------------
int BarNpcClassFromSlot(int npcId)
{
    if (npcId < 0 || npcId >= MAX_NPC_LIST) return 0;
    for (int i = 0; i < kBarNpcCount; ++i)
        if (g_barNpcSlots[i] == npcId) return i + 1;
    return 0;
}

bool BarNpcsAlive()
{
    for (int i = 0; i < kBarNpcCount; ++i)
    {
        const int s = g_barNpcSlots[i];
        if (s < 0 || s >= MAX_NPC_LIST) return false;
        if (NPCList[s].bAlive != ALIVE_ || NPCList[s].generationtype != GT_MERC_BAR) return false;
    }
    return true;
}

void SendBarNpcName(int cn, int npcId)
{
    const int cls = BarNpcClassFromSlot(npcId);
    if (!cls) return;
    t_packet p;
    memset(&p, 0, sizeof(p));
    p.h.header.type = CMD_TAME_NAME_CHANGE;
    p.h.header.size = sizeof(t_tame_name_change);
    p.u.tame_name_change.id = (short)(npcId + 10000);
    strncpy(p.u.tame_name_change.name, kBarNpcNames[cls], NM_LENGTH - 1);
    QueuePacket(connections, cn, &p, 1);
    t_packet h;
    memset(&h, 0, sizeof(h));
    h.h.header.type = CMD_TAME_HOST_NAME;
    h.h.header.size = sizeof(t_tame_host_name);
    h.u.tame_host_name.id = (short)(npcId + 10000);
    strncpy(h.u.tame_host_name.hostname, kBarNpcHostName, NM_LENGTH - 1);
    QueuePacket(connections, cn, &h, 1);
}

void BroadcastBarNpcName(int npcId)
{
    const int cls = BarNpcClassFromSlot(npcId);
    if (!cls) return;
    t_packet p;
    memset(&p, 0, sizeof(p));
    p.h.header.type = CMD_TAME_NAME_CHANGE;
    p.h.header.size = sizeof(t_tame_name_change);
    p.u.tame_name_change.id = (short)(npcId + 10000);
    strncpy(p.u.tame_name_change.name, kBarNpcNames[cls], NM_LENGTH - 1);
    CastNPC2Other(npcId, &p);
    t_packet h;
    memset(&h, 0, sizeof(h));
    h.h.header.type = CMD_TAME_HOST_NAME;
    h.h.header.size = sizeof(t_tame_host_name);
    h.u.tame_host_name.id = (short)(npcId + 10000);
    strncpy(h.u.tame_host_name.hostname, kBarNpcHostName, NM_LENGTH - 1);
    CastNPC2Other(npcId, &h);
}

// task-123: tag every healer NPC (#79 HospitalNpcNo) with the host label "医院".
// The client only knows server NPC slots, so this HostName is what lets a real
// click on the original healer open the hospital widow.  The NPC's own name and
// all of its original behaviour are untouched.
void SendHospitalTag(int cn, int npcId)
{
    t_packet h;
    memset(&h, 0, sizeof(h));
    h.h.header.type = CMD_TAME_HOST_NAME;
    h.h.header.size = sizeof(t_tame_host_name);
    h.u.tame_host_name.id = (short)(npcId + 10000);
    strncpy(h.u.tame_host_name.hostname, "医院", NM_LENGTH - 1);
    QueuePacket(connections, cn, &h, 1);
}

// Spawn the four bar NPCs once per SCHOLIUM2 map process.  Idempotent; retries at
// most every 2s if a slot is missing.  Other maps never spawn them.
void EnsureBarNpcs()
{
    if (!g_cfg.enabled) return;
    // task-123: pick the seat row configured for THIS map (multi-city capable).
    const BarMapPlacement *seat = NULL;
    for (size_t m = 0; m < g_barMaps.size(); ++m)
        if (_stricmp(g_barMaps[m].map.c_str(), MapName) == 0) { seat = &g_barMaps[m]; break; }
    if (!seat) return;
    if (BarNpcsAlive()) return;
    const DWORD now = timeGetTime();
    if (g_lastBarSpawnTry && now - g_lastBarSpawnTry < 2000) return;
    g_lastBarSpawnTry = now;
    for (int i = 0; i < kBarNpcCount; ++i)
    {
        if (!seat->has[i]) continue;
        const int cls = i + 1;
        int slot = g_barNpcSlots[i];
        if (slot >= 0 && slot < MAX_NPC_LIST && NPCList[slot].bAlive == ALIVE_ && NPCList[slot].generationtype == GT_MERC_BAR)
            continue;
        slot = -1;
        for (int s = NPC_LIST_START; s < MAX_NPC_LIST; ++s)
            if (NPCList[s].bAlive == REMOVE_) { slot = s; break; }
        if (slot < 0) { Log("bar: no free NPC slot for class=%d", cls); return; }
        int x = seat->x[i], y = seat->y[i];
        NPC_AdjustPosition(1, &x, &y);
        if (x < 0 || y < 0) { x = seat->x[i]; y = seat->y[i]; }
        if (!NPC_Create(slot, kClassNpcIndex[cls], x, y, -1, i, GT_MERC_BAR, 0, 0))
        {
            Log("bar: NPC_Create failed class=%d slot=%d", cls, slot);
            continue;
        }
        CHARLIST *n = &NPCList[slot];
        memset(n->Name, 0, sizeof(n->Name));
        strncpy(n->Name, kBarNpcNames[cls], NM_LENGTH - 1);
        memset(n->HostName, 0, sizeof(n->HostName));
        strncpy(n->HostName, kBarNpcHostName, NM_LENGTH - 1);
        n->namenumber = 0;
        n->eventno = -1;
        n->generationtype = GT_MERC_BAR;
        n->patterntype = NPC_PATTERN_NO_MOVE_;
        n->oldpatterntype = NPC_PATTERN_NO_MOVE_;
        // Client wire field nAIType is 1 bit: use chair 1 for every bar NPC so all
        // four get the seated/chair sprite (chair 2 cannot be carried on the wire).
        n->ChairNum = 1;
        n->Race = HUMAN;
        n->bAlive = ALIVE_;
        g_barNpcSlots[i] = slot;
        BroadcastBarNpcName(slot);
        Log("bar npc spawned map=%s class=%d npc=%d tile=(%d,%d) spr=%d chair=%d", MapName, cls, slot, x, y, n->SprNo, n->ChairNum);
    }
}

void EnsureOwnerState(int cn)
{
    CHARLIST *ch = CheckServerId((WORD)cn);
    if (!ch || !ch->Name[0]) return;
    std::string oname = ch->Name;
    std::map<std::string, OwnerState>::iterator it = g_owners.find(oname);
    if (it == g_owners.end())
    {
        OwnerState st;
        st.ownerName = oname;
        st.ownerCn = cn;
        st.ownerCharId = (int)ch->total_id;
        st.loaded = true;
        LoadOwnerRows(st);
        it = g_owners.insert(std::make_pair(oname, st)).first;
    }
    it->second.ownerCn = cn;
    it->second.ownerCharId = (int)ch->total_id;
}

} // namespace

// ---------------------------------------------------------------------------
// Public API
// ---------------------------------------------------------------------------

// ---------------------------------------------------------------------------
// task-155 (MERC-TAUNT-AGGRO): taunt lock for the legacy monster AI.
//
// Root cause of "Taunt has no effect": the old Taunt only wrote
// m->targetid = mercIndex + 10000 for monsters that were already engaged with
// the owner.  On the next AI tick CAIManager::ProcessAIAccess/ProcessAIAttack
// call FindTarget() -> NPC_IsWhoNearPC(), which picks the NEAREST player/merc
// again (usually the owner standing next to the mercenary) and overwrote the
// taunted target before the monster could reach or hit the mercenary.
//
// This lock is consulted by CAIManager::FindTarget (both overloads) for a fixed
// window (kTauntLockMs = 8 s).  While valid it returns the mercenary wire id, so
// the completely normal AI path runs: ProcessAIAccess -> CheckAndDoAttack /
// TargetMove -> SendNpcAttack -> RecvNpcAttack -> DecLife(Hp) / CMD_COMBAT_RESULT
// and the mercenary really takes damage (hurt/die path already existed).
// The lock self-expires; it is also dropped as soon as the mercenary is dead /
// dismissed, the owner is offline/dead/GM-observe, the monster is gone, or the
// monster is pulled more than 16 tiles away from its taunter.
// ---------------------------------------------------------------------------
struct MercTauntLock
{
    int mercNpcId;
    int ownerCn;
    unsigned long untilMs;
};
std::map<int, MercTauntLock> g_tauntLocks;
const int kTauntRadiusTiles = 6;   // AoE radius around the mercenary (was 6)
const int kTauntMaxTargets = 8;    // cap: nearest 8 ordinary monsters only
const unsigned long kTauntLockMs = 8000; // forced-target duration
const long long kTauntLeash2 = (long long)(16 * TILE_SIZE) * (16 * TILE_SIZE);
// task-162: SCHOLIUM2 newbie monsters (Rat/Slime=AIBase 290, Cow/Sheep=250) have
// npc_generation.AIType=0 -> CHARLIST.ChairNum==0: they are OLD CLIENT-DRIVEN AI.
// MovingNPC only calls CAIManager::ProcessNPCAI when ChairNum!=0 (NPC_pattern.cpp
// 803/837), so the server never runs FindTarget/TargetMove/CheckAndDoAttack for
// them, and the hardened user ingress rejects client CMD_NPC_ATTACK (ServerOnly in
// ClientBattleIngress.h).  A taunt targetid alone therefore never becomes an
// attack.  These two values drive those old-AI monsters server-side for the
// lifetime of the taunt/retaliation lock (chase + normal SendNpcAttack).
const int kTauntReachTiles = 2;            // melee reach for the server-side driver
const unsigned long kTauntAttackIntervalMs = 900; // per-monster attack cadence
const long long kTauntReach2 = (long long)(TILE_SIZE * kTauntReachTiles) * (TILE_SIZE * kTauntReachTiles);
std::map<int, unsigned long> g_tauntNextAttackTick;

int MercenaryTauntTargetForMonster(int monsterIdx, unsigned long nowMs)
{
    std::map<int, MercTauntLock>::iterator it = g_tauntLocks.find(monsterIdx);
    if (it == g_tauntLocks.end()) return -1;
    const MercTauntLock lock = it->second;
    bool ok = (nowMs < lock.untilMs);
    if (ok && (monsterIdx < NPC_LIST_START || monsterIdx >= MAX_NPC_LIST)) ok = false;
    if (ok && !IsMonsterForMerc(&NPCList[monsterIdx])) ok = false;
    if (ok)
    {
        CHARLIST *merc = (lock.mercNpcId >= 0 && lock.mercNpcId < MAX_NPC_LIST) ? &NPCList[lock.mercNpcId] : NULL;
        CHARLIST *owner = (lock.ownerCn >= 0) ? CheckServerId((WORD)lock.ownerCn) : NULL;
        OwnerState *st = FindStateByNpc(lock.mercNpcId);
        if (!merc || merc->bAlive != ALIVE_ || !MercenaryIsEntity(merc)) ok = false;
        else if (!owner || owner->Name[0] == 0 || owner->bAlive >= DEAD_ || owner->Hp <= 0 ||
                 owner->GetState() == CON_STONE || GmDevSelfIsGmModeOn(lock.ownerCn)) ok = false;
        else if (!st || st->ownerCn != lock.ownerCn || !st->row.exists || st->row.state != MERC_STATE_ACTIVE ||
                 st->npcId != lock.mercNpcId) ok = false;
        else
        {
            const long long dx = (long long)merc->X - NPCList[monsterIdx].X;
            const long long dy = (long long)merc->Y - NPCList[monsterIdx].Y;
            if (dx * dx + dy * dy > kTauntLeash2) ok = false;
        }
    }
    if (!ok)
    {
        g_tauntLocks.erase(it);
        return -1;
    }
    return lock.mercNpcId + 10000;
}

// task-162: a mercenary hit on an ordinary monster (from any physical/magic source)
// also writes the same lock, so old-client-AI monsters that the mercenary hits
// naturally retaliate on the mercenary via the server-side driver below, and
// legacy server-AI monsters keep their target on the mercenary through FindTarget.
// Only the hit monster is locked (no "all monsters attack the merc" behaviour).
void MercenaryTauntOnMercHit(void *monsterPtr, void *mercPtr)
{
    if (!monsterPtr || !mercPtr) return;
    CHARLIST *m = (CHARLIST *)monsterPtr;
    CHARLIST *merc = (CHARLIST *)mercPtr;
    if (!MercenaryIsEntity(merc) || merc->bAlive != ALIVE_) return;
    if (!IsMonsterForMerc(m)) return;
    const int mi = (int)m->GetServerID();
    const int mis = (int)merc->GetServerID();
    if (mi < NPC_LIST_START || mi >= MAX_NPC_LIST || mis < 0 || mis >= MAX_NPC_LIST) return;
    const int ownerCn = merc->ctrlpc;
    OwnerState *st = FindStateByNpc(mis);
    if (!st || st->ownerCn != ownerCn || !st->row.exists || st->row.state != MERC_STATE_ACTIVE) return;
    MercTauntLock lock;
    lock.mercNpcId = mis;
    lock.ownerCn = ownerCn;
    lock.untilMs = timeGetTime() + kTauntLockMs;
    g_tauntLocks[mi] = lock;
    m->targetid = mis + 10000;
    g_tauntNextAttackTick[mi] = timeGetTime(); // first server-driven attack as soon as in reach
}

// task-162: server-side chase/attack driver for taunted/retaliating OLD-AI monsters
// (ChairNum==0, patterntype 250/290 etc.).  Called from MercenaryTick (~600ms).
// Legacy server-AI monsters (ChairNum!=0, pattern 601-610) are NOT handled here:
// CAIManager::FindTarget already honours the same lock and runs their AI.
void MercenaryTauntDriveTick(unsigned long nowMs)
{
    if (g_tauntLocks.empty()) return;
    std::vector<int> keys;
    keys.reserve(g_tauntLocks.size());
    for (std::map<int, MercTauntLock>::iterator it = g_tauntLocks.begin(); it != g_tauntLocks.end(); ++it)
        keys.push_back(it->first);
    for (size_t k = 0; k < keys.size(); ++k)
    {
        const int mi = keys[k];
        if (mi < NPC_LIST_START || mi >= MAX_NPC_LIST) continue;
        const int mercWire = MercenaryTauntTargetForMonster(mi, nowMs); // validates + prunes invalid locks
        if (mercWire < 0) continue;
        CHARLIST *m = &NPCList[mi];
        if (!m || m->bAlive != ALIVE_ || m->ChairNum != 0) continue; // legacy server AI handled by AIManager
        const int mis = mercWire - 10000;
        if (mis < 0 || mis >= MAX_NPC_LIST) continue;
        CHARLIST *merc = &NPCList[mis];
        if (!merc || merc->bAlive != ALIVE_) continue;
        // Re-assert every tick: the old client AI may overwrite targetid with a player.
        m->targetid = mercWire;
        const long long dx = (long long)m->X - merc->X;
        const long long dy = (long long)m->Y - merc->Y;
        const long long d2 = dx * dx + dy * dy;
        if (d2 <= kTauntReach2)
        {
            unsigned long &next = g_tauntNextAttackTick[mi];
            if (next == 0) next = nowMs;
            if (nowMs < next) continue;
            // Attack through the completely normal battle pipeline (FilterNpcAttack ->
            // CPhysicalAttack::AttackShort -> Result -> DecLife -> CMD_COMBAT_RESULT_H),
            // exactly like a server-AI monster's CheckAndDoAttack -> SendAttack.
            m->MoveLength = m->MovePathCount = 0;
            const int hpBefore = merc->Hp;
            g_pBattleManager->SendNpcAttack(m->GetServerID());
            next = nowMs + kTauntAttackIntervalMs;
            Log("taunt drive attack monster=%d pat=%d merc=%d dist_px=%d hp_before=%d hp_after=%d",
                mi, (int)m->patterntype, mis, (int)sqrt((double)d2), hpBefore, merc->Hp);
        }
        else if (m->MoveLength <= m->MovePathCount)
        {
            // Chase via the normal monster pathing + broadcast CMD_MOVE; the server
            // moves the old-AI monster even though its client AI would not.
            if (NPC_MakePath(m, merc->MoveSx, merc->MoveSy, 2))
            {
                SendModifyPositionNPC(connections, m->GetServerID());
                SendMoveNPCArea(connections, m->GetServerID());
                Log("taunt drive chase monster=%d pat=%d merc=%d from=(%d,%d) to=(%d,%d) dist_px=%d",
                    mi, (int)m->patterntype, mis, (int)m->MoveSx, (int)m->MoveSy, (int)merc->MoveSx, (int)merc->MoveSy, (int)sqrt((double)d2));
            }
        }
    }
}

void MercenarySetAuditDir(const char *path)
{
    if (path && path[0]) g_auditPath = path;
}

bool MercenaryIsEntity(const void *character)
{
    if (!character) return false;
    const CHARLIST *ch = (const CHARLIST *)character;
    return ch->generationtype == GT_MERCENARY;
}

int MercenaryGetOwnerCn(const void *character)
{
    if (!MercenaryIsEntity(character)) return -1;
    return ((const CHARLIST *)character)->ctrlpc;
}

void *MercenaryGetOwnerChar(const void *character)
{
    if (!MercenaryIsEntity(character)) return NULL;
    const CHARLIST *n = (const CHARLIST *)character;
    if (n->ctrlpc < 0 || n->ctrlpc >= DRAGON_MAX_CONNECTIONS_) return NULL;
    CHARLIST *o = CheckServerId((WORD)n->ctrlpc);
    return o ? (void *)o : NULL;
}

int MercenaryGetAttackPower(const void *character)
{
    if (!MercenaryIsEntity(character)) return 0;
    const CHARLIST *n = (const CHARLIST *)character;
    OwnerState *st = FindStateByNpc(n->GetServerID());
    if (!st) return 5;
    int cls = st->row.mercClass;
    int base = (cls >= 1 && cls <= 4) ? kClassAtkBase[cls] : 7;
    // task-170: equipment attack follows the player item formula (Damage is
    // encoded total*10000 + random; see EquipItemCalcAttackPower in OP_Inv.cpp).
    const int bonusTotal = MercEquipAttackTotal(st->row);
    const int bonusRandom = MercEquipAttackRandom(st->row);
    int atk = base + st->row.level * 2 + bonusTotal + (rand() % 4);
    if (bonusRandom > 0) atk += rand() % (bonusRandom + 1);
    if (atk < 1) atk = 1;
    return atk;
}

int MercenaryGetDefenceValue(const void *character)
{
    if (!MercenaryIsEntity(character)) return 0;
    const CHARLIST *n = (const CHARLIST *)character;
    OwnerState *st = FindStateByNpc(n->GetServerID());
    if (!st) return 2;
    // task-170: base (2 + level + class bonus) + sum of GetAR_or_DH() (armor AC).
    return MercEquipDefenceFor(st->row);
}

void MercenaryGrantCombatExp(void *ownerPtr, void *targetPtr, int exp, int criteria)
{
    EnsureInitialized();
    if (!g_cfg.enabled || !ownerPtr || !targetPtr || exp <= 0) return;
    CHARLIST *owner = (CHARLIST *)ownerPtr;
    CHARLIST *target = (CHARLIST *)targetPtr;
    if (!owner->IsPlayer() || !target->IsNpc()) return;
    if (target->IsTamedNpc() || MercenaryIsEntity(target)) return;
    OwnerState *st = FindStateByOwner(owner->Name);
    if (!st) return;
    if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE || st->npcId < 0) return;
    CHARLIST *merc = &NPCList[st->npcId];
    if (merc->bAlive != ALIVE_ || !MercenaryIsEntity(merc)) return;
    long long dx = merc->X - owner->X, dy = merc->Y - owner->Y;
    const long long maxD = (long long)(12 * TILE_SIZE) * (12 * TILE_SIZE);
    if (dx * dx + dy * dy > maxD) return;
    long long gain = (long long)exp * g_cfg.expPercent / 100;
    if (gain < 1) gain = 1;
    if (gain > 100000) gain = 100000;
    GrantExp(*st, gain, "combat");
}

void MercenaryOnMercDeath(void *victimPtr, void *killerPtr)
{
    EnsureInitialized();
    if (!victimPtr) return;
    CHARLIST *victim = (CHARLIST *)victimPtr;
    int npcId = victim->GetServerID();
    OwnerState *st = FindStateByNpc(npcId);
    if (!st) return;
    if (st->row.state == MERC_STATE_DEAD) return;
    st->row.state = MERC_STATE_DEAD;
    st->row.hp = 0;
    st->dirty = true;
    // task-168: death must not overwrite the player's selected mode; revive resumes it.
    // (A dead mercenary is fully stopped by the dead-state branch like before.)
    st->row.mode = MercenaryModePolicy::Normalize(st->row.mode);
    DbSaveRow(st->ownerName, st->row);
    // task-143 (D-01): a dead mercenary must not disappear.  Stop the generic NPC
    // corpse countdown (NPC_CheckRemove) from ever hiding/removing this entity and
    // tell every viewer about CON_DEATH right now.  Before this change the dead
    // branch of MercenaryTick below deleted the entity ~0.8s after death, so the
    // client never had time to show the fall / lying pose.  The body now stays as
    // DEAD_ until REVIVE (delete + respawn) or DISMISS (DespawnEntity).
    victim->deadcount = 0;
    victim->MoveLength = victim->MovePathCount = 0;
    SendCharacterCondition(victim, 0);
    // task-113: admin KILL / KILL test path passes no killer -> mark it as a test kill
    // instead of the misleading "unknown"; real monster/player kills carry the killer.
    std::string killerName = killerPtr ? ((CHARLIST *)killerPtr)->Name : "admin-test";
    Log("death owner=%s npc=%d killer=%s level=%d exp=%lld", st->ownerName.c_str(), npcId, killerName.c_str(), st->row.level, st->row.exp);
    Audit("DEATH", st->ownerName, "npc=" + std::to_string(npcId) + " killer=" + killerName + " lv=" + std::to_string(st->row.level) +
          " exp=" + std::to_string(st->row.exp) + " keep_level_exp_skills_equip=1");
    SendNotice(st->ownerCn, std::string("Merc-") + ClassName(st->row.mercClass) + " died. Go to the hospital NPC and use /merc revive.");
}

void MercenaryOnEntityAdded(int viewerCn, int npcId)
{
    if (npcId >= 0 && npcId < MAX_NPC_LIST && MercenaryIsBarNpc(&NPCList[npcId]))
    {
        SendBarNpcName(viewerCn, npcId);
        return;
    }
    if (npcId >= 0 && npcId < MAX_NPC_LIST && MercenaryIsHospitalNpc(&NPCList[npcId]))
    {
        SendHospitalTag(viewerCn, npcId);
        return;
    }
    SendMercName(viewerCn, npcId, true);
}

// task-123: public predicate used by Area.cpp (new viewer gets the bar NPC name).
bool MercenaryIsBarNpc(const void *character)
{
    const CHARLIST *ch = (const CHARLIST *)character;
    if (!ch) return false;
    for (int i = 0; i < kBarNpcCount; ++i)
        if (g_barNpcSlots[i] >= 0 && ch == &NPCList[g_barNpcSlots[i]]) return true;
    return false;
}

// task-123: original healer NPCs (npc_index == HospitalNpcNo, default 79).
bool MercenaryIsHospitalNpc(const void *character)
{
    const CHARLIST *ch = (const CHARLIST *)character;
    if (!ch || g_cfg.hospitalNpcNo <= 0) return false;
    if (ch->bAlive != ALIVE_) return false;
    if (ch->generationtype == GT_MERCENARY || ch->generationtype == GT_MERC_BAR) return false;
    return ch->npc_index == g_cfg.hospitalNpcNo;
}

bool MercenaryHandleChat(int cn, const char *text)
{
    if (!text) return false;
    std::string line = Trim(text);
    if (line.size() < 5) return false;
    if (_strnicmp(line.c_str(), "/merc", 5) != 0) return false;
    EnsureInitialized();
    if (line.size() > 5 && line[5] != ' ' && line[5] != '\t') return false;
    CHARLIST *ch = CheckServerId((WORD)cn);
    if (!ch) return false;
    EnsureOwnerState(cn);
    OwnerState *st = FindStateByOwner(ch->Name);
    if (!st) return true;
    std::istringstream iss(line.substr(5));
    std::string cmd; iss >> cmd; cmd = Lower(cmd);
    std::string msg;
    if (cmd.empty() || cmd == "help")
    {
        SendNotice(cn, "commands: /merc hire <warrior|mage|priest|rogue> | status | dismiss | revive | heal | healplayer | follow | hold | stop | attack|followattack");
        SendNotice(cn, "模式（默认：跟随+攻击）：停手 > 停留 > 跟随 > 跟随+攻击（显式覆盖优先级，左高）。");
        SendNotice(cn, "跟随+攻击：无目标跟随；有怪时攻击优先于跟随（仅怪物，不攻击玩家/友方/NPC）；目标消失回跟随。");
        SendNotice(cn, "跟随=只跟随并协助已交战目标、不主动找怪；停留=原地防御不跟随；停手=不主动打不移动。停手/死亡/GM隐即停手。");
        SendNotice(cn, "默认/存档：新雇默认「跟随+攻击」；已保存模式（含旧存档）不偷改，重雇/复活沿用；/merc attack 与 followattack 等价。");
        SendNotice(cn, "雇佣其他职业会自动替换当前佣兵并完整保留旧进度；重雇旧职业恢复其 Lv/exp/技能/装备（每角色同时仅 1 名出战）。");
        SendNotice(cn, "医院治疗/复活需站在医院治疗师（#79）8 格内；酒吧雇佣需站在「独酌」佣兵 8 格内。");
        SendNotice(cn, "UI: /merc ui (GM only); exp=25% owner base (no 100x)");
        SendNotice(cn, "M1: Lv.20 class skills auto-cast with cooldown+energy; Lv.40+ unlock only; steal is M2");
        SendNotice(cn, "装备：Shift+右键背包装备可给佣兵；/merc equip bag=<页>,<行>,<列> [slot=1..8]；/merc unequip slot=1..8 [bag=<页>,<行>,<列>]（槽1..8=武器/副手/头/甲/项链/鞋/饰品1/饰品2）");
        return true;
    }
    if (cmd == "hire")
    {
        std::string cs; iss >> cs;
        int cls = ParseClass(cs);
        if (cls == 0) { SendNotice(cn, "usage: /merc hire warrior|mage|priest|rogue"); return true; }
        if (ComputeHire(*st, cls, false, msg)) SendNotice(cn, msg);
        else SendNotice(cn, "hire failed: " + msg);
        return true;
    }
    if (cmd == "status")
    {
        SendNotice(cn, RowSummary(st->row));
        {
            const std::string sv = SavedToken(*st, st->row.exists && st->row.state == MERC_STATE_NONE);
            if (!sv.empty())
            {
                std::string line = "saved classes (rehire restores):";
                std::istringstream ss(sv);
                std::string item;
                while (std::getline(ss, item, ';'))
                {
                    int c = 0, lv = 0; long long ex = 0; int eqc = 0, hp = 0;
                    if (sscanf(item.c_str(), "%d,%d,%lld,%d,%d", &c, &lv, &ex, &eqc, &hp) == 5)
                        line += " " + ClassName(c) + " Lv." + std::to_string(lv) + " exp=" + std::to_string(ex) + " eq=" + std::to_string(eqc) + "/8";
                }
                SendNotice(cn, line);
            }
        }
        return true;
    }
    if (cmd == "dismiss")
    {
        if (ComputeDismiss(*st, msg)) SendNotice(cn, msg); else SendNotice(cn, "dismiss failed: " + msg);
        return true;
    }
    if (cmd == "revive")
    {
        if (ComputeRevive(*st, false, msg)) SendNotice(cn, msg); else SendNotice(cn, "revive failed: " + msg);
        return true;
    }
    if (cmd == "heal")
    {
        if (ComputeHeal(*st, false, msg)) SendNotice(cn, msg); else SendNotice(cn, "heal failed: " + msg);
        return true;
    }
    if (cmd == "healplayer")
    {
        if (ComputeHealPlayer(*st, false, msg)) SendNotice(cn, msg); else SendNotice(cn, "healplayer failed: " + msg);
        return true;
    }
    if (cmd == "follow" || cmd == "hold" || cmd == "stop" || cmd == "attack" || cmd == "followattack" || cmd == "follow+attack" || cmd == "follow_attack")
    {
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE) { SendNotice(cn, "no active mercenary"); return true; }
        int m = ParseModeToken(cmd);
        if (m < 0) { SendNotice(cn, "unknown mode"); return true; }
        ApplyModeChange(*st, m, "chat");
        DbSaveRow(st->ownerName, st->row);
        Audit("MODE", st->ownerName, std::string("mode=") + ModeName(m));
        SendNotice(cn, std::string("mode=") + ModeName(m));
        return true;
    }
    if (cmd == "equip" || cmd == "unequip")
    {
        std::string rest;
        std::getline(iss, rest);
        rest = Trim(rest);
        int p1 = -1, p2 = -1, p3 = -1;
        const bool hasBag = ParseBagCellToken(rest, p1, p2, p3);
        const int slot = ParseKeyIntToken(rest, "slot", -1);
        const int page = ParseKeyIntToken(rest, "page", -1);
        std::string why;
        bool ok;
        if (cmd == "equip")
        {
            if (!hasBag) { SendNotice(cn, "usage: /merc equip bag=<page>,<row>,<col> [slot=1..8]"); return true; }
            ok = MercEquipFromBag(cn, *st, p1, p2, p3, slot, "chat", msg, why);
        }
        else
        {
            ok = MercEquipUnequip(cn, *st, slot, page, hasBag ? p1 : -1, hasBag ? p2 : -1, hasBag ? p3 : -1, "chat", msg, why);
        }
        SendNotice(cn, msg);
        Audit(ok ? "EQUIP" : "EQUIP_DENY", st->ownerName,
              "via=chat owner_char_id=" + std::to_string(st->ownerCharId) + " op=" + cmd + " bag=" +
              std::to_string(p1) + "," + std::to_string(p2) + "," + std::to_string(p3) + " slot=" + std::to_string(slot) +
              " ok=" + (ok ? "1" : "0") + (ok ? "" : (" reason=" + why)));
        return true;
    }
    SendNotice(cn, "unknown /merc command; try /merc help");
    return true;
}

// task-155: forward declaration for the admin-only TAUNT/TAUNTTEST probe helper
// (the real definition lives below, next to the normal skill tick).
void TryCastClassSkill(OwnerState &st, CHARLIST *owner, CHARLIST *merc, int targetIdx, DWORD now);

std::string MercenaryAdminCommand(const char *args)
{
    EnsureInitialized();
    std::istringstream iss(Trim(args ? args : ""));
    std::string cmd; iss >> cmd; cmd = Lower(cmd);
    if (cmd.empty() || cmd == "help")
        return "OK commands: MERC HELP | STATUS [owner] | DETAIL <owner> | SAVED <owner> | PLAYER <owner> | HIRE <owner> <class> [force] (auto-replaces, keeps old archive) | DISMISS <owner> | REVIVE <owner> [force] | HEAL <owner> [force] | HEALPLAYER <owner> [force] | MODE <owner> follow|hold|stop|attack|followattack (attack=跟随+攻击 default) | EQUIP <owner> bag=<page>,<row>,<col> [slot=1..8] | UNEQUIP <owner> slot=1..8 [bag=<page>,<row>,<col>] [page=0..2] | AGGRO <owner> | KILL <owner> | EXP <owner> <amount> | SAVE <owner>";
    if (cmd == "status")
    {
        std::string who; iss >> who;
        if (!who.empty())
        {
            int cn = FindOwnerCnByName(who);
            if (cn < 0) return "ERR owner not online";
            EnsureOwnerState(cn);
            OwnerState *st = FindStateByOwner(who);
            if (!st) return "ERR state not found";
            return std::string("OK ") + who + " " + RowSummary(st->row);
        }
        std::ostringstream os;
        os << "OK";
        for (std::map<std::string, OwnerState>::iterator it = g_owners.begin(); it != g_owners.end(); ++it)
            os << " | " << it->first << ": " << RowSummary(it->second.row);
        return os.str();
    }
    if (cmd == "detail")
    {
        // task-113: compact key=value row for the client mercenary panel (GmDevMerc).
        // Structure: OK class=.. name=.. lv=.. exp=.. need=.. state=.. mode=.. hp=.. maxhp=.. energy=.. owner_char_id=.. eq=a,b,c,d,e,f,g,h
        std::string who; iss >> who;
        if (who.empty()) return "ERR missing owner name";
        int cn = FindOwnerCnByName(who);
        if (cn < 0) return "ERR owner not online";
        EnsureOwnerState(cn);
        OwnerState *st = FindStateByOwner(who);
        if (!st) return "ERR state not found";
        // task-129: even without an active mercenary the owner may have saved
        // class records; expose them so the bar windows / GM panel can show
        // "已保存 Lv.X · 重雇自动恢复".  Format: class,level,exp,eqCount,hp;...
        if (!st->row.exists || st->row.state == MERC_STATE_NONE)
        {
            const std::string sv = SavedToken(*st, true);
            if (sv.empty()) return "OK none";
            return "OK none saved=" + sv;
        }
        std::ostringstream os;
        os << "OK class=" << st->row.mercClass << " name=" << st->row.name
           << " lv=" << st->row.level << " exp=" << st->row.exp
           << " need=" << ((st->row.level >= g_cfg.maxLevel) ? 0 : NeedExpFor(st->row.level))
           << " state=" << StateName(st->row.state) << " mode=" << ModeName(st->row.mode)
           << " hp=" << st->row.hp << " maxhp=" << MaxHpFor(st->row)
           << " energy=" << st->energy << " owner_char_id=" << st->row.ownerCharId
           << " def=" << MercEquipDefenceFor(st->row) << " atk=" << MercEquipAttackFor(st->row)
           << " wt=" << MercEquipWeight(st->row) << " eq=";
        for (int i = 0; i < 8; ++i) { if (i) os << ","; os << st->row.eq[i]; }
        {
            const std::string sv = SavedToken(*st, false);
            if (!sv.empty()) os << " saved=" << sv;
        }
        return os.str();
    }
    if (cmd == "player")
    {
        // task-123: player HP/status for the hospital window.
        std::string who; iss >> who;
        if (who.empty()) return "ERR missing owner name";
        int cn = FindOwnerCnByName(who);
        if (cn < 0) return "ERR owner not online";
        CHARLIST *ch = CheckServerId((WORD)cn);
        if (!ch) return "ERR owner offline";
        std::ostringstream os;
        os << "OK name=" << ch->Name << " hp=" << ch->Hp << " maxhp=" << ch->HpMax
           << " dead=" << ((ch->Hp <= 0) ? 1 : 0) << " money=" << ch->Money;
        return os.str();
    }
    if (cmd == "reload")
    {
        LoadConfig();
        g_needReloadConfig = false;
        return "OK config reloaded";
    }
    if (cmd == "saved")
    {
        // task-129: read-only archive view for tools/QA: class,level,exp,eqCount,hp;...
        std::string who; iss >> who;
        if (who.empty()) return "ERR missing owner name";
        int cn = FindOwnerCnByName(who);
        if (cn < 0) return "ERR owner not online";
        EnsureOwnerState(cn);
        OwnerState *st = FindStateByOwner(who);
        if (!st) return "ERR state not found";
        const std::string sv = SavedToken(*st, st->row.exists && st->row.state == MERC_STATE_NONE);
        return sv.empty() ? std::string("OK none") : ("OK " + sv);
    }
    std::string who; iss >> who;
    if (who.empty()) return "ERR missing owner name";
    int cn = FindOwnerCnByName(who);
    if (cn < 0) return "ERR owner not online";
    EnsureOwnerState(cn);
    OwnerState *st = FindStateByOwner(who);
    if (!st) return "ERR state not found";
    std::string msg;
    if (cmd == "equip" || cmd == "unequip")
    {
        // task-170: same core as the normal-player EQUIP/UNEQUIP protocol; GM
        // admin is loopback+token only and may drive an online owner for tests.
        std::string tail;
        std::getline(iss, tail);
        tail = Trim(tail);
        int p1 = -1, p2 = -1, p3 = -1;
        const bool hasBag = ParseBagCellToken(tail, p1, p2, p3);
        const int slot = ParseKeyIntToken(tail, "slot", -1);
        const int page = ParseKeyIntToken(tail, "page", -1);
        std::string why;
        bool ok;
        if (cmd == "equip")
        {
            if (!hasBag) return "ERR usage: MERC EQUIP <owner> bag=<page>,<row>,<col> [slot=1..8]";
            ok = MercEquipFromBag(cn, *st, p1, p2, p3, slot, "admin", msg, why);
        }
        else
        {
            ok = MercEquipUnequip(cn, *st, slot, page, hasBag ? p1 : -1, hasBag ? p2 : -1, hasBag ? p3 : -1, "admin", msg, why);
        }
        Audit(ok ? "EQUIP" : "EQUIP_DENY", st->ownerName,
              std::string("via=admin owner_char_id=") + std::to_string(st->ownerCharId) + " bag=" +
              std::to_string(p1) + "," + std::to_string(p2) + "," + std::to_string(p3) + " slot=" + std::to_string(slot) +
              " ok=" + (ok ? "1" : "0") + (ok ? "" : (" reason=" + why)));
        return (ok ? "OK " : "ERR ") + msg;
    }
    if (cmd == "hire")
    {
        std::string cs; iss >> cs; int cls = ParseClass(cs);
        if (cls == 0) return "ERR class must be warrior|mage|priest|rogue";
        std::string force; iss >> force;
        if (ComputeHire(*st, cls, !force.empty(), msg)) return "OK " + msg;
        return "ERR " + msg;
    }
    if (cmd == "dismiss")
    {
        if (ComputeDismiss(*st, msg)) return "OK " + msg;
        return "ERR " + msg;
    }
    if (cmd == "revive")
    {
        std::string force; iss >> force;
        if (ComputeRevive(*st, !force.empty(), msg)) return "OK " + msg;
        return "ERR " + msg;
    }
    if (cmd == "heal")
    {
        std::string force; iss >> force;
        if (ComputeHeal(*st, !force.empty(), msg)) return "OK " + msg;
        return "ERR " + msg;
    }
    if (cmd == "healplayer")
    {
        std::string force; iss >> force;
        if (ComputeHealPlayer(*st, !force.empty(), msg)) return "OK " + msg;
        return "ERR " + msg;
    }
    if (cmd == "mode")
    {
        std::string ms; iss >> ms; ms = Lower(ms);
        std::string src; iss >> src; src = Lower(src); // task-118: optional caller tag ("ui" from the panel)
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE) return "ERR no active mercenary";
        int m = ParseModeToken(ms);
        if (m < 0) return "ERR mode must be follow|hold|stop|attack|followattack (attack=跟随+攻击)";
        ApplyModeChange(*st, m, (src == "ui") ? "ui" : "admin");
        DbSaveRow(st->ownerName, st->row);
        Audit("MODE", st->ownerName, std::string("mode=") + ModeName(m) + " by=" + (src == "ui" ? "ui" : "admin"));
        return std::string("OK mode=") + ModeName(m);
    }
    if (cmd == "kill")
    {
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE || st->npcId < 0) return "ERR no active mercenary entity";
        CHARLIST *n = &NPCList[st->npcId];
        n->Hp = 0;
        killCharacter(NULL, n);
        return "OK killed npc=" + std::to_string(st->npcId) + " (test death path)";
    }
    if (cmd == "testhp")
    {
        // task-118: admin test helper for deterministic M1 verification.  Sets the
        // live mercenary entity HP (clamped to the level-derived HpMax) so the
        // Lv.20 Heal threshold (<70% of the NEW cap) can be tested without waiting
        // for hundreds of weak monster hits.  Loopback admin-token only; never
        // reachable from player commands; does not change any production rule.
        long long hp = 0; iss >> hp;
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE || st->npcId < 0) return "ERR no active mercenary entity";
        CHARLIST *n = &NPCList[st->npcId];
        if (!MercenaryIsEntity(n) || n->bAlive != ALIVE_) return "ERR merc entity not alive";
        const int maxhp = MaxHpFor(st->row);
        if (hp < 1) hp = 1;
        if (hp > maxhp) hp = maxhp;
        n->HpMax = maxhp;
        n->Hp = (int)hp;
        st->row.hp = n->Hp;
        st->dirty = true;
        Log("test helper: set hp owner=%s npc=%d hp=%d/%d", st->ownerName.c_str(), st->npcId, n->Hp, n->HpMax);
        return "OK hp=" + std::to_string(n->Hp) + "/" + std::to_string(n->HpMax);
    }
    if (cmd == "exp")
    {
        long long amt = 0; iss >> amt;
        if (amt <= 0 || amt > 10000000) return "ERR amount must be 1..10000000";
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE) return "ERR no active mercenary";
        GrantExp(*st, amt, "admin");
        PersistOwner(*st, true);
        return "OK " + RowSummary(st->row);
    }
    if (cmd == "taunt")
    {
        // task-155 isolated-QA helper: force one Taunt cast through the very same
        // TryCastClassSkill path the Lv.20 warrior skill uses, so the test does not
        // depend on the 12 s auto-cast timing.  Loopback + GM token only.
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE || st->npcId < 0) return "ERR no active mercenary entity";
        CHARLIST *owner = OwnerChar(*st);
        CHARLIST *merc = &NPCList[st->npcId];
        if (!owner || merc->bAlive != ALIVE_) return "ERR owner/merc not alive";
        if (st->row.mercClass != MERC_CLASS_WARRIOR || st->row.level < 20) return "ERR requires Lv20 warrior";
        DWORD now = timeGetTime();
        int eBefore = st->energy;
        DWORD cdBefore = st->nextSkillTick[0];
        TryCastClassSkill(*st, owner, merc, -1, now);
        bool cast = (st->energy < eBefore) || (st->nextSkillTick[0] != cdBefore);
        Audit("TEST_TAUNT", st->ownerName, std::string("cast=") + (cast ? "1" : "0") +
              " energy_before=" + std::to_string(eBefore) + " energy_after=" + std::to_string(st->energy));
        return std::string(cast ? "OK" : "ERR") + " cast=" + (cast ? "1" : "0") +
               " energy=" + std::to_string(st->energy) +
               " cd_remaining_ms=" + std::to_string(st->nextSkillTick[0] > now ? st->nextSkillTick[0] - now : 0);
    }
    if (cmd == "probe")
    {
        // task-155 isolated-QA helper: read-only snapshot of the mercenary and the
        // nearest ordinary monsters (distance, targetid, target kind, AI pattern),
        // used to prove a real target switch to the mercenary (npcIndex + 10000)
        // and a real HP loss.  Loopback + GM token only.
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE || st->npcId < 0) return "ERR no active mercenary entity";
        CHARLIST *owner = OwnerChar(*st);
        CHARLIST *merc = &NPCList[st->npcId];
        if (!owner || merc->bAlive != ALIVE_) return "ERR owner/merc not alive";
        const int mercWire = merc->GetServerID() + 10000;
        std::string out = "hp=" + std::to_string(merc->Hp) + "/" + std::to_string(merc->HpMax) +
                          " energy=" + std::to_string(st->energy) + " merc_wire=" + std::to_string(mercWire) +
                          " owner_wire=" + std::to_string(owner->GetServerID()) + " mode=" + ModeName(st->row.mode);
        std::vector<std::pair<long long, int> > v;
        const long long r2 = (long long)(12 * TILE_SIZE) * (12 * TILE_SIZE);
        for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
        {
            CHARLIST *m = &NPCList[i];
            if (!IsMonsterForMerc(m)) continue;
            long long dx = (long long)m->X - merc->X, dy = (long long)m->Y - merc->Y;
            long long d2 = dx * dx + dy * dy;
            if (d2 > r2) continue;
            v.push_back(std::make_pair(d2, i));
        }
        std::sort(v.begin(), v.end());
        if (v.size() > 8) v.resize(8);
        for (size_t k = 0; k < v.size(); ++k)
        {
            CHARLIST *m = &NPCList[v[k].second];
            const int t = m->targetid;
            const char *tk = (t == mercWire) ? "merc" : ((t == (int)owner->GetServerID()) ? "owner" : (t == -1 ? "none" : "other"));
            out += " | m=" + std::to_string(m->GetServerID()) + " dist=" + std::to_string((int)(sqrt((double)v[k].first) / TILE_SIZE)) +
                   " tgt=" + tk + " targetid=" + std::to_string(t) + " pat=" + std::to_string((int)m->patterntype);
        }
        return out;
    }
    if (cmd == "aggro")
    {
        // Isolated-QA helper: find an ordinary monster for which NPC_IsWhoNearPC
        // actually selects this mercenary (proves the new target path), then let
        // that monster attack the mercenary via the normal BattleManager path.
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE || st->npcId < 0) return "ERR no active mercenary entity";
        CHARLIST *owner = OwnerChar(*st);
        CHARLIST *merc = &NPCList[st->npcId];
        if (!owner || merc->bAlive != ALIVE_) return "ERR owner/merc not alive";
        int best = -1, selReturn = -1;
        long long bestD = (long long)(12 * TILE_SIZE) * (12 * TILE_SIZE);
        for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
        {
            CHARLIST *m = &NPCList[i];
            if (!IsMonsterForMerc(m)) continue;
            long long dx = m->X - owner->X, dy = m->Y - owner->Y;
            long long d2 = dx * dx + dy * dy;
            if (d2 > bestD) continue;
            int ret = NPC_IsWhoNearPC(m, 20);
            if (ret == merc->GetServerID() + 10000)
            {
                best = i; selReturn = ret; break;
            }
        }
        if (best < 0) return "ERR no nearby monster selects merc (need an ordinary monster within ~12 tiles, merc closer than owner; move closer to a Cow/Rat)";
        int hpBefore = merc->Hp;
        int monsterId = NPCList[best].GetServerID();
        NPCList[best].targetid = merc->GetServerID() + 10000;
        // task-162: a one-shot SendNpcAttack is not enough for old client-AI newbie
        // monsters (Rat/Slime/Cow/Sheep) and may do 0 damage vs a high-DEF mercenary.
        // Also install the same 8 s lock so the server-side driver chases + attacks.
        {
            MercTauntLock lock;
            lock.mercNpcId = merc->GetServerID();
            lock.ownerCn = st->ownerCn;
            lock.untilMs = timeGetTime() + kTauntLockMs;
            g_tauntLocks[best] = lock;
            g_tauntNextAttackTick[best] = timeGetTime() + 600; // let the immediate hit land first
        }
        g_pBattleManager->SendNpcAttack(monsterId);
        Audit("TEST_AGGRO", st->ownerName, "monster=" + std::to_string(monsterId) + " npc_nearest=" + std::to_string(selReturn) +
              " lock_ms=" + std::to_string(kTauntLockMs) + " old_ai=" + std::to_string(NPCList[best].ChairNum == 0 ? 1 : 0) +
              " hp_before=" + std::to_string(hpBefore) + " hp_after=" + std::to_string(merc->Hp));
        return "OK monster=" + std::to_string(monsterId) + " npc_nearest=" + std::to_string(selReturn) +
               " attack_sent=1 lock_ms=" + std::to_string(kTauntLockMs) + " driver=on merc_hp_before=" + std::to_string(hpBefore) + " merc_hp_after=" + std::to_string(merc->Hp);
    }
    if (cmd == "save")
    {
        bool ok = DbSaveRow(st->ownerName, st->row);
        return ok ? "OK saved" : "ERR save failed";
    }
    return "ERR unknown MERC command";
}

// ---------------------------------------------------------------------------
// task-113 (M1): Lv.20 class skills with real effects, cooldown and energy cost.
// Offensive skills reuse SendNpcAttack (full battle pipeline: damage packets,
// kill credit to owner, independent mercenary exp).  Heal uses
// SendCharacterCondition(+hp), which the legacy client already renders as an HP
// gain (floating number + HP bar).  Lv.40-100 remain unlock/UI only (M2).
// ---------------------------------------------------------------------------
void TryCastClassSkill(OwnerState &st, CHARLIST *owner, CHARLIST *merc, int targetIdx, DWORD now)
{
    if (!owner || !merc || st.row.level < 20) return;
    const int cls = st.row.mercClass;
    if (cls == MERC_CLASS_PRIEST) return; // handled by TryCastHeal
    if (now < st.nextSkillTick[0]) return;

    if (cls == MERC_CLASS_WARRIOR)
    {
        // task-155: Taunt = AoE threat snap around the mercenary, not an
        // "already-engaged only" marker.  It picks the nearest ordinary
        // monsters within 6 tiles (up to 8) that are not already fighting a
        // different player / another player's mercenary, and writes a hidden
        // 8 s taunt lock that CAIManager::FindTarget honours, so the monster AI
        // really turns and attacks the mercenary instead of resetting next tick.
        // It can be cast even when the mercenary has no current combat target
        // (see the proactive call in MercenaryTick below).
        if (st.energy < 25) return;
        const int mercServerId = merc->GetServerID() + 10000;
        const int ownerServerId = (int)owner->GetServerID();
        const long long tr = (long long)(TILE_SIZE * kTauntRadiusTiles) * (TILE_SIZE * kTauntRadiusTiles);
        // prune expired locks so the table stays small
        for (std::map<int, MercTauntLock>::iterator li = g_tauntLocks.begin(); li != g_tauntLocks.end(); )
        {
            if (now >= li->second.untilMs) li = g_tauntLocks.erase(li);
            else ++li;
        }
        std::vector<std::pair<long long, int> > cands; // (distance^2 to merc, npc index)
        for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
        {
            CHARLIST *m = &NPCList[i];
            if (!IsMonsterForMerc(m)) continue;
            // task-162: do NOT filter on patterntype.  SCHOLIUM2 newbie monsters are
            // old client-driven AI (ChairNum==0, pattern 290 Rat/Slime, 250 Cow/Sheep...)
            // and never matched the old 601-610 check -> V8 Taunt cast=0 on the real
            // newbie monsters.  IsMonsterForMerc already excludes townsfolk/pets/mercs/
            // bosses-as-human etc.; scripted/event AIs stay safe because the lock is
            // only honoured by FindTarget (server AI) or the ChairNum==0 driver below.
            // Never steal aggro from another player: skip monsters already
            // targeting another player, another player's mercenary, or being
            // targeted by another player.
            const int mt = m->targetid;
            if (mt >= 0 && mt < 10000 && mt != ownerServerId) continue;
            if (mt >= 10000 && mt != mercServerId)
            {
                const int oi = mt - 10000;
                if (oi >= 0 && oi < MAX_NPC_LIST && MercenaryIsEntity(&NPCList[oi])) continue;
            }
            if (OtherPlayerHuntingMonster(owner, m)) continue;
            const long long mx = (long long)m->X - merc->X;
            const long long my = (long long)m->Y - merc->Y;
            const long long md2 = mx * mx + my * my;
            if (md2 > tr) continue;
            cands.push_back(std::make_pair(md2, i));
        }
        if (cands.empty()) return;
        std::sort(cands.begin(), cands.end());
        if ((int)cands.size() > kTauntMaxTargets) cands.resize(kTauntMaxTargets);
        int count = 0;
        int oldAiCount = 0;
        std::string ids;
        for (size_t c = 0; c < cands.size(); ++c)
        {
            const int i = cands[c].second;
            CHARLIST *m = &NPCList[i];
            MercTauntLock lock;
            lock.mercNpcId = merc->GetServerID();
            lock.ownerCn = st.ownerCn;
            lock.untilMs = now + kTauntLockMs;
            g_tauntLocks[i] = lock;
            g_tauntNextAttackTick[i] = now; // old-AI driver may attack as soon as in reach
            m->targetid = mercServerId;
            // Stop the old path.  For legacy server-AI monsters (ChairNum!=0) wake the
            // AI now: reset delay and go to ACCESS so the next AI tick does TargetMove
            // (out of range) or CheckAndDoAttack (in range) via SendNpcAttack.
            // For old client-AI monsters (ChairNum==0) leave patterntype untouched
            // (it is the client AI id 250/290) and let MercenaryTauntDriveTick chase
            // and SendNpcAttack server-side for the lock duration.
            m->MoveLength = m->MovePathCount = 0;
            if (m->ChairNum != 0)
            {
                m->EventPoint = 0;
                if (m->patterntype >= NPC_PATTERN_BOSS_WANDER) m->patterntype = NPC_PATTERN_BOSS_ACCESS;
                else m->patterntype = NPC_PATTERN_ACCESS;
                m->aitimedelay = global_time;
                m->aidelayhowmuch = 0;
            }
            else
            {
                ++oldAiCount;
            }
            if (!ids.empty()) ids += ",";
            ids += std::to_string(m->GetServerID());
            ++count;
        }
        if (count <= 0) return;
        st.energy -= 25;
        st.nextSkillTick[0] = now + 12000;
        st.nextAttackTick = now + 800;
        Audit("SKILL", st.ownerName, "skill=Taunt cost=25 cd=12s targets=" + std::to_string(count) +
              " radius=" + std::to_string(kTauntRadiusTiles) + " max=" + std::to_string(kTauntMaxTargets) +
              " lock_ms=" + std::to_string(kTauntLockMs) + " old_ai=" + std::to_string(oldAiCount) + " ids=" + ids);
        Log("skill cast owner=%s skill=Taunt targets=%d old_ai=%d energy=%d lock_ms=%lu ids=%s",
            st.ownerName.c_str(), count, oldAiCount, st.energy, kTauntLockMs, ids.c_str());
        SendNotice(st.ownerCn, "[战士·挑衅] 嘲讽 " + std::to_string(count) + " 个怪物 (精力-25, CD 12s)");
        return;
    }

    // Mage MagicMissile / Rogue RangedShot: an extra real attack at range.
    if (targetIdx < 0 || targetIdx >= MAX_NPC_LIST) return;
    CHARLIST *target = &NPCList[targetIdx];
    if (!IsMonsterForMerc(target)) return;
    const long long dx = (long long)target->X - merc->X;
    const long long dy = (long long)target->Y - merc->Y;
    const long long d2 = dx * dx + dy * dy;
    const int cost = (cls == MERC_CLASS_MAGE) ? 20 : 15;
    const int cdMs = (cls == MERC_CLASS_MAGE) ? 3000 : 2500;
    const char *skillName = (cls == MERC_CLASS_MAGE) ? "MagicMissile" : "RangedShot";
    if (st.energy < cost) return;
    if (d2 > (long long)(TILE_SIZE * 9) * (TILE_SIZE * 9)) return;
    g_pBattleManager->SendNpcAttack(merc->GetServerID());
    st.energy -= cost;
    st.nextSkillTick[0] = now + cdMs;
    st.nextAttackTick = now + 800;
    Audit("SKILL", st.ownerName, std::string("skill=") + skillName + " cost=" + std::to_string(cost) +
          " cd=" + (cdMs == 3000 ? "3s" : "2.5s") + " target=" + target->Name);
    Log("skill cast owner=%s skill=%s target=%s energy=%d", st.ownerName.c_str(), skillName, target->Name, st.energy);
    if (st.skillNoticeTick == 0 || now - st.skillNoticeTick >= 20000)
    {
        st.skillNoticeTick = now;
        SendNotice(st.ownerCn, cls == MERC_CLASS_MAGE
            ? std::string("[法师·魔法飞弹] 命中 ") + target->Name + " (精力-20, CD 3s)"
            : std::string("[盗贼·远程射击] 命中 ") + target->Name + " (精力-15, CD 2.5s)");
    }
}

void TryCastHeal(OwnerState &st, CHARLIST *owner, CHARLIST *merc, DWORD now)
{
    if (!owner || !merc || st.row.mercClass != MERC_CLASS_PRIEST || st.row.level < 20) return;
    if (now < st.nextSkillTick[0] || st.energy < 25) return;
    CHARLIST *best = NULL;
    int bestPct = 70; // only heal when the lowest of owner/merc is below 70% HP
    for (int i = 0; i < 2; ++i)
    {
        CHARLIST *t = (i == 0) ? owner : merc;
        if (!t || t->bAlive != ALIVE_ || t->Hp <= 0 || t->HpMax <= 0) continue;
        const int pct = t->Hp * 100 / t->HpMax;
        if (pct < bestPct) { bestPct = pct; best = t; }
    }
    if (!best) return;
    const int heal = 25 + st.row.level * 3;
    const int before = best->Hp;
    int after = before + heal;
    if (after > best->HpMax) after = best->HpMax;
    const int actual = after - before;
    if (actual <= 0) return;
    best->Hp = after;
    SendCharacterCondition(best, actual);
    if (best == merc) { st.row.hp = after; st.dirty = true; }
    st.energy -= 25;
    st.nextSkillTick[0] = now + 6000;
    st.nextAttackTick = now + 800;
    Audit("SKILL", st.ownerName, "skill=Heal cost=25 cd=6s target=" + std::string(best == owner ? "owner" : "merc") +
          " heal=" + std::to_string(actual) + " hp=" + std::to_string(after) + "/" + std::to_string(best->HpMax));
    Log("skill cast owner=%s skill=Heal target=%s heal=%d hp=%d/%d", st.ownerName.c_str(), best == owner ? "owner" : "merc", actual, after, best->HpMax);
    SendNotice(st.ownerCn, "[祭司·治疗术] 恢复 " + std::to_string(actual) + " HP (精力-25, CD 6s)");
}

// task-136: follow controller for FOLLOW and attack-with-no-target.
//  - far  (dist^2 > FollowTeleportTiles^2) => instant relocate to a free slot 1-3
//    tiles around the owner (never the owner's tile; side/back preferred);
//  - near (inside FollowGapTiles and not moving) => rest, no per-tick jitter;
//  - otherwise walk/run to a free side/back slot via PlanMercMoveTo(), whose
//    MoveP is calibrated to the player's own 711/426 ms run/walk cadence;
//  - while chasing a moving owner, re-path only when the current path has <=2
//    steps left (mirrors the original monster chase cadence) so the merc keeps
//    up instead of arriving on the owner's old tile.
// The player-proximity yield is handled by the caller for every mode.
void FollowTick(OwnerState &st, CHARLIST *owner, CHARLIST *merc, DWORD now)
{
    (void)now;
    if (!owner || !merc) return;
    const long long dx = (long long)owner->MoveSx - merc->MoveSx;
    const long long dy = (long long)owner->MoveSy - merc->MoveSy;
    const long long d2 = dx * dx + dy * dy;
    const long long tele = (long long)g_cfg.followTeleportTiles;
    if (d2 > tele * tele)
    {
        int gx = -1, gy = -1;
        if (PickMercSlot(owner, merc, 1, 3, false, gx, gy))
        {
            TeleportMercTo(st, owner, merc, gx, gy, "far");
            return;
        }
        if (PickMercSlot(owner, merc, 4, 6, false, gx, gy))
        {
            TeleportMercTo(st, owner, merc, gx, gy, "far_wide");
            return;
        }
        return;
    }

    const long long gap = (long long)g_cfg.followGapTiles * g_cfg.followGapTiles;
    const bool moving = (merc->MoveLength > merc->MovePathCount);
    const int remaining = (int)merc->MoveLength - (int)merc->MovePathCount;
    if (d2 <= gap)
    {
        // Resting state: inside the follow gap.  An approach already in flight
        // is allowed to finish - it ends on a free side/back slot, never on the
        // owner - and once idle the merc stays put (no back-and-forth jitter).
        return;
    }

    int gx = -1, gy = -1;
    const int maxR = (g_cfg.followStopTiles < 3) ? g_cfg.followStopTiles : 3;
    if (!PickMercSlot(owner, merc, 1, maxR, false, gx, gy)) return;
    if (moving)
    {
        const int ownerMoved = abs(owner->MoveSx - st.followOwnerX) + abs(owner->MoveSy - st.followOwnerY);
        if (remaining <= 2 && (ownerMoved >= 1 || st.followGoalX != gx || st.followGoalY != gy))
            PlanMercMoveTo(st, owner, merc, gx, gy, "chase");
        return;
    }
    if (gx == merc->MoveSx && gy == merc->MoveSy) return;
    PlanMercMoveTo(st, owner, merc, gx, gy, "follow");
}

void MercenaryTick(void)
{
    EnsureInitialized();
    if (!g_cfg.enabled) return;
    EnsureBarNpcs();
    DWORD now = timeGetTime();
    if (g_lastInitTick == 0) g_lastInitTick = now;

    // 1) Add newly online owners / load rows.
    for (int cn = DRAGON_CONNECTIONS_START; cn < DRAGON_MAX_CONNECTIONS_; ++cn)
    {
        CHARLIST *ch = CheckServerId((WORD)cn);
        if (!ch || !ch->Name[0]) continue;
        std::string oname = ch->Name;
        if (g_owners.find(oname) == g_owners.end())
        {
            OwnerState st;
            st.ownerName = oname;
            st.ownerCn = cn;
            st.ownerCharId = (int)ch->total_id;
            st.loaded = true;
        LoadOwnerRows(st);
        g_owners.insert(std::make_pair(oname, st));
            Log("owner online %s row=%s saved=%s", oname.c_str(), st.row.exists ? RowSummary(st.row).c_str() : "none",
                st.saved.empty() ? "(none)" : SavedToken(st, false).c_str());
        }
        else
        {
            g_owners[oname].ownerCn = cn;
            g_owners[oname].ownerCharId = (int)ch->total_id;
        }
    }

    // 2) Offline cleanup + active entities tick.
    std::vector<std::string> offline;
    for (std::map<std::string, OwnerState>::iterator it = g_owners.begin(); it != g_owners.end(); ++it)
    {
        OwnerState &st = it->second;
        CHARLIST *owner = (st.ownerCn >= 0) ? CheckServerId((WORD)st.ownerCn) : NULL;
        if (!owner || !owner->Name[0] || st.ownerName != owner->Name)
        {
            if (st.row.exists && st.dirty) PersistOwner(st);
            DespawnEntity(st);
            offline.push_back(it->first);
            continue;
        }
        st.ownerCharId = (int)owner->total_id;
        // task-113: heal the legacy rows that were saved with owner_char_id=0.
        if (st.row.exists && st.row.ownerCharId != st.ownerCharId)
        {
            st.row.ownerCharId = st.ownerCharId;
            st.dirty = true;
        }

        // task-143 (D-01): keep the dead body lying where it fell until REVIVE or
        // DISMISS instead of deleting it ~0.8s after death.  MercenaryOnMercDeath
        // already zeroed deadcount so NPC_CheckRemove cannot remove it; re-assert
        // that here in case a generic path touched the countdown.  A DEAD_ entity
        // is skipped by all AI/battle/follow code above and by this tick (continue),
        // so it stays inert and unavailable.  Only a truly missing body (relogin /
        // external removal) falls back to the old cleanup, or is forgotten.
        if (st.row.exists && st.row.state == MERC_STATE_DEAD)
        {
            const bool hasSlot = (st.npcId >= 0 && st.npcId < MAX_NPC_LIST);
            CHARLIST *corpse = hasSlot ? &NPCList[st.npcId] : NULL;
            if (corpse && corpse->bAlive == DEAD_ && MercenaryIsEntity(corpse))
            {
                corpse->deadcount = 0;
                corpse->MoveLength = corpse->MovePathCount = 0;
            }
            else if (corpse && corpse->bAlive != REMOVE_ && MercenaryIsEntity(corpse))
            {
                DeleteNpc(st.npcId);
                st.npcId = -1;
            }
            else
            {
                st.npcId = -1;
            }
            continue;
        }
        if (!st.row.exists || st.row.state != MERC_STATE_ACTIVE) continue;

        if (st.npcId < 0 || st.npcId >= MAX_NPC_LIST || NPCList[st.npcId].bAlive == REMOVE_ || !MercenaryIsEntity(&NPCList[st.npcId]))
        {
            if (!SpawnEntity(st)) continue;
        }
        CHARLIST *merc = &NPCList[st.npcId];
        if (merc->bAlive >= DEAD_)
        {
            MercenaryOnMercDeath(merc, NULL);
            continue;
        }
        if (merc->bAlive != ALIVE_) continue;

        // safety: ensure ownership pointers & name/host stay correct
        merc->SetMaster((WORD)st.ownerCn);
        merc->ctrlpc = st.ownerCn;
        strncpy(merc->Name, st.row.name.c_str(), NM_LENGTH - 1);
        merc->Name[NM_LENGTH - 1] = 0;
        strncpy(merc->HostName, st.ownerName.c_str(), NM_LENGTH - 1);
        merc->HostName[NM_LENGTH - 1] = 0;
        merc->generationtype = GT_MERCENARY;
        merc->Race = HUMAN;

        // task-118 (D1): safety net for any other level/stat change: keep the live entity
        // in step with the row-derived cap before syncing HP / casting skills below.
        SyncEntityStats(st);

        // task-113: keep DB hp in step with the live entity (persisted on the throttled
        // dirty save below / offline / death / revive).  Also tick the M1 energy pool.
        if (st.row.hp != merc->Hp)
        {
            st.row.hp = merc->Hp;
            st.dirty = true;
        }
        if (st.lastEnergyTick == 0) st.lastEnergyTick = now;
        if (now > st.lastEnergyTick)
        {
            const DWORD dt = now - st.lastEnergyTick;
            if (dt >= 1000)
            {
                if (st.energy < 100)
                {
                    st.energy += (int)(dt / 1000) * 5;
                    if (st.energy > 100) st.energy = 100;
                }
                st.lastEnergyTick += (dt / 1000) * 1000;
                if (st.lastEnergyTick > now) st.lastEnergyTick = now;
            }
        }

        // task-136: 主人死亡 / 幽灵 / 观察(GM隐身态) => 佣兵停手待命 (requirements §4.3).
        {
            const bool ownerInactive = (owner->bAlive >= DEAD_) || (owner->Hp <= 0) ||
                                       (owner->GetState() == CON_STONE) || GmDevSelfIsGmModeOn(st.ownerCn);
            if (ownerInactive)
            {
                st.lastTarget = -1;
                merc->targetid = -1;
                HaltMercMovement(merc, "owner_inactive");
                continue;
            }
        }

        // task-136: non-overlap invariant for EVERY mode.  If any player stands on
        // the merc tile or is about to step onto it, the merc side-steps (instant
        // short relocate) to a free side/back tile around the owner.
        if (AnyPlayerStepOnMerc(owner, merc))
        {
            int yx = -1, yy = -1;
            bool ok = PickMercSlot(owner, merc, 2, 3, true, yx, yy);
            if (!ok) ok = PickMercSlot(owner, merc, 1, 4, true, yx, yy);
            if (ok && MapTileInBounds(yx, yy))
            {
                TeleportMercTo(st, owner, merc, yx, yy, "yield");
                continue;
            }
        }

        // 停手 (highest explicit override): no target, no movement, no heals/skills;
        // cancel any in-flight path now.
        if (MercenaryModePolicy::StopsAll(st.row.mode))
        {
            merc->targetid = -1;
            st.lastTarget = -1;
            HaltMercMovement(merc, "mode_stop");
            continue;
        }

        // task-168 priority: 停手 > 停留 > 跟随 > 跟随+攻击 (default).
        // Follow (0) assists the owner's target / engaged monsters only; Hold (1)
        // stays put unless it has an engaged target; FollowAttack (3, default) also
        // seeks any whitelisted monster in AggroRangeTiles.  A target, once found,
        // is attacked before following (for every mode reaching here); with no
        // target Step 2 below either follows (Follow/FollowAttack) or holds.  STOP
        // was handled above; neutral monsters are never pulled by follow/hold.
        int targetId = FindCombatTarget(st, owner, merc);
        // task-155: a Lv.20 warrior's Taunt is usable proactively even when the
        // mercenary has no current target yet (e.g. standing next to idle / newly
        // spawned monsters).  It scans monsters within 6 tiles itself.  If it
        // lands, re-evaluate the target immediately so the mercenary also turns
        // on the taunted monsters in this same tick.
        if (targetId < 0 && st.row.mercClass == MERC_CLASS_WARRIOR && st.row.level >= 20)
        {
            TryCastClassSkill(st, owner, merc, -1, now);
            targetId = FindCombatTarget(st, owner, merc);
        }
        if (targetId >= 0)
        {
            st.lastTarget = targetId;
            int idx = targetId - 10000;
            merc->targetid = targetId;
            TryCastClassSkill(st, owner, merc, idx, now);
            long long dx = NPCList[idx].X - merc->X, dy = NPCList[idx].Y - merc->Y;
            int range = MercAttackRangePx(merc);
            if (dx * dx + dy * dy <= (long long)range * range)
            {
                if (now >= st.nextAttackTick)
                {
                    g_pBattleManager->SendNpcAttack(merc->GetServerID());
                    st.nextAttackTick = now + g_cfg.attackIntervalMs;
                }
            }
            else
            {
                MoveToward(merc, NPCList[idx].MoveSx, NPCList[idx].MoveSy);
            }
        }
        else
        {
            st.lastTarget = -1;
            merc->targetid = -1;
            // 无目标回跟随: Follow (0) and the default FollowAttack (3) follow; HOLD stays put.
            if (MercenaryModePolicy::FollowsWhenNoTarget(st.row.mode))
                FollowTick(st, owner, merc, now);
        }
        // Priest heal is independent of having an attack target (low-HP trigger).
        TryCastHeal(st, owner, merc, now);

        if (st.dirty && now - st.lastPersistTick >= 3000)
            PersistOwner(st);
    }
    for (size_t i = 0; i < offline.size(); ++i)
    {
        std::map<std::string, OwnerState>::iterator it = g_owners.find(offline[i]);
        if (it != g_owners.end()) g_owners.erase(it);
    }
    // task-162: drive taunted / mercenary-retaliating old client-AI monsters
    // (ChairNum==0, patterns 250/290 etc.) from the server side.
    MercenaryTauntDriveTick(now);
    if (now - g_lastAutoSaveTick >= 10000)
    {
        g_lastAutoSaveTick = now;
        for (std::map<std::string, OwnerState>::iterator it = g_owners.begin(); it != g_owners.end(); ++it)
            if (it->second.dirty) PersistOwner(it->second);
    }
}

// ---------------------------------------------------------------------------
// task-130: normal-player mercenary protocol (client <-> MapServer, no admin).
//
// Transport: CMD_CHAT_DATA with type CHATTYPE_MERC_PROTOCOL (client -> server).
// Replies use CMD_CHAT_DATA type CHATTYPE_MERC_PROTOCOL_REPLY and are consumed
// by the client's mercenary UI; they are never added to the chat log.
//
// Security model:
//   * The character is ALWAYS the authenticated connection's current player
//     (CheckServerId(cn)); the request has no owner field, so a player cannot
//     hire/heal/revive for someone else.
//   * "force" (GM distance bypass) does not exist on this path; GM force stays
//     on the loopback + token-gated AdminControl channel only.
//   * HIRE/DISMISS/MODE/REVIVE/HEAL/HEALPLAYER reuse the same Compute* routines
//     as the chat and admin paths, so active/archive/transaction/DB rules are
//     identical.  HIRE is fail-closed on bar proximity; hospital actions are
//     fail-closed and, when the client sends the clicked healer (`npc=<slot>`),
//     validate distance to THAT healer (<= InteractRangeTiles tiles, TILE_SIZE=32).
//   * Every request is audited with via=player and owner_char_id.
// ---------------------------------------------------------------------------
namespace {

std::string PlayerOkText(const std::string &raw)
{
    if (raw.compare(0, 6, "hired ") == 0)
        return "雇佣成功：" + raw.substr(6) + " 已在身边待命。默认模式「跟随+攻击」。";
    if (raw.compare(0, 9, "replaced ") == 0)
        return "已自动替换：" + raw.substr(9) + "。旧进度与模式已归档保留，重雇可恢复。";
    if (raw.compare(0, 9, "restored ") == 0)
        return "已恢复此前保存的佣兵：" + raw.substr(9) + "。等级/经验/技能/装备全部保留，模式沿用。";
    if (raw.compare(0, 15, "already active ") == 0)
        return "当前已是该职业佣兵：" + raw.substr(15) + "，进度未改动。";
    if (raw.compare(0, 8, "revived ") == 0)
        return "复活成功：" + raw.substr(8) + "；等级/经验/技能/装备与模式全部保留。";
    if (raw.compare(0, 13, "healed player") == 0)
        return "已治疗玩家：" + raw.substr(13);
    if (raw.compare(0, 7, "healed ") == 0)
        return "治疗完成：" + raw.substr(7);
    if (raw.compare(0, 10, "dismissed ") == 0)
        return "已解雇：" + raw.substr(10) + "（档案保留，同职业重雇可恢复成长）";
    if (raw.compare(0, 5, "mode=") == 0)
    {
        const std::string m = raw.substr(5);
        if (m == "follow") return "已切换为「跟随」模式。";
        if (m == "hold") return "已切换为「停留」模式。";
        if (m == "stop") return "已切换为「停手」模式。";
        if (m == "attack") return "已切换为「跟随+攻击」模式：有怪时主动攻击（仅怪物，不攻击玩家/友方/NPC），无目标时跟随。";
        return "模式已切换：" + m;
    }
    return raw;
}

std::string PlayerErrText(const std::string &raw)
{
    if (raw.find("too far from bar NPC") != std::string::npos)
        return "距离酒吧太远：请走近「独酌」佣兵（酒吧区域）8 格内后再雇佣。";
    if (raw.find("too far from hospital NPC") != std::string::npos)
        return "距离医院太远：请走近医院治疗师（#79）8 格内后再治疗或复活。";
    if (raw.find("hospital NPC not found") != std::string::npos)
        return "未找到医院治疗师（#79），请走近医院治疗师后再治疗或复活。";
    if (raw.find("already hired") != std::string::npos)
        return "该职业已是当前出战佣兵；直接选择其他职业即可自动替换（旧进度保留）。";
    if (raw.find("multi-class migration") != std::string::npos)
        return "数据库尚未执行佣兵多职业归档迁移：当前佣兵未改动，请联系管理员执行 mercenary-schema.sql。";
    if (raw.find("is dead; /merc revive") != std::string::npos || raw.find("is dead; use revive") != std::string::npos)
        return "佣兵已阵亡：请先到医院复活（等级/经验/技能/装备都会保留）。";
    if (raw.find("is not dead") != std::string::npos)
        return "佣兵尚未阵亡，无需复活。";
    if (raw.find("not enough money") != std::string::npos)
        return "金币不足，无法支付复活费用。";
    if (raw.find("no mercenary hired") != std::string::npos)
        return "尚未雇佣佣兵。";
    if (raw.find("no active mercenary") != std::string::npos)
        return "当前没有可操作的存活佣兵。";
    if (raw.find("mercenary system disabled") != std::string::npos)
        return "佣兵系统未开启（请检查 mercenary.ini 的 Enabled）。";
    if (raw.find("owner not online") != std::string::npos || raw.find("owner offline") != std::string::npos ||
        raw.find("state not found") != std::string::npos || raw.find("missing owner name") != std::string::npos)
        return "未找到在线角色，请重新进入世界后再试。";
    if (raw.find("DB save failed") != std::string::npos || raw.find("DB transaction") != std::string::npos ||
        raw.find("DB handle not ready") != std::string::npos)
        return "保存佣兵数据失败，请联系管理员检查数据库。";
    if (raw.empty()) return "操作未完成，请稍后重试。";
    return raw;
}

// Compact DETAIL reply (must fit one chat text packet: TEXT_LENGTH-1 = 254).
//   D none[;sv=...] | D c=..;nm=..;lv=..;xp=..;nd=..;st=..;md=..;hp=..;mx=..;en=..;oc=..;eq=..[;sv=...]
std::string PlayerDetailText(OwnerState &st)
{
    const bool none = (!st.row.exists || st.row.state == MERC_STATE_NONE);
    std::ostringstream os;
    if (none)
    {
        os << "D none";
    }
    else
    {
        os << "D c=" << st.row.mercClass
           << ";nm=" << st.row.name
           << ";lv=" << st.row.level
           << ";xp=" << st.row.exp
           << ";nd=" << ((st.row.level >= g_cfg.maxLevel) ? 0 : NeedExpFor(st.row.level))
           << ";st=" << StateName(st.row.state)
           << ";md=" << ModeName(st.row.mode)
           << ";hp=" << st.row.hp
           << ";mx=" << MaxHpFor(st.row)
           << ";en=" << st.energy
           << ";oc=" << st.row.ownerCharId
           << ";eq=" << EqCsv(st.row)
           // task-170: equipment-derived stats (client displays these verbatim;
           // old clients ignore unknown keys; new clients fall back to the old
           // class+level formula only when these are absent).
           << ";df=" << MercEquipDefenceFor(st.row)
           << ";atk=" << MercEquipAttackFor(st.row)
           << ";wt=" << MercEquipWeight(st.row);
    }
    const std::string sv = SavedToken(st, none);
    if (!sv.empty()) os << ";sv=" << sv;
    std::string out = os.str();
    // Extremely defensive: a chat packet cannot carry more than 254 bytes.
    if (out.size() > TEXT_LENGTH - 1) out.resize(TEXT_LENGTH - 1);
    return out;
}

std::string PlayerStatusText(CHARLIST *ch)
{
    std::ostringstream os;
    os << "P hp=" << ch->Hp << ";mx=" << ch->HpMax << ";mn=" << ch->Money << ";dd=" << ((ch->Hp <= 0) ? 1 : 0);
    return os.str();
}

// Optional "npc=<slot>" argument for hospital actions.  Returns -1 when absent.
// Only the clicked healer's server slot is accepted; the slot is re-validated
// against the live NPC list in HospitalNearOwner().  GM "force" / owner names
// are not parsed at all on this path.
int ParseTargetNpc(const std::string &rest)
{
    int target = -1;
    std::istringstream rs(rest);
    std::string tok;
    while (rs >> tok)
    {
        if (tok.compare(0, 4, "npc=") == 0)
        {
            const int v = atoi(tok.c_str() + 4);
            if (v > 0) target = v;
        }
    }
    return target;
}

} // namespace

void MercenarySendPlayerReply(int cn, const std::string &text)
{
    if (cn < 0) return;
    t_packet p;
    memset(&p, 0, sizeof(p));
    std::string t = text;
    if (t.size() > TEXT_LENGTH - 1) t.resize(TEXT_LENGTH - 1);
    p.h.header.type = CMD_CHAT_DATA;
    p.h.header.size = (WORD)(sizeof(t_server_chat_data) - TEXT_LENGTH + t.size() + 1);
    p.u.server_chat_data.server_id = (short)cn;
    p.u.server_chat_data.type = CHATTYPE_MERC_PROTOCOL_REPLY;
    p.u.server_chat_data.length = (unsigned char)t.size();
    memcpy(p.u.server_chat_data.text, t.c_str(), t.size());
    QueuePacket(connections, cn, &p, 1);
}

bool MercenaryHandlePlayerProtocol(int cn, const char *text, std::string &reply)
{
    EnsureInitialized();
    CHARLIST *ch = CheckServerId((WORD)cn);
    if (!ch || !ch->Name[0]) { reply = "ERR 未进入世界，请重新登录后再试。"; return false; }
    EnsureOwnerState(cn);
    OwnerState *st = FindStateByOwner(ch->Name);
    if (!st) { reply = "ERR 未找到角色状态，请重新登录后再试。"; return false; }
    const std::string line = text ? Trim(text) : std::string();
    std::istringstream iss(line);
    std::string cmd;
    iss >> cmd;
    cmd = Lower(cmd);
    std::string rest;
    std::getline(iss, rest);
    rest = Trim(rest);
    const std::string auditBase = "via=player owner_char_id=" + std::to_string(st->ownerCharId) + " owner=" + st->ownerName;
    std::string msg;

    if (cmd == "detail" || cmd == "status")
    {
        reply = PlayerDetailText(*st);
        return true;
    }
    if (cmd == "player")
    {
        reply = PlayerStatusText(ch);
        return true;
    }
    if (cmd == "hire")
    {
        std::string cs;
        std::istringstream rs(rest);
        rs >> cs;
        const int cls = ParseClass(cs);
        if (cls == 0) { reply = "ERR 请选择要雇佣的职业（战士/法师/祭司/盗贼）。"; return true; }
        // forceNpc is ALWAYS false here: a player request can never bypass the
        // bar distance check (any "force" text is ignored).
        if (ComputeHire(*st, cls, false, msg))
        {
            reply = "OK " + PlayerOkText(msg);
            Audit("PLAYER_HIRE", st->ownerName, auditBase + " class=" + ClassName(cls) + " ok=1");
        }
        else
        {
            reply = "ERR " + PlayerErrText(msg);
            Audit("PLAYER_HIRE_DENY", st->ownerName, auditBase + " class=" + ClassName(cls) + " ok=0 reason=" + msg);
        }
        return true;
    }
    if (cmd == "dismiss")
    {
        if (ComputeDismiss(*st, msg))
        {
            reply = "OK " + PlayerOkText(msg);
            Audit("PLAYER_DISMISS", st->ownerName, auditBase + " ok=1");
        }
        else
        {
            reply = "ERR " + PlayerErrText(msg);
            Audit("PLAYER_DISMISS_DENY", st->ownerName, auditBase + " ok=0 reason=" + msg);
        }
        return true;
    }
    if (cmd == "mode" || cmd == "follow" || cmd == "hold" || cmd == "stop" || cmd == "attack" || cmd == "followattack" || cmd == "follow+attack" || cmd == "follow_attack")
    {
        std::string ms;
        if (cmd == "mode") { std::istringstream rs(rest); rs >> ms; }
        else ms = cmd;
        ms = Lower(ms);
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE)
        {
            reply = "ERR 当前没有可操作的存活佣兵。";
            Audit("PLAYER_MODE_DENY", st->ownerName, auditBase + " ok=0 reason=no_active");
            return true;
        }
        const int m = ParseModeToken(ms);
        if (m < 0) { reply = "ERR 模式只能是 follow/hold/stop/attack（跟随/停留/停手/跟随+攻击；attack 兼容旧命令，也可用 followattack）。"; return true; }
        ApplyModeChange(*st, m, "player");
        const bool saved = DbSaveRow(st->ownerName, st->row);
        Audit("PLAYER_MODE", st->ownerName, auditBase + std::string(" mode=") + ModeName(m) + " saved=" + (saved ? "1" : "0"));
        reply = saved ? ("OK " + PlayerOkText(std::string("mode=") + ModeName(m)))
                      : "ERR 保存佣兵数据失败，请联系管理员检查数据库。";
        return true;
    }
    if (cmd == "revive" || cmd == "heal" || cmd == "healplayer")
    {
        const int targetNpc = ParseTargetNpc(rest);
        bool ok = false;
        if (cmd == "revive") ok = ComputeRevive(*st, false, msg, targetNpc);
        else if (cmd == "heal") ok = ComputeHeal(*st, false, msg, targetNpc);
        else ok = ComputeHealPlayer(*st, false, msg, targetNpc);
        if (ok)
        {
            reply = "OK " + PlayerOkText(msg);
            Audit("PLAYER_" + std::string(cmd == "healplayer" ? "HEALPLAYER" : (cmd == "revive" ? "REVIVE" : "HEAL")),
                  st->ownerName, auditBase + " target_npc=" + std::to_string(targetNpc) + " ok=1");
        }
        else
        {
            reply = "ERR " + PlayerErrText(msg);
            Audit("PLAYER_" + std::string(cmd == "healplayer" ? "HEALPLAYER" : (cmd == "revive" ? "REVIVE" : "HEAL")) + "_DENY",
                  st->ownerName, auditBase + " target_npc=" + std::to_string(targetNpc) + " ok=0 reason=" + msg);
        }
        return true;
    }
    if (cmd == "equip" || cmd == "unequip")
    {
        // task-170: normal-player bag <-> mercenary equipment transfer.  Owner is
        // always the authenticated connection's character; bag position is
        // re-validated on the server (same core as GM admin + /merc chat).
        int p1 = -1, p2 = -1, p3 = -1;
        const bool hasBag = ParseBagCellToken(rest, p1, p2, p3);
        const int slot = ParseKeyIntToken(rest, "slot", -1);
        const int page = ParseKeyIntToken(rest, "page", -1);
        std::string why;
        bool ok;
        if (cmd == "equip")
        {
            if (!hasBag)
            {
                reply = "ERR 用法：EQUIP bag=<页>,<行>,<列> [slot=1..8]";
                Audit("PLAYER_EQUIP_DENY", st->ownerName, auditBase + " ok=0 reason=bad_args");
                return true;
            }
            ok = MercEquipFromBag(cn, *st, p1, p2, p3, slot, "player", msg, why);
        }
        else
        {
            ok = MercEquipUnequip(cn, *st, slot, page, hasBag ? p1 : -1, hasBag ? p2 : -1, hasBag ? p3 : -1, "player", msg, why);
        }
        reply = std::string(ok ? "OK " : "ERR ") + msg;
        SendNotice(cn, msg);
        Audit(ok ? "PLAYER_EQUIP" : "PLAYER_EQUIP_DENY", st->ownerName,
              auditBase + " op=" + cmd + " bag=" + std::to_string(p1) + "," + std::to_string(p2) + "," + std::to_string(p3) +
              " slot=" + std::to_string(slot) + " ok=" + (ok ? "1" : "0") + (ok ? "" : (" reason=" + why)));
        return true;
    }
    reply = "ERR 未知的佣兵操作。";
    Audit("PLAYER_UNKNOWN", st->ownerName, auditBase + " cmd=" + cmd);
    return true;
}
