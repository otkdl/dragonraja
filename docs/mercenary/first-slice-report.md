# 佣兵系统（task-79）第一切片实施报告

日期：2026-12-25 02:30（Asia/Shanghai）
分支：`feature/batch-mercenary`（worktree `D:\Dragonraja-worktrees\batch-mercenary`，基于 main `5c4216e`）
状态：**第一切片代码 + 构建完成；隔离 DB / 实机运行待 QA 窗口**（见 §7）。

## 1. 已拍板口径（lead 2026-12-25 同意）

- 四职业数据模型含盗贼；首切四职业共用物理普攻与职业基础数值（职业技能 M1）。
- 独立经验 = 主人本次基础经验（未乘玩家倍率）的 **25%**，不扣主人、不参与组队追加、**不受玩家 100 倍战斗经验倍率影响**；Lv1 起、上限 100、Lv20/40/60/80/100 固定 5 技能自动解锁；满级溢出丢弃；不消耗玩家经验。
- 装备：首期 8 槽只读（字段已建，空槽）；穿脱/更换 M1。
- 每**角色** 1 个；解雇保留档案（同职业重雇保留等级/经验/装备，不同职业重置 Lv1 并审计）；阵亡/未复活仍占名额。
- 所有佣兵可被怪物选为目标；玩家不可攻击佣兵；不参与 PvP/国战/竞技；随主人同图，不跨图。
- 击杀/伤害归主人：主人经验、任务击杀计数、击杀名归主人；普通掉落沿用现有世界掉落（无个人掉落系统）；盗贼偷取 M2。
- 酒吧/医院 NPC 配置化；首切片 `/merc` 命令 + `GM MERC` 命令兜底；默认 `bar=76`（Master of store）、`hospital=79`（Master of Alchemy）——SCHOLIUM2 没有 72 号 Master of Bar；可改用 72 或自建 NPC；NPC 对话面板 M1。免费默认（`ReviveCost=0`）。
- 名字 `Merc-Warrior/Merc-Mage/Merc-Priest/Merc-Rogue`（ASCII，避免旧客户端编码问题）；`Merc-*` 即佣兵标识；中文名/面板 M1；其他玩家可见实体、仅主人可指挥；不进玩家列表/队伍/队聊/公会/国家。
- 外观：首切复用现有 SprNo（战81/法84/祭85/盗83 的男性人类 SprNo，seed 模板 381/384/385/383）；HP/攻击/防御/等级由佣兵管理器覆盖；独立美术/技能特效 M1。

## 2. 实现（第一切片）

### 2.1 新文件

- `服务端/Mapserver/HigherLayers/MercenaryManager.h/.cpp`：佣兵管理与状态机（见下）。
- `服务端/Mapserver/sql/mercenary-schema.sql`：显式迁移；`mercenary-rollback.sql`：回滚（DROP 新表；不动旧表）。
- `服务端/Mapserver/mercenary.ini.example`：可选配置样例（默认 AutoMigrate=0）。
- `docs/mercenary/first-slice-report.md`：本报告。

### 2.2 修改点

- `Npc_pattern.h`：新增 `GT_MERCENARY=9`。
- `NPC_pattern.cpp`：
  - `NPC_IsWhoNearPC`：在玩家连接之外，把活着的 `GT_MERCENARY` 实体作为合法怪物目标（返回 `npcIndex+10000`）；保留 GM 模式跳过等旧逻辑。
  - `NPC_AutoCreate`：每 ~600ms 调 `MercenaryTick()`。
- `AIManager.cpp TargetMove`：目标为 NPC（`targetid>=10000`，佣兵/其它 NPC）时从 `NPCList` 取目标，不再把 `connections[targetid]` 当玩家；防止怪物追佣兵时越界。
- `AIManager.cpp CheckAndModifyTarget` / `NPC_pattern.cpp NPC_NearBackCh`：同样去掉“目标一定是玩家连接”的假设（改用 `GetTarget()` / 传入的 `CHARLIST*`），避免怪/boss 追佣兵时越界；其余 `connections[...targetid]` 已全仓检索无残留。
- `Area.cpp`：`CMD_NPC_ADD` 后对入圈玩家补发佣兵自定义名字/主人名（`CMD_TAME_NAME_CHANGE`/`CMD_TAME_HOST_NAME`，复用客户端已有包）。
- `CharInfo.cpp`：`GetNpcAttack`/`GetNpcDefence` 对 `GT_MERCENARY` 返回佣兵管理器数值（职业/等级决定），不影响普通 NPC。
- `OP_Battle.cpp`：
  - `addEXP`：佣兵攻击者先重定向为主人（经验/任务/组队归属主人）；在 END_ 处调用 `MercenaryGrantCombatExp` 给佣兵独立经验（25%，不乘玩家倍率）。
  - `killCharacter`：佣兵击杀者重定向为主人；佣兵死亡跳过掉落/事件/任务/击杀统计；结束时 `MercenaryOnMercDeath` 持久化阵亡，等级/经验/技能/装备保留。
- `DragonServer.cpp`：普通聊天 `/merc ...` 拦截（在广播前）。
- `AdminControl.cpp`：`GM\t<token>\tMERC\t<base64(ASCII args)>` 新 op（走原 token/审计/主循环执行）；启动时把 `AuditDir/merc-audit-<map>.jsonl` 传给管理器。
- `MapServer.vcxproj`：加入 `MercenaryManager.cpp`。
- `Npclist.cpp`：`RemoveNPCList` 对 `GT_MERCENARY` 走空 case（不扣 SKB curnpc/事件）。
- 未改客户端代码、未改共享服/真实 DB；未改 `chr_info` 等旧表结构。

### 2.3 数据模型（DB 表 `mercenary`，每 owner_name 一行）

`owner_name` PK（CHARLIST 角色名）、`owner_char_id`（`chrlst.total_id`）、`merc_class`（1..4）、`name`、`level`、`exp`、`state`（0=未雇/已解雇档案，1=active，2=dead）、`mode`（0=follow，1=hold，2=stop）、`hp`、`eq1..eq8`（保留只读装备槽，首切 0）、`created_at/updated_at/dismissed_at`。

- **默认不自动建表**：`AutoMigrate=0`；必须显式在隔离测试 DB 执行 `sql/mercenary-schema.sql`。只有测试可临时设 `AutoMigrate=1`。
- **独立临时库支持（`DbName`）**：`mercenary.ini` `[mercenary] DbName=merc_tmp_20261225` 时，SQL 用 `<DbName>.mercenary`，同一隔离 MySQL(13306) 上可完全不碰 `dragonraja` 旧库；需用 root 给 `drgame@127.0.0.1/localhost` 授予该临时库权限（runbook 有命令）。空值=当前 DB。
- 读写：MapServer 直接 ODBC（`hDBC`）`SELECT`/`INSERT ... ON DUPLICATE KEY UPDATE`；失败安全（记录日志、不崩；hire 返回失败）。
- 回滚：`mercenary-rollback.sql`（可先 `RENAME TABLE mercenary TO mercenary_backup_...` 或 `CREATE TABLE ... AS SELECT`）；**旧表未改**。
- 审计：`<GmDev AuditDir>\merc-audit-<map>.jsonl`（JSONL append+flush；`MERC_HIRE/SPAWN/DISMISS/REVIVE/DEATH/LEVEL_UP/SKILL_UNLOCK/MODE/CLASS_RESET`）。不含 token。

### 2.4 运行逻辑

- `MercenaryTick`（600ms）：
  - 扫描在线玩家；首次见的 owner 从 DB 载入一行；
  - active 且无实体 → `NPC_Create(..., GT_MERCENARY)` 生成在主人旁；保留 `ctrlpc/SetMaster=ownerCn`、`HostName=ownerName`、`HostId`；
  - 主人离线/换图（本 MapServer 连接消失）→ 回收实体并保存；重登/到新图由新进程重新载入生成（每角色 1 row）；
  - dead → 删除残留尸体实体，不生成，等待 revive；
  - mode=stop：不跟随不攻击；mode=hold：不跟随但仍反击；mode=follow：无战斗时跟随（>4 格走 `NPC_MakePath`，广播移动）。
- 战斗：
  - 目标来源：主人当前目标（`owner->targetid` 是怪）或正在攻击主人/佣兵的怪；**不主动开新怪**；范围默认 10 格；只接受 `NpcRace=ANIMAL/NORM_MON` 的普通怪，排除玩家/NPC/守卫/结界石/宠物/召唤/其他佣兵。
  - 近战 2 格内按 `AttackIntervalMs=1800` 调 `g_pBattleManager->SendNpcAttack(mercId)`（完整复用 `RecvNpcAttack` → `FilterNpcAttack` → Battle → 伤害/死亡；无新增伤害包）。
  - 怪物选目标经 `NPC_IsWhoNearPC` 将佣兵纳入（最近者）；怪物 AI 用 `TargetMove`（已支持 NPC 目标）接近并攻击佣兵；`FilterNpcAttack` 的 GM/安全校验照旧。
  - 玩家不可攻击佣兵：佣兵 `Race=HUMAN`，现有 `FilterAttack` 对 HUMAN NPC 走对话/拒绝；未新增 PvP 入口。
- 经验/技能：
  - `addEXP` 每次主人/佣兵对怪造成伤害或击杀时：`exp` 为原主人基础经验（`ChangeUpAddExp` 前口径）；`MercenaryGrantCombatExp` 给佣兵 `max(1, exp*25/100)`，主人经验完全按原逻辑（含 100x 只作用于玩家；佣兵不受玩家倍率）。
  - 条件：佣兵 active 且存活、同图、距主人 ≤12 格（主人在附近）；不同图不会得。
  - 升级阈值：`NeedExp(level)=level*100`；升级自动解锁 Lv20/40/60/80/100 技能（首切片只记录/审计/通知，尚未实现技能效果——M1）。
  - 满级 100：溢出清零、不再增加。
- 死亡/复活：HP 0 → `killCharacter` 标记 `GT_MERCENARY` victim：不爆装、不掉级、无掉落、无击杀统计、无任务计数；`MercenaryOnMercDeath` 置 state=2、HP=0、保存、通知主人；`/merc revive` 需在 hospital NPC 附近（存在时；不存在时 fallback）、扣 `ReviveCost`（默认0）、恢复满 HP、state=1、保留等级/经验/技能/装备、重新生成。
- 雇佣/解雇：`/merc hire` 需在 bar NPC 附近（存在时）；已有 active/dead 拒绝；同职业解雇档案重雇保留成长，不同职业重置 Lv1（审计 CLASS_RESET）；`/merc dismiss` 回收实体、state=0、保留档案。
- 幂等/限制：同一 owner 只有一行/一个实体；重复 hire 在 state active/dead 时拒绝；同一进程 tick 不会重复生成（检查 npcId/entity）；实体丢失可自动补生成；每 MapServer 上限 `MaxPerMap=64`（仅脚本配置项，当前未硬拒绝额外 owner —— 见 §6 未完成）。

### 2.5 命令

聊天（普通玩家，自己角色）：
```
/merc help
/merc hire warrior|mage|priest|rogue    （bar NPC 附近；当前 SCHOLIUM2 默认 bar=76）
/merc status
/merc dismiss
/merc revive                            （hospital NPC 附近；死亡后）
/merc follow | hold | stop
```
GM/管理（AdminControl，token 鉴权，主循环执行，写 GM 审计）：
```
GM\t<64hex token>\tMERC\t<base64("STATUS")>                   # 所有在线 owner 摘要
GM\t<token>\tMERC\t<base64("STATUS Rei")>
GM\t<token>\tMERC\t<base64("HIRE Rei warrior [force]")>
GM\t<token>\tMERC\t<base64("DISMISS Rei")>
GM\t<token>\tMERC\t<base64("REVIVE Rei [force]")>
GM\t<token>\tMERC\t<base64("MODE Rei follow|hold|stop")>
GM\t<token>\tMERC\t<base64("KILL Rei")>                        # 测试死亡链路
GM\t<token>\tMERC\t<base64("EXP Rei 500")>                     # 测试升级/技能解锁
GM\t<token>\tMERC\t<base64("SAVE Rei")>
GM\t<token>\tMERC\t<base64("AGGRO Rei")>                     # 隔离 QA：找一只 NPC_IsWhoNearPC 会选佣兵的普通怪，令其用正常战斗路径攻击佣兵一次（测“怪可选佣兵/受击”；可重复）
```
（实际行格式为 `MERC\t<base64(args)>`，`opRaw` 是第 3 个字段，args 第 4 字段；见 AdminControl ExecGmLine。）

## 3. 构建

隔离构建根：`D:\BuildTools\merc-build`（脚本 `build-gm-server.ps1`，root 改为 batch-mercenary；未动其他构建目录）。
- 源：118 个 MapServer cpp（含新 MercenaryManager.cpp）
- 结果：**compile OK (118 objects)**，link OK
- 输出（quick8 实机 **ODBC 版**）：`D:\DragonRajaBuild\batch-merc-odbc\bin\MapServer.exe`，1,846,272 B
- SHA256：**3E7303148D1BC5CABE92F26381452512E704E642A5CDA9311EAE07F1A3E98715**（当前 worktree commit 4ca84b5 + 仅临时应用 `map-odbc-dsn.patch` 构建；worktree 已还原 ODBC 改动、clean、未提交 ODBC）
- clean 构建（无 DSN patch，不能直启 quick8；留档）：`D:\BuildTools\merc-build\out\MapServer-clean-58D9.exe`，1,845,760 B / SHA256 **58D9FD425711127B5C46BDF110E98598C0FDB857179E82D2CA399CB021398330**

## 4. 已做的验证

1. **编译/链接**：clean build6 通过（118 objects，`D:\BuildTools\merc-build\build6.log`）；quick8 用 ODBC 构建（同一 worktree + 临时 `map-odbc-dsn.patch`，`D:\BuildTools\merc-build\build-odbc1.log`）通过。
2. **SQL 迁移/回滚（独立 scratch 库 `merc_selftest_20261225`，13306）**：执行 `mercenary-schema.sql` → 插入 `Rei/Merc-Warrior` → SELECT 成功、owner_name 主键存在；执行回滚 → 表删除成功；最后 DROP scratch 库。**未触碰任何运行库/共享库**。
3. 静态检查：改动文件 diff 审阅（见 git commit）；TargetMove NPC 分支、GM 过滤保留、addEXP 早退（a 为 NPC 非佣兵时仍 return 0）确认。

## 5. 未完成 / 待 QA 实机验证

- **实机运行未做**：没有可独占的隔离桌面/隔离服窗口；未启动/重启任何运行中的 MapServer/客户端/DB。需 lead 协调一个隔离窗口（复制 quick8-test-env 或单独 DB/端口，不碰现有任务与用户）后验证：
  - `/merc hire`→实体出现/名字/跟随→怪选中佣兵并掉血→反击/主人经验与任务→`MERC EXP`升级/技能提示→`MERC KILL`/怪击杀→`/merc revive`→`/merc dismiss`→DB 行/审计；
  - 回归：普通玩家/怪物 AI、GM 模式、Monster AOE/其他玩家、旧客户端显示、断线/换图/重登。
- **M1 未做**：客户端 UI（F9/佣兵面板/酒吧/医院对话/装备查看/更换）；职业技能效果（嘲讽/治疗/法师/盗贼远程与偷取）；中文名与独立外观；装备穿脱/属性；AOE/仇恨优先；随从战斗寻路精度。
- **M2 未做**：盗贼偷取白名单/冷却/防刷、平衡数值、副本/队伍限制。
- **build5 硬化**：`FilterAttack` 拒绝玩家攻击佣兵实体；DB 保存失败时回滚内存 active 状态（不留未持久化佣兵）；`MaxPerMap` 硬上限（满则拒绝生成并日志）；主人死亡/幽灵时佣兵停止攻击/跟随；`DbName` 临时库支持。
- 已知第一切片限制：`MaxPerMap` 未硬截断；`PersistOwner` 每 5s 节流保存（非每事件即时，但 hire/dismiss/revive/death/level 即时保存）；`Admin owner` 用 ASCII 角色名（中文 owner 的 GM 命令编码未做 UTF8→GBK 映射，`/merc` 自操作正常）；死亡实体用 `DeleteNpc` 清理（约下一 tick），审计为独立 JSONL。
- 回滚：先停隔离 MapServer → 还原旧 MapServer.exe → 执行 `sql/mercenary-rollback.sql`（或保留备份表后 DROP）；`chr_info` 等旧表未改。

## 6. 复跑构建/测试

```powershell
# 构建（隔离输出，不碰运行目录）
& 'D:\BuildTools\merc-build\build-gm-server.ps1'
# SQL（仅隔离测试库；示例）
mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root <隔离库> < 服务端\Mapserver\sql\mercenary-schema.sql
# 回滚
mysql --no-defaults --host=127.0.0.1 --port=13306 --user=root <隔离库> < 服务端\Mapserver\sql\mercenary-rollback.sql
```

## 7. 下一步（按 lead 决策）

1. 找隔离窗口：部署 `D:\BuildTools\merc-build\out\MapServer.exe` 到**隔离**地图目录（备份原 exe），在隔离 DB 运行 schema，加 `mercenary.ini`（可先默认）；QA 跑 §5 清单。
2. 通过后 M1：客户端佣兵面板/酒吧/医院、装备查看、职业技能、独立外观；再做偷取 M2。


---

## 8. QA task-81 隔离实机验收（2026-12-25 03:00–03:06）— **通过（核心纵切）**

- 验收报告：`D:\BuildTools\qa-batch\REPORT-task81-merc.md`；证据：`D:\BuildTools\merc-evidence\collect-run1-20261225-030402\`、`collect-final-20261225-030419\`、`shots\merc-*.png`、`admin-calls.log`。
- 候选：**ODBC 版** `D:\DragonRajaBuild\batch-merc-odbc\bin\MapServer.exe`（1,846,272 B，SHA256 `3E7303148D1BC5CABE92F26381452512E704E642A5CDA9311EAE07F1A3E98715`；当前 worktree `4ca84b5` + 临时 `map-odbc-dsn.patch`，ODBC 改动未提交、worktree clean）。**clean 58D9 在 quick8 的 `driver=DSN=` 环境报 `SQLDriverConnect FAILED alias='DragonRajaDB' IM002`，仅 quick8 不可用/留档**；不影响普通构建或候选逻辑。
- 隔离：仅 quick8 3300/4200/7200/7201/5400 + 13306；临时库 **`merc_tmp_20261225`**（独立建表，`DbName` 配置）；`server\resources\mercenary.ini`；旧 `dragonraja*` 未改、共享/真实 DB/用户 gm-client(160484) 未动。测试后已回滚：C4D1 pid170100、MapServer.ini 原 hash、`mercenary.ini` 移除、`merc_tmp_20261225` dropped、QA 客户端退出。
- 已实机验证（PASS）：
  - **HIRE**：`Merc-Warrior` Lv1 npc332 HP190；DB `Rei/1/Merc-Warrior/1/0/state1/mode0/hp190`；audit `MERC_HIRE`+`MERC_SPAWN`；截图实体 `Lv.? Merc-Warrior (Rei)`；重复 HIRE 拒绝 `already hired`，DB 仍 1 行。
  - **follow/hold**：默认 follow 跟随、`MODE hold` 后主人移开佣兵留原地、`MODE follow` 恢复；DB mode/audit `MERC_MODE` 对应；截图。
  - **AGGRO（怪选佣兵/受击）**：4 次 `monster=328 npc_nearest=10332`；HP `190→190(首击 miss)→150→117→85`；佣兵战斗独立经验 `+1`×8；主人 HUD exp `+19`（登出 DB `chr_info.exp +133` 含后续）；audit `MERC_TEST_AGGRO`×4。
  - **EXP/技能**：Warrior `EXP 19000`→Lv20 exp8/2000 `Taunt`（audit `MERC_LEVEL_UP`+`MERC_SKILL_UNLOCK`）；Mage 同→Lv20 `MagicMissile`；`STATUS`/DB/日志一致。
  - **KILL→REVIVE**：`state=dead hp=0/760`、Lv20/exp8 保留、audit `MERC_DEATH`；`REVIVE -Force`→active hp760、Lv20/exp8/Taunt、audit `MERC_REVIVE`+`MERC_SPAWN`、实体重生；截图。
  - **DISMISS/重雇/换职业**：DISMISS→not hired、DB state0 保留 Lv20/exp23；同职业 HIRE 恢复 Lv20/exp23/Taunt；DISMISS+HIRE mage→`Merc-Mage` Lv1、`MERC_CLASS_RESET`。
  - **重启/重登持久化**：Mage Lv20 exp9/2000 登出→停止/重启 merc Map→重登：`owner online Rei row=... Merc-Mage class=Mage level=20 exp=9/2000 state=active ...` + `spawned ... lv=20 hp=710`；`STATUS` hp710/710 MagicMissile；DB owner_char_id=319。
  - **审计/DB**：merc audit 23 行（HIRE/SPAWN/TEST_AGGRO×4/LEVEL_UP/SKILL_UNLOCK/DEATH/REVIVE/DISMISS/CLASS_RESET/MODE 等）；gm-server-audit 记录每次 GM MERC（含 ERR）；两目录 collect+截图。
- **非阻断观察（按 lead“不扩展代码”，保留为第一切片残余/M1 修复项，不冒充已修）**：
  1. 首次 hire `owner_char_id=0`、`created_at=NULL`；重登后 `owner_char_id=319`；`dismissed_at` 一直 NULL（dismiss 未写）。（建议 M1：tick 同步 owner id、INSERT 设 created_at、dismiss/重雇写 dismissed_at。）
  2. DB `hp` 不随受伤实时同步：AGGRO 实体 85/DB190、Mage 实体 140/710 DB140；KILL→0、REVIVE→满 正常；当前复活/重登恢复用 MaxHp，但 DB hp 不能作为真实当前 HP 依据。（M1：tick 同步 row.hp。）
  3. admin `KILL` 路径 audit `killer=unknown`（无 killer 参数）；真实怪物击杀归属未单独验。
  4. 未手测：真实聊天 `/merc help|status|follow|hold|stop|dismiss|revive` 输入（admin 同逻辑覆盖，部分 `/merc` 未手测）、observer 可见性、自然主动 AI 怪、ReviveCost>0、满级 100、真实击杀 KillerName/任务计数；S3 以 AGGRO + 战斗独立经验 + 主人 HUD/DB 经验代替；首击 miss 属正常。
- **工具/脚本修正（post-QA，不改已验收候选）**：`setup-merc-isolated.ps1` 修 4 点——① 复制 exe 前先 `Stop-EnvMap`（避免运行中文件占用）；② 清理大小写重复代理变量 + `Start-Process` 失败改用 ShellExecute 回退（避免 PS5.1 HTTP_PROXY 重复键；不再用挂起的 cmd start）；③ rollback 走同一启动路径；④ `-MercExe`/`-ExpectedHash` 切到 ODBC `3E7303…`。runbook 已更新 ODBC 说明/ExpectedHash/HP190 并记 QA 结果。**以上为脚本/文档 commit（`09d3a74`+docs），未改 C++/未重编 3E73**。
- **后续**：M1（客户端 UI/酒吧/医院/装备查看更换/职业技能/中文名/外观/DB 字段与 hp 同步/真实聊天与任务归属实测）；M2（盗贼偷取/平衡/副本队伍/满级）。task-79 第一切片范围完成，M1/M2 另立任务。
