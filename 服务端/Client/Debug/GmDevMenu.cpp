// GmDevMenu.cpp -- GM_DEV_BUILD only: new top-level Chinese GM menu.
// M1 exposes only read-only status / self-test / open folder / about.  Every
// editing item is GRAYED in gm_dev_menu.rc; this file never calls the legacy
// SystemMenuProcess and never sends legacy CMD_* packets.
#include "stdafx.h"

#ifdef GM_DEV_BUILD

#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>
#include "resource.h"
#include "dragon.h"
#include "map.h"
#include "Char.h"
#include "GmDevConfig.h"
#include "GmDevClient.h"
#include "GmDevMenu.h"
#include "GmDevPanel.h"
#include "GmDevSelf.h"
#include "GmDevMap.h"
#include "GmDevVisual.h"
#include "GmDevTeleport.h"
#include "GmDevMerc.h"
extern void GmDevScheduleFocusRestore();

namespace {

std::string g_lastSummary = "未自检";

std::string ExePath()
{
    char path[MAX_PATH] = {0};
    DWORD n = GetModuleFileNameA(NULL, path, MAX_PATH);
    if (n == 0 || n >= MAX_PATH) return std::string();
    return std::string(path, (size_t)n);
}

bool FileExists(const std::string &path)
{
    DWORD a = GetFileAttributesA(path.c_str());
    return (a != INVALID_FILE_ATTRIBUTES) && ((a & FILE_ATTRIBUTE_DIRECTORY) == 0);
}

bool DirExists(const std::string &path)
{
    DWORD a = GetFileAttributesA(path.c_str());
    return (a != INVALID_FILE_ATTRIBUTES) && ((a & FILE_ATTRIBUTE_DIRECTORY) != 0);
}

void ShowInfo(const std::string &title, const std::string &text)
{
    int gmdev_mb = MessageBoxA(g_hwndMain ? g_hwndMain : NULL, text.c_str(), title.c_str(), MB_OK | MB_ICONINFORMATION);
    (void)gmdev_mb;
    // M1-fix2: the modal box leaves the game window inactive and keyboard focus
    // on the main window; restore now and retry via timer while the owner is
    // re-enabled / after a caller re-foregrounds the main window.
    GmDevScheduleFocusRestore();
}

std::string CurrentMapDisplay()
{
    if (MapName[0]) return std::string(MapName);
    return std::string("-");
}

std::string CurrentHeroDisplay()
{
    if (Hero && Hero->name[0]) return std::string(Hero->name);
    return std::string("未登录");
}

void OpenFolder(const std::string &path, const char *what)
{
    if (path.empty() || !DirExists(path))
    {
        ShowInfo("打开目录", std::string(what) + "不存在：\n" + path);
        return;
    }
    HINSTANCE r = ShellExecuteA(g_hwndMain ? g_hwndMain : NULL, "open", path.c_str(), NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32)
    {
        ShowInfo("打开目录", std::string("无法打开") + what + "：\n" + path);
    }
}

void ShowAbout()
{
    const GmDevConfig &cfg = GmDevGetConfig();
    std::string t;
    char buf[512];
    t += "GM 开发客户端（M2.1 面板）\n";
    t += "构建：GM_DEV_BUILD\r\n";
    t += "程序：" + ExePath() + "\r\n";
    t += "配置：";
    t += cfg.configPath;
    t += cfg.loaded ? "（已加载）" : "（未找到）";
    t += "\r\n";
    sprintf(buf, "enable_menu=%d  gm_enabled=%d  gamemakemode=%d  gm_mode_default=%d\r\n", cfg.enableMenu ? 1 : 0, cfg.gmEnabled ? 1 : 0, cfg.gamemakemode ? 1 : 0, cfg.gmModeDefault ? 1 : 0);
    t += buf;
    t += "令牌：" + std::string(cfg.hasToken ? "gm-token.txt 有效（已隐藏，不显示内容）" : "无效/缺失") + "\r\n";
    sprintf(buf, "GM 管理口：%d 个（127.0.0.1）\r\n", (int)cfg.adminPorts.size());
    t += buf;
    t += "M2.1：进入世界后 F9 打开游戏内 GM 面板；GM 模式默认开启（token-HMAC 自操作）。\r\n";
    t += "M2.2–M2.4 功能在面板内为占位项；顶部 GM 菜单仅保留入口/状态/自检/关于。\r\n";
    ShowInfo("关于 GM 客户端", t);
}

void ShowStatus(bool selfTest)
{
    const GmDevConfig &cfg = GmDevGetConfig();
    std::vector<GmPortProbe> probes;
    std::string mapNow = CurrentMapDisplay();
    int curPort = 0;
    if (MapName[0]) curPort = GmDevFindPortForMap(MapName);

    if (cfg.loaded && cfg.gmEnabled && cfg.hasToken && cfg.adminHostValid && !cfg.adminPorts.empty())
    {
        GmDevProbeAll(selfTest, probes);
    }

    int okCount = 0;
    for (size_t i = 0; i < probes.size(); ++i) if (probes[i].pingOk) okCount++;

    if (!cfg.gmEnabled) g_lastSummary = "GM 未启用";
    else if (!cfg.hasToken) g_lastSummary = "无有效令牌";
    else if (!cfg.adminHostValid) g_lastSummary = "admin_host 非 127.0.0.1";
    else if (probes.empty()) g_lastSummary = (cfg.adminPorts.empty() ? "未配置管理口" : "未连接 0/" + std::to_string((int)cfg.adminPorts.size()));
    else if (okCount == 0) g_lastSummary = "未连接 0/" + std::to_string((int)probes.size());
    else g_lastSummary = "已连接 " + std::to_string(okCount) + "/" + std::to_string((int)probes.size());

    std::string t;
    char buf[1024];
    t += selfTest ? "GM 通道自检（只读）\r\n" : "GM 客户端状态\r\n";
    t += "--------------------------------\r\n";
    t += "构建：GM_DEV_BUILD（M1 壳 + M2.1 面板）\r\n";
    if (cfg.loaded)
    {
        sprintf(buf, "配置：gm-dev.txt 已加载（enable_menu=%d, gm_enabled=%d, gamemakemode=%d, gm_mode_default=%d）\r\n", cfg.enableMenu ? 1 : 0, cfg.gmEnabled ? 1 : 0, cfg.gamemakemode ? 1 : 0, cfg.gmModeDefault ? 1 : 0);
        t += buf;
    }
    else
    {
        t += "配置：未找到 gm-dev.txt（GM 菜单不应显示；请通过启动器启动）\r\n";
    }
    if (!cfg.hasToken)
        t += "令牌：无效/缺失（" + cfg.tokenError + "）\r\n";
    else
    {
        t += "令牌：gm-token.txt 有效（已隐藏，不显示内容）\r\n";
    }
    t += "operator：" + cfg.operatorName + "    admin_host：" + cfg.adminHost + "\r\n";
    t += "当前角色：" + CurrentHeroDisplay() + "\r\n";
    t += "当前地图：" + mapNow + "\r\n";
    if (curPort > 0)
        t += "当前地图管理口：" + std::to_string(curPort) + "\r\n";
    else
        t += "当前地图管理口：未在 gm_admin_map_ports 中匹配\r\n";
    {
        const GmDevSelfSnapshot &self = GmDevSelfGet();
        snprintf(buf, sizeof(buf), "GM 模式：%s（审计号 #%u）\r\n", GmDevSelfStateText(), self.auditSeq);
        t += buf;
        if (self.lastResult != 0 || self.detail[0])
        {
            t += "自操作回执：" + std::string(GmDevSelfResultName(self.lastResult)) + "  " + self.detail + "\r\n";
        }
        else
        {
            t += "自操作回执：尚无（旧服务端可能不回包；回执超时会显示未确认）\r\n";
        }
    }
    t += "预览：0 项（M1 无预览能力；“还原全部预览”禁用）\r\n";
    t += "GM 管理口（127.0.0.1）：\r\n";

    if (!cfg.adminHostValid)
    {
        t += "  admin_host 不是 127.0.0.1，已禁用 GM 查询。\r\n";
    }
    else if (cfg.adminPorts.empty())
    {
        t += "  未配置 gm_admin_ports（请用启动器重新生成 gm-dev.txt）。\r\n";
    }
    else if (probes.empty())
    {
        t += "  GM 未启用或令牌无效，未发起查询。\r\n";
    }
    else
    {
        for (size_t i = 0; i < probes.size(); ++i)
        {
            const GmPortProbe &p = probes[i];
            if (p.pingOk)
            {
                std::string cur = (p.port == curPort) ? "  <-- 当前地图" : "";
                sprintf(buf, "  [OK] %d  map=%s  gm=%d  players=%d  preview=%d  audit_seq=%d%s\r\n",
                    p.port, p.mapName.empty() ? "?" : p.mapName.c_str(), p.gmEnabled ? 1 : 0,
                    p.players, p.preview, p.auditSeq, cur.c_str());
                t += buf;
                if (selfTest)
                {
                    std::string names = p.who;
                    for (size_t k = 0; k < names.size(); ++k) if (names[k] == '\n') names[k] = ' ';
                    if (names.empty()) t += "       在线：0 人\r\n";
                    else t += "       在线：" + names + "\r\n";
                    if (!p.whoError.empty()) t += "       WHO 失败：" + p.whoError + "\r\n";
                }
            }
            else
            {
                sprintf(buf, "  [ERR %s] %d\r\n", p.errorCode.empty() ? "?" : p.errorCode.c_str(), p.port);
                t += buf;
            }
        }
    }
    t += "--------------------------------\r\n";
    t += "审计目录：" + cfg.auditDir + "\r\n";
    t += "提示：M2.1 已接通 GM 模式自操作（token-HMAC）；其余为占位；所有 GM 请求均由服务端审计（每图 JSONL）。\r\n";

    ShowInfo(selfTest ? "GM 通道自检（只读）" : "GM 客户端状态", t);
}

void OpenLauncherLog()
{
    const GmDevConfig &cfg = GmDevGetConfig();
    std::string path = cfg.clientDir + "\\launcher.log";
    if (!FileExists(path))
    {
        ShowInfo("启动器日志", "未找到 launcher.log：\n" + path);
        return;
    }
    HINSTANCE r = ShellExecuteA(g_hwndMain ? g_hwndMain : NULL, "open", path.c_str(), NULL, NULL, SW_SHOWNORMAL);
    if ((INT_PTR)r <= 32) ShowInfo("启动器日志", "无法打开：\n" + path);
}

} // namespace

// ---- task-138: top menu bar direct entries ---------------------------------
// The native top menu bar now shows GM | 传送 | 地图编辑 | 佣兵.  Each direct
// entry calls the same opener as the existing GM submenu / F9 / F10 / /merc ui
// path; no feature logic is duplicated here.  Before opening a full-screen
// overlay we close the overlays that render above it or would steal Esc, so
// exactly one UI owns keyboard/mouse afterwards.
void TopMenuOpenTeleport()
{
    if (!Hero || !Hero->name[0])
    {
        ShowInfo("地图传送", "请先进入游戏世界…\n\n进入世界后点顶部「传送」即可打开地图传送。");
        return;
    }
    if (GmDevMercVisible()) GmDevMercClose();       // renders above teleport; close it
    if (GmDevPanelVisible()) GmDevPanelToggle();    // same as the F9 panel's teleport button
    GmDevTeleportOpen();                            // existing F9 map teleport overlay
}

void TopMenuOpenMapEditor()
{
    // Close overlays that would cover the F10 editor / take Esc before it.
    // The editor itself stays a toggle: clicking 地图编辑 again exits it.
    if (GmDevTeleportVisible()) GmDevTeleportClose();
    if (GmDevMercVisible()) GmDevMercClose();
    if (GmDevPanelVisible()) GmDevPanelToggle();
    GmDevMapMenuToggle();                           // existing F10 open/close entry
}

void TopMenuOpenMerc()
{
    if (!Hero || !Hero->name[0])
    {
        ShowInfo("佣兵面板", "请先进入游戏世界…\n\n进入世界后点顶部「佣兵」即可打开 GM 三合一面板（/merc ui）。");
        return;
    }
    if (GmDevTeleportVisible()) GmDevTeleportClose();
    if (GmDevPanelVisible()) GmDevPanelToggle();
    if (GmDevMapActive()) GmDevMapExit();           // editor consumes Esc before merc
    GmDevMercOpen();                                // same opener as "/merc ui" (GM trio)
}
bool GmDevMenuProcess(WPARAM wParam)
{
    int id = (int)LOWORD(wParam);
    switch (id)
    {
    case ID_GM_OPEN_PANEL:
        if (Hero && Hero->name[0]) GmDevPanelToggle();
        else ShowInfo("GM 面板", "请先进入游戏世界…\n\n进入世界后按 F9，或点 GM 菜单 → 打开 GM 面板（F9）。");
        return true;
    // task-138: three direct entries in the top menu bar (outside the GM popup).
    // They only reuse the existing openers; the GM submenu keeps its fallbacks.
    case ID_GM_TOP_TELEPORT:     TopMenuOpenTeleport(); return true;
    case ID_GM_TOP_MAPEDIT:      TopMenuOpenMapEditor(); return true;
    case ID_GM_TOP_MERC:         TopMenuOpenMerc(); return true;
    case ID_GM_STATUS:           ShowStatus(false); return true;
    case ID_GM_OPEN_MAP:         GmDevMapMenuToggle(); return true;
    case ID_GM_MAP_OBJECT:       GmDevMapMenuOpenMode(2); return true;
    case ID_GM_MAP_SPAWN:        GmDevMapMenuOpenMode(4); return true;
    case ID_GM_MAP_UNDO:         GmDevMapMenuRevert(false); return true;
    case ID_GM_MAP_RESET:        GmDevMapMenuRevert(true); return true;
    case ID_GM_TOGGLE_VISUAL:    GmDevVisual_SetCustomEnabled(!GmDevVisual_GetCustomEnabled()); return true;
    case ID_GM_SELFTEST:         ShowStatus(true); return true;
    case ID_GM_OPEN_CLIENT_DIR:  OpenFolder(GmDevGetClientDir(), "GM 客户端目录"); return true;
    case ID_GM_OPEN_AUDIT_DIR:   OpenFolder(GmDevGetConfig().auditDir, "审计目录"); return true;
    case ID_GM_OPEN_LAUNCHER_LOG: OpenLauncherLog(); return true;
    case ID_GM_ABOUT:            ShowAbout(); return true;
    default: break;
    }
    // Disabled placeholder commands should never reach WM_COMMAND; swallow all
    // GM command ids so nothing can fall through to the legacy handler.
    if (id >= 33000 && id < 33100) return true;
    return false;
}

void GmDevMenuOnInitMenu(HMENU hMenu)
{
    if (!hMenu) return;
    HMENU gm = GetSubMenu(hMenu, 0); // first top-level popup is "GM"
    if (!gm) return;
    char buf[512];
    ModifyMenuA(gm, ID_GM_OPEN_PANEL, MF_BYCOMMAND | MF_STRING, ID_GM_OPEN_PANEL, GmDevPanelMenuLabel());
    sprintf(buf, "GM 状态：%s | 地图：%s | 预览：0（点击查看）", g_lastSummary.c_str(), CurrentMapDisplay().c_str());
    ModifyMenuA(gm, ID_GM_STATUS, MF_BYCOMMAND | MF_STRING, ID_GM_STATUS, buf);
    EnableMenuItem(gm, ID_GM_REVERT_ALL, MF_BYCOMMAND | MF_GRAYED);
}

#endif // GM_DEV_BUILD
