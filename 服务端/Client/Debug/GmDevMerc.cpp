// GmDevMerc.cpp -- GM_DEV_BUILD only: task-113 (M1) mercenary bar / panel / hospital UI.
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
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include "GmDevMerc.h"
#include "GmDevClient.h"
#include "GmDevConfig.h"
#include "dragon.h"
#include "map.h"
#include "Char.h"
#include "WideStartUi.h"
#include "RGB565Target.h"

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

const char *kEqNames[8] = {"武器", "副手", "头盔", "铠甲", "项链", "鞋子", "饰品1", "饰品2"};

struct MercDetail
{
    bool have = false;
    int cls = 0, lv = 0, exp = 0, need = 0, hp = 0, maxhp = 0, energy = 100, ownerCharId = 0;
    std::string name, state, mode;
    int eq[8] = {0, 0, 0, 0, 0, 0, 0, 0};
};

enum
{
    A_NONE = 0, A_HIRE, A_CLOSE, A_FOLLOW, A_HOLD, A_STOP, A_DISMISS, A_REFRESH, A_REVIVE
};

struct Button
{
    int x, y, w, h, act;
    std::string label;
    bool active;
};

bool g_visible = false;
MercDetail g_d;
int g_selectedClass = 1;
std::string g_status;
DWORD g_lastRefresh = 0;
bool g_confirmDismiss = false;
DWORD g_confirmUntil = 0;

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
        else if (k == "energy") g_d.energy = atoi(v.c_str());
        else if (k == "owner_char_id") g_d.ownerCharId = atoi(v.c_str());
        else if (k == "state") g_d.state = v;
        else if (k == "mode") g_d.mode = v;
        else if (k == "eq") sscanf(v.c_str(), "%d,%d,%d,%d,%d,%d,%d,%d",
                                   &g_d.eq[0], &g_d.eq[1], &g_d.eq[2], &g_d.eq[3],
                                   &g_d.eq[4], &g_d.eq[5], &g_d.eq[6], &g_d.eq[7]);
    }
    g_d.have = !g_d.name.empty() || g_d.cls > 0;
}

void Refresh(bool reportError)
{
    if (!Hero || !Hero->name[0]) return;
    std::string payload, err;
    if (!MercRequest(std::string("DETAIL ") + Hero->name, payload, err))
    {
        g_d = MercDetail();
        if (reportError) SetStatus("刷新失败: %s", err.c_str());
        return;
    }
    ParseDetail(payload);
}

void MercRun(const char *cmd, const char *rest)
{
    if (!Hero || !Hero->name[0]) return;
    std::string args = std::string(cmd) + " " + Hero->name;
    if (rest && rest[0]) { args += " "; args += rest; }
    std::string payload, err;
    const bool ok = MercRequest(args, payload, err);
    Refresh(false);
    if (ok) SetStatus("%s", payload.c_str());
    else SetStatus("失败: %s", err.c_str());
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
    return "跟随";
}

void BuildButtons(std::vector<Button> &out)
{
    Button b;
    b = Button(); b.x = kPX + kPW - 66; b.y = kPY + 7; b.w = 54; b.h = 24; b.act = A_CLOSE; b.label = "关闭"; b.active = false;
    out.push_back(b);

    b = Button(); b.x = kLeftX; b.y = 620; b.w = 236; b.h = 34; b.act = A_HIRE; b.active = true;
    b.label = std::string("雇佣所选职业：") + kClasses[g_selectedClass].cn;
    out.push_back(b);

    if (g_d.have)
    {
        b = Button(); b.x = kRightX; b.y = 428; b.w = 82; b.h = 32; b.act = A_FOLLOW; b.label = "跟随"; b.active = (g_d.mode == "follow");
        out.push_back(b);
        b = Button(); b.x = kRightX + 88; b.y = 428; b.w = 82; b.h = 32; b.act = A_HOLD; b.label = "停留"; b.active = (g_d.mode == "hold");
        out.push_back(b);
        b = Button(); b.x = kRightX + 176; b.y = 428; b.w = 82; b.h = 32; b.act = A_STOP; b.label = "停手"; b.active = (g_d.mode == "stop");
        out.push_back(b);
        b = Button(); b.x = kRightX + 264; b.y = 428; b.w = 94; b.h = 32; b.act = A_DISMISS; b.active = false;
        b.label = (g_confirmDismiss && timeGetTime() < g_confirmUntil) ? "确认解雇?" : "解雇";
        out.push_back(b);
        b = Button(); b.x = kRightX + 364; b.y = 428; b.w = 82; b.h = 32; b.act = A_REFRESH; b.label = "刷新"; b.active = false;
        out.push_back(b);

        if (g_d.state == "dead")
        {
            b = Button(); b.x = kRightX; b.y = 548; b.w = 220; b.h = 34; b.act = A_REVIVE; b.active = true;
            b.label = "复活佣兵（医院 · 费用 0）";
            out.push_back(b);
        }
    }
}

void OnAction(int act)
{
    switch (act)
    {
    case A_CLOSE:
        GmDevMercClose();
        return;
    case A_HIRE:
        SetStatus("正在雇佣 %s ...", kClasses[g_selectedClass].cn);
        MercRun("HIRE", kClasses[g_selectedClass].ascii);
        return;
    // task-118: tag panel-originated mode changes so the server audit can tell
    // them apart from admin-console tests (by=ui vs by=admin).
    case A_FOLLOW: MercRun("MODE", "follow ui"); return;
    case A_HOLD: MercRun("MODE", "hold ui"); return;
    case A_STOP: MercRun("MODE", "stop ui"); return;
    case A_REFRESH:
        Refresh(true);
        if (!g_status.empty() && g_status.find("刷新失败") == std::string::npos) SetStatus("已刷新佣兵数据。");
        return;
    case A_REVIVE:
        SetStatus("正在请求医院复活 ...");
        MercRun("REVIVE", NULL);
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
int g_fontHeight = 0;

void EnsureFonts(int viewHeight)
{
    int fh = -(14 * viewHeight / 720);
    if (fh > -11) fh = -11;
    if (g_fontHeight == fh && g_fontNormal && g_fontBold) return;
    if (g_fontNormal) { DeleteObject(g_fontNormal); g_fontNormal = NULL; }
    if (g_fontBold) { DeleteObject(g_fontBold); g_fontBold = NULL; }
    g_fontHeight = fh;
    g_fontNormal = CreateFontA(fh, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, DEFAULT_QUALITY,
        DEFAULT_PITCH | FF_SWISS, "Microsoft YaHei");
    g_fontBold = CreateFontA(fh, 0, 0, 0, FW_BOLD, FALSE, FALSE, FALSE,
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

void Render()
{
    if (!g_visible || !Hero || !Hero->name[0]) return;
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
            TextL(hdc, view, kLeftX + 12, y + 80, "点击此卡选择职业", cMuted, false);
    }

    // ---------- right: mercenary panel + hospital ----------
    TextL(hdc, view, kRightX, 78, "【佣兵面板】", cGold, true);
    if (!g_d.have)
    {
        TextL(hdc, view, kRightX, 108, "尚未雇佣佣兵。", cText, true);
        TextL(hdc, view, kRightX, 136, "① 在左侧点选职业，再点「雇佣所选职业」；需站在酒吧 NPC 附近。", cText, false);
        TextL(hdc, view, kRightX, 160, "② 每角色同时只能有 1 个佣兵；已阵亡未复活也占名额。", cText, false);
        TextL(hdc, view, kRightX, 184, "③ 阵亡后到医院 NPC（#79）附近，在本面板复活。", cText, false);
        TextL(hdc, view, kRightX, 208, "聊天命令：/merc hire|status|dismiss|revive|follow|hold|stop", cMuted, false);
        TextL(hdc, view, kRightX, 232, "本面板只读展示；所有操作由服务端校验后生效。", cMuted, false);
    }
    else
    {
        const ClassUi &c = kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1];
        char buf[300];
        snprintf(buf, sizeof(buf), "%s佣兵  %s  Lv.%d   %s", c.cn, g_d.name.c_str(), g_d.lv, StateCn(g_d.state));
        TextL(hdc, view, kRightX, 104, buf, cGold, true);

        snprintf(buf, sizeof(buf), "HP %d / %d", g_d.hp, g_d.maxhp);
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

        TextL(hdc, view, kRightX, 362, "装备（8 槽查看；M1 未开放穿脱/更换）", cGold, true);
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
        TextL(hdc, view, kRightX, 530, "阵亡后在此复活；阵亡期间仍占用唯一名额。", cMuted, false);
        TextL(hdc, view, kRightX, 552, "M1 说明：精力每秒 +5；冷却/消耗/效果见技能行与 [Merc] 提示。", cMuted, false);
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

} // namespace

// ---------------------------------------------------------------------------
// public API
// ---------------------------------------------------------------------------

void GmDevMercOpen()
{
    if (!Hero || !Hero->name[0]) return;
    g_visible = true;
    g_confirmDismiss = false;
    EnsureFonts(720);
    Refresh(false);
    if (g_d.have)
        SetStatus("已打开佣兵面板：%s Lv.%d；可切换模式/解雇；阵亡请到医院复活。", kClasses[(g_d.cls >= 1 && g_d.cls <= 4) ? g_d.cls : 1].cn, g_d.lv);
    else
        SetStatus("尚未雇佣：在左侧选择职业，站到酒吧 NPC #76 附近后点击「雇佣所选职业」。");
    g_lastRefresh = timeGetTime();
}

void GmDevMercClose()
{
    g_visible = false;
    g_confirmDismiss = false;
}

bool GmDevMercVisible()
{
    return g_visible;
}

bool GmDevMercMouse(UINT message, int lx, int ly)
{
    if (!g_visible || !Hero) return false;
    switch (message)
    {
    case WM_MOUSEMOVE:
        return true;
    case WM_LBUTTONDOWN:
    {
        if (InRect(lx, ly, kPX, kPY, kPW, kPH))
        {
            // class cards
            for (int i = 1; i <= 4; ++i)
            {
                const int y = kCardY0 + (i - 1) * kCardStep;
                if (InRect(lx, ly, kLeftX, y, kLeftW, kCardH))
                {
                    g_selectedClass = i;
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
    // Test/QA hook (GM_DEV_BUILD only): DR_MERC_UI=1 opens the panel once as soon as
    // the character is in the world, without requiring synthetic chat input.  The
    // normal player entry remains "/merc ui" in the chat input (see Chat.cpp).
    static bool autoTried = false;
    if (!autoTried)
    {
        const char *autoOpen = getenv("DR_MERC_UI");
        if (autoOpen && autoOpen[0] == '1' && Hero && Hero->name[0])
        {
            autoTried = true;
            GmDevMercOpen();
        }
    }
    if (!g_visible) return;
    if (!Hero || !Hero->name[0]) { GmDevMercClose(); return; }
    const DWORD now = timeGetTime();
    if (now - g_lastRefresh >= 2000)
    {
        g_lastRefresh = now;
        Refresh(false);
    }
}

void GmDevMercRender()
{
    Render();
}

#endif // GM_DEV_BUILD
