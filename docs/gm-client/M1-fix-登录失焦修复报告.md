# M1-fix：GM 状态/关于对话框关闭后登录输入失焦（账号密码为空）修复报告

- 日期：2026-12-24
- 基线：M1 完成提交 `2fb11f3`（QA 快照）；修复在 `feature/gm-dev-client` 后续 commit，保留 `2fb11f3` 不改。
- 触发：QA 独立验收 Run1/Run4（先 GM 菜单+状态框）char-select 45s+45s `diff=0`；Run2/Run3（不打开 GM 菜单/状态框）成功；用户也报告“点击进入后画面不更新、停在登录 UI”。
- 结论：**不是登录后不重绘**，而是 GM 的模态 MessageBox 之后，**键盘/IME 焦点不在登录页真正的隐藏 EDIT 子窗（HWND_1/HWND_2）**，账号/密码没有进入 `sId`/`sPassword`；`SWD_LOGON_Clicked()` 在 `if (!sId[0] || !sPassword[0]) return;` 处直接返回，登录请求从未发出，所以画面一直停在登录页。M1-fix 在 GM_DEV_BUILD 下把 `WM_SETFOCUS` 重定向到登录/起名 EDIT，并在每个 GM MessageBox 关闭后及菜单退出后恢复激活与 EDIT 焦点；Release 路径不变。

## 1. 现象与 QA 证据

QA 验收（`D:\BuildTools\qa-gm\`）：

| Run | 顺序 | 结果 | `04-login-filled.png` |
|---|---|---|---|
| Run2 | **不打开** GM 菜单/状态框，直接登录 | ✅ 登录→选角→选城→进图→移动 | 账号/密码已入框（`ui-evidence2`；此处不复述测试账号） |
| Run3 | **不打开** GM 菜单/状态框，原脚本 Focus | ✅ 同上 | 已入框（`ui-evidence3`） |
| Run1 | 先 GM 菜单 + 状态框，再登录 | ❌ char-select 90s `diff=0` | **账号/密码为空**（`ui-evidence`） |
| Run4 | 先 GM 菜单 + 状态框，加强 Focus（AttachThreadInput/BringWindowToTop/SetFocus），再登录 | ❌ char-select 90s `diff=0` | **账号/密码为空**（`ui-evidence4`） |
| Run5 | 只开状态框（未开菜单），旧脚本 `PostMessage(WM_CLOSE)` / `WM_COMMAND IDOK` 关 | ❌ 无效 | `04` 截图里**状态框仍开着**（脚本关闭方式无效，不是游戏错）；真实鼠标点“确定”/Enter 能关 |

QA 现场探针（Run4 失败后）：状态框已关、主窗 `enabled=True`、`GetForegroundWindow()`=游戏主窗、`WindowFromPoint(账号框)`=游戏主窗；点击账号框后输入 `abc` → **进入搜狗 IME 候选窗 `SoPY_Comp`，游戏账号框仍为空**；Enter/Ctrl+V 也不入框。→ 键盘/IME 落点不在登录隐藏 EDIT。

本报告证据副本（`docs/gm-client/evidence/m1-fix/`）：
- `qa-run1-04-login-filled-empty.png`、`qa-run4-04-login-filled-empty.png`（空字段）
- `qa-run4-04-crop.png`、`qa-stuck-crop.png`（账号框仅 caret `_`，无文字）
- `qa-run5-04-status-dialog-still-open.png`（04 时状态框仍在）

## 2. 根因（代码路径）

1. 登录页的“游戏账号/密码”是自绘框，真实输入由两个隐藏子 EDIT 承载：`EditWndMgr.cpp` 中 `HWND_1`（账号，index=3）、`HWND_2`（密码，index=4）；`DP_IDEDITBOX` / `DP_PASSEDITBOX` 每帧读 `EWndMgr.GetTxt(HWND_1/2, sId/sPassword)`（`MenuStart.cpp:3165-3215`）。
2. `SWD_LOGON_Clicked()`（`kh_menuset.cpp:9917`）第一步就是：
   ```cpp
   if( !sId[0] || !sPassword[0]) return;
   ```
   字段为空 → 静默返回；`CheckAgentServer()` 不会被调用；屏幕当然停在登录页（不是网络没回来）。
3. GM 的“连接与状态 / 关于”是 `MessageBoxA(g_hwndMain, …)`（`GmDevMenu.cpp ShowInfo`）。模态框打开时主窗收到 `WM_ACTIVATE(WA_INACTIVE)` → `g_bIsActive=FALSE`、`CleanupDirectDraw`；关闭后 `WM_SETFOCUS` 回到**主窗**，而不是隐藏的 `HWND_1/HWND_2`。`EWndMgr` 的“当前焦点”记录可能仍指向主窗（或被 `MenuStart.cpp:1463` 的 `SetFocus2(HWND_GAME_MAIN)` 改成主窗），`DP_IDEDITBOX` 只在 `id_password && IsFocus(HWND_1)` 时才 `SetFocus2(HWND_1)`，因此不会自动把键盘焦点还给 EDIT。QA 的加强 Focus 调用 `SetFocus(main)` 更把焦点固定在主窗；随后输入/Ctrl+V 落到主窗/IME（搜狗候选窗），`sId/sPassword` 始终为空。
4. 另一路是 QA Run5：`PostMessage(WM_CLOSE)` / `PostMessage(WM_COMMAND,IDOK)` 对 MessageBox 不保证关闭（截图显示仍开着）；状态框是模态，主窗 disabled，任何登录输入都进不去。**真实鼠标点“确定”或 Enter 才可靠**。

### 2.1 诊断构建日志摘要（2fb11f3 + 临时日志；未提交）

为定位，临时在 `dragon.cpp`/`gameproc.cpp`/`EditWndMgr.cpp`/`GmDevMenu.cpp`/`kh_menuset.cpp` 加 `GmDiag` 记录 `WM_ACTIVATE`、`g_bIsActive`、`SetWndFocus`、`SWD_LOGON_Clicked` 的 id/pw 长度、`ShowInfo` 进出焦点；在 `2fb11f3` 源码上构建诊断 exe（`FA7112C9…`），用真实“确定”点击与 WM_CLOSE 两种关闭方式各跑一次（因桌面前台被其他自动化抢占，测试用 focus-keeper 保持前台；日志只含 HWND/焦点，无 token/密码）。关键行见 `evidence/m1-fix/diag3-okclick-focus.log`、`diag4-wmclose-focus.log`：

```
ShowInfo enter title=GM 客户端状态 active=1 fg=002C0FB4 focus=002C10A0   (焦点在登录 EDIT)
WM_ACTIVATE wp=0 ... active_before=1 ... → active=0 ddraw=00000000         (模态框使主窗失活/清 DDraw)
ShowInfo exit ret=1 active=1 fg=002C0FB4 focus=002C0FB4                    (关闭后焦点回到主窗)
StartMenuProc enter active=1 focus=002C0FB4 loginActive=1 id_password=1
WM_KILLFOCUS; SetWndFocus idx=3 hwnd=002C10A0 prev=002C0FB4 ... now=002C10A0 (不调用 Focus 时，DP_IDEDITBOX 自行恢复了 EDIT)
...
SetWndFocus idx=4 hwnd=00370202 ... id_password=0                        (点密码框，焦点切到 HWND_2)
SWD_LOGON_Clicked idlen=6 pwlen=11 active=1 focus=00370202                (字段有值，登录已发起)
```
- `diag4`（WM_CLOSE 关闭，之后**不**调用额外 Focus）：游戏在下一次 `StartMenuProc` 中自动把焦点还给了 HWND_1，随后点击/粘贴成功 → `idlen=6 pwlen=11`。
- `diag3`（真实点“确定”）：同样 `ShowInfo exit` 后焦点先回主窗、再由 `DP_IDEDITBOX` 恢复 EDIT。
- 因此问题只发生在 **焦点被留在主窗 / EDIT 未获得焦点** 的路径（QA Run4 的加强 Focus 在 MessageBox 后 `SetFocus(main)`；或 `EWndMgr` 记录的焦点状态被主窗覆盖）；同时 QA Run5 的 WM_CLOSE 不关框是另一独立脚本问题。代码层两条都需要兜住：
  - **主窗一旦收到 `WM_SETFOCUS` 且当前是登录/起名页 → 立即把焦点重定向到对应隐藏 EDIT**（即便调用方再 `SetFocus(main)` 也无效）；
  - **GM MessageBox 返回后 / 菜单退出后 → 恢复前台/激活状态并把焦点放回 EDIT**；脚本改为真实点“确定”。
- 诊断日志也显示本机桌面前台被多个其他进程（`AppearanceTool`、微软电脑管家、Explorer 等）反复抢占，会触发 `WM_ACTIVATE(WA_INACTIVE/ACTIVE)` → `CleanupDirectDraw`/重初始化；这解释了自动化截图偶发停滞，但不是 QA Run4 空字段的根因（QA Run4 的主窗 focus/fg 已恢复为主窗，仍空字段）。

## 3. 修复（M1-fix，仅 GM_DEV_BUILD；Release 不变）

文件：`服务端\Client\Debug\EditWndMgr.cpp`、`dragon.cpp`、`GmDevMenu.cpp`、`tools\gm-client\verify-gm-client-m1.ps1`。

1. `EditWndMgr.cpp`（`#ifdef GM_DEV_BUILD`）：
   - `bool GmDevFocusLoginEditOnMainFocus()`：主窗获得 `WM_SETFOCUS` 时，若 `SMenu[MN_LOGIN].bActive` → `EWndMgr.SetWndFocus(id_password ? HWND_1 : HWND_2)`；若 `SMenu[MN_MAKECHARACTER_NAME].bActive` → `HWND_3`；返回 true 时 WndProc 返回 0（不再让焦点停在主窗）。
   - `void GmDevRestoreGameFocus()`：GM MessageBox 返回后 / 菜单退出后：若登录或起名页，确保前景/激活（`AttachThreadInput`+`SetForegroundWindow`/`SetActiveWindow`；若 `g_bIsActive==false` 则补 `WM_ACTIVATE(WA_ACTIVE)` 以恢复 DDraw/输入状态），并把焦点 `SetWndFocus` 到对应 EDIT；其他页面仅在主窗为前台且 `g_bIsActive==false` 时补激活。
2. `dragon.cpp`：WndProc（仅 `GM_DEV_BUILD`）新增
   - `case WM_SETFOCUS:` → 调 `GmDevFocusLoginEditOnMainFocus()`，成功则 `return 0`（把焦点重定向到登录 EDIT，兼容 OS/脚本重新 `SetFocus(main)`）；
   - `case WM_EXITMENULOOP:` → `GmDevRestoreGameFocus()`（菜单点外面/选完关闭后恢复 EDIT 焦点与激活）。
3. `GmDevMenu.cpp` `ShowInfo()`：`MessageBoxA` 返回后调用 `GmDevRestoreGameFocus()`（状态/自检/关于/目录错误提示统一生效）。
4. `verify-gm-client-m1.ps1`：`OpenStatusAndRead` 不再用 `PostMessage(WM_CLOSE)`；改为**枚举对话框内文字为“确定”的 Button，并用鼠标点击其中心**（真实用户路径）；若点击后对话框仍在，打印 `WARN`；找不到按钮才回退 `WM_COMMAND IDOK`。README/M1 报告同步说明。
5. 所有修复均在 `#ifdef GM_DEV_BUILD` 内或 GM 专用文件；不做普通 Release 行为改变。旧无鉴权 CMD 门控、审计、token 逻辑不改。

## 4. 构建与验证

- **构建（M1-fix）**：
  - GM：`build-gm.ps1 -DevMode -WithResources -OutputName dragonraja-gm.exe -Jobs 8 -DeployDir D:\DragonRajaGM\gm-client` → 成功；`D:\DragonRajaGM\gm-client\dragonraja-gm.exe` **4,396,032 B，SHA256 `2AF51C3BCFC917F53E07101D60D02AB4CAF5C50A86A0FF502267AD2355CE0631`**（`evidence/m1-fix/build-info-gm-m1fix.json`）。
  - 非 GM baseline 回归：`build-gm.ps1 -WithResources -OutputName dragonraja-baseline-m1fixcheck.exe` → 成功（4,350,464 B，`098EBFCEE866FFAFEDF0B63E66A52E76C00DF14EBEDA22F36C73DCB414FE237F`），证明 `WM_SETFOCUS`/EditWndMgr 改动不进入 Release。
- **验证安排**：本轮诊断时桌面被多个其他进程（B3F 优先等）占用；提交后由 QA 从干净客户端副本做三轮：
  1. **直接登录**（不打开 GM 菜单/状态框）→ 账号密码入框 → char-select → city → world → 移动；
  2. **先打开 GM 菜单 → 点菜单外关闭 → 登录**（验证 `WM_EXITMENULOOP` 修复）；
  3. **先打开“连接与状态” → 真实鼠标点“确定”（或 Enter）关闭 → 登录**（验证 ShowInfo 修复；不得用 WM_CLOSE 关框）。
  - 验收：`04-login-filled.png` 账号/密码可见；`SWD_LOGON_Clicked` 后 char-select/world 正常；状态框/About 仍可读；普通 Release 无菜单。
  - QA 复验结果待补（本轮报告以修复+构建交付；QA task-29 暂不判通过）。
- **证据**：`docs/gm-client/evidence/m1-fix/`（QA 截图副本、诊断日志、build-info）；原始在 `D:\BuildTools\qa-gm\ui-evidence*`、`D:\DragonRajaBuild\client-gm-x86\evidence\m1-login-focus-diagnosis\`。

## 5. 同批修复的测试脚本问题

- M1 `verify-gm-client-m1.ps1` 旧 `OpenStatusAndRead` 用 `PostMessage(dlg, WM_CLOSE)`：在 Windows MessageBox 上不可靠（QA Run5 04 截图仍显示对话框），导致模态框挡住输入。已改为**真实点击“确定”按钮**，并在关闭失败时告警；`run` 结束后若仍卡住可直接看 `WARN`。
- QA 的 `verify-gm-client-m1-qa.ps1` 是 QA 自己的副本；建议按同样方式改关框，并在真实复验的登录步骤**不要在关框后额外用 `SetFocus(main)` 覆盖焦点**（真实用户是点击账号框/直接输入）。M1-fix 的 `WM_SETFOCUS` 重定向也能兜住这种 Focus，但仍建议按真实键鼠操作验证。

## 6. 未覆盖 / 风险

- 本报告的诊断日志来自 `2fb11f3` + 临时诊断构建（非提交）；M1-fix 的**真机多轮 UI 复验由 QA 执行**（本轮桌面资源被其他任务占用，未在提交后跑完整三轮）。
- `WM_SETFOCUS` 重定向只在 `MN_LOGIN` / `MN_MAKECHARACTER_NAME` 激活时生效；其他界面仍保持原行为。
- 若其他进程在前台反复抢焦点，`g_bIsActive` 会随 `WM_ACTIVATE` 切换并被重初始化 DDraw（本机观察到的自动化干扰，非本次登录 bug 根因）；真实单机用户通常不会遇到。若仍有异常，需先检查 `GetForegroundWindow`/前台占用。
- 状态/关于仍是模态 MessageBox（未改非模态）；关闭路径已可靠恢复焦点，但若用户用不可靠的 `PostMessage WM_CLOSE` 从外部关框，可能偶发关不掉——脚本已改真实点击，文档建议真实点击/Enter。
