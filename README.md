<p align="center">
  <img src="docs/images/dragonraja-logo.png" width="420" alt="DragonRaja 龙族 logo"/>
</p>

<h1 align="center">Dragon Raja · 龙族 Windows / MySQL</h1>

<p align="center"><b>把 2000 年的龙族网游，带到 Windows 与 MySQL。</b></p>

<p align="center">
  <img src="https://img.shields.io/badge/release-v1.0.2-344ec7" alt="release: v1.0.2"/>
  <img src="https://img.shields.io/badge/stage-Active%20Development-0e7490" alt="stage: Active Development"/>
  <img src="https://img.shields.io/badge/interface-Win32%20%C2%B7%20MySQL-315ab0" alt="interface: Win32 · MySQL"/>
  <img src="https://img.shields.io/badge/repo%20access-Public-4b5563" alt="repo access: Public"/>
</p>

<img src="docs/images/dragonraja-game-home.png" alt="真实 DragonRaja 游戏画面：自绘圣诞老人、[GM] 与原生 [龙族官方] 并存" width="100%"/>

更新日期：2026-12-27。本仓库提供游戏客户端、服务端源码和MySQL数据库安装文件。

使用顺序：[完整操作流程](#从安装到进入游戏) → [数据库安装](database/README.md) → [源码编译](#源码编译说明) → [服务端配置启动](#服务端使用说明) → [客户端IP与登录](#客户端配置与进入游戏)。本仓库没有注册网站，也不包含完整游戏运行资源。

## 2026-12-27 · 佣兵系统 V9（职业设计造型 8 向动画 / 玩家式四槽装备与职业限制 / 默认跟随+攻击 / 新 UI·HUD·自见提示）

**V9 是当前最终功能版本**。已把 `feature/merc-ui-ref` **`5c603d7`** 以 `--no-ff` 合入 `main`（合并提交 **`2bc6628`**，父 `1ccfc34`（V7）× `5c603d7`；含 V8 + V9 全部 29 提交 / 222 文件 / +29,258 −516；无冲突、未手改功能代码；用户 3 个 ODBC 脏文件与 `artifacts/` 未提交、未覆盖），并已推送 `otkdl/dragonraja`。完整图文说明见 **[docs/RELEASE-V9.md](docs/RELEASE-V9.md)**，GitHub Release 见 [merc-v9](https://github.com/otkdl/dragonraja/releases/tag/merc-v9)。

**验证口径：最终共享版 QA「有条件通过、0 阻断」**（`D:\DragonRajaGM\docs\MERC-V9-FINAL-QA.md`；GM `DF51046F…` / 普通 `DF1B0809…` / ODBC `734B487B…`×98 / raw 146）。已验：新 UI 三窗+四槽、给装备/替换/卸下/点槽、职业限制（本地红框+服务端兜底）、四职业职业造型与职业装备、8 向实拍、默认跟随+攻击、自见黄字、阵亡→REVIVE（同构建）；**未验**：buff/heal 实机、taunt 最终版专项、Warrior attack/hurt/battle_walk 实机、职业限定武器、72 满包/绑定、普通 exe、跨图/自动替换等（详见发布说明 §5）。本轮未改功能/共享/DB/客户端。

**配图规则**：一个功能只一张图，**9 张全部按实际像素 1/3 缩放**（1280×720 → 427×240；3440×790 → 1147×263）；旧 V7 影子/多图/旧 UI 配图已从当前说明与 main 移除（`merc-v7` tag/Release 仅保留历史并标注 superseded）。

![V9 新 UI：状态/佣兵/物品三窗同屏 + 玩家式四槽（主手/头/身/副手，左列饰品×2/项链/鞋）](docs/images/merc-v9/01-new-ui-three-windows-four-slots.png)

![装备替换：饰1 9004→9006，旧装自动回背包（装备 2/8）](docs/images/merc-v9/02-equip-replace-ring.png)

![职业限制：法师帽拖向战士头槽 → 红框+ghost×，提示不适用；不发包、DB 不变](docs/images/merc-v9/03-class-restriction-red-frame.png)

![默认「跟随+攻击」：GM OFF 后佣兵自动迎战（本轮 exp +213）](docs/images/merc-v9/04-default-follow-attack.png)

![自见系统提示：仅自己可见的左上黄色 Merc 系统行](docs/images/merc-v9/05-owner-only-self-notice.png)

![四职业设计造型关键姿态：Warrior/Mage/Priest/Rogue × idle/battle/attack × 4 视角（8 向 raw 离线接触表）](docs/images/merc-v9/06-class-design-keyposes.png)

![世界 Warrior 职业造型 + 脚底右上贴脚影（当前帧地面投影）](docs/images/merc-v9/07-world-shadow-warrior.png)

![阵亡态（新四槽布局）：HP 0/790、阵亡印章、技能压暗、仅复活图标；同构建 REVIVE 已验](docs/images/merc-v9/08-dead-state-new-layout.png)

![四职业职业装备实装（祭司示例）：8310 长袍 + 8314 圣帽，装备 2/8、DEF 63](docs/images/merc-v9/09-four-class-equip-priest.png)

- **新 UI / 四槽**：佣兵窗 327×359 非模态（y=20 贴顶栏下）；右四槽 主手/头/身/副手，左列 特殊物品×2/项链/鞋；2001 bust + HP/斗志/DEF/ATK + 5 技能 + 4 模式图标 + 复活图标；佣兵窗打开时左侧 HUD 隐藏，原生物品窗/状态窗未动。三窗同屏见 `B02`。
- **装备**：拖拽/点选→点槽/Shift+右键三入口；已占槽替换旧装自动回背包、点槽/拖回背包卸下；原子 SQL + HP/DEF/ATK 刷新、单在途去重；8317→身（DEF 77）、6002→主手（ATK 71）、9004→9006 替换等已验，无复制/无丢失。
- **职业限制**：本地 `CItem` 职业标志红框+ghost×+提示（不发包、audit Δ0）+ 服务端 `reason=class` 兜底；Warrior 8317/8316、Mage 8308/8309、Rogue 8304/8305、Priest 8310/8314 实装，互斥装备拒绝。职业限定武器未验（DB 无低等级限定武器）。
- **造型 / 动画**：134 张职业设计 8 向 raw 重排进原生动画槽（idle3/walk6/battle_walk6/battle3/run6/attack3–4/hurt2/die4）+ 12 bar/bar2/bust = 146；四职业造型恢复、8 向原画保留；idle 呼吸、run 镜像主人、Follow/Hold/Stop 随主人、Attack 恒战斗；装备不改外观；Warrior attack/hurt/battle_walk 仅离线。
- **影子**：`BlendGroundShadow` 当前帧脚底右上地面投影（50% 暗化，适配各 state cell）；V7 的轮廓平移影子与旧图已弃用；暗草偏淡，未做像素量测。
- **默认跟随+攻击 / 自见提示 / HUD / taunt / 施法 / 阵亡**：默认 `mode=3`（交叉剑金高亮）；GM OFF 自动迎战（本轮 exp +213、hp 788→8）；左上 `[Merc]` 黄字仅自己可见；左侧 152×42 HUD 点头像开窗、700ms 刷新；taunt 6 格/8 目标/8s + 旧 AI 怪支持（最终版专项/7–8 群未验）；对佣兵施法仅历史选中目标验证，实际加血未验；阵亡印章/技能压暗/仅复活图标 + REVIVE 已验（同构建 task-173）。
- **未验 / 限制**：buff/heal 最终版实机、taunt 最终版专项转火、Warrior attack/hurt/battle_walk 实机、8 向逐向量测、模式切换 UI/持久化、72 满包/等级绑定、普通 exe 实机、跨图/快捷 143,45/自动替换/F10、自见双连接、医院 NPC 旁真实点击复活、多佣兵并发等；服务端拒绝文案英文职业名、世界公告与黄字局部重叠、阵亡印章与斗志轻微重叠、旧设计 raw 13 条离群 NOTE、Hold 下整屏不重绘（引擎）等为非阻断限制，详见发布说明 §5。
- **升级 / 回滚 / 旧 V7**：客户端 exe-only 更新须配套 146 raw；ODBC `734B487B…`×98；DB 44 表、已有库无需迁移（新库 `mode` 默认 3）；回滚见发布说明 §6（未 force）。旧 V7 说明已 superseded：[docs/RELEASE-V7.md](docs/RELEASE-V7.md) 与 GitHub Release `merc-v7` 正文仅保留历史指引，旧 18 图已从 main 移除。

## 2026-12-26 · 佣兵系统 M1（三合一面板 / 四职业 Lv20 技能 / D1·D2 修复）

已合入 `main`（`release/merc-m1` `8f44211`，自 `d2cc8c8` **fast-forward**，21 提交 / 31 文件，无冲突、未手改代码；`main` 地图 V3/Santa 与文档完整保留）并部署共享；M1 修复候选经独立 QA-119 **PASS**，共享实机冒烟核心通过（非阻断残余见下）：

- **三合一面板（GM 客户端）**：聊天 `/merc ui`（别名 `/merc panel`）打开 1280×720 单窗口——左「佣兵酒吧」四职业中文卡+雇佣；右上「佣兵面板」等级/经验/状态/HP/精力/5 技能/8 装备槽（M1 仅查看）/跟随·停留·停手·解雇二次确认·刷新；右下「医院」阵亡复活。一次 `Esc` 或「关闭」退出；不占快捷格，不吞聊天/F9/F10。数据经 `MERC DETAIL` + 现有 loopback GM token 通道，服务端保留 NPC 距离/唯一佣兵/DB 校验。
- **四职业 Lv20 技能（实际效果/冷却/精力）**：战士·挑衅（6 格内怪物转火，CD12s/25）、法师·魔法飞弹（9 格追加真实攻击，CD3s/20）、祭司·治疗术（HP% 最低且 `<70%`，回 `25+3*Lv`=85，CD6s/25；Lv20 上限 720 → `<504` 触发）、盗贼·远程射击（9 格追加真实攻击，CD2.5s/15）；精力 0..100 每秒 +5，施放写 `MERC_SKILL` 审计；Lv40–100 仅解锁展示（M2）。
- **D1/D2 修复**：D1 升级后 `SyncEntityStats()` 同步活实体 `HpMax/Hp/row.hp`（战 760/法 710/盗 720/祭 720），Heal 按新上限（504 不触发、503→+85→588/720、CD≈6.8s）；D2 聊天 EDIT 按键路由到佣兵面板（Map→Merc→GM），`/merc ui`、`/merc panel` 一次 Esc 关；F10/F9 分层、关闭按钮、普通聊天、`by=ui` MODE 审计通过。另修 `owner_char_id/created_at/dismissed_at/DB hp`、登录按 DB hp 恢复、KILL 审计；rollback 固化 V3 基线（`A4AE967B…`）不再回退陈旧 C4D1。
- **DB 迁移 / INI**：真实库 `dragonraja_total` **43→44 表**，新增 `mercenary`（InnoDB/utf8mb4；`AutoMigrate=0`，显式 `mercenary-schema.sql` + `mercenary-rollback.sql`）；迁移前完整备份 `backups\merc-m1-20261226\db\dragonraja_total-before.sql`（81,718 B / `4C98E4A8…` / 43 表）。新增 `D:\DragonRajaServer\resources\mercenary.ini`（235 B / `388E5923…`；`Enabled=1 AutoMigrate=0 DbName=dragonraja_total ExpPercent=25 MaxLevel=100 BarNpcNo=76 HospitalNpcNo=79 …`，仓库示例 `服务端/Mapserver/mercenary.ini.example`）；测试佣兵已解雇为归档 1 行（`state=0`、`archive_kept=1`，未物理删除）。
- **共享部署（2026-12-26）**：GM 客户端 exe **`0CEB21CC4C31119B4DBF865955D4D11E85762215126C49D6555E22A11A0B3555`**（4,615,680 B）；ODBC 版 98/98 MapServer **`FE6185FC832BE430DFACCCA7EEC723B1715118CDFC711529828D167460359D04`**（1,862,656 B，4 运行图 ma_in 342576 / k_sung2 314004 / scholium 343364 / scholium2 341900 已重启，DB/Agent 未重启）；clean 候选 `674A05F3…` 未部署/未实机；备份：旧客户端 `E911CC4F…`、旧 Map `4A2E216D…`（`D:\DragonRajaServer\backups\merc-m1-20261226\`）；V3 overlay `7741DC51…`（601 B）与 Santa/GM 资产未变；共享客户端 PID **340092** 留世界。
- **QA / 交付**：独立 QA-119 `D:\BuildTools\qa-batch\REPORT-merc-m1-fix.md` **PASS**（D1/D2/rollback/四职业技能实机、真实点击 4 次雇佣/复活/重登均通过；前序 QA-117 `REPORT-merc-m1.md` 的条件通过项已修）；部署/冒烟/回滚 `D:\DragonRajaGM\docs\MERC-M1-DEPLOY.md`。残余（非阻断）：共享真实 UI 雇佣成功链路未验（距离拒→admin force；隔离 QA 已覆盖真实点击雇佣）、共享仅验 Lv20 解锁未释放技能/治疗、共享未做死亡复活/重登/自然 AGGRO/owner 治疗/聊天锁；clean 未实机；`by=ui` 仅 MODE；`TESTHP` admin-only 测试辅助保留；装备穿脱/Lv40–100 技能效果/中文实体名/新美术留 M2。当前主工作区仅用户 ODBC 3 脏文件 + `artifacts/` 未提交、未覆盖。
- **关联发布 NPC L1（RajaGM 工具，非本仓库代码）**：同日已部署 `D:\DragonRajaGM\app\RajaGM.dll` `2C39C5F8…`（旧 `F1325D4C…` 已备份），QA-115 通过（入口探针 5/5、工作台独立冒烟 PASS），「真实 GUI 点击导航→拉起工作台」未实机、真实 MySQL 写回未验；见 `D:\DragonRajaGM\docs\NPC-L1-DEPLOY.md`、`NPC-L1报告.md`、`D:\BuildTools\qa-batch\REPORT-npc-l1.md`。
- 发布说明与提交范围：[MERC-M1 佣兵系统 M1 发布说明](docs/MERC-M1-佣兵系统M1-发布说明.md)；仓库内报告 `docs/mercenary/M1-report.md`、`M1-FIX-report.md`、`first-slice-report.md`、`isolated-runbook.md`。

## 2026-12-26 · F10 地图编辑 V2 与 Santa V2 统一（合并发布）

已合入 `main`（合并提交 `cff3395`，合入 `feature/map-editor-v3` `2695263` = 地图编辑 V2 `5e994e3` + Santa V2 `acee895`）并部署共享，最终独立 QA-111 **通过（合并版核心实机，非阻断）**：

- **笔刷左面板多选随机**：F10 地块模式常驻左面板（搜索、全部/地面/前景/屋顶/复合 5 分类、4 列 64px 缩略图、滚动、已选 N/8、清空）；单击缩略图多选（最多 8），落笔时每个目标格从已选笔刷中随机抽一个（server `ApplyTile` 可选第 8 段调色板，同一 undo 快照，整笔一次 `Z` 可撤销）；右键吸取保留并同步选择，`E/B` 聚焦/收起/展开。
- **镜头速度滑杆**：HUD 标题行右侧 `镜头速度` 轨道 8..32 px/帧，默认 10，显示当前值与 `Shift` 值；点击/拖动即时生效；`Shift` 保留 2.4×（10→24），各模式共用。
- **传送点编辑面板**：右侧面板列出当前图 overlay `W` 行，编辑目标地图/X/Y/名称，支持步进、预设 `T`、当前图 `G`、应用/取消/定位/删除、`A/N` 光标新增 1×1、撤销/恢复全部/重同步；非法输入红色提示不发送；写 overlay `W` + audit；服务端新增 `set <id> <map> <tx> <ty> <name>`（一次 undo）；修复 W 同步行 `sscanf` 10 字段解析（`5e994e3`）与编辑键盘归属 P0（`c0d028a`/`5fdecc2`）。
- **移除地表纹理模块 UI**：`Tab` 改为 5 模式（属性→地块→物件→传送点→刷怪点），移除顶部 GM 菜单「地表纹理绘制」项与 `ID_GM_MAP_GROUND` 分发；旧 `G` 行解析/应用、`ApplyGround` 服务端能力与 legacy 数据保留兼容（不删数据、不改旧图）。
- **Santa V2 握持/动作/8 向站位**：合成顺序改为手套盖杖、握点随持械手套变换，battle 举杖待机 / attack1 高举蓄力 / attack2 低位横劈，8 向 × 6 状态统一以 idle 脚底中心为锚点（48 格水平误差 max 0.50px、极差 1.00px）；角色模板生成 Skill `character-template-generation` 已注册并驱动本次素材生成。
- **共享部署**：GM 客户端 exe `E911CC4F…`（4,587,008 B）；ODBC 版 98 图 MapServer `4A2E216D…`（1,756,672 B，4 运行图已重启）；Santa V2 3 raw battle `BE0DCB01…`/attack1 `650ED5CF…`/attack2 `7B8EE784…`；备份：旧 exe `C3DBCB8D…`（`.C3DBCB8D-v3pre.bak`）、旧 3 raw `280FA0CF…`/`8E9E6E65…`/`5F3E4B03…`（`batch-20261225\gm-client-data-pre-v3\`）、旧 MapServer `FDC35935…`（`.FDC35935-v3pre.bak`）。
- **QA**：最终 QA `D:\BuildTools\qa-batch\REPORT-map-editor-v3.md` **通过（合并版核心实机，非阻断）**；部署/回滚 `D:\DragonRajaGM\docs\MAP-EDITOR-V3-DEPLOY.md`。残余（非阻断）：传送面板右缘裁切、中文 IME；未复测：Santa 攻击动画实机、传送实走、`E`/`Delete`/`C`、`Shift` 2×、旧 `G` 合并版复测（引用前序）。共享 overlay = 基线 `7741DC51…`（601 B）、audit 97 行（+15 全 OK）；共享客户端 PID 301624 保持运行。
- 发布说明与提交范围：[MAP-EDITOR-V3 地图编辑 V2 与 Santa V2 发布说明](docs/MAP-EDITOR-V3-地图编辑V2与SantaV2-发布说明.md)；Santa V2 报告 `docs/santa-v2/SANTA-V2报告.md`；Skill `character-template-generation` 已注册。

## 2026-12-26 · 物件真实渲染、物件图标面板与 Santa 全向统一

已合入 `main`（`aaca9f3`，自 `5d298d4` fast-forward）并部署共享，最终独立 QA **通过（非阻断）**：

- **物件真实渲染修复**：F10 物件模式 `+ 新增物件` 落位后按真实 CSP 精灵渲染（非卡槽/占位）；新增视觉物件使用合法 `animationType`/`attr` 与 base 类似动画，`F` 换帧冻结并保持选中（`46eabb2`）。
- **点击物件图标面板**：F10 物件模式点选视觉物件出现 2×4 浮动图标面板（新增/替换/删除/换帧/复制/撤销/重做/恢复），悬停提示、不穿透地图、空白点击清理、避开顶栏/底栏；`E` 替换 picker、`F`/`Delete`/`Z` 与按钮操作实机通过（`9ade45b`）。
- **Santa 全 8 向 × 6 状态统一**：idle/walkA/walkB/battle/attack1/attack2 统一为同一红衣卡通 Santa；和平↔战斗画风一致无跳变，8 向转向实机确认（`2605594`/`417be42`）。
- **共享部署**：GM 客户端 exe `C3DBCB8D…`（4,557,824 B）；Santa 3 个新 combat raw battle `280FA0CF…`/attack1 `8E9E6E65…`/attack2 `5F3E4B03…`；98 图 MapServer `FDC35935…` **未变、未重启**。备份：旧 exe `9E5C35B9…`（`gm-client\dragonraja-gm.exe.9E5C35B9-objpanel.bak`）、旧 3 raw `A3E94356…`/`4A7EFC7B…`/`2E613ABA…`（`D:\DragonRajaServer\backups\batch-20261225\gm-client-data-pre-objfinal\`）。
- **QA**：`D:\BuildTools\qa-batch\REPORT-map-obj-final.md`（通过、非阻断）；部署/回滚：`D:\DragonRajaGM\docs\MAP-OBJ-FINAL-DEPLOY.md`；残余（非阻断）：`attack1/attack2` 新帧共享实机未触发（前序全矩阵覆盖）、F9/ON/OFF/免伤/aggro 本轮未重跑、部分面板/ picker 操作引用前序 QA、920/F11/长挂机未覆盖；**共享 overlay 现被外部操作/疑似 QA 误点改动（601 B/`7741DC51…`，非部署基线，含 4 条历史 O 行），收尾未擅动，待 lead 处理**。
- 发布说明与提交范围：[MAP-OBJ-FINAL 物件真实渲染与 Santa 统一发布说明](docs/MAP-OBJ-FINAL-物件渲染与Santa统一-发布说明.md)；Santa 单项报告 `docs/santa-style-all/SANTA-STYLE-ALL报告.md`。

## 2026-12-25 · F10 地图编辑 UX 增强与 Santa 正面修复

已合入 `main`（`bbb03ca`，自 `a9ade05` fast-forward）并部署共享，最终独立 QA **通过（非阻断）**：

- **F10 地图编辑 UX**：六模式隔离；`+ 新增物件` → 3209 项 picker（80×80 缩略图、5 行、键盘/滚轮/滚动条导航）→ 放置 → `Z` 撤销；地块模式 `E` 打开 8166 项整块 TILE 笔刷库（分类/搜索/预览/落笔/拖涂/右键吸取/撤销恢复按钮）；T 第 7 段旧服务端兼容。
- **纵向镜头修复**：F10 上下移镜头时地面/屋顶/前景/属性叠加/物件/NPC/光标格同步移动，退出回正。
- **Santa 正面修复**：dir0 战斗/攻击帧按 idle 身体重建并校准 drawH/锚点。
- **共享部署**：GM 客户端 `9E5C35B9…`、98 图 Map `FDC35935…`（ODBC 版，4 运行图已重启）、笔刷库 8166 项/`B0964249…`、Santa 3 raw `A3E94356…`/`4A7EFC7B…`/`2E613ABA…`；旧客户端 `633D4E45…`、旧 Map `3FC20136…`、旧 Santa 3 raw 均有备份（`D:\DragonRajaServer\backups\batch-20261225\`、`gm-client\*.uxpre.bak`）。
- **QA**：`D:\BuildTools\qa-batch\REPORT-map-ux-final.md`（通过、非阻断）；部署/回滚：`D:\DragonRajaGM\docs\MAP-UX-INTEGRATE-DEPLOY.md`；残余（非阻断）：最终版边界补绘未重跑、T 第 7 段源格稳定性、Santa 全方向沿用 task-93、Shift+Z 最终 audit、隔离 quick8 overlay 9 格 A 未清、1920/F11/IME/长时挂机未覆盖。
- 发布说明与提交范围：[F10 地图编辑 UX 增强与 Santa 正面修复发布说明](docs/F10-地图编辑UX增强与Santa正面修复-发布说明.md)。

## 2026-12-24 · GM 圣诞增强版

**GM 工具演示**：F9 面板 / 外观显示切换 / 自绘与原生对比 / GM OFF

![GM 工具演示](docs/images/gm/gm-showcase.gif)


- **GM 工具 / 登录器**：`gm-launcher.ps1` + `start-gm-client.cmd`（隔离客户端、token、审计口、服务检查、日志）；F9 面板：GM ON/OFF、可见性、Who/Where 只读审计；GM ON 自动接原生 counselor（Santa + `[龙族官方]` + 不招怪/免伤）；GM OFF 恢复原身份。
- **自绘 Santa**：Seedance 8 方向（idle / walkA / walkB / battle / attack1 / attack2）；固定脚底锚点与高度、步态循环、落地影；金色 `[GM]` 与原生 `[龙族官方]` 并存；F9 `外观显示` 即时切换自绘 / 原生（仅外观）。
- **战斗**：`BATTLE_NONE` 持杖战斗待机；`ATTACK_*` / `THROW` / `MAGIC_*` 举杖 → 挥杖；真实 `THROW18` 修正为 `cf0` 蓄力、`cf≥1` 击打（原“主要都在举杖”）。
- **16:9**：1280×720 逻辑画布；HUD / 弹窗 / 商店 / 大地图 / 队伍背包 / 快捷栏运行期锚定；`F11` 或 `-Fullscreen` 无边框 720p 拉伸全屏 + 鼠标重映射；宽屏 AOI 与 actor 可见性修复。
- **稳定性**：IME 切换卡死、切窗返回冻结 / 无鼠标 / 白光标、GM ON 关窗写库、启动慢（2137ms vs 25984ms）。
- 更多：[GM 工具与登录器](tools/gm-client/README.md) · [完整图文说明](docs/GM-圣诞增强版-功能图文说明.md) · [CHANGELOG](CHANGELOG.md)。

### M4a · 游戏内地图编辑（F10，GM 开发客户端）

在 GM 模式 ON 时按 `F10` 进入当前地图的 GM overlay 编辑（仅 `GM_DEV_BUILD` 客户端，需启用 `[GmDev]` 的 MapServer）。**改动只写服务端 overlay、undo 快照和审计，不修改原 `.map`/`.toi2` 与共享客户端资源；普通客户端看不到，需后续发布。**

- **属性叠加/笔刷**：禁行、禁攻（GM 新增）、禁魔（GM 新增）、原禁战/有害魔法、决斗区 5 层斜线/网格叠加；`1–5` 选层、`[` `]` 调笔刷（1/3/5/7），左键拖涂、右键拖擦；只读角标显示 `inside / river / light / event / skill / magic / room`。
- **地块 stamp**：`Tab` 切到地块，右键吸取当前图已有源格，左键拖动复制 `back/front/roof` 等可视字段；不改属性、不新增 `.sou2` 资源，不写 `.map`。
- **视觉 MapObject**：仅 `objectoritem=0` 的视觉物件；左键选中、右键移动、`C` 复制、`Delete` 删除；只写 overlay `O` 行，不改 `.toi2`、服务端碰撞/门/箱，也不影响其他客户端。
- **GM 传送点**：`N` 在光标新增 1×1 触发格、右键移动、`T` 切目标预设（MA-IN / RENES_C / BARANTAN）、`G` 设当前图/角色格、`Delete` 删除；踩入触发格后由 MapServer 主循环 `Tick → MapMove` 传送。跨图需目标 MapServer 已启动（隔离环境仅 SCHOLIUM2，跨图实测见后续 QA）。
- **还原/持久化/门控**：`Z` 还原上一次、`Shift+Z` 恢复原始、`R` 重新同步；overlay 位于 `<资源根>\gm-map-overlay\<map>.gm-map.txt`，改动前快照 `<AuditDir>\gm-map-backups\<map>\undo-*.txt`，逐次写 `gm-server-audit-<map>.jsonl`；新通道 `CMD_GM_DEV_MAP=14995` / `14996`，复用 `gm-token.txt` 的 HMAC-SHA256，并要求会话 GM ON。
- **服务端强制点**：禁攻在 `CanBattleArea`，禁魔在 `FilterStart`/`FilterMagic`（仅施法者当前格），禁行沿用 `attr_dont` 的客户端寻路 + 服务端 `FreeTile` 路径；`attr_no_battle`、`canmatch` 仅覆盖原 TILE 位（`canmatch` 未发现服务端新消费点）。
- **边界**：F10 前需 GM ON；F10 装备热键已加 `SmallMenu` 守卫；F9/Esc 兼容；**顶部 GM 菜单**也有「打开/关闭地图编辑（F10）」「还原上次地图修改（Z）」「恢复原始地图（Shift+Z）」「切换自绘/原生外观」；F10 走 `WM_SYSKEYDOWN` 修复真实键盘；仅视觉物件，服务端门/箱等留待 M4a-2；未与 RajaGM / AppearanceTool / 离线地图编辑器整合；核心实机已验（F9 自动 GM ON / 光标跟手 / F10 真实键盘进入、属性·地块·传送点新增 / Z·Shift+Z / 审计 / 自绘与原版外观切换）；MapObject、踩点触发、禁攻禁魔战斗拒绝、重进持久化待补测。
- 更多：[M4a 游戏内地图编辑说明](docs/GM-M4a-游戏内地图编辑-说明.md) · [CHANGELOG](CHANGELOG.md)。


### 2026-12-25 新需求批次（悬停等级 / 倍率 100 倍 / 缩略图 / Help / NPC 原型 / 佣兵首切）

按 `D:\DragonRajaGM\docs\主控执行交接-开发需求总包-2026-12-25.md` 的 6 项需求；主控排期/拍板/证据见 `D:\DragonRajaGM\docs\BATCH-2026-12-25-主控排期与决策.md` 与本批交付报告。

- **悬停非玩家实际等级**：沿用现有 `CMD_NPC_ADD`，`t_server_npc_add` 16→20B 尾部追加 `WORD nLevel`（实际等级 1..1000，0=未知）+ reserved；旧客户端忽略、新客户端 `header.size>=20` 才读；旧服→`Lv.?`。客户端仅非人型怪物种名行 `Lv.7 野鼠`、human NPC `Lv.X name`，归属/副名（`Obsam` 等）与红血条原样；玩家不显示；`NpcLevelSyncTest` + 隔离实机（鼠/牛同模板不同实际等级/旧服/旧客户端）验证；证据 `D:\BuildTools\qa-batch\REPORT-task80.md`。
- **倍率三项上限 100 倍**：`CombatExperiencePercent`/`NpcDropDrawPercent`/`GoldDropPercent` 10–10000；工作四项维持 10–1000；按 key 校验、非法阻断报项名；经验饱和拆分/满级溢出丢弃；掉落安全阀 `DropDrawsSafetyCap` 默认 10000、0 关；金币/工作产出 helper 拆清；`OperationsRatesTest/WiringTest/FeaturePortSafety/OperationsRatesStartupTest` 全 PASS；真实 98 INI 未自动改；RajaGM 倍率页按项上限/拒绝不写/确认审计/196 项自测通过。
- **RajaGM 物品/装备缩略图 P0**：槽位表/编辑区/物品选择器 32×32 图标；`itemdata\%07d.csp` + 11 表 `Image_Number`（禁止 item_no*100）；缺图 31/1487 有图 中性占位；缓存/异步/只读 DB/资源；`--selftest-icons` 57 项 PASS。
- **Help 编辑器**：仅 `small_tips.txt`（81 页/33 索引/≤12 行/前 33 行关键词/GBK/CRLF/颜色标签/页序权威）；工作副本默认不写共享；备份/diff/原子替换/回滚/审计；`--selftest-help` 174 项 PASS；共享 small_tips 未改。
- **NPC 任务编辑器 L0 只读原型**：`D:\DragonRajaGM\map-npc-proto`（`start_proto.cmd`/`index.html` 无依赖）；NORTHERN_W 底图+NPC 标记（261 点、22 脚本、13 任务）+ 全量 94 图 catalog（16,281 点）；只读，无写 `.skb/.zs/DB`；数据设计 `docs\DATA_DESIGN.md`。
- **佣兵系统第一切片（隔离分支 feature/batch-mercenary，未合 main）**：四职业数据模型、持久化、`/merc`+`GM MERC`、跟随/怪物可选佣兵/反击/归属主人、独立经验 25%（不受 100 倍）、升级/技能记录、阵亡→医院复活保留、每角色 1；显式 SQL+回滚（AutoMigrate 默认 0）；隔离实机核心纵切**已通过**（task-81：hire/跟随/AGGRO受击/归属/EXP→Lv20+Taunt/KILL/REVIVE/DISMISS/重登持久化；报告 `D:\BuildTools\qa-batch\REPORT-task81-merc.md`；环境已还原）；UI/职业技能/盗取等为 M1/M2 未完成；分支未合 main（**已随 2026-12-26 佣兵 M1 `8f44211` 合入 main，见顶部发布段**）。
- 共享部署（2026-12-25 02:53）：合并版 MapServer `3FC20136…`（hover+rates；带 ODBC DSN patch）替换 98 张图并重启 4 张运行图；`gm-client\dragonraja-gm.exe` = `A5B1E156…`（hover 客户端）；备份 `D:\DragonRajaServer\backups\batch-20261225\`、`gm-client\dragonraja-gm.exe.0EDDB9C2-pre-batch.bak`；RajaGM app 最终 DLL `F1325D4C…`（rates+icons+Help）。未验/残余见交付报告。

### M4b · 地图编辑增强（地表纹理 / 物件替换 / 刷怪点）

在 M4a 的 F10 地图编辑上增量：**方向键（Shift 加速）移动镜头、退出回正**；`Tab` 循环 `属性 → 地块 → 物件 → 传送点 → 地表纹理 → 刷怪点`；顶部 GM 菜单新增 `物件替换/复制（F10）`、`地表纹理绘制（F10）`、`刷怪点编辑（F10）` 入口。

- **地表纹理绘制**：`E` 或 `选择纹理 E` 打开 **435 个本图已用 back 纹理**选择器（64×64 缩略图、`地表 #N / Ground #N`、源包/使用次数、英文/数字/ID 搜索）；选中后左键拖涂（`[` `]` 调 1/3/5/7 笔刷），右键吸取；只改 `TILE.back`（保留 front/roof/属性），写 overlay `G` 行 + 审计 `MAP_GROUND_PAINT`；`Z`/`Shift+Z` 走现有地图 undo。
- **物件选择/替换**：`E` 打开选择器（默认**本图已用 142 类**，Tab 切**全部 3209 个 CSP 物件**；64×64 缩略图、**中文/English 工作别名**、`#id · 帧数 · 尺寸`、英文/数字/ID 搜索）；行/Enter 应用 → `O R <idx> <newId>`；`F` 切换多帧物件（`O F`），保留 `C` 复制、`Delete` 删除、右键移动。**原版物件无方向帧、`dir` 不参与渲染，因此本轮没有做“假旋转”**；真 90°/任意角度旋转需 GM-only 旋转渲染层（M4c）。
- **刷怪点编辑**：`Tab → 刷怪点` 或顶部菜单进入；显示全部 326 个 SKB 生成点（266 可编辑：牛30×100/羊53×94/鼠2×39/鸡28×33；60 只读守卫/假人/功能 NPC）；右侧面板清单标记 `默认/已定制/新增/已禁用`，选点后 `E` 选怪（293 个可刷模板，`Lv.min-max` + 中文/English + `#模板`）、`+/-` 改**数量 1..20 / 范围 0..10 格 / 刷新 5..3600 秒（0=经典）**、`A` 光标新增、`X` 启停、`Delete` 还原/删除、`Z`/`Shift+Z`、`R`、`G` 全局设置；**全局默认**（overlay 总开关、默认数量/范围/刷新、上限）在 `gm-spawn-overlay\_spawn-global.gm-spawn.txt`，**按图定制**在 `gm-spawn-overlay\<mapkey>.gm-spawn.txt`（独立 undo/备份 + 审计 `MAP_SPAWN_EDIT`/`MAP_SPAWN_GLOBAL`）；修改即清该点活体并按新参数补位；原 `.skb`/DB/hunt/event 不改。
- **数据/名称**：物件/纹理无官方中英文名（旧编辑器也只显示 `#id`）；本机给 142 个已用物件起了**工作别名**，其余 `物件 #id / Object #id`；怪物来自 DB `npc_generation_sp`（397 行，原仅韩文+英文），本机补了**工作中文名**（293 怪物 + 104 NPC）；这些都在 `gm-client\data\gm-*.tsv` 可改。贴图/物件缩略图由 CSP/.sou 离线解码为 64×64 BMP，放 `gm-client\data\gm-thumbs`；**只复制 exe 不够，需随部署带上 `gm-*.tsv` 与 `gm-thumbs`**。
- **输入法/按钮**：中文 IME 激活时字母快捷键可能被聊天框吞掉；请切英文输入（Shift/Ctrl+Space）或使用新增的鼠标按钮（选择纹理/替换/换帧/删除/撤销/恢复/同步/全局设置/换怪/新增/启停/还原）。`F10`、`Tab`、方向键、数字不受影响。
- **限制**：物件真旋转、跨地图“已定制刷怪地图总清单”、中文 IME 直接搜索、官方中文名、普通客户端发布仍未做；详情/验证见 [M4b 地图编辑增强说明](docs/GM-M4b-地图编辑增强-说明.md)。


**开发中 / 尚在验证（尚未计入已完成）**

- **地图编辑（M4a/M4b）后续**：M4a 基础（5 层属性/笔刷、地块 stamp、视觉 MapObject、GM 传送点、Z/Shift+Z、overlay/备份/审计）与 M4b（方向键移镜头、地表纹理调色板、物件缩略图选择/替换/换帧、刷怪点编辑+全局默认/按图定制）已实现；**剩余**：真 90° 物件旋转（原版 CSP 无方向帧，需 GM-only 旋转渲染层）、跨地图已定制刷怪清单、中文 IME 搜索、普通客户端 `map`/`object` 发布、M4a-2 服务端门/箱物件、跨图传送/禁攻禁魔实战、重启持久化与更多实机回归、与 RajaGM / AppearanceTool / 离线地图编辑器整合。
- **1920×1080 实机适配与 GM 面板全屏实机**：16:9 逻辑画布（1280×720）、HUD/弹窗/商店/大地图/队伍背包/快捷栏锚定、F11 无边框 720p 拉伸与鼠标映射已完成；实机仅验 1280×720，1920×1080 未单独验收。
- **GM_DEV observer 的自绘外观**：普通 Release observer 目前只显示原生 Santa / `[龙族官方]`（无 `[GM]`）；GM_DEV observer 尚未单独跑。
- **战斗动作其余方向 / 技能枚举**：真实 `THROW18` 已覆盖 down / leftdown / left / rightup / right；`3 leftup / 4 up / 7 rightdown` 及其他 `ATTACK_*` / `MAGIC_*` 共用相位逻辑，未逐项实机；当前真实攻击为投掷类武器（`THROW=18`），其他武器类型未逐一验证。
- **中文输入法候选窗 / 真实断线**：IME 中↔英 / Shift / 登录键盘已验；中文候选窗、真实断线未单独测。
- **切窗返回长时 / 世界内闭环**：3s / 30s、≥10 次快速激活与 trace（upload/flip 0 fail）通过；世界内、2min 长循环 QA 自动化未闭合（非产品失败，回程被其他窗口抢前台）。

**其他工具 / 编辑器现状**

- **GM 客户端已实现**：登录器（隔离启动、token、`gm-dev.txt`、AdminControl 端口发现、服务检查、日志、`-Fullscreen/-NoGmMode/-GmModeDefault/-DryRun`）；F9 面板：GM ON/OFF、可见性、外观显示、Who/Where；顶栏 GM：连接与状态、通道自检、审计/客户端目录、启动器日志、关于。**未迁移 / 占位**：还原全部预览（M2）、移动速度（M2.4）；旧调试工具（强制移动/下线/幽灵/复活/公告/角色信息/战术/技能经验/生成物品/旧地图属性/SKB）、刷怪（M2）、NPC（M3）、角色/物品（M5）、公告（M6）；地图属性/MapObject/传送点已由 M4a F10 游戏内地图编辑提供（见上，顶栏菜单仍未接入）。
- **RajaGM 管理台**（本地独立工具，v0.3.0）：概览、账号管理、角色管理（lev/exp/money）、背包与装备、邮件、公告/踢人、7 项地图倍率 × 98 图、连接设置；仅本机测试服，未入库。
- **AppearanceTool**：独立 .NET 7 外观/资源工具；P0/P1 A 档 + B0 完成（外观映射工作副本、`.csp`↔PNG、`.spr` 帧替换、回滚/审计）；真实客户端/MySQL 发布未授权，C 档动画时间轴未做。
- **地图编辑器**：外部 SDL2 + ImGui 旧工程 `DragonRajaMapEditor`（`.map`/`.toi2` 打开/保存、`.bak`、物件拖拽、撤销/重做），**仅有源码、未编译、未接入 gm-client**。M4a 游戏内地图编辑已实现（F10；overlay + undo 备份 + 审计，仅 GM 开发客户端、不改原 `.map`/`.toi2`）；**剩余**：普通客户端 `map`/`object` 发布、M4a-2 服务端门/箱物件、跨图实测、与 RajaGM / AppearanceTool / 旧编辑器整合。M4b（完整地形/贴图/高度/碰撞）未评估完成。详见 [M4a 说明](docs/GM-M4a-游戏内地图编辑-说明.md)。

## 配套客户端下载

[下载配套客户端（123云盘）](https://1855115188.share.123pan.cn/123pan/UmzWvd-ejB13?pwd=kohh)

提取码：`kohh`。完整解压到英文路径后，双击`dragonraja.exe`启动游戏；连接其他服务器前，按[客户端配置](#客户端配置与进入游戏)修改`dragon.ini`中的IP和登录端口。

## 客户端累积补丁

[下载客户端补丁 2026.10.19-p7-preview1（Win32，约2MB）](https://github.com/FungCoder/dragonraja/releases/download/client-2026.10.19-p7-preview1/DragonRajaClientPatch-2026.10.19-p7-preview1-win32.zip) · [发行说明与校验文件](https://github.com/FungCoder/dragonraja/releases/tag/client-2026.10.19-p7-preview1)。

先完整解压上方配套客户端，关闭游戏并将原`dragonraja.exe`另存备用，再把补丁中的`dragonraja.exe`覆盖到完整客户端根目录。保留自己的`dragon.ini`、`autoplay.ini`、DLL及游戏资源。补丁为累积更新，无需逐个安装历史版本；程序哈希和版本要求见包内`client-patch-manifest.json`。

**本预览补丁使用战斗协议7，配套服务端需包含源码提交`ce0d4d985bbf7e4b617e3534b85768657bfae895`及其后续兼容修复，并使用协议7；下方v1.0.2服务端运行包不能直接配用。** 相关源码通过8种构建和23项离线回归，补丁程序单独构建并核对打包内容；尚未完成本补丁的游戏内验收。云盘完整包尚未重新下载核验，依赖指纹以现有本地配套客户端为依据。

## 服务端与数据库下载

[查看 v1.0.2 预发布](https://github.com/FungCoder/dragonraja/releases/tag/v1.0.2)。

| 下载 | 内容 |
|---|---|
| [Windows x64 服务端运行包](https://github.com/FungCoder/dragonraja/releases/download/v1.0.2/DragonRajaServer-v1.0.2-win64.zip) | 游戏服务程序、98份地图实例配置、地图资源、数据库安装文件和使用说明 |
| [MySQL 数据库安装包](https://github.com/FungCoder/dragonraja/releases/download/v1.0.2/DragonRaja-MySQL-v1.0.2.zip) | 三个数据库安装文件及说明 |
| [SHA256 校验文件](https://github.com/FungCoder/dragonraja/releases/download/v1.0.2/SHA256SUMS.txt) | 两个ZIP附件的校验值 |

使用运行包时无需先编译服务端，完整解压后按包内README配置数据库、网络和安装路径，再启动服务。该版本为预发布，目标环境的完整登录、全地图及公网玩法仍需验证。

## v1.0.2 更新与升级

- 修复国战初始化、复活坐标读取、新国战入场和延迟上线后的启动重试。
- 恢复常规边境战七地图配置，修复时间窗口调度、重连状态同步、并列胜国奖励及重复结算。
- 补充七地图配置与同机7100/7101登录端口示例；时间表及数据库安装基线保持兼容。

- 修复商店购买、回收、维修及NPC模板加载的越界问题，拒绝异常报文长度。
- 角色状态采用一次参数化更新，背包、银行、技能等保存统一检查执行结果与匹配行数；每个保存单元采用事务。
- 保存失败及提交结果异常明确报错，保持原网络协议和数据表示兼容。

已有服务器升级时先让玩家正常退出并确认保存，停止相关服务后更新RajaDB及所有使用中的地图实例程序。保留现有INI和账号/角色数据库，不需要重新导入数据库安装SQL；核对启动入口使用的程序版本后，先测试登录、商店、保存和退出重登，再开放玩家连接。

旧版下载见[历史发行](https://github.com/FungCoder/dragonraja/releases)。

## 目录

| 目录 | 内容 |
|---|---|
| `database` | 当前三个MySQL库的导出SQL、逐表行数及SHA256清单 |
| `服务端/DBDemon` | 游戏数据库服务RajaDB |
| `服务端/AgentServer` | 登录和连接服务 |
| `服务端/Mapserver` | 经典地图服务及玩法代码 |
| `服务端/4DyuchiNETAsio` | 网络组件、当前MockProxy代理及网络实验组件 |
| `服务端/4DyuchiNETStub` | 网络兼容组件 |
| `服务端/Client` | 当前客户端源码，主要工程为`Debug/dragon.vcxproj` |
| `服务端/Library` | 共享源码与头文件 |
| `服务端/tests` | 游戏协议、资源读取和玩法相关C++测试 |
| `服务端/config/examples` | 服务端配置示例及客户端网络配置片段 |
| `source-manifest.json` | 公开文件大小和SHA256清单 |

## 首次准备

```powershell
git clone https://github.com/FungCoder/dragonraja.git D:\DragonRajaSource
Set-Location D:\DragonRajaSource
```

编译命令在源码根目录执行；部署命令在独立运行目录执行。建议源码位于`D:\DragonRajaSource`，运行环境位于`D:\DragonRajaServer`，使用英文路径。

| 材料 | 提供情况 |
|---|---|
| 客户端/服务端源码、工程和共享代码 | 提供 |
| 当前MySQL结构、存储过程和脱敏基础游戏数据 | 提供，见`database` |
| 玩家、角色、邮件、交易和历史日志记录 | 不提供，相关表保留结构 |
| 服务INI模板 | 提供AgentServer、RajaDB及单张MapServer示例，需填写本地参数 |
| 地图、物件、门碰撞、SKB、脚本及完整客户端资源 | 需合法另行准备 |
| EXE/DLL、第三方LIB及SDK | 需自行编译或合法另行准备 |

导入数据库后仍需补齐依赖、完整配置和游戏资源，才能启动服务并进入游戏。

## 从安装到进入游戏

建议先完成同一台电脑上的测试，再配置其他电脑连接。按下面顺序执行，每一步通过后再继续：

1. 准备Windows x64、VS2022构建环境、MySQL 8、x64 ODBC ANSI驱动和合法完整客户端资源。
2. 克隆源码，按[数据库安装说明](database/README.md)校验并导入三个SQL，确认表及存储过程齐全。
3. 准备MySQL连接账号及相应库权限；按数据库说明创建独立的游戏测试账号。MySQL账号用于服务连接，游戏账号用于客户端登录。
4. 编译网络DLL、MockProxy、RajaDB、AgentServer和MapServer；客户端使用匹配版本的程序或按Win32工程编译。
5. 按运行目录表安装程序、资源和配置模板，填写数据库连接字段，配置初始地图并注册网络组件。
6. 启动代理、数据库服务、登录服务及选定地图，完成完整地图目录协商，确认没有启动错误。
7. 在完整客户端目录修改`dragon.ini`的IP和端口，先检查登录端口连通，再从客户端资源目录启动程序。
8. 选择服务器，输入游戏账号，创建角色，选择已经启动的出生地图并进入游戏。
9. 验证移动、NPC、打怪及保存，正常退出后再次登录，确认角色和物品保持一致，再测试跨图。
10. 同机测试通过后，再设置局域网IP或公网/NAT地址，重新检查客户端能访问的地址和服务路由。

只有源码和SQL还不能进入游戏。必须取得匹配客户端、地图及其他资源；本文提供完整操作顺序和可核对的配置入口，不代表已经完成全新机器或公网环境验收。

## 数据库使用说明

使用`database`中的三个文件安装数据库。详细导入步骤、账号准备、校验及预期结果见[数据库安装说明](database/README.md)。

| 内部连接别名 | MySQL库 | 用途 |
|---|---|---|
| DragonDB | `dragonraja` | 角色、物品、技能、NPC、地图及游戏业务数据 |
| TotalDB | `dragonraja_total` | 账号登录、在线路由及跨服务数据 |
| ChrLogDB | `dragonraja_log` | 游戏日志相关数据 |

安装基线保留282张表、103个存储过程，125张基础数据表共38,930行。账号、角色及运维/日志表为空；地图地址泛化为回环地址，历史在线和占用状态已清除。自行创建本地测试账号，并配置实际部署地址。

历史验证环境为MySQL 8.0.12及x64 MySQL ODBC 9.7 ANSI Driver。导出SQL包含MySQL 8排序规则，其他版本、MariaDB及跨操作系统导入未完整验证。

连接映射见`服务端/DBDemon/MySql.cpp`。登录路径见`服务端/DBDemon/Pay.cpp`，调用`dragonraja_total.up_get_user_info2(?)`，按`id_index、passwd、d_kyulje、d_eday、timeremain`顺序读取结果。修改返回列序会破坏登录契约。

## 源码编译说明

### 开发环境

安装Visual Studio 2022或Build Tools 2022的“使用C++的桌面开发”、MSVC v143和Windows SDK。在VS开发者PowerShell或命令提示符中运行`msbuild`。

网络组件需要Boost头文件，历史使用1.83.0；`BOOST_ROOT`指向直接包含`boost`子目录的解压根目录。主要服务端工程使用Release/x64，客户端使用Release/Win32。

| 组件 | 工程 |
|---|---|
| 网络COM组件 | `服务端/4DyuchiNETAsio/4DyuchiNETAsio.vcxproj` |
| 当前代理 | `服务端/4DyuchiNETAsio/MockProxy/MockProxy.vcxproj` |
| 数据库服务 | `服务端/DBDemon/RajaDB.vcxproj` |
| 登录服务 | `服务端/AgentServer/AgentServer.vcxproj` |
| 经典地图服务 | `服务端/Mapserver/MapServer.vcxproj` |
| 客户端 | `服务端/Client/Debug/dragon.vcxproj` |

### 编译服务端

在源码根目录执行，构建失败时先解决实际错误：

```powershell
$env:BOOST_ROOT = 'D:\Dependencies\boost_1_83_0'
$serverOutput = 'D:\DragonRajaBuild\server\'
$projects = @(
    '服务端\4DyuchiNETAsio\4DyuchiNETAsio.vcxproj',
    '服务端\4DyuchiNETAsio\MockProxy\MockProxy.vcxproj',
    '服务端\DBDemon\RajaDB.vcxproj',
    '服务端\AgentServer\AgentServer.vcxproj',
    '服务端\Mapserver\MapServer.vcxproj'
)
foreach ($project in $projects) {
    msbuild $project /m:1 /p:Configuration=Release /p:Platform=x64 "/p:OutDir=$serverOutput"
    if ($LASTEXITCODE -ne 0) { throw "构建失败：$project" }
}
```

单独指定输出目录，避免不同solution默认输出路径混淆。运行组件是经典MapServer和MockProxy；`MapServerAsio`、`MockMapClient`为网络实验/测试组件，不替代完整地图玩法服务。旧`ProxyServer`保留参考代码，有已知SDK声明冲突。

网络DLL、MockProxy、RajaDB、AgentServer和MapServer五个组件已完成当前源码的Release/x64构建；尚未完成全新机器的完整运行验收。

### 编译客户端

```powershell
msbuild '服务端\Client\Debug\dragon.vcxproj' /m:1 /p:Configuration=Release /p:Platform=Win32 /p:OutDir=D:\DragonRajaBuild\client\
if ($LASTEXITCODE -ne 0) { throw '客户端构建失败' }
```

客户端仍依赖HSEL、Shared、旧JPEG/加密库和DirectX/媒体接口材料，如`ijl11.lib`、`DesDll.lib`等。需取得合法、匹配Win32的依赖，并在工程中设置include/lib路径。`dragonraja.exe`需要匹配的完整客户端资源才能运行。

## 服务端使用说明

### 运行环境与目录

准备Windows x64、Microsoft Visual C++ 2015–2022 x64运行库、MySQL 8及x64 MySQL ODBC ANSI驱动。运行目录示例：

```text
DragonRajaServer/
  exe/AgentServer.exe, MockProxy.exe, 4DyuchiNETAsio.dll, agentserver.ini
  DBDemon/exe/RajaDB.exe, 4DyuchiNETAsio.dll, DBDemon.ini
  runtime/maps/<地图实例>/MapServer.exe, MapServer.ini, 所需DLL及实例依赖
  resources/map/, data/, script/ 等资源
  logs/
```

各服务从自己的工作目录读取INI和依赖。地图放在独立实例目录，配置保持正确地图名称和唯一端口。

### 配置数据库与网络

在源码根目录，将服务配置示例复制到运行目录。先创建对应目录，再执行：

```powershell
$runtimeDirectories = @('D:\DragonRajaServer\exe', 'D:\DragonRajaServer\DBDemon\exe',
    'D:\DragonRajaServer\runtime\maps\ma_in', 'D:\DragonRajaServer\logs')
New-Item -ItemType Directory -Path $runtimeDirectories -Force | Out-Null
Copy-Item '服务端\config\examples\agentserver.ini.example' 'D:\DragonRajaServer\exe\agentserver.ini'
Copy-Item '服务端\config\examples\DBDemon.ini.example' 'D:\DragonRajaServer\DBDemon\exe\DBDemon.ini'
Copy-Item '服务端\config\examples\MapServer.ini.example' 'D:\DragonRajaServer\runtime\maps\ma_in\MapServer.ini'
```

这些是同机配置起点，不是填好账号即可保证运行的安装器。示例中的凭据为空、路径使用`D:\DragonRajaServer`；按实际安装路径修改。`dragon_id/pw`、`total_id/pw`、`chrlog_id/pw`分别配置三个数据库连接；`mysql_conn/server、port、driver`设置MySQL主机、端口及实际驱动名称。也可参考[数据库连接字段](服务端/config/examples/db-account.ini.example)。

用同一游戏数据库账号连接三个库时，在六个账号/口令字段中分别填写对应值；分库使用不同账号时按库填写。驱动名称应与本机安装名称完全一致。数据库默认端口3306，地图和核心服务使用各自端口。

配置中的主要字段如下，以对应源码读取逻辑为准：

| 配置 | 作用 |
|---|---|
| `server_set_info/own_server_set_number` | 同组服务身份，源码要求非零 |
| `server_info/own_server_ip_for_server`和对应端口 | 内部服务连接 |
| `server_info/own_server_ip_for_user`和对应端口 | 用户侧监听 |
| `server_info/primary_proxy_server_ip`和对应端口 | 主代理地址 |
| `server_info/secondary_proxy_server_ip`和对应端口 | 次代理配置 |
| `nation_set/nation_name`、`BETA_SERVER` | 地区与免费/收费模式 |
| 地图资源路径、地图名称及`option/LogPath` | 资源加载和日志 |
| `external_server_info` | 外部服务目录，按完整模板和拓扑配置 |

协议按端口范围区分组件：代理3000～3999、数据库服务4000～4999、地图5000～6999、登录服务7000～7999。同机示例使用代理3000、RajaDB 4100、AgentServer内部7101、用户登录7100；地图各用独立端口。MySQL 3306与RajaDB 4100是不同端口。若Windows将所选端口列为保留端口，应选可用端口并同步客户端及服务配置。

`map_info.port`、`mapname/mapnameinfo`地址和端口、`mapserverinfo`地址及路径应与地图INI一致。公开基线中的回环地址和`.`路径是同机配置起点；换机或跨机部署需按实际环境设置。客户端目标地址、内部服务IP和用户监听地址分别配置。

在64位PowerShell中注册网络DLL：

```powershell
& "$env:SystemRoot\System32\regsvr32.exe" /s 'D:\DragonRajaServer\exe\4DyuchiNETAsio.dll'
if ($LASTEXITCODE -ne 0) { throw '网络组件注册失败' }
```

组件使用当前Windows用户的COM配置，服务应由同一用户运行；更换服务账号需另行注册核验。

### 地图资源与启动

每张地图需可靠数据库目录、唯一名称和端口、地形、标准TOI2物件和门碰撞、SKB及相应脚本。不能只复制EXE或用别的地图地形补缺。配置模板需按实际地图调整，完整游戏资源另行准备。

MapServer示例对应`MA-IN`、端口5000。其他实例可复制此模板，修改`network/mapname`、`own_server_port_for_server`及`own_server_port_for_user`，端口必须与`dragonraja.map_info`一致。在mysql客户端查询实际目录：

```sql
SELECT number,TRIM(mapfile) AS mapfile,port,nation,forrookie
FROM dragonraja.map_info
WHERE UPPER(TRIM(mapfile)) IN ('MA-IN','K_SUNG2','SCHOLIUM2');
```

首次测试通常需要准备`MA-IN`（5000）、`K_SUNG2`（5010）以及选择新手出生地时的`SCHOLIUM2`（5830）；实际以数据库和角色选择为准。创建对应实例目录，分别安装MapServer.exe和网络DLL，再复制并调整INI，不能让多个实例使用同一个端口。

服务端资源根目录为INI中配置的`resources`，需包含`map/data/script`等所需目录；MAP/TOI2/SKB和脚本必须与地图名匹配。客户端物件可能放在分组目录，不能把整个`object`目录当成标准`map/*.toi2`资源。资源不匹配时先修正对应地图文件，不要仅以进程未退出判断可用。

RajaDB代码会尝试读取资源目录中的`data/IdPassword.bin`，成功时会覆盖INI中的数据库凭据；新环境资源不要携带其他环境的该文件。MapServer示例的`mysql_conn/use_legacy_id_password=0`使用本地INI凭据。

在运行根目录先验证代理参数；示例首张地图端口5000须按实际配置替换：

```powershell
Set-Location D:\DragonRajaServer
.\exe\MockProxy.exe 3000 127.0.0.1 7101 4100 5000 --validate-config
if ($LASTEXITCODE -ne 0) { throw '代理参数检查失败' }
```

参数顺序：代理端口、内部IP、AgentServer内部端口、RajaDB端口、首张地图端口。分别在对应工作目录启动：

| 顺序 | 工作目录 | 命令 |
|---|---|---|
| 1 | `D:\DragonRajaServer\exe` | `MockProxy.exe 3000 127.0.0.1 7101 4100 5000` |
| 2 | `D:\DragonRajaServer\DBDemon\exe` | `RajaDB.exe` |
| 3 | `D:\DragonRajaServer\exe` | `AgentServer.exe` |
| 4 | 每个`runtime/maps/<地图实例>`目录 | `MapServer.exe` |

检查进程、监听端口和对应日志。经典服务在握手时取得地图目录：所有目标地图注册后，保持代理及地图注册存在，重新启动RajaDB和AgentServer，再逐张重启地图，使其协商完整目录。全过程先确认无人在线，完成目录和连接检查后再接入客户端；增加地图也需重新协商完整目录。

先开少量地图，确认内存和日志正常后再增加。103条地图目录记录不代表资源齐全或均可开服；此前准备过98张有地形目录地图，只完成部分地图互联验证。

### 停服与验收

先让玩家正常退出并确认角色保存，再关闭地图、登录服务、数据库服务和代理。关闭MySQL不能代替停止游戏服务，有玩家在线时不能直接强制结束进程。

首次验收包括组件监听与互联、登录、创角、进图、保存及再次登录、跨图、NPC交互、经验和掉落、商店、邮件/仓库及停服重启。端口监听或数据库导入成功不能替代游戏内验收。

公网/NAT部署尚未完整验证。需实际核验客户端地址、内外IP、登录和地图端口映射，不保证只开放登录端口即可游玩。

### 国战与边境战配置

战事管理地图为EVENT2（5250）。经典国战使用NATION1～3（5991～5993），新国战使用NATION4（5980）；对应地图和管理地图需要在线互联。时刻从MySQL的`WarStartUpTBL`读取：Type=0为经典国战、Type=1为新国战、Type=2为常规边境战。

常规边境战需将[七地图配置示例](服务端/config/examples/MapServerConfig.ini.example)中的`LocalWarfield`和`LocalWarMovePoint`两节合并到运行资源目录的`data/MapServerConfig.ini`，保留其他设置。示例适用于BIG_G、HU_VM、RENES_OUT、BIG_TREE、SOURCE、COLOR、SEDLESS及匹配的结界石资源，不能用于不同地图版本的任意坐标。

更新地图服后，应检查管理地图和各战场初始化、互联，再用不同国家的测试角色验证报名、传送、攻击、结界石胜负、奖励及回城。独立的EventLocalWar活动另行配置，不随常规边境战自动启用。

## 客户端配置与进入游戏

### 1. 准备完整客户端

将合法取得、与服务端匹配的完整客户端放在英文目录，例如`D:\DragonRajaClient`。目录内应有`dragonraja.exe`、原有`dragon.ini`、所需32位DLL、语言数据以及`data/map/object`等原有资源。若自己编译客户端，把生成的EXE复制到这份完整客户端中，不能只复制EXE到空目录。

客户端使用相对路径读取部分资源。双击EXE前先确认文件位于完整资源目录；通过快捷方式启动时，“起始位置”设为该目录。

### 2. 修改客户端IP和端口

关闭客户端，用文本编辑器打开与`dragonraja.exe`同目录的`dragon.ini`，找到已有`[network]`节，在其中修改以下字段。不要另建同名节，也不要覆盖其余设置或改变原文件编码。

下面是**同机测试网络片段**，可参考[客户端网络示例](服务端/config/examples/dragon-network.ini.example)。合并到原INI中，保留原有`ver`和其他设置：

```ini
[network]
host1=127.0.0.1
host2=127.0.0.1
server_count=1
name1=Local
name1_host1=127.0.0.1
name1_host2=127.0.0.1
ServerSet=0
proxy_port=3000
agent_port=7100
direct_agent=1
```

| 字段 | 设置方法 |
|---|---|
| `host1`、`host2` | 均填写客户端能访问的服务器IPv4；同机使用127.0.0.1 |
| `name1_host1`、`name1_host2` | 第一项服务器的地址，与上面的IP一致 |
| `name1` | 服务器列表显示名称，示例使用ASCII名称Local |
| `server_count` | 示例只有一项服务器，设为1 |
| `ServerSet` | 默认选择的列表索引；第一项为0 |
| `agent_port` | AgentServer用户侧登录端口，示例7100；内部端口为7101 |
| `proxy_port` | 代理查询端口，示例3000；不是MySQL端口3306 |
| `direct_agent` | 当前客户端设为1直接连接登录服务；设为0则先从代理获取登录地址 |
| `ver` | 保留与程序/服务端匹配的原值，必须能读取为非零，不能删除或自行猜测 |

当前连接代码使用`inet_addr`，填写点分IPv4，不要填`https://`、域名或IPv6。修改以上字段无需重新编译客户端；没有这些读取逻辑的其他版本EXE可能不支持`direct_agent`，需使用与当前工程匹配的程序。

有多项服务器时，分别检查`name2_host1/name2_host2`等字段。服务器选择界面会读取对应列表地址，不能只改`host1`；直接连接模式会在启动时读取`host1`，因此当前单服务器配置将四个地址保持一致。

### 3. 同机、局域网与公网地址

| 情况 | 客户端四个host字段 | 服务端对应设置 |
|---|---|---|
| 客户端和服务端在同一电脑 | 127.0.0.1 | 同机示例，登录监听7100 |
| 同一局域网的另一台电脑 | 服务器的局域网IPv4，例如192.168.1.50 | AgentServer用户监听使用该网卡地址或0.0.0.0；客户端可见地址使用实际局域网IP |
| 公网/NAT连接 | 服务器公网IPv4 | 配置外部端口映射、用户监听和客户端可见地址，目标网络须实测 |

`0.0.0.0`用于服务端监听所有网卡，不能作为客户端目标地址。另一台电脑上的127.0.0.1指那台电脑自己。所有核心服务同机运行时，内部代理/RajaDB/AgentServer连接仍可用回环地址；不要把内部IP全部机械替换为公网IP。

AgentServer的`server_info/own_server_ip_for_user`是绑定监听地址，`advertised_player_ip`是对外发送的可见地址；跨机时按实际网络配置。地图目录和路由也需一致，登录端口连通不代表进图与传送已经通过。

### 4. 检查连接并启动客户端

在客户端电脑的PowerShell中先检查7100登录端口；局域网或公网测试将地址换成对应服务器IPv4：

```powershell
Test-NetConnection -ComputerName 127.0.0.1 -Port 7100
```

`TcpTestSucceeded=True`只表示端口可达。若为False，先检查AgentServer进程、实际监听IP/端口及对应防火墙/端口映射，不要反复改账号密码。

在完整客户端目录启动窗口模式：

```powershell
Set-Location D:\DragonRajaClient
.\dragonraja.exe -w -r800x600
```

也可使用`-w -r1024x768`。不要用其他环境的启动器覆盖你刚修改的INI，发现地址恢复旧值时检查启动器行为和是否改错了客户端目录。

### 5. 登录、创角和进入游戏

1. 在服务器列表选择你设置的名称，进入登录界面；使用[数据库说明](database/README.md#4-配置数据库用户和本地测试账号)准备的**游戏账号**及口令，不是MySQL管理员账号。
2. 首次登录没有角色是正常的，点击新建角色。按该客户端界面选择国家、性别、职业、外观等必填项，输入符合界面限制且未被占用的角色名，完成创建。界面按钮文字可能随语言资源不同。
3. 选中角色，选择已经启动并已加载完整资源的出生地。若选择新手地区，服务端必须有对应的SCHOLIUM/SCHOLIUM2实例；只开MA-IN不保证所有出生选项可进入。角色上次所在地图、城镇和传送目标也要实际在线。
4. 等待地图加载，确认角色可见、可移动并可与NPC交互。登录成功但卡在加载时，检查出生地图、完整服务目录协商和服务端错误日志；不应改口令来处理地图故障。
5. 测试打怪、经验与掉落、商店和背包，使用游戏正常退出功能离线，再重新登录确认角色和物品已保存。跨图前先启动目标地图并重新协商完整目录。

客户端的“注册”按钮不能替代本站数据库账号创建，也没有随源码提供注册网站。免费测试使用RajaDB/AgentServer配置中的`NATION_SET/BETA_SERVER=1`，仍会验证账号口令；收费模式按账号到期时间与计费规则处理。

### 6. 客户端常见问题

| 现象 | 检查内容 |
|---|---|
| 修改IP后仍连旧地址 | 是否编辑EXE同目录dragon.ini、四个host字段是否一致、启动器是否改写文件 |
| 启动即退出或Init失败 | 原有ver是否缺失/为0、host1/host2是否为空、资源及运行依赖是否齐全 |
| 报语言包或地图文件错误 | 是否从完整客户端目录启动，语言/地图资源与程序版本是否匹配 |
| 无法连接或连接超时 | IPv4、agent_port、direct_agent及AgentServer用户监听；不要误用7101或3306 |
| 账号不存在或密码错误 | 总库账号、口令与登录过程，游戏账号和数据库账号不能混用 |
| 登录后提示计费/到期 | BETA_SERVER、有效期和计费配置是否一致 |
| 创角失败或进图加载不结束 | 角色名规则、数据库错误、出生地实例和资源、完整地图目录协商 |
| 退出再登录进不了原地图 | 上次角色地图是否在线及路由是否正确 |
| 窗口/图像异常 | 先使用800x600窗口模式，核对显示环境及匹配的客户端资源 |

## 常见故障

| 现象 | 检查内容 |
|---|---|
| 缺Boost头文件 | BOOST_ROOT是否直接包含boost目录 |
| 客户端缺LIB或位数冲突 | 旧依赖、Win32位数及工程库路径 |
| ODBC驱动不存在 | 实际驱动名称、ANSI/x64、INI位置和工作目录 |
| 数据库拒绝连接 | 数据库用户、来源主机、密码、端口和权限 |
| 游戏登录失败 | 总库账号、过程列序、免费/收费配置及连接超时 |
| 启动后退出/端口占用 | 重复实例、日志、COM注册及DLL依赖 |
| 地图缺资源 | 地图名称、路径、地形/物件/SKB和脚本 |
| 互联成功但无法进图/传送 | 客户端资源、路由、内外IP和地图目录协商 |

## 当前验证范围

三个SQL已在独立MySQL 8.0.12实例重导入，282张表的数量和逐表行数核对通过，总库登录过程对不存在账号返回空结果。

v1.0.2服务端附件通过核心组件构建、调度及胜国规则回归、MySQL只读战事配置和12张战事地图初始化/监听验证。98份地图实例使用同版修复程序；两个ZIP的全部文件内容逐项通过SHA256核对。商店/NPC边界及保存可靠性修复保持兼容，多人战斗、奖励到账和全地图玩法仍需实测。

尚未完成全新机器开服、客户端旧依赖补齐或全地图玩法验收。历史缺地形地图为KAELUNE、FIGHT2、HOUSE、HILL、ITEMSEARCH；SN_2F、SOCCER缺可靠目录元数据。首领阶段、国战、静态门/箱和部分经验模板仍待核验，不能称为完整原版恢复。

## 反馈与交流

使用过程中遇到问题，或有建议需要交流，欢迎到 [Issues](https://github.com/FungCoder/dragonraja/issues) 反馈。请尽量提供运行环境、复现步骤和相关错误信息，方便排查。

## 免责声明

本项目的原始源代码来自 GitHub、CSDN、Gitee 等开源及技术交流平台。本人对代码的整理、修改与维护仅用于学习和技术交流。

任何将本项目用于商业运营、营利活动或其他商业用途的行为，均由使用者自行决定，与本人无关；由此产生的相关责任由使用者自行承担。

原始源码及第三方内容的版权和许可归各自权利人所有，使用时应遵守相关许可条款。本声明不替代或变更原有许可证。
