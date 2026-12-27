# 佣兵系统 V9：职业设计造型 8 向动画、玩家式四槽装备与职业限制、默认跟随+攻击

> 发布：2026-12-27 · Tag **`merc-v9`** · 来源 `feature/merc-ui-ref` **`5c603d7`** → `main` 合并提交 **`2bc6628`**
> 完整图文说明：[docs/RELEASE-V9.md](https://github.com/otkdl/dragonraja/blob/main/docs/RELEASE-V9.md)
> 验证口径：**最终共享版 QA「有条件通过、0 阻断」**（`D:\DragonRajaGM\docs\MERC-V9-FINAL-QA.md`）；**不是完整回归通过**，未验项见下。
> 配图：**一个功能只一张图；9 张全部按实际源像素 1/3 缩放**（1280×720 → 427×240；3440×790 → 1147×263）。旧 V7 影子对照/多图/旧 UI 图已从当前说明与 `main` 移除；`merc-v7` Release 已标注 superseded。

V9 是当前最终功能版本：四职业各自的**设计造型 + 原生 8 向动画（134 张职业设计 raw）**、**玩家式四槽/左列新 UI**、**背包↔佣兵装备转移/替换/卸下与职业限制**、**默认「跟随+攻击」**、**左侧常驻 HUD**、**仅自己可见的 `[Merc]` 黄字提示**、**对佣兵施法**、**taunt 转火**，并把影子改为脚底右上的地面投影。

## 最终共享版 / 部署 hash

| 项 | 值 |
|---|---|
| GM 客户端 | **`DF51046F288FD5516CFE8E7295E3312244E85AF87449A56C039FC813DC48307B`**（4,750,336 B） |
| 普通客户端 | **`DF1B0809FE53BF355A4BFDFA4F3A44DC2708BC1B75B5DF1F43D87D781909BF31`**（4,524,032 B） |
| ODBC MapServer | **`734B487B4ABB163340206066ECAFCA33A18AC008D7E07F7A530BC891992D2C68`** ×98/98 图 |
| raw | 共享 `gm_merc_*.rgba` = **146**（134 职业设计造型 + 12 bar/bar2/bust）；另 7 个 Santa raw 未动 |
| 合并 | `feature/merc-ui-ref` `5c603d7` → `main` `2bc6628`（`--no-ff`，父 `1ccfc34` V7 × `5c603d7`；29 提交 / 222 文件 / +29,258 −516；无冲突、未手改代码） |
| 状态 | QA 后 DB 已还原（`mercenary` 3 行、Rei 背包 10 件/装备原样、佣兵 eq 全 0、sidecar 0 B）；**无客户端残留**；本次发布收尾**未改功能/共享/DB/raw/客户端**，用户 3 个 ODBC 脏文件与 `artifacts/` 未提交/未覆盖 |

---

## 1. 新 UI：状态/佣兵/物品三窗同屏 + 玩家式四槽/左列

![V9 新 UI：状态/佣兵/物品三窗同屏 + 玩家式四槽（主手/头/身/副手，左列饰品×2/项链/鞋）](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/01-new-ui-three-windows-four-slots.png)

佣兵窗 **327×359**、非模态（y=20 贴顶栏下）；2001 bust、HP/斗志/DEF/ATK、职业·装备 n/8、5 技能槽、4 模式图标、阵亡复活图标、完成按钮。**右四槽**：主手/头/身/副手；**左列**：特殊物品×2、项链、鞋——与玩家装备栏一致；原生物品窗/状态窗未移动；佣兵窗打开时左侧 HUD 隐藏，仅开物品窗时 HUD 仍在。

## 2. 给佣兵装备 / 替换 / 卸下 / 防复制

![装备替换：饰1 9004→9006，旧装自动回背包（装备 2/8）](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/02-equip-replace-ring.png)

拖拽（绿框/红框+ghost×）、点选→点槽、Shift+右键三入口；点槽/拖回背包卸下；已占槽替换时旧装备自动回背包；装备/卸下写 `inventory`+`eq` 原子 SQL 并刷新 HP/DEF/ATK/重量/装备数；单在途去重、不在本地扣物、等 `OK` 后刷新（防复制）。

已验：8317 战士甲→身（HP 790→1490、DEF 27→77）、6002 短剑→主手（ATK 51→71）、饰1 **9004→9006 替换**、点主手/饰1 槽卸下、四职业身/头卸下；DB 每步读回一致，最终无复制/无丢失。未验：拖到指定背包格（旧构建已验）、72/72 满包、等级/绑定/性别等其他限制、限时/强化 ItemAttr sidecar、普通 exe 实机。

## 3. 职业限制（本地红框 + 服务端兜底）

![职业限制：法师帽拖向战士头槽→红框+ghost×，提示不适用；不发包、DB 不变](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/03-class-restriction-red-frame.png)

本地 `MercItemClassAllowed` 读 `CItem` 职业标志：不符时合法槽不亮绿、hover 槽红框+ghost×、提示「× <物品> 不适用于<职业>佣兵（职业限定）」，**松手不发包**（audit Δ0、DB 不变）；点选/双击同样本地拒。Shift+右键绕过本地 → 服务端 `MERC_PLAYER_EQUIP_DENY … reason=class` 兜底拒绝、DB 不变。

已验：8309 法师帽→战士头槽（本地红框）、8304 盗贼皮甲→战士（本地 + 服务端拒绝）、Mage/Rogue/Priest 互斥装备本地拒；Warrior 8317/8316、Mage 8308/8309、Rogue 8304/8305、Priest 8310/8314 均装到正确槽位。

**未验**：职业限定武器（DB 无 `Need3_lv≤21` 的职业限定武器）；等级绑定/性别/其他限制。服务端兜底文案用英文职业名（非阻断观察）。

## 4. 默认「跟随+攻击」

![默认「跟随+攻击」：GM OFF 后佣兵自动迎战（本轮 exp +213）](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/04-default-follow-attack.png)

新雇/缺省模式 `mode=3`「跟随+攻击」（UI 交叉剑金高亮）；优先级策略下自动迎战，佣兵命中会重定向目标。live1：`exp 1478→1691`（+213）、`hp 788→8`（未死，state=active、mode=3）；audit 有 `MERC_SKILL … Taunt targets=1→2`；GM OFF 后佣兵在主人旁自动打怪。

**未验**：四模式 UI 切换实机、新雇默认/旧档保留（本轮）；模式切换持久化；task-167 为旧构建部分验证。

## 5. 自见系统提示（仅自己可见的 `[Merc]` 黄字）

![自见系统提示：仅自己可见的左上黄色 Merc 系统行](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/05-owner-only-self-notice.png)

佣兵状态/技能提示走 `CHATTYPE_MERC_SYSTEM(15)`，仅 owner 收到；世界左上黄色 `[Merc] …`，无玩家名、无头顶气泡、不写聊天记录；本地 `/merc` 回声抑制。live1 `E-mage-11` 可见 5 行纯黄字，`D05/D09b/704/711/717/718` 等同样可见。**未验**：另一连接不可见/收包审计（沿用 task-154 静态/协议证明 + 单客户端截图）；聊天记录 0 写入未逐项核查。

## 6. 四职业设计造型 + 原生 8 向动画

![四职业设计造型关键姿态：Warrior/Mage/Priest/Rogue × idle/battle/attack × 4 视角（8 向 raw 离线接触表）](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/06-class-design-keyposes.png)

恢复 V4–V7 的四职业设计造型：**战士**铠甲+红披风+剑、**法师**法袍+蓝宝石法杖、**祭司**礼服+绿兜帽+金杖、**盗贼**皮甲+双刃；**8 向原画全保留**。134 raw = 4 职业 × 8 向 × 原生动画槽（idle3/walk6/battle_walk6/battle3/run6/attack 3–4/hurt2/die4）+ 12 张 bar/bar2/bust = **146**。原生 tick 66.67ms（15fps）wall-clock；idle 3 姿态呼吸（头 +7/+13 raw，脚/影不动）；run 6 相位并镜像主人跑动节奏；Follow/Hold/Stop 随主人和平/战斗/PK，Attack 恒战斗；**装备不改外观**。

已验：四职业世界造型；Mage/Rogue/Priest 各 8 向×3 帧+dir-end 共 75 张实拍（未逐向量测）；Warrior 8 向离线校验 + 实机正面/侧向跑动；battle 待机/Follow idle/walk/run 实机动态；attack 3 姿态/战斗待机 3 姿态等离线。

**未验/限制**：Warrior attack 挥击 / hurt / battle_walk 实机（仅离线 GIF/raw）；8 向实际朝向/脚底锚点逐向量测；walk/battle_walk/battle 中间相位与 attack 蓄力/收势为确定性 warp（非独立 AI 原画）；旧设计 raw 固有 13 条离群 NOTE；Hold 模式下引擎整屏不重绘（非佣兵代码），idle 动态只在 Follow 证明。

## 7. 影子：脚底右上的当前帧地面投影

![世界 Warrior 职业造型 + 脚底右上贴脚影（当前帧地面投影）](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/07-world-shadow-warrior.png)

V8 起 `BlendGroundShadow`：以当前帧轮廓从脚底投射到地面，固定右上光向、脚底为根、原生 50% 暗化、early pass；按各 state cell 几何（192/256/384 宽）适配；**不再使用 V7 的「轮廓平移 +24,+10」影子**。live1 world 截图与 `zoom-*-world` 复核可见脚下右侧暗影（暗草偏淡）；本轮只做目视，无像素量测；8 向影子未逐向量测。

## 8. 阵亡 → 复活

![阵亡态（新四槽布局）：HP 0/790、阵亡印章、技能压暗、仅复活图标；同构建 REVIVE 已验](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/08-dead-state-new-layout.png)

阵亡态：HP 0/790、佣兵窗「阵亡」印章、技能压暗、模式灰、仅 24×24 复活图标、世界倒地保留尸体；自见 `[Merc] Merc-Warrior died. Go to the hospital NPC and use /merc revive.`；`REVIVE` 后 HP 790/790、站起恢复 Warrior 造型（`718-after-revive.png`，同构建 task-173 11:38）。live1 未重测（沿用同构建 task-173）；**医院 NPC 旁真实点击复活成功路径未验**（阵亡/复活用管理口 `KILL`/`REVIVE force`；远处点击按设计以 `too far from hospital NPC` 拒绝）。

## 9. 四职业职业装备实装（以祭司为例）

![四职业职业装备实装（祭司示例）：8310 长袍 + 8314 圣帽，装备 2/8、DEF 63](https://raw.githubusercontent.com/otkdl/dragonraja/main/docs/images/merc-v9/09-four-class-equip-priest.png)

四职业职业限定装备实装（均 2/8、HP/DEF 刷新）：**Priest** 8310 长袍 + 8314 圣帽（DEF 63、HP 1150/1150，本图）；**Mage** 8308 长袍 + 8309 法帽（DEF 62、HP 1535/1540）；**Rogue** 8304 皮甲 + 8305 帽（DEF 65、HP 1700/1700）；**Warrior** 8317 甲 + 8316 盔（DEF 77/97、HP 1490/2181 量级）。遵循「一个功能只一张图」，仅以 Priest 一张代表四职业职业装实装；其余在 QA 证据目录，不重复入 Release。

---

## 其他已合入 / 已验（不另配图）

- **左侧常驻 HUD** 152×42 @ (8,351)：2001 脸 + 红 HP 条 + 职业色斗志条 + `/merc help`；点头像开佣兵窗；佣兵窗/状态窗打开隐藏；700ms DETAIL 轮询；HP 400/790→790/790 实机刷新；阵亡灰脸。
- **taunt**：AoE 6 格/8 目标/8s 强制转火锁（AI `FindTarget` 遵守）；旧客户端 AI 新手怪（pat 250/290，ChairNum=0）服务端追击/攻击驱动；怪物反击编码 NPC 攻击者 +10000、佣兵命中重定向。live1 audit `Taunt targets=1→2` + exp/HP 变化作间接旁证；**7–8 群/290 专项、Cow 目标 id=佣兵逐帧截图、GM ON 负对照本轮未验**（旧构建 taunt 图已排除，不作发布图）。
- **对佣兵施法**：玩家可对佣兵施放恢复/保护/辅助魔法；仅历史验证到「选中佣兵为目标」（task-157）；**最终版实际加血/Protection 生效过期未实机验**。
- **GM 面板 / F9**：live1 经 F9 唤出 M2.1 面板→点击关闭 GM 模式成功（`B03`/`C00`）；跨图、快捷 143,45、自动替换、F10/overlay 操作未在本轮复验（只读哈希/mtime 未变）。
- **5 技能 / 精力 / 模式条 / 复活图标 / 槽 tooltip** 等 UI 元素见 §1–§9 与 QA §1。

## 修复 / 变更摘要

1. **影子**：V7 轮廓平移贴脚 → 脚底右上地面投影（`BlendGroundShadow`，适配 192/256/384 cell；mask 加宽 144×96）。
2. **动画**：修复 Warrior battle 待机静态 / tick 时钟回绕（66.67ms wall-clock）；`run` 真正播放（镜像主人跑姿 + catch-up）；attack 3/4 槽 tick 表按设计版 attack1→挥击→收势；站姿规则（Follow/Hold/Stop 随主人、Attack 恒战斗）。
3. **装备**：协议 wire `slot=1..8` → 0-based `eq[0..7]`；DEF 改 `GetAR_or_DH`（玩家护甲 AC）；装备/替换/卸下原子 SQL 与 HP/DEF/ATK 刷新；eq2 副手/盾 ↔ eq4 铠甲 UI 位置按参考图/用户反馈交换（数据/协议不变）；防复制/单在途去重。
4. **职业限制**：客户端本地 `CItem` 职业标志红框+提示（不发包）+ 服务端 `reason=class` 兜底。
5. **默认模式**：`mode=3` 跟随+攻击 + 优先级策略；UI 文案/几何适配（提示不溢出）。
6. **taunt / 自见提示 / 施法 / HUD / 职业设计造型**：见上。

## 未验 / 已知限制（如实）

- **未验**：Buff/Heal 对佣兵实际加血 / Protection 生效过期（最终版）；taunt 最终版专项转火/7–8 群/290 怪/GM ON 负对照；Warrior attack/hurt/battle_walk 实机（仅离线）；8 向朝向/脚底锚点逐向量测；模式切换 UI 实机、新雇默认、旧档保留；72/72 满包、拖到指定空格卸下、等级/绑定等其他穿戴限制；普通 exe（DF1B0809）实机；跨图/快捷 143,45/自动替换/F10/overlay；自见提示「他人不可见」双连接/收包；职业限定武器；多佣兵/并发/自动替换；阵亡态 live1 重测（同构建 task-173 已验）；医院 NPC 旁真实点击复活成功路径；8 向影子/亮处影子/Hold 下 idle；多客户端并发/双击竞态压测。
- **非阻断观察**：服务端兜底拒绝文案用英文职业名；世界公告与自见黄字/状态窗局部重叠；阵亡印章与斗志轻微重叠；装备不改外观为设计边界；旧设计 raw 13 条离群 NOTE + 旧 192 cell 宽武器裁切；派生相位为确定性 warp；`mercenary-schema.sql` 新库 `mode` 默认 0→3（已有库无需迁移，服务端显式写 mode）。

## 安装 / 更新 / 回滚

- **客户端**：GM `dragonraja-gm.exe` = `DF51046F…`；普通 `dragonraja.exe` = `DF1B0809…`；须配套 **146 张 `gm_merc_*.rgba`**（134 设计造型 + 12 bar/bar2/bust；从 V7 或更早升级必须同步更新 raw，旧 raw 名不兼容）。先备份旧 exe（`backups\merc-ui-ref-task173-20261227\` 有旧 `221BE367`/`AB7B12B7`）。
- **服务端**：98 图 ODBC `MapServer.exe` = `734B487B…`（1,999,360 B）；4 运行图按 peer 顺序重启；DB 仍 44 表（已有库无需迁移；新库用更新后的 `mercenary-schema.sql`）；`mercenary.ini`（`388E5923…`）沿用。
- **Git 回滚**：推送前 `backup/main-pre-v9-1ccfc34`；已推送后不改历史：`git revert -m 1 2bc6628` 再正常 push；未 force。
- **运行时回滚**（本次未部署/未触发，整链未复测）：客户端 `backups\merc-ui-ref-task173-20261227\` 或更早 `backups\merc-v8-20261227\client\`；raw `docs\MERC-LOOK-ANIM-evidence\backup-shared\` / `backup-naked-raw\`、`backups\merc-v8-20261227\raw\`；ODBC `backups\merc-equip-slotfix-20261227\`、`backups\merc-v8-20261227\odbc\`；V7 更早见 `MERC-V7-RELEASE.md` §6。回退前请备份 DB（BLOB 用 HEX/`--hex-blob`）并关闭客户端；`mode=3` 为 V8 后新增语义。

## 旧 V7 材料处理

`docs/RELEASE-V7.md` 已替换为 **superseded 归档说明**；`docs/images/merc-v7/`（18 媒体，含 V7 旧影子对照/多图/旧 UI）已从 `main` 移除；README/CHANGELOG 原 V7 大段已由 V9 段替换；GitHub Release **`merc-v7` 正文已更新为 superseded 说明**（不再展示旧错误影子/多图/旧 UI 图），指向 V9。旧 tag `merc-v7`（`1ccfc34`）历史仍可查。

## 配图清单（9 张，1 功能 1 图，1/3 实际像素）

| # | 文件（`docs/images/merc-v9/`） | 功能 | 源尺寸 → 发布尺寸 |
|---|---|---|---|
| 1 | `01-new-ui-three-windows-four-slots.png` | 新 UI 三窗同屏 + 玩家式四槽/左列 | 1280×720 → 427×240 |
| 2 | `02-equip-replace-ring.png` | 装备替换：饰1 9004→9006，旧装回背包 | 1280×720 → 427×240 |
| 3 | `03-class-restriction-red-frame.png` | 职业限制：法师帽→战士头槽红框+ghost× | 1280×720 → 427×240 |
| 4 | `04-default-follow-attack.png` | 默认跟随+攻击（GM OFF 自动迎战） | 1280×720 → 427×240 |
| 5 | `05-owner-only-self-notice.png` | 自见系统提示（仅自己 `[Merc]` 黄字） | 1280×720 → 427×240 |
| 6 | `06-class-design-keyposes.png` | 四职业设计造型关键姿态（8 向 raw） | 3440×790 → 1147×263 |
| 7 | `07-world-shadow-warrior.png` | 世界 Warrior 职业造型 + 右上贴脚影 | 1280×720 → 427×240 |
| 8 | `08-dead-state-new-layout.png` | 阵亡态（新四槽布局）→ REVIVE | 1280×720 → 427×240 |
| 9 | `09-four-class-equip-priest.png` | 四职业职业装备实装（祭司示例） | 1280×720 → 427×240 |

缩放：Pillow 12.3.0 / LANCZOS；逐张重解码校验；哈希/来源见 [docs/images/merc-v9/SHA256SUMS.txt](https://github.com/otkdl/dragonraja/blob/main/docs/images/merc-v9/SHA256SUMS.txt) 与 [SOURCES.md](https://github.com/otkdl/dragonraja/blob/main/docs/images/merc-v9/SOURCES.md)。6 为离线接触表（同 134 raw），其余 8 张为实机截图。旧 V7 图、旧 taunt 裸模图、旧 UI/840 大窗图、tooltip 遮挡过渡帧、QA 放大复核件均未使用。

## 证据 / 致谢

- 最终 QA：`D:\DragonRajaGM\docs\MERC-V9-FINAL-QA.md`；证据 `MERC-V9-FINAL-QA-evidence\`（live1 157 张 1280×720、run.log、DB 还原校验、复核件）。
- 构建/部署报告：`MERC-V8-DEPLOY.md`、`MERC-EQUIP-PLAYER-LAYOUT报告.md`、`MERC-UI-REF-IMPL报告.md`、`MERC-EQUIP报告.md`、`MERC-LOOK-ANIM报告.md`、`MERC-HUD-LEFT报告.md`、`MERC-SELF-NOTICE报告.md`、`MERC-TAUNT-DEPLOY.md`、`MERC-BUFF-MAGIC报告.md`、`MERC-DEFAULT-MODE报告.md`、`MERC-ANIM-NATIVE报告.md`、`MERC-ANIM-WARRIOR-DEPLOY.md`、`MERC-SHADOW-GROUND报告.md`。
- 发布收尾报告：`D:\DragonRajaGM\docs\MERC-V9-RELEASE.md`；配图证据 `MERC-V9-RELEASE-evidence\`。
- 致谢：V8/V9 各任务（task-150/152/154/155/156/157/158/160/162/166/167/168/170/171/172/173/174）执行者、最终 QA `merc-v9-qa`/`merc-v9-qa-2`、V7 及更早奠基（task-129/132/136/143/145/148 等）、以及 lead 的整合与裁定。

*未验项不写通过；以上口径与 `MERC-V9-FINAL-QA.md`、`docs/RELEASE-V9.md` 一致。*
