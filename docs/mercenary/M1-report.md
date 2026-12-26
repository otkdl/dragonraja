> **FIX 更新（task-118，2026-12-26）**：task-117 的 D1/D2 与 rollback 基线隐患已修，并重建候选——详见 `D:\DragonRajaGM\docs\MERC-M1-FIX报告.md`。新客户端 `0CEB21CC…`（4,615,680 B）、clean 服务端 `674A05F3…`（1,862,656 B）、ODBC 服务端 `FE6185FC…`（1,862,656 B）；原候选保留可回退。下文中“候选 exe / 未实机项”为 task-113 当时状态；D1（升级后 HpMax/Heal）与 D2（一次 Esc）以 FIX 报告为准，独立复验见 task-119。

# 佣兵系统 M1 实施报告（task-113）

- 日期：2026-12-26（Asia/Shanghai；主实现 02:48–03:06，随后会话暂停，08:50 收尾/还原/交付）
- 分支/worktree：`feature/merc-m1` @ `D:\Dragonraja-worktrees\merc-m1`
- 代码基线：从最新部署线 `feature/map-editor-v3` **`2695263`** 新建，合入第一切片 `feature/batch-mercenary`（功能 `4ca84b5` + 脚本/文档 `09d3a74`/`596b105`），merge commit **`b772521`**，**无冲突**，地图 V2/Santa V2 提交完整保留。
- 本次提交（未合 main / 未部署共享 / 未推送）：
  - **`feab4e8`** 服务端（`MercenaryManager.cpp`）
  - **`fba2d88`** 客户端（`GmDevMerc.*`、`GmDevClient.*`、`dragon.cpp`、`gameproc.cpp`、`Chat.cpp`）
  - 文档/脚本提交：见 §7（本报告、runbook、tools 修复）
- 状态：**M1 首个可实机纵切完成**——客户端三合一面板 + 四职业 Lv20 技能（效果/冷却/精力/提示/审计）+ 非阻断数据清理 + 脚本 BOM/RAW 修复；**装备更换、Lv40–100 技能效果、中文实体名、独立新美术未完成**（详见 §5）；独立 QA 由 task-115 执行。

## 0. 结论摘要（给 lead）

- **可实机核心已落地并在隔离 quick8 实机自测通过**：GM 客户端 1280×720 进世界 → 佣兵面板（酒吧四职业卡/面板技能+8 装备槽/医院复活）绘制正常；HIRE 战士→Lv20→AGGRO 触发 **挑衅**；换法师/盗贼 Lv20 自动施放 **魔法飞弹×3 / 远程射击×3**；祭司 Lv20 解锁 **治疗术**；KILL→阵亡界面→REVIVE→保留 Lv20/exp/技能/装备；DISMISS 归档。
- **数据修复实机确认**：首次 HIRE 后 `owner_char_id=319`（旧为 0）、`created_at` 已写；最终 DISMISS 后 `state=0/dismissed_at` 已写；KILL 审计 `killer=admin-test`（旧 unknown）；`DETAIL` 返回 hp/energy/eq 等。
- **未实机验证项已如实列出**（§4.7/§5）：装备穿脱更换、Lv40–100 技能效果、`/merc ui` 聊天入口与面板按钮真实点击（自测用 `DR_MERC_UI=1` + admin MERC 驱动）、治疗术实际触发、observer/自然 AI/真实 `/merc` 聊天/ReviveCost>0/真实击杀归属任务计数、中文角色名。
- **候选 exe**：服务端 ODBC `8074E76F…`（1,861,120 B）/ 客户端 GM `369D2FF2…`（4,614,144 B）；clean 客户端不受影响（全部改动在 `GM_DEV_BUILD` 或 `ifdef` 内）。
- **环境**：仅用 quick8 隔离栈 + 临时库 `merc_m1_tmp_20261226`；已还原为基线（Map `A4AE967B…`、INI `7F4CEDB8…`、无 `mercenary.ini`、临时库已 DROP、Map PID 334044）；共享服/真实 DB/用户 `D:\DragonRajaGM\gm-client` 未动。

## 1. 设计 / 切片计划（实现前已落盘）

第一切片已有服务端完整纵切（持久化/雇佣/跟随/AGGRO/归属/独立经验/Lv20 解锁/复活/重登）与 GM 管理通道（`GM\t<token>\tMERC\t<base64(args)>`）。M1 不重写，分四个独立切片：

- **S1 服务器数据正确性**：修 QA 观察——`owner_char_id=0`、`created_at=NULL`、`dismissed_at` 不写、DB `hp` 不实时；登录恢复 `row.hp`（clamp 1..HpMax）而非一律满血；`KILL` 审计 killer 标为 admin 测试路径。
- **S2 职业技能**：M1 先落地四职业 **Lv.20 技能** 的自动施放：实际效果 + 冷却 + 精力消耗 + 提示/审计。复用已有战斗管线（`SendNpcAttack` → `RecvNpcAttack`→`FilterNpcAttack`→Battle，继承伤害/归属/任务/经验）与 `SendCharacterCondition`（客户端已有 ±HP 飘字/血条），不新增包：
  - 战士·挑衅 Taunt：范围怪物强制转火佣兵（写 `targetid = npcId+10000`，怪物 AI 自然攻击佣兵）；CD 12s，精力 25。
  - 法师·魔法飞弹 MagicMissile：9 格判定内追加一次真实攻击；CD 3s，精力 20。
  - 祭司·治疗术 Heal：主人/佣兵中血量百分比最低且 <70% 者回复 `25+3*Lv`（`SendCharacterCondition(+heal)`）；CD 6s，精力 25。
  - 盗贼·远程射击 RangedShot：9 格判定内追加一次真实攻击；CD 2.5s，精力 15；盗贼/法师普攻射程改 8/7 格（不再贴身）。
  - 精力 0..100、每秒 +5（内存态，重登回满）；施放写 `MERC_SKILL` 审计；战士/祭司每次都提示、法盗首施/20s 节流提示。
  - Lv40–100 保持解锁/审计/UI 展示，不实装效果（M2，报告明确）。
- **S3 客户端 UI（GM_DEV_BUILD）**：新增独立 `GmDevMerc.cpp/.h`（不改 F9 GM 面板/F10 编辑器逻辑）：
  - 入口：聊天输入 `/merc ui`（客户端拦截打开；`/merc` 其他命令原样走服务器；不占 1–8 快捷格）；`Esc` 或「关闭」退出；不吞聊天/输入/F10。
  - 单窗口三块：左=**佣兵酒吧**四职业卡（中文名/定位/初始 Lv.1/5 技能概览/选择+雇佣）；右上=**佣兵面板**（中文职业名、等级、经验条、状态、模式、HP、精力、5 技能锁定/解锁、8 装备槽查看、跟随/停留/停手/解雇/刷新）；右下=**医院**（阵亡时显示复活按钮+保留说明）。
  - 数据：新 `MERC DETAIL <owner>` 返回紧凑 key=value；动作 `HIRE/DISMISS/REVIVE/MODE`，由服务端原有 NPC 距离/唯一佣兵/DB 校验；走现有 loopback GM token 通道（gm-client 已配），owner 用 `Hero->name` 原始字节（GBK/中文角色名可用）。
  - 1280×720 逻辑坐标绘制（同 GmDevPanel 的 GDI 有序绘制/缩放方式），不新增美术资源。
- **S4 脚本/文档/构建**：核查第一切片 setup 修复（先停后拷、代理大小写、rollback 挂起、ODBC/clean 说明、HP190 笔误）是否随合入保留；仍有缺则补。构建隔离客户端 + ODBC 服务端候选；自测（隔离实机 + 静态/日志/DB/审计）。

## 2. 已完成

### 2.1 服务端数据修复（`MercenaryManager.cpp`）

| 项 | 实现 | 位置 | 实机证据 |
|---|---|---|---|
| `owner_char_id=0`（首 hire） | `ComputeHire` 写 `st.row.ownerCharId = st.ownerCharId`；tick 对旧行补写并标 dirty | L830、L1390 | 03:05:02 首次 HIRE 后 `DETAIL` 即 `owner_char_id=319`（旧 QA 为 0） |
| `created_at=NULL` | `INSERT` 写入 `created_at=NOW()`，`ON DUPLICATE` 用 `IFNULL(created_at,NOW())` 不覆盖原值 | L284–300 | DB 最终 `created_at=2026-12-26 03:04:59` |
| `dismissed_at` 一直 NULL | `state=0` 时写 `dismissed_at=NOW()`；active/dead 写 NULL（重雇清空） | L290、L299 | 最终 DISMISS 后 `state=0, dismissed_at=2026-12-26 03:05:46` |
| DB `hp` 不实时 | tick 中 `st.row.hp = merc->Hp` 标 dirty，节流 3s 落库（原 5s）；离线/死亡/复活/操作即时保存 | L1430、L1460 | 代码审 + 最终 DB `hp=720` 与復活后 DETAIL 一致；**战斗中 DB 中间值未单独快照**（QA 可复核） |
| 登录/重生一律满血 | `SpawnEntity` 按 `row.hp` 恢复（clamp 1..HpMax），仅无效值才满血 | L~650 | 代码审；REVIVE 后 hp=720/720；未做“带伤重登”实机 |
| `KILL` 审计 `killer=unknown` | 无 killer 的管理测试路径记 `killer=admin-test`；真实击杀仍记 killer 名 | L1010 | 审计 `MERC_DEATH ... killer=admin-test lv=20 exp=9` |
| 面板数据接口 | 新增 `MERC DETAIL <owner>` → `OK class=.. name=.. lv=.. exp=.. need=.. state=.. mode=.. hp=.. maxhp=.. energy=.. owner_char_id=.. eq=a,..,h`；未雇佣返回 `OK none` | L1110 | 自测日志多次 `DETAIL` 返回符合 |

### 2.2 四职业 Lv.20 技能（`TryCastClassSkill` L1241 / `TryCastHeal` L1310 / tick 调用）

| 职业 | 技能 | 实际效果 | 触发条件 | 冷却/消耗 | 自测实机结果 |
|---|---|---|---|---|---|
| 战士 | 挑衅 Taunt | 6 格内正在交战（主人/佣兵目标、当前目标）的普通怪 `targetid→佣兵`，数量写审计/提示 | Lv≥20、有目标、6 格内、有怪被转火 | 12s / 25 精力 | **PASS** 审计 `skill=Taunt cost=25 cd=12s targets=1`；日志 `targets=1 energy=75` |
| 法师 | 魔法飞弹 MagicMissile | 对当前普通怪追加一次真实 `SendNpcAttack`（伤害/飘字/击杀归属/独立经验走原管线） | Lv≥20、目标 9 格内 | 3s / 20 精力 | **PASS** ×3：`MagicMissile ... target=Peen`，日志 `energy=80→75→70`；期间有 combat exp +3/+4 |
| 祭司 | 治疗术 Heal | 取主人/佣兵中 HP% 最低且 <70% 者，回复 `25+3*Lv`（Lv20=85），`SendCharacterCondition(+heal)` 客户端飘字/血条 | Lv≥20、最低者 <70%、6s CD、有精力 | 6s / 25 精力 | **未触发（自测中 HP 未降到 70% 以下：150→149/720）**；仅验证 Lv20 `Heal` 解锁/审计。代码路径同测试过的事件循环，待 QA 补实机 |
| 盗贼 | 远程射击 RangedShot | 对当前普通怪追加一次真实攻击（9 格判定） | Lv≥20、目标 9 格内 | 2.5s / 15 精力 | **PASS** ×3：`RangedShot ... target=Peen`，日志 `energy=85` |

- 普攻射程：`MercAttackRangePx`（L775）战士 `2格+12`、法师 7 格、祭司 4 格、盗贼 8 格；远程攻击复用 `SendNpcAttack`（实测法师/盗贼在>2格处仍命中并击杀经验入账，见 `combat` exp 行）。
- 审计统一 `MERC_SKILL`（`skill=.. cost=.. cd=.. target=/targets=`）；日志 `Mercenary: skill cast ...`。
- 实机审计 2026-12-26 共：`MERC_HIRE 4 / SPAWN 5 / LEVEL_UP 4 / SKILL_UNLOCK 4 / TEST_AGGRO 12 / SKILL 7 / DISMISS 4 / CLASS_RESET 3 / DEATH 1 / REVIVE 1`。

### 2.3 客户端 UI（`GmDevMerc.cpp` 约 660 行 + 6 处接线）

- 入口与生命周期：
  - `Chat.cpp` `SendChatNormal`（L~1188，`GM_DEV_BUILD`）拦截 `/merc ui` / `/merc panel` → `GmDevMercOpen()`，清空输入框、`return false`（不发送服务器）；其它 `/merc ...` 原样走服务器。
  - `dragon.cpp`：鼠标 hooks 在 `GmDevPanelMouse` 之前（面板可见时鼠标模态消费，不泄漏给世界/HUD；其他面板隐藏时无影响）；WM_KEYDOWN 里在 Map/Panel 之前调 `GmDevMercOnKeyDown`（`Esc` 关闭；F10/F9 不拦截）。
  - `gameproc.cpp`：`GmDevMercTick()`（2s 自动刷新 DETAIL；`DR_MERC_UI=1` 测试钩子进世界自动开一次）与 `GmDevMercRender()`（在 GmDevPanel 之后，最上层）。
- 面板内容：见 §4.3 截图（1280×720）。
  - 左：酒吧四职业卡（中文职业/定位/5 技能中文名/初始 Lv.1/已实装 Lv.20 技能/当前佣兵标记/已选择高亮）+「雇佣所选职业：<职业>」。
  - 右上：中文职业佣兵名、`Merc-*` 名、Lv、状态（存活/已阵亡）、HP 条、精力、经验条、5 技能（已解锁绿/未解锁灰 + CD/精力说明）、8 装备槽（有值显示 `#id`，空槽）、跟随/停留/停手/解雇（二次确认）/刷新。
  - 右下：医院复活区（存活/未雇说明；阵亡显示“等级/经验/技能/装备全部保留”+复活按钮）。
  - 底部：状态/错误回复行（`[Merc]` 服务端提示仍走聊天）。
- 数据/动作：`GmDevClient` 新导出 `GmDevAdminOp(port, op, reply, err)`；`GmDevMerc.cpp` 内 base64 + `ResolvePort`（按当前地图 `GmDevFindPortForMap`，失败探测 adminPorts）；owner 用 `Hero->name` 原始字节。
- 中文：职业/技能/角色定位/按钮/提示全中文；**实体名/DB 名仍为 `Merc-Warrior` 等 ASCII**（首切片兼容）；中文角色名 owner 走原字节匹配（未实机中文角色）。
- 已知 UI 自我限制（如实）：未做装备槽图标/纸娃娃预览（仅文字槽位）；未做滚动/分页（1280×720 全量显示）；`DR_MERC_UI` 为 QA 测试钩子（仅 GM_DEV_BUILD）。

### 2.4 脚本 / runbook 修复

- 第一切片的修复随合入保留：`Stop-EnvMap` 在复制 exe 前（先停后拷）、代理大小写变量清理 + ShellExecute 回退、rollback 不再用挂起的 `cmd start`、runbook 的 ODBC/clean 说明与 HP190 笔误已修正。
- **M1 新发现并修复**：
  1. `tools\mercenary\{setup-merc-isolated,merc-admin,merc-evidence}.ps1` **缺 UTF-8 BOM** → Windows PowerShell 5.1 下 `setup` 把 `..\..\服务端\Mapserver\sql` 读成乱码，报 `schema missing: ...\鏈嶅姟绔痋Mapserver\sql\mercenary-schema.sql`（本轮真实复现）。加 BOM 后 `-Action setup` 直接成功。
  2. `merc-admin.ps1` 的 `-Action RAW -Args "..."`：参数名 `$Args` 被 PowerShell 自动变量遮蔽、恒空 → 改 `[Alias('Args')][string]$RawArgs`；并新增 `-Action DETAIL`（供面板/QA 读 hp/energy/eq）。
  3. `setup-merc-isolated.ps1` 默认 `-MercExe`/`-ExpectedHash` 切到 M1 候选；`-MercDb` 默认 `merc_tmp_20261226`。
- `docs/mercenary/isolated-runbook.md` 顶部新增「M1（task-113）更新」段（候选、脚本、入口、技能、数据修复、未完成/待 QA）。

### 2.5 第一切片 25 项不回归

- 未改：持久化结构/表、跟随/停留/停手、玩家不可攻击佣兵、怪物可选佣兵（`NPC_IsWhoNearPC`）、AGGRO 路径、归属重定向（`addEXP`/`killCharacter`）、独立经验 25%、Lv20 解锁、复活保留、同职业重雇/换职重置、重登持久化。
- 本轮实机复跑：HIRE/Lv20/AGGRO/combat exp（+1/+3/+4）/KILL→DEAD→REVIVE 保留 Lv20+exp9+技能/换职 CLASS_RESET/重雇/DISMISS 均正常；`DETAIL`/DB 字段与审计一致。

## 3. 构建

| 产物 | 路径 | 大小 | SHA256 |
|---|---|---|---|
| 服务端候选（ODBC，quick8 可直启） | `D:\BuildTools\merc-m1-server-build\out\MapServer.exe` | 1,861,120 B | `8074E76FC73E623F4EED04F6116968D88EC30F0E8172D504B2BC92D23BE4FB11` |
| 客户端候选（GM_DEV_BUILD，带资源） | `D:\BuildTools\merc-m1-client-build\out\dragonraja-gm.exe` | 4,614,144 B | `369D2FF29DA6328D894EA2E418367DBB9A34EF50FD7915B822359C39580CB66A` |

- 服务端：118 sources → compile OK（118 objects）→ link OK；`map-odbc-dsn.patch` **仅构建时临时应用**于 `服务端/Library/Shared/MySqlOdbcConnection.h`，构建后已 `git checkout` 还原（未提交）。clean 构建未做（ODBC 候选已满足 quick8；正式部署如需 clean 可移除该 patch 重编）。
- 客户端：102 sources → 103 objects → rc/link OK（17.5s）；`build-info-gm.json` 记录构建时 HEAD `b772521`+工作区改动；**提交后源码内容与 `feab4e8`/`fba2d88` 完全一致、未再改**（构建在 commit 前，文件字节未变）。
- 仅构建 GM 客户端；普通 Release 未构建（所有客户端改动位于 `GM_DEV_BUILD` 条件内，普通构建源文件不变、行为不变；`GmDevMerc.cpp` 整文件 `#ifdef GM_DEV_BUILD`）。
- 测试专用副本：`D:\BuildTools\merc-m1-client-test`（自 quick8 QA 快照复制 + 资源 junction；窗口类名打 `DRAGONRAJA_QA113` 以与用户 gm-client 并存，单实例检查需要；**仅测试副本**，不是交付候选）。

## 4. 自测与实机证据

### 4.1 隔离环境
- quick8 隔离栈（3300/4200/7200/7201/5400 + MySQL 13306）；临时独立库 **`merc_m1_tmp_20261226`**（`DbName` 配置，`dragonraja*` 未改）。
- `setup-merc-isolated.ps1 -Action setup -MercExe <M1> -ExpectedHash <M1> -MercDb merc_m1_tmp_20261226 -EvidenceDir D:\BuildTools\merc-m1-evidence` → `SETUP_OK`；日志 `Mercenary: enabled=1 auto_migrate=0 db=merc_m1_tmp_20261226 ...`。
- QA 客户端副本：`D:\BuildTools\merc-m1-client-test`（账号 test01 / 角色 Rei；GM token 只读复用 `D:\DragonRajaGM\gm-client\gm-token.txt`，未输出/未改）；启动 `-w`，`DR_MERC_UI=1` 自动开面板。
- 证据归档：`D:\DragonRajaGM\docs\MERC-M1-evidence\live\`（截图 14 张、selftest 日志、审计、地图日志节选、DB 快照、脚本）；原始 `D:\BuildTools\merc-m1-evidence\`、`D:\BuildTools\merc-m1-work\`。

### 4.2 实机步骤与结果（selftest-live3，2026-12-26 03:04:57–03:05:46）

| 步骤 | 结果 |
|---|---|
| 登录→选角→选城→最近离线→进世界 | PASS；`WORLD_VISIBLE=True`（脚本用 14s 上限因面板遮挡绿色检测）；GM 面板自动打开 `01-panel-auto-open.png` |
| 面板初始（未雇佣） | 四职业卡/中文/说明/医院区/关闭/雇佣按钮均正常；`m1-world.png`/`01-panel-auto-open.png` |
| `STATUS` | `OK Rei not hired` |
| HIRE warrior force | `OK hired Merc-Warrior Lv.1`；2.9s 后 02 截图显示面板已刷新为 `战士佣兵 Merc-Warrior Lv.1 / HP 190`；DETAIL 首次即 `owner_char_id=319 hp=190 energy=100 eq=0..0` |
| EXP 19000 | `Merc-Warrior Lv.20 exp=0/2000 skills=Taunt`；`MERC_LEVEL_UP`+`MERC_SKILL_UNLOCK`；03 截图显示 Lv.20 技能解锁/经验/HP 760 |
| AGGRO ×3 | `monster=22 npc_nearest=10332 attack_sent=1`；**Taunt 自动施放**（`targets=1`, energy 75）；04 截图 |
| 换法师（DISMISS+HIRE mage force+EXP 19000+AGGRO×3） | `Merc-Mage Lv.20 hp=140/710 skills=MagicMissile`；**MagicMissile×3**，combat exp +3/+4；05-mage 截图 |
| 换盗贼（同上） | `Merc-Rogue Lv.20 hp=150/720 skills=RangedShot`；**RangedShot×3**；05-rogue 截图 |
| 换祭司（同上） | `Merc-Priest Lv.20 hp=150/720 skills=Heal`；AGGRO×3 HP 150→149（**未触发治疗**）；05-priest 截图 |
| KILL（管理测试路径） | `state=dead hp=0`；审计 `killer=admin-test lv=20 exp=9`；06 截图显示“已阵亡（需医院复活）”、红色医院区、复活按钮 |
| REVIVE force | `OK revived Merc-Priest Lv.20`；DETAIL `hp=720/720 exp=9 level=20`；07 截图显示存活 |
| DISMISS | `OK dismissed ... archive kept`；08 截图；DB `state=0, dismissed_at=2026-12-26 03:05:46` |

### 4.3 截图（`D:\DragonRajaGM\docs\MERC-M1-evidence\live\`）

- `00-panel-auto-open.png`（首次进世界 未雇佣；在 `D:\BuildTools\merc-m1-evidence\live\` 也有一份）、`m1-login-filled.png`、`m1-city.png`、`m1-world.png`
- `01-panel-auto-open.png`、`02-hire-warrior.png`、`03-warrior-lv20.png`（Lv20 已解锁/技能/HP 760/经验条/装备槽/按钮）、`04-warrior-skill.png`、`05-mage-lv20.png`、`05-rogue-lv20.png`、`05-priest-lv20.png`、`06-dead-hospital.png`、`07-revived.png`、`08-dismissed.png`
- 画面 1280×720：面板 (120,40)–(1160,680)；不遮顶部小地图名/坐标、左下聊天（聊天仍可见/可输入）、右侧原 HUD 部分与快捷栏（面板模态仅盖中间）。**未验证**：F10 在面板打开时仍打开、F9 面板叠加、面板打开时聊天输入（自测未点）。

### 4.4 审计节选（`audit-m22\merc-audit-scholium2.jsonl`，2026-12-26 行 → `live\merc-audit-20261226.jsonl`）

```
03:04:59 MERC_HIRE class=Warrior name=Merc-Warrior lv=1 spawned=1
03:05:02 MERC_SKILL_UNLOCK skill=Taunt level=20 merc_lv=20
03:05:06 MERC_SKILL skill=Taunt cost=25 cd=12s targets=1
03:05:13 MERC_CLASS_RESET old=Merc-Warrior old_lv=20 new=Mage ; MERC_HIRE class=Mage
03:05:14/17/20 MERC_SKILL skill=MagicMissile cost=20 cd=3s target=Peen  (energy 80/75/70)
03:05:22/25/29 MERC_SKILL skill=RangedShot cost=15 cd=2.5s target=Peen (energy 85)
03:05:31 MERC_SKILL_UNLOCK skill=Heal level=20 merc_lv=20
03:05:39 MERC_DEATH npc=332 killer=admin-test lv=20 exp=9 keep_level_exp_skills_equip=1
03:05:41 MERC_REVIVE name=Merc-Priest lv=20 exp=9 state_kept=level,exp,skills,equip spawned=1
03:05:44 MERC_DISMISS name=Merc-Priest lv=20 archive_kept=1
```

### 4.5 最终 DB 快照（自测后 DISMISS；`live\db-final.txt`；随后回滚 DROP）

```
owner_name=Rei owner_char_id=319 merc_class=3 name=Merc-Priest level=20 exp=9 state=0 mode=0
hp=720 created_at=2026-12-26 03:04:59 dismissed_at=2026-12-26 03:05:46
```

### 4.6 环境还原（2026-12-26 08:52–08:53）

- 停测试 Map（PID 304232）→ 还原基线 `MapServer.exe`（**A4AE967B6C87957C80C5F59F2D5392A54995A13D03AC0B98B1410AFBE98977C8**, 1,756,672 B；基线备份在 `D:\BuildTools\merc-m1-evidence\baseline\`）与 `MapServer.ini`（**7F4CEDB8…**）→ 移除 `mercenary.ini`（副本留证）→ `DROP DATABASE merc_m1_tmp_20261226` → 启动 quick8 Map（PID **334044**，5400/15400 监听；日志 `AdminControl: listening`，无 `Mercenary:` 行；`MERC` 返回 `UNKNOWN_OP` 证明为旧基线）→ `runtime-pids.json` MapServer=334044。
- 13306 仅 `dragonraja/dragonraja_log/dragonraja_total` 等系统库；无 `merc_*`。无测试 `dragonraja-gm` 残留；共享 4 Map PID 175444/207392/294812/301420 全程未动。
- 用户 `D:\DragonRajaGM\gm-client` 未覆盖/未改；其客户端进程在会话暂停期间自行退出（非本任务操作）；测试副本在 `D:\BuildTools\merc-m1-client-test`（含 class patch，勿当交付）。
- 注：`MapServer.pre-merc-20261225.exe` 是更早的 C4D1 备份（脚本未覆盖）；本次基线以 `baseline\MapServer.exe`（A4AE）为准，已还原。

### 4.7 未能在本轮实机验证（交 task-115 / 残留）

- 面板**按钮/卡片真实点击**与 `/merc ui` 聊天入口、`Esc`/关闭/Esc 与 F10/F9/聊天输入并存（自测用 `DR_MERC_UI=1` 自动开 + admin MERC 驱动）。
- 祭司**治疗术实际触发**（第二次 heal 测试因环境登录未进世界失败，见 `live\heal-test-attempt.log`；非技能代码报错）。可复现方式：祭司 Lv20 后让佣兵/主人 HP 降到 <70%（多只怪/多次 AGGRO/主人受击），审计应出现 `MERC_SKILL skill=Heal ...`、聊天 `[祭司·治疗术]`、HP 回升。
- 战斗中的 DB `hp` 中间值（代码 ≤3s 落库；最终一致）。
- 真实 `/merc` 聊天命令、observer 可见性、自然主动 AI 怪选佣兵、`ReviveCost>0`、真实怪物击杀的 KillerName/任务计数（第一切片逻辑未改，仍待 QA）。
- 四职业世界独立外观的视觉核对（延用首切片 SprNo 81/84/85/83 + seed 381/384/385/383；本轮截图被面板遮挡，未专门拍四职业）。
- 中文角色名 owner（代码按原始字节 base64；自测 Rei ASCII）。

## 5. 未完成 / 残余（如实）

1. **装备更换/穿脱未实现**：8 槽仅查看（`eq` 字段首切片只读，空槽）；面板明确标注「M1 未开放穿脱/更换」。装备来源/归属/属性生效面板未做（需背包/物品服务端接口与 DB 归属设计，超出本轮时间盒）。
2. **Lv.40–100 技能只有解锁/审计/UI 展示**，无实际效果；盗贼偷取（Lv40）按需求属 M2。UI 描述标了 `(M2)`。
3. **中文实体名未改**：面板/技能中文，但世界实体与 DB 名仍 `Merc-*`（首切片决定，避免旧客户端编码/标识兼容风险）；如需“中文佣兵名”需另定编码/DB 方案。
4. **独立新美术未做**：四职业各有既有 SprNo/模板（首切片已有差异），无新贴图/纸娃娃/特效；UI 无职业立绘/图标（纯文字）。
5. **治疗术实机未触发**（见 §4.7）；**面板按钮点击与 `/merc ui` 入口未实机**。
6. `MaxPerMap` 硬上限（首切片遗留，仅配置/日志，未硬拒绝）。
7. 聊天 `/merc` 提示文案已更新（`/merc ui`、Lv20 技能说明），但未实机验证提示显示；英文/中文混合（`[Merc]` + 中文技能提示）。
8. 控制台/日志：`Mercenary: DB load failed/SQL failed` 未出现；`persist failed` 未出现。
9. 1920/F11 下本面板：按 1280 逻辑缩放同 GmDevPanel，未实测。
10. 服务端 clean 构建未出（ODBC 候选满足 quick8；部署清单说明）。

## 6. 部署清单 / 回滚

- **不部署共享**（本任务明确）。待 task-115 独立 QA 通过 + lead 决定后再议合并/部署。
- 候选：
  - MapServer（ODBC，仅 quick8/隔离用）：`D:\BuildTools\merc-m1-server-build\out\MapServer.exe` `8074E76F…`；生产/共享部署请用 clean 重编（移除临时 `map-odbc-dsn.patch`）并核对 hash，勿直接把 quick8 ODBC 版当正式服。
  - GM 客户端：`D:\BuildTools\merc-m1-client-build\out\dragonraja-gm.exe` `369D2FF2…`（用户 gm-client 未动；覆盖前备份）。
- 依赖/数据：DB 需 `服务端\Mapserver\sql\mercenary-schema.sql`（首切片已建表可沿用；本 M1 没改表结构，只改了 `created_at/dismissed_at/owner_char_id/hp` 的写入语义——旧行在 tick 中自动补 `owner_char_id`/`created_at`（已有行 `created_at` 通过 IFNULL 补））。
- 回滚：停新 Map → 还原旧 exe/ini → 移除 `mercenary.ini`（如需关闭）→ 可选 DROP/保留 `mercenary` 表（`mercenary-rollback.sql`）；M1 未改旧表结构、未改共享。
- 回滚本次隔离环境：已执行（见 §4.6）；证据保留 `D:\BuildTools\merc-m1-evidence`、`D:\DragonRajaGM\docs\MERC-M1-evidence`。

## 7. 改动文件与提交

- `feab4e8` 服务端：`服务端/Mapserver/HigherLayers/MercenaryManager.cpp`（+214/−11）。
- `fba2d88` 客户端：`服务端/Client/Debug/GmDevMerc.cpp`（新 ~660 行）、`GmDevMerc.h`（新）、`GmDevClient.cpp/.h`（导出 `GmDevAdminOp`）、`dragon.cpp`（3 行 hooks）、`gameproc.cpp`（3 行 tick/render）、`Chat.cpp`（+22：`/merc ui` 拦截）。
- 文档/脚本提交（本报告所在 commit）：`docs/mercenary/isolated-runbook.md`（+M1 段）、`docs/mercenary/M1-report.md`（本报告副本）、`tools/mercenary/setup-merc-isolated.ps1`（默认候选取 M1、BOM）、`merc-admin.ps1`（DETAIL/RAW/ BOM）、`merc-evidence.ps1`（BOM）。
- 未改：`main`、共享运行目录、真实 DB、用户 gm-client、`服务端/DBDemon/MySql.cpp|h`、`服务端/Library/Shared/MySqlOdbcConnection.h`（ODBC patch 已还原）、`artifacts/`。
- 第一切片带入（`b772521`）：`MercenaryManager.h`、`sql/mercenary-*.sql`、`mercenary.ini.example`、`tools/mercenary/*`、`docs/mercenary/*`、`Area.cpp`/`AIManager.cpp`/`OP_Battle.cpp`/`DragonServer.cpp`/`AdminControl.cpp` 等（见 `git diff 2695263..HEAD`）。

## 8. task-115 QA 建议重点（按优先级）

1. 用候选客户端 + `merc-m1` 服务端（quick8 ODBC 或隔离重建）实机：聊天输入 `/merc ui` 打开；面板四卡点选→「雇佣所选职业」（到酒吧 NPC 附近）→跟随/停留/停手→解雇二次确认→阵亡→医院复活；`Esc`/关闭；F10 可开地图编辑器、F9 可开 GM 面板、聊天可输入。
2. 四职业技能：战士/法师/盗贼已自测可复现（AGGRO×N 看 `MERC_SKILL`）；**祭司治疗术**需让 HP<70% 触发；检查能量递减/回复、CD（审计时间间隔）、提示/飘字。
3. 数据：首次 HIRE 后 DB `owner_char_id`/`created_at`；AGGRO 期间 DB `hp` 3s 内跟随；DISMISS 后 `dismissed_at`；同职业重雇 `dismissed_at=NULL`、换职 `CLASS_RESET`；带伤重登恢复 HP；KILL 审计 `admin-test`。
4. 首切片 25 项回归：`merc-admin.ps1 -Action DETAIL` 已可读 hp/energy/eq；`-Action RAW -Args` 修复。
5. 未完成项按 §5 记录为非阻断/待开发，不冒充通过。
