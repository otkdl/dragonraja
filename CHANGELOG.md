# 更新记录

## 2026-12-27（佣兵系统 V9：职业设计造型 8 向动画 / 玩家式四槽装备与职业限制 / 默认跟随+攻击 / 新 UI·HUD·自见提示）

- **合并 / 推送**：`feature/merc-ui-ref` **`5c603d7`**（含 V8 + V9 全部，29 提交 / 222 文件 / +29,258 −516）以 `--no-ff` 合入 `main`（合并提交 **`2bc6628`**，父 `1ccfc34`（V7）× `5c603d7`；无冲突、未手改功能代码；合并后功能/代码/raw 树与 `5c603d7` 一致）；随后发布文档/配图提交并已推 `otkdl/dragonraja` `main` + tag `merc-v9`，GitHub Release `merc-v9`。用户 ODBC 3 脏文件与 `artifacts/` 未提交/未覆盖；未改代码/未部署/未动 DB/共享/raw/客户端。备份分支 `backup/main-pre-v9-1ccfc34`（本地）。
- **验证口径**：**最终共享版 QA「有条件通过、0 阻断」**（`D:\DragonRajaGM\docs\MERC-V9-FINAL-QA.md`；GM `DF51046F…` / 普通 `DF1B0809…` / ODBC `734B487B…`×98 / raw 146）；**不是完整回归通过**。已验：新 UI 三窗+四槽、装备/替换/卸下/点槽、职业限制（本地+服务端）、四职业造型与职业装备、8 向实拍、默认跟随+攻击、自见黄字、阵亡→REVIVE（同构建 task-173）。未验：buff/heal 实机、taunt 最终版专项、Warrior attack/hurt/battle_walk 实机、职业限定武器、72 满包/绑定、模式切换 UI、普通 exe、跨图/自动替换等（详见发布说明 §5）。
- **新 UI / 四槽**（`973f12d`/`0f51082`/`5c603d7`）：327×359 非模态佣兵窗（y=20）；2001 bust、HP/斗志/DEF/ATK、5 技能、4 模式图标、复活图标；右四槽 主手/头/身/副手 + 左列 特殊物品×2/项链/鞋；原生物品/状态窗不动；佣兵窗打开时左侧 HUD 隐藏。
- **装备**（`51954d4`/`ead94a3`/`80f23db`）：背包↔佣兵 8 槽拖拽/点选/Shift+右键；已占槽替换旧装回背包、点槽/拖回包卸下；原子 SQL + HP/DEF/ATK 刷新；DEF 改 `GetAR_or_DH`；wire 1..8→0-based；防复制/单在途去重；无复制/无丢失。
- **职业限制**（`5c603d7`）：本地 `CItem` 职业标志红框+ghost×+提示（不发包、audit Δ0）+ 服务端 `reason=class` 兜底；四职业互斥装备实机拒绝，Warrior 8317/8316、Mage 8308/8309、Rogue 8304/8305、Priest 8310/8314 实装；职业限定武器未验。
- **造型 / 动画**（`dc5cbd2`/`8cd8ace`/`6d39d96`/`1c52337`）：134 张职业设计 8 向 raw 重排进原生动画槽 + 12 bar/bar2/bust = 146；四职业设计造型恢复（战甲+红披风+剑 / 法袍+法杖 / 祭司袍+金杖 / 皮甲+双刃）；idle 3 姿态呼吸、run 镜像主人、Follow/Hold/Stop 随主人、Attack 恒战斗；装备不改外观；Warrior attack/hurt/battle_walk 仅离线。
- **影子**（`c9604f5`）：`BlendGroundShadow` 当前帧脚底右上地面投影（固定光向、50% 暗化、适配各 state cell），取代 V7 轮廓平移；旧 V7 图不再使用。
- **默认跟随+攻击 / 自见 / HUD / taunt / 施法 / 阵亡**：`mode=3` 默认（交叉剑金高亮）、GM OFF 自动迎战（exp +213）；`CHATTYPE_MERC_SYSTEM(15)` 自见黄字；左侧 152×42 HUD + 700ms 刷新；taunt 6 格/8 目标/8s + 旧 AI 怪（专项/7–8 群未验）；对佣兵施法（实际加血未验）；阵亡/REVIVE 新布局（task-173 同构建）。
- **旧 V7 / 配图**：`docs/RELEASE-V7.md` 改为 superseded；`docs/images/merc-v7/` 18 媒体从 main 移除；README/CHANGELOG 旧 V7 段替换；GitHub Release `merc-v7` 正文更新为 superseded。V9 图 9 张（1 功能 1 图，全部 1/3：427×240 或 1147×263）位于 `docs/images/merc-v9/`。
- 完整图文发布说明：[docs/RELEASE-V9.md](docs/RELEASE-V9.md)（9 图 + 已验/未验/限制/安装更新回滚/部署 hash/致谢）；GitHub Release：[merc-v9](https://github.com/otkdl/dragonraja/releases/tag/merc-v9)。

![V9 新 UI：三窗同屏 + 玩家式四槽](docs/images/merc-v9/01-new-ui-three-windows-four-slots.png)

![装备替换：饰1 9004→9006，旧装自动回背包](docs/images/merc-v9/02-equip-replace-ring.png)

![职业限制：法师帽→战士头槽，本地红框+ghost×](docs/images/merc-v9/03-class-restriction-red-frame.png)

![默认「跟随+攻击」：GM OFF 后自动迎战](docs/images/merc-v9/04-default-follow-attack.png)

![四职业设计造型关键姿态（8 向 raw 离线接触表）](docs/images/merc-v9/06-class-design-keyposes.png)

## 2026-12-26（佣兵系统 M1：三合一面板 / 四职业 Lv20 技能 / D1·D2 修复 / DB 迁移）

- **合并/发布**：`release/merc-m1` HEAD **`8f44211`**（= `ae18733` 佣兵 M1 + D1/D2 修复 × main `d2cc8c8` 地图 V3 + 文档，21 提交 / 31 文件 +4054/−21）以 `git merge --ff-only` **fast-forward** 合入 `main`（`d2cc8c8` → `8f44211`，无冲突、未手改代码）；随后仅追加文档收尾 commit，最终 `main` HEAD 见 Handoff §8；已推 `otkdl/dragonraja`，`git ls-remote` 核对一致。用户脏文件（ODBC 3 文件）与 `artifacts/` 未提交/未覆盖/未丢。
- **三合一面板**（`fba2d88`/`GmDevMerc.cpp`）：`/merc ui`（别名 `/merc panel`）打开 1280×720 单窗口——左佣兵酒吧四职业中文卡+雇佣；右上佣兵面板（等级/经验/状态/HP/精力/5 技能/8 装备槽查看/跟随·停留·停手·解雇二次确认·刷新）；右下医院阵亡复活。一次 `Esc` 或「关闭」退出；不占快捷格、不吞聊天/F9/F10；`MERC DETAIL` + loopback GM token 通道，服务端保留 NPC 距离/唯一佣兵/DB 校验。
- **四职业 Lv20 技能**（`feab4e8`）：战士·挑衅（6 格转火，CD12s/25）、法师·魔法飞弹（9 格追加真实攻击，CD3s/20）、祭司·治疗术（HP% 最低且 `<70%`，回 `25+3*Lv`，CD6s/25）、盗贼·远程射击（9 格追加真实攻击，CD2.5s/15）；精力 0..100 每秒 +5；施放写 `MERC_SKILL` 审计；Lv40–100 仅解锁展示（M2）；法师/盗贼普攻射程 7/8 格。
- **D1/D2 与数据修复**（`f868407`/`0810f0f`/`e8187df`/`369ed36`/`38ace8a`）：D1 升级后 `SyncEntityStats()` 同步活实体 `HpMax/Hp/row.hp`（Lv20 战 760/法 710/盗 720/祭 720；保留已受伤量），Heal 按新上限（`hp=504` 不触发、`503`→+85→588/720、CD≈6.8s）；D2 聊天 EDIT 按键路由 `Map→Merc→GM`，`/merc ui`、`/merc panel` 一次 Esc 关；修 `owner_char_id/created_at/dismissed_at`、DB hp 节流落库、登录按 DB hp 恢复、KILL 审计 `admin-test`；rollback 固化 V3 基线（`A4AE967B…`/`7F4CEDB8…`）不再回退陈旧 C4D1；admin-only `TESTHP` 测试辅助。
- **DB 迁移 / INI**：真实 `dragonraja_total` **43→44 表**，新增 `mercenary`（InnoDB/utf8mb4，主键 `owner_name`；`AutoMigrate=0`，显式 `mercenary-schema.sql` + `mercenary-rollback.sql`）；迁移前备份 `D:\DragonRajaServer\backups\merc-m1-20261226\db\dragonraja_total-before.sql`（81,718 B / `4C98E4A8…` / 43 表）；新增 `D:\DragonRajaServer\resources\mercenary.ini`（235 B / `388E5923…`；`Enabled=1 AutoMigrate=0 DbName=dragonraja_total ExpPercent=25 MaxLevel=100 BarNpcNo=76 HospitalNpcNo=79 …`；仓库示例 `服务端/Mapserver/mercenary.ini.example`）；测试佣兵解雇为归档 1 行（`state=0`、`archive_kept=1`，未物理删除）。
- **共享部署（2026-12-26）**：GM 客户端 exe **`0CEB21CC4C31119B4DBF865955D4D11E85762215126C49D6555E22A11A0B3555`**（4,615,680 B）；ODBC 版 98/98 MapServer **`FE6185FC832BE430DFACCCA7EEC723B1715118CDFC711529828D167460359D04`**（1,862,656 B，4 运行图 ma_in 342576 / k_sung2 314004 / scholium 343364 / scholium2 341900 已重启；DB/Agent 未重启）；clean 候选 `674A05F3…` 未部署/未实机；旧客户端 `E911CC4F…`、旧 Map `4A2E216D…` 备份（`backups\merc-m1-20261226\`）；V3 overlay `7741DC51…`（601 B）与 Santa/GM 资产 9/9 未变；共享客户端 PID **340092** 留世界。
- **QA**：独立 QA-119 `D:\BuildTools\qa-batch\REPORT-merc-m1-fix.md` **PASS**（D1/D2/rollback/四职业技能实机、真实点击 4 次雇佣/复活/重登均通过；前序 QA-117 `REPORT-merc-m1.md` 的条件通过项已修）；共享部署/实机冒烟 `D:\DragonRajaGM\docs\MERC-M1-DEPLOY.md`（核心通过）；发布说明 [docs/MERC-M1-佣兵系统M1-发布说明.md](docs/MERC-M1-佣兵系统M1-发布说明.md)。残余（非阻断）：共享真实 UI 雇佣成功链路未验（距离拒→admin force；隔离 QA 已覆盖真实点击雇佣）；共享仅验 Lv20 解锁未释放技能/治疗；共享未做死亡复活/重登/自然 AGGRO/owner 治疗/聊天锁；clean 未实机；`by=ui` 仅 MODE；`TESTHP` admin-only 测试辅助保留；装备穿脱/Lv40–100 技能效果/中文实体名/新美术留 M2。
- **关联发布 NPC L1（RajaGM 工具 app，非本仓库代码）**：同日部署 `D:\DragonRajaGM\app\RajaGM.dll` `2C39C5F8…`（旧 `F1325D4C…` 备份），QA-115 通过（入口探针 5/5、工作台独立冒烟 PASS）；「真实 GUI 点击导航→拉起工作台」未实机、真实 MySQL 写回未验；见 `D:\DragonRajaGM\docs\NPC-L1-DEPLOY.md`、`NPC-L1报告.md`、`REPORT-npc-l1.md`。

## 2026-12-26（F10 地图编辑 V2 / Santa V2 握持·动作·8 向站位 / 角色模板 Skill）

- **合并/发布**：`feature/map-editor-v3`（HEAD `2695263`，= 地图编辑 V2 `5e994e3` + Santa V2 `acee895`）以 `--no-ff` 合入 `main`，合并提交 **`cff3395`**（父 `0ae6ae1` × `2695263`）；`main` 自 `aaca9f3` 起有 2 个文档提交（`4b939e6`/`0ae6ae1`），无法 fast-forward，唯一冲突为 `README.md` 文档段（保留 main 既有发布段，分支“待 QA/集成”的 V2 草稿由正式发布说明取代），代码/资产逐字来自 `2695263`、未改代码；用户脏文件（ODBC 3 文件）与 `artifacts/` 未提交/未覆盖/未丢；仅追加文档 commit，已推 `otkdl/dragonraja`（最终 `main` HEAD 见 Handoff §7）。
- **笔刷左面板多选随机**（`b25ac01`）：F10 地块模式常驻左面板（搜索 / 全部·地面·前景·屋顶·复合 5 分类 / 4 列 64px 缩略图 / 滚动 / 已选 N/8 / 清空）；单击缩略图多选（最多 8），落笔时每格从已选随机抽一个（`ApplyTile` 可选第 8 段调色板，同一 undo 快照，整笔一次 `Z` 撤销）；右键吸取保留并同步选择；`E/B` 聚焦/收起/展开。
- **镜头速度滑杆**（`b25ac01`）：HUD 标题行右侧轨道 8..32 px/帧，默认 10，显示当前值与 `Shift` 值；点击/拖动即时生效；`Shift` 保留 2.4×（10→24）；各模式共用。
- **传送点编辑面板**（`b25ac01`/`5fdecc2`/`c0d028a`/`5e994e3`）：右侧面板列 overlay `W` 行，编辑目标地图/X/Y/名称，步进/预设 `T`/当前图 `G`/应用/取消/定位/删除、`A/N` 光标新增 1×1、撤销/恢复全部/重同步；非法输入红色提示不发送；写 `W` + audit；服务端新增 `set` 命令（一次 undo）；修复 W 同步行 `sscanf` 10 字段与编辑键盘归属 P0（`Z` 不泄漏 AutoPlay）。
- **移除地表纹理模块 UI**（`b25ac01`）：`Tab` 改为 5 模式（属性→地块→物件→传送点→刷怪点），移除顶部 GM 菜单「地表纹理绘制」项与 `ID_GM_MAP_GROUND` 分发；旧 `G` 行解析/应用、`ApplyGround` 服务端能力、旧 overlay 与 legacy `PK_TILE` 保留兼容（不删数据、不改旧图）。
- **Santa V2 握持/动作/8 向站位**（`a574a49`/`df4fa0e`/`acee895`）：合成顺序改为手套盖杖、握点=变换后持械手套中心（不穿脸/不平移握点）；battle 举杖待机、attack1 高举蓄力、attack2 低位横劈/下劈（脚踝支点，靴子不动）；8 向 × 6 状态统一以 idle 脚底中心为锚点（48 格水平误差 max 0.50px、极差 1.00px，影子稳定）。
- **角色模板 Skill**：`character-template-generation` 已注册（`C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`）；工具包 `D:\DragonRajaGM\tools\character-template\`；仓库副本 `docs/santa-v2/scripts/`、`templates/santa.json`；本次 Santa 素材由该管线生成（281 PASS / 0 FAIL）。
- **共享部署（2026-12-26）**：GM 客户端 exe `E911CC4F73095CE1731DB88EA3A2EB2DB53C290E7F174479C266633F461D9F9C`（4,587,008 B）；ODBC 版 98 图 MapServer `4A2E216D4A4D0C88F1382D33DFDDC2A042C30FC15ED9CD3119294055F6A3A7C5`（1,756,672 B，4 运行图已重启：PID 175444/207392/294812/301420）；Santa 3 raw battle `BE0DCB01…`/attack1 `650ED5CF…`/attack2 `7B8EE784…`（idle/walk/walkB 未变）；overlay 基线 `7741DC51…`（601 B）、audit 97 行（+15 全 OK）；共享客户端 PID 301624 保持运行。
- **备份（全部保留）**：旧 exe `C3DBCB8D…`（`D:\DragonRajaGM\gm-client\dragonraja-gm.exe.C3DBCB8D-v3pre.bak`）；旧 3 raw `280FA0CF…`/`8E9E6E65…`/`5F3E4B03…`（`D:\DragonRajaServer\backups\batch-20261225\gm-client-data-pre-v3\`）；旧 MapServer `FDC35935…`（`MapServer.exe.FDC35935-v3pre.bak`）。
- **QA**：最终独立 QA `D:\BuildTools\qa-batch\REPORT-map-editor-v3.md` **通过（合并版核心实机，非阻断）**；部署/回滚 `D:\DragonRajaGM\docs\MAP-EDITOR-V3-DEPLOY.md`；发布说明 [docs/MAP-EDITOR-V3-地图编辑V2与SantaV2-发布说明.md](docs/MAP-EDITOR-V3-地图编辑V2与SantaV2-发布说明.md)。残余（非阻断）：传送面板右缘裁切、中文 IME；未验：Santa 攻击动画实机、传送实走、`E`/`Delete`/`C`、`Shift` 2×、旧 `G` 合并版复测（引用前序）；`F` 换帧 `objs` 5→6 已澄清为 overlay `O` 命令行数。

## 2026-12-26（物件真实渲染 / 点击物件图标面板 / Santa 全 8 向 × 6 状态统一）

- **合并/发布**：`feature/map-obj-final`（HEAD `aaca9f3`）fast-forward 合入 `main`（原 `5d298d4`）；无冲突、未改行为；用户脏文件（ODBC 3 文件）与 `artifacts/` 未提交/未覆盖/未丢。代码合并后仅追加文档收尾 commit（最终 `main` HEAD 见 Handoff §6）；已推 `otkdl/dragonraja`。
- **物件真实渲染修复**（`46eabb2`）：新增视觉物件使用合法 `animationType`/`attr` 与 base 类似动画，`F` 换帧冻结并保持选中；F10 `+ 新增物件` 落位显示真实 CSP 精灵（`#7 颅骨火堆` 10 帧 57×72 等），非卡槽/占位；`R`/`D`/`Z`/`F` 渲染与选中保持。
- **点击物件图标面板**（`9ade45b`）：F10 物件模式选中视觉物件显示 2×4 浮动图标面板（新增/替换/删除/换帧/复制/撤销/重做/恢复），悬停提示、不穿透地图、空白点击清理、避开顶栏/底栏；`E` 替换 picker、面板重同步实机通过。
- **Santa 全向统一**（`2605594`/`417be42`/`aaca9f3`）：全 8 方向 × 6 状态（idle/walkA/walkB/battle/attack1/attack2）统一为同一红衣卡通 Santa 画风；和平↔战斗一致无跳变；`gm_santa_v2_battle/attack1/attack2.rgba` 更新，并随 `docs/santa-style-all/**` 提交报告/证据。
- **共享部署（2026-12-26）**：GM 客户端 exe `C3DBCB8DF6AD1CDC0DCEC879D4529CCFF02C7B77401137D22909EA3537B27B51`（4,557,824 B）；Santa 3 raw battle `280FA0CF322E36FE7566B670CD4FC344D937F940FDF100D69A1FE16E1C55CE4A`/attack1 `8E9E6E6583E524A470D1E721BB84A6CD39FB3CC3E4263C6BBC1497C5048A5E0C`/attack2 `5F3E4B036598034010CAF9A5058151B5901153217FB5154FD7DC231082569B58`；`idle`/`walk`/`walkB` 不变；98 图 MapServer `FDC35935…` 未变、未重启。
- **备份（全部保留）**：旧 exe `9E5C35B901249E3F6CEEA76A03E2441A083DD451E48193795E799D4EEB189C5C`（`D:\DragonRajaGM\gm-client\dragonraja-gm.exe.9E5C35B9-objpanel.bak`）；旧 3 raw `A3E94356…`/`4A7EFC7B…`/`2E613ABA…`（`D:\DragonRajaServer\backups\batch-20261225\gm-client-data-pre-objfinal\`）。
- **QA**：最终独立 QA `D:\BuildTools\qa-batch\REPORT-map-obj-final.md` **通过（非阻断）**；部署/回滚记录 `D:\DragonRajaGM\docs\MAP-OBJ-FINAL-DEPLOY.md`；发布说明 [docs/MAP-OBJ-FINAL-物件渲染与Santa统一-发布说明.md](docs/MAP-OBJ-FINAL-物件渲染与Santa统一-发布说明.md)。残余（非阻断）：`attack1/attack2` 新 raw 共享实机未触发（前序全矩阵/hash 覆盖）、F9/ON/OFF/免伤/aggro 未本轮重跑、编辑替换落位/复制/右键移动/恢复全部/右缘翻转引用前序 QA、picker 滚轮/搜索/范围/地块笔刷/悬停 Lv/倍率/M4b 引用前序、920/F11/长挂机/O 256 行未覆盖；**共享 overlay 被外部操作/疑似 QA 误点改动（601 B/`7741DC51…`，非部署基线，含 4 条历史 O 行；共享客户端 289888 已退出）——收尾未动共享/overlay/进程，待 lead 处理**。

## 2026-12-25（F10 地图编辑 UX 增强 / 纵向镜头修复 / Santa 正面修复）

- **合并/发布**：`feature/map-editor-ux-release`（HEAD `bbb03ca`）fast-forward 合入 `main`（原 `a9ade05`）；合并提交 `a4d5998`（纵向修复 `afcd9a6`）、`bbb03ca`（Santa 正面 `e3b4e15`）；无冲突、未改行为；用户脏文件未提交/未覆盖。已推 `otkdl/dragonraja`。
- **F10 地图编辑 UX**（`047ec38`…`d01f29f`）：六模式隔离；物件 `+ 新增物件` 放置（picker 3209 项、缩略图 80×80/5 行、键盘/滚轮/滚动条导航 → 选中放置 → `Z` 撤销）；地块笔刷库 8166 项（整块 TILE back+front+roof、分类/搜索/64×64 预览、落笔/拖涂/右键吸取/撤销与恢复全部按钮）；新增 `tools/tilebrush` 生成/校验脚本；T 第 7 段旧服务端兼容。
- **F10 纵向镜头修复**（`afcd9a6`）：编辑模式 `MapDisplay` / `smallmap_CalcOrder` front 层改用 `Mapx/Mapy` 相机范围，上下移镜头时地面/屋顶/前景/属性/物件/NPC/光标格同步，退出回正。
- **Santa 正面修复**（`e3b4e15`）：重建 dir0 battle/attack 帧（基于 idle 身体）并校准 dir0 战斗 drawH/锚点，修正面战斗/攻击错位；`gm_santa_v2_battle/attack1/attack2.rgba` 更新。
- **共享部署（2026-12-25）**：GM 客户端 `9E5C35B901249E3F6CEEA76A03E2441A083DD451E48193795E799D4EEB189C5C`（4,550,144 B）；98 图 Map `FDC35935ABB83996E976AAE27E51143239FF9BD3E463460606D47CDB13923BB1`（1,754,624 B，ODBC 版，4 运行图已重启）；笔刷库 `gm-tilebrush.tsv` 353,262 B `B0964249…` + 8166 BMP；Santa 3 raw battle `A3E94356…`/attack1 `4A7EFC7B…`/attack2 `2E613ABA…`。
- **备份（全部保留）**：旧客户端 `633D4E45…`、旧 Map `3FC20136…`、旧 Santa `BFCE0C1C…`/`8BAE6B7E…`/`1E0D4C19…`；位置 `D:\DragonRajaServer\backups\batch-20261225\` 与 `D:\DragonRajaGM\gm-client\dragonraja-gm.exe.633D4E45-uxpre.bak`。
- **QA**：最终独立 QA `D:\BuildTools\qa-batch\REPORT-map-ux-final.md` **通过（非阻断）**；部署/回滚记录 `D:\DragonRajaGM\docs\MAP-UX-INTEGRATE-DEPLOY.md`；发布说明 [docs/F10-地图编辑UX增强与Santa正面修复-发布说明.md](docs/F10-地图编辑UX增强与Santa正面修复-发布说明.md)。残余：最终版边界补绘未重跑、T 第 7 段源格稳定性、Santa 全方向沿用 task-93、Shift+Z 最终 audit、隔离 quick8 overlay 9 格 A 残留（非共享）、LoadEffect 一次性异常未复现；均非阻断。

## 2026-12-25（新需求批次：悬停等级 / 倍率 100 倍 / 缩略图 / Help / NPC 原型 / 佣兵首切）

- **悬停等级**（`3788542`/`4ac8d1e`/`bfd337e`）：`t_server_npc_add` 16→20B 追加实际等级 `WORD nLevel`；客户端非玩家 `Lv.X 野鼠` / 未知 `Lv.?`，归属行/血条保留，玩家不显示；旧服/旧客户端兼容；QA 核心通过（残余：边缘、淡出延迟、部分实体未实拍、1920）。
- **倍率 100 倍**（`43a31e0`）：三项 10–10000 / 工作四项 10–1000、按 key 校验、经验饱和拆分、`DropDrawsSafetyCap` 默认 10000/0 关、金币/产出 helper 拆清；测试 + 隔离启动验证通过；RajaGM 按项上限/拒绝/审计/自测（196）。
- **RajaGM 缩略图**（`CspIconDecoder/ItemIconCache/...`）：P0 槽位/编辑区/选择器 32×32；Image_Number 直读；缺图 31 中性占位；自测 57；只读 DB/资源。
- **Help 编辑器**：`small_tips.txt` 专用（81页/33索引/≤12行/GBK/CRLF/颜色/工作副本/备份回滚审计），自测 174；共享未改。
- **NPC L0 原型**：`D:\DragonRajaGM\map-npc-proto` 底图+NPC 标记+全量 catalog；只读；未定位 4,360/10 口径返修中（数据层确认 4,360/10）。
- **佣兵第一切片**（分支未合 main，`3951824`→`4ca84b5`）：持久化/雇佣/跟随/怪可选/归属/独立经验/升级/复活/审计/SQL；隔离实机 QA 核心纵切**通过**（`REPORT-task81-merc.md`）；环境已还原；UI/技能/盗取未完成；分支未合 main。
- **合并/部署**：main `c444863`（含 hover+rates）；合并版 MapServer `3FC201361CD725E48B9331746DE033AB234EF7374AB6864D72E208D9DE058D39` 已部署共享 98 图（4 运行图重启）；共享客户端 `A5B1E156…`；RajaGM app DLL `F1325D4C…`；QA `REPORT-task80.md`；主控排期 `D:\DragonRajaGM\docs\BATCH-2026-12-25-主控排期与决策.md`。

## 2026-12-25（M4b-fix：方向键移镜头时地面/前景同步移动）

- 问题：F10 编辑模式方向键只改了 `Mapx/Mapy`（物件、人物、属性叠加、光标跟随），`MapDisplay` 仍以 `g_Map.x/oX` 为原点画地面/roof/front，`smallmap_CalcOrder` 的 front 层 tile 也仍取 `g_Map.x/y` 范围，导致地面不动、标记漂移，无法判断落笔位置。
- 修复：`map.cpp` 的 `MapDisplay` 在 `GmDevMapActive()` 时改用像素相机 `Mapx/Mapy` 计算起始 tile、负偏移与补绘范围（含边界检查）；`gameproc.cpp` 的 `smallmap_CalcOrder` front tile 在编辑模式下同样使用相机 tile 范围。普通游戏渲染路径不变。
- 实机：`camfix-pan-before.png` → 右移 700ms（mapxy 2432,608→2552,608，+120px）→ `camfix-pan-after.png`：地面、树/围栏、帐篷、NPC、属性斜线一起平移，右侧新 tile 正常补绘；左移回基线；`GM_MAP editor exit` 后 mapxy 回 2432,608；鼠标 cursor 跟随。
- 客户端 SHA256 更新为 `0EDDB9C24E914A1063F8BEBB06B9CD110E00F52EFF2B75ADA71AED74008BB766`（4,525,568 B）；共享 `gm-client` 已替换，服务端 `FBC1D30E…` 不变。

## 2026-12-25（M4b 地图编辑增强）

- **镜头**：F10 编辑模式方向键（Shift 加速 10/24px per frame）自由移镜头、地图边界 clamp；Esc/F10 退出回正到角色居中；鼠标拾取与镜头一致。
- **地表纹理**：新增 MODE_GROUND + 纹理选择器（435 个本图已用 back，64×64 缩略图、源包/使用次数、英文/ID 搜索）；左键拖涂 `TILE.back`（保留 front/roof/属性），右键吸取；新 op `GMDEV_MAP_OP_GROUND=8` + overlay `G` 行 + 审计 `MAP_GROUND_PAINT`，Z/Shift+Z 复用现有 undo。
- **物件**：`E` 打开缩略图选择器（本图已用 142 类；Tab 全部 3209 CSP；中文+English 工作别名、帧数/尺寸、搜索）；`O R <idx> <newId>` 替换、`O F` 换帧；保留移动/复制/删除；顶部按钮。原版 CSP 无方向帧、`dir` 不渲染，真旋转列为 M4c，不做假旋转。
- **刷怪点**：新增 MODE_SPAWN + 顶部菜单入口；显示 326 个 SKB 点（266 可编辑 + 60 只读）；选点后换怪（293 个怪物模板，等级/中文/English）、数量 1..20、范围 0..10、刷新 5..3600s（0=经典）、新增/启停/还原/删除、Z/Shift+Z；全局默认弹窗（overlay 总开关/默认值/上限）→ `MAP_SPAWN_GLOBAL`，按图 overlay `gm-spawn-overlay/<mapkey>.gm-spawn.txt` + 独立 undo + `MAP_SPAWN_EDIT`；运行时 `GmSpawnEditor` 清旧活体补位、按秒重生；原 `.skb`/DB/hunt/event 不改。
- **顶部 GM 菜单**：`物件替换/复制（F10）`、`地表纹理绘制（F10）`、`刷怪点编辑（F10）`（保留打开/关闭地图编辑、还原、恢复、切换外观）。
- **数据**：客户端 `data/gm-monsters.tsv`（397，工作中文别名）、`gm-objects.tsv`（3209；142 已用别名）、`gm-thumbs/obj`（3209 BMP）、`gm-thumbs/tile`（435 BMP + `gm-ground-tiles.tsv`）；需随 exe 部署，不是仓库文件。
- **构建**：客户端 `dragonraja-gm.exe` SHA256 `0EDDB9C24E914A1063F8BEBB06B9CD110E00F52EFF2B75ADA71AED74008BB766`（4,525,056 B）；服务端 `MapServer.exe` SHA256 `FBC1D30EF7BDDB95590FC3F85DB65BDEB94F5B0977A0F10A2F0ACBBA1F9E6447`（1,750,528 B，含本机 ODBC DSN 补丁）。隔离 QA 见 `D:\BuildTools\qa-m4a\REPORT-m4b.md`（地面/刷怪全过；物件 picker 通过、替换链待补验；custom enabled bug 已修并复测；相机见 REPORT-m4a-camera-pan.md）。限制/未做见 [M4b 说明](docs/GM-M4b-地图编辑增强-说明.md)。

## 2026-12-24（GM 地图编辑 M4a）

- 新增 F10 游戏内地图编辑（仅 `GM_DEV_BUILD` 客户端 + 启用 `[GmDev]` 的 MapServer）：属性叠加/笔刷（禁行、禁攻、禁魔、原禁战/有害魔法、决斗区 + 只读角标）、地块 stamp（仅可视字段，保留目标属性/只读位）、视觉 MapObject 移动/复制/删除（仅 `objectoritem=0`）、GM 传送点新增/移动/删除/目标预设/当前图目标；踩点由 MapServer 主循环 `Tick → MapMove` 触发。
- 新增 `CMD_GM_DEV_MAP=14995` / `CMD_GM_DEV_MAP_ACK=14996` 地图编辑通道（28B header + `≤2048B` payload + HMAC-SHA256，分片 SYNC）；复用 `gm-token.txt`，校验时间窗（±120s）、nonce 重放、连接角色、会话 GM ON，逐次写 JSONL 审计；按地图 overlay 持久化，不改原 `.map`/`.toi2` 与共享客户端资源。
- 新增 overlay `resources\gm-map-overlay\<map>.gm-map.txt` 与修改前 undo 快照 `<AuditDir>\gm-map-backups\<map>\undo-*.txt`；`Z` 还原上一次、`Shift+Z` 恢复原始并清空 undo 栈、`R` 重新同步；MapServer 启动时按 overlay 重放，客户端每次编辑 ACK 后重读基础 `.map` 并重放。
- 服务端强制点：禁攻在 `CanBattleArea`（攻/防任一方站涂格，GUARD 例外），禁魔在 `FilterStart`/`FilterMagic`（施法者当前格），禁行沿用 `attr_dont` 的客户端寻路 + 服务端 `Path.cpp` `FreeTile`；`attr_no_battle`/`canmatch` 仅覆盖原 TILE 位（`canmatch` 未发现服务端新消费点）。
- `F10` 与 `F9`/`Esc` 兼容；编辑激活时 `SmallMenu.cpp` 守卫原 F10 装备快速切换热键；进入需 GM ON；`GM_DEV_BUILD` 之外无入口。
- 候选构建：客户端 `dragonraja-gm.exe` SHA256 `77965DB3…`（4,470,784 B），服务端 `MapServer.exe` 1,687,040 B（SHA256 `83A15201…`，带本机 ODBC DSN 构建补丁；干净 worktree 构建 `DFFA8D98…` 在本机 DSN 下连库失败）；共享服实机已验：F9 GM ON、面板光标跟手、F10 真实键盘进入、属性涂/擦+Z/Shift+Z、地块 stamp、传送点新增、审计、自绘/原版外观切换；MapObject/踩点/禁攻禁魔战斗拒绝/重进持久化待补测，未把待验项计入已完成。限制：普通客户端尚看不到（未发布 `map`/`object`）、服务端门/箱等物件留待 M4a-2、跨图传送需目标 MapServer（隔离仅 SCHOLIUM2）、未与 RajaGM/AppearanceTool/离线地图编辑器整合。
- 新增 [M4a 游戏内地图编辑说明](docs/GM-M4a-游戏内地图编辑-说明.md)；README 增加 M4a 小节并更新地图编辑器/未迁移项现状。

## 2026-12-24（GM 圣诞增强版）

- GM 工具/登录器：`tools/gm-client/`（`start-gm-client.cmd` / `gm-launcher.ps1`、隔离 `setup-gm-client.ps1`、`build-gm.ps1`、双端验证脚本）纳入图文说明；登录器负责 token、`gm-dev.txt`、AdminControl 端口发现、服务检查与日志。
- 16:9 适配：1280×720 逻辑画布，HUD/弹窗/商店/大地图/队伍背包/战斗快捷栏运行期锚定；`F11` / `-Fullscreen` 无边框 720p 拉伸全屏与鼠标映射；服务端宽屏 AOI 与 actor 可见性修复。
- 新增 F9 GM 面板/会话：GM ON/OFF、可见性隐藏/显示、Who/Where 只读审计查询；默认进入自动 ON。
- GM ON 接入原版 counselor：原生圣诞老人装与 `[龙族官方]`、怪物不主动攻击/免伤；OFF/Reset 恢复原身份；ON 直接关窗通过 DBDemon save mask 保持 DB `3/11/0`。
- 新增自绘 8 方向 Seedance 圣诞老人（idle / walkA / walkB / battle / attack1 / attack2）：固定脚底锚点与高度、`[walkA, idle, walkB, idle]` 步态、脚底软影与落地影修复。
- 金色自绘 `[GM]` 与原生 `[龙族官方]` 并存；F9 `外观显示` 可即时切换自绘 / 原生外观。
- 新增战斗模式：`BATTLE_NONE` 持固定拐杖糖的 8 方向战斗待机；`ATTACK_*` / `THROW` / `MAGIC_*` 走举杖→挥杖序列；按真实 `ACTION_THROW=18`（nCount=8、实际 cf0..3）把 `cf0` 作为唯一蓄力帧、`cf>=1` 为挥杖击打，修正“战斗时主要都在举杖”。
- 修复窗口失焦后返回登录页的前端冻结 / 无鼠标 / Windows 白光标：windowed 失焦不再销毁 DirectDraw，back surface 按 1280×720 canvas 创建；所有激活路径重置 FrameMgr 时间基 + skip cap，并统一 `WM_SETCURSOR` / `SetCursor(NULL)`（`0f6e477`）。
- 修复窗口模式切换输入法释放悬空 DirectDraw clipper 导致的 UI 卡死（`e48bd89`）。
- 修复 GM ON 直接关窗时 DBDemon `CMD_UPDATE_CHAR_DB` 未走 save mask 而把 `65539/114/1` 写入 DB（`05d9510`）。
- 启动优化：异步音效预载与缩短启动延迟（`cecf657`），隔离 QA 冷启动登录页 2137ms（关闭优化 25984ms）。
- 新增 [GM 圣诞增强版 · 功能图文说明](docs/GM-圣诞增强版-功能图文说明.md) 与首图/截图素材。

## 2026-10-19（开发中源码）

- 火墙、冰墙命中增加成功执行扣蓝校验，拒绝未付费、会话不匹配和过期结果；沿用原伤害、段数、持续时间和触发规则，兼容现有协议7客户端。
- 发布客户端累积预览补丁`2026.10.19-p7-preview1`，配套源码`ce0d4d9`及战斗协议7；提供版本清单、安装说明和SHA256校验，公开下载回读验证通过。
- DEATH_FIRE（87）、SHADOW_OF_EVIL（98）、FLAME_ARROW（110）接入服务端逐弹实例，保留5枚排射、8方向散射和5枚排射；沿用原付费和伤害处理，拒绝重复及超额命中。源码战斗协议升为7，客户端与服务端需配套使用。
- 发布客户端累积补丁`2026.10.19-p6-preview1`，提供Win32程序、版本清单、安装说明及SHA256校验；需要完整客户端资源和协议6配套服务端。尚未完成游戏内验收，作为预览版提供测试。
- Fire Ball、Ice Ball接入服务器执行编号与一次命中预算，沿用原扣蓝和伤害公式，拒绝旧无编号结果。
- 飞行火花、闪电矛接入服务端逐弹编号，分别保留3枚和5枚弹体；一次施法扣蓝一次，每枚只允许一次结算。发射协议升为6，客户端与服务端须配套编译使用。
- 服务端执行原客户端800毫秒施法间隔及冰冻时加倍规则，更换协商关联号不能重置间隔；弹体保留发射时魔法类型。
- 修复国战调度独立测试的构建依赖。八种构建配置、17项独立回归和6项生产代码提取测试通过；尚未完成游戏内验收，范围/持续魔法及完整弹道校验仍在开发。

## 2026-10-16（开发中源码）

- 增加在线挂机设置与动作调度、服务端技能规则查询；技能冷却及最终动作继续由服务端原处理器校验。
- 增加任务步骤追踪和同地图手工坐标导航。任务目标坐标尚未配置，自动任务导航仍需完善。
- 加强客户端、代理与地图服报文边界、战斗命令入口、技能索引及任务奖励失败处理。
- 普通远程投射物及七种投射战技增加服务器发射编号及逐弹消费，保留单弹、3/5枚多弹和八方向弹体的原数量。新投射协议为版本4，客户端与服务端须配套编译使用。
- 火/冰魔法箭由服务端决定发射模式并扣蓝，与普通箭共用动作编号和一次结算预算；缺蓝退出魔法箭模式。拒绝无编号投掷结果和旧魔法箭结果，保留原魔法箭混合伤害公式。
- 魔法箭可用窗口从准备完成后计算；共享准备门使用64位单调时钟，避免旧准备在32位时钟整周期后重新生效。
- 客户端Win32、MapServer Win32/x64构建及相关离线回归通过。尚未完成游戏内验收；魔法及持续技能预算、跨通路约束、完整弹道与碰撞校验仍在开发中，防作弊改造尚未全部完成。

## v1.0.2（2026-10-12）

- 发布Windows x64服务端和MySQL安装包，提供SHA256校验；已有服务器升级保留原数据库，无需重新导入SQL。

- 修复国战初始化失败未上报、新国战入场下标、复活坐标读取越界及战场延迟连接时漏启动。
- 边境战按完整时间窗口启动和结束，支持跨午夜及中途重启；地图重新连接时同步战事状态和三国结果。
- 修复边境战并列胜国奖励、重复结束结算、无效报名和传送下标、低等级经验索引。
- 添加七地图边境战配置示例，更新同机登录端口示例为7100/7101。
- MapServer Release/x64构建、调度与胜国规则回归、MySQL只读配置验证，以及12张战事地图初始化和监听验证通过；多人游戏内流程仍需实测。

## v1.0.1（2026-10-09）

- 发布包含越界检查和保存可靠性修复的Windows x64服务端预发布运行包及MySQL安装包，提供SHA256校验文件。数据库安装基线保持兼容，已有服务器升级无需重新导入数据库。


- 发行版本标签与标题统一为v1.0.0，更新发行和下载链接。

- 修复商店购买、回收、维修请求及NPC模板加载的数组边界检查，拒绝异常报文长度。
- 角色状态改为一次参数化更新；背包、银行及技能等保存共用可靠执行逻辑，失败回滚并明确返回错误。
- 补充保存故障注入与MySQL临时表回归验证，保持现有网络协议。
- 补充源码来源、学习交流用途及商业使用责任的免责声明。

## v1.0.0（2026-10-08）

- 提供三个MySQL数据库安装文件及SHA256校验清单。
- 添加配套客户端的123云盘下载入口和提取码。
- 发布v1.0.0 Windows x64服务端运行包与MySQL数据库安装包，附SHA256校验文件。
- 五个服务组件完整构建、六项离线测试及代理参数验证通过，运行包压缩内容完成逐项校验。
- 完善数据库安装、客户端/服务端编译、配置启动和故障排查说明。
- 补充客户端IP与登录端口设置、窗口启动、账号登录、创角和进入游戏的完整操作流程。
- 提供同机服务配置示例和客户端网络配置片段。
- 添加Issues反馈交流入口。
- 数据库在MySQL 8.0.12独立实例完成恢复及逐表行数核对。

## 2026-10-05

- 优化普通怪物死亡后的刷新流程，保留采集窗口；动物、Boss、活动组及特殊NPC维持原规则。
- 修复商店实际列表数量、NPC清理计数及客户端技能表解析。
- MapServer Release/x64构建和相关离线测试通过；游戏内效果仍待实测。
