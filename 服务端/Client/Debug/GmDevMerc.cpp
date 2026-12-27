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
#include "Hong_Sprite.h"
#include "Menu.h"
#include "MenuSet.h"
#include "MenuDef.h"
#include "ItemTable.h"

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

// task-173: player-layout names (right four = main-hand/head/body/offhand; left = accessories/necklace/shoes)
const char *kEqNames[8] = {"主手", "副手", "头", "身", "项链", "鞋", "饰品1", "饰品2"};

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
// task-161/169: user red-box placement below the native attribute window:
// (8,351)-(160,393), 152x42; 34x34 2001 bust face crop; red HP + class energy
// thin bars; the only text "/merc help".  Hidden when the native status window is open.
const int kHudX = 8, kHudY = 351, kHudW = 152, kHudH = 42;
const int kHudPortX = kHudX + 5, kHudPortY = kHudY + 4, kHudPortW = 34, kHudPortH = 34;
const int kHudBarX = kHudX + 43, kHudBarW = 102;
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
HFONT g_fontTiny = NULL;   // task-161: 10px HUD / slot level / mode text
HFONT g_fontMini = NULL;   // task-161: 11px "/merc help", tooltip body
HFONT g_font13 = NULL;     // task-161: 13px labels
HFONT g_font16 = NULL;     // task-161: 16px bold values / buttons
HFONT g_fontNumS = NULL;   // task-161: 18px bold Lv / HP numbers
int g_fontHeight = 0;

void EnsureFonts(int viewHeight)
{
    int fh = -(14 * viewHeight / 720);
    if (fh > -11) fh = -11;
    if (g_fontHeight == fh && g_fontNormal && g_fontBold && g_fontTitle && g_fontEmblem && g_fontSmall
        && g_fontTiny && g_fontMini && g_font13 && g_font16 && g_fontNumS) return;
    if (g_fontNormal) { DeleteObject(g_fontNormal); g_fontNormal = NULL; }
    if (g_fontBold) { DeleteObject(g_fontBold); g_fontBold = NULL; }
    if (g_fontTitle) { DeleteObject(g_fontTitle); g_fontTitle = NULL; }
    if (g_fontEmblem) { DeleteObject(g_fontEmblem); g_fontEmblem = NULL; }
    if (g_fontSmall) { DeleteObject(g_fontSmall); g_fontSmall = NULL; }
    if (g_fontTiny) { DeleteObject(g_fontTiny); g_fontTiny = NULL; }
    if (g_fontMini) { DeleteObject(g_fontMini); g_fontMini = NULL; }
    if (g_font13) { DeleteObject(g_font13); g_font13 = NULL; }
    if (g_font16) { DeleteObject(g_font16); g_font16 = NULL; }
    if (g_fontNumS) { DeleteObject(g_fontNumS); g_fontNumS = NULL; }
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
    g_fontTiny = CreateFontA(-(10 * viewHeight / 720), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "SimSun");
    g_fontMini = CreateFontA(-(11 * viewHeight / 720), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "SimSun");
    g_font13 = CreateFontA(-(13 * viewHeight / 720), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "SimSun");
    g_font16 = CreateFontA(-(16 * viewHeight / 720), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontNumS = CreateFontA(-(18 * viewHeight / 720), 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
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
    // task-161/169: the native 属性/状态 window (top-left, bottom ~y352) covers
    // the red-box HUD area; hide the HUD while it is open (the item window at
    // the right does not overlap the HUD, so only it open keeps the HUD).
    if (SMenu[MN_STATUS].bActive) return false;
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

// ===========================================================================
// task-161 / task-169: reference-layout compact mercenary window + drag/click
// equipment transfer + compact HUD helpers.
//   * layout: docs\MERC-UI-REF-LAYOUT.md + layout.json; native window geometry
//     read at runtime (SMenu[MN_ITEM]) so the merc window always sits 8px left
//     of the native inventory window (x = inv.x - 8 - 327, ~625 at 1280).
//   * 2001 key-art bust is loaded locally from ./data/gm_merc_<cls>_bust.rgba
//     (168x196) and bilinear-blitted (no change to GmDevMercVisual.*).
//   * native shell = NewInventory.dat#0 via FieldTypeNomalPut(INVENTORY_IMG).
// ===========================================================================
const char *kSkillGlyph[5][5] = {
    {"", "", "", "", ""},
    {"挑", "盾", "吼", "震", "钢"},
    {"弹", "冰", "护", "雷", "陨"},
    {"疗", "群", "圣", "净", "裁"},
    {"射", "偷", "毒", "连", "影"}
};
const COLORREF kClsEnergy2[5] = {RGB(160, 120, 60), RGB(255, 208, 116), RGB(160, 216, 255), RGB(255, 244, 202), RGB(176, 248, 210)};
const COLORREF kClsAccent2[5] = {RGB(160, 120, 60), RGB(214, 132, 52), RGB(62, 120, 232), RGB(222, 190, 106), RGB(62, 184, 132)};
const char *kEnergyCn2[5] = {"", "斗志", "法力", "圣力", "精力"};
const char *kEquipCh2[8] = {"主手", "副手", "头", "身", "项链", "鞋", "饰", "饰"};
// task-173: player-like layout. Right four = main-hand(top-left), head(top-right),
// body(middle), offhand/shield(bottom-right); left = accessory x2, necklace, shoes.
// equipment slot local rects indexed by data slot (0=eq1 ... 7=eq8); wire/eq mapping unchanged.
struct MercRect { int x, y, w, h; };
const MercRect kMercSlotLocal[8] = {
    {152, 56, 34, 34},   // eq1 main-hand weapon (right four: top-left, like player WT_WEAPON)
    {254, 156, 36, 36},  // eq2 offhand/shield (right four: bottom-right, like player WT_SHIELD)
    {264, 56, 34, 34},   // eq3 head/helmet (right four: top-right, like player WT_HELMET)
    {196, 148, 34, 34},  // eq4 body/armor (right four: middle, like player WT_ARMOR)
    {25, 121, 39, 38},   // eq5 necklace (left column lower-left)
    {70, 121, 39, 38},   // eq6 shoes (left column lower-right)
    {28, 65, 39, 38},    // eq7 accessory1 (special item left)
    {67, 65, 39, 38}     // eq8 accessory2 (special item right)
};
const int kMercW = 327, kMercH = 359;

// interaction state (non-modal MW_CLASS, bag drag/click)
int g_dragFrom = 0;       // 0 none, 1 bag->merc, 2 merc->bag
int g_dragPage = 0, g_dragRow = 0, g_dragCol = 0, g_dragItem = 0, g_dragSlot = -1;
int g_dragDownX = 0, g_dragDownY = 0;
bool g_dragMoved = false;
int g_selPage = -1, g_selRow = 0, g_selCol = 0, g_selItem = 0; // click-selected bag item
int g_slotPress = -1, g_slotPressX = 0, g_slotPressY = 0;      // pending merc slot click/drag
DWORD g_statusUntil = 0;
DWORD g_equipReqUntil = 0;     // single in-flight EQUIP/UNEQUIP (double-click dedupe)
bool g_swallowUp = false;      // swallow the WM_LBUTTONUP that trails WM_LBUTTONDBLCLK

void ResetMercInteraction()
{
    g_dragFrom = 0; g_dragMoved = false; g_dragSlot = -1; g_dragItem = 0;
    g_selPage = -1; g_selItem = 0; g_slotPress = -1;
    g_swallowUp = false; g_equipReqUntil = 0;
}

// Dynamic anchor (lead decision A'): 8px left of the native inventory window
// (x = inv.x-8-327 ~625; 614 when the inventory is closed).  y is a fixed safe
// top edge y=20, just below the top bar (x625..952 does not overlap the
// top-centre map bar y0..17); the native status/item windows are NEVER moved.
void MercWinRect(int &x, int &y)
{
    x = 614; y = 20;
    if (SMenu[MN_ITEM].bActive && SMenu[MN_ITEM].x >= 360)
    {
        x = SMenu[MN_ITEM].x - 8 - kMercW;
    }
    if (x < 330) x = 330;
    if (x + kMercW > 960 - 8) x = 960 - 8 - kMercW; // never cover native inventory at x=960
}

bool MercIsCurClass()
{
    const int cls = (g_focusClass >= 1 && g_focusClass <= 4) ? g_focusClass : 1;
    return g_d.have && g_d.cls == cls;
}

// Skill row y: standard 260; shifted down to 270 when the hire button borrows
// the data panel (unhired / viewing another class via a bar NPC).
int MercSkillRowY()
{
    return MercIsCurClass() ? 260 : 270;
}

// ---------- 2001 bust raw loader + bilinear blit (local, no Visual changes) ----------
const unsigned char *LoadBustRgb(int cls)
{
    static std::vector<unsigned char> s_rgb[5];
    static bool s_tried[5] = {false, false, false, false, false};
    static bool s_ok[5] = {false, false, false, false, false};
    if (cls < 1 || cls > 4) return NULL;
    if (!s_tried[cls])
    {
        s_tried[cls] = true;
        const char *stem = GmDevMercVisual_ClassStem(cls);
        if (!stem || !stem[0]) return NULL;
        char p1[160], p2[160];
        snprintf(p1, sizeof(p1), "./data/gm_merc_%s_bust.rgba", stem);
        snprintf(p2, sizeof(p2), "./gm_merc_%s_bust.rgba", stem);
        FILE *fp = NULL;
        for (int k = 0; k < 2 && !fp; ++k) fp = fopen(k == 0 ? p1 : p2, "rb");
        if (!fp) return NULL;
        const size_t bytes = 168u * 196u * 4u;
        std::vector<unsigned char> rgba(bytes);
        const size_t got = fread(&rgba[0], 1, bytes, fp);
        fclose(fp);
        if (got != bytes) return NULL;
        s_rgb[cls].resize(168u * 196u * 3u);
        for (int i = 0; i < 168 * 196; ++i)
        {
            s_rgb[cls][i * 3 + 0] = rgba[i * 4 + 0];
            s_rgb[cls][i * 3 + 1] = rgba[i * 4 + 1];
            s_rgb[cls][i * 3 + 2] = rgba[i * 4 + 2];
        }
        s_ok[cls] = true;
    }
    return s_ok[cls] ? &s_rgb[cls][0] : NULL;
}

bool BlitBustRef(int cls, int lx, int ly, int lw, int lh, int sx0, int sy0, int sx1, int sy1, int dimPct)
{
    if (cls < 1 || cls > 4 || lw <= 0 || lh <= 0) return false;
    const unsigned char *src = LoadBustRgb(cls);
    if (!src) return false;
    drt::RGB565View v;
    if (!DRT_GetView(&v) || !v.valid()) return false;
    int x0 = (int)((long)lx * v.width / 1280);
    int y0 = (int)((long)ly * v.height / 720);
    int x1 = (int)((long)(lx + lw) * v.width / 1280);
    int y1 = (int)((long)(ly + lh) * v.height / 720);
    if (x1 <= x0 || y1 <= y0) return false;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > v.width) x1 = v.width;
    if (y1 > v.height) y1 = v.height;
    if (sx0 < 0) sx0 = 0;
    if (sy0 < 0) sy0 = 0;
    if (sx1 > 168) sx1 = 168;
    if (sy1 > 196) sy1 = 196;
    const int dw = x1 - x0, dh = y1 - y0;
    const int sw = sx1 - sx0, sh = sy1 - sy0;
    if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return false;
    for (int py = 0; py < dh; ++py)
    {
        int sy8 = (sy0 << 8) + (py * sh * 256 + (dh - 1) / 2) / dh;
        int ya = sy8 >> 8, wy = sy8 & 255, yb = ya + 1;
        if (ya > 195) { ya = 195; wy = 0; }
        if (yb > 195) yb = 195;
        unsigned short *row = drt::Row565(v, y0 + py);
        for (int px = 0; px < dw; ++px)
        {
            int sx8 = (sx0 << 8) + (px * sw * 256 + (dw - 1) / 2) / dw;
            int xa = sx8 >> 8, wx = sx8 & 255, xb = xa + 1;
            if (xa > 167) { xa = 167; wx = 0; }
            if (xb > 167) xb = 167;
            const unsigned char *p00 = src + (ya * 168 + xa) * 3;
            const unsigned char *p10 = src + (ya * 168 + xb) * 3;
            const unsigned char *p01 = src + (yb * 168 + xa) * 3;
            const unsigned char *p11 = src + (yb * 168 + xb) * 3;
            const int w00 = (256 - wx) * (256 - wy), w10 = wx * (256 - wy), w01 = (256 - wx) * wy, w11 = wx * wy;
            int r = (p00[0] * w00 + p10[0] * w10 + p01[0] * w01 + p11[0] * w11) >> 16;
            int g = (p00[1] * w00 + p10[1] * w10 + p01[1] * w01 + p11[1] * w11) >> 16;
            int b = (p00[2] * w00 + p10[2] * w10 + p01[2] * w01 + p11[2] * w11) >> 16;
            if (dimPct > 0)
            {
                const int lum = (r * 77 + g * 150 + b * 29) >> 8;
                const int keep = 100 - dimPct;
                r = (r * keep + lum * dimPct) / 100;
                g = (g * keep + lum * dimPct) / 100;
                b = (b * keep + lum * dimPct) / 100;
                r = r * 58 / 100; g = g * 58 / 100; b = b * 58 / 100;
            }
            row[x0 + px] = (unsigned short)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
        }
    }
    return true;
}

void LineRef(HDC hdc, const drt::RGB565View &v, int lx1, int ly1, int lx2, int ly2, COLORREF c, int width)
{
    if (!hdc) return;
    HPEN pen = CreatePen(PS_SOLID, width < 1 ? 1 : width, c);
    if (!pen) return;
    HGDIOBJ old = SelectObject(hdc, pen);
    MoveToEx(hdc, (int)((long)lx1 * v.width / 1280), (int)((long)ly1 * v.height / 720), NULL);
    LineTo(hdc, (int)((long)lx2 * v.width / 1280), (int)((long)ly2 * v.height / 720));
    SelectObject(hdc, old);
    DeleteObject(pen);
}

void ShadowTextRef(HDC hdc, const drt::RGB565View &v, int lx, int ly, const std::string &s, COLORREF c, HFONT f,
                   COLORREF sh = RGB(10, 8, 6), int dx = 1, int dy = 1)
{
    TextFontL(hdc, v, lx + dx, ly + dy, s, sh, f);
    TextFontL(hdc, v, lx, ly, s, c, f);
}

void TitleRedRef(HDC hdc, const drt::RGB565View &v, int lx, int ly, const std::string &s)
{
    static const int o[8][2] = {{-2, 0}, {2, 0}, {0, -2}, {0, 2}, {-2, -2}, {2, -2}, {-2, 2}, {2, 2}};
    for (int i = 0; i < 8; ++i) TextFontL(hdc, v, lx + o[i][0] + 1, ly + o[i][1] + 1, s, RGB(66, 20, 14), g_fontTitle);
    for (int i = 0; i < 8; ++i) TextFontL(hdc, v, lx + o[i][0], ly + o[i][1], s, RGB(248, 228, 184), g_fontTitle);
    TextFontL(hdc, v, lx, ly, s, RGB(196, 44, 32), g_fontTitle);
}

void GaugeBarRef(const drt::RGB565View &v, int lx, int ly, int lw, int lh, int pct, COLORREF fill)
{
    FillL(v, lx - 1, ly - 1, lw + 2, lh + 2, RGB(92, 72, 44));
    FillL(v, lx, ly, lw, lh, RGB(14, 12, 10));
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    const int w = (lw - 2) * pct / 100;
    if (w > 0)
    {
        FillL(v, lx + 1, ly + 1, w, lh - 2, fill);
        int hr = GetRValue(fill) + 46; if (hr > 255) hr = 255;
        int hg = GetGValue(fill) + 46; if (hg > 255) hg = 255;
        int hb = GetBValue(fill) + 46; if (hb > 255) hb = 255;
        FillL(v, lx + 1, ly + 1, w, 1, RGB(hr, hg, hb));
    }
}

// ---------- bag cell helpers (native MN_ITEM geometry: 35px cells) ----------
int BagItemAt(int page, int row, int col)
{
    if (page < 0 || page > 2 || row < 0 || row > 2 || col < 0 || col > 7) return 0;
    return (int)InvItemAttr[page][row][col].item_no;
}

int CurBagPage()
{
    if (!SMenu[MN_ITEM].bActive) return 0;
    int p = SMenu[MN_ITEM].nField[PAGE_NUMBER__].nSHideNomalStart;
    if (p < 0 || p > 2) p = 0;
    return p;
}

bool BagCellFromScreen(int sx, int sy, int &page, int &row, int &col)
{
    if (!SMenu[MN_ITEM].bActive) return false;
    const int dx = sx - (SMenu[MN_ITEM].x + 19);
    const int dy = sy - (SMenu[MN_ITEM].y + 210);
    if (dx < 0 || dy < 0) return false;
    const int c = dx / 35, r = dy / 35;
    if (c < 0 || c >= 8 || r < 0 || r >= 3) return false;
    if ((dx % 35) < 2 || (dx % 35) > 30) return false;
    if ((dy % 35) < 2 || (dy % 35) > 30) return false;
    page = CurBagPage();
    row = r; col = c;
    return true;
}

int ItemNameStr(int itemNo, char *out, int outSize)
{
    if (!out || outSize <= 0) return 0;
    out[0] = 0;
    if (itemNo <= 0) return 0;
    CItem *it = ItemUnit(itemNo);
    if (it)
    {
        const char *nm = it->GetItemName();
        if (nm && nm[0]) { snprintf(out, outSize, "%s", nm); return 1; }
    }
    snprintf(out, outSize, "#%d", itemNo);
    return 0;
}

int MercSlotAt(int lx, int ly)
{
    int mx, my; MercWinRect(mx, my);
    for (int i = 0; i < 8; ++i)
    {
        const MercRect &r = kMercSlotLocal[i];
        if (InRect(lx, ly, mx + r.x, my + r.y, r.w, r.h)) return i;
    }
    return -1;
}

int MercSkillAt(int lx, int ly)
{
    int mx, my; MercWinRect(mx, my);
    const int sy = my + MercSkillRowY();
    for (int i = 0; i < 5; ++i)
        if (InRect(lx, ly, mx + 64 + 41 * i, sy, 34, 34)) return i;
    return -1;
}

// task-173: local class-limitation check using the same CItem flags the server
// validates in MercEquipValidateItem (Warrior/Thief/Wizard/Cleric); the server
// stays authoritative (level/class/binding etc.).
bool MercItemClassAllowed(int cls, int itemNo)
{
    if (itemNo <= 0) return true;
    CItem *it = ItemUnit(itemNo);
    if (!it) return true; // unknown item: let the server decide
    switch (cls)
    {
    case 1: return it->GetClassWarriorAble() != 0; // Warrior
    case 2: return it->GetClassWizardAble() != 0;  // Mage
    case 3: return it->GetClassClericAble() != 0;  // Priest
    case 4: return it->GetClassThiefAble() != 0;   // Rogue / Thief
    default: return true;
    }
}

int MercLegalMaskForBag(int page, int row, int col)
{
    const int no = BagItemAt(page, row, col);
    if (no <= 0) return 0;
    return MercItemClassAllowed(g_d.cls, no) ? GmDevMercEquipSlotMaskForItem(no) : 0;
}

// ---------- drawing: item icon / equipment slot / skill slot / mode icon / buttons ----------
// Native PutItemIcon anchor: native inventory draws a cell icon at
// (SMenu.x + 41 + 35*col, SMenu.y + 221 + 35*row).  For a rect (rx,ry,rw,rh) we
// centre the 32px icon using the same anchor convention (calibrated live).
void DrawItemIconRef(const MercRect &r, int itemNo)
{
    if (itemNo <= 0) return;
    const int cx = r.x + r.w / 2, cy = r.y + r.h / 2;
    GdiFlush();
    PutItemIcon(cx - 4, cy - 4, itemNo);
}

void DrawEquipSlotRef(HDC hdc, const drt::RGB565View &view, int screenX, int screenY, int w, int h,
                      int slot, int itemNo, int state)
{
    // state: 0 normal, 1 legal(green), 2 illegal(red), 3 source(amber), 4 hover(gold)
    COLORREF edge = RGB(160, 138, 94);
    if (state == 1) edge = RGB(150, 236, 138);
    else if (state == 2) edge = RGB(255, 84, 66);
    else if (state == 3) edge = RGB(255, 214, 120);
    else if (state == 4) edge = RGB(255, 232, 170);
    FillL(view, screenX - 2, screenY - 2, w + 4, h + 4, RGB(10, 8, 6));
    FillL(view, screenX - 1, screenY - 1, w + 2, h + 2, edge);
    FillL(view, screenX, screenY, w, h, RGB(180, 158, 112));
    FillL(view, screenX + 2, screenY + 2, w - 4, h - 4, itemNo > 0 ? RGB(30, 25, 18) : RGB(20, 17, 13));
    FillL(view, screenX + 3, screenY + 2, w - 6, 1, itemNo > 0 ? RGB(72, 60, 42) : RGB(48, 40, 28));
    if (itemNo > 0)
    {
        MercRect r; r.x = screenX; r.y = screenY; r.w = w; r.h = h;
        DrawItemIconRef(r, itemNo);
    }
    else
    {
        TextCenteredL(hdc, view, screenX + 2, screenY + 2, w - 4, h - 4, kEquipCh2[slot], RGB(118, 104, 78), g_font13);
    }
}

void DrawSkillSlotRef(HDC hdc, const drt::RGB565View &view, int sx, int sy, int slot, int cls, int lvShown, bool hover, bool dead)
{
    const bool unlocked = !dead && lvShown >= kSkillLv[slot];
    FillL(view, sx - 1, sy - 1, 36, 36, RGB(10, 8, 6));
    FillL(view, sx, sy, 34, 34, unlocked ? RGB(150, 130, 90) : RGB(26, 22, 17));
    FillL(view, sx + 3, sy + 2, 28, 2, unlocked ? RGB(216, 198, 152) : RGB(96, 84, 62));
    FillL(view, sx + 3, sy + 30, 28, 2, unlocked ? RGB(84, 68, 44) : RGB(36, 30, 22));
    if (hover)
    {
        FillL(view, sx - 2, sy - 2, 38, 2, RGB(255, 232, 170));
        FillL(view, sx - 2, sy + 34, 38, 2, RGB(255, 232, 170));
        FillL(view, sx - 2, sy - 2, 2, 38, RGB(255, 232, 170));
        FillL(view, sx + 34, sy - 2, 2, 38, RGB(255, 232, 170));
    }
    TextCenteredL(hdc, view, sx, sy + 4, 34, 22, kSkillGlyph[cls][slot],
                  unlocked ? kClsEnergy2[cls] : RGB(110, 98, 78), g_font16);
    char lb[16]; snprintf(lb, sizeof(lb), "%d", kSkillLv[slot]);
    TextCenteredL(hdc, view, sx, sy + 22, 34, 11, lb, unlocked ? RGB(56, 42, 26) : RGB(160, 146, 120), g_fontTiny);
    if (!unlocked)
    {
        // tiny padlock at top-right (34px slot)
        FillL(view, sx + 23, sy + 8, 8, 7, RGB(206, 186, 140));
        FillL(view, sx + 24, sy + 9, 6, 5, RGB(188, 166, 118));
        FillL(view, sx + 25, sy + 4, 2, 5, RGB(206, 186, 140));
        FillL(view, sx + 28, sy + 4, 2, 5, RGB(206, 186, 140));
        FillL(view, sx + 25, sy + 3, 5, 2, RGB(206, 186, 140));
        FillL(view, sx + 26, sy + 11, 2, 3, RGB(40, 32, 20));
    }
}

void ModeIconRef(HDC hdc, const drt::RGB565View &v, int mode, int cx, int cy, COLORREF col)
{
    if (mode == 0) // follow: footprints (two small soles + toe dots)
    {
        CircleL(v, cx - 6, cy - 3, 5, 8, col, col);
        CircleL(v, cx + 1, cy + 1, 5, 8, col, col);
        FillL(v, cx - 7, cy - 7, 3, 3, col);
        FillL(v, cx, cy - 3, 3, 3, col);
    }
    else if (mode == 1) // follow+attack: crossed swords
    {
        LineRef(hdc, v, cx - 8, cy + 8, cx + 8, cy - 8, col, 2);
        LineRef(hdc, v, cx + 8, cy + 8, cx - 8, cy - 8, col, 2);
        LineRef(hdc, v, cx - 7, cy + 3, cx - 3, cy + 7, col, 2);
        LineRef(hdc, v, cx + 7, cy + 3, cx + 3, cy + 7, col, 2);
    }
    else if (mode == 2) // hold: flag
    {
        LineRef(hdc, v, cx - 5, cy - 9, cx - 5, cy + 9, col, 2);
        FillL(v, cx - 4, cy - 9, 10, 9, col);
        FillL(v, cx + 3, cy - 6, 3, 5, RGB(24, 20, 15));
    }
    else // stop: raised palm
    {
        FillL(v, cx - 5, cy - 2, 11, 10, col);
        FillL(v, cx - 7, cy - 6, 3, 8, col);
        FillL(v, cx - 3, cy - 9, 3, 9, col);
        FillL(v, cx + 1, cy - 9, 3, 9, col);
        FillL(v, cx + 5, cy - 7, 3, 8, col);
    }
}

void DrawButtonRef(HDC hdc, const drt::RGB565View &v, int x, int y, int w, int h, const std::string &label,
                   bool gold, bool disabled, bool hover, bool pressed, int modeIcon, bool plusIcon)
{
    COLORREF face, hi, lo, txt;
    if (disabled) { face = RGB(66, 56, 42); hi = RGB(98, 84, 62); lo = RGB(38, 32, 24); txt = RGB(144, 132, 112); }
    else if (gold) { face = RGB(186, 154, 90); hi = RGB(240, 214, 150); lo = RGB(98, 76, 42); txt = RGB(44, 30, 14); }
    else { face = RGB(84, 68, 46); hi = RGB(152, 126, 82); lo = RGB(44, 34, 22); txt = RGB(244, 232, 204); }
    if (hover && !disabled)
    {
        int r = GetRValue(face) + 26; if (r > 255) r = 255;
        int g = GetGValue(face) + 26; if (g > 255) g = 255;
        int b = GetBValue(face) + 26; if (b > 255) b = 255;
        face = RGB(r, g, b);
    }
    if (pressed && !disabled)
    {
        int r = GetRValue(face) - 26; if (r < 0) r = 0;
        int g = GetGValue(face) - 26; if (g < 0) g = 0;
        int b = GetBValue(face) - 26; if (b < 0) b = 0;
        face = RGB(r, g, b);
    }
    FillL(v, x + 2, y + 3, w + 1, h + 1, RGB(8, 7, 5));
    FillL(v, x, y, w, h, lo);
    FillL(v, x + 1, y + 1, w - 2, h - 2, face);
    FillL(v, x + 2, y + 1, w - 4, 2, hi);
    FillL(v, x + 1, y + 1, 1, h - 2, hi);
    FillL(v, x + 2, y + h - 2, w - 4, 1, lo);
    FillL(v, x + w - 2, y + 1, 1, h - 2, lo);
    if (modeIcon >= 0)
    {
        ModeIconRef(hdc, v, modeIcon, x + w / 2, y + h / 2, txt);
    }
    else if (plusIcon)
    {
        FillL(v, x + w / 2 - 1, y + 6, 3, h - 12, txt);
        FillL(v, x + w / 2 - 5, y + h / 2 - 1, 11, 3, txt);
    }
    else
    {
        TextCenteredL(hdc, v, x, y - 1, w, h, label, txt, g_font16);
    }
}

// Floating one/two-line toast/tooltip card under the merc window (world area).
void TipCardRef(HDC hdc, const drt::RGB565View &v, int lx, int ly, const std::string &l1, const std::string &l2)
{
    if (!hdc || l1.empty()) return;
    int w1 = 0, w2 = 0;
    HFONT old = g_fontSmall ? (HFONT)SelectObject(hdc, g_fontSmall) : NULL;
    SIZE sz; sz.cx = 0; sz.cy = 0;
    GetTextExtentPoint32A(hdc, l1.c_str(), (int)l1.size(), &sz);
    w1 = (int)((long)sz.cx * 1280 / (v.width > 0 ? v.width : 1280));
    if (old) SelectObject(hdc, old);
    if (!l2.empty())
    {
        old = g_fontMini ? (HFONT)SelectObject(hdc, g_fontMini) : NULL;
        GetTextExtentPoint32A(hdc, l2.c_str(), (int)l2.size(), &sz);
        w2 = (int)((long)sz.cx * 1280 / (v.width > 0 ? v.width : 1280));
        if (old) SelectObject(hdc, old);
    }
    int tw = (w1 > w2 ? w1 : w2) + 22;
    if (tw < 120) tw = 120;
    if (tw > 640) tw = 640;
    int th = l2.empty() ? 24 : 44;
    if (lx + tw > 1272) lx = 1272 - tw;
    if (lx < 4) lx = 4;
    if (ly + th > 714) ly = 714 - th;
    FillL(v, lx + 3, ly + 4, tw, th, RGB(6, 5, 4));
    FillL(v, lx, ly, tw, th, RGB(16, 13, 10));
    FillL(v, lx, ly, tw, 2, RGB(170, 142, 92));
    FillL(v, lx, ly, 2, th, RGB(170, 142, 92));
    FillL(v, lx, ly + th - 2, tw, 2, RGB(58, 44, 28));
    FillL(v, lx + tw - 2, ly, 2, th, RGB(58, 44, 28));
    TextFontL(hdc, v, lx + 11, ly + 5, l1, RGB(250, 232, 194), g_fontSmall);
    if (!l2.empty()) TextFontL(hdc, v, lx + 11, ly + 23, l2, RGB(214, 198, 164), g_fontMini);
}

// Local hover helper for BuildClassButtons/rendering (uses current mouse pos).
bool BtnHoverRef(const Button &b, int pmx, int pmy)
{
    return !b.disabled && InRect(pmx, pmy, b.x, b.y, b.w, b.h);
}

void BuildClassButtons(std::vector<Button> &out)
{
    const int cls = (g_focusClass >= 1 && g_focusClass <= 4) ? g_focusClass : 1;
    int mx, my; MercWinRect(mx, my);
    const bool isCur = g_d.have && g_d.cls == cls;
    const bool active = g_d.have && g_d.state == "active";
    const bool anyDead = g_d.have && g_d.state == "dead";
    Button b;
    // 4 icon mode buttons (only for the current class; 24x24 at local 19+28i,324)
    if (isCur)
    {
        static const int modeX[4] = {19, 47, 75, 103};
        static const int modeAct[4] = {A_FOLLOW, A_ATTACK, A_HOLD, A_STOP};
        static const char *modeLbl[4] = {"跟随", "跟随+攻击", "停留", "停手"};
        static const char *modeKey[4] = {"follow", "attack", "hold", "stop"};
        for (int i = 0; i < 4; ++i)
        {
            b = Button(); b.x = mx + modeX[i]; b.y = my + 324; b.w = 24; b.h = 24;
            b.act = modeAct[i]; b.label = modeLbl[i];
            b.active = (g_d.mode == modeKey[i]);
            b.disabled = !active; // dead => disabled (grey); active => enabled
            out.push_back(b);
        }
    }
    // revive icon only when the current merc is dead (26x26 at local 214,323)
    if (anyDead)
    {
        b = Button(); b.x = mx + 214; b.y = my + 323; b.w = 26; b.h = 26; b.act = A_REVIVE; b.label = "复活";
        out.push_back(b);
    }
    // hire / replace button (data panel borrow: local 200,232,96,32) for unhired / other class
    if (!isCur && !anyDead)
    {
        b = Button(); b.x = mx + 200; b.y = my + 232; b.w = 96; b.h = 32; b.act = A_HIRE; b.primary = true;
        b.label = "雇佣";
        out.push_back(b);
    }
    // native "完成" button hitbox (local 250,321,68,30) => A_CLOSE
    b = Button(); b.x = mx + 250; b.y = my + 321; b.w = 68; b.h = 30; b.act = A_CLOSE; b.label = "完成";
    out.push_back(b);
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

// ---------- compact reference-layout mercenary window (327x359) ----------
void RenderClass()
{
#ifdef GM_DEV_BUILD
    if (GmDevPanelVisible() || GmDevMapActive() || GmDevTeleportVisible()) return;
#endif
    const int cls = (g_focusClass >= 1 && g_focusClass <= 4) ? g_focusClass : 1;
    const ClassUi &c = kClasses[cls];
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

    int mx, my; MercWinRect(mx, my);
    const int x = mx, y = my;
    // lead decision A': native windows are never moved.  MercWinRect uses the
    // fixed safe top edge y=20 (below the top bar) and x=inv.x-8-327 (~625).
    const bool isCur = g_d.have && g_d.cls == cls;
    const bool anyDead = g_d.have && g_d.state == "dead";
    const bool dead = isCur && anyDead;
    const bool active = g_d.have && g_d.state == "active";
    const SavedMerc *sv = isCur ? NULL : SavedOf(cls);
    const int lvShown = isCur ? (g_d.lv > 0 ? g_d.lv : 1) : (sv ? ((sv->lv > 0) ? sv->lv : 1) : 1);
    const int pmx = (int)g_pointMouse.x, pmy = (int)g_pointMouse.y;
    const DWORD now = timeGetTime();
    char buf[420];

    // ---- 1) native NewInventory.dat#0 shell (title band, left labels, 完成) ----
    GdiFlush();
    FieldTypeNomalPut(x, y, 0, 0, 0, INVENTORY_IMG);
    GdiFlush();

    // ---- 2) title: cover native "物 品" and draw carved "佣兵 Lv.N" ----
    FillL(view, x + 96, y + 7, 146, 35, RGB(30, 24, 16));
    FillL(view, x + 98, y + 9, 142, 31, RGB(56, 44, 30));
    FillL(view, x + 98, y + 9, 142, 2, RGB(154, 126, 82));
    FillL(view, x + 98, y + 38, 142, 2, RGB(34, 26, 18));
    for (int px = x + 104; px < x + 236; px += 10) FillL(view, px, y + 36, 5, 2, RGB(42, 32, 20));
    TitleRedRef(hdc, view, x + 110, y + 10, "佣兵");
    snprintf(buf, sizeof(buf), "Lv.%d", lvShown);
    ShadowTextRef(hdc, view, x + 168, y + 15, buf, RGB(246, 232, 198), g_fontNumS, RGB(14, 10, 7), 2, 2);

    // ---- 3) 2001 key-art bust in the character pane (covers native art) ----
    FillL(view, x + 118, y + 44, 196, 158, RGB(24, 19, 13));
    FillL(view, x + 120, y + 46, 192, 154, RGB(156, 130, 84));
    FillL(view, x + 122, y + 48, 188, 150, RGB(26, 21, 15));
    if (!BlitBustRef(cls, x + 124, y + 50, 182, 146, 3, 20, 165, 164, dead ? 55 : 0))
    {
        FillL(view, x + 124, y + 50, 182, 146, RGB(46, 32, 24));
        TextCenteredL(hdc, view, x + 124, y + 50, 182, 146, kEmblems[cls], kClsAccent2[cls], g_fontEmblem);
    }
    FillL(view, x + 124, y + 50, 182, 1, RGB(214, 186, 128));
    FillL(view, x + 124, y + 195, 182, 1, RGB(70, 54, 34));
    FillL(view, x + 124, y + 50, 1, 146, RGB(214, 186, 128));
    FillL(view, x + 305, y + 50, 1, 146, RGB(70, 54, 34));
    if (dead)
    {
        BoxL(view, x + 154, y + 92, 112, 36, RGB(98, 28, 22), RGB(244, 156, 128));
        TextCenteredL(hdc, view, x + 154, y + 92, 112, 36, "阵亡", RGB(255, 222, 202), g_font16);
    }

    // ---- 4) left column: own inset panel + labels.  task-173: left = 特殊物品x2
    // (eq7/8), 项链(eq5), 鞋子(eq6); right four = 主手(eq1)/头(eq3)/身(eq4)/副手(eq2) ----
    FillL(view, x + 16, y + 42, 100, 158, RGB(20, 16, 12));
    FillL(view, x + 17, y + 43, 98, 156, RGB(140, 118, 78));
    FillL(view, x + 18, y + 44, 96, 154, RGB(48, 40, 29));
    FillL(view, x + 18, y + 44, 96, 2, RGB(84, 70, 46));
    FillL(view, x + 18, y + 196, 96, 2, RGB(26, 20, 14));
    TextCenteredL(hdc, view, x + 20, y + 48, 92, 16, "特殊物品", RGB(244, 230, 200), g_font13);
    TextCenteredL(hdc, view, x + 25, y + 103, 39, 16, "项链", RGB(244, 230, 200), g_font13);
    TextCenteredL(hdc, view, x + 70, y + 103, 39, 16, "鞋子", RGB(244, 230, 200), g_font13);
    TextCenteredL(hdc, view, x + 20, y + 164, 92, 16, "重量", RGB(244, 230, 200), g_font13);

    // ---- 4b) weight bar (own inset; gold fill only) ----
    {
        int wt = isCur ? g_d.wt : 0;
        if (wt < 0) wt = 0;
        if (wt > 100) wt = 100;
        FillL(view, x + 20, y + 186, 92, 12, RGB(14, 11, 8));
        FillL(view, x + 21, y + 187, 90, 10, RGB(120, 98, 62));
        FillL(view, x + 23, y + 189, 86, 6, RGB(30, 24, 17));
        if (wt > 0) FillL(view, x + 24, y + 190, 84 * wt / 100, 4, RGB(236, 196, 112));
    }

    // ---- 5) black data panel (covers native bag grid) ----
    FillL(view, x + 10, y + 198, 306, 116, RGB(14, 12, 10));
    FillL(view, x + 11, y + 199, 304, 114, RGB(148, 126, 86));
    FillL(view, x + 13, y + 201, 300, 110, RGB(18, 16, 13));
    FillL(view, x + 13, y + 201, 300, 1, RGB(54, 44, 30));
    FillL(view, x + 13, y + 310, 300, 1, RGB(92, 78, 54));
    FillL(view, x + 13, y + 201, 1, 110, RGB(54, 44, 30));
    FillL(view, x + 312, y + 201, 1, 110, RGB(92, 78, 54));

    int eqCount = 0;
    for (int i = 0; i < 8; ++i) if (isCur && g_d.eq[i] > 0) ++eqCount;
    const COLORREF cCream = RGB(244, 236, 214), cGold = RGB(250, 220, 150), cDim = RGB(182, 166, 136);
    // Row 1: HP (left) + energy (right, current class only)
    ShadowTextRef(hdc, view, x + 24, y + 208, "HP", cCream, g_font16);
    if (isCur) snprintf(buf, sizeof(buf), "%d / %d", dead ? 0 : (g_d.hp < 0 ? 0 : g_d.hp), g_d.maxhp > 0 ? g_d.maxhp : 0);
    else snprintf(buf, sizeof(buf), "— / —");
    ShadowTextRef(hdc, view, x + 52, y + 204, buf, RGB(255, 248, 226), g_fontNumS, RGB(10, 8, 6), 2, 2);
    int en = isCur ? g_d.energy : 0;
    if (en < 0) en = 0;
    if (en > 100) en = 100;
    if (isCur)
    {
        snprintf(buf, sizeof(buf), "%s %d/100", kEnergyCn2[cls], en);
        TextRightL(hdc, view, x + 302, y + 207, buf, dead ? RGB(150, 138, 124) : kClsEnergy2[cls], g_font13);
        if (dead)
        {
            BoxL(view, x + 168, y + 204, 58, 24, RGB(96, 28, 22), RGB(244, 156, 128));
            TextCenteredL(hdc, view, x + 168, y + 204, 58, 24, "阵亡", RGB(255, 222, 202), g_font13);
        }
    }
    else
    {
        std::string st = sv ? ("已保存 Lv." + std::to_string(sv->lv)) : std::string("未雇佣");
        TextRightL(hdc, view, x + 302, y + 207, st, cDim, g_font13);
    }
    // Row 2: DEF/ATK (left, server values incl. equipment) + class · equip (right)
    if (isCur)
    {
        const int defShow = g_d.def > 0 ? g_d.def : MercDefFor(g_d.cls, g_d.lv);
        if (g_d.atk > 0) snprintf(buf, sizeof(buf), "DEF %d  ·  ATK %d", defShow, g_d.atk);
        else snprintf(buf, sizeof(buf), "DEF %d", defShow);
        ShadowTextRef(hdc, view, x + 24, y + 232, buf, RGB(255, 248, 226), g_font16, RGB(10, 8, 6), 2, 2);
        snprintf(buf, sizeof(buf), "%s · 装备 %d/8", c.cn, eqCount);
        TextRightL(hdc, view, x + 302, y + 236, buf, cCream, g_font13);
    }
    else
    {
        ShadowTextRef(hdc, view, x + 24, y + 232, "DEF —", RGB(200, 188, 160), g_font16);
    }

    // Hover detection: skills / equipment slots / bag cell / buttons
    int hoverSkill = MercSkillAt(pmx, pmy);
    int hoverSlot = MercSlotAt(pmx, pmy);
    if (hoverSlot >= 0)
    {
        const bool canHoverSlot = isCur; // only current merc window shows real slots
        if (!canHoverSlot) hoverSlot = -1;
    }

    // ---- 6) 5 skill slots (34x34, x=64+41i, y=260 current / 270 other) ----
    {
        const int sky = y + MercSkillRowY();
        for (int i = 0; i < 5; ++i)
            DrawSkillSlotRef(hdc, view, x + 64 + 41 * i, sky, i, cls, lvShown, hoverSkill == i, dead);
    }

    // ---- 7) 8 equipment slots ----
    const bool dragging = (g_dragFrom != 0) && g_dragMoved;
    int legalMask = 0;
    int baseMask = 0;
    if (dragging && g_dragFrom == 1) baseMask = GmDevMercEquipSlotMaskForItem(g_dragItem);
    else if (!dragging && g_selPage >= 0) baseMask = GmDevMercEquipSlotMaskForItem(g_selItem);
    bool classBad = false;
    if (isCur && baseMask != 0)
    {
        const int dragItemNo = (dragging && g_dragFrom == 1) ? g_dragItem : g_selItem;
        classBad = !MercItemClassAllowed(cls, dragItemNo);
        legalMask = classBad ? 0 : baseMask;
    }
    if (!isCur) legalMask = 0;
    for (int i = 0; i < 8; ++i)
    {
        const MercRect &r = kMercSlotLocal[i];
        int itemNo = isCur ? g_d.eq[i] : 0;
        int st = 0;
        if (isCur && dragging && g_dragFrom == 2 && g_dragSlot == i) st = 3;
        else if (isCur && dragging && g_dragFrom == 1)
        {
            if (legalMask & (1 << i)) st = 1;
            if (hoverSlot == i && !(legalMask & (1 << i))) st = 2;
        }
        else if (isCur && !dragging && g_selPage >= 0)
        {
            if (legalMask & (1 << i)) st = 1;
            if (hoverSlot == i && !(legalMask & (1 << i))) st = 2;
        }
        else if (isCur && hoverSlot == i) st = 4;
        DrawEquipSlotRef(hdc, view, x + r.x, y + r.y, r.w, r.h, i, itemNo, st);
    }

    // ---- 8) mode strip (current class) / short strip for other-class window ----
    if (isCur)
    {
        FillL(view, x + 14, y + 320, 230, 31, RGB(18, 15, 11));
        FillL(view, x + 14, y + 320, 230, 2, RGB(96, 78, 48));
        FillL(view, x + 14, y + 349, 230, 2, RGB(44, 34, 22));
        FillL(view, x + 14, y + 320, 1, 31, RGB(96, 78, 48));
        FillL(view, x + 243, y + 320, 1, 31, RGB(44, 34, 22));
        std::string mt;
        if (anyDead) mt = "已阵亡";
        else mt = std::string("模式：") + ModeCn(g_d.mode);
        TextFontL(hdc, view, x + 132, y + 331, mt, anyDead ? RGB(196, 150, 132) : RGB(236, 220, 184), g_fontTiny);
    }
    else
    {
        FillL(view, x + 14, y + 320, 230, 31, RGB(18, 15, 11));
        FillL(view, x + 14, y + 320, 230, 2, RGB(96, 78, 48));
        FillL(view, x + 14, y + 349, 230, 2, RGB(44, 34, 22));
        TextFontL(hdc, view, x + 28, y + 331, anyDead ? "当前佣兵阵亡 · 先复活" : (sv ? "已保存进度 · 点「雇佣」恢复" : "未雇佣 · 点「雇佣」签约"),
                   RGB(222, 204, 164), g_fontTiny);
    }

    // ---- 9) draw all buttons from BuildClassButtons (single source of hit rects) ----
    bool hoverRevive = false, hoverHire = false;
    std::vector<Button> bs;
    BuildClassButtons(bs);
    for (size_t i = 0; i < bs.size(); ++i)
    {
        const Button &b = bs[i];
        const bool hov = BtnHoverRef(b, pmx, pmy);
        const bool pressed = (g_pressAct == b.act && now < g_pressUntil);
        if (hov && b.act == A_REVIVE) hoverRevive = true;
        if (hov && b.act == A_HIRE) hoverHire = true;
        if (b.act == A_CLOSE)
        {
            if (hov) { FillL(view, b.x - 1, b.y - 1, b.w + 2, 2, RGB(255, 232, 170)); FillL(view, b.x - 1, b.y + b.h - 1, b.w + 2, 2, RGB(255, 232, 170)); FillL(view, b.x - 1, b.y - 1, 2, b.h + 2, RGB(255, 232, 170)); FillL(view, b.x + b.w - 1, b.y - 1, 2, b.h + 2, RGB(255, 232, 170)); }
            continue;
        }
        int modeIcon = -1;
        if (b.act == A_FOLLOW) modeIcon = 0;
        else if (b.act == A_ATTACK) modeIcon = 1;
        else if (b.act == A_HOLD) modeIcon = 2;
        else if (b.act == A_STOP) modeIcon = 3;
        if (b.act == A_REVIVE)
        {
            DrawButtonRef(hdc, view, b.x, b.y, b.w, b.h, "", false, false, hov, pressed, -1, true);
            continue;
        }
        if (b.act == A_HIRE)
        {
            std::string lbl;
            if (g_d.have && sv) lbl = std::string("替换为") + c.cn;
            else if (g_d.have) lbl = std::string("替换为") + c.cn;
            else if (sv) lbl = std::string("雇佣 ") + c.cn + " Lv." + std::to_string(sv->lv);
            else lbl = std::string("雇佣 ") + c.cn;
            DrawButtonRef(hdc, view, b.x, b.y, b.w, b.h, lbl, true, false, hov, pressed, -1, false);
            continue;
        }
        // mode buttons
        const bool isActiveMode = b.active;
        const bool disabled = b.disabled;
        DrawButtonRef(hdc, view, b.x, b.y, b.w, b.h, "", isActiveMode, disabled, hov, pressed, modeIcon, false);
        if (isActiveMode)
        {
            FillL(view, b.x + 2, b.y + b.h - 2, b.w - 4, 2, RGB(255, 214, 120));
        }
    }

    // ---- 10) bag-cell highlights (native inventory at x=960) ----
    if (SMenu[MN_ITEM].bActive)
    {
        const int invX = SMenu[MN_ITEM].x, invY = SMenu[MN_ITEM].y;
        const int curPg = CurBagPage();
        if (g_selPage >= 0 && g_selPage == curPg)
        {
            const int bx = invX + 19 + 35 * g_selCol, by = invY + 210 + 35 * g_selRow;
            FillL(view, bx - 2, by - 2, 36, 2, RGB(255, 232, 170)); FillL(view, bx - 2, by + 32, 36, 2, RGB(255, 232, 170));
            FillL(view, bx - 2, by - 2, 2, 36, RGB(255, 232, 170)); FillL(view, bx + 32, by - 2, 2, 36, RGB(255, 232, 170));
        }
        if (dragging && g_dragFrom == 1 && g_dragPage == curPg)
        {
            const int bx = invX + 19 + 35 * g_dragCol, by = invY + 210 + 35 * g_dragRow;
            FillL(view, bx - 2, by - 2, 36, 2, RGB(255, 214, 120)); FillL(view, bx - 2, by + 32, 36, 2, RGB(255, 214, 120));
            FillL(view, bx - 2, by - 2, 2, 36, RGB(255, 214, 120)); FillL(view, bx + 32, by - 2, 2, 36, RGB(255, 214, 120));
        }
        if (dragging && g_dragFrom == 2)
        {
            for (int r2 = 0; r2 < 3; ++r2)
                for (int c2 = 0; c2 < 8; ++c2)
                {
                    if (BagItemAt(curPg, r2, c2) != 0) continue;
                    const int bx = invX + 19 + 35 * c2, by = invY + 210 + 35 * r2;
                    FillL(view, bx - 1, by - 1, 34, 2, RGB(150, 236, 138)); FillL(view, bx - 1, by + 31, 34, 2, RGB(150, 236, 138));
                    FillL(view, bx - 1, by - 1, 2, 34, RGB(150, 236, 138)); FillL(view, bx + 31, by - 1, 2, 34, RGB(150, 236, 138));
                }
            int bp, br, bc;
            if (BagCellFromScreen(pmx, pmy, bp, br, bc) && BagItemAt(bp, br, bc) != 0)
            {
                const int bx = invX + 19 + 35 * bc, by = invY + 210 + 35 * br;
                FillL(view, bx - 2, by - 2, 36, 2, RGB(255, 84, 66)); FillL(view, bx - 2, by + 32, 36, 2, RGB(255, 84, 66));
                FillL(view, bx - 2, by - 2, 2, 36, RGB(255, 84, 66)); FillL(view, bx + 32, by - 2, 2, 36, RGB(255, 84, 66));
            }
        }
    }

    // ---- 11) drag ghost at cursor ----
    if (dragging)
    {
        const int gx = pmx - 28, gy = pmy - 34;
        FillL(view, gx + 3, gy + 4, 38, 38, RGB(6, 5, 4));
        FillL(view, gx, gy, 38, 38, RGB(198, 170, 112));
        FillL(view, gx + 2, gy + 2, 34, 34, RGB(28, 23, 17));
        GdiFlush();
        PutItemIcon(pmx - 4, pmy - 10, g_dragItem);
        GdiFlush();
        // invalid target marker
        bool bad = false;
        if (g_dragFrom == 1)
        {
            int sl = MercSlotAt(pmx, pmy);
            if (sl >= 0 && !(legalMask & (1 << sl))) bad = true;
        }
        else
        {
            int bp, br, bc;
            if (BagCellFromScreen(pmx, pmy, bp, br, bc) && BagItemAt(bp, br, bc) != 0) bad = true;
            else if (!InRect(pmx, pmy, SMenu[MN_ITEM].x, SMenu[MN_ITEM].y, 327, 359)) bad = true;
        }
        if (bad)
        {
            FillL(view, gx + 26, gy + 22, 16, 16, RGB(150, 34, 26));
            LineRef(hdc, view, gx + 29, gy + 25, gx + 39, gy + 35, RGB(255, 236, 220), 2);
            LineRef(hdc, view, gx + 39, gy + 25, gx + 29, gy + 35, RGB(255, 236, 220), 2);
        }
    }

    // ---- 12) toast / tooltip card (below window, in world area) ----
    {
        std::string l1, l2;
        bool show = false;
        if (dragging)
        {
            if (g_dragFrom == 1)
            {
                char nm[80]; ItemNameStr(g_dragItem, nm, sizeof(nm));
                const int sl = MercSlotAt(pmx, pmy);
                if (classBad)
                {
                    snprintf(buf, sizeof(buf), "× %s 不适用于%s佣兵（职业限定）", nm, c.cn);
                    l1 = buf;
                }
                else if (sl >= 0)
                {
                    if (legalMask & (1 << sl)) { snprintf(buf, sizeof(buf), "%s → %s槽 · 松手装备给佣兵", nm, kEqNames[sl]); l1 = buf; }
                    else { snprintf(buf, sizeof(buf), "× %s 不能放入「%s」槽（绿色为可放槽）", nm, kEqNames[sl]); l1 = buf; }
                }
                else { snprintf(buf, sizeof(buf), "拖到佣兵装备槽松手装备：%s", nm); l1 = buf; }
                show = true;
            }
            else
            {
                int bp, br, bc; const int sl = g_dragSlot;
                if (BagCellFromScreen(pmx, pmy, bp, br, bc))
                {
                    if (BagItemAt(bp, br, bc) == 0) { snprintf(buf, sizeof(buf), "松手卸下 %s → 背包空格", kEqNames[sl]); l1 = buf; }
                    else { snprintf(buf, sizeof(buf), "× 该背包格已有物品，请拖到空格（空包格已亮绿框）"); l1 = buf; }
                }
                else { snprintf(buf, sizeof(buf), "拖到背包空格松手 = 卸下 %s（绿色格可放）", kEqNames[sl]); l1 = buf; }
                show = true;
            }
        }
        else if (g_selPage >= 0 && classBad)
        {
            char nm[80]; ItemNameStr(g_selItem, nm, sizeof(nm));
            snprintf(buf, sizeof(buf), "已选中：%s · 不适用于%s佣兵（职业限定）", nm, c.cn);
            l1 = buf; show = true;
        }
        else if (hoverSkill >= 0)
        {
            const char *st = dead ? "阵亡 · 技能不可用" : (lvShown >= kSkillLv[hoverSkill] ? "已解锁" : "未解锁");
            snprintf(buf, sizeof(buf), "Lv.%d  %s  ·  %s", kSkillLv[hoverSkill], c.skills[hoverSkill], st);
            l1 = buf;
            l2 = c.desc[hoverSkill];
            show = true;
        }
        else if (hoverSlot >= 0 && isCur)
        {
            char nm[80]; const int ino = g_d.eq[hoverSlot];
            if (ino > 0)
            {
                ItemNameStr(ino, nm, sizeof(nm));
                snprintf(buf, sizeof(buf), "%s · %s（拖回背包卸下 / 拖新装备替换）", kEqNames[hoverSlot], nm);
            }
            else snprintf(buf, sizeof(buf), "%s槽 · 空（从右侧背包拖入装备）", kEqNames[hoverSlot]);
            l1 = buf; show = true;
        }
        else if (hoverRevive)
        {
            l1 = "复活佣兵（仅阵亡时出现）";
            l2 = "需在医院附近；也可找医院 NPC 治疗/复活（费用 0）";
            show = true;
        }
        else if (hoverHire)
        {
            l1 = sv ? (std::string("雇佣 ") + c.cn + "（恢复已保存 Lv." + std::to_string(sv->lv) + "）") : (std::string("雇佣 ") + c.cn);
            l2 = "需在对应酒吧 NPC 附近；已雇佣其他职业时会自动替换并归档旧进度";
            show = true;
        }
        else
        {
            if (g_statusUntil != 0 && now > g_statusUntil) { g_status.clear(); g_statusUntil = 0; }
            std::string st = g_status;
            if (st.empty())
            {
                if (anyDead) st = "阵亡 · 请到医院复活";
                else if (!isCur) st = sv ? "已保存进度 · 点击「雇佣」恢复" : "点击「雇佣」签约（需在酒吧附近）";
                else st = "拖拽背包装备到槽位 · 悬停技能查看说明";
            }
            l1 = st; show = true;
        }
        if (show && !l1.empty())
        {
            const int tx = x + 32;
            int ty = y + 368;
            TipCardRef(hdc, view, tx, ty, l1, l2);
        }
    }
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
// task-161 / task-169: compact left-lower HUD (152x42 @ 8,351; user red box).
// 34x34 2001 key-art bust face crop + red HP bar + class-colour energy bar +
// tiny "/merc help" (the ONLY text).  Dead: grey face + red X badge + empty red
// HP bar + grey energy.  Hidden when not hired / merc window open / native
// status-attribute window open / GM overlays.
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
    const bool dead = (g_d.state == "dead");
    const bool hoverPort = HudPortraitHit((int)g_pointMouse.x, (int)g_pointMouse.y);
    const int x = kHudX, y = kHudY, w = kHudW, h = kHudH;

    // gold-bevelled compact plate (original red/gold HUD, no modern flat card)
    FillL(view, x + 3, y + 4, w + 1, h + 1, RGB(6, 5, 4));
    FillL(view, x, y, w, h, RGB(38, 30, 20));
    FillL(view, x + 1, y + 1, w - 2, h - 2, RGB(146, 118, 72));
    FillL(view, x + 1, y + 1, w - 2, 2, hoverPort ? RGB(255, 236, 180) : RGB(232, 204, 146));
    FillL(view, x + 1, y + 1, 2, h - 2, hoverPort ? RGB(255, 236, 180) : RGB(212, 182, 122));
    FillL(view, x + 1, y + h - 3, w - 2, 2, RGB(76, 58, 36));
    FillL(view, x + w - 3, y + 1, 2, h - 2, RGB(76, 58, 36));
    FillL(view, x + 3, y + 3, w - 6, h - 6, RGB(34, 27, 19));
    FillL(view, x + 3, y + 3, w - 6, 1, RGB(20, 16, 12));
    FillL(view, x + 3, y + h - 4, w - 6, 1, RGB(62, 50, 32));

    // avatar well (red lacquer + gold frame) with 2001 key-art face crop
    const int ax = kHudPortX, ay = kHudPortY, aw = kHudPortW, ah = kHudPortH;
    FillL(view, ax - 2, ay - 2, aw + 4, ah + 4, hoverPort ? RGB(255, 232, 170) : RGB(196, 166, 108));
    FillL(view, ax - 1, ay - 1, aw + 2, ah + 2, RGB(72, 28, 22));
    FillL(view, ax - 1, ay - 1, aw + 2, 2, RGB(128, 56, 38));
    if (!BlitBustRef(cls, ax, ay, aw, ah, 48, 30, 120, 102, dead ? 62 : 0))
    {
        FillL(view, ax, ay, aw, ah, RGB(58, 34, 24));
        TextCenteredL(hdc, view, ax, ay, aw, ah, kEmblems[cls], kClsAccent2[cls], g_font16);
    }
    // gem at avatar lower-right (class colour; grey when dead)
    CircleL(view, ax + aw - 11, ay + ah - 11, 11, 11, dead ? RGB(104, 92, 78) : RGB(240, 156, 52), RGB(255, 226, 150));
    FillL(view, ax + aw - 8, ay + ah - 9, 3, 3, dead ? RGB(150, 138, 120) : RGB(255, 238, 190));
    if (dead)
    {
        // red lacquer X seal on the (grey) face
        const int bx = ax + aw - 16, by = ay + 1;
        CircleL(view, bx, by, 15, 15, RGB(126, 30, 24), RGB(252, 150, 124));
        LineRef(hdc, view, bx + 4, by + 4, bx + 11, by + 11, RGB(255, 236, 220), 2);
        LineRef(hdc, view, bx + 11, by + 4, bx + 4, by + 11, RGB(255, 236, 220), 2);
    }

    // HP bar (red) + class energy bar (colour); thin, no numbers / names
    int hpPct = 0;
    if (!dead && g_d.maxhp > 0)
    {
        const int hp = g_d.hp < 0 ? 0 : g_d.hp;
        hpPct = (hp * 100 + g_d.maxhp / 2) / g_d.maxhp;
        if (hpPct > 100) hpPct = 100;
    }
    GaugeBarRef(view, kHudBarX, y + 5, kHudBarW, 9, dead ? 0 : hpPct,
                dead ? RGB(150, 52, 42) : RGB(216, 64, 42));
    int en = g_d.energy;
    if (en < 0) en = 0;
    if (en > 100) en = 100;
    GaugeBarRef(view, kHudBarX, y + 17, kHudBarW, 7, en, dead ? RGB(104, 92, 78) : kClsAccent2[cls]);

    // the ONLY text on the HUD
    TextCenteredL(hdc, view, kHudBarX, y + 27, kHudBarW, 14, "/merc help",
                  hoverPort ? RGB(255, 238, 188) : RGB(232, 214, 176), g_fontMini);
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
            SetStatus(g_win == MW_CLASS ? ""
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
            g_statusUntil = 0;
            g_equipReqUntil = 0; g_swallowUp = false;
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
    ResetMercInteraction(); g_statusUntil = 0;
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
    ResetMercInteraction(); g_statusUntil = 0;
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
    ResetMercInteraction(); g_statusUntil = 0;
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
    ResetMercInteraction();
    g_statusUntil = 0;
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
                    GmDevMercOpenClass(g_d.cls); // compact reference-layout merc window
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
#ifdef GM_DEV_BUILD
    // F9 / F10 / teleport overlays own the mouse & keys while shown.
    if (g_win == MW_CLASS && (GmDevPanelVisible() || GmDevMapActive() || GmDevTeleportVisible())) return false;
#endif
    // ---- task-169/161: NON-MODAL compact mercenary window + bag drag/click ----
    // Only the mercenary window rect and the native inventory bag cells (while
    // the merc window is open) are consumed.  Right-clicks and every other click
    // pass through to the native inventory / status / world; closing the window
    // restores the native left-click pickup behaviour untouched.
    if (g_win == MW_CLASS)
    {
        int mx, my;
        MercWinRect(mx, my);
        const bool inMerc = InRect(lx, ly, mx, my, kMercW, kMercH);
        int bp = -1, br = -1, bc = -1;
        const bool inBag = SMenu[MN_ITEM].bActive && BagCellFromScreen(lx, ly, bp, br, bc);
        const DWORD now = timeGetTime();
        switch (message)
        {
        case WM_MOUSEMOVE:
        {
            if (g_dragFrom != 0)
            {
                if (!g_dragMoved)
                {
                    const int dx = lx - g_dragDownX, dy = ly - g_dragDownY;
                    if (dx > 5 || dx < -5 || dy > 5 || dy < -5) g_dragMoved = true;
                }
                g_hoverAct = 0;
                return true;
            }
            if (g_slotPress >= 0)
            {
                const int dx = lx - g_slotPressX, dy = ly - g_slotPressY;
                if (dx > 5 || dx < -5 || dy > 5 || dy < -5)
                {
                    const int i = g_slotPress;
                    if (i >= 0 && i < 8 && g_d.eq[i] > 0 && g_d.have && g_d.state == "active")
                    {
                        g_dragFrom = 2; g_dragSlot = i; g_dragItem = g_d.eq[i];
                        g_dragDownX = g_slotPressX; g_dragDownY = g_slotPressY; g_dragMoved = true;
                    }
                    g_slotPress = -1;
                    g_hoverAct = 0;
                    return true;
                }
            }
            if (inMerc)
            {
                g_hoverAct = 0;
                std::vector<Button> bs;
                BuildClassButtons(bs);
                for (size_t i = 0; i < bs.size(); ++i)
                    if (BtnHoverRef(bs[i], lx, ly)) { g_hoverAct = bs[i].act; break; }
                return true;
            }
            g_hoverAct = 0;
            return false;
        }
        case WM_LBUTTONDOWN:
        {
            if (inMerc)
            {
                std::vector<Button> bs;
                BuildClassButtons(bs);
                for (size_t i = 0; i < bs.size(); ++i)
                    if (BtnHoverRef(bs[i], lx, ly))
                    {
                        g_pressAct = bs[i].act;
                        g_pressUntil = now + 1500;
                        g_slotPress = -1;
                        return true;
                    }
                const int sl = MercSlotAt(lx, ly);
                if (sl >= 0)
                {
                    if (!(g_d.have && g_d.state == "active"))
                    {
                        SetStatus("佣兵未出战或已阵亡，无法更换装备。");
                        g_statusUntil = now + 3000;
                        return true;
                    }
                    if (g_selPage >= 0)
                    {
                        const int mask = GmDevMercEquipSlotMaskForItem(g_selItem);
                        const bool clsOk = MercItemClassAllowed(g_d.cls, g_selItem);
                        if (clsOk && (mask & (1 << sl)))
                        {
                            if (now >= g_equipReqUntil)
                            {
                                if (GmDevMercEquipToSlot(g_selPage, g_selRow, g_selCol, sl + 1))
                                { g_selPage = -1; g_selItem = 0; g_equipReqUntil = now + 1200; }
                            }
                        }
                        else if ((mask & (1 << sl)) && !clsOk)
                        {
                            SetStatus("该装备不适用于%s佣兵（职业限定）。", kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1].cn);
                            g_statusUntil = now + 3000;
                        }
                        else
                        {
                            SetStatus("该物品不能放入「%s」槽。", kEqNames[sl]);
                            g_statusUntil = now + 3000;
                        }
                        return true;
                    }
                    if (g_d.eq[sl] > 0)
                    {
                        g_slotPress = sl; g_slotPressX = lx; g_slotPressY = ly;
                        return true;
                    }
                    return true;
                }
                return true; // inside merc window: never leak to world
            }
            if (inBag)
            {
                const int itemNo = BagItemAt(bp, br, bc);
                if (itemNo > 0)
                {
                    // consume LMB down so the native code does NOT pick the item
                    // to HAND (SendMoveItem INV->HAND); our own drag/select state
                    // sends EQUIP directly and only after the server accepts.
                    g_dragFrom = 1; g_dragPage = bp; g_dragRow = br; g_dragCol = bc;
                    g_dragItem = itemNo; g_dragDownX = lx; g_dragDownY = ly; g_dragMoved = false;
                    g_dragSlot = -1; g_slotPress = -1;
                    return true;
                }
                if (g_selPage >= 0) { g_selPage = -1; g_selItem = 0; return true; }
                return false;
            }
            if (g_selPage >= 0) { g_selPage = -1; g_selItem = 0; } // click elsewhere cancels selection (pass through)
            return false;
        }
        case WM_LBUTTONUP:
        {
            if (g_swallowUp)
            {
                // trailing up of a double-click: never leak it to the native code
                g_swallowUp = false; g_dragFrom = 0; g_dragMoved = false; g_dragSlot = -1; g_slotPress = -1;
                return true;
            }
            if (g_pressAct != A_NONE)
            {
                const int want = g_pressAct;
                g_pressAct = 0;
                bool hit = false;
                if (inMerc)
                {
                    std::vector<Button> bs;
                    BuildClassButtons(bs);
                    for (size_t i = 0; i < bs.size(); ++i)
                        if (!bs[i].disabled && bs[i].act == want && InRect(lx, ly, bs[i].x, bs[i].y, bs[i].w, bs[i].h))
                        { hit = true; break; }
                }
                if (hit) OnAction(want);
                return true;
            }
            if (g_dragFrom != 0)
            {
                const int from = g_dragFrom;
                const bool moved = g_dragMoved;
                if (from == 1)
                {
                    if (moved)
                    {
                        const int sl = MercSlotAt(lx, ly);
                        const int mask = GmDevMercEquipSlotMaskForItem(g_dragItem);
                        const bool clsOk = MercItemClassAllowed(g_d.cls, g_dragItem);
                        if (sl >= 0 && clsOk && (mask & (1 << sl)))
                        {
                            if (now >= g_equipReqUntil)
                            {
                                if (GmDevMercEquipToSlot(g_dragPage, g_dragRow, g_dragCol, sl + 1))
                                { g_selPage = -1; g_selItem = 0; g_equipReqUntil = now + 1200; }
                            }
                        }
                        else if (sl >= 0 && (mask & (1 << sl)) && !clsOk)
                        {
                            SetStatus("该装备不适用于%s佣兵（职业限定）。", kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1].cn);
                            g_statusUntil = now + 3000;
                        }
                        else if (sl >= 0)
                        {
                            SetStatus("该物品不能放入「%s」槽。", kEqNames[sl]);
                            g_statusUntil = now + 3000;
                        }
                        // dropped on empty bag / world / outside: cancel silently
                    }
                    else
                    {
                        // simple click on a bag item = select for click-to-slot
                        if (g_selPage == g_dragPage && g_selRow == g_dragRow && g_selCol == g_dragCol)
                        { g_selPage = -1; g_selItem = 0; }
                        else
                        {
                            g_selPage = g_dragPage; g_selRow = g_dragRow; g_selCol = g_dragCol; g_selItem = g_dragItem;
                            SetStatus("已选中物品：点击绿色佣兵槽装备，或直接拖到槽位。");
                            g_statusUntil = now + 3000;
                        }
                    }
                    g_dragFrom = 0; g_dragMoved = false; g_dragSlot = -1;
                    return true;
                }
                if (from == 2)
                {
                    int sp = -1, sr = -1, sc = -1;
                    if (moved && BagCellFromScreen(lx, ly, sp, sr, sc))
                    {
                        if (BagItemAt(sp, sr, sc) == 0)
                        {
                            if (now >= g_equipReqUntil)
                            {
                                if (GmDevMercUnequipToBag(g_dragSlot + 1, sp, sr, sc)) g_equipReqUntil = now + 1200;
                            }
                        }
                        else
                        {
                            SetStatus("该背包格已有物品，请拖到空格（空包格已亮绿框）。");
                            g_statusUntil = now + 3000;
                        }
                    }
                    g_dragFrom = 0; g_dragMoved = false; g_dragSlot = -1;
                    return true;
                }
                g_dragFrom = 0; g_dragMoved = false; g_dragSlot = -1;
                return true;
            }
            if (g_slotPress >= 0)
            {
                const int sl = g_slotPress;
                g_slotPress = -1;
                if (g_d.have && g_d.state == "active" && sl >= 0 && sl < 8 && g_d.eq[sl] > 0)
                {
                    if (now >= g_equipReqUntil) { GmDevMercUnequipSlot(sl + 1, CurBagPage()); g_equipReqUntil = now + 1200; }
                }
                return true;
            }
            return inMerc;
        }
        case WM_LBUTTONDBLCLK:
        {
            if (inMerc)
            {
                const int sl = MercSlotAt(lx, ly);
                if (sl >= 0 && g_d.have && g_d.state == "active" && g_d.eq[sl] > 0)
                {
                    // first click's UNEQUIP is already in flight; ignore duplicate
                    if (now >= g_equipReqUntil) { GmDevMercUnequipSlot(sl + 1, CurBagPage()); g_equipReqUntil = now + 1200; }
                    return true;
                }
                return true; // buttons: click already handled on down/up
            }
            if (inBag)
            {
                const int itemNo = BagItemAt(bp, br, bc);
                if (itemNo > 0)
                {
                    // double-click a bag equipment item: auto-pick the first legal
                    // empty slot (accessories eq7->eq8->eq7 replace; server rule)
                    if (now >= g_equipReqUntil)
                    {
                        const int clsNow = (g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1;
                        if (!MercItemClassAllowed(clsNow, itemNo))
                        {
                            SetStatus("该装备不适用于%s佣兵（职业限定）。", kClasses[clsNow].cn);
                            g_statusUntil = now + 3000;
                        }
                        else if (GmDevMercEquipSlotMaskForItem(itemNo) == 0)
                        {
                            SetStatus("该物品不能装备给佣兵。");
                            g_statusUntil = now + 3000;
                        }
                        else
                        {
                            GmDevMercEquipFromBag(bp, br, bc);
                            g_equipReqUntil = now + 1200;
                        }
                    }
                    g_selPage = -1; g_selItem = 0; g_dragFrom = 0; g_dragMoved = false;
                    g_swallowUp = true;
                    return true;
                }
            }
            return false;
        }
        case WM_RBUTTONDOWN:
        case WM_RBUTTONUP:
        case WM_RBUTTONDBLCLK:
        {
            // Shift+Right-click outside the merc window remains the third equip
            // entry (task-170 helper in Menu.cpp): always pass it to the native
            // handler, even when a bag item is selected.
            if (!inMerc && (GetKeyState(VK_SHIFT) & 0x8000) != 0)
            {
                g_selPage = -1; g_selItem = 0;
                return false;
            }
            if (g_dragFrom != 0 || g_selPage >= 0 || g_slotPress >= 0)
            {
                if (message == WM_RBUTTONDOWN) ResetMercInteraction();
                return true;
            }
            // right-click inside the merc window is consumed; outside passes to
            // the native inventory (unmodified right-click / task-170 Shift+right)
            return inMerc;
        }
        default:
            return false;
        }
    }
    if (g_win == MW_HOSPITAL)
    {
        std::vector<Button> bs;
        BuildHospitalButtons(bs);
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
    // ---- GM three-in-one panel (MW_GM): unchanged modal debug panel ----
    switch (message)
    {
    case WM_MOUSEMOVE:
        return true;
    case WM_LBUTTONDOWN:
    {
        if (InRect(lx, ly, kPX, kPY, kPW, kPH))
        {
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
#ifdef GM_DEV_BUILD
    if (GmDevPanelVisible() || GmDevMapActive() || GmDevTeleportVisible()) return false;
#endif
    if (wParam == VK_ESCAPE && (lParam & (1L << 30)) == 0)
    {
        if (g_win == MW_CLASS && (g_dragFrom != 0 || g_selPage >= 0 || g_slotPress >= 0))
        {
            ResetMercInteraction();
            g_pressAct = 0;
            return true; // first Esc cancels drag / selection, second closes
        }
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
