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

## M1-fix1 / fix2 追加证据
| 文件 | 含义 |
|---|---|
| `qa-fix1-r1-direct-pass.log` | QA 对 1f0d568 的 R1 直接登录：通过 |
| `qa-fix1-r2-menu-status-fail.log` / `qa-fix1-r2-04-empty.png` | QA 对 1f0d568 的 R2（菜单+状态，真实点确定）：04 仍空、char-select 超时 |
| `qa-fix1-r3-status-fail.log` / `qa-fix1-r3-04-empty.png` | QA 对 1f0d568 的 R3（仅状态框，真实点确定）：04 仍空；现场 focus=主窗 |
| `diag8-fix2-focus-clicks.log` | fix2 诊断构建（临时 GmDiag，未入库）：显示无门控 WM_SETFOCUS 重定向 + timer 后 focus 保持 HWND_1/HWND_2，鼠标点击到位，`SWD_LOGON_Clicked idlen=8 pwlen=11`（账号因本机 Set-Clipboard 偶发失效变成 33；非客户端问题） |
| `diag8-fix2-04-crop-2x.png` | 上述诊断 04 裁剪：账号字段 `33`（剪贴板旧值），不是期望账号；密码不显示；说明是测试脚本剪贴板问题 |
| `build-info-gm-m1fix2.json` | fix2 GM exe 构建信息（`B29DFF40…`，4,396,032 B） |

## M1-fix3 证据
| 文件 | 含义 |
|---|---|
| `qa-fix2-r1-direct-regression.log` | QA 对 ea25748 的 R1 直接登录回归日志：字段已填但点“进入”/manual 均不提交，char-select 停在登录页；指向无门控 WM_SETFOCUS 重定向 |
| `build-info-gm-m1fix3.json` | fix3 GM exe 构建信息（`C9F39E06…`，4,396,544 B） |

## M1 R2 补验（2026-12-24，已通过）
- `qa-fix3-r2-manual-robust-pass-result.txt` / `qa-fix3-r2-manual-robust-pass-world.png`：M1-fix3 C9F39E06 用 QA robust 脚本“开菜单→点外面关→状态框真实点确定→登录→选角→选城→world→世界状态框→移动→关闭 exit0”；至此 R1/R2/R3 三轮齐全，task-29 complete。