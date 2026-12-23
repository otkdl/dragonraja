# M1-fix 证据索引：GM 对话框后登录输入失焦

对应报告：`docs/gm-client/M1-fix-登录失焦修复报告.md`；基线 `2fb11f3`。

| 文件 | 来源/含义 |
|---|---|
| `qa-run1-04-login-filled-empty.png` | QA Run1（先 GM 菜单+状态框）登录前截图：账号/密码为空；来源 `D:\BuildTools\qa-gm\ui-evidence\04-login-filled.png` |
| `qa-run4-04-login-filled-empty.png` / `qa-run4-04-crop.png` | QA Run4（菜单+状态框，加强 Focus）04 全部/裁剪：账号框仅 caret `_`，密码空；源码 `ui-evidence4` |
| `qa-stuck-crop.png` | QA Run4 超时后现场窗口截图裁剪：登录页、字段空、状态框已关；来源 `D:\DragonRajaBuild\client-gm-x86\evidence\m1-login-focus-diagnosis\qa60064-stuck-login-crop.png` |
| `qa-run5-04-status-dialog-still-open.png` | QA Run5（只开状态框、脚本 PostMessage WM_CLOSE 关闭失败）04 截图：状态框仍在，字段空；来源 `ui-evidence5` |
| `diag3-okclick-focus.log` | 2fb11f3 + 临时 `GmDiag` 诊断构建（`FA7112C9…`，未提交）的 log：真实鼠标点“确定”关闭；显示 ShowInfo enter/exit 焦点、WM_ACTIVATE(active 0→1)、SetWndFocus、`SWD_LOGON_Clicked idlen=6 pwlen=11` |
| `diag4-wmclose-focus.log` | 同上，WM_CLOSE 关闭后不额外 Focus；`ShowInfo exit` 后焦点主窗，随后 DP_IDEDITBOX 自动 `SetWndFocus idx=3`（HWND_1），后 `idlen=6 pwlen=11`。说明 base 在部分路径可自行恢复；失败发生在焦点被留在主窗/EDIT 未获焦时（QA Run4 加强 Focus、Run5 关框失败） |
| `build-info-gm-m1fix.json` | M1-fix GM exe 构建信息（`2AF51C3B…`，4,396,032 B） |

说明：
- 诊断日志只记录 HWND/焦点/g_bIsActive/字段长度，不含 token、账号、密码；诊断改动未入库（M1-fix commit 只含修复代码与脚本）。
- 诊断过程中桌面被其他任务（AppearanceTool、微软电脑管家、Explorer 等）反复抢前台，故用 focus-keeper 维持测试前台；日志中的 WM_ACTIVATE 抖动来自这些外部进程。QA Run2/Run3 在稳定前台下的成功与 Run4 的失败（主窗已恢复 focus/fg 仍空字段）证明空字段不是单纯“窗口没激活”。
- 修复后的真机多轮验证由 QA 在干净客户端副本执行（直接登录 / 先菜单再登录 / 先状态框真实点确定再登录）。
