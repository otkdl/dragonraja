> **M1-FIX（task-118，2026-12-26）**：D1 升级后实体 HpMax/Hp 同步（`SyncEntityStats`：`HpMax=MaxHpFor(row)`、`Hp += 新上限-旧上限` 并 clamp；Heal 随之为 Lv20 `<504` 触发、`+85`、CD 6s）；D2 `/merc ui`/`/merc panel` 一次 Esc（本地入口按正常发送结束聊天模式 + 聊天 EDIT 的 WM_KEYDOWN 路由到 `GmDevMercOnKeyDown`，顺序 Map→Merc→GM）；rollback 基线固化在 `<quick8>\baseline\`（exe `A4AE967B…` / ini `7F4CEDB8…`），绝不再用 C4D1 `MapServer.pre-merc-20261225.exe`，回滚后校验 hash/移除 mercenary.ini/DROP 记录临时库/确认无 `Mercenary: enabled` 行。新候选：客户端 `0CEB21CC…`（4,615,680 B）、clean 服务端 `674A05F3…`（1,862,656 B）、ODBC 服务端 `FE6185FC…`（1,862,656 B）；`setup` 默认已切到新 ODBC。新增 admin-only 测试辅助 `merc-admin.ps1 -Action TESTHP -Owner Rei -Amount 503`。详见 `docs\mercenary\M1-FIX-report.md` / `D:\DragonRajaGM\docs\MERC-M1-FIX报告.md`。

# task-79 佣兵第一切片 · 隔离实机 Runbook（可直接执行）

状态：**代码/构建/SQL 已完成；实机运行尚未验证**。task-79 保持 in_progress，等 QA 在隔离窗口执行本 runbook。  > **2026-12-25 03:10 更新（QA task-81 已通过 + 脚本/构建修正）**
> - quick8 必须用 **ODBC 版** `3E730314…`（`D:\DragonRajaBuild\batch-merc-odbc\bin\MapServer.exe`）；clean `58D9FD42…` 缺本机 DSN patch，在 quick8 会 `SQLDriverConnect FAILED ... IM002`，仅留档，不可直启 quick8。
> - `setup-merc-isolated.ps1` 已修：① 复制 exe **前先停隔离 Map**（避免 access denied）；② 启动前清理大小写重复的代理变量，`Start-Process` 失败时用 ShellExecute 回退（避免 HTTP_PROXY 重复键报错）；③ rollback 不再用会挂起的 `cmd /c start`；④ 默认 `-MercExe` 指向 ODBC 版、`-ExpectedHash` 改为 `3E730314…`。
> - runbook 中 Warrior Lv1 HP 已由 160 更正为 **190**（120+30+40）；Mage Lv1=140，Lv20=710。
> - QA task-81 验收已通过（核心纵切），结果/非阻断观察见 `first-slice-report.md` §8；环境已还原 C4D1。**脚本修正是 post-QA 工具改进，未改已验收的 ODBC 3E73 候选代码/构建。**

## M1（task-113）更新 — 2026-12-26

> 详细设计/完成/未完成/证据见 `docs\mercenary\M1-report.md`（副本 `D:\DragonRajaGM\docs\MERC-M1报告.md`）。

- **代码/候选**：`feature/merc-m1`（worktree `D:\Dragonraja-worktrees\merc-m1`，基于最新部署线 `feature/map-editor-v3` **`2695263`**，合入 `feature/batch-mercenary`，无冲突）。
  - 服务端候选（quick8 需 ODBC）：`D:\BuildTools\merc-m1-server-build\out\MapServer.exe` = **1,861,120 B / SHA256 `8074E76FC73E623F4EED04F6116968D88EC30F0E8172D504B2BC92D23BE4FB11`**（`map-odbc-dsn.patch` 仅构建时临时应用、已还原，未提交）。
  - 客户端候选（GM_DEV_BUILD）：`D:\BuildTools\merc-m1-client-build\out\dragonraja-gm.exe` = **4,614,144 B / SHA256 `369D2FF29DA6328D894EA2E418367DBB9A34EF50FD7915B822359C39580CB66A`**。
  - `setup-merc-isolated.ps1` 默认 `-MercExe` / `-ExpectedHash` 已切到上述 M1 服务端候选；`-MercDb` 默认改为 `merc_tmp_20261226`（避免撞旧库）。
- **脚本修复（M1）**：`tools\mercenary\*.ps1` 增加 **UTF-8 BOM**——Windows PowerShell 5.1 无 BOM 时中文路径字面量乱码，`setup` 报 `schema missing: ...\鏈嶅姟绔痋Mapserver\sql\mercenary-schema.sql`；现已可直接 `-Action setup`（或显式 `-SqlDir`）。`merc-admin.ps1` 新增 `-Action DETAIL`，并修 `-Action RAW -Args "..."`（旧 `$Args` 被 PowerShell 自动变量遮蔽、恒空）。
- **M1 客户端入口**：聊天输入 `/merc ui`（或 `/merc panel`；客户端本地拦截，不发送服务器、不占 1–8 快捷格；`Esc` 或「关闭」退出）。QA 自动化可设环境变量 `DR_MERC_UI=1`：进世界后自动打开面板一次（仅 GM_DEV_BUILD 测试钩子）。
  - 面板：左=**佣兵酒吧**（四职业中文卡/定位/5 技能概览/选择+雇佣）；右上=**佣兵面板**（中文职业名、Lv/经验条/HP/精力、5 技能解锁状态、8 装备槽查看、跟随/停留/停手/解雇/刷新）；右下=**医院·复活**（阵亡时显示复活按钮与保留说明）。
  - 数据/动作走原 GM loopback 通道：`MERC DETAIL <owner>` 取状态；`HIRE/DISMISS/REVIVE/MODE` 操作；服务端 NPC 距离/唯一佣兵/DB 校验保持权威。中文角色名（GBK 原始字节 base64）可用。
- **M1 技能（Lv.20 实装；Lv.40–100 仅解锁/展示）**：战士·挑衅（范围转火，CD 12s/精力 25）；法师·魔法飞弹（8 格追加法术命中，CD 3s/精力 20）；祭司·治疗术（主人/佣兵最低血者 <70% 触发，+25+3×Lv，CD 6s/精力 25）；盗贼·远程射击（8 格追加命中，CD 2.5s/精力 15）。精力 0–100、每秒 +5（内存态，重登回满）；施放写 `MERC_SKILL` 审计；战士/祭司/首次法盗有 `[Merc]` 提示。法师/盗贼普攻射程 7/8 格、祭司 4 格、战士近战。
- **M1 数据修复**：首 hire 写 `owner_char_id`；INSERT 写 `created_at`；`state=0` 时写 `dismissed_at`（重雇清 NULL）；tick 同步 DB `hp`（≤3s 落库）；登录/重生按保存 HP 恢复（clamp 1..HpMax）不再一律满血；`KILL` 管理测试路径审计 `killer=admin-test`。
- **M1 未实装/待 QA**：装备穿脱/更换（8 槽仅查看）；Lv.40–100 技能效果；盗贼偷取（M2）；真实 `/merc` 聊天命令、observer、自然主动 AI 怪、`ReviveCost>0`、真实击杀归属/任务计数、`MaxPerMap` 硬上限等仍需 QA task-115 实机确认。

适用：`D:\BuildTools\quick8-test-env` 隔离栈（3300/4200/7200/7201/5400 + MySQL 13306）与 **ODBC 版** `D:\DragonRajaBuild\batch-merc-odbc\bin\MapServer.exe`（`map-odbc-dsn.patch` 临时构建；clean build 58D9 不能直启 quick8）。
**不适用/严禁**：共享服 `D:\DragonRajaServer`、共享 MySQL 3306/1521、真实库、`D:\DragonRajaGM\gm-client`（用户客户端）。本 runbook 的所有脚本都会拒绝非 quick8 路径/非隔离端口。

产物（`D:\BuildTools\merc-evidence\`）：
- `setup-meta.txt`、`rollback-meta.txt`：本次安装/回滚记录（exe hash、临时库、旧 exe 备份）
- `admin-calls.log`：所有 `GM MERC` 调用与回执
- `shots\merc-<name>-gm.png` / `merc-<name>-observer.png`：游戏窗口 1280×720 截图
- `snap-<name>-<ts>.txt`、`snap-<name>-latest.txt`：DB/审计/Map 日志/端口/exe 状态快照
- `collect-<name>-<ts>\`：最终汇总（audit、map log、DB 导出、截图、ini、admin log）
- 证据复制：`merc-audit-<stamp>.jsonl`、`map-<stamp>.log`

脚本（worktree `tools\mercenary\`）：
- `setup-merc-isolated.ps1`：备份/安装/临时库/ini/重启 Map；`-Action rollback` 还原
- `merc-admin.ps1`：无桌面驱动 `GM MERC`（STATUS/HIRE/DISMISS/REVIVE/MODE/AGGRO/KILL/EXP/SAVE）
- `merc-evidence.ps1`：截图 + DB/审计/日志快照；`-Action collect` 汇总

---

## 0. 开窗前确认（QA/lead 协调）

1. QA 的 hover / RajaGM rates / thumb / Help 测试已结束，lead/qa-build 说“隔离窗口给你”。**不要在自己测试进行中运行**。
2. 只操作 quick8 隔离栈。当前 QA 可能把**只有 MapServer 停掉**（3300/4200/7200/7201 仍在，5400 不在）；setup 脚本能识别该状态并只安装/启动 Map。若代理/DB/Agent 也不在，脚本会用 `Start-Quick8TestEnv.ps1` 启动整个隔离栈。
3. 关闭 QA 正在使用的旧 GM/observer 客户端（只关 QA 自己的；**不要关** `D:\DragonRajaGM\gm-client` 用户客户端）。
4. 记录当前状态（只读）：
   ```powershell
   & 'D:\Dragonraja-worktrees\batch-mercenary\tools\mercenary\setup-merc-isolated.ps1' -Action status
   ```
   记下当前 `MapServer.exe` hash、pids、ports、现有 DB（应只有 `dragonraja*`，无 `merc_*`）。
5. 新 MapServer（quick8 必须用 **ODBC 版**）：`D:\DragonRajaBuild\batch-merc-odbc\bin\MapServer.exe` = **1,846,272 B / SHA256 3E7303148D1BC5CABE92F26381452512E704E642A5CDA9311EAE07F1A3E98715**（`map-odbc-dsn.patch` 仅临时构建，worktree commit 4ca84b5 clean；脚本默认校验此 hash）。旧隔离 Map exe 会被复制到 `MapServer.pre-merc-20261225.exe`。

> **DB 隔离策略**：本 runbook **不修改 quick8 的 `dragonraja`/`dragonraja_log`/`dragonraja_total`**；在 13306 上新建独立 **`merc_tmp_20261225`**，MapServer 用 `mercenary.ini` 的 `DbName=merc_tmp_20261225` 访问 `<DbName>.mercenary`；用 root 给 `drgame@127.0.0.1`/`@localhost` 仅授予该临时库权限；回滚时 `DROP DATABASE merc_tmp_20261225`。共享 3306/1521 不碰。  
> 若环境被 QA 恢复成“MapServer 用旧 exe、旧 ini”，脚本会按默认路径备份/覆盖；备份文件保留。

---

## 1. 安装（setup）

```powershell
$toolDir = 'D:\Dragonraja-worktrees\batch-mercenary\tools\mercenary'
& "$toolDir\setup-merc-isolated.ps1" -Action setup
```
脚本执行内容：
1. 断言 EnvRoot、13306 是隔离 mysqld、3300/4200/7200/7201/5400 都属于 quick8（否则拒绝）；
2. 备份当前隔离 MapServer.exe → `server\runtime\maps\scholium2\MapServer.pre-merc-20261225.exe`（已有则不覆盖），备份 `mercenary.ini`（若存在）到 `D:\BuildTools\merc-evidence\backup\`；
3. 在 13306 建 `merc_tmp_20261225`，执行 `服务端\Mapserver\sql\mercenary-schema.sql`，给 drgame 授权该临时库；核对 `mercenary` 表存在；
4. 写 `D:\BuildTools\quick8-test-env\server\resources\mercenary.ini`（**GameServerDataPath = server\resources**，不是 map 目录）：
   ```ini
   [mercenary]
   Enabled=1
   AutoMigrate=0
   DbName=merc_tmp_20261225
   ExpPercent=25
   MaxLevel=100
   FollowGapTiles=4
   AggroRangeTiles=10
   BarNpcNo=76
   HospitalNpcNo=79
   InteractRangeTiles=8
   ReviveCost=0
   MaxPerMap=64
   AttackIntervalMs=1800
   ```
   `AutoMigrate=0`（默认不自动建表；表由显式 schema 建好）；`BarNpcNo=0`/`HospitalNpcNo=0` 可临时关闭“需在 NPC 附近”限制（测试后再改回）。
5. 复制新 MapServer.exe 到隔离 map 目录并**仅重启隔离 MapServer**（不会停止 13306/Proxy/DB/Agent；如果代理等不在则启动整个隔离栈）；
6. 等 5400 + 等待日志中出现 `Mercenary: enabled=1 ... db=merc_tmp_20261225 ...`；打印健康日志。成功输出 `SETUP_OK`，并写 `setup-meta.txt`。

### 1.1 预期启动日志（`server\runtime\maps\scholium2\2026-12-25.log` 最新）

应看到（顺序可能略有差异）：
```
GmDev: GM namespace enabled (map=SCHOLIUM2 audit=...\audit-m22\gm-server-audit-scholium2.jsonl legacyDebug=0)
AdminControl: listening on 127.0.0.1:15400
Mercenary: enabled=1 auto_migrate=0 db=merc_tmp_20261225 exp_percent=25 max_level=100 bar_npc=76 hospital_npc=79 follow_gap=4 aggro_range=10
```
不应出现：`Mercenary: DB load failed` / `Mercenary: SQL failed`。

健康检查（任一时刻可跑，只读）：
```powershell
& "$toolDir\setup-merc-isolated.ps1" -Action status
# 期望 ports: 3300=True 4200=True 7200=True 7201=True 5400=True 13306=True
#       temp DB merc_tmp_20261225 mercenary_table=1
#       MapServer.exe=3E730314...
#       mercenary.ini=True
```

### 1.2 若 setup 报错
- `port ... owned by non-isolated process`：说明端口被共享/别的进程占用 → **停止，报 lead**，不要杀进程。
- `token file missing`/`ERR AUTH...` 是后续 admin 脚本错误，见 §6。
- `DB load failed`：确认 `mercenary.ini` 在 `server\resources\` 且 `DbName` 正确；确认 `SHOW GRANTS FOR 'drgame'@'127.0.0.1'` 含 `merc_tmp_20261225.*`。
- 需要重来：`setup-merc-isolated.ps1 -Action rollback`，再 `-Action setup`（旧 exe 备份不会被覆盖，仍是原始 exe；重复 setup 会重新建库/重写 ini）。

---

## 2. QA 客户端登录（只用 QA 自己的副本）

- 客户端根：`D:\BuildTools\qa-m22\gm-native`（GM exe **62CEA134**）或 QA 现有隔离登录副本；**不要用** `D:\DragonRajaGM\gm-client`（用户客户端，76065DB3 等）。
- 账号 `test01` / `Dragon@2026`，角色 **Rei**；也可开 observer（`D:\DragonRajaGM\gm-client-m22-observer\dragonraja-observer.exe`, `obs01` / `Dragon@2026`，角色 Obs）验证其他玩家能看到佣兵实体。
- 进世界后把 GM 窗口**置前**（截图用 CopyFromScreen，窗口被遮挡会拍到别的窗口）。
- 登录后先做只读确认（owner 必须在线）：  
  ```powershell
  & "$toolDir\merc-admin.ps1" -Action STATUS
  # 期望 OK Rei name=... state=none（未雇）；若 ERR owner not online → 确认客户端已到世界/test01/Rei
  ```

> **NPC 位置 vs admin force**：SCHOLIUM2 的 bar 默认 76（`Master of store`，SKB tile 约 (99,22),(104,33),(102,39),(148,44)，像素 ≈ tile×32+16），hospital 默认 79（`Master of Alchemy`，tile ≈ (108,16),(140,36)）。Rei 初始在农场 (≈ tile(120,145))，离 NPC 很远。  
> **首切片推荐用 Admin MERC force 驱动主流程**（无需跑图）；聊天 `/merc` 的无 proximity 命令（status/follow/hold/stop/dismiss）可随时测。若想测**玩家聊天 `/merc hire`/`/merc revive`**：把 `mercenary.ini` 的 `BarNpcNo=0`/`HospitalNpcNo=0` 临时设为 0（不要求靠近 NPC）→ 只重启隔离 Map（setup 脚本 `-Action setup` 会重装/重建，较慢；或手工停/起 MapServer 进程）→ `/merc hire warrior` / `/merc revive`。测后改回 76/79（或回滚）。  
> 也可用 GM 客户端自带移动/传送/地图编辑器把 Rei 移到 NPC 附近；不强制。

---

## 3. 玩家路径 `/merc` 聊天命令（截图用）

在 GM 窗口点击底部聊天输入框，依次输入 Enter 确认；全部反馈以 `[Merc] ...` 普通聊天显示（仅本角色）。命令：
```
/merc help
/merc status
/merc hire warrior        （需在 bar NPC 附近；或临时 BarNpcNo=0；否则用 admin HIRE force）
/merc follow | hold | stop
/merc revive              （死亡后，需在 hospital NPC 附近；或 HospitalNpcNo=0；否则 admin REVIVE force）
/merc dismiss
```
**至少手测并截图**：`/merc status`（未雇）、`/merc follow/stop/hold`、`/merc dismiss`；若条件允许再手测 hire/revive。聊天命令与 admin 命令是同一套 `ComputeHire/ComputeDismiss/ComputeRevive` 逻辑。  
若聊天输入总是抢焦点失败：以 admin 命令完成状态验证，并在 `result-notes.md` 如实写“玩家聊天 hire/revive 未手测/仅 status 等”。

---

## 4. 主验证矩阵（推荐顺序；每条都记录证据）

> 通用：每步后可调用  
> `& "$toolDir\merc-evidence.ps1" -Action snapshot -Name <step> -GmPid <GM pid>`  
> 自动保存截图 + DB 行 + `merc-audit`/`map` 日志 tail + 端口/exe 信息到 `snap-<step>-latest.txt`。  
> Admin 调用包装：`& "$toolDir\merc-admin.ps1" -Action <ACTION> -Owner Rei ...`（会写 `admin-calls.log`）。

### S1 雇佣 / 唯一 / 实体
1. 确保 Rei 在农场/普通怪附近（初始点）；执行（聊天或 admin）：
   ```powershell
   & "$toolDir\merc-admin.ps1" -Action HIRE -Owner Rei -Class warrior -Force
   # 期望: OK hired Merc-Warrior Lv.1 ...（若用聊天：/merc hire warrior 或 BarNpcNo=0）
   ```
2. 期望：Rei 身旁出现人形实体，头顶名 **Merc-Warrior**（`CMD_TAME_NAME_CHANGE`），主人名 Rei；日志 `Mercenary: spawned owner=Rei ... npc=... name=Merc-Warrior class=Warrior lv=1 hp=190`。  
   **截图**：`-Action snapshot -Name s1-hire`（GM 窗口前景，能看到 Merc-Warrior）。  
   **DB**：`& "$toolDir\merc-evidence.ps1" -Action db` 或 snapshot 中包含：`Rei 1 Merc-Warrior 1 0 1 0 190`（`state=1` active,`mode=0` follow,`hp=190`；Warrior Lv1 = 120+30+40）。  
   **audit**：`MERC_HIRE`、`MERC_SPAWN`（`merc-audit-scholium2.jsonl`）。
3. 二次雇佣（唯一限制）：
   ```powershell
   & "$toolDir\merc-admin.ps1" -Action HIRE -Owner Rei -Class mage -Force
   # 期望 ERR already hired (max 1 per character)
   ```
   （聊天 `/merc hire mage` 同样拒绝）。DB 仍只有 1 行、class=1、entity 仍 1 个。
4. 其它玩家可见性（可选，observer）：observer 窗口看到 Merc-Warrior 实体并跟随；名字/主人名可见（若客户端按 NPC 绘制）。截图 `merc-s1-observer.png`。

### S2 跟随 / 停留 / 停手
1. 聊天 `/merc follow`（或默认）。GM 点击地面移动 ~5 格/走几秒；Merc 应跟随（>4 格时走 `NPC_MakePath`；等 2–4 秒，截图 `-Name s2-follow`）。DB `mode=0`。
2. `/merc hold`（或 admin `MODE Rei hold`）：GM 再走远 → 佣兵留在原地（不追）；截图 `-Name s2-hold`；DB `mode=1`；audit `MERC_MODE`。
3. `/merc follow` → 佣兵重新靠拢；`/merc stop`（mode=2）→ 不跟随/不攻击（随后 `follow` 恢复）。
4. 记录：每个 mode 的 DB `mode`、audit、位置截图；无需精确坐标（截图/日志即可）。

### S3 主人攻击普通怪 → 佣兵协助 / 归属 / 独立经验
1. 在农场找一只普通怪（SCHOLIUM2 农场 Cow/Sheep/Hens，被动；不会主动打你；这是**协助/经验**测试，不是怪物选目标测试）。
2. 先记 DB/快照：`& "$toolDir\merc-evidence.ps1" -Action snapshot -Name s3-before`（记录 owner exp 由你截图 HUD；mercenary.exp）。
3. GM 点击/攻击该怪（主人先开怪；`owner->targetid` 指向怪）；Merc 应在 1–2 个 tick 后开始攻击同一只怪（`SendNpcAttack`；近战 2 格；间隔 1.8s）。
4. 观察：怪掉血；击杀后主人应获得经验/击杀（原逻辑）、**佣兵 exp 应增加**（=主人本次基础 exp 的 25%；`merc-evidence snapshot` 查 DB `exp`/`level`；map log `Mercenary: exp owner=Rei +...`；`merc-audit` 升级时）。主人经验条不变逻辑照旧；若开 GM 100 倍率，佣兵所得仍仅 25% 基础（可测：100x 下主人经验大幅变、佣兵 exp 不按 100x 放大；但不容易量化，报告只做定性/日志）。
5. 截图 `-Name s3-combat`（显示 Merc 在打怪/伤害飘字），以及击杀后 `-Name s3-after`；记录前后 DB exp、owner HUD 截图。
6. 归属：若佣兵补刀/击杀，主人仍应得经验/任务计数/击杀名归主人（`KillerName`=主人）；可看 map log/DB exp 或任务。（任务计数未单独造任务，首切片以 exp/KillerName/Battle 日志为主；在 runbook 结果里注明“任务计数仅代码路径未独立任务验证”如无现成任务。）

> 若 S3 找不到可点怪/佣兵不反击：看 map log 是否有 `Mercenary: spawned`、`Mercenary: exp`；确认 `owner->targetid` 在玩家攻击后已被设置（需要实际攻击动作）；`AGGRO` 是怪物→佣兵测试，不是这个。

### S4 怪物选佣兵 + 受击（`MERC AGGRO` 确定性路径）
> 需要普通怪（Cow/Sheep/Rat/Guard? 只接受 Race ANIMAL/NORM_MON；Cow/Sheep/Hens/Rat 都行）在 Rei/Merc 12 格内且 **Merc 比主人更靠近怪**。初始 Merc 生成在主人旁 +1 tile，通常满足；不满足就稍微靠近一只怪再把 Rei 往后站/移动一下。
```powershell
& "$toolDir\merc-admin.ps1" -Action AGGRO -Owner Rei
# 期望 OK monster=<idx> npc_nearest=10000+<mercIdx> attack_sent=1 merc_hp_before=190 merc_hp_after=<小于190或同值(未命中)>
```
- 该命令先用 **`NPC_IsWhoNearPC(monster,20)` 真实返回佣兵 id+10000**（证明怪物目标选择纳入佣兵），再设置其 targetid 并用正常 `BattleManager::SendNpcAttack(monsterId)` 发起一次攻击；这是确定性测试，不依赖 SCHOLIUM2 是否有主动 AI 怪。可重复多次直到 HP 降低/死亡（每次看 `merc_hp_after`）。
- 截图 `-Name s4-aggro`；DB hp 会更新（死亡时 `state=2,hp=0`）；audit `MERC_TEST_AGGRO`（每次），死亡时 `MERC_DEATH`。
- 若重复后仍未命中：`IsMissAttack` 可能 miss；再试；如始终 0 伤害，记录并升级 lead（可能是 Race/防御/封包路径问题）。AGGRO 报 `ERR no nearby monster selects merc` → 把 Rei 移到农场怪旁、让 Merc 在 Rei 与怪之间（先移动再 `/merc follow` 等 1-2s）；或靠近羊/鸡。
- **真实主动怪**（可选，如隔离服另有主动 AI 怪/任务触发）：站到主动怪附近，观察怪转向佣兵/佣兵掉血/佣兵反击；留截图。当前 SCHOLIUM2 可能没有主动 AI 怪，所以 AGGRO 是首切片的主证据。

### S5 独立经验 / 升级 / Lv20 技能解锁
- 快速（推荐）：admin `EXP`（直接给佣兵独立经验，不经主人）：
```powershell
& "$toolDir\merc-admin.ps1" -Action STATUS                     # 记 level/exp
& "$toolDir\merc-admin.ps1" -Action EXP -Owner Rei -Amount 150
# 期望 OK ... level=2 exp=50/200；MAP log Mercenary: exp +150 (admin), MERC_LEVEL_UP；DB level=2 exp=50
& "$toolDir\merc-admin.ps1" -Action EXP -Owner Rei -Amount 18950
# 期望 Lv20（1→20 共需 19000 exp；之前已用 150 则总 19100 → Lv20 exp=100/2000? 以实际输出为准）；audit MERC_LEVEL_UP + MERC_SKILL_UNLOCK skill=Taunt level=20；聊天/日志提示 skill unlocked: Taunt
```
（更简单：先 `EXP 19000` 直接 Lv20 exp=0；再截图 `snap-s5-lv20`；`STATUS` 应 `level=20 exp=0/2000 skills=Taunt`；DB 同；audit `MERC_SKILL_UNLOCK`。）  
- 上限/满级可后测（`MaxLevel=100` 硬编码；测试 `EXP` 大额接近 100 级会消耗大量；可选不做实机，仅代码审阅）。
- 自然战斗经验在 S3 记录；`EXP` 验证成长/解锁机制本身。
- **未解锁技能效果不存在**（M1）；仅记录/提示，不要期待释放技能。

### S6 死亡 → 医院复活（保留）
1. 阵亡：`& "$toolDir\merc-admin.ps1" -Action KILL -Owner Rei`（或 S4 重复 AGGRO 到死）。
   - 期望：`OK killed npc=...`；实体消失（下一 tick `DeleteNpc`）；`[Merc] Merc-Warrior died. Go to the hospital NPC and use /merc revive.`；DB `state=2,hp=0`，**level/exp 不变**；audit `MERC_DEATH`；map log `Mercenary: death ...`。截图 `-Name s6-dead`。
2. 复活（admin force，绕开医院距离；若想测聊天 `/merc revive`，临时 `HospitalNpcNo=0` 或在 NPC 附近）：
```powershell
& "$toolDir\merc-admin.ps1" -Action REVIVE -Owner Rei -Force
# 期望 OK revived Merc-Warrior Lv.<同> ...；实体重新出现；DB state=1,hp=190(满)、level/exp 与死亡前完全一致；audit MERC_REVIVE + MERC_SPAWN
```
   截图 `-Name s6-revived`；`STATUS` 显示同等级/exp/技能。核对死亡前后 DB 行：`level/exp/merc_class` 相同，`hp=MaxHp`。  
   - 玩家聊天 `/merc revive` 不带 force：若在 hospital 附近或 `HospitalNpcNo=0` 应成功；否则提示 `too far from hospital NPC`（记录）。  
   - 非死亡状态 revive 应 `ERR mercenary is not dead`。
3. 阵亡期间再次 hire 应拒绝（`already hired` / `dead; /merc revive first`）；可记录。
4. 若把 `ReviveCost` 设 >0（可选）：扣 owner Money；默认 0 不测。

### S7 解雇 / 保留档案 / 重雇 / 换职业
1. `& "$toolDir\merc-admin.ps1" -Action DISMISS -Owner Rei`（或聊天 `/merc dismiss`）：实体消失；DB `state=0`；audit `MERC_DISMISS`；`STATUS` → `not hired`。截图可选。
2. 同职业重雇（在 bar 附近或 `BarNpcNo=0`，或 `HIRE force`）：
   `HIRE -Owner Rei -Class warrior -Force` → 应 **恢复原等级/exp/装备**（因 row 保留；`ComputeHire` 同 class 不清 row）；audit `MERC_HIRE`，DB 同 row 同 level/exp；实体出现。对比 S7.1 前 level/exp（若之前 Lv20 则保持 Lv20 + 技能）。
3. 不同职业（可选）：`DISMISS` → `HIRE -Class mage -Force` → DB `merc_class=2,name=Merc-Mage,level=1,exp=0`；audit `MERC_CLASS_RESET`；截图 `Merc-Mage`。注意记录“不同职业重置”是首切片已定默认。
4. 解雇/重雇后每角色仍只有 1 个实体；`STATUS`/DB 一致。

### S8 DB/审计/回滚前收尾
- `& "$toolDir\merc-evidence.ps1" -Action snapshot -Name s8-final -GmPid <pid>` → 收集 DB/audit/map log/截图。
- `& "$toolDir\merc-evidence.ps1" -Action collect -Name run1` → 汇总到 `D:\BuildTools\merc-evidence\collect-run1-<ts>\`（audit、map log、DB 导出、ini、admin log、截图）。
- 退出 QA GM/observer 客户端（只关自己的）；不要动用户客户端。
- 回滚：
```powershell
& "$toolDir\setup-merc-isolated.ps1" -Action rollback
```
  期望：恢复 `MapServer.pre-merc-20261225.exe` → `MapServer.exe`（hash 回到 setup 前）、移除/还原 `mercenary.ini`、`DROP DATABASE merc_tmp_20261225`（`dragonraja*` 未动）、重启隔离 Map 5400、输出 `ROLLBACK_OK`。`status` 确认 `mercenary.ini=False`、temp DB 不存在、old exe hash 正确。  
  `-KeepDb` 可保留库作证据（但需在结果里注明未 drop；后续手动 `DROP DATABASE`）。
- 证据/日志/备份不删；`D:\BuildTools\merc-evidence\` 留着；报告/README 追加 QA 结果、未通过项、遗留。

---

## 5. 建议截图清单（QA 最少）

`merc-s1-hire-gm.png`（Merc-Warrior 出现在 Rei 旁）、`merc-s3-combat-gm.png`（协助打怪/飘字）、`merc-s4-aggro-gm.png`（受伤或怪朝向；可用后一帧）、`merc-s5-lv20-gm.png`（聊天提示/状态）、`merc-s6-dead-gm.png`、`merc-s6-revived-gm.png`、`merc-s7-mage-gm.png`（不同职业，可选）、`merc-s1-observer.png`（其他玩家可见，可选）。  
截图由 `merc-evidence.ps1 -Action snapshot` 自动存到 `shots\`；如需自定义命名可 `-Name` 后手动复制/命名。

## 6. 常见问题排查

| 现象 | 排查/处理 |
|---|---|
| `admin-calls.log` 无回复/`ERR AUTH_FAILED` | token 文件 `D:\DragonRajaGM\gm-client\gm-token.txt` 与隔离 `MapServer.ini [GmDev] TokenFile` 是否同一 64hex；AdminControl 端口 15400 是否听（日志 `AdminControl: listening`）；不要改用户 gm-client。 |
| `ERR owner not online` | 客户端未到世界/角色不是 test01/Rei；先用 QA 客户端登录到图。 |
| `ERR already hired` | 已有 active 或 dead 佣兵；`DISMISS` 或 `REVIVE` 先。 |
| `too far from bar NPC` / `too far from hospital NPC` | 用 admin `-Force`；或临时 `BarNpcNo=0`/`HospitalNpcNo=0`；或移到 NPC 附近（bar 76/hospital 79）。 |
| `DB save failed` / `DB load failed` | `mercenary.ini` 是否在 `server\resources`；`DbName` 是否 `merc_tmp_20261225`；drgame 是否被 GRANT；`merc` 表是否存在（`merc-evidence -Action db`）；map log 错误。 |
| `Mercenary: enabled` 日志没出现 | 新 exe 未安装/Map 未重启/ini 不在 `server\resources`；`status` 看 exe hash & ini；`setup` 重跑。 |
| 实体出现但名字/外观不对 | 首切片用 seed 模板 SprNo 81/84/85/83；`CMD_TAME_NAME_CHANGE` 由 Area/管理器发送；若名字未更新记 defect 并附截图/日志。 |
| `AGGRO` 报 no nearby monster | 靠近农场 Cow/Sheep/Hens 等普通怪（12 格内），并让 Merc 比 Rei 更靠近怪（先 `/merc follow` 等 1s，或让 Rei 后退一点）；只接受 ANIMAL/NORM_MON。 |
| 佣兵不攻击 | 确认是先由主人攻击同一只怪/怪正在打主人或佣兵（首切片不主动开怪）；距离 ≤2 格；map log 没有 exp 行则可能没进入战斗；`AGGRO` 仅测怪→佣兵。 |
| 复活后 HP 非满/等级丢 | 记录 DB 行、audit `MERC_DEATH`/`MERC_REVIVE`、map log；这属于阻断缺陷，报 lead/gm-client。 |
| 回滚后端口/DB 不对 | `status` 看 exe hash、5400、temp DB；若 13306 不在，`rollback` 不会 drop DB（会提示 WARN），需在 13306 起来后手工 `DROP DATABASE merc_tmp_20261225`；不要碰 dragonraja。 |

## 7. 回滚 SQL（若不使用脚本，或需手工）
- 临时库：`DROP DATABASE IF EXISTS merc_tmp_20261225;`（在 13306 用 root；不影响 dragonraja）
- 若曾用 `DbName=` 为空 / 直接写 `dragonraja`（不推荐）：`服务端\Mapserver\sql\mercenary-rollback.sql`（仅 `DROP TABLE mercenary`；旧表未改；可先 `RENAME TABLE mercenary TO mercenary_backup_20261225`）。  
- 还原 exe：`Copy-Item MapServer.pre-merc-20261225.exe MapServer.exe` → 重启隔离 Map；删除/还原 `server\resources\mercenary.ini`。
- 证据保留：`D:\BuildTools\merc-evidence\`；若需把 schema/rollback 也归档，复制 `服务端\Mapserver\sql\`。

## 8. 结果记录模板（QA 填回 lead/gm-client）
```md
### task-79 第一切片隔离实机结果
- 执行人/时间：
- 环境：quick8-test-env / map pid 起始/结束 / temp DB / exe hashes（setup 前/新/回滚后）
- S1 雇佣/唯一/实体： PASS/FAIL（证据 snap/shot）
- S2 follow/hold/stop： PASS/FAIL
- S3 协助/归属/独立经验： PASS/FAIL（前后 merc exp/owner 经验/日志）
- S4 怪选佣兵/受击（AGGRO 次数、hp_before/after）： PASS/FAIL
- S5 Lv20/技能解锁： PASS/FAIL（level/exp/skills/audit）
- S6 死亡/复活保留： PASS/FAIL（死亡前后 level/exp/装备、hp）
- S7 dismiss/重雇保留/换职业： PASS/FAIL
- 回归：observer/其他玩家、GM F9、普通玩家/怪物 AI（未见异常/异常）
- 回滚： PASS/FAIL（old exe hash、temp DB dropped、ini removed）
- 未完成/缺陷/需修：
```


