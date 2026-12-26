# 佣兵 M1 修复报告（task-118：D1 / D2 / rollback 基线）

- 日期：2026-12-26 09:16–09:50（Asia/Shanghai）
- 执行：merc-m1-fix（独立于 task-117 QA 与后续 task-119 复验）
- 分支/worktree：`feature/merc-m1` @ `D:\Dragonraja-worktrees\merc-m1`；基于 `9789826`（M1 交付点），**未合 main / 未部署共享 / 未推送**
- 输入：`D:\BuildTools\qa-batch\REPORT-merc-m1.md`（task-117：D1 中危、D2 低危、rollback 基线隐患）、`MERC-M1报告.md`
- 状态：**D1、D2、rollback 基线脚本均已修复并自测通过；客户端 + clean 服务端 + ODBC 服务端已重建**；独立复验仍由 task-119 执行，本报告不冒充独立 QA 通过。

## 0. 结论摘要（给 lead）

| 项 | 结论 |
|---|---|
| **D1** 升级后实体 HpMax 未刷新 / Heal 按旧上限 | **已修**：`SyncEntityStats()` 在 `GrantExp` 升级后（及 tick 安全网）把活实体 `HpMax=MaxHpFor(row)`、`Hp += (新上限-旧上限)` 并 clamp、同步 `row.hp`。Lv20 上限：战士 760 / 法师 710 / 盗贼 720 / 祭司 720；Lv20 治疗阈值随之为 `<504`、`+85`、CD 6s。自测全 PASS（见 §2.2）。 |
| **D2** `/merc ui` 打开后首 Esc 只退聊天 | **已修**：除 `Chat.cpp` 让本地入口按“正常发送”结束聊天模式外，根因是聊天 EDIT 始终持有 Win32 焦点、而 `EditWndMgr` 的编辑窗口按键路由只转给 F10/F9、未转给佣兵面板；已在 `GmDevPanelHandleEditKey` 增加 `GmDevMercOnKeyDown`（顺序 Map→Merc→GM）。`/merc ui`、`/merc panel` 均**一次 Esc 关**；F10/Esc 分层、F9、普通聊天、面板内聊天、关闭按钮、`by=ui` 审计均实测 PASS（§2.3）。 |
| **rollback/基线** | **已修**：`setup` 在 `<quick8-test-env>\baseline\` 固化并校验 V3 基线（exe `A4AE967B…`、ini `7F4CEDB8…`）；`rollback` 只还原该基线并校验 hash，**绝不再用陈旧的 C4D1 `MapServer.pre-merc-20261225.exe`**；无条件移除 `mercenary.ini`（留证），DROP 本次记录的临时库，重启后检查无 `Mercenary: enabled` 行。自测 rollback 两次均 `ROLLBACK_OK`（§2.4）。 |
| **重建** | 客户端 `0CEB21CC…`（4,615,680 B）、clean 服务端 `674A05F3…`、ODBC 服务端 `FE6185FC…`（均 1,862,656 B）；旧候选保留未覆盖，可回退（§3）。 |
| **环境** | quick8 已由**修好的 rollback** 还原：Map `A4AE967B…` / PID 333000、INI `7F4CEDB8…`、无 `mercenary.ini`、`merc_fix_20261226` 已 DROP、QA 客户端已关；共享 4 Map 未动、真实 DB/INI/用户 gm-client 未动（§4）。 |
| **残余** | 未做独立复验（task-119）；未重跑首切片 25 项全量；自然 AGGRO 把 720 血打到 <504 很慢（自测用新增 admin-only `TESTHP` 做确定性阈值测试）；owner 治疗路径、聊天锁定时 Esc 等未专项实测（§6）。 |

## 1. 改动文件与提交（分步 commit，均在 `feature/merc-m1`）

| commit | 内容 |
|---|---|
| `f868407` | **D1 服务端** `MercenaryManager.cpp`：`SyncEntityStats()`（升级同步 `HpMax/Hp/row.hp`，`GrantExp` 升级后调用 + tick 安全网）；`MODE` 审计可区分 `by=ui`/`by=admin` |
| `0810f0f` | **D2 客户端** `Chat.cpp`：`/merc ui`/`/merc panel` 作为本地消费入口返回 `true`（与正常发送一致：结束聊天模式、`SetChatMode(CM_COMMAND,true)`）；`GmDevMerc.cpp`：面板 MODE 动作带 `ui` 标记 |
| `369ed36` | **rollback/基线** `tools/mercenary/setup-merc-isolated.ps1`：验证基线捕获/回滚、绝不使用 C4D1 旧备份、恢复 INI、无条件移除 mercenary.ini、DROP 记录库、回滚后检查无 `Mercenary: enabled` |
| `b0d1151` | 恢复 `GmDevMerc.cpp` UTF-8 BOM（补丁工具曾去掉 BOM；MSVC CP936 编译中文常量必需） |
| `6dea114` | **admin-only `TESTHP`** 测试辅助（`MERC TESTHP <owner> <hp>`，clamp 到 `MaxHpFor`；仅 loopback admin token 可达，不改任何生产规则） |
| `27e3043` | `merc-admin.ps1` 增加 `-Action TESTHP -Owner <name> -Amount <hp>` |
| `38ace8a` | setup：基线已存在时不再 Copy-Item 自身（自测发现的脚本边界） |
| `e8187df` | **D2 客户端** `EditWndMgr.cpp`：`GmDevPanelHandleEditKey` 把编辑窗 WM_KEYDOWN 路由到 `GmDevMercOnKeyDown`（Map→Merc→GM），使聊天 EDIT 持有焦点时 Esc 也能一次关面板 |
| 文档提交 | 本报告、`MERC-M1报告.md` 首部引用、`isolated-runbook.md` M1-FIX 段、`docs/mercenary/M1-FIX-report.md`；同时把 setup 默认候选切到新 ODBC 候选 |

未改：`MaxHpFor` 公式（`120 + level*30 + 职业加成`：战 40/法 -10/祭 -10/盗 0）、`TryCastHeal` 阈值/公式（`<70%`、`25+3*Lv`）、技能/职业/持久化结构、地图 V3/Santa、共享运行目录、真实 DB/INI、用户 `D:\DragonRajaGM\gm-client`、`main`。

## 2. 根因、修复与自测

### 2.1 D1 根因与实现

- **根因**（与 task-117 一致）：`HpMax=MaxHpFor(row)` 只在 `SpawnEntity/HIRE/REVIVE` 写入实体；`GrantExp` 升级只改 `row.level`，活实体 `merc->HpMax`（Lv1 值）不变。面板/`DETAIL`/`RAW` 用 `MaxHpFor(row)`（Lv20=720），战斗/`TryCastHeal` 用实体旧 `HpMax`（150）→ 实际只在 hp<105 触发、+46 封顶 150。
- **修复**（`MercenaryManager.cpp`）：
  - 新增 `SyncEntityStats(OwnerState&)`：仅对存活佣兵实体，`n->SetLevel(row.level)`；`wantMax=MaxHpFor(row)`；`hp = n->Hp + (wantMax - n->HpMax)`，clamp `1..wantMax`；写 `n->HpMax/n->Hp/st.row.hp`，标 dirty，记日志 `Mercenary: level stats sync ...`。
  - `GrantExp` 等级变化后（`UnlockSkills` 之后）调用；tick 存活实体在同步 DB hp/施放技能前再调用一次作安全网（覆盖其它潜在等级/上限变化）。
  - `TryCastHeal` 未改公式：它已用 `t->Hp/t->HpMax` 与 `25+3*Lv`；同步后 Lv20 实体上限=720 → 阈值 `<70%` 即 `hp<504`（`pct=Hp*100/HpMax`，504→70 不触发，503→69 触发），`+85`，`after>HpMax` 才截断。
  - 升级加血语义：**保留已受伤量、加满上限差值**（例：战士 Lv1 120/190 → Lv20 690/760；满血 Lv1 190/190 → 760/760）。非按比例缩放。
  - 附带 `MODE` 审计：面板按钮发 `MODE <owner> <mode> ui`，服务端审计 `by=ui`；admin 命令行仍 `by=admin`（不影响返回/协议）。
- **测试辅助 `TESTHP`**：`MERC TESTHP <owner> <hp>` 设活佣兵实体 hp（clamp `1..MaxHpFor`，同步 `row.hp`、dirty、日志 `test helper: set hp`）。仅 admin token 的 loopback GM 通道；`merc-admin.ps1 -Action TESTHP -Owner Rei -Amount 503`。用途：让 `<504`/`+85`/6s CD 可确定性复验，避免为 720 血慢速刷怪。**建议 task-119 用它复验 D1，或保留长 AGGRO 循环。**

### 2.2 D1 自测结果（候选 ODBC `FE6185FC…` + 新客户端 `0CEB21CC…`，隔离库 `merc_fix_20261226`，2026-12-26 09:38）

脚本 `D:\BuildTools\qa-batch\merc-m1-fix-qa\t-d1-server.ps1`；日志 `d1-console.log`、`evidence\heal-audit.txt`、`evidence\map-merc-fix.txt`、`db-final.txt`、截图 `screens\d1-*.png`。

| 检查 | 实测 | 结果 |
|---|---|---|
| 战士：Lv1 受伤 120/190 → EXP 19000 → Lv20 | `DETAIL`：`lv=20 hp=690 maxhp=760`；`EXP` 回执 `hp=690/760 skills=Taunt`；期望 `120+(760-190)=690` | **PASS** |
| 法师 Lv1→Lv20 | `DETAIL hp=710 maxhp=710`，`skills=MagicMissile` | **PASS** |
| 盗贼 Lv1→Lv20 | `DETAIL hp=720 maxhp=720`，`skills=RangedShot` | **PASS** |
| 祭司 Lv1→Lv20 | `DETAIL hp=720 maxhp=720`，`skills=Heal` | **PASS** |
| 阈值边界：hp=504（=70%） | `TESTHP 504` 后 1.5s：`healCount 1→1`，`DETAIL hp=504/720`，无 `MERC_SKILL Heal` | **PASS（不触发）** |
| hp=503（<70%） | `TESTHP 503` 后：审计 `2026-12-26 09:38:25.144 MERC_SKILL ... skill=Heal cost=25 cd=6s target=merc heal=85 hp=588/720`；`DETAIL hp=588/720` | **PASS（+85，封顶未越界）** |
| 第二次治疗 / CD | 第一次 09:38:25.144 → 第二次 09:38:31.949；`heal=85 hp=588/720`；`cdMs=6805`（≥6s） | **PASS** |
| 上限 clamp | `TESTHP 9999` → `OK hp=720/720`；`DETAIL hp=720/720` | **PASS** |
| 阵亡→复活 | `KILL` → `state=dead hp=0`；`REVIVE` → `DETAIL hp=720/720` | **PASS** |
| 重登 | 重开 QA 客户端后 admin `DETAIL`：`OK ... level=20 exp=0 state=active hp=720 maxhp=720 ...` | **PASS**（新客户端 PID 300676，09:42:26） |
| 面板/聊天同步 | D1 期间聊天区实际出现 `[祭司·治疗术] 恢复 85 HP (精力-25, CD 6s)`（截图 `d1-06-priest-healed-588.png`） | **PASS（实机可见）** |
| DB `hp` | 自测结束时 `mercenary` 行：`owner_name=Rei owner_char_id=319 class=3 name=Merc-Priest level=20 exp=0 state=1 mode=0 hp=720 created_at=09:38:10 dismissed_at=NULL`（`db-final.txt`） | **PASS** |

- 备注：自然 AGGRO 伤害在 Lv20/720 上限下非常慢（修复前旧实体 150 上限时 12 次即可掉 46 血；本次早期尝试 259 次 AGGRO / 56s 仅 720→618，未跨 504，故补 `TESTHP` 做确定性验证；期间 618>504 确实未触发治疗，与阈值一致）。`AGGRO` 仍可作战斗路径抽查，但 task-119 建议直接用 `TESTHP`。
- 备注：+85 从 `<504` 起算最高到 588，**不会触顶 720**；“封顶”由 `after>HpMax` 既有逻辑与 `TESTHP 9999→720` clamp 覆盖，未出现越界。
- `MaxHpFor` 未改：Lv1 战士 190 / 法师 140 / 祭司 150 / 盗贼 150；Lv20 760/710/720/720（与 QA 观察、面板/DETAIL/RAW 原值一致）。

### 2.3 D2 根因与实现、自测

- **根因（比 task-117 代码审阅更深一层）**：
  1. `/merc ui` 在 `SendChatNormal` 里 `return false`，调用方把它当“未发送”→ `SetChatMode(CM_MESSAGE)`，聊天模式未结束；首 Esc 被 `ChatWndProc` 的 `WM_KEYUP VK_ESCAPE` 消费（只退聊天模式）。
  2. 实测（`probe-focus*.ps1`）发现：**即使正常聊天发送后，Win32 焦点仍在聊天 EDIT**（`GetGUIThreadInfo`：`focus=... (Edit)`；`SetFocus2(HWND_GAME_MAIN)` 在该消息上下文不改变实际焦点）。聊天 EDIT 的 `WM_KEYDOWN` 经 `EditWndMgr.cpp` 的 `GmDevPanelHandleEditKey` 只路由到 `GmDevMapOnKeyDown`/`GmDevPanelOnKeyDown`，**没有路由到 `GmDevMercOnKeyDown`**；因此面板可见时 Esc 的 keydown 到不了佣兵面板，直到 keyup 结束聊天模式并切焦点，第二次 Esc 才生效。
- **修复**：
  - `Chat.cpp`：本地入口执行 `GmDevMercOpen()` 后 `SetChatMode(CM_COMMAND,true)` 并 `return true`（与正常聊天发送一致，聊天模式结束；`SetFocus2` 保留但非依赖）；`/merc` 其它子命令仍走服务器。
  - `EditWndMgr.cpp`：`GmDevPanelHandleEditKey` 在 Map 之后、GM 面板之前调用 `GmDevMercOnKeyDown(wParam,lParam)`（`#include "GmDevMerc.h"`）。效果：聊天 EDIT 持焦点时，Esc/热键也按 Map→Merc→GM 顺序分发；F10 仍由地图优先、F9 仍可达 GM 面板；普通聊天/F9/F10 不破坏。
  - `GmDevMerc.cpp`：面板 MODE 动作加 `ui` 后缀 → 审计 `by=ui`；服务端 admin `MODE` 仍 `by=admin`。
- **自测（新客户端 `0CEB21CC…`，09:42–09:43，真实 SendInput 键盘/鼠标 1280×720；脚本 `t-d2-entry.ps1`，日志 `d2-console2.log`）**：
  - `/merc ui`（Enter→Unicode 输入→Enter）打开面板（`d2-01`）→ **一次 Esc 关闭**（`d2-02` 已回世界）**PASS**。
  - `/merc panel` 别名打开（`d2-03`）→ **一次 Esc 关闭**（`d2-04`）**PASS**。
  - 面板打开时 F10 打开地图（`d2-05`）→ Esc 先关地图、**佣兵面板保留**（`d2-06`）→ 再 Esc 关面板（`d2-07`）**PASS**。
  - F9 打开 GM 面板（`d2-08`）→ Esc 关闭（`d2-09`）**PASS**。
  - 普通聊天发送（`d2-10/11`）正常；面板打开时发普通聊天 `fix qa panel-open chat` 成功显示（`d2-12`）→ 一次 Esc 关面板（`d2-13`）**PASS**。
  - 关闭按钮真实点击 (1121,59) 一次关闭（`d2-14` 开 → `d2-15` 关）**PASS**。
  - UI 模式按钮：真实点击「停留」→ 审计 `09:43:04.539 MERC_MODE ... mode=hold by=ui`；点击「跟随」→ `09:43:06.046 ... mode=follow by=ui`（`d2-16/17`，`d2-console2.log`）**PASS**；admin 历史行仍 `by=admin`。
  - 说明：`SetFocus2` 在 Enter 处理上下文中不会把实际焦点从 EDIT 移走（实测 `focus=Edit`），但不再影响功能；F9/F10/聊天/Esc 均经新的 EDIT 按键路由正常工作。聊天锁（`IsChatBoxLock`）场景未专项测。

### 2.4 rollback / 基线脚本修复与自测

- **旧问题**：`$mapBackup=MapServer.pre-merc-20261225.exe` 是更早 C4D1（`C4D11789…`）且只在缺失时备份一次；M1 setup 复用旧备份，rollback 会还原 C4D1（不是 V3）。`mercenary.ini` 用旧 `pre-state` 判断；rollback 不校验 hash；DROP 用参数库而非 setup 实际库。
- **新策略**（`tools/mercenary/setup-merc-isolated.ps1`）：
  - 基线固定保存在 `D:\BuildTools\quick8-test-env\baseline\`：`MapServer.exe`、`MapServer.ini`、`baseline-meta.txt`；`-ExpectedBaselineHash` 默认 `A4AE967B…`、`-ExpectedBaselineIniHash` 默认 `7F4CEDB8…`。setup 捕获/校验基线（当前 exe 是基线、或已验证的 EvidenceDir/`merc-m1-evidence\baseline` 等来源；拒绝把候选当成基线）；同时在 `-EvidenceDir\baseline` 留证。`-BaselineExe` 可用于未来换基线。
  - `rollback`：仅接受 hash 匹配的基线 exe/ini；复制后再次校验；**完全不使用** `MapServer.pre-merc-20261225.exe`（`status` 明确标注 legacy ignored）；恢复 INI；**无条件移除 `mercenary.ini`**（副本存 `mercenary.ini.removed-<ts>.txt`）；DROP `last-setup.txt` 记录的库 + 参数库（均校验 `^merc_`）；启动后统计 `Mercenary: enabled=` 行（应为 0）；写 `rollback-meta.txt`。`status` 显示基线/当前/legacy hash。
  - 自测修复了「基线已存在时 Copy-Item 自身失败」边界（`38ace8a`），并用**修好的脚本**完成两次 rollback：09:34（从旧 ODBC 候选）与 09:43（从新 `FE6185FC…` 候选）。
- **自测证据（`rollback-final.log`、`rollback-meta.txt`、`rollback-console.log`）**：
  - 09:43:54 `ROLLBACK_OK exe=A4AE967B6C87957C80C5F59F2D5392A54995A13D03AC0B98B1410AFBE98977C8 ini=7F4CEDB8CB311BD4CE13E302E5CFB364369A8A4C668716D41DD5D0B298400CF2 mercenary_ini=False merc_lines=0 map_pid=333000`
  - 终态核对：quick8 MapServer hash `A4AE967B…`、INI `7F4CEDB8…`、`mercenary.ini=False`；`merc_fix_20261226` 已不在 `SHOW DATABASES`；5400/15400 监听 PID 333000；共享 4 Map PID 175444/207392/294812/301420 仍在；`dragonraja-gm` 进程=0；`runtime-pids.json` 由脚本更新。
  - 环境基线元数据：`D:\BuildTools\quick8-test-env\baseline\baseline-meta.txt`（exe/ini hash、`mercenary_ini_before=none`）与 `last-setup.txt`。

## 3. 重建（旧候选保留未覆盖）

| 产物 | 路径 | 大小 | SHA256 | 备注 |
|---|---|---|---|---|
| 客户端（GM_DEV_BUILD，带资源） | `D:\BuildTools\merc-m1-fix-client-build\out\dragonraja-gm.exe` | 4,615,680 B | `0CEB21CC4C31119B4DBF865955D4D11E85762215126C49D6555E22A11A0B3555` | `build-info-gm.json`：`gitHead=e8187df…`、`gitDirty=false`、`builtAtUtc=2026-12-26T01:41:39Z`；102 sources/103 objects；link OK |
| 服务端 **clean**（正式部署用） | `D:\BuildTools\merc-m1-fix-server-clean\out\MapServer.exe` | 1,862,656 B | `674A05F3A7713B05611E3E4B76C0B9E1CBFED9353CB74E13F3F406106775368A` | 118 sources，无 ODBC patch；`MySqlOdbcConnection.h` 干净；未用于 quick8 |
| 服务端 **ODBC**（隔离 QA 用） | `D:\BuildTools\merc-m1-fix-server-odbc\out\MapServer.exe` | 1,862,656 B | `FE6185FC832BE430DFACCCA7EEC723B1715118CDFC711529828D167460359D04` | `map-odbc-dsn.patch` 仅构建时 `git apply` → 构建后 `git checkout` 还原；`dirtyOdbc=[]`；本次隔离验证用的就是它 |

- 旧候选仍在原处未覆盖：客户端 `D:\BuildTools\merc-m1-client-build\out\dragonraja-gm.exe`（`369D2FF2…`，4,614,144 B）；ODBC 服务端 `D:\BuildTools\merc-m1-server-build\out\MapServer.exe`（`8074E76F…`，1,861,120 B）——如需可回退旧候选。
- 构建日志/信息：`D:\BuildTools\merc-m1-fix-evidence\build-info-client.json`、`build-clean.log`、`build-odbc.log`；`setup-merc-isolated.ps1` 默认 `-MercExe/-ExpectedHash` 已切到新 ODBC 候选；clean 用 `-MercExe D:\BuildTools\merc-m1-fix-server-clean\out\MapServer.exe -ExpectedHash 674A05F3…`（或 `-AllowOtherHash`）。
- clean 未在 quick8 实机（quick8 需 ODBC/DSN）；正式共享部署前请按部署清单用 clean 并复核 hash。

## 4. 环境与证据

- 隔离环境：仅 `D:\BuildTools\quick8-test-env`（3300/4200/7200/7201/5400/13306）+ 临时库 `merc_fix_20261226`（自建、已 DROP）；未写共享 `D:\DragonRajaServer` / 真实库 / 用户客户端。
- QA 客户端副本：`D:\BuildTools\qa-batch\merc-m1-fix-qa\client`（新 exe `0CEB21CC…`；资源目录为 junction；仅本地副本）；测试结束已关闭（`dragonraja-gm`=0）。`DR_MERC_UI` 未使用，入口全为真实键盘/鼠标。
- 证据目录：`D:\BuildTools\merc-m1-fix-evidence\`（并复制到 `D:\DragonRajaGM\docs\MERC-M1-FIX-evidence\`）：
  - `screens\`：`d1-00…08`（升级/治疗/复活）、`d2-00…18`（一次 Esc/F10/F9/聊天/关闭按钮/MODE）、`probe-*`（焦点诊断）；`db-final.txt`、`setup-meta.txt`、`rollback-meta.txt`、`rollback-final.log`、`baseline\`（A4AE exe/ini/meta）、`mercenary.ini.removed-*.txt`、`qa-scripts\`（t-d1-server.ps1、t-d2-entry.ps1、qa-lib.ps1、console 日志、heal-audit、map-merc-fix、admin-calls）。
  - 可复现脚本目录：`D:\BuildTools\qa-batch\merc-m1-fix-qa\`（`launch.ps1`、`t-d1-server.ps1`、`t-d2-entry.ps1`、`probe-focus*.ps1`）。
- 环境还原记录：`D:\BuildTools\merc-m1-fix-evidence\rollback-meta.txt`（终态：`exe=A4AE…`、`ini=7F4C…`、`mercenary_ini_present=False`、`temp_db_dropped=True`、`temp_dbs=merc_fix_20261226`、`map_pid=333000`、`merc_init_lines_after_restore=0`）。

### 给 task-119 的复跑建议命令

```powershell
# 1) setup（新 ODBC 候选；自带基线校验/记录）
powershell -NoProfile -ExecutionPolicy Bypass -File D:\Dragonraja-worktrees\merc-m1\tools\mercenary\setup-merc-isolated.ps1 `
  -Action setup -MercDb merc_qa_m1_fix_20261226 -EvidenceDir D:\BuildTools\merc-m1-qa-fix-evidence `
  -MercExe D:\BuildTools\merc-m1-fix-server-odbc\out\MapServer.exe -ExpectedHash FE6185FC832BE430DFACCCA7EEC723B1715118CDFC711529828D167460359D04
# 2) QA 客户端：复制 merc-m1-fix-qa\client 或 merc-m1-client-test（仅换 exe 为 0CEB21CC…）；用真实键盘测 /merc ui → Esc
# 3) D1：HIRE warrior force；TESTHP Rei 120；EXP Rei 19000 → DETAIL 应 690/760；priest：EXP 19000 → TESTHP 504 不治疗、TESTHP 503 → 审计 heal=85 hp=588/720；等 6s 后再 TESTHP 503 第二次 +85；KILL/REVIVE → 720/720
# 4) rollback（必须用修好的脚本，不要手抄旧 baseline）：
powershell -NoProfile -ExecutionPolicy Bypass -File D:\Dragonraja-worktrees\merc-m1\tools\mercenary\setup-merc-isolated.ps1 `
  -Action rollback -MercDb merc_qa_m1_fix_20261226 -EvidenceDir D:\BuildTools\merc-m1-qa-fix-evidence
```

- 注意：`TESTHP` 是 task-118 新增的 **admin-only 测试辅助**（`merc-admin.ps1 -Action TESTHP -Amount 503` 或 `-Action RAW -Args "TESTHP Rei 503"`），生产玩家路径不可达；task-119 可选用它；若纯 AGGRO，720 血掉到 <504 需较长时间（自测 259 次/56s 仅到 618）。
- 基线在 `D:\BuildTools\quick8-test-env\baseline\`（不随 EvidenceDir 变）；不要用 `MapServer.pre-merc-20261225.exe`（C4D1 `C4D11789…`）。

## 5. 未完成项核对（与 M1 报告一致，未扩大范围）

- 装备穿脱/更换（8 槽仅查看）、Lv40–100 技能效果（M2）、中文实体名、新美术/纸娃娃：**未做**（与 M1 声明一致）。
- 首切片 25 项全量、地图 V3 物件/笔刷/悬停/倍率：本轮未逐项重跑；仅 D2 覆盖 F9/F10/聊天/输入 spot 及 M1 相关路径。
- observer/自然 AI/真实 `/merc` 聊天/`ReviveCost>0`/真实击杀归属任务计数：未实机（同 M1 报告）。

## 6. 残余 / 风险（如实）

1. **无独立复验**：本次自测为修复方自测；task-119 仍需独立验证 D1/D2/rollback 与候选 hash。
2. **AGGRO 慢**：Lv20/720 血下依赖 AGGRO 触发 Heal 不现实（259 次/56s 仅 720→618）；已加 admin-only `TESTHP` 供确定性阈值测试，请在复验报告中标注其用途。真实战斗路径（HP 由战斗扣减）本次未观测到 `<504` 触发，但 `TryCastHeal` 代码路径/阈值与 `TESTHP` 后 tick 相同（均读活实体 `Hp/HpMax`）；如要求纯战斗触发，可延长 AGGRO 或让多怪同时攻击（未做）。
3. **治疗封顶**：Lv20 `+85` 从 `<504` 起算最高 588，不会触及 720 上限；“封顶”仅由既有 `after>HpMax` 逻辑 + `TESTHP 9999→720` clamp 验证，未构造接近满血的 `<504` 场景（逻辑上不可能越界）。
4. **owner 治疗路径未专项实测**：`TryCastHeal` 对 owner/merc 取最低 HP%，公式未改；本次仅验证 merc 目标。`SendCharacterCondition` 飘字/聊天提示：聊天提示实机可见（`d1-06`），±HP 飘字未截图确认（QA 原观察同）。
5. **D2 聊天锁（`IsChatBoxLock`）**：未测；正常聊天/F9/F10/面板内聊天均通过。`SetFocus2` 在该上下文不生效（焦点仍在 EDIT），但经 EDIT 按键路由后 Esc 一次关；若后续改动 `GmDevPanelHandleEditKey` 顺序需回归 F10（先关地图）与 F9。
6. **`by=ui` 仅覆盖 MODE**：HIRE/DISMISS/REVIVE 审计仍与 admin 通道不可区分（本轮可选范围仅 MODE）。
7. **clean 服务端**未在 quick8 实机（无 DSN）；ODBC 候选经本轮自测；正式部署用 clean 并重新核对 hash/配置。
8. **DB 中间值**：本轮仅终态快照（`hp=720`）；未抓战斗中间 DB 值/3s 节流；重登恢复为满血场景（720/720），未测带伤重登。
9. 本轮测试期间因补 `TESTHP` 重建了服务端与客户端，`setup` 自测两次、`rollback` 两次；基线目录/`last-setup.txt` 留在 quick8 的 `baseline\` 供后续脚本使用（不属运行态污染）。

## 7. 关键文件索引

- 报告：本文件 `D:\DragonRajaGM\docs\MERC-M1-FIX报告.md`；副本 `D:\Dragonraja-worktrees\merc-m1\docs\mercenary\M1-FIX-report.md`
- 原 M1 报告：`D:\DragonRajaGM\docs\MERC-M1报告.md`（首部已加 FIX 引用）；runbook：`D:\Dragonraja-worktrees\merc-m1\docs\mercenary\isolated-runbook.md`（顶部 M1-FIX 段）
- 代码：`服务端/Mapserver/HigherLayers/MercenaryManager.cpp`、`服务端/Client/Debug/{Chat.cpp,EditWndMgr.cpp,GmDevMerc.cpp}`、`tools/mercenary/{setup-merc-isolated.ps1,merc-admin.ps1}`
- 证据：`D:\BuildTools\merc-m1-fix-evidence\`、`D:\DragonRajaGM\docs\MERC-M1-FIX-evidence\`、`D:\BuildTools\qa-batch\merc-m1-fix-qa\`
- QA 原报告：`D:\BuildTools\qa-batch\REPORT-merc-m1.md`（task-117）
