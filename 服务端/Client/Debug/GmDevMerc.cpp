// GmDevMerc.cpp -- task-113 (M1) / task-123 / task-125 mercenary bar / panel /
// hospital UI.  Since task-125 the player-facing windows (per-class bar window
// + hospital window) are compiled in EVERY build; only the GM three-in-one
// debug panel (/merc ui) is GM_DEV_BUILD / env-only.
//
// Self-contained overlay drawn over the world frame with the same ordered GDI
// approach as GmDevPanel (fills + text via DRT_GetGDI + GdiFlush).  It does not
// modify the F9 GM overlay, F10 map editor, chat input or HUD; the only entry is
// the client-side chat command "/merc ui" (never sent to the server), Esc or the
// close button.
//
// Data/actions: existing loopback GM AdminControl channel (token in gm-dev.txt):
//   GM\t<token>\tMERC\t<base64("DETAIL <owner>")>
//   GM\t<token>\tMERC\t<base64("HIRE <owner> warrior")> etc.
// Owner bytes are Hero->name unchanged (works for GBK/Chinese role names).
// Server-side NPC distance / one-merc-per-owner / DB checks stay authoritative.
//
// task-130: player-facing windows (MW_CLASS / MW_HOSPITAL) NO LONGER use the
// loopback admin channel.  Their buttons/refreshes travel over the normal
// player protocol (CMD_CHAT_DATA CHATTYPE_MERC_PROTOCOL, see Chat.cpp and
// MercenaryManager.cpp): no gm-dev.txt, no token, no 15400 port.  The owner is
// the connection's current character; distance/active/DB/audit are enforced by
// MapServer.  The GM three-in-one panel (MW_GM, /merc ui in GM builds) keeps
// the admin channel and its force/no-distance debug actions.
#include "stdafx.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include "GmDevMerc.h"
#include "GmDevMercVisual.h"
#include "../../Library/Shared/MercenaryModePolicy.h"
#include "../../Library/Shared/MercenaryEquipPolicy.h"
#include "GmDevClient.h"
#include "GmDevConfig.h"
#ifdef GM_DEV_BUILD
#include "GmDevPanel.h"
#include "GmDevMap.h"
#include "GmDevTeleport.h"
#endif
#include "dragon.h"
#include "map.h"
#include "Char.h"
#include "WideStartUi.h"
#include "RGB565Target.h"

// Chat.cpp (task-130): normal-player mercenary protocol transport.
extern void SendMercProtocol(const char *msg);

namespace {

// ---- layout (logical 1280x720, scaled to the real back buffer like GmDevPanel) ----
const int kPX = 120, kPY = 40, kPW = 1040, kPH = 640;
const int kLeftX = 136, kLeftW = 440;
const int kRightX = 592, kRightW = 552;
const int kCardY0 = 96, kCardH = 122, kCardStep = 130;
const int kSkillLv[5] = {20, 40, 60, 80, 100};

struct ClassUi
{
    const char *cn;
    const char *role;
    const char *ascii;
    const char *skills[5];
    const char *desc[5];
};

const ClassUi kClasses[5] = {
    {"", "", "", {"", "", "", "", ""}, {"", "", "", "", ""}},
    {"战士", "肉盾 / 引怪", "warrior",
     {"挑衅", "盾墙", "战吼", "震荡猛击", "钢铁守护"},
     {"嘲讽附近怪物转火 (CD12s 精力25)", "短时减伤/高格挡 (M2)", "群体嘲讽/增防 (M2)", "范围仇恨/击退 (M2)", "强减伤/替主人承伤 (M2)"}},
    {"法师", "魔法输出 / 辅助", "mage",
     {"魔法飞弹", "冰霜新星", "奥术护盾", "连锁闪电", "陨石术"},
     {"8格内追加法术射击 (CD3s 精力20)", "范围伤害+减速 (M2)", "护盾/减伤 (M2)", "范围连锁输出 (M2)", "大范围爆发 (M2)"}},
    {"祭司", "治疗 / 辅助魔法", "priest",
     {"治疗术", "群体治疗", "神圣护盾", "净化", "圣光裁决"},
     {"治疗主人/佣兵最低血者 (CD6s 精力25)", "范围恢复 (M2)", "吸收/减伤 (M2)", "驱散/增益 (M2)", "神圣攻击 (M2)"}},
    {"盗贼", "远程输出 / 偷取", "rogue",
     {"远程射击", "顺手牵羊", "毒箭", "连射", "暗影猎杀"},
     {"8格内追加远程射击 (CD2.5s 精力15)", "偷取怪物道具 (M2)", "持续伤害/减速 (M2)", "远程爆发 (M2)", "高爆发暗影伤害 (M2)"}},
};

const char *kEmblems[5] = {"", "战", "法", "祭", "盗"};
const char *kBardesc[5] = {
    "",
    "独酌的豪杰，举杯也举盾；冲在最前，替主人挡下刀锋。",
    "杯中映着星火，谈笑间飞弹已至；站在后排倾泻法术。",
    "浅酌祈愿，圣光随行；在战斗中为同伴疗伤。",
    "独酌不改警觉，箭无虚发；远处取敌，来去如风。",
};

const char *kEqNames[8] = {"武器", "副手", "头盔", "铠甲", "项链", "鞋子", "饰品1", "饰品2"};

// task-129: one saved (archived) class record, sent by DETAIL as
// saved=class,level,exp,eqCount,hp;...  Skills are derived from the level.
struct SavedMerc
{
    int cls = 0, lv = 0, exp = 0, eqCount = 0, hp = 0;
};

struct MercDetail
{
    bool have = false;
    int cls = 0, lv = 0, exp = 0, need = 0, hp = 0, maxhp = 0, energy = 100, ownerCharId = 0;
    // task-170: server-authoritative equipment-derived stats from DETAIL
    // ("df"/"atk"/"wt" compact, "def"/"atk"/"wt" admin).  0 => old server that
    // does not send them: fall back to the pre-task-170 class+level formula.
    int def = 0, atk = 0, wt = 0;
    std::string name, state, mode;
    int eq[8] = {0, 0, 0, 0, 0, 0, 0, 0};
    std::map<int, SavedMerc> saved; // task-129: archived class records (excluding the active row)
};

enum
{
    A_NONE = 0, A_HIRE, A_CLOSE, A_FOLLOW, A_HOLD, A_STOP, A_ATTACK, A_DISMISS, A_REFRESH, A_REVIVE,
    A_HEAL_MERC, A_HEAL_PLAYER
};

struct Button
{
    int x, y, w, h, act;
    std::string label;
    bool active = false;
    bool disabled = false;
    bool primary = false;
};

// task-123: window kinds.  MW_GM keeps the old three-in-one GM debug panel
// (entry: /merc ui, all actions use force / no distance); MW_CLASS is the
// per-class bar window opened by clicking a seated bar NPC; MW_HOSPITAL is the
// hospital window opened by clicking the original healer NPC (#79).
enum MercWindow { MW_NONE = 0, MW_GM, MW_CLASS, MW_HOSPITAL };
MercWindow g_win = MW_NONE;
bool g_visible = false;
MercDetail g_d;
// task-152: set once a DETAIL reply (full or compact) has been parsed.  The world
// tick uses it to fetch the owner's merc mode exactly once when no merc window is
// open; an OK/ERR reply seen while no window is open clears it for one re-read.
bool g_detailSeen = false;
int g_selectedClass = 1;
int g_focusClass = 1;
int g_hoverAct = 0;
int g_pressAct = 0;
DWORD g_pressUntil = 0;
std::string g_status;
DWORD g_lastRefresh = 0;
bool g_confirmDismiss = false;
DWORD g_confirmUntil = 0;

struct PlayerStatus
{
    bool have = false;
    int hp = 0, maxhp = 0, money = 0;
    bool dead = false;
};
PlayerStatus g_ps;

// task-130: server NPC slot of the hospital healer the user really clicked
// (client wire id - 10000); 0 when unknown (e.g. DR_MERC_UI test hook).  Sent
// as "npc=<slot>" with player HEAL/HEALPLAYER/REVIVE so MapServer validates the
// distance to THAT healer (multiple #79 NPCs can exist on the map).
int g_hospitalNpcId = 0;

// ---- task-156: persistent left-side mercenary HUD --------------------------
// World overlay at logical (12,124)-(236,250): 2001 bust portrait (80x94) plus
// the HP bar and the class energy bar.  It sits in the free left margin: above
// the native LEVEL badge (~y455), below the top bar (~y20), left of the world
// centre and far from the bottom HUD / chat (y>=630).  It is hidden while a
// mercenary window is open and while the GM overlays (F9 / F10 / teleport) are
// shown, so those are never covered.  Compiled in EVERY build (GM + normal):
// it only uses the normal player DETAIL protocol, never the admin channel.
const int kHudX = 12, kHudY = 124, kHudW = 224, kHudH = 126;
const int kHudPortX = kHudX + 8, kHudPortY = kHudY + 9, kHudPortW = 80, kHudPortH = 94;
const int kHudColX = kHudX + 96, kHudColW = 120;
const DWORD kHudPollMs = 700;
DWORD g_hudLastPoll = 0;
bool g_hudPress = false;    // left button went down on the HUD avatar hitbox
char g_hudOwner[64] = {0};  // character whose DETAIL is currently displayed

// ---- base64 (for AdminControl MERC args; no line breaks) ----
std::string Base64Encode(const std::string &in)
{
    static const char *tbl = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    std::string out;
    size_t i = 0;
    while (i + 2 < in.size())
    {
        unsigned v = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8) | (unsigned char)in[i + 2];
        out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += tbl[v & 63];
        i += 3;
    }
    if (i + 1 == in.size())
    {
        unsigned v = (unsigned char)in[i] << 16;
        out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += "==";
    }
    else if (i + 2 == in.size())
    {
        unsigned v = ((unsigned char)in[i] << 16) | ((unsigned char)in[i + 1] << 8);
        out += tbl[(v >> 18) & 63]; out += tbl[(v >> 12) & 63]; out += tbl[(v >> 6) & 63]; out += '=';
    }
    return out;
}

void SetStatus(const char *fmt, ...)
{
    char buf[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    g_status = buf;
    if (g_status.size() > 230) g_status.resize(230);
    for (size_t i = 0; i < g_status.size(); ++i)
        if (g_status[i] == '\r' || g_status[i] == '\n') g_status[i] = ' ';
}

int ResolvePort()
{
    int port = MapName[0] ? GmDevFindPortForMap(MapName) : 0;
    if (port > 0) return port;
    const GmDevConfig &cfg = GmDevGetConfig();
    for (size_t i = 0; i < cfg.adminPorts.size(); ++i)
    {
        GmPortProbe p;
        if (GmDevProbePort(cfg.adminPorts[i], false, p) && p.pingOk) return cfg.adminPorts[i];
    }
    return 0;
}

bool MercRequest(const std::string &args, std::string &payload, std::string &err)
{
    if (!Hero || !Hero->name[0]) { err = "未进入世界"; return false; }
    const int port = ResolvePort();
    if (port <= 0) { err = "GM 通道未连接（请确认 gm-dev 配置与管理口）"; return false; }
    std::string reply;
    if (!GmDevAdminOp(port, "MERC\t" + Base64Encode(args), reply, err))
    {
        if (err.empty()) err = "GM_SEND_FAILED";
        return false;
    }
    if (reply.compare(0, 3, "OK\t") == 0) { payload = reply.substr(3); return true; }
    if (reply.compare(0, 4, "ERR\t") == 0) { payload = reply.substr(4); err = payload; return false; }
    err = reply;
    return false;
}

void ParseDetail(const std::string &payload)
{
    g_detailSeen = true;
    g_d = MercDetail();
    if (payload == "none" || payload.empty()) return;
    size_t pos = 0;
    while (pos < payload.size())
    {
        size_t sp = payload.find(' ', pos);
        std::string tok = (sp == std::string::npos) ? payload.substr(pos) : payload.substr(pos, sp - pos);
        pos = (sp == std::string::npos) ? payload.size() : sp + 1;
        size_t eq = tok.find('=');
        if (eq == std::string::npos) continue;
        std::string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        if (k == "class") g_d.cls = atoi(v.c_str());
        else if (k == "name") g_d.name = v;
        else if (k == "lv") g_d.lv = atoi(v.c_str());
        else if (k == "exp") g_d.exp = atoi(v.c_str());
        else if (k == "need") g_d.need = atoi(v.c_str());
        else if (k == "hp") g_d.hp = atoi(v.c_str());
        else if (k == "maxhp") g_d.maxhp = atoi(v.c_str());
        else if (k == "def") g_d.def = atoi(v.c_str());
        else if (k == "atk") g_d.atk = atoi(v.c_str());
        else if (k == "wt") g_d.wt = atoi(v.c_str());
        else if (k == "energy") g_d.energy = atoi(v.c_str());
        else if (k == "owner_char_id") g_d.ownerCharId = atoi(v.c_str());
        else if (k == "state") g_d.state = v;
        else if (k == "mode") g_d.mode = v;
        else if (k == "eq") sscanf(v.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d",
                                   &g_d.eq[0], &g_d.eq[1], &g_d.eq[2], &g_d.eq[3],
                                   &g_d.eq[4], &g_d.eq[5], &g_d.eq[6], &g_d.eq[7]);
        else if (k == "saved")
        {
            // task-129: "class,level,exp,equipCount,hp;..." (archived classes).
            size_t p = 0;
            while (p < v.size())
            {
                size_t semi = v.find(';', p);
                std::string item = v.substr(p, (semi == std::string::npos) ? std::string::npos : semi - p);
                p = (semi == std::string::npos) ? v.size() : semi + 1;
                SavedMerc sm;
                if (sscanf(item.c_str(), "%d,%d,%d,%d,%d", &sm.cls, &sm.lv, &sm.exp, &sm.eqCount, &sm.hp) == 5
                    && sm.cls >= 1 && sm.cls <= 4)
                    g_d.saved[sm.cls] = sm;
            }
        }
    }
    g_d.have = !g_d.name.empty() || g_d.cls > 0;
}

const SavedMerc *SavedOf(int cls)
{
    std::map<int, SavedMerc>::const_iterator it = g_d.saved.find(cls);
    return (it == g_d.saved.end()) ? NULL : &it->second;
}

int SkillCountForLv(int lv)
{
    const int unlock[5] = {20, 40, 60, 80, 100};
    int n = 0;
    for (int i = 0; i < 5; ++i) if (lv >= unlock[i]) ++n;
    return n;
}

// task-156: DEF shown in the merc window.  Same formula as the server hook
// MercenaryGetDefenceValue() (MercenaryManager.cpp): 2 + level + class bonus
// (warrior +4, priest +1, mage/rogue +0).  Purely derived from class+level
// already present in DETAIL, so no protocol change is needed for the menu.
int MercDefFor(int cls, int lv)
{
    static const int kDefBonus[5] = {0, 4, 0, 1, 0};
    if (cls < 1 || cls > 4) cls = 1;
    if (lv < 1) lv = 1;
    return 2 + lv + kDefBonus[cls];
}

// "Lv.20 · 经验 350 · 技能 1/5 · 装备 1/8" -- saved growth summary.
std::string SavedDetailText(const SavedMerc &s)
{
    char buf[220];
    snprintf(buf, sizeof(buf), "Lv.%d · 经验 %d · 技能 %d/5 · 装备 %d/8", s.lv, s.exp, SkillCountForLv(s.lv), s.eqCount);
    return buf;
}

std::string SavedAllSummary()
{
    std::string out;
    for (std::map<int, SavedMerc>::const_iterator it = g_d.saved.begin(); it != g_d.saved.end(); ++it)
    {
        const SavedMerc &s = it->second;
        if (s.cls < 1 || s.cls > 4) continue;
        char buf[80];
        snprintf(buf, sizeof(buf), "%s%s Lv.%d", out.empty() ? "" : " · ", kClasses[s.cls].cn, s.lv);
        out += buf;
    }
    return out;
}

std::string LocalizeMercErr(const std::string &raw);
std::string LocalizeMercOk(const std::string &raw);

void Refresh(bool reportError)
{
    if (!Hero || !Hero->name[0]) return;
    // task-130: player-facing windows use the normal player protocol; only the
    // GM debug panel (/merc ui, GM builds) uses the loopback admin channel.
    if (g_win != MW_GM)
    {
        SendMercProtocol("DETAIL");
        return;
    }
    std::string payload, err;
    if (!MercRequest(std::string("DETAIL ") + Hero->name, payload, err))
    {
        g_d = MercDetail();
        if (reportError) SetStatus("刷新失败：%s", LocalizeMercErr(err).c_str());
        return;
    }
    ParseDetail(payload);
}

void RefreshPlayer(bool reportError)
{
    if (!Hero || !Hero->name[0]) { g_ps = PlayerStatus(); return; }
    if (g_win != MW_GM)
    {
        SendMercProtocol("PLAYER");
        return;
    }
    std::string payload, err;
    if (!MercRequest(std::string("PLAYER ") + Hero->name, payload, err))
    {
        g_ps = PlayerStatus();
        if (reportError) SetStatus("读取角色状态失败：%s", LocalizeMercErr(err).c_str());
        return;
    }
    PlayerStatus p;
    size_t pos = 0;
    while (pos < payload.size())
    {
        size_t sp = payload.find(' ', pos);
        std::string tok = (sp == std::string::npos) ? payload.substr(pos) : payload.substr(pos, sp - pos);
        pos = (sp == std::string::npos) ? payload.size() : sp + 1;
        size_t eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        if (k == "hp") p.hp = atoi(v.c_str());
        else if (k == "maxhp") p.maxhp = atoi(v.c_str());
        else if (k == "money") p.money = atoi(v.c_str());
        else if (k == "dead") p.dead = (atoi(v.c_str()) != 0);
    }
    p.have = true;
    g_ps = p;
}

// ---- task-130: player-protocol replies ----------------------------------
// Compact DETAIL: D none[;sv=...] | D c=..;nm=..;lv=..;xp=..;nd=..;st=..;md=..
//   ;hp=..;mx=..;en=..;oc=..;eq=a,b,c,d,e,f,g,h[;sv=class,lv,exp,eqc,hp;...]
void ParseDetailCompact(const std::string &payload)
{
    g_detailSeen = true;
    g_d = MercDetail();
    if (payload == "none") return;
    size_t pos = 0;
    while (pos < payload.size())
    {
        size_t semi = payload.find(';', pos);
        std::string tok = (semi == std::string::npos) ? payload.substr(pos) : payload.substr(pos, semi - pos);
        pos = (semi == std::string::npos) ? payload.size() : semi + 1;
        size_t eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        if (k == "c") g_d.cls = atoi(v.c_str());
        else if (k == "nm") g_d.name = v;
        else if (k == "lv") g_d.lv = atoi(v.c_str());
        else if (k == "xp") g_d.exp = atoi(v.c_str());
        else if (k == "nd") g_d.need = atoi(v.c_str());
        else if (k == "st") g_d.state = v;
        else if (k == "md") g_d.mode = v;
        else if (k == "hp") g_d.hp = atoi(v.c_str());
        else if (k == "mx") g_d.maxhp = atoi(v.c_str());
        else if (k == "df") g_d.def = atoi(v.c_str());
        else if (k == "atk") g_d.atk = atoi(v.c_str());
        else if (k == "wt") g_d.wt = atoi(v.c_str());
        else if (k == "en") g_d.energy = atoi(v.c_str());
        else if (k == "oc") g_d.ownerCharId = atoi(v.c_str());
        else if (k == "eq") sscanf(v.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d",
                                   &g_d.eq[0], &g_d.eq[1], &g_d.eq[2], &g_d.eq[3],
                                   &g_d.eq[4], &g_d.eq[5], &g_d.eq[6], &g_d.eq[7]);
        else if (k == "sv")
        {
            size_t p = 0;
            while (p < v.size())
            {
                size_t semi2 = v.find(';', p);
                std::string item = v.substr(p, (semi2 == std::string::npos) ? std::string::npos : semi2 - p);
                p = (semi2 == std::string::npos) ? v.size() : semi2 + 1;
                SavedMerc sm;
                if (sscanf(item.c_str(), "%d,%d,%d,%d,%d", &sm.cls, &sm.lv, &sm.exp, &sm.eqCount, &sm.hp) == 5
                    && sm.cls >= 1 && sm.cls <= 4)
                    g_d.saved[sm.cls] = sm;
            }
        }
    }
    g_d.have = !g_d.name.empty() || g_d.cls > 0;
}

// Compact PLAYER: P hp=..;mx=..;mn=..;dd=0|1
void ParsePlayerCompact(const std::string &payload)
{
    PlayerStatus p;
    size_t pos = 0;
    while (pos < payload.size())
    {
        size_t semi = payload.find(';', pos);
        std::string tok = (semi == std::string::npos) ? payload.substr(pos) : payload.substr(pos, semi - pos);
        pos = (semi == std::string::npos) ? payload.size() : semi + 1;
        size_t eq = tok.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = tok.substr(0, eq), v = tok.substr(eq + 1);
        if (k == "hp") p.hp = atoi(v.c_str());
        else if (k == "mx") p.maxhp = atoi(v.c_str());
        else if (k == "mn") p.money = atoi(v.c_str());
        else if (k == "dd") p.dead = (atoi(v.c_str()) != 0);
    }
    p.have = true;
    g_ps = p;
}

// task-123: the admin-channel replies are ASCII English; player-facing windows
// show friendly Chinese instead.  Unknown replies are kept so GM debugging is
// never hidden.
std::string LocalizeMercErr(const std::string &raw)
{
    if (raw.find("too far from bar NPC") != std::string::npos)
        return "距离酒吧太远：请走近「独酌」佣兵（酒吧区域）后再雇佣。";
    if (raw.find("too far from hospital NPC") != std::string::npos)
        return "距离医院太远：请走近医院治疗师（#79）后再治疗或复活。";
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
    if (raw.find("DB save failed") != std::string::npos)
        return "保存佣兵数据失败，请联系管理员检查数据库。";
    if (raw.find("GM 通道") != std::string::npos || raw.find("GM_SEND_FAILED") != std::string::npos)
        return "无法连接服务端管理通道（测试环境需开启 GM 管理口）。";
    if (raw.empty()) return "操作未完成，请稍后重试。";
    return raw;
}

std::string LocalizeMercOk(const std::string &raw)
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
    if (raw.compare(0, 7, "healed ") == 0)
        return "治疗完成：" + raw.substr(7);
    if (raw.compare(0, 13, "healed player") == 0)
        return "已治疗玩家：" + raw.substr(13);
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

void MercRun(const char *cmd, const char *rest)
{
    if (!Hero || !Hero->name[0]) return;
    // task-130: player windows -> normal player protocol (no owner name, no
    // force, no admin port/token).  The reply arrives asynchronously through
    // GmDevMercHandleServerReply(); it shows the server's Chinese message and
    // then refreshes DETAIL/PLAYER.
    if (g_win != MW_GM)
    {
        std::string args = cmd;
        if (rest && rest[0])
        {
            std::string r = rest;
            if (r == "ui") r.clear();
            if (!r.empty()) { args += " "; args += r; }
        }
        const std::string c(cmd);
        if (c == "REVIVE" || c == "HEAL" || c == "HEALPLAYER")
        {
            if (g_hospitalNpcId > 0) args += " npc=" + std::to_string(g_hospitalNpcId);
        }
        SetStatus("正在处理，请稍候…");
        SendMercProtocol(args.c_str());
        g_confirmDismiss = false;
        return;
    }
    std::string args = std::string(cmd) + " " + Hero->name;
    if (rest && rest[0]) { args += " "; args += rest; }
    std::string payload, err;
    const bool ok = MercRequest(args, payload, err);
    Refresh(false);
    RefreshPlayer(false);
    if (ok) SetStatus("%s", LocalizeMercOk(payload).c_str());
    else SetStatus("%s", LocalizeMercErr(err).c_str());
    g_confirmDismiss = false;
}

const char *StateCn(const std::string &s)
{
    if (s == "active") return "存活/已召唤";
    if (s == "dead") return "已阵亡（需医院复活）";
    return "未雇佣";
}

const char *ModeCn(const std::string &m)
{
    if (m == "hold") return "停留";
    if (m == "stop") return "停手";
    if (m == "attack") return "跟随+攻击"; // task-168: wire id 3 = default 跟随+攻击 (old "attack")
    return "跟随";
}

void BuildButtons(std::vector<Button> &out)
{
    Button b;
    b = Button(); b.x = kPX + kPW - 66; b.y = kPY + 7; b.w = 54; b.h = 24; b.act = A_CLOSE; b.label = "关闭"; b.active = false;
    out.push_back(b);

    b = Button(); b.x = kLeftX; b.y = 620; b.w = 236; b.h = 34; b.act = A_HIRE; b.active = true;
    {
        const int sc = g_selectedClass;
        const SavedMerc *sv = (g_d.have && g_d.cls == sc) ? NULL : SavedOf(sc);
        if (g_d.have && g_d.state == "dead") { b.label = "阵亡中：先复活或解雇"; b.disabled = true; }
        else if (g_d.have && g_d.cls == sc) { b.label = std::string("当前已出战：") + kClasses[sc].cn + "（进度保留）"; b.disabled = true; }
        else if (g_d.have && sv) b.label = std::string("替换恢复：") + kClasses[sc].cn + " Lv." + std::to_string(sv->lv) + "（GM）";
        else if (g_d.have) b.label = std::string("替换雇佣：") + kClasses[sc].cn + "（GM·无距离）";
        else if (sv) b.label = std::string("恢复雇佣：") + kClasses[sc].cn + " Lv." + std::to_string(sv->lv) + "（GM）";
        else b.label = std::string("雇佣所选职业：") + kClasses[sc].cn + "（GM·无距离）";
    }
    out.push_back(b);

    if (g_d.have)
    {
        b = Button(); b.x = kRightX; b.y = 428; b.w = 82; b.h = 32; b.act = A_FOLLOW; b.label = "跟随"; b.active = (g_d.mode == "follow");
        out.push_back(b);
        b = Button(); b.x = kRightX + 88; b.y = 428; b.w = 82; b.h = 32; b.act = A_HOLD; b.label = "停留"; b.active = (g_d.mode == "hold");
        out.push_back(b);
        b = Button(); b.x = kRightX + 176; b.y = 428; b.w = 82; b.h = 32; b.act = A_STOP; b.label = "停手"; b.active = (g_d.mode == "stop");
        out.push_back(b);
        // task-168: default "跟随+攻击" (wire id 3 = old attack; monsters only, never PvP).
        // Wider label button; 解雇/刷新 shift right so the row still fits inside kRightW (552).
        b = Button(); b.x = kRightX + 264; b.y = 428; b.w = 100; b.h = 32; b.act = A_ATTACK; b.label = "跟随+攻击"; b.active = (g_d.mode == "attack");
        out.push_back(b);
        b = Button(); b.x = kRightX + 370; b.y = 428; b.w = 92; b.h = 32; b.act = A_DISMISS; b.active = false;
        b.label = (g_confirmDismiss && timeGetTime() < g_confirmUntil) ? "确认解雇?" : "解雇";
        out.push_back(b);
        b = Button(); b.x = kRightX + 468; b.y = 428; b.w = 82; b.h = 32; b.act = A_REFRESH; b.label = "刷新"; b.active = false;
        out.push_back(b);

        if (g_d.state == "dead")
        {
            b = Button(); b.x = kRightX; b.y = 548; b.w = 220; b.h = 34; b.act = A_REVIVE; b.active = true;
            b.label = "复活佣兵（医院 · 费用 0）";
            out.push_back(b);
        }
        // task-123: GM hospital services always use force (no distance limit).
        if (g_d.state == "active")
        {
            b = Button(); b.x = kRightX; b.y = 590; b.w = 200; b.h = 32; b.act = A_HEAL_MERC;
            b.label = "治疗佣兵（GM·无距离）";
            out.push_back(b);
        }
    }
    b = Button(); b.x = kRightX + 210; b.y = 590; b.w = 200; b.h = 32; b.act = A_HEAL_PLAYER;
    b.label = "治疗玩家（GM·无距离）";
    out.push_back(b);
}

void OnAction(int act)
{
    switch (act)
    {
    case A_CLOSE:
        GmDevMercClose();
        return;
    case A_HIRE:
        if (g_win == MW_GM)
        {
            SetStatus("正在通过 GM 通道雇佣 %s（无距离限制）...", kClasses[g_selectedClass].cn);
            std::string rest = std::string(kClasses[g_selectedClass].ascii) + " force";
            MercRun("HIRE", rest.c_str());
        }
        else
        {
            SetStatus("正在雇佣 %s 佣兵 ...", kClasses[g_focusClass].cn);
            MercRun("HIRE", kClasses[g_focusClass].ascii);
        }
        return;
    // task-118: tag panel-originated mode changes so the server audit can tell
    // them apart from admin-console tests (by=ui vs by=admin).
    case A_FOLLOW: MercRun("MODE", "follow ui"); return;
    case A_HOLD: MercRun("MODE", "hold ui"); return;
    case A_STOP: MercRun("MODE", "stop ui"); return;
    case A_ATTACK: MercRun("MODE", "attack ui"); return;
    case A_REFRESH:
        if (g_win != MW_GM)
        {
            // task-130: async player protocol refresh.
            SetStatus("正在读取佣兵与角色状态…");
            Refresh(false);
            RefreshPlayer(false);
            return;
        }
        Refresh(true);
        RefreshPlayer(true);
        if (!g_status.empty() && g_status.find("刷新失败") == std::string::npos) SetStatus("已刷新佣兵与角色状态。");
        return;
    case A_REVIVE:
        SetStatus("正在请求医院复活 ...");
        MercRun("REVIVE", g_win == MW_GM ? "force" : NULL);
        return;
    case A_HEAL_MERC:
        SetStatus("正在请求治疗佣兵 ...");
        MercRun("HEAL", g_win == MW_GM ? "force" : NULL);
        return;
    case A_HEAL_PLAYER:
        SetStatus("正在请求治疗玩家 ...");
        MercRun("HEALPLAYER", g_win == MW_GM ? "force" : NULL);
        return;
    case A_DISMISS:
    {
        const DWORD now = timeGetTime();
        if (g_confirmDismiss && now < g_confirmUntil)
        {
            g_confirmDismiss = false;
            MercRun("DISMISS", NULL);
        }
        else
        {
            g_confirmDismiss = true;
            g_confirmUntil = now + 5000;
            SetStatus("再点一次「确认解雇?」：解雇保留档案，同职业重雇恢复等级/经验/技能；阵亡也占名额。");
        }
        return;
    }
    default:
        return;
    }
}

// ---- drawing helpers (same ordered-GDI approach as GmDevPanel) ----
HFONT g_fontNormal = NULL;
HFONT g_fontBold = NULL;
HFONT g_fontTitle = NULL;
HFONT g_fontEmblem = NULL;
HFONT g_fontSmall = NULL;
int g_fontHeight = 0;

void EnsureFonts(int viewHeight)
{
    int fh = -(14 * viewHeight / 720);
    if (fh > -11) fh = -11;
    if (g_fontHeight == fh && g_fontNormal && g_fontBold && g_fontTitle && g_fontEmblem && g_fontSmall) return;
    if (g_fontNormal) { DeleteObject(g_fontNormal); g_fontNormal = NULL; }
    if (g_fontBold) { DeleteObject(g_fontBold); g_fontBold = NULL; }
    if (g_fontTitle) { DeleteObject(g_fontTitle); g_fontTitle = NULL; }
    if (g_fontEmblem) { DeleteObject(g_fontEmblem); g_fontEmblem = NULL; }
    if (g_fontSmall) { DeleteObject(g_fontSmall); g_fontSmall = NULL; }
    g_fontHeight = fh;
    g_fontNormal = CreateFontA(fh, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontBold = CreateFontA(fh, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontTitle = CreateFontA(-(24 * viewHeight / 720), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontEmblem = CreateFontA(-(36 * viewHeight / 720), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontSmall = CreateFontA(-(12 * viewHeight / 720), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
}

void FillL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF c)
{
    if (!v.valid()) return;
    int x0 = (int)((long)lx * v.width / 1280);
    int y0 = (int)((long)ly * v.height / 720);
    int x1 = (int)((long)(lx + lw) * v.width / 1280);
    int y1 = (int)((long)(ly + lh) * v.height / 720);
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > v.width) x1 = v.width;
    if (y1 > v.height) y1 = v.height;
    if (x1 <= x0 || y1 <= y0) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    HBRUSH br = CreateSolidBrush(c);
    if (!br) return;
    RECT r; r.left = x0; r.top = y0; r.right = x1; r.bottom = y1;
    FillRect(hdc, &r, br);
    DeleteObject(br);
}

void BoxL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF fill, COLORREF border)
{
    FillL(v, lx, ly, lw, lh, border);
    FillL(v, lx + 1, ly + 1, lw - 2, lh - 2, fill);
}

void TextL(HDC hdc, const drt::RGB565View &v, int lx, int ly, const std::string &text, COLORREF color, bool bold)
{
    if (!hdc || text.empty()) return;
    int x = (int)((long)lx * v.width / 1280);
    int y = (int)((long)ly * v.height / 720);
    HFONT f = bold ? g_fontBold : g_fontNormal;
    HFONT old = f ? (HFONT)SelectObject(hdc, f) : NULL;
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, x, y, text.c_str(), (int)text.size());
    if (old) SelectObject(hdc, old);
}

void BarL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, int pct, COLORREF fill, COLORREF bg)
{
    BoxL(v, lx, ly, lw, lh, bg, RGB(70, 78, 96));
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    const int w = (lw - 4) * pct / 100;
    if (w > 0) FillL(v, lx + 2, ly + 2, w, lh - 4, fill);
}

bool InRect(int lx, int ly, int x, int y, int w, int h)
{
    return lx >= x && lx < x + w && ly >= y && ly < y + h;
}

// ---- task-156: left-side HUD helpers --------------------------------------
bool HudHit(int lx, int ly) { return InRect(lx, ly, kHudX, kHudY, kHudW, kHudH); }
bool HudPortraitHit(int lx, int ly) { return InRect(lx, ly, kHudPortX, kHudPortY, kHudPortW, kHudPortH); }

// The HUD is drawn only in the world, only while a hired mercenary exists, and
// never over a modal mercenary window or a GM overlay (F9 panel, F10 map
// editor, teleport window).  Normal builds have no GM overlays at all.
bool HudVisible()
{
    if (g_visible) return false;
    if (!Hero || !Hero->name[0]) return false;
    if (!g_d.have) return false;
    if (g_d.cls < 1 || g_d.cls > 4) return false;
#ifdef GM_DEV_BUILD
    if (GmDevPanelVisible() || GmDevMapActive() || GmDevTeleportVisible()) return false;
#endif
    return true;
}

// Right-aligned variant of TextFontL (logical 1280x720 coordinates).
void TextRightL(HDC hdc, const drt::RGB565View &v, int rx, int ly, const std::string &text, COLORREF color, HFONT font)
{
    if (!hdc || text.empty()) return;
    HFONT old = font ? (HFONT)SelectObject(hdc, font) : NULL;
    SIZE sz; sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32A(hdc, text.c_str(), (int)text.size(), &sz);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    const int x = (int)((long)(rx - sz.cx) * v.width / 1280);
    const int y = (int)((long)ly * v.height / 720);
    TextOutA(hdc, x, y, text.c_str(), (int)text.size());
    if (old) SelectObject(hdc, old);
}

// Shorten a UTF-8 string with "..." so it fits maxW *physical* pixels.
std::string FitTextA(HDC hdc, HFONT font, const std::string &text, int maxW)
{
    if (!hdc || text.empty()) return text;
    HFONT old = font ? (HFONT)SelectObject(hdc, font) : NULL;
    SIZE sz; sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32A(hdc, text.c_str(), (int)text.size(), &sz);
    if (sz.cx <= maxW) { if (old) SelectObject(hdc, old); return text; }
    std::string cut = text;
    while (cut.size() > 1)
    {
        size_t p = cut.size() - 1;
        while (p > 0 && ((unsigned char)cut[p] & 0xC0) == 0x80) --p;
        cut.resize(p);
        const std::string probe = cut + "...";
        GetTextExtentPoint32A(hdc, probe.c_str(), (int)probe.size(), &sz);
        if (sz.cx <= maxW) { if (old) SelectObject(hdc, old); return probe; }
    }
    if (old) SelectObject(hdc, old);
    return "...";
}

// Compact gold-rimmed bar for the HUD (HP / class energy).
void HudBarL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, int pct, COLORREF fill, COLORREF bg)
{
    FillL(v, lx - 1, ly - 1, lw + 2, lh + 2, RGB(96, 74, 42));
    FillL(v, lx, ly, lw, lh, bg);
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    const int w = (lw - 2) * pct / 100;
    if (w > 0)
    {
        FillL(v, lx + 1, ly + 1, w, lh - 2, fill);
        // subtle top highlight so the fill reads as a gauge, not a flat block
        const int hr = (GetRValue(fill) + 40 > 255) ? 255 : GetRValue(fill) + 40;
        const int hg = (GetGValue(fill) + 40 > 255) ? 255 : GetGValue(fill) + 40;
        const int hb = (GetBValue(fill) + 40 > 255) ? 255 : GetBValue(fill) + 40;
        FillL(v, lx + 1, ly + 1, w, 1, RGB(hr, hg, hb));
    }
}

// ===========================================================================
// task-123: original-game-style player windows (bar class window + hospital)
// ===========================================================================
const int kCwX = 250, kCwY = 62, kCwW = 780, kCwH = 578;
const int kHwX = 230, kHwY = 62, kHwW = 820, kHwH = 578;
// task-170: player-facing merc window equipment chips (8 in one row at the
// bottom, same order as kEqNames/eq1..eq8; click an occupied chip => UNEQUIP).
const int kEqChipW = 94, kEqChipH = 20;
const int kEqChipX = 36, kEqChipY = 552;

void TextFontL(HDC hdc, const drt::RGB565View &v, int lx, int ly, const std::string &text, COLORREF color, HFONT font)
{
    if (!hdc || text.empty()) return;
    const int x = (int)((long)lx * v.width / 1280);
    const int y = (int)((long)ly * v.height / 720);
    HFONT old = font ? (HFONT)SelectObject(hdc, font) : NULL;
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, x, y, text.c_str(), (int)text.size());
    if (old) SelectObject(hdc, old);
}

void TextCenteredL(HDC hdc, const drt::RGB565View &v, int lx, int ly, int lw, int lh,
                   const std::string &text, COLORREF color, HFONT font)
{
    if (!hdc || text.empty()) return;
    const int x0 = (int)((long)lx * v.width / 1280);
    const int y0 = (int)((long)ly * v.height / 720);
    const int x1 = (int)((long)(lx + lw) * v.width / 1280);
    const int y1 = (int)((long)(ly + lh) * v.height / 720);
    HFONT old = font ? (HFONT)SelectObject(hdc, font) : NULL;
    SIZE sz; sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32A(hdc, text.c_str(), (int)text.size(), &sz);
    SetTextColor(hdc, color);
    SetBkMode(hdc, TRANSPARENT);
    TextOutA(hdc, x0 + (x1 - x0 - sz.cx) / 2, y0 + (y1 - y0 - sz.cy) / 2, text.c_str(), (int)text.size());
    if (old) SelectObject(hdc, old);
}

void CircleL(const drt::RGB565View &v, int lx, int ly, int lw, int lh, COLORREF fill, COLORREF border)
{
    if (!v.valid()) return;
    const int x0 = (int)((long)lx * v.width / 1280);
    const int y0 = (int)((long)ly * v.height / 720);
    const int x1 = (int)((long)(lx + lw) * v.width / 1280);
    const int y1 = (int)((long)(ly + lh) * v.height / 720);
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 2, border);
    if (!br || !pen) { if (br) DeleteObject(br); if (pen) DeleteObject(pen); return; }
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    Ellipse(hdc, x0, y0, x1, y1);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

void DividerL(const drt::RGB565View &v, int lx, int ly, int lw)
{
    FillL(v, lx, ly, lw, 1, RGB(168, 128, 68));
    FillL(v, lx, ly + 1, lw, 1, RGB(62, 42, 24));
}

void DrawMedallionL(HDC hdc, const drt::RGB565View &v, int cx, int cy, int r, const char *glyph)
{
    CircleL(v, cx - r, cy - r, r * 2, r * 2, RGB(30, 20, 16), RGB(214, 174, 98));
    CircleL(v, cx - r + 4, cy - r + 4, r * 2 - 8, r * 2 - 8, RGB(104, 40, 26), RGB(240, 204, 128));
    CircleL(v, cx - r + 9, cy - r + 9, r * 2 - 18, r * 2 - 18, RGB(66, 28, 20), RGB(150, 106, 54));
    TextCenteredL(hdc, v, cx - r, cy - r, r * 2, r * 2, glyph, RGB(255, 222, 146), g_fontEmblem);
}

void OrigFrameL(HDC hdc, const drt::RGB565View &v, int x, int y, int w, int h, const std::string &title, int emblemCls)
{
    FillL(v, x + 6, y + 7, w, h, RGB(6, 5, 4));                    // drop shadow
    FillL(v, x, y, w, h, RGB(146, 110, 58));                      // outer dark gold
    FillL(v, x + 2, y + 2, w - 4, h - 4, RGB(210, 170, 96));      // gold line
    FillL(v, x + 4, y + 4, w - 8, h - 8, RGB(44, 28, 20));        // dark rim
    FillL(v, x + 7, y + 7, w - 14, h - 14, RGB(28, 21, 17));      // body
    // lacquered red-brown title band with a soft 3-step bevel
    FillL(v, x + 7, y + 7, w - 14, 14, RGB(116, 44, 30));
    FillL(v, x + 7, y + 21, w - 14, 16, RGB(92, 34, 24));
    FillL(v, x + 7, y + 37, w - 14, 18, RGB(64, 25, 19));
    FillL(v, x + 7, y + 55, w - 14, 2, RGB(206, 166, 92));
    FillL(v, x + 7, y + 57, w - 14, 1, RGB(52, 34, 22));
    // corner studs (old-UI rivets)
    const COLORREF stud = RGB(224, 186, 110);
    FillL(v, x + 8, y + 8, 5, 5, stud); FillL(v, x + w - 13, y + 8, 5, 5, stud);
    FillL(v, x + 8, y + h - 13, 5, 5, stud); FillL(v, x + w - 13, y + h - 13, 5, 5, stud);
    FillL(v, x + 13, y + 13, 3, 3, RGB(96, 38, 26)); FillL(v, x + w - 16, y + 13, 3, 3, RGB(96, 38, 26));
    FillL(v, x + 13, y + h - 16, 3, 3, RGB(96, 38, 26)); FillL(v, x + w - 16, y + h - 16, 3, 3, RGB(96, 38, 26));
    if (emblemCls >= 1 && emblemCls <= 4)
        DrawMedallionL(hdc, v, x + 38, y + 33, 20, kEmblems[emblemCls]);
    else
    {
        CircleL(v, x + 20, y + 15, 36, 36, RGB(30, 20, 16), RGB(214, 174, 98));
        CircleL(v, x + 24, y + 19, 28, 28, RGB(104, 40, 26), RGB(240, 204, 128));
        TextCenteredL(hdc, v, x + 20, y + 15, 36, 36, "医", RGB(255, 222, 146), g_fontTitle);
    }
    TextFontL(hdc, v, x + 68, y + 14, title, RGB(255, 222, 146), g_fontTitle);
    TextFontL(hdc, v, x + w - 108, y + 20, "Esc 关闭", RGB(214, 190, 150), g_fontSmall);
}

void OrigButtonL(HDC hdc, const drt::RGB565View &v, const Button &b, bool hover, bool pressed)
{
    const COLORREF edge = b.disabled ? RGB(92, 82, 66) : RGB(204, 164, 90);
    COLORREF face = RGB(76, 54, 34);
    if (b.disabled) face = RGB(50, 44, 38);
    else if (pressed) face = RGB(108, 52, 28);
    else if (hover) face = RGB(158, 96, 44);
    else if (b.active) face = RGB(152, 92, 38); // task-136: current-mode highlight
    else if (b.primary) face = RGB(122, 68, 32);
    FillL(v, b.x + 2, b.y + 3, b.w, b.h, RGB(6, 5, 4));
    BoxL(v, b.x, b.y, b.w, b.h, face, edge);
    FillL(v, b.x + 2, b.y + 2, b.w - 4, 1, b.disabled ? RGB(86, 78, 66) : (hover ? RGB(242, 198, 122) : RGB(176, 132, 76)));
    FillL(v, b.x + 2, b.y + b.h - 3, b.w - 4, 1, RGB(26, 17, 11));
    FillL(v, b.x + 4, b.y + 4, 3, 3, b.disabled ? RGB(104, 92, 76) : RGB(224, 186, 110));
    FillL(v, b.x + b.w - 7, b.y + 4, 3, 3, b.disabled ? RGB(104, 92, 76) : RGB(224, 186, 110));
    FillL(v, b.x + 4, b.y + b.h - 7, 3, 3, b.disabled ? RGB(104, 92, 76) : RGB(224, 186, 110));
    FillL(v, b.x + b.w - 7, b.y + b.h - 7, 3, 3, b.disabled ? RGB(104, 92, 76) : RGB(224, 186, 110));
    COLORREF tc = RGB(248, 226, 178);
    if (b.disabled) tc = RGB(146, 136, 120);
    else if (pressed) tc = RGB(255, 240, 204);
    else if (hover) tc = RGB(255, 244, 214);
    else if (b.active) tc = RGB(255, 240, 170);
    TextCenteredL(hdc, v, b.x + 4, b.y + 2, b.w - 8, b.h - 5, b.label, tc, g_fontBold);
    if (b.active && !b.disabled)
        FillL(v, b.x + 3, b.y + b.h - 5, b.w - 6, 2, RGB(255, 214, 120)); // accent bar = selected mode
}

void BuildClassButtons(std::vector<Button> &out)
{
    const int cls = (g_focusClass >= 1 && g_focusClass <= 4) ? g_focusClass : 1;
    const ClassUi &c = kClasses[cls];
    Button b = Button();
    b.x = kCwX + 34; b.y = kCwY + 486; b.w = 330; b.h = 42; b.act = A_HIRE; b.primary = true;
    const bool isCurClass = g_d.have && g_d.cls == cls;
    const SavedMerc *sv = isCurClass ? NULL : SavedOf(cls);
    if (g_d.have && g_d.state == "dead") { b.label = "佣兵阵亡：请先到医院复活"; b.disabled = true; }
    else if (isCurClass && g_d.state == "active") { b.label = std::string("已雇佣 ") + c.cn + " 佣兵（当前出战）"; b.disabled = true; }
    else if (g_d.have && sv) { b.label = std::string("替换当前佣兵 · 恢复 ") + c.cn + " Lv." + std::to_string(sv->lv); }
    else if (g_d.have) { b.label = std::string("替换当前佣兵 · 新雇 ") + c.cn; }
    else if (sv) { b.label = std::string("重新雇佣 ") + c.cn + "（恢复 Lv." + std::to_string(sv->lv) + "）"; }
    else { b.label = std::string("雇佣 ") + c.cn + " 佣兵（免费）"; }
    out.push_back(b);
    b = Button(); b.x = kCwX + kCwW - 166; b.y = kCwY + 486; b.w = 132; b.h = 42; b.act = A_CLOSE; b.label = "关闭";
    out.push_back(b);

    // task-136: mode controls in the player-facing class window, next to the
    // hire/close row.  Only shown while a live mercenary is active; the current
    // mode is highlighted (OrigButtonL active style).
    if (g_d.have && g_d.state == "active")
    {
        const int mx = kCwX + 540, my = kCwY + 414;
        b = Button(); b.x = mx; b.y = my; b.w = 108; b.h = 32; b.act = A_FOLLOW; b.label = "跟随"; b.active = (g_d.mode == "follow");
        out.push_back(b);
        b = Button(); b.x = mx + 114; b.y = my; b.w = 108; b.h = 32; b.act = A_HOLD; b.label = "停留"; b.active = (g_d.mode == "hold");
        out.push_back(b);
        b = Button(); b.x = mx; b.y = my + 36; b.w = 108; b.h = 32; b.act = A_STOP; b.label = "停手"; b.active = (g_d.mode == "stop");
        out.push_back(b);
        // task-168: default mode label 跟随+攻击 (wire id 3 = old attack); 118px fits the 5-glyph label on one line.
        b = Button(); b.x = mx + 114; b.y = my + 36; b.w = 118; b.h = 32; b.act = A_ATTACK; b.label = "跟随+攻击"; b.active = (g_d.mode == "attack");
        out.push_back(b);
    }
}

void BuildHospitalButtons(std::vector<Button> &out)
{
    Button b = Button();
    b.x = kHwX + 32; b.y = kHwY + 486; b.w = 190; b.h = 42; b.act = A_HEAL_PLAYER; b.primary = true;
    if (!g_ps.have) { b.label = "读取角色状态…"; b.disabled = true; }
    else if (g_ps.dead) { b.label = "请先使用原有复活"; b.disabled = true; b.primary = false; }
    else { b.label = "治疗玩家（费用 0）"; }
    out.push_back(b);
    b = Button(); b.x = kHwX + 232; b.y = kHwY + 486; b.w = 210; b.h = 42;
    if (!g_d.have) { b.act = A_NONE; b.label = "尚未雇佣佣兵"; b.disabled = true; }
    else if (g_d.state == "dead") { b.act = A_REVIVE; b.label = "复活佣兵（费用 0）"; b.primary = true; }
    else { b.act = A_HEAL_MERC; b.label = "治疗佣兵（费用 0）"; b.primary = true; }
    out.push_back(b);
    b = Button(); b.x = kHwX + 452; b.y = kHwY + 486; b.w = 120; b.h = 42; b.act = A_REFRESH; b.label = "刷新状态";
    out.push_back(b);
    b = Button(); b.x = kHwX + kHwW - 152; b.y = kHwY + 486; b.w = 120; b.h = 42; b.act = A_CLOSE; b.label = "关闭";
    out.push_back(b);
}

void RenderClass()
{
    const int cls = (g_focusClass >= 1 && g_focusClass <= 4) ? g_focusClass : 1;
    const ClassUi &c = kClasses[cls];
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    GdiFlush();
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SelectClipRgn(hdc, NULL);

    const COLORREF cText = RGB(240, 230, 208);
    const COLORREF cMuted = RGB(184, 168, 140);
    const COLORREF cGold = RGB(255, 220, 140);
    const COLORREF cGreen = RGB(138, 214, 146);
    const COLORREF cRed = RGB(236, 132, 116);
    const int x = kCwX, y = kCwY, w = kCwW;

    OrigFrameL(hdc, view, x, y, w, kCwH, std::string("独酌·") + c.cn + " · 佣兵酒吧", cls);
    // task-128: new original class portrait (idle d0 of gm_merc_<class>_idle.rgba)
    GmDevMercVisual_DrawPortrait(cls, x + w - 186, y + 64, 168, 196, 1);

    // identity block
    DrawMedallionL(hdc, view, x + 76, y + 108, 42, kEmblems[cls]);
    TextFontL(hdc, view, x + 136, y + 72, std::string(c.cn) + "佣兵", cGold, g_fontTitle);
    const SavedMerc *sv = SavedOf(cls);
    {
        char ibuf[260];
        if (g_d.have && g_d.cls == cls)
            snprintf(ibuf, sizeof(ibuf), "职业定位：%s  ·  当前出战 Lv.%d", c.role, g_d.lv);
        else if (sv)
            snprintf(ibuf, sizeof(ibuf), "职业定位：%s  ·  已保存 Lv.%d（重雇恢复）", c.role, sv->lv);
        else
            snprintf(ibuf, sizeof(ibuf), "职业定位：%s  ·  初始 Lv.1", c.role);
        TextFontL(hdc, view, x + 138, y + 106, ibuf, cText, g_fontBold);
    }
    TextFontL(hdc, view, x + 138, y + 128, "独酌酒吧 · 佣兵契约  ·  雇佣费用 0 金币", cMuted, g_fontSmall);
    TextFontL(hdc, view, x + 36, y + 174, kBardesc[cls], cText, g_fontNormal);
    DividerL(view, x + 34, y + 204, w - 68);

    // skills
    TextFontL(hdc, view, x + 36, y + 216, "职业特长", cGold, g_fontBold);
    TextFontL(hdc, view, x + 138, y + 218, "Lv.20 已实装 · Lv.40 / 60 / 80 / 100 为后续开放", cMuted, g_fontSmall);
    for (int i = 0; i < 5; ++i)
    {
        char buf[300];
        snprintf(buf, sizeof(buf), "Lv.%d   %s — %s", kSkillLv[i], c.skills[i], c.desc[i]);
        const bool core = (i == 0);
        TextFontL(hdc, view, x + 40, y + 248 + i * 26, buf, core ? cText : cMuted, core ? g_fontBold : g_fontNormal);
    }
    DividerL(view, x + 34, y + 386, w - 68);

    // current mercenary
    TextFontL(hdc, view, x + 36, y + 394, "当前佣兵", cGold, g_fontBold);
    char buf[400];
    if (!g_d.have)
    {
        TextFontL(hdc, view, x + 40, y + 420, "尚未雇佣佣兵。", cText, g_fontBold);
        if (sv)
        {
            TextFontL(hdc, view, x + 40, y + 444, "该职业已保存进度：" + SavedDetailText(*sv), cGold, g_fontBold);
            TextFontL(hdc, view, x + 40, y + 466, "重雇将恢复此前等级/经验/技能/装备；站在酒吧附近点击下方「重新雇佣」即可。", cMuted, g_fontSmall);
        }
        else
        {
            TextFontL(hdc, view, x + 40, y + 444, "点击下方「雇佣」即可签约；站在酒吧附近才能雇佣成功。", cMuted, g_fontNormal);
            const std::string other = SavedAllSummary();
            if (!other.empty())
                TextFontL(hdc, view, x + 40, y + 466, "已保存其他职业：" + other, cMuted, g_fontSmall);
            else
                TextFontL(hdc, view, x + 40, y + 466, "每名角色同时只能拥有 1 名佣兵；重雇旧职业将恢复其等级/经验/技能/装备。", cMuted, g_fontSmall);
        }
    }
    else
    {
        const ClassUi &dc = kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1];
        snprintf(buf, sizeof(buf), "%s佣兵  %s  ·  Lv.%d  ·  %s", dc.cn, g_d.name.c_str(), g_d.lv, StateCn(g_d.state));
        TextFontL(hdc, view, x + 40, y + 420, buf, cGold, g_fontBold);
        const int hpPct = g_d.maxhp > 0 ? g_d.hp * 100 / g_d.maxhp : 0;
        BarL(view, x + 40, y + 448, 280, 12, hpPct, g_d.state == "dead" ? cRed : cGreen, RGB(44, 34, 26));
        // task-156/170: HP + DEF/ATK in the player-facing window.  Prefer the
        // server DETAIL values (df/atk include equipment); fall back to the old
        // class+level formula only against an older server that omits them.
        {
            const int defShow = g_d.def > 0 ? g_d.def : MercDefFor(g_d.cls, g_d.lv);
            if (g_d.atk > 0)
                snprintf(buf, sizeof(buf), "HP %d / %d  ·  DEF %d  ·  ATK %d  ·  重 %d", g_d.hp, g_d.maxhp, defShow, g_d.atk, g_d.wt);
            else
                snprintf(buf, sizeof(buf), "HP %d / %d  ·  DEF %d", g_d.hp, g_d.maxhp, defShow);
        }
        TextFontL(hdc, view, x + 332, y + 446, buf, cText, g_fontSmall);
        if (g_d.have && g_d.cls == cls && g_d.state == "active")
        {
            TextFontL(hdc, view, x + 40, y + 470, "该职业佣兵已在身边待命，可在「跟随/停留/停手/跟随+攻击」间切换。", cGreen, g_fontSmall);
            const std::string other = SavedAllSummary();
            if (!other.empty())
                TextFontL(hdc, view, x + 40, y + 490, "已保存其他职业：" + other + "（重雇自动恢复）", cMuted, g_fontSmall);
            else
                TextFontL(hdc, view, x + 40, y + 490, "切换其他职业会自动替换当前佣兵；旧佣兵进度完整保留，可随时重雇恢复。", cMuted, g_fontSmall);
        }
        else if (g_d.state == "dead")
        {
            TextFontL(hdc, view, x + 40, y + 470, "佣兵已阵亡：请到医院（#79）复活；复活后即可切换其他职业。", cRed, g_fontSmall);
            TextFontL(hdc, view, x + 40, y + 490, "阵亡期间不能自动替换；也可在 GM 面板解雇（档案保留）后再雇佣。", cMuted, g_fontSmall);
        }
        else
        {
            snprintf(buf, sizeof(buf), "雇佣将自动替换当前佣兵（%s Lv.%d）；其等级/经验/技能/装备/HP 完整保留。",
                     kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1].cn, g_d.lv);
            TextFontL(hdc, view, x + 40, y + 470, buf, cGold, g_fontSmall);
            if (sv)
                TextFontL(hdc, view, x + 40, y + 490, "该职业已保存 " + SavedDetailText(*sv) + "，重雇自动恢复。", cGreen, g_fontSmall);
            else
                TextFontL(hdc, view, x + 40, y + 490, "该职业尚未雇佣：将新建 Lv.1 佣兵；已保存的其他职业档案不受影响。", cMuted, g_fontSmall);
        }
        if (g_d.have && g_d.state == "active")
        {
            // task-136: header for the class-window mode control grid (right of the merc block)
            TextFontL(hdc, view, x + 540, y + 394, "佣兵模式（默认：跟随+攻击）", cGold, g_fontBold);
        }
    }

    // status + buttons
    TextFontL(hdc, view, x + 36, y + 534, g_status.empty() ? "提示：点击「雇佣」签约；离酒吧太远会被婉拒。" : g_status, cGold, g_fontSmall);
    // task-170: 8 clickable equipment slots (eq1..eq8, same order as
    // kEqNames/DETAIL.eq).  Clicking an occupied slot sends "UNEQUIP slot=N";
    // equipping is done from the native inventory with Shift+Right-click
    // (GmDevMercEquipFromBag, called by Menu.cpp DoRButtonCheckOfMenu).
    if (g_d.have)
    {
        int eqCount = 0;
        for (int i = 0; i < 8; ++i) if (g_d.eq[i] > 0) ++eqCount;
        char ebuf[80];
        for (int i = 0; i < 8; ++i)
        {
            const int ex = x + 36 + i * kEqChipW;
            const int ey = y + 552;
            const bool has = g_d.eq[i] > 0;
            const bool canClick = has && g_d.state == "active";
            BoxL(view, ex, ey, kEqChipW - 4, kEqChipH, has ? RGB(56, 46, 34) : RGB(40, 34, 28),
                 canClick ? RGB(198, 160, 92) : RGB(92, 78, 56));
            if (has) snprintf(ebuf, sizeof(ebuf), "%s#%d", kEqNames[i], g_d.eq[i]);
            else snprintf(ebuf, sizeof(ebuf), "%s·空", kEqNames[i]);
            TextFontL(hdc, view, ex + 6, ey + 3, ebuf, has ? (canClick ? cGold : cText) : cMuted, g_fontSmall);
        }
        (void)eqCount;
    }
    std::vector<Button> bs;
    BuildClassButtons(bs);
    const DWORD now = timeGetTime();
    for (size_t i = 0; i < bs.size(); ++i)
        OrigButtonL(hdc, view, bs[i], g_hoverAct == bs[i].act, g_pressAct == bs[i].act && now < g_pressUntil);
}

void RenderHospital()
{
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    GdiFlush();
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SelectClipRgn(hdc, NULL);

    const COLORREF cText = RGB(240, 230, 208);
    const COLORREF cMuted = RGB(184, 168, 140);
    const COLORREF cGold = RGB(255, 220, 140);
    const COLORREF cGreen = RGB(138, 214, 146);
    const COLORREF cRed = RGB(236, 132, 116);
    const COLORREF cPanel = RGB(38, 29, 23);
    const COLORREF cPanelEdge = RGB(112, 82, 44);
    const int x = kHwX, y = kHwY, w = kHwW;

    OrigFrameL(hdc, view, x, y, w, kHwH, "医院 · 治疗与复活", 0);
    TextFontL(hdc, view, x + 32, y + 72, "治疗师照看你的伤势；佣兵阵亡后在这里复生，成长全部保留。", cMuted, g_fontNormal);
    DividerL(view, x + 32, y + 98, w - 64);

    char buf[400];
    const int bx1 = x + 30, bw1 = 372, by = y + 112, bh = 232;
    BoxL(view, bx1, by, bw1, bh, cPanel, cPanelEdge);
    // ---- player block ----
    CircleL(view, bx1 + 18, by + 18, 56, 56, RGB(30, 20, 16), RGB(214, 174, 98));
    CircleL(view, bx1 + 22, by + 22, 48, 48, RGB(72, 48, 34), RGB(160, 120, 64));
    TextCenteredL(hdc, view, bx1 + 18, by + 18, 56, 56, "你", RGB(255, 222, 146), g_fontTitle);
    TextFontL(hdc, view, bx1 + 88, by + 16, "你的状态", cGold, g_fontTitle);
    if (g_ps.have)
    {
        snprintf(buf, sizeof(buf), "%s  ·  HP %d / %d", (Hero && Hero->name[0]) ? Hero->name : "角色", g_ps.hp, g_ps.maxhp);
        TextFontL(hdc, view, bx1 + 90, by + 50, buf, cText, g_fontBold);
        const int pct = g_ps.maxhp > 0 ? g_ps.hp * 100 / g_ps.maxhp : 0;
        BarL(view, bx1 + 26, by + 84, bw1 - 52, 14, pct, g_ps.dead ? cRed : (pct < 50 ? RGB(240, 190, 96) : cGreen), RGB(46, 36, 28));
        snprintf(buf, sizeof(buf), "金币 %d   ·   治疗费用 0", g_ps.money);
        TextFontL(hdc, view, bx1 + 26, by + 106, buf, cMuted, g_fontSmall);
        if (g_ps.dead)
            TextFontL(hdc, view, bx1 + 26, by + 130, "你已阵亡：请使用游戏原有复活流程起身。", cRed, g_fontBold);
        else if (g_ps.hp >= g_ps.maxhp)
            TextFontL(hdc, view, bx1 + 26, by + 130, "你的状态良好，生命值已满。", cGreen, g_fontNormal);
        else
            TextFontL(hdc, view, bx1 + 26, by + 130, "你受了伤：点击下方「治疗玩家」恢复生命。", cText, g_fontNormal);
        TextFontL(hdc, view, bx1 + 26, by + 158, "玩家治疗由治疗师照看；需站在医院治疗师（#79）附近。", cMuted, g_fontSmall);
    }
    else
    {
        TextFontL(hdc, view, bx1 + 90, by + 52, "正在读取角色状态…", cMuted, g_fontNormal);
    }
    TextFontL(hdc, view, bx1 + 26, by + 190, "原游戏复活流程（玩家）保持不变。", cMuted, g_fontSmall);

    // ---- mercenary block ----
    const int bx2 = x + 30 + 372 + 16, bw2 = 372;
    BoxL(view, bx2, by, bw2, bh, cPanel, cPanelEdge);
    TextFontL(hdc, view, bx2 + 22, by + 16, "我的佣兵", cGold, g_fontTitle);
    if (!g_d.have)
    {
        TextFontL(hdc, view, bx2 + 24, by + 62, "尚未雇佣佣兵。", cText, g_fontBold);
        TextFontL(hdc, view, bx2 + 24, by + 90, "到城市酒吧点击「独酌」佣兵，即可签约一名伙伴。", cMuted, g_fontNormal);
        TextFontL(hdc, view, bx2 + 24, by + 116, "（新手村测试位：酒馆旁 4 名独酌佣兵）", cMuted, g_fontSmall);
        TextFontL(hdc, view, bx2 + 24, by + 148, "雇佣后若阵亡：到医院点击治疗师，在此复活。", cMuted, g_fontSmall);
    }
    else
    {
        const ClassUi &mc = kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1];
        DrawMedallionL(hdc, view, bx2 + 52, by + 84, 30, kEmblems[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1]);
        snprintf(buf, sizeof(buf), "%s佣兵  %s", mc.cn, g_d.name.c_str());
        TextFontL(hdc, view, bx2 + 96, by + 62, buf, cGold, g_fontBold);
        snprintf(buf, sizeof(buf), "Lv.%d  ·  %s", g_d.lv, StateCn(g_d.state));
        TextFontL(hdc, view, bx2 + 96, by + 86, buf, g_d.state == "dead" ? cRed : cGreen, g_fontNormal);
        const int hpPct = g_d.maxhp > 0 ? g_d.hp * 100 / g_d.maxhp : 0;
        BarL(view, bx2 + 24, by + 132, bw2 - 48, 14, hpPct, g_d.state == "dead" ? cRed : cGreen, RGB(46, 36, 28));
        snprintf(buf, sizeof(buf), "HP %d / %d", g_d.hp, g_d.maxhp);
        TextFontL(hdc, view, bx2 + 24, by + 152, buf, cText, g_fontBold);
        if (g_d.state == "dead")
        {
            TextFontL(hdc, view, bx2 + 24, by + 178, "已阵亡 · 复活后保留 Lv / 经验 / 技能 / 装备", cRed, g_fontSmall);
            TextFontL(hdc, view, bx2 + 24, by + 198, "点击下方「复活佣兵」即可在治疗师旁复生。", cText, g_fontSmall);
        }
        else
        {
            TextFontL(hdc, view, bx2 + 24, by + 178, "存活 · 治疗会把佣兵 HP 恢复到上限（费用 0）", cMuted, g_fontSmall);
            TextFontL(hdc, view, bx2 + 24, by + 198, "技能：Lv.20 已解锁；阵亡后等级/经验/技能/装备全部保留。", cMuted, g_fontSmall);
        }
    }

    // ---- treatment notes ----
    const int ny = y + 360, nh = 132;
    BoxL(view, x + 30, ny, w - 60, nh, RGB(34, 26, 21), cPanelEdge);
    TextFontL(hdc, view, x + 46, ny + 12, "诊疗说明", cGold, g_fontBold);
    TextFontL(hdc, view, x + 46, ny + 40, "· 治疗：存活佣兵 / 玩家的 HP 恢复至上限，费用 0 金币。", cText, g_fontNormal);
    TextFontL(hdc, view, x + 46, ny + 64, "· 复活：阵亡佣兵在此复活；等级、经验、技能、装备全部保留。", cText, g_fontNormal);
    TextFontL(hdc, view, x + 46, ny + 88, "· 普通玩家需站在医院治疗师（#79）身边；距离过远会被婉拒并给出中文提示。", cMuted, g_fontSmall);
    TextFontL(hdc, view, x + 46, ny + 108, "· GM 三合一面板（/merc ui）里的医院操作不受距离限制。", cMuted, g_fontSmall);

    TextFontL(hdc, view, x + 34, y + 534, g_status.empty() ? "点击下方按钮治疗或复活；Esc 或「关闭」返回游戏。" : g_status, cGold, g_fontSmall);
    std::vector<Button> bs;
    BuildHospitalButtons(bs);
    const DWORD now = timeGetTime();
    for (size_t i = 0; i < bs.size(); ++i)
        OrigButtonL(hdc, view, bs[i], g_hoverAct == bs[i].act, g_pressAct == bs[i].act && now < g_pressUntil);
}

// task-156: persistent left-side mercenary HUD.
// Layout (logical 1280x720): frame (12,124) 224x126; 2001 bust 80x94 at
// (+8,+9); right column x=108 w=120: class+Lv / state badge, name, HP label+
// bar, class energy label+bar; footer "点击头像打开佣兵菜单" + hover tooltip.
void RenderHud()
{
    if (!HudVisible()) return;
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    EnsureFonts(view.height);
    GdiFlush();
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SetROP2(hdc, R2_COPYPEN);
    SelectClipRgn(hdc, NULL);

    const int cls = (g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1;
    const ClassUi &c = kClasses[cls];
    const bool dead = (g_d.state == "dead");
    // class accents: warrior steel+crimson, mage cold cyan-blue, priest ivory+
    // pale gold, rogue black leather+ember.  HP is always green/amber/red.
    static const COLORREF kAccent[5] = {RGB(160, 120, 60), RGB(196, 84, 60), RGB(82, 152, 214), RGB(226, 198, 122), RGB(220, 132, 62)};
    static const COLORREF kEnergy[5] = {RGB(160, 120, 60), RGB(232, 126, 66), RGB(84, 152, 236), RGB(236, 208, 126), RGB(78, 202, 146)};
    static const char *kEnergyName[5] = {"", "斗志", "法力", "圣力", "精力"};

    // gold / lacquer frame in the same family as the original-style windows
    FillL(view, kHudX + 4, kHudY + 5, kHudW, kHudH, RGB(4, 3, 2));                // drop shadow
    FillL(view, kHudX, kHudY, kHudW, kHudH, RGB(146, 110, 58));                   // outer dark gold
    FillL(view, kHudX + 1, kHudY + 1, kHudW - 2, kHudH - 2, RGB(210, 170, 96));   // gold line
    FillL(view, kHudX + 2, kHudY + 2, kHudW - 4, kHudH - 4, RGB(44, 28, 20));     // dark rim
    FillL(view, kHudX + 4, kHudY + 4, kHudW - 8, kHudH - 8, RGB(28, 21, 17));     // body
    FillL(view, kHudX + 4, kHudY + 4, kHudW - 8, 3, RGB(96, 38, 28));             // top lacquer band
    FillL(view, kHudX + 3, kHudY + 24, 2, kHudH - 50, kAccent[cls]);              // class accent strip
    const COLORREF stud = RGB(224, 186, 110);
    FillL(view, kHudX + 5, kHudY + 8, 4, 4, stud); FillL(view, kHudX + kHudW - 9, kHudY + 8, 4, 4, stud);
    FillL(view, kHudX + 5, kHudY + kHudH - 12, 4, 4, stud); FillL(view, kHudX + kHudW - 9, kHudY + kHudH - 12, 4, 4, stud);

    // 2001 key-art BUST portrait (gm_merc_<class>_bust.rgba, same asset as the
    // class window; 4 distinct classes, never the legacy monster sprite).
    const bool hoverPort = HudPortraitHit((int)g_pointMouse.x, (int)g_pointMouse.y);
    if (!GmDevMercVisual_DrawPortrait(cls, kHudPortX, kHudPortY, kHudPortW, kHudPortH, 1))
    {
        // rollback fallback when the bust raw files are absent: framed emblem
        BoxL(view, kHudPortX, kHudPortY, kHudPortW, kHudPortH, RGB(46, 32, 24), RGB(150, 112, 60));
        TextCenteredL(hdc, view, kHudPortX, kHudPortY, kHudPortW, kHudPortH, kEmblems[cls], kAccent[cls], g_fontEmblem);
    }
    // clear avatar hitbox: subtle gold frame normally, bright gold when hovered
    const COLORREF pEdge = hoverPort ? RGB(255, 228, 150) : RGB(112, 84, 44);
    FillL(view, kHudPortX - 2, kHudPortY - 2, kHudPortW + 4, 2, pEdge);
    FillL(view, kHudPortX - 2, kHudPortY + kHudPortH, kHudPortW + 4, 2, pEdge);
    FillL(view, kHudPortX - 2, kHudPortY - 2, 2, kHudPortH + 4, pEdge);
    FillL(view, kHudPortX + kHudPortW, kHudPortY - 2, 2, kHudPortH + 4, pEdge);

    // ---- right column --------------------------------------------------
    char buf[160];
    snprintf(buf, sizeof(buf), "%s Lv.%d", c.cn, g_d.lv > 0 ? g_d.lv : 1);
    TextFontL(hdc, view, kHudColX, kHudY + 9, buf, RGB(255, 220, 140), g_fontBold);
    TextRightL(hdc, view, kHudColX + kHudColW, kHudY + 10, dead ? "阵亡" : "出战",
               dead ? RGB(255, 118, 104) : RGB(152, 224, 158), g_fontSmall);
    const std::string nm = FitTextA(hdc, g_fontSmall, g_d.name, (int)((long)kHudColW * view.width / 1280));
    TextFontL(hdc, view, kHudColX, kHudY + 28, nm, RGB(196, 180, 154), g_fontSmall);

    const int hp = dead ? 0 : (g_d.hp < 0 ? 0 : g_d.hp);
    const int mx = g_d.maxhp > 0 ? g_d.maxhp : 0;
    int hpPct = mx > 0 ? (hp * 100 + mx / 2) / mx : 0;
    if (hpPct > 100) hpPct = 100;
    snprintf(buf, sizeof(buf), "HP %d / %d", hp, mx);
    TextFontL(hdc, view, kHudColX, kHudY + 46, buf, RGB(240, 230, 208), g_fontSmall);
    snprintf(buf, sizeof(buf), "%d%%", hpPct);
    TextRightL(hdc, view, kHudColX + kHudColW, kHudY + 46, buf,
               dead ? RGB(255, 118, 104) : (hpPct <= 30 ? RGB(255, 196, 104) : RGB(176, 226, 178)), g_fontSmall);
    const COLORREF hpFill = dead ? RGB(190, 70, 60) : (hpPct <= 30 ? RGB(232, 168, 72) : RGB(96, 198, 116));
    HudBarL(view, kHudColX, kHudY + 62, kHudColW, 10, dead ? 0 : hpPct, hpFill, RGB(40, 30, 24));

    // energy is the M1 0..100 class pool (server caps at 100, +5/s); label and
    // colour differ per class.  No maxenergy field exists on the server.
    int en = g_d.energy;
    if (en < 0) en = 0;
    if (en > 100) en = 100;
    snprintf(buf, sizeof(buf), "%s %d / 100", kEnergyName[cls], en);
    TextFontL(hdc, view, kHudColX, kHudY + 78, buf, dead ? RGB(170, 150, 136) : RGB(226, 214, 192), g_fontSmall);
    snprintf(buf, sizeof(buf), "%d%%", en);
    TextRightL(hdc, view, kHudColX + kHudColW, kHudY + 78, buf, dead ? RGB(150, 136, 124) : kEnergy[cls], g_fontSmall);
    HudBarL(view, kHudColX, kHudY + 94, kHudColW, 9, en, dead ? RGB(120, 96, 82) : kEnergy[cls], RGB(40, 30, 24));

    // footer + hover tooltip make the clickable avatar hitbox explicit
    FillL(view, kHudX + 10, kHudY + 108, kHudW - 20, 1, RGB(104, 76, 42));
    TextCenteredL(hdc, view, kHudX + 6, kHudY + 110, kHudW - 12, 16,
        hoverPort ? "点击头像 · 打开佣兵菜单" : "点击头像打开佣兵菜单",
        hoverPort ? RGB(255, 232, 170) : RGB(178, 160, 132), g_fontSmall);
    if (hoverPort)
    {
        const int tw = 320, th = 26, tx = kHudX, ty = kHudY + kHudH + 6; // task-168: wider tooltip for 跟随+攻击
        FillL(view, tx + 3, ty + 4, tw, th, RGB(4, 3, 2));
        BoxL(view, tx, ty, tw, th, RGB(36, 28, 22), RGB(214, 174, 98));
        TextFontL(hdc, view, tx + 10, ty + 6, "查看佣兵详情 · 切换：跟随 / 停留 / 停手 / 跟随+攻击", RGB(255, 232, 178), g_fontSmall);
    }
}

void Render()
{
    if (g_win == MW_CLASS) { RenderClass(); return; }
    if (g_win == MW_HOSPITAL) { RenderHospital(); return; }
    if (!g_visible || !Hero || !Hero->name[0]) { RenderHud(); return; }
    drt::RGB565View view;
    if (!DRT_GetView(&view) || !view.valid()) return;
    HDC hdc = DRT_GetGDI();
    if (!hdc) return;
    EnsureFonts(view.height);
    GdiFlush();
    SetBkMode(hdc, TRANSPARENT);
    SetTextAlign(hdc, TA_LEFT | TA_TOP | TA_NOUPDATECP);
    SetROP2(hdc, R2_COPYPEN);
    SelectClipRgn(hdc, NULL);

    const COLORREF cBg = RGB(18, 22, 30);
    const COLORREF cBorder = RGB(190, 160, 90);
    const COLORREF cTitle = RGB(255, 220, 140);
    const COLORREF cText = RGB(232, 232, 232);
    const COLORREF cMuted = RGB(158, 164, 176);
    const COLORREF cGreen = RGB(128, 220, 146);
    const COLORREF cGold = RGB(255, 208, 110);
    const COLORREF cRed = RGB(244, 130, 130);
    const COLORREF cCard = RGB(30, 36, 48);
    const COLORREF cSel = RGB(54, 62, 84);
    const COLORREF cBarBg = RGB(38, 44, 58);

    BoxL(view, kPX, kPY, kPW, kPH, cBg, cBorder);
    FillL(view, kPX + 2, kPY + 2, kPW - 4, 32, RGB(44, 37, 28));
    TextL(hdc, view, kPX + 14, kPY + 9, "佣兵 · 酒吧 / 佣兵面板 / 医院", cTitle, true);
    TextL(hdc, view, kPX + kPW - 290, kPY + 10, "入口：聊天输入 /merc ui   Esc 关闭", cMuted, false);

    // ---------- left: bar (4 class cards + hire) ----------
    TextL(hdc, view, kLeftX, 78, "【佣兵酒吧】选择职业（需站在酒吧 NPC #76 附近）", cGold, true);
    for (int i = 1; i <= 4; ++i)
    {
        const ClassUi &c = kClasses[i];
        const int y = kCardY0 + (i - 1) * kCardStep;
        const bool sel = (i == g_selectedClass);
        BoxL(view, kLeftX, y, kLeftW, kCardH, sel ? cSel : cCard, sel ? cGold : RGB(74, 82, 100));
        TextL(hdc, view, kLeftX + 12, y + 8, std::string("【") + c.cn + "】 " + c.role + (sel ? "   ● 已选择" : ""), sel ? cGold : cText, true);
        char sbuf[256];
        snprintf(sbuf, sizeof(sbuf), "技能：%s / %s / %s / %s / %s", c.skills[0], c.skills[1], c.skills[2], c.skills[3], c.skills[4]);
        TextL(hdc, view, kLeftX + 12, y + 34, sbuf, cText, false);
        snprintf(sbuf, sizeof(sbuf), "定位：%s · 初始 Lv.1 · Lv.20 技能已实装：%s", c.role, c.skills[0]);
        TextL(hdc, view, kLeftX + 12, y + 56, sbuf, cMuted, false);
        if (g_d.have && g_d.cls == i)
            TextL(hdc, view, kLeftX + 12, y + 80, std::string("当前佣兵：") + c.cn + "  Lv." + std::to_string(g_d.lv) +
                   (g_d.state == "dead" ? "（已阵亡）" : "（存活）"), cGreen, false);
        else
        {
            const SavedMerc *sv = SavedOf(i);
            if (sv)
            {
                snprintf(sbuf, sizeof(sbuf), "已保存 Lv.%d · 经验%d · 技能%d/5 · 装备%d/8（重雇恢复）",
                         sv->lv, sv->exp, SkillCountForLv(sv->lv), sv->eqCount);
                TextL(hdc, view, kLeftX + 12, y + 80, sbuf, cGreen, false);
            }
            else
            {
                TextL(hdc, view, kLeftX + 12, y + 80, "点击此卡选择职业（尚无保存进度）", cMuted, false);
            }
        }
        // task-128: new class card portrait (same new art as the in-world NPC)
        GmDevMercVisual_DrawPortrait(i, kLeftX + kLeftW - 64, y + 8, 56, 106, 2);
    }

    // ---------- right: mercenary panel + hospital ----------
    TextL(hdc, view, kRightX, 78, "【佣兵面板】", cGold, true);
    if (!g_d.have)
    {
        TextL(hdc, view, kRightX, 108, "尚未雇佣佣兵。", cText, true);
        TextL(hdc, view, kRightX, 136, "① 在左侧点选职业，再点「雇佣」；需站在酒吧 NPC 附近。", cText, false);
        TextL(hdc, view, kRightX, 160, "② 每角色同时只能有 1 个出战佣兵；雇佣其他职业会自动替换并完整保留旧档案。", cText, false);
        TextL(hdc, view, kRightX, 184, "③ 阵亡后到医院 NPC（#79）附近，在本面板复活。", cText, false);
        const std::string svAll = SavedAllSummary();
        if (!svAll.empty())
        {
            TextL(hdc, view, kRightX, 208, "已保存档案：" + svAll + "（选择对应职业后点「雇佣」即可恢复）", cGreen, false);
            TextL(hdc, view, kRightX, 232, "恢复会带回该职业的 Lv / 经验 / 技能 / 装备；其他已保存职业继续保留。", cMuted, false);
        }
        else
        {
        TextL(hdc, view, kRightX, 208, "聊天命令：/merc hire|status|dismiss|revive|follow|hold|stop|attack", cMuted, false);
            TextL(hdc, view, kRightX, 232, "本面板只读展示；所有操作由服务端校验后生效。", cMuted, false);
        }
    }
    else
    {
        const ClassUi &c = kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1];
        char buf[300];
        snprintf(buf, sizeof(buf), "%s佣兵  %s  Lv.%d   %s  ·  DEF %d  ·  重 %d", c.cn, g_d.name.c_str(), g_d.lv, StateCn(g_d.state),
                 g_d.def > 0 ? g_d.def : MercDefFor(g_d.cls, g_d.lv), g_d.wt);
        TextL(hdc, view, kRightX, 104, buf, cGold, true);

        if (g_d.atk > 0) snprintf(buf, sizeof(buf), "HP %d / %d  ·  ATK %d", g_d.hp, g_d.maxhp, g_d.atk);
        else snprintf(buf, sizeof(buf), "HP %d / %d", g_d.hp, g_d.maxhp);
        TextL(hdc, view, kRightX, 128, buf, cText, false);
        BarL(view, kRightX, 148, 250, 12, g_d.maxhp > 0 ? g_d.hp * 100 / g_d.maxhp : 0,
             g_d.state == "dead" ? cRed : cGreen, cBarBg);

        snprintf(buf, sizeof(buf), "精力 %d / 100（每秒 +5）   模式：%s", g_d.energy, ModeCn(g_d.mode));
        TextL(hdc, view, kRightX + 268, 128, buf, cText, false);

        if (g_d.lv >= 100 || g_d.need <= 0)
            snprintf(buf, sizeof(buf), "经验 %d（已满级）", g_d.exp);
        else
            snprintf(buf, sizeof(buf), "经验 %d / %d", g_d.exp, g_d.need);
        TextL(hdc, view, kRightX, 168, buf, cText, false);
        BarL(view, kRightX, 190, kRightW - 10, 12, g_d.need > 0 ? g_d.exp * 100 / g_d.need : 100, cGold, cBarBg);
        snprintf(buf, sizeof(buf), "定位：%s    （HP 条下方为升级经验条）", c.role);
        TextL(hdc, view, kRightX + 180, 168, buf, cMuted, false);

        TextL(hdc, view, kRightX, 212, "技能（Lv.20/40/60/80/100 解锁；M1 实装 Lv.20，Lv.40+ 仅解锁展示）", cGold, true);
        for (int i = 0; i < 5; ++i)
        {
            const bool unlocked = (g_d.lv >= kSkillLv[i]);
            const int y = 236 + i * 24;
            if (unlocked)
            {
                snprintf(buf, sizeof(buf), "[已解锁] Lv.%d %s — %s", kSkillLv[i], c.skills[i], c.desc[i]);
                TextL(hdc, view, kRightX, y, buf, (i == 0) ? cGreen : cText, false);
            }
            else
            {
                snprintf(buf, sizeof(buf), "[未解锁] Lv.%d %s — %s", kSkillLv[i], c.skills[i], c.desc[i]);
                TextL(hdc, view, kRightX, y, buf, cMuted, false);
            }
        }

        TextL(hdc, view, kRightX, 362, "装备（8 槽；重量仅展示；点击已占用槽可卸下）", cGold, true);
        for (int i = 0; i < 8; ++i)
        {
            const int col = i % 4, row = i / 4;
            const int ex = kRightX + col * 137;
            const int ey = 386 + row * 24;
            if (g_d.eq[i] > 0) snprintf(buf, sizeof(buf), "%s：#%d", kEqNames[i], g_d.eq[i]);
            else snprintf(buf, sizeof(buf), "%s：空槽", kEqNames[i]);
            TextL(hdc, view, ex, ey, buf, g_d.eq[i] > 0 ? cText : cMuted, false);
        }
    }

    // hospital block (always visible so the third entry point is discoverable)
    FillL(view, kRightX, 476, kRightW - 6, 1, RGB(74, 82, 100));
    TextL(hdc, view, kRightX, 484, "【医院 · 佣兵复活】", cGold, true);
    if (g_d.have && g_d.state == "dead")
    {
        TextL(hdc, view, kRightX, 508, "佣兵已阵亡 — 等级 / 经验 / 技能 / 装备全部保留。", cRed, false);
        TextL(hdc, view, kRightX, 530, "请站在医院 NPC（Master of Alchemy #79）附近，再点击下方按钮复活。", cText, false);
    }
    else if (g_d.have)
    {
        TextL(hdc, view, kRightX, 508, "佣兵存活，无需复活。", cText, false);
        TextL(hdc, view, kRightX, 530, "切换职业：左侧选卡→点「替换恢复/替换雇佣」；当前佣兵自动归档保留。", cMuted, false);
        const std::string svAll = SavedAllSummary();
        if (!svAll.empty())
            TextL(hdc, view, kRightX, 552, "已保存其他职业：" + svAll + "（重雇自动恢复等级/经验/技能/装备）", cGreen, false);
        else
            TextL(hdc, view, kRightX, 552, "M1 说明：精力每秒 +5；冷却/消耗/效果见技能行与佣兵系统提示（仅自己可见）。", cMuted, false);
    }
    else
    {
        TextL(hdc, view, kRightX, 508, "尚未雇佣佣兵，无需复活。", cMuted, false);
        TextL(hdc, view, kRightX, 530, "雇佣后若阵亡：到医院 NPC 附近，在本面板点击复活。", cMuted, false);
    }

    // buttons
    std::vector<Button> bs;
    BuildButtons(bs);
    for (size_t i = 0; i < bs.size(); ++i)
    {
        const Button &b = bs[i];
        const bool hot = b.active;
        BoxL(view, b.x, b.y, b.w, b.h, hot ? RGB(86, 70, 36) : RGB(40, 46, 60), hot ? cGold : RGB(102, 110, 128));
        TextL(hdc, view, b.x + 10, b.y + 8, b.label, hot ? cGold : cText, b.active);
    }
    TextL(hdc, view, kLeftX + 252, 620, "提示：先选职业 → 点击雇佣；", cMuted, false);
    TextL(hdc, view, kLeftX + 252, 640, "解雇 / 模式 / 复活在右侧操作。", cMuted, false);

    // bottom status line
    FillL(view, kPX + 10, 656, kPW - 20, 1, RGB(74, 82, 100));
    TextL(hdc, view, kPX + 14, 661, g_status.empty() ? "就绪：聊天输入 /merc ui 打开/刷新；Esc 关闭。" : g_status, cTitle, false);
}

// task-170: hit-tests for equipment slots.
// (a) player-facing merc window: 8 chips in one row at the bottom (RenderClass).
int ClassEquipSlotHit(int lx, int ly)
{
    if (lx < kHwX + kEqChipX || ly < kHwY + kEqChipY || ly >= kHwY + kEqChipY + kEqChipH) return -1;
    const int rel = lx - (kHwX + kEqChipX);
    const int idx = rel / kEqChipW;
    if (idx < 0 || idx > 7) return -1;
    if (rel - idx * kEqChipW >= kEqChipW - 4) return -1; // gap between chips
    return idx;
}
// (b) GM three-in-one panel: 8 text slots, 4 per row at kRightX + col*137.
int GmPanelEquipSlotHit(int lx, int ly)
{
    for (int i = 0; i < 8; ++i)
    {
        const int col = i % 4, row = i / 4;
        const int ex = kRightX + col * 137;
        const int ey = 386 + row * 24;
        if (InRect(lx, ly, ex - 2, ey - 2, 132, 22)) return i;
    }
    return -1;
}

} // namespace

// ---------------------------------------------------------------------------
// public API
// ---------------------------------------------------------------------------

// task-130: player-protocol replies (CHATTYPE_MERC_PROTOCOL_REPLY).  Called
// from RecvChatData before the chat-log dispatch, so these never appear in chat.
void GmDevMercHandleServerReply(const char *text, int length)
{
    if (!text) return;
    int len = length;
    if (len < 0 || len > 254) len = (int)strlen(text);
    if (len > 254) len = 254;
    const std::string p(text, len);
    if (p.compare(0, 2, "D ") == 0)
    {
        // task-156: when the GM admin panel is open it owns g_d (admin DETAIL);
        // ignore any player-protocol DETAIL that was already in flight.
        if (g_visible && g_win == MW_GM) return;
        ParseDetailCompact(p.substr(2));
        if (g_visible && g_win != MW_GM && g_status.find("正在读取") == 0)
            SetStatus(g_win == MW_CLASS ? "提示：点击「雇佣」签约；装备槽（底部）点已占用可卸下；背包装备 Shift+右键给佣兵。"
                                        : "点击下方按钮治疗或复活；Esc 或「关闭」返回游戏。");
        return;
    }
    if (p.compare(0, 2, "P ") == 0)
    {
        if (g_visible && g_win == MW_GM) return;
        ParsePlayerCompact(p.substr(2));
        return;
    }
    if (p.compare(0, 3, "OK ") == 0 || p.compare(0, 4, "ERR ") == 0)
    {
        if (g_visible && g_win != MW_GM)
        {
            SetStatus("%s", p.substr(p.compare(0, 3, "OK ") == 0 ? 3 : 4).c_str());
            Refresh(false);
            RefreshPlayer(false);
        }
        else if (!g_visible)
        {
            // task-152: a hire/dismiss/mode change done without an open window (e.g.
            // via the /merc text protocol) must be followed by one DETAIL re-read so
            // the mercenary base stance uses the new mode.
            g_detailSeen = false;
        }
        return;
    }
}

void GmDevMercOpen()
{
    if (!Hero || !Hero->name[0]) return;
    g_win = MW_GM;
    g_visible = true;
    g_confirmDismiss = false;
    g_pressAct = 0;
    g_hoverAct = 0;
    g_hudPress = false;
    g_hospitalNpcId = 0;
    EnsureFonts(720);
    Refresh(false);
    RefreshPlayer(false);
    if (g_d.have)
        SetStatus("GM 面板：当前 %s Lv.%d；左侧选其他职业点「替换雇佣」会自动替换并保留旧档案，重雇即恢复。",
                  kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1].cn, g_d.lv);
    else
        SetStatus("GM 面板：选择职业后「雇佣」走 force，无距离限制；已有保存进度会直接恢复。");
    g_lastRefresh = timeGetTime();
}

// task-123: opened by a real click on one seated bar NPC.  Shows only that
// class's info + hire action; hire goes through the normal (distance-checked)
// server HIRE path, NOT force.
void GmDevMercOpenClass(int cls)
{
    if (!Hero || !Hero->name[0]) return;
    if (cls < 1 || cls > 4) cls = 1;
    g_focusClass = cls;
    g_win = MW_CLASS;
    g_visible = true;
    g_confirmDismiss = false;
    g_pressAct = 0;
    g_hoverAct = 0;
    g_hudPress = false;
    g_hospitalNpcId = 0;
    g_d = MercDetail();
    g_ps = PlayerStatus();
    EnsureFonts(720);
    // task-130: DETAIL/PLAYER come from the normal player protocol now; the
    // window shows a loading hint until the replies arrive (one round-trip).
    SetStatus("正在读取佣兵与角色状态…");
    Refresh(false);
    RefreshPlayer(false);
    g_lastRefresh = timeGetTime();
}

// task-123: opened by a real click on the original healer NPC (#79).
void GmDevMercOpenHospital()
{
    if (!Hero || !Hero->name[0]) return;
    g_win = MW_HOSPITAL;
    g_visible = true;
    g_confirmDismiss = false;
    g_pressAct = 0;
    g_hoverAct = 0;
    g_d = MercDetail();
    g_ps = PlayerStatus();
    EnsureFonts(720);
    SetStatus("正在读取佣兵与角色状态…");
    Refresh(false);
    RefreshPlayer(false);
    g_lastRefresh = timeGetTime();
}

void GmDevMercClose()
{
    g_visible = false;
    g_win = MW_NONE;
    g_confirmDismiss = false;
    g_pressAct = 0;
    g_hoverAct = 0;
}

bool GmDevMercVisible()
{
    return g_visible;
}

// task-123: called from CheckEventWith_NPC (map.cpp) before the normal NPC
// event is sent.  A bar NPC is recognised by the name the server pushes for
// GT_MERC_BAR ("独酌·战士" .. "独酌·盗贼"); the original healer NPC (#79) is
// tagged by the server with HostName "医院".  Returns true when the click was
// consumed by a mercenary window.
bool GmDevMercDiagEnabled()
{
    static int enabled = -1;
    if (enabled < 0)
    {
        const char *e = getenv("DR_MERC_DIAG");
        enabled = (e && e[0] && e[0] != '0') ? 1 : 0;
    }
    return enabled == 1;
}

void GmDevMercDiag(const char *fmt, ...)
{
    if (!GmDevMercDiagEnabled()) return;
    FILE *fp = fopen("merc-click.log", "a");
    if (!fp) return;
    fprintf(fp, "[%lu] ", (unsigned long)GetTickCount());
    va_list ap;
    va_start(ap, fmt);
    vfprintf(fp, fmt, ap);
    va_end(ap);
    fputc('\n', fp);
    fclose(fp);
}

// task-125: the bar NPC names arrive as CP936/GBK bytes on the wire (verified
// with DR_MERC_DIAG: "独酌·战士" = B6 C0 D7 C3 A1 A4 D5 BD CA BF), while a
// /utf-8 server build or a future protocol change would send UTF-8.  Accept
// both encodings.  The previous fix compared 8 bytes of the 5-byte GBK prefix
// and then only UTF-8, so it never matched and the click hook never fired.
static bool GmDevMercHasBarPrefix(const CHARACTER *ch)
{
    return strncmp(ch->name, "\xB6\xC0\xD7\xC3\xA1\xA4", 5) == 0            // GBK 独酌·
        || strncmp(ch->name, "\xE7\x8B\xAC\xE9\x85\x8C\xC2\xB7", 8) == 0;   // UTF-8 独酌·
}

static bool GmDevMercHasHospitalHost(const CHARACTER *ch)
{
    if (!ch->HostName[0]) return false;
    return strstr(ch->HostName, "\xD2\xBD\xD4\xBA") != NULL                // GBK 医院
        || strstr(ch->HostName, "\xE5\x8C\xBB\xE9\x99\xA2") != NULL;        // UTF-8 医院
}

static int GmDevMercBarClassOf(const CHARACTER *ch)
{
    static const char *kGbk[5] = {"", "\xD5\xBD\xCA\xBF", "\xB7\xA8\xCA\xA6", "\xBC\xC0\xCB\xBE", "\xB5\xC1\xD4\xF4"};
    static const char *kUtf[5] = {"", "\xE6\x88\x98\xE5\xA3\xAB", "\xE6\xB3\x95\xE5\xB8\x88", "\xE7\xA5\xAD\xE5\x8F\xB8", "\xE7\x9B\x97\xE8\xB4\xBC"};
    for (int i = 1; i <= 4; ++i)
        if (strstr(ch->name, kGbk[i]) != NULL || strstr(ch->name, kUtf[i]) != NULL) return i;
    return 0;
}

bool GmDevMercIsBarNpc(const void *npcPtr)
{
    if (!npcPtr) return false;
    const CHARACTER *ch = (const CHARACTER *)npcPtr;
    if (ch->type != SPRITETYPE_NPC && ch->type != SPRITETYPE_MONSTER) return false;
    return GmDevMercHasBarPrefix(ch);
}

bool GmDevMercIsClickableNpc(const void *npcPtr)
{
    if (!npcPtr) return false;
    const CHARACTER *ch = (const CHARACTER *)npcPtr;
    if (GmDevMercIsBarNpc(ch)) return true;
    if (ch->type != SPRITETYPE_NPC && ch->type != SPRITETYPE_MONSTER) return false;
    return GmDevMercHasHospitalHost(ch);
}

bool GmDevMercHandleNpcClick(const void *npcPtr)
{
    if (!Hero || !Hero->name[0] || !npcPtr) return false;
    const CHARACTER *ch = (const CHARACTER *)npcPtr;
    GmDevMercDiag("HANDLE npc=%p type=%d kind=%d spr=%d name='%s' host='%s' hero=(%d,%d) sel=(%d,%d)",
        (const void *)ch, ch->type, (int)ch->nCurrentAction, ch->sprno, ch->name, ch->HostName,
        Hero->x, Hero->y, Hero->x / TILE_SIZE, Hero->y / TILE_SIZE);
    if (GmDevMercIsBarNpc(ch))
    {
        int cls = GmDevMercBarClassOf(ch);
        GmDevMercDiag("HANDLE bar match cls=%d", cls);
        if (cls) { GmDevMercOpenClass(cls); return true; }
    }
    if (GmDevMercHasHospitalHost(ch))
    {
        GmDevMercDiag("HANDLE hospital match");
        // task-130: remember WHICH healer was clicked (server NPC slot = wire
        // id - 10000); the player protocol sends it so MapServer checks the
        // 8-tile range against this healer rather than any #79 in the map.
        g_hospitalNpcId = (ch->id >= 10000 && ch->id < 10000 + 502) ? (ch->id - 10000) : 0;
        GmDevMercDiag("HANDLE hospital target npc=%d (wire id=%d)", g_hospitalNpcId, ch->id);
        GmDevMercOpenHospital();
        // Keep the original #79 NPC event alive: the hospital window is an extra
        // layer, not a replacement for the healer's original in-game function.
        return false;
    }
    return false;
}

bool GmDevMercMouse(UINT message, int lx, int ly)
{
    if (!Hero) return false;
    if (!g_visible)
    {
        // task-156: persistent left HUD.  Only its own rect / avatar hitbox is
        // consumed: clicks, right-clicks and moves anywhere else on the map
        // reach the legacy handlers untouched.  A press that began on the
        // avatar never leaks its release to the world (no walk / attack).
        const bool hud = HudVisible();
        const bool inHud = hud && HudHit(lx, ly);
        const bool inPort = hud && HudPortraitHit(lx, ly);
        switch (message)
        {
        case WM_MOUSEMOVE:
            return inHud;
        case WM_LBUTTONDOWN:
            if (inHud)
            {
                g_hudPress = inPort;
                return true;
            }
            return false;
        case WM_LBUTTONUP:
            if (g_hudPress)
            {
                const bool open = inPort;
                g_hudPress = false;
                if (open && g_d.have && g_d.cls >= 1 && g_d.cls <= 4)
                    GmDevMercOpenClass(g_d.cls); // existing player-facing merc window
                return true;
            }
            return inHud;
        case WM_LBUTTONDBLCLK:
            return inHud;
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_RBUTTONDBLCLK:
            return inHud;
        default:
            return false;
        }
    }
    if (g_win == MW_CLASS || g_win == MW_HOSPITAL)
    {
        std::vector<Button> bs;
        if (g_win == MW_CLASS) BuildClassButtons(bs); else BuildHospitalButtons(bs);
        switch (message)
        {
        case WM_MOUSEMOVE:
        {
            g_hoverAct = 0;
            for (size_t i = 0; i < bs.size(); ++i)
                if (!bs[i].disabled && bs[i].act != A_NONE && InRect(lx, ly, bs[i].x, bs[i].y, bs[i].w, bs[i].h))
                { g_hoverAct = bs[i].act; break; }
            return true;
        }
        case WM_LBUTTONDOWN:
        {
            // task-170: click an occupied equipment chip in the player-facing
            // merc window => UNEQUIP slot=N over the normal player protocol.
            if (g_win == MW_CLASS && g_d.have && g_d.state == "active")
            {
                const int es = ClassEquipSlotHit(lx, ly);
                if (es >= 0 && g_d.eq[es] > 0)
                {
                    char cmd[48];
                    snprintf(cmd, sizeof(cmd), "UNEQUIP slot=%d", es + 1);
                    SetStatus("正在卸下佣兵%s…", kEqNames[es]);
                    SendMercProtocol(cmd);
                    g_pressAct = 0;
                    return true;
                }
            }
            int act = 0;
            for (size_t i = 0; i < bs.size(); ++i)
                if (!bs[i].disabled && InRect(lx, ly, bs[i].x, bs[i].y, bs[i].w, bs[i].h))
                { act = bs[i].act; break; }
            if (act != A_NONE)
            {
                g_pressAct = act;
                g_pressUntil = timeGetTime() + 1500;
            }
            return true;
        }
        case WM_LBUTTONUP:
        {
            if (g_pressAct != A_NONE)
            {
                const int want = g_pressAct;
                g_pressAct = 0;
                int act = 0;
                for (size_t i = 0; i < bs.size(); ++i)
                    if (!bs[i].disabled && InRect(lx, ly, bs[i].x, bs[i].y, bs[i].w, bs[i].h))
                    { act = bs[i].act; break; }
                if (act == want) OnAction(act);
            }
            return true;
        }
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
            return true;
        default:
            return false;
        }
    }
    switch (message)
    {
    case WM_MOUSEMOVE:
        return true;
    case WM_LBUTTONDOWN:
    {
        if (InRect(lx, ly, kPX, kPY, kPW, kPH))
        {
            // task-170: GM panel equipment slots: click an occupied slot => admin
            // UNEQUIP (same core routine as the player protocol).
            if (g_d.have && g_d.state == "active")
            {
                const int es = GmPanelEquipSlotHit(lx, ly);
                if (es >= 0 && g_d.eq[es] > 0)
                {
                    std::string rest = "slot=" + std::to_string(es + 1);
                    MercRun("UNEQUIP", rest.c_str());
                    return true;
                }
            }
            // class cards
            for (int i = 1; i <= 4; ++i)
            {
                const int y = kCardY0 + (i - 1) * kCardStep;
                if (InRect(lx, ly, kLeftX, y, kLeftW, kCardH))
                {
                    g_selectedClass = i;
                    const SavedMerc *sv = (g_d.have && g_d.cls == i) ? NULL : SavedOf(i);
                    if (g_d.have && g_d.cls != i && g_d.state == "active")
                    {
                        const std::string extra = sv ? ("；该职业将恢复已保存 Lv." + std::to_string(sv->lv)) : "";
                        SetStatus("已选择 %s：点击「替换雇佣」将自动替换当前佣兵并保留其进度%s。", kClasses[i].cn, extra.c_str());
                    }
                    else if (sv)
                        SetStatus("已选择 %s：已保存 Lv.%d 进度，点击雇佣将恢复等级/经验/技能/装备。", kClasses[i].cn, sv->lv);
                    else
                        SetStatus("已选择 %s（%s）。站到酒吧 NPC 附近后点击「雇佣所选职业」。", kClasses[i].cn, kClasses[i].role);
                    return true;
                }
            }
            std::vector<Button> bs;
            BuildButtons(bs);
            for (size_t i = 0; i < bs.size(); ++i)
            {
                const Button &b = bs[i];
                if (InRect(lx, ly, b.x, b.y, b.w, b.h))
                {
                    OnAction(b.act);
                    return true;
                }
            }
        }
        return true; // modal while visible: never leak clicks to the world/HUD
    }
    case WM_LBUTTONUP:
    case WM_RBUTTONDOWN:
    case WM_RBUTTONUP:
        return true;
    default:
        return false;
    }
}

bool GmDevMercOnKeyDown(WPARAM wParam, LPARAM lParam)
{
    if (!g_visible) return false;
    if (wParam == VK_ESCAPE && (lParam & (1L << 30)) == 0)
    {
        GmDevMercClose();
        return true;
    }
    return false;
}

void GmDevMercTick()
{
    // Test/QA hook (GM_DEV_BUILD only): DR_MERC_UI=1 opens the GM panel once as soon
    // as the character is in the world, without requiring synthetic chat input.
    // task-123 QA values: gm|1 = GM trio panel, warrior/mage/priest/rogue (or
    // class1..4) = per-class bar window directly, hospital = hospital window.
    // Normal player entries are the real NPC clicks; "/merc ui" stays GM debug.
    static bool autoTried = false;
    if (!autoTried)
    {
        const char *autoOpen = getenv("DR_MERC_UI");
        if (autoOpen && autoOpen[0] && Hero && Hero->name[0])
        {
            autoTried = true;
            const std::string v(autoOpen);
            if (v == "1" || v == "gm" || v == "GM") {
#ifdef GM_DEV_BUILD
                GmDevMercOpen();
#else
                GmDevMercOpenClass(1); // player build: no GM debug panel
#endif
            }
            else if (v == "hospital") GmDevMercOpenHospital();
            else if (v == "warrior" || v == "class1") GmDevMercOpenClass(1);
            else if (v == "mage" || v == "class2") GmDevMercOpenClass(2);
            else if (v == "priest" || v == "class3") GmDevMercOpenClass(3);
            else if (v == "rogue" || v == "class4") GmDevMercOpenClass(4);
            else GmDevMercOpen();
        }
    }
    // task-152: the mercenary base stance (Follow/Hold/Stop vs Attack) must know the
    // owner's current merc mode even when no mercenary window is open.  Fetch DETAIL
    // once after entering the world over the normal player protocol (or the GM admin
    // channel if the GM panel is open); an OK/ERR reply seen while no window is open
    // clears g_detailSeen so the next tick re-reads the mode (hire/dismiss/mode).
    // task-156: kept alongside the left HUD's 700 ms DETAIL poll (same normal protocol).
    if (Hero && Hero->name[0] && !g_visible && !g_detailSeen)
    {
        static DWORD s_autoDetailAt = 0;
        const DWORD autoNow = timeGetTime();
        if (s_autoDetailAt == 0 || autoNow - s_autoDetailAt >= 2000)
        {
            s_autoDetailAt = autoNow;
            Refresh(false);
        }
    }
    if (!Hero || !Hero->name[0])
    {
        if (g_visible) GmDevMercClose();
        g_hudPress = false;
        g_hudOwner[0] = 0;
        g_hudLastPoll = 0;
        return;
    }
    // task-156: reset cached HUD data when the character changes (relogin /
    // switch character) so another hero's mercenary is never shown.
    if (strncmp(g_hudOwner, Hero->name, sizeof(g_hudOwner) - 1) != 0)
    {
        strncpy(g_hudOwner, Hero->name, sizeof(g_hudOwner) - 1);
        g_hudOwner[sizeof(g_hudOwner) - 1] = 0;
        g_hudLastPoll = 0;
        g_hudPress = false;
        if (!g_visible) g_d = MercDetail();
    }
    const DWORD now = timeGetTime();
    if (g_visible)
    {
        // existing modal refresh (1500 ms) while a merc window is open
        if (now - g_lastRefresh >= 1500)
        {
            g_lastRefresh = now;
            Refresh(false);
            RefreshPlayer(false);
        }
        return;
    }
    // task-156: background HUD poll -- one hidden DETAIL request per 700 ms
    // over the normal player protocol (no admin channel / token; the server
    // does not audit or log DETAIL).  Never per frame, and stopped while a
    // modal merc window is open (the window has its own 1500 ms refresh).
    // This keeps HP (hit / heal / death / revive), energy (+5/s, skill costs)
    // and hire / auto-replace / archived-class switches current within ~0.7 s.
    if (now - g_hudLastPoll >= kHudPollMs)
    {
        g_hudLastPoll = now;
        SendMercProtocol("DETAIL");
    }
}

void GmDevMercRender()
{
    Render();
}

// task-152 / task-168: owner's mercenary mode for the base stance.
// Decoded from the latest DETAIL/MODE reply (g_d.mode, refreshed by DETAIL or the
// MODE reply).  Wire ids: 0 follow, 1 hold, 2 stop, 3 attack = "跟随+攻击" (default).
// Unknown / no data yet => the new default (3): no merc is drawn without data and
// once DETAIL arrives the stored mode (0..3, including old explicit follow) wins.
int GmDevMercOwnerMode()
{
    if (g_d.mode == "hold") return MercenaryModePolicy::Hold;
    if (g_d.mode == "stop") return MercenaryModePolicy::Stop;
    if (g_d.mode == "attack") return MercenaryModePolicy::FollowAttack;
    if (g_d.mode == "follow") return MercenaryModePolicy::Follow;
    return MercenaryModePolicy::Default;
}

// ---------------------------------------------------------------------------
// task-170: player-bag <-> mercenary equipment helpers (normal player protocol).
// ---------------------------------------------------------------------------

// Called by Menu.cpp DoRButtonCheckOfMenu (FT_INVENTORY) on Shift+Right-click.
// Always returns true so the gesture is consumed and never falls through to the
// legacy right-click use/equip action.  The server re-validates the cell, item
// type/class/level/flags and performs the atomic bag->eq transfer.
bool GmDevMercEquipFromBag(int page, int row, int col)
{
    if (!Hero || !Hero->name[0]) return true;
    char buf[80];
    snprintf(buf, sizeof(buf), "EQUIP bag=%d,%d,%d", page, row, col);
    SetStatus("正在把背包装备交给佣兵…");
    SendMercProtocol(buf);
    return true;
}

// Explicit target slot (eqSlot1 = 1..8).  Used by drag/click UIs that want a
// specific slot (e.g. a ring dropped on eq7 or eq8 instead of auto-placement).
// Returns false when the arguments are invalid (nothing is sent).
bool GmDevMercEquipToSlot(int page, int row, int col, int eqSlot1)
{
    if (!Hero || !Hero->name[0]) return false;
    if (!MercenaryEquipPolicy::ValidBagCell(page, row, col)) return false;
    if (!MercenaryEquipPolicy::ValidWireSlot(eqSlot1)) return false;
    char buf[96];
    snprintf(buf, sizeof(buf), "EQUIP bag=%d,%d,%d slot=%d", page, row, col, eqSlot1);
    SetStatus("正在把背包装备交给佣兵…");
    SendMercProtocol(buf);
    return true;
}

// eqSlot1 is the wire 1-based slot (1=eq1 weapon ... 8=eq8 accessory2).
// page (-1 = none) is a hint for the first empty bag cell on auto-unequip.
void GmDevMercUnequipSlot(int eqSlot1, int page)
{
    if (!Hero || !Hero->name[0]) return;
    if (eqSlot1 < 1 || eqSlot1 > 8) return;
    char buf[64];
    if (page >= 0 && page <= 2) snprintf(buf, sizeof(buf), "UNEQUIP slot=%d page=%d", eqSlot1, page);
    else snprintf(buf, sizeof(buf), "UNEQUIP slot=%d", eqSlot1);
    SetStatus("正在卸下佣兵装备…");
    SendMercProtocol(buf);
}

// Explicit destination bag cell for UNEQUIP (must be EMPTY on the server).
// Returns false when the arguments are invalid (nothing is sent).
bool GmDevMercUnequipToBag(int eqSlot1, int page, int row, int col)
{
    if (!Hero || !Hero->name[0]) return false;
    if (!MercenaryEquipPolicy::ValidWireSlot(eqSlot1)) return false;
    if (!MercenaryEquipPolicy::ValidBagCell(page, row, col)) return false;
    char buf[96];
    snprintf(buf, sizeof(buf), "UNEQUIP slot=%d bag=%d,%d,%d", eqSlot1, page, row, col);
    SetStatus("正在卸下佣兵装备…");
    SendMercProtocol(buf);
    return true;
}

// Client-side legal-slot mask for UI highlighting (drag/click overlay).  Same
// wear_able mapping as the server: 2/10->eq1, 3->eq2, 4->eq3, 5->eq4, 6->eq5,
// 7->eq6, 8->eq7|eq8.  bit0..bit7 = eq1..eq8; 0 = not a transferable equipment
// item (consumable/stack/disposable/non-equipment).  The server stays
// authoritative on class/level/flags.
int GmDevMercEquipSlotMaskForItem(int itemNo)
{
    extern int GetItemAttr(int item_id, int attr); // Menu.cpp; ItemTable.h: #define WEAR_ABLE 500
    if (itemNo <= 0) return 0;
    if (!MercenaryEquipPolicy::IsTransferableItemType(itemNo / 1000)) return 0;
    const int slot = MercenaryEquipPolicy::SlotForWear(GetItemAttr(itemNo, 500));
    if (!MercenaryEquipPolicy::ValidSlot(slot)) return 0;
    if (slot == MercenaryEquipPolicy::Accessory1)
        return (1 << MercenaryEquipPolicy::Accessory1) | (1 << MercenaryEquipPolicy::Accessory2);
    return 1 << slot;
}
