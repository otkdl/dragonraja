# MERC-M1 佣兵系统 M1 — 发布说明（2026-12-26）

- **发布结论**：已合入 `main` 并推送 `otkdl/dragonraja`；共享已部署（客户端 + 98 图 MapServer + DB `mercenary` 表 + `mercenary.ini`），共享实机冒烟**核心路径通过、有明确未验项（非阻断）**；M1 修复候选经独立 QA-119 **PASS**。
- **代码合并 HEAD**：`8f4421160173ee9f9bfe5c4dc72e7f738b3df75b`（`merge: integrate main d2cc8c8 (map editor V3 + docs) into merc-m1 release`；父 `ae18733b…`（`feature/merc-m1`，M1 + D1/D2 修复）与 `d2cc8c842801e44123e885376f4b5c4c63ff2f67`（main，地图编辑 V3 + 文档））；发布分支 `release/merc-m1`（worktree `D:\Dragonraja-worktrees\merc-m1-release`，clean）。
- **合并方式**：`main` 是 `8f44211` 的祖先（`git rev-list --left-right --count main...8f44211` = `0 21`），`git merge --ff-only release/merc-m1` **fast-forward** `d2cc8c8` → `8f44211`，无冲突、无手改代码（31 文件 +4054/−21，全部来自 release 分支）。随后仅追加本文档收尾 commit；最终 `main` HEAD 见 `D:\DragonRajaGM\docs\主控Handoff-2026-12-25-新需求批次.md` §8 与 `git rev-parse main`。
- **最终 QA / 交付**：
  - 独立 QA-117：`D:\BuildTools\qa-batch\REPORT-merc-m1.md`（M1 候选 `9789826`：有条件通过，发现 D1 中危 / D2 低危 / rollback 基线隐患）。
  - 独立 QA-119：`D:\BuildTools\qa-batch\REPORT-merc-m1-fix.md`（修复候选 `ae18733`：**PASS**，D1/D2/rollback/核心回归 spot 均通过，无阻断；残余见报告 §4）。
  - 共享部署/冒烟：`D:\DragonRajaGM\docs\MERC-M1-DEPLOY.md`（task-120；**已部署并完成核心实机冒烟，非阻断残余**）。
  - 关联 NPC L1 发布：`D:\DragonRajaGM\docs\NPC-L1-DEPLOY.md`、`D:\DragonRajaGM\docs\NPC-L1报告.md`、`D:\BuildTools\qa-batch\REPORT-npc-l1.md`（RajaGM 工具 app，非本仓库代码；见 §6）。

## 1. 提交范围（`main..8f44211`，21 个提交 / 31 文件）

| 提交 | 内容 |
|---|---|
| `3951824`…`4ca84b5`、`596b105`、`09d3a74`、`8afd64c` | 第一切片：四职业数据模型/持久化、`/merc`+`GM MERC`、跟随/怪物可选/反击/归属/独立经验/阵亡医院复活/每角色 1；隔离 runbook/脚本；显式 SQL + 回滚 |
| `b772521` | 合并 `feature/batch-mercenary`（第一切片）到 `feature/merc-m1` |
| `feab4e8` | **M1 服务端**：四职业 Lv20 技能（效果/冷却/精力/审计）、`MERC DETAIL`、`owner_char_id/created_at/dismissed_at`、登录按 DB hp 恢复、KILL 审计等 |
| `fba2d88` | **M1 客户端**：`/merc ui` 三合一面板（酒吧四职业卡 / 面板技能+8 装备槽 / 医院复活）、中文 UI、四职业技能展示 |
| `9789826` | M1 报告/runbook/脚本；`merc-admin` DETAIL+RAW 修复；setup 默认候选切 M1 |
| `f868407` | **D1**：升级后同步活实体 `HpMax/Hp/row.hp`（`SyncEntityStats`），Heal 按新上限；MODE 审计 `by=ui/admin` |
| `0810f0f` | **D2**：`/merc ui` 结束聊天模式；面板 MODE 带 `ui` 标记 |
| `369ed36`、`38ace8a` | rollback/基线脚本：固化并校验 V3 基线（`A4AE967B…`/`7F4CEDB8…`），绝不再回退陈旧 C4D1；DROP 本次记录临时库；无条件移除 `mercenary.ini` |
| `b0d1151` | 恢复 `GmDevMerc.cpp` UTF-8 BOM（MSVC CP936 必需） |
| `6dea114`、`27e3043` | admin-only `TESTHP` 测试辅助（仅 loopback admin token，确定性验证 Heal 阈值） |
| `e8187df` | **D2**：`EditWndMgr` 把聊天 EDIT 的按键路由到 `GmDevMercOnKeyDown`（Map→Merc→GM），聊天 EDIT 持焦点时一次 Esc 即关面板 |
| `ae18733` | M1-FIX 报告/runbook/报告引用；setup 默认候选切新 ODBC 候选 `FE6185FC…` |
| `8f44211` | 合入 main V3 线 `d2cc8c8`（地图编辑 V3 + Santa V2 + 文档），仅文档合并、无冲突 |

涉及源码：`服务端/Mapserver/HigherLayers/MercenaryManager.cpp/.h`、`AIManager.cpp`、`Area.cpp`、`BattleManager.cpp`、`CharInfo.cpp`、`DragonServer.cpp`、`NPC_pattern.cpp/.h`、`Npclist.cpp`、`OP_Battle.cpp`、`AdminControl.cpp`、`MapServer.vcxproj`；`服务端/Client/Debug/GmDevMerc.cpp/.h`、`Chat.cpp`、`EditWndMgr.cpp`、`GmDevClient.cpp/.h`、`dragon.cpp`、`gameproc.cpp`；`服务端/Mapserver/sql/mercenary-schema.sql`、`mercenary-rollback.sql`、`mercenary.ini.example`；`tools/mercenary/*.ps1`；`docs/mercenary/**`。未改地图 V3/Santa 功能代码、旧表/玩家数据。

## 2. 用户可见变化

### 2.1 三合一面板（GM 客户端，GM_DEV_BUILD）

- 入口：聊天输入 `/merc ui`（别名 `/merc panel`）打开；`Esc`（一次）或「关闭」退出；不占 1–8 快捷格，不吞普通聊天、F9 GM 面板、F10 地图编辑。
- 单窗口三块（1280×720）：
  - 左 = **佣兵酒吧**：四职业中文卡（战士/法师/盗贼/祭司：定位、初始 Lv.1、5 技能概览、已实装 Lv.20 技能、当前佣兵标记/已选高亮）+「雇佣所选职业：<职业>」。
  - 右上 = **佣兵面板**：中文职业名、等级、经验条、状态（存活/已阵亡）、模式、HP 条、精力、5 技能锁定/解锁与 CD/精力说明、8 装备槽查看（M1 仅查看，未开放穿脱/更换）、跟随/停留/停手/解雇（二次确认）/刷新。
  - 右下 = **医院**：阵亡时显示复活按钮及“等级/经验/技能/装备全部保留”说明。
- 数据：`MERC DETAIL <owner>` 紧凑 key=value；动作 `HIRE/DISMISS/REVIVE/MODE` 经现有 loopback GM token 通道，服务端保留 NPC 距离/唯一佣兵/DB 校验；owner 用角色名原始字节（中文名可用）。
- 实体名/DB 名仍为 `Merc-Warrior` 等 ASCII；无新美术；未做装备图标/纸娃娃预览（文字槽位）。

### 2.2 四职业 Lv20 技能（实际效果）

| 职业 | 技能 | 效果 | 触发 | 冷却 / 精力 |
|---|---|---|---|---|
| 战士 | 挑衅 Taunt | 6 格内正在交战的普通怪 `targetid` 转火佣兵（写 `targetid=npcId+10000`，怪自然攻击佣兵） | Lv≥20、有目标、有怪被转火 | 12s / 25 |
| 法师 | 魔法飞弹 MagicMissile | 9 格内对当前普通怪追加一次真实攻击（走 `SendNpcAttack` 原战斗管线：伤害/飘字/击杀归属/经验） | Lv≥20、目标 9 格内 | 3s / 20 |
| 祭司 | 治疗术 Heal | 主人/佣兵中 HP% 最低且 `<70%` 者回复 `25+3*Lv`（Lv20=85，`SendCharacterCondition(+heal)`）；Lv20 上限 720 → 阈值 `hp<504`（504 不触发、503 触发→588） | Lv≥20、最低者 <70%、精力足够 | 6s / 25 |
| 盗贼 | 远程射击 RangedShot | 9 格内对当前普通怪追加一次真实攻击 | Lv≥20、目标 9 格内 | 2.5s / 15 |

- 精力 0..100、每秒 +5（内存态，重登回满）；施放写 `MERC_SKILL` 审计；Lv40–100 保持解锁/审计/UI 展示（效果留 M2）。
- 普攻射程：战士 2 格+12px、法师 7 格、祭司 4 格、盗贼 8 格（法师/盗贼不再贴身）。
- Lv20 上限：战士 760 / 法师 710 / 盗贼 720 / 祭司 720（`MaxHpFor` 未改）。

### 2.3 D1 / D2 修复与数据正确性

- **D1（升级后 HpMax/Heal 按旧上限）**：`SyncEntityStats()` 在 `GrantExp` 升级后（及 tick 安全网）同步活实体 `HpMax=MaxHpFor(row)`、`Hp += 新上限−旧上限` 并 clamp、写 `row.hp`；保留已受伤量（如战士 Lv1 120/190 → Lv20 690/760）。Heal 阈值/量随新上限（720 → `<504`、+85、CD 6s）。
- **D2（`/merc ui` 首 Esc 只退聊天）**：`Chat.cpp` 本地入口结束聊天模式；`EditWndMgr` 在 Map→Merc→GM 顺序中路由聊天 EDIT 的 `WM_KEYDOWN` 给佣兵面板；`/merc ui`、`/merc panel` 均一次 Esc 关；F10/F9 分层、普通聊天、面板内聊天、关闭按钮、`by=ui` MODE 审计实测通过。
- **数据正确性**：首 HIRE 即写 `owner_char_id`；`created_at` 只在首插写入；`state=0` 写 `dismissed_at`；DB `hp` 每 3s 节流落库且离线/死亡/复活/操作即时保存；登录/进图按 `row.hp` 恢复（clamp 1..HpMax）；KILL 审计管理测试路径记 `killer=admin-test`。
- **rollback/基线**：`setup-merc-isolated.ps1` 固化并校验 V3 基线（quick8 `A4AE967B…` / INI `7F4CEDB8…`），rollback 只还原校验过的基线，移除 `mercenary.ini`，DROP `last-setup` 记录的临时库并校验无 `Mercenary: enabled` 行。
- **admin-only `TESTHP`**：`MERC TESTHP <owner> <hp>`（仅 loopback admin token，`merc-admin.ps1 -Action TESTHP`）用于确定性验证 Heal 阈值；不改生产规则，玩家路径不可达；发布方接受其保留在候选构建中（见残余）。

## 3. 共享部署与备份（2026-12-26，task-120；收尾只读复核未重做）

| 对象 | 当前共享值 | 旧值 / 回滚备份 |
|---|---|---|
| GM 客户端 exe | **`0CEB21CC4C31119B4DBF865955D4D11E85762215126C49D6555E22A11A0B3555`**（4,615,680 B），`D:\DragonRajaGM\gm-client\dragonraja-gm.exe` | `E911CC4F…`（4,587,008 B），`backups\merc-m1-20261226\client\dragonraja-gm.exe.E911CC4F-mergepre.bak` |
| ODBC 版 98 图 MapServer | **`FE6185FC832BE430DFACCCA7EEC723B1715118CDFC711529828D167460359D04`**（1,862,656 B），98/98 唯一 hash | `4A2E216D…`（1,756,672 B），`backups\merc-m1-20261226\server\MapServer.exe.4A2E216D-mergepre.bak` + 98 行 manifest |
| 4 运行图 | ma_in **342576**（5000/15000）、k_sung2 **314004**（5010/15010）、scholium **343364**（5300/15300）、scholium2 **341900**（5830/15830），均 2026-12-26 10:05 启动 | 仅重启这 4 个共享 MapServer；DB/Agent 未重启；隔离 quick8 未触碰 |
| DB `dragonraja_total` | **43→44 表**，新增 `mercenary`（InnoDB/utf8mb4，主键 `owner_name`）；`AutoMigrate=0`，显式 SQL；冒烟后 1 行测试归档（`Rei`，`state=0`，`dismissed_at` 已写，`archive_kept=1`，未物理删除） | 迁移前备份 `backups\merc-m1-20261226\db\dragonraja_total-before.sql`（81,718 B，sha `4C98E4A8…`，43 表、无 `mercenary`）；回滚 SQL `服务端/Mapserver/sql/mercenary-rollback.sql` |
| `mercenary.ini`（新增） | `D:\DragonRajaServer\resources\mercenary.ini`，235 B，sha `388E5923…`：`Enabled=1 AutoMigrate=0 DbName=dragonraja_total ExpPercent=25 MaxLevel=100 BarNpcNo=76 HospitalNpcNo=79 InteractRangeTiles=8 ReviveCost=0 MaxPerMap=64 AttackIntervalMs=1800` | 迁移前不存在；`config\mercenary.ini.pre-state.txt`、`config\mercenary.ini.applied` |
| 保留资产 | Santa V2 3 raw / idle/walk/walkB、`gm-dev.txt`/`gm-token.txt`/`gm-admin-ports.json` 9/9 hash 一致；V3 overlay `7741DC51…`（601 B）未变 | `pre-state.txt`、`preserve-hashes-before.txt` |
| clean 服务端候选（未部署） | `674A05F3A7713B05611E3E4B76C0B9E1CBFED9353CB74E13F3F406106775368A`（1,862,656 B） | 仅 clean/隔离用；共享使用 ODBC 版；clean 未实机 |

- 4 图启动日志含 `Mercenary: enabled=1 auto_migrate=0 db=dragonraja_total exp_percent=25 max_level=100 bar_npc=76 hospital_npc=79 follow_gap=4 aggro_range=10`、`Operations rates:`、`GmSpawn/GmMap/GmDev/AdminControl` 行；未见 `Mercenary: DB load failed`/`SQL failed`。
- 备份根：`D:\DragonRajaServer\backups\merc-m1-20261226\`（client/server/db/config/pre-state）。
- 回滚步骤见 `D:\DragonRajaGM\docs\MERC-M1-DEPLOY.md` §7（未执行；材料已复核）。

## 4. QA 与残余（非阻断）

- **QA-117**（`REPORT-merc-m1.md`，候选 `9789826`）：**有条件通过** — 面板/全部按钮真实点击、四职业 HIRE→Lv20、Taunt/MagicMissile/RangedShot 实机触发、阵亡→真实点击 REVIVE→重登、DISMISS 二次确认/归档、字段修复通过；发现 D1（中危：Heal 按旧 Lv1 上限）、D2（低危：首 Esc 只退聊天）、rollback 基线隐患 → 已由 `ae18733` 修复。
- **QA-119**（`REPORT-merc-m1-fix.md`，候选 `ae18733`）：**PASS，无阻断** — D1 四职业 HpMax/Hp（战 690/760、法 710/710、盗 720/720、祭 720/720）、Heal 504 不触发 / 503→+85→588/720 / CD 6797ms、复活→重登 720/720、DB 字段；D2 一次 Esc/关闭按钮/F10/F9 分层/聊天/`by=ui`；rollback 恢复 A4AE/7F4C 非 C4D1；四职业技能实机触发、真实点击 4 次雇佣/模式/解雇/复活；clean hash/大小/构建日志/字面量与 ODBC 差分核对。
- **共享实机冒烟**（task-120，`MERC-M1-DEPLOY.md` §5–§6）：登录→`/merc ui` 三合一面板、admin 强制雇佣→刷新展示、跟随/停留/停手（`by=ui`）、admin EXP→Lv20 挑衅解锁（面板/聊天/审计）、解雇二次确认、一次 Esc 关、F9、普通聊天、F10 V3 overlay 均通过；DB 字段/审计（9 条，`Merc-Warrior` Lv20 hp 760）与回滚备份核对通过；客户端 PID **340092** 留世界给用户。
- **残余 / 未验（如实，非阻断）**：
  1. 共享真实 UI 雇佣成功链路未验：真实点击「雇佣所选职业：战士」被 NPC 距离规则拒绝（角色不在酒吧 NPC #76 旁），随后用 admin `HIRE … force` 建立；隔离 QA 已覆盖真实点击雇佣成功。
  2. 共享仅验 Lv20 解锁，未实际释放技能/治疗；技能实际释放、Heal 阈值由隔离 QA-117/119 覆盖（含 `TESTHP`），共享未重跑。
  3. 共享未做死亡/复活、重登、自然 AGGRO/怪打佣兵、owner 治疗、`IsChatBoxLock` 聊天锁、真实战斗跨 `<504` 阈值；隔离 QA 已覆盖死亡→点击复活→重登。
  4. clean 服务端 `674A05F3…` 未实机；共享使用 ODBC 版 `FE6185FC…`（98 图一致）。
  5. `by=ui` 仅覆盖 MODE；HIRE/DISMISS/REVIVE 审计与 admin 不可区分（设计范围）。
  6. `TESTHP` 为 admin-only 测试辅助保留在 clean/ODBC 构建中（仅 loopback admin token；未做远端拒绝测试/源码门控复核，发布方已知情）。
  7. 装备槽仅查看（穿脱/更换未开放）、Lv40–100 技能仅解锁展示（效果 M2）、实体名仍 ASCII、无新美术/纸娃娃；`/merc` 文字子命令、observer、多图/多佣兵并发、MaxPerMap 上限、真实击杀归属/任务计数、中文角色名、ReviveCost>0 未逐项实机。
  8. 面板重登后左侧职业卡高亮默认仍在第 0 张（当前佣兵信息正确，非阻断，建议 M2 同步）。
  9. 测试佣兵保留归档行 1 行（`Rei`，state=0，`archive_kept=1`），未物理删除；角色 HP 310/395 为冒烟前既有状态。
  10. 用户可自行按 `MERC-M1-DEPLOY.md` §7 回滚；当前共享保持新版运行。

## 5. 收尾环境核对（task-121，只读）

- `main`：`d2cc8c8` → **`8f44211`**（fast-forward）→ 仅文档收尾 commit（README/CHANGELOG/本发布说明）；`git ls-remote otkdl refs/heads/main` == 本地 HEAD（push 后核对，见 Handoff §8）。
- 用户脏文件保留未提交/未覆盖（SHA-256 合并前后一致）：`服务端/DBDemon/MySql.cpp` `5459D616…`、`服务端/DBDemon/MySql.h` `18740AD6…`、`服务端/Library/Shared/MySqlOdbcConnection.h` `37A5F55C…`；`artifacts/` 未动；`git status` 仅这 3 文件 + `artifacts/`。
- 收尾只读复核：客户端 `0CEB21CC…` 4,615,680 B、98/98 Map `FE6185FC…`、4 共享 Map 与端口正常、客户端 PID 340092 仍存活 Responding 且在世界；未改代码/未构建/未部署/未重启/未动共享/DB/INI/overlay/客户端；quick8 基线 Map PID 308868 未触碰；RajaGM app 未触碰（NPC L1 `2C39C5F8…`、PID 300096 仍在）。

## 6. 关联发布：NPC L1（RajaGM 工具，非本仓库代码）

- 2026-12-26 03:13–03:16 已部署 **NPC 任务编辑器 L1** 到 `D:\DragonRajaGM\app\RajaGM.dll`（`2C39C5F8…`，544,256 B；旧 `F1325D4C…` 已备份 `backups\app-pre-npc-l1-20261226-0317\`），RajaGM app 留桌面运行（PID 300096）。
- 独立 QA：`D:\BuildTools\qa-batch\REPORT-npc-l1.md`（task-115 通过，无阻断；入口探针 5/5；工作台独立冒烟 PASS）；报告 `D:\DragonRajaGM\docs\NPC-L1报告.md`、`NPC-L1设计-安全写回切片.md`；部署/回滚 `D:\DragonRajaGM\docs\NPC-L1-DEPLOY.md`。
- 状态与残余：已安装启动、入口按钮只读确认存在；**「真实 GUI 点击导航 → 拉起 L1 工作台」未实机验证**、真实 MySQL 写回与游戏内生效未验（如实标注）；旧 DLL 可一步回滚。NPC L1 改动不在本 Git 仓库（RajaGM 独立工程），与佣兵 M1 互不依赖。

## 7. 关联文档

- 仓库内：`docs/mercenary/M1-report.md`、`docs/mercenary/M1-FIX-report.md`、`docs/mercenary/first-slice-report.md`、`docs/mercenary/isolated-runbook.md`；`服务端/Mapserver/sql/mercenary-schema.sql`、`mercenary-rollback.sql`、`mercenary.ini.example`；`tools/mercenary/setup-merc-isolated.ps1`、`merc-admin.ps1`、`merc-evidence.ps1`。
- 部署/冒烟：`D:\DragonRajaGM\docs\MERC-M1-DEPLOY.md`（顶部 §0 收尾、§7 回滚、§8 残余）。
- 实现/修复报告：`D:\DragonRajaGM\docs\MERC-M1报告.md`、`MERC-M1-FIX报告.md`；证据 `MERC-M1-evidence\`、`MERC-M1-FIX-evidence\`。
- QA：`D:\BuildTools\qa-batch\REPORT-merc-m1.md`（QA-117）、`REPORT-merc-m1-fix.md`（QA-119）；隔离脚本/证据 `D:\BuildTools\qa-batch\merc-m1-fix-qa-independent\`。
- NPC L1：`D:\DragonRajaGM\docs\NPC-L1-DEPLOY.md`、`NPC-L1报告.md`、`D:\BuildTools\qa-batch\REPORT-npc-l1.md`。
