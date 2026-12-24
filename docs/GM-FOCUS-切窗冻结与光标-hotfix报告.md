# task-61 — 切窗/激活后登录 UI 冻结、游戏鼠标消失/Windows 白鼠标：根因与 hotfix

**状态：** hotfix 已完成，3s / 30s 失焦返回登录页 + 点击登录实测通过；F9/ON-OFF/世界回归通过；待 QA 全验后合 main。
**基线/分支：** main `8dc654e` → `fix/gm-focus-freeze`，worktree `D:\Dragonraja-worktrees\gm-focus`；功能提交 `0f6e477`。
**最终 exe：** `D:\BuildTools\gm-focus-build\out\dragonraja-gm.exe`
SHA-256 `2A6E39DB6BA652EDE4A94C1AE24C0B8F5DFAF8C04CAE105FA7C8A16D81DA7D6C`，4,435,456 bytes（最终版无临时 trace）。
**隔离运行：** `D:\BuildTools\gm-focus-client`（复制自 gm-visual2-battle-client，exe 已替换；保留给 QA）。
**说明：** 测试中已按 lead 授权关闭用户登录页客户端 PID134408；未改用户 76C28B46、未动 DB/共享服；测试进程已关闭。

---

## 1. 实测精确失败环节（比 skip 更核心）

旧版（trace build `53481EA1` / 细节 trace `A765439F`）在 **windowed 登录页**：点击账号 EDIT → 切到 Harness 3s → `SetForegroundWindow` 返回（WA_ACTIVE 路径）后：

```
FOCUSDBG tag=WA_INACTIVE_before ... dd=1 fs=0 focus=Edit
...（windowed WA_INACTIVE 调 CleanupDirectDraw）
WM_ACTIVATE msg=0x001C wParam=1 (WA_ACTIVATEAPP)
FOCUSDBG tag=WA_ACTIVE_before ... dd=0 fs=0
DD_DBG InitDirectDraw ok
FOCUSDBG tag=WA_ACTIVE_init_ok active=1 dd=1 fs=0
...
UPLOADDBG post ok=0 surf=1 pitch=1600 need=2560 canvas=1280x720
FLIPDBG win upload_FAIL
（之后每帧重复 UPLOADDBG pitch=1600 need=2560 / FLIPDBG upload_FAIL，直到关闭）
```

**根因链：**
1. 窗口模式 `WA_INACTIVE` 里 `CleanupDirectDraw()` 释放了 surfaces/clipper；
2. 重新激活时 `WA_ACTIVE` → `InitDirectDraw()` 重建；此刻登录/菜单 `WideStartUi_Enter()` 把逻辑布局临时设为 **800x600**，`SCREEN_WIDTH/SCREEN_HEIGHT` 宏随之是 800/600；
3. `InitDirectDraw` windowed 分支创建 back surface 用了 `SCREEN_WIDTH/HEIGHT`，于是 back 变成 **800x600、Lock pitch=1600**；但 CPU 画布仍是 **1280x720**（`g_CPUCanvas`），`UploadCanvasToBack` 要求 pitch≥**2560** → 每帧失败、`FlipScreen` 直接 return；
4. 前端画面永远停在旧帧 → “UI冻结/点击无效/看起来后台在动”；同时 `WA_ACTIVE` 里 `SetCursor(NULL)` 隐藏了 OS 鼠标，但游戏自绘手型因帧不更新也没画 → **鼠标看不到**。
5. 白鼠标：`WA_CLICKACTIVE` 分支重建后**没有 SetCursor(NULL)**，且主窗口/EDIT 没有 `WM_SETCURSOR` 拦截；EDIT 的 I-beam/Windows 箭头会顶替游戏手型（旧 `focus-old3` before-away `GetCursorInfo flags=1 hcur=65543`）。
6. **skip 问题也真实存在**：旧 `WA_ACTIVE` 未 `g_FrameMgr.InitTime()`（只有 WA_CLICKACTIVE/INACTIVE 有）；长失焦回来 `dwTimeGab` 巨大会令 `m_piSkipCount=dwTimeGab/60-1` 非常大 → 长时间跳帧冻结。它是独立第二原因。旧对照 trace 中我们已加了 clamp 兜底，所以 old3b 看到的冻结主要是 pitch 失配（不是 skip）；不能只修 skip。

**复现对照结果：**
- 旧 3s：`focus-old3\`：return-00..11 全同图，`login_after_return_change=False diff=0`；`focus-old3b\`：`UPLOADDBG ok=0 pitch=1600 need=2560` 持续 → upload_FAIL 持续，点击登录无变化。
- 修复 3s（trace B24FDA6B）：`focus-fix3\`：`WA_ACTIVE_dd_present dd=1`，`UPLOADDBG ok=1 pitch=2560 need=2560`、`FLIPDBG win hr=0x0` 持续；返回后 `ciFlags=0 hcur=0`；点击登录 → **`after-login-click.png` 成功进入选角界面**。
- 修复 30s（trace B24）：`focus-fix30\`：登录点击 `login_after_return_change=True diff=89646 ms=514`；after-return cursor flags=0；flip 无失败。
- **最终 exe `2A6E39DB…` 3s**：`focus-final3\`：`login_after_return_change=True diff=89649 ms=544`；return 期间 cursor flags=0/hcur=0。

---

## 2. Hotfix 内容（`0f6e477`）

文件：`dragon.cpp`、`directdraw.cpp`、`FrameMgr.cpp`、`EditWndMgr.cpp`（仅客户端；无协议/DB/IME 逻辑改动）。

### a) 窗口模式不再在 WA_INACTIVE 销毁 DirectDraw（主修复）
- `dragon.cpp WA_INACTIVE`：仅 fullscreen 才 `CleanupDirectDraw`。windowed 保留 1280x720 primary/back/clipper 与 HWND clipper；只 `SetAcquire(FALSE)`/`g_bIsActive=FALSE`。避免登录/菜单期间重建出 800x600 back。
- 符合 task-52 的 windowed clipper 保护（不再重建/释放 clipper；IME 切回安全）。

### b) 双保险：windowed back buffer 永远按 CPU canvas 尺寸创建
- `directdraw.cpp InitDirectDraw` windowed back `ddWidth/dwHeight` 改为 `DRT_GetView(&cv)` 的 `1280x720`（若 view 不可用才退回 SCREEN_WIDTH/HEIGHT）。即使未来某路径仍重建，也不会再出现 pitch1600<2560 的必失败态。

### c) 所有激活路径重置 FrameMgr 时间基 + 兜底
- `WA_ACTIVE` 增加 `g_FrameMgr.InitTime()`；`WM_ACTIVATEAPP(TRUE)` 也 `InitTime()`（此前两者都没有；WA_CLICKACTIVE/INACTIVE 原本有）。
- `FrameMgr.cpp`：`*m_piSkipCount` 计算后 `if >2 → =2`（长失焦/系统卡顿兜底，避免数百帧 skip 冻结；正常追帧仍可2帧）。
- 保留既有 `CanNextFrame/DoFrameDelay` 逻辑与正常 60ms FRAME_DELAY。

### d) 统一隐藏 OS 光标，恢复游戏自绘手型
- `dragon.cpp WA_ACTIVE` / `WA_CLICKACTIVE` 分支都 `SetCursor(NULL)`；激活处理结束 `if (g_bIsActive) SetCursor(NULL)`（WA_ACTIVATEAPP 激活也覆盖）。旧代码只在 WA_ACTIVE 且 `dd==NULL` 的 if 内 SetCursor，CLICKACTIVE 缺失。
- 主 `WndProc` 新增 `case WM_SETCURSOR: SetCursor(NULL); return TRUE;`。
- `EditWndMgr.cpp` 6 个 EDIT 子类 WndProc 入口统一：`if (uiMessage == WM_SETCURSOR) { ::SetCursor(NULL); return TRUE; }`，阻止 I-beam/白箭头覆盖（账号/密码/聊天等隐藏 EDIT）。
- 游戏手型仍由 `CursorDisplayBack()` 正常画入 canvas；不再依赖 OS cursor。

### e) 保持/未改
- 并发 Santa/战斗/F9/ON-OFF/并存/影子/步态/DB 代码未动；IME `CheckChineseInput/chinese_input/clipper` 逻辑未动；未改 server/协议。

---

## 3. 回归实测（最终 exe `2A6E39DB…`）

- `focus-final3\`（3s 失焦）：账号/密码 WM_SETTEXT 正常；点击账号 EDIT；切 Harness 3s；返回后 `after-return flags=0 hcur=0`；点击登录 544ms 内进入选角界面（`after-login-click.png` 为选角页）。
- `focus-final-self\`（F9/ON-OFF/世界）：`verify-visual2-self.ps1`：登录成功、`WORLD_VISIBLE=True`、`VISUAL2_SELF_DONE`；P0/P1/P3 F9 自绘↔原生，W1 原生无[GM]，W2 并存，W3 OFF 普通外观，全部通过。
- 30s 对照使用 trace build B24（同代码仅多日志）：`focus-fix30` 登录点击 514ms 成功；pitch2560、flip hr0；证明长失焦不冻结。2min 未单独跑，但机制同一（surface保持 + InitTime + skip cap），QA 可补。
- DB：本 hotfix 不改 DB；temp env 仍 3/11/0（lead/QA 管理）；无新 audit 变更。
- 战斗：本 hotfix 未改战斗/绘制逻辑；task-60 已通过的真实 THROW18 战斗与 F9/ON-OFF 代码均保留；本轮仅跑 F9/ON-OFF/世界回归（`focus-final-self`），未重跑完整真实攻击（QA 可补）。
- IME：未改 `CheckChineseInput`/clipper/IME 输入路径；登录 WM_SETTEXT 与点击进入正常。Sogou 中文候选/ENG 实际切换未在本轮 hotfix 里重新逐键跑（QA 可补）；本修复只新增 WM_SETCURSOR 隐藏 OS 光标，不触碰 IME 消息处理。
- 白鼠标专项：旧 before-away `GetCursorInfo flags=1 hcur=65543`（EDIT I-beam）；修复后 `before-away flags=0 hcur=0`（`focus-fix3`/`focus-final3`），主/EDIT WM_SETCURSOR 路径已加；WA_CLICKACTIVE 分支已加 SetCursor，但本轮真实返回走的是 WA_ACTIVE（SetForegroundWindow），点击回窗的 WA_CLICKACTIVE 分支未单独物理复现，QA 可点回补验。

## 4. 已知边界 / 待 QA
- 本次 hotfix 针对 **windowed 1280x720 登录/菜单/世界**；fullscreen 仍按原逻辑在 WA_INACTIVE Cleanup，fullscreen 下 WideStartUi 800x600 重建风险未验证/未修（用户当前是 windowed）。
- `FocusDbg/FRAMEDBG/UPLOADDBG` 等 trace 只存在于验证构建（`A765439F` old / `B24FDA6B` fixed）；最终 `2A6E39DB` 已清理，无日志噪声；对照 trace 保存在 `focus-old3b`、`focus-fix3`、`focus-fix30`。
- `frame skip cap 2` 为防御性变更；若 QA 发现正常高负载下节奏变化可调；正常 60ms 下无影响。
- `M21Win.Focus` 会把窗口移到 100,100；测试坐标均按当时 Origin 计算；不是产品行为。
- 未合 main、未替换用户 76C28B46、未动真实 DB/共享服；请 QA 独立验收。

## 5. 交付物
- 提交：`0f6e477`（4 个源码文件）；报告见本文件后续 commit。
- 最终 exe：`D:\BuildTools\gm-focus-build\out\dragonraja-gm.exe`（SHA `2A6E39DB6BA652EDE4A94C1AE24C0B8F5DFAF8C04CAE105FA7C8A16D81DA7D6C`，4,435,456B）。
- 隔离运行：`D:\BuildTools\gm-focus-client`（保留 QA）。
- 证据：`D:\BuildTools\qa-hud\focus-old3\`（旧无光标/冻结）、`focus-old3b\`（旧 pitch1600 trace）、`focus-fix3\`、`focus-fix30\`、`focus-final3\`、`focus-final-self\`；脚本 `D:\BuildTools\qa-hud\focus-test.ps1`（登录页切窗复现）。
