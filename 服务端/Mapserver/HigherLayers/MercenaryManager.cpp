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

#include <string>
#include <vector>
#include <map>
#include <sstream>
#include <algorithm>
#include <cstdarg>
#include <math.h>
#include <stdio.h>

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

namespace {

const int MERC_CLASS_WARRIOR = 1;
const int MERC_CLASS_MAGE = 2;
const int MERC_CLASS_PRIEST = 3;
const int MERC_CLASS_ROGUE = 4;
const int MERC_STATE_NONE = 0;
const int MERC_STATE_ACTIVE = 1;
const int MERC_STATE_DEAD = 2;
const int MERC_MODE_FOLLOW = 0;
const int MERC_MODE_HOLD = 1;
const int MERC_MODE_STOP = 2;
const int MERC_MAX_LEVEL_HARD = 100;

struct MercConfig
{
    int enabled = 1;
    int autoMigrate = 0;
    std::string dbName;        // optional separate DB on same isolated MySQL (e.g. merc_tmp)
    int expPercent = 25;       // % of owner base exp, independent; never 100x player rate
    int maxLevel = 100;
    int followGapTiles = 4;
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
    int mode = MERC_MODE_FOLLOW;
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
            r.mode = MERC_MODE_FOLLOW;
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
            "mode TINYINT NOT NULL DEFAULT 0,"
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
    Log("enabled=%d auto_migrate=%d db=%s exp_percent=%d max_level=%d bar_npc=%d hospital_npc=%d follow_gap=%d aggro_range=%d",
        g_cfg.enabled, g_cfg.autoMigrate, g_cfg.dbName.empty() ? "(current)" : g_cfg.dbName.c_str(), g_cfg.expPercent, g_cfg.maxLevel,
        g_cfg.barNpcNo, g_cfg.hospitalNpcNo, g_cfg.followGapTiles, g_cfg.aggroRangeTiles);
    for (size_t i = 0; i < g_barMaps.size(); ++i)
        Log("bar placement map=%s seats=%d,%d %d,%d %d,%d %d,%d", g_barMaps[i].map.c_str(),
            g_barMaps[i].x[0], g_barMaps[i].y[0], g_barMaps[i].x[1], g_barMaps[i].y[1],
            g_barMaps[i].x[2], g_barMaps[i].y[2], g_barMaps[i].x[3], g_barMaps[i].y[3]);
}

int MaxHpFor(const MercRow &row)
{
    int base = 120 + row.level * 30 + ((row.mercClass >= 1 && row.mercClass <= 4) ? kClassHpBonus[row.mercClass] : 0);
    if (base < 1) base = 1;
    return base;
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
    p.u.server_chat_data.type = CHATTYPE_NORMAL;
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
    switch (m) { case MERC_MODE_HOLD: return "hold"; case MERC_MODE_STOP: return "stop"; default: return "follow"; }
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

    int tileX = owner->MoveSx + 1;
    int tileY = owner->MoveSy;
    if (tileX < 0) tileX = owner->MoveSx;
    // Try a few adjacent tiles without changing map collision state permanently.
    NPC_AdjustPosition(1, &tileX, &tileY);
    if (tileX < 0 || tileY < 0) { tileX = owner->MoveSx; tileY = owner->MoveSy; }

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

    BroadcastMercName(slot);
    Log("spawned owner=%s cn=%d npc=%d name=%s class=%s lv=%d hp=%d", st.ownerName.c_str(), st.ownerCn, slot,
        st.row.name.c_str(), ClassName(st.row.mercClass).c_str(), st.row.level, n->Hp);
    Audit("SPAWN", st.ownerName, "npc=" + std::to_string(slot) + " name=" + st.row.name + " lv=" + std::to_string(st.row.level));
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

int FindCombatTarget(OwnerState &st, CHARLIST *owner, CHARLIST *merc)
{
    const int aggroPx = g_cfg.aggroRangeTiles * TILE_SIZE;
    const long long aggro2 = (long long)aggroPx * aggroPx;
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
        if (!engaged && st.row.mode != MERC_MODE_FOLLOW) continue;
        if (!engaged && st.lastTarget == i + 10000) engaged = true;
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
        archived.mode = MERC_MODE_FOLLOW;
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
    }
    target.exists = true;
    target.mercClass = cls;
    if (target.name.empty()) target.name = MercName(cls);
    target.ownerCharId = st.ownerCharId;
    target.state = MERC_STATE_ACTIVE;
    target.mode = MERC_MODE_FOLLOW;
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
                         " exp=" + std::to_string(target.exp) + " eq=" + EqCsv(target) + " restored=" + (restored ? "1" : "0") +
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
    archived.mode = MERC_MODE_FOLLOW;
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
    st.row.mode = MERC_MODE_FOLLOW;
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
    return base + st->row.level * 2 + (rand() % 4);
}

int MercenaryGetDefenceValue(const void *character)
{
    if (!MercenaryIsEntity(character)) return 0;
    const CHARLIST *n = (const CHARLIST *)character;
    OwnerState *st = FindStateByNpc(n->GetServerID());
    if (!st) return 2;
    int cls = st->row.mercClass;
    return 2 + st->row.level + ((cls >= 1 && cls <= 4) ? kClassDefBonus[cls] : 0);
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
    st->row.mode = MERC_MODE_FOLLOW;
    DbSaveRow(st->ownerName, st->row);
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
        SendNotice(cn, "commands: /merc hire <warrior|mage|priest|rogue> | status | dismiss | revive | heal | healplayer | follow | hold | stop");
        SendNotice(cn, "雇佣其他职业会自动替换当前佣兵并完整保留旧进度；重雇旧职业恢复其 Lv/exp/技能/装备（每角色同时仅 1 名出战）。");
        SendNotice(cn, "医院治疗/复活需站在医院治疗师（#79）8 格内；酒吧雇佣需站在「独酌」佣兵 8 格内。");
        SendNotice(cn, "UI: /merc ui (GM only); exp=25% owner base (no 100x)");
        SendNotice(cn, "M1: Lv.20 class skills auto-cast with cooldown+energy; Lv.40+ unlock only; equipment view-only; steal is M2");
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
    if (cmd == "follow" || cmd == "hold" || cmd == "stop")
    {
        if (!st->row.exists || st->row.state != MERC_STATE_ACTIVE) { SendNotice(cn, "no active mercenary"); return true; }
        int m = (cmd == "hold") ? MERC_MODE_HOLD : (cmd == "stop" ? MERC_MODE_STOP : MERC_MODE_FOLLOW);
        st->row.mode = m;
        st->dirty = true;
        if (m == MERC_MODE_STOP && st->npcId >= 0 && st->npcId < MAX_NPC_LIST) NPCList[st->npcId].targetid = -1;
        DbSaveRow(st->ownerName, st->row);
        Audit("MODE", st->ownerName, std::string("mode=") + ModeName(m));
        SendNotice(cn, std::string("mode=") + ModeName(m));
        return true;
    }
    SendNotice(cn, "unknown /merc command; try /merc help");
    return true;
}

std::string MercenaryAdminCommand(const char *args)
{
    EnsureInitialized();
    std::istringstream iss(Trim(args ? args : ""));
    std::string cmd; iss >> cmd; cmd = Lower(cmd);
    if (cmd.empty() || cmd == "help")
        return "OK commands: MERC HELP | STATUS [owner] | DETAIL <owner> | SAVED <owner> | PLAYER <owner> | HIRE <owner> <class> [force] (auto-replaces, keeps old archive) | DISMISS <owner> | REVIVE <owner> [force] | HEAL <owner> [force] | HEALPLAYER <owner> [force] | MODE <owner> follow|hold|stop | AGGRO <owner> | KILL <owner> | EXP <owner> <amount> | SAVE <owner>";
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
           << " energy=" << st->energy << " owner_char_id=" << st->row.ownerCharId << " eq=";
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
        int m = ms == "hold" ? MERC_MODE_HOLD : (ms == "stop" ? MERC_MODE_STOP : (ms == "follow" ? MERC_MODE_FOLLOW : -1));
        if (m < 0) return "ERR mode must be follow|hold|stop";
        st->row.mode = m; st->dirty = true; DbSaveRow(st->ownerName, st->row);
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
        g_pBattleManager->SendNpcAttack(monsterId);
        Audit("TEST_AGGRO", st->ownerName, "monster=" + std::to_string(monsterId) + " npc_nearest=" + std::to_string(selReturn) +
              " hp_before=" + std::to_string(hpBefore) + " hp_after=" + std::to_string(merc->Hp));
        return "OK monster=" + std::to_string(monsterId) + " npc_nearest=" + std::to_string(selReturn) +
               " attack_sent=1 merc_hp_before=" + std::to_string(hpBefore) + " merc_hp_after=" + std::to_string(merc->Hp);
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
    if (targetIdx < 0 || targetIdx >= MAX_NPC_LIST) return;
    CHARLIST *target = &NPCList[targetIdx];
    if (!IsMonsterForMerc(target)) return;
    const int cls = st.row.mercClass;
    if (cls == MERC_CLASS_PRIEST) return; // handled by TryCastHeal
    if (now < st.nextSkillTick[0]) return;

    const long long dx = (long long)target->X - merc->X;
    const long long dy = (long long)target->Y - merc->Y;
    const long long d2 = dx * dx + dy * dy;

    if (cls == MERC_CLASS_WARRIOR)
    {
        // Taunt: nearby monsters already fighting the owner/merc are forced to target
        // the mercenary (real monster AI then uses the normal TargetMove/attack path).
        if (d2 > (long long)(TILE_SIZE * 6) * (TILE_SIZE * 6)) return;
        if (st.energy < 25) return;
        const int mercServerId = merc->GetServerID() + 10000;
        const long long tr = (long long)(TILE_SIZE * 6) * (TILE_SIZE * 6);
        int count = 0;
        for (int i = NPC_LIST_START; i < MAX_NPC_LIST; ++i)
        {
            CHARLIST *m = &NPCList[i];
            if (!IsMonsterForMerc(m)) continue;
            const bool engaged = (m->targetid == (int)owner->GetServerID()) || (m->targetid == mercServerId) ||
                                 (m->targetid == (int)merc->GetServerID()) || (st.lastTarget == i + 10000) ||
                                 (owner->targetid == i + 10000);
            if (!engaged) continue;
            const long long mx = (long long)m->X - merc->X;
            const long long my = (long long)m->Y - merc->Y;
            if (mx * mx + my * my > tr) continue;
            m->targetid = mercServerId;
            ++count;
        }
        if (count <= 0) return;
        st.energy -= 25;
        st.nextSkillTick[0] = now + 12000;
        st.nextAttackTick = now + 800;
        Audit("SKILL", st.ownerName, "skill=Taunt cost=25 cd=12s targets=" + std::to_string(count));
        Log("skill cast owner=%s skill=Taunt targets=%d energy=%d", st.ownerName.c_str(), count, st.energy);
        SendNotice(st.ownerCn, "[战士·挑衅] 嘲讽 " + std::to_string(count) + " 个怪物 (精力-25, CD 12s)");
        return;
    }

    // Mage MagicMissile / Rogue RangedShot: an extra real attack at range.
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

        // Dead state persistence/cleanup (also catches deaths not routed through hook).
        if (st.row.exists && st.row.state == MERC_STATE_DEAD)
        {
            if (st.npcId >= 0 && st.npcId < MAX_NPC_LIST && NPCList[st.npcId].bAlive != REMOVE_)
            {
                DeleteNpc(st.npcId);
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

        if (st.row.mode == MERC_MODE_STOP)
        {
            merc->targetid = -1;
            continue;
        }

        // Attack: only owner's/merc's attackers or owner's current target; never pull neutral monsters.
        int targetId = FindCombatTarget(st, owner, merc);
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
            if (st.row.mode == MERC_MODE_FOLLOW)
            {
                long long dx = owner->MoveSx - merc->MoveSx, dy = owner->MoveSy - merc->MoveSy;
                long long gap = (long long)g_cfg.followGapTiles * g_cfg.followGapTiles;
                if (dx * dx + dy * dy > gap)
                    MoveToward(merc, owner->MoveSx, owner->MoveSy);
            }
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
        return "雇佣成功：" + raw.substr(6) + " 已在身边待命。";
    if (raw.compare(0, 9, "replaced ") == 0)
        return "已自动替换当前佣兵：" + raw.substr(9) + "。旧佣兵进度已完整归档保留，重雇旧职业会自动恢复。";
    if (raw.compare(0, 9, "restored ") == 0)
        return "已恢复此前保存的佣兵：" + raw.substr(9) + "。等级/经验/技能/装备全部保留。";
    if (raw.compare(0, 15, "already active ") == 0)
        return "当前已是该职业佣兵：" + raw.substr(15) + "，进度未改动。";
    if (raw.compare(0, 8, "revived ") == 0)
        return "复活成功：" + raw.substr(8) + "；等级/经验/技能/装备全部保留。";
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
           << ";eq=" << EqCsv(st.row);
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
    if (cmd == "mode" || cmd == "follow" || cmd == "hold" || cmd == "stop")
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
        const int m = ms == "hold" ? MERC_MODE_HOLD : (ms == "stop" ? MERC_MODE_STOP : (ms == "follow" ? MERC_MODE_FOLLOW : -1));
        if (m < 0) { reply = "ERR 模式只能是 follow/hold/stop。"; return true; }
        st->row.mode = m;
        st->dirty = true;
        if (m == MERC_MODE_STOP && st->npcId >= 0 && st->npcId < MAX_NPC_LIST) NPCList[st->npcId].targetid = -1;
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
    reply = "ERR 未知的佣兵操作。";
    Audit("PLAYER_UNKNOWN", st->ownerName, auditBase + " cmd=" + cmd);
    return true;
}
