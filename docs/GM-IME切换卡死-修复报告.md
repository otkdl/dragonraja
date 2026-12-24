# task-52 — GM 客户端切换输入法后 UI 卡死/无法输入：修复报告

**状态：** 已定位并修复、本地隔离实机复现/复测通过；候选已构建，待 QA 独立验证与 lead 批准后再合 main（本分支未合 main、未替换用户客户端、未改 DB/共享服）。
**分支/提交：** `feature/gm-ime-clipper` 基于 main `44ae4ee`；修复提交 `e48bd89`。
**候选 exe：** `D:\BuildTools\gm-ime-build\out\dragonraja-gm.exe`，SHA-256 `D0BE1895297CB62CF98D9197733D85FA66C7B8929D354D1350A3C8ED02A9472C`，4,424,192 bytes。

## 1. 根因

`directdraw.cpp:412-430` 在 windowed 初始化时创建 HWND clipper 并 `lpDirectDrawSurfacePrimary->SetClipper(lpClipper)`。

旧 `dragon.cpp CheckChineseInput()`（由 `WM_INPUTLANGCHANGE` / EditWndMgr 各控件 WndProc 调用）在 `(lParam & 0xff) != 4`（切到英文/非中文）时直接：

```
if (g_DirectDrawInfo.lpClipper) {
    g_DirectDrawInfo.lpClipper->Release();
    g_DirectDrawInfo.lpClipper = NULL;
}
```

但 primary surface 仍持有该 clipper → **dangling clipper**。随后 `FlipScreen` 的 windowed 分支（`directdraw.cpp:595+`）不再设/清 clipper（只有 `if(lpClipper)` 才 SetClipper），直接 `Blt` 使用悬空 clipper → 卡死（或 DDraw 错误后停帧/退出）。切回中文时旧代码又重建 clipper，进一步竞态。

## 2. 修复内容（仅 `服务端/Client/Debug/dragon.cpp` `CheckChineseInput`）

1. 先计算 `bChinese = ((lParam & 0x00ff) == 0x0004)` 并始终只更新 `chinese_input`（windowed 模式实际只依赖它；fullscreen Flip 分支仍用）。
2. **windowed (`!g_DirectDrawInfo.bFullscreen`) 直接 return，完全不 Release/重建 clipper**；保留初始化时设置的 HWND clipper 给后续所有 windowed Blt。
3. fullscreen：
   - 切到非中文：先 `lpDirectDrawSurfacePrimary->SetClipper(NULL)`，再 Release `lpClipper`、置 NULL（避免悬空）；
   - 切到中文：若已有 clipper，先断 primary clipper 再 Release；重新 `CreateClipper` + `SetHWnd`，成功后再 `primary->SetClipper(newClipper)`；Create 失败则 `chinese_input=false`。
4. 其它调用点（`WM_INPUTLANGCHANGE`、`EditWndMgr` 多个控件）共用此函数，全部受益；未改输入法逻辑/词库/聊天输入代码/布局/美术。

## 3. 实机复现与修复前后数据

测试环境：隔离客户端 `D:\BuildTools\gm-ime-client`（复制自 `gm-client-m22-isolated`，配置指向隔离 env；temp DB 已还原普通玩家）；原版 148ED4C7 作为修复前同一 `CheckChineseInput` 代码基线（用户报的 62CEA134 含同一段旧代码）。
模拟：直接对主窗口发送 `WM_INPUTLANGCHANGE(0x51)` lParam=4（中文分支）→ 800ms → lParam=0（英文分支）；以及 full 脚本中 `WM_INPUTLANGCHANGEREQUEST(0x50)` en-US/zh-CN HKL + 直接 `WM_INPUTLANGCHANGE`。
脚本：`D:\BuildTools\qa-ime\ime-direct.ps1`、`D:\BuildTools\qa-ime\verify-ime.ps1`（基于 `qa-m22/verify-m22-near.ps1` 注入登录页/世界 IME 切换）。

### 3.1 修复前（old 148ED4C7）
`D:\BuildTools\qa-ime\ime-direct.ps1 -ExeDir D:\DragonRajaGM\gm-client-m22-isolated -Tag old148`
```
pid=114528 hwnd=3277042
sent WM_INPUTLANGCHANGE lParam=4
alive_after_4=True
sent WM_INPUTLANGCHANGE lParam=0
alive_after_0=True responding=False   ← 进程存活但消息循环卡死/无响应
```
（用户报告 62CEA134 在切英文后 UI 无操作、随后退出，与此 dangling clipper → windowed Blt 卡死/DDraw 错误一致。）

### 3.2 修复后（new D0BE1895）
`D:\BuildTools\qa-ime\ime-direct.ps1 -ExeDir D:\BuildTools\gm-ime-client -Tag newD0BE`
```
pid=115532 hwnd=28380166
sent WM_INPUTLANGCHANGE lParam=4
alive_after_4=True
sent WM_INPUTLANGCHANGE lParam=0
alive_after_0=True responding=True    ← 切换后仍存活且响应
```

### 3.3 修复后完整实机（`D:\BuildTools\qa-ime\new\`）
命令：`verify-ime.ps1 -EvidenceDir D:\BuildTools\qa-ime\new -GmRoot D:\BuildTools\gm-ime-client -ObserverRoot D:\DragonRajaGM\gm-client-m22-observer ...`
结果：
- GM exe SHA `D0BE1895…`；登录页 `IME_LOGIN_EN sent=True alive=True`、`IME_LOGIN_ZH alive=True`；
- 随后登录成功（login_change 724ms）、选角、最近离线→世界 `WORLD_VISIBLE=True t_ms=4467`；
- 世界 `IME_WORLD_EN sent=True alive=True`、`IME_WORLD_ZH alive=True`（EN→ZH 来回后仍正常）；
- 随后 `F9 panelShot=True`、mouse PostClick hide/show/who/where/OFF 操作全部执行；observer 登录/世界及 EN/ZH 切换同样 alive；最后 `M22_DUAL_DONE`、正常关闭。
- 截图：`gm-login-ime-en.png`、`gm-login-ime-zh.png`、`gm-world-ime-en.png`、`gm-world-ime-zh.png`、`B-gm-panel-visible.png`、`H-observer-after-show.png`、`K-observer-after-mode-off-restore.png` 等；日志 `result-m22-dual.txt`、`wide_trace-m22-dual.log`。

### 3.4 覆盖边界 / 未自动覆盖
- 已覆盖：windowed 登录页中文↔非中文切换、世界页切换、切换后鼠标 PostClick/F9 面板/窗口事件、observer 同轮 IME 切换、进程存活/Responding。
- 未用真实 Win+Space 组合键逐次测试（本机共享桌面自动化以 `WM_INPUTLANGCHANGEREQUEST` + 直接 `WM_INPUTLANGCHANGE` 触发同一 WndProc 分支）；未单独在 chat EDIT/ESC 快捷键上逐步断言（这两者未改，仍走同一 CheckChineseInput；QA 可补真实键盘验收）。
- fullscreen 分支只做代码修复，未在本次 1280×720 windowed 场景实测 fullscreen；其释放前已先 `SetClipper(NULL)`，重建后再 SetClipper。

## 4. 用户临时规避（未升级前）
- 登录/游戏时先把输入法固定为原来的中文输入法，不要切到英文输入法再操作；若已切走，先切回原中文输入法（若 UI 已完全无响应，切回也可能无效，直接结束 `dragonraja-gm.exe` 后重新登录）。
- 已卡死时不要反复点击登录；重启客户端并保持原输入法，或等待新的 GM exe（D0BE1895…）部署。
- 新 exe 拿到后：关闭旧客户端，用新 exe 启动（先备份原目录）；无需改 DB/角色数据。

## 5. 交接与回滚
- 修复仅 1 个文件 `dragon.cpp CheckChineseInput`，`git revert e48bd89` 可回滚；不影响协议、DB、玩法、HUD、GM原生counselor逻辑。
- **未合 main、未替换用户 76C28B46/148ED4C7、未改共享服/真实DB**；待 QA 独立验证 + lead 批准后合并/部署。
- 候选目录 `D:\BuildTools\gm-ime-client` 仅本地测试副本；证据 `D:\BuildTools\qa-ime\old` / `new`；脚本 `D:\BuildTools\qa-ime\ime-direct.ps1`、`verify-ime.ps1`。
