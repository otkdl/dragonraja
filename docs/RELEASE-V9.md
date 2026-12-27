# 佣兵系统 V9 发布说明 — 职业设计造型 8 向动画、玩家式四槽装备与职业限制、默认跟随+攻击

- 发布日期：2026-12-27（Asia/Shanghai）
- 来源分支：`feature/merc-ui-ref` **`5c603d7a56a304c1fbdb5b8b9cda3f7b651f01c0`**
- 合并：`main` **`2bc6628`**（`--no-ff`；父 `1ccfc34`（V7）× `5c603d7`；29 提交 / 222 文件 / +29,258 −516；无冲突、未手改功能代码）
- Tag：**`merc-v9`** · GitHub Release：<https://github.com/otkdl/dragonraja/releases/tag/merc-v9>
- 验证口径：**最终共享版 QA「有条件通过、0 阻断」**（`D:\DragonRajaGM\docs\MERC-V9-FINAL-QA.md`）；**不是完整回归通过**，未验项见 §5。
- 本发布收尾**未改功能、未部署、未动共享/DB/raw/客户端**；`feature/merc-ui-ref` 已在最终共享版部署并由独立 QA 验收。

> **配图硬规则**：**一个功能只一张图；全部按实际源像素 1/3 缩放**（1280×720 → 427×240；3440×790 → 1147×263），不裁剪、不放大、不多图。本说明 9 张图均为最终共享版证据或其同 134 raw 离线接触表；旧 V7 影子对照/多图/旧 UI/旧 taunt 裸模图**不再使用**。

## 0. 一句话结论

V9 把佣兵从 V7 的「旧文风 8 向小图 + 旧单帧动画 + 查看式装备槽 + 默认跟随」升级为：**四职业各自的设计造型 + 原生 8 向动画（134 raw）、玩家式四槽/左列新 UI、背包↔佣兵装备转移/替换/卸下与职业限制、默认「跟随+攻击」、左侧常驻 HUD、仅自己可见的 `[Merc]` 黄字提示、对佣兵施法、taunt 转火**，并把影子改为脚底右上的地面投影。最终共享版在 live1 实机验证了四槽 UI、四职业职业限制（本地红框 + 服务端兜底）、Warrior 装/卸/替换/点槽、四职业职业造型与职业装备、8 向实拍、默认跟随+攻击、自见提示与阵亡/复活（同构建 task-173）。

## 1. 最终共享版 / 部署 hash

| 项 | 值（QA 前 12:09 复核一致） |
|---|---|
| GM 客户端 | **`DF51046F288FD5516CFE8E7295E3312244E85AF87449A56C039FC813DC48307B`**，4,750,336 B |
| 普通客户端 | **`DF1B0809FE53BF355A4BFDFA4F3A44DC2708BC1B75B5DF1F43D87D781909BF31`**，4,524,032 B |
| ODBC MapServer | **`734B487B4ABB163340206066ECAFCA33A18AC008D7E07F7A530BC891992D2C68`** ×98/98 图（4 运行图：scholium `425844` / ma_in `440600` / scholium2 `449520` / k_sung2 `461916`） |
| raw | 共享 `D:\DragonRajaClient\data\gm_merc_*.rgba` = **146**（134 职业设计造型 + 12 bar/bar2/bust）；另 7 个 Santa raw 未动 |
| 构建 | 普通/GM 客户端来自 `feature/merc-ui-ref` `5c603d7`（task-173 增量 exe-only 部署；旧 `221BE367`/`AB7B12B7` 备份于 `D:\DragonRajaServer\backups\merc-ui-ref-task173-20261227\`） |
| DB | `dragonraja_total` 44 表；`mercenary` **3 行**（Warrior Lv21 active / Mage Lv1 归档 / Rogue Lv6 归档）；`chr_info` Rei 背包 10 件、玩家 equip 原样、佣兵 eq 全 0、sidecar 0 B、`chr_info2` 未变；QA 后已还原（见 QA §3） |
| 共享环境 | QA 结束后**无 `dragonraja*` 客户端**；4 图原 PID、5/5 peer；overlay / INI / DB schema 未改 |

> 部署/备份细节见 `D:\DragonRajaGM\docs\MERC-EQUIP-PLAYER-LAYOUT报告.md`、`MERC-UI-REF-IMPL报告.md`、`MERC-V8-DEPLOY.md`、`MERC-LOOK-ANIM报告.md`。本次 release 只做合并/文档/配图/推送/GitHub Release。

## 2. 合并范围（V8 + V9）

- `feature/merc-ui-ref` **`5c603d7`** 以 `--no-ff` 合入 `main` `1ccfc34`（V7）→ 合并提交 **`2bc6628`**；无冲突、未手改代码；合并后**功能/代码/raw 树与 `5c603d7` 逐字一致**（合并时仅保留 main 既有 V7 文档，随后由本次发布提交归档/重写，见 §7）。
- 源分支相对 main 的 29 个提交包含 V8 与 V9 全部内容：
  - **V8**：影子地面投影 `c9604f5`；原生帧动画 `34381ef`→`bd0d75b`（含 `6d39d96` wall-clock、`1c52337` 站姿规则、`08bd521` audit）；左侧 HUD `eb5f9e7`；自见提示 `4ec4728`；taunt `900b34a`/`f018c28`；对佣兵施法 `ac8cfb3`/`b59a773`；默认跟随+攻击 `ebb1ea0`/`17a1711`。
  - **V9**：装备协议/服务端 `51954d4`/`ead94a3`/`80f23db`（slot 1..8→0-based、DEF 用 `GetAR_or_DH`）；参考图新 UI `973f12d`/`0f51082`/`5c80838`（HUD、327×359 佣兵窗、8 槽、5 技能、模式条）；四职业设计造型 raw `dc5cbd2`/`8cd8ace`（134 raw）；玩家式四槽/左列 + 职业限制 `5c603d7`。
- 用户原有 3 个 ODBC 脏文件（`服务端/DBDemon/MySql.cpp`、`MySql.h`、`服务端/Library/Shared/MySqlOdbcConnection.h`）与 `artifacts/` **未提交、未暂存、未覆盖**；未 `git add -A`、未 stash。`origin`（FungCoder）未动；只推 `otkdl` 的 `main` 与 tag；**未 force push**。

## 3. 功能与配图（9 功能 = 9 图）

### 3.1 新 UI：状态/佣兵/物品三窗同屏 + 玩家式四槽/左列

![V9 新 UI：状态/佣兵/物品三窗同屏 + 玩家式四槽（主手/头/身/副手，左列饰品×2/项链/鞋）](images/merc-v9/01-new-ui-three-windows-four-slots.png)

- 佣兵窗 **327×359**，非模态，y=20 贴顶栏下；与物品窗 8px 间距；原生物品窗/状态窗未移动。机壳 `NewInventory.dat#0` + 自绘：2001 bust、HP/斗志/DEF/ATK、职业·装备 n/8、5 技能槽、4 模式图标、阵亡复活图标、完成按钮。
- **右四槽**：主手（左上）/ 头（右上）/ 身（中）/ 副手（右下）；**左列**：特殊物品×2、项链、鞋；与玩家装备栏一致；`kMercSlotLocal[8]` 同时驱动绘制、hover、拖拽绿/红框、ghost、点槽卸下（wire/eq 映射未变）。
- 佣兵窗打开时左侧 HUD 隐藏；仅开物品窗时 HUD 仍在；三窗同屏不重叠、顶栏完整。
- 证据：`B02-three-windows.png`（live1 11:55:40）；窗口几何数值/边界沿用 task-171/173（本轮未重测）。

### 3.2 给佣兵装备 / 替换 / 卸下 / 防复制

![装备替换：饰1 9004→9006，旧装自动回背包（装备 2/8）](images/merc-v9/02-equip-replace-ring.png)

- 三个入口：**拖拽背包→合法槽**（绿框）、**点选物品→点槽**、**Shift+右键**自动槽；点佣兵槽/拖回背包卸下；已占槽替换时旧装备自动回背包；装备/卸下写 `inventory`+`eq` 原子 SQL，并刷新 HP/DEF/ATK/重量/装备数；单在途去重、不在本地扣物、等 `OK` 后 `DETAIL/PLAYER` 刷新（防复制）。
- 已验（live1 + task-173）：8317 战士甲→身（HP 790→1490、DEF 27→77）；6002 短剑→主手（ATK 51→71）；饰1 **9004→9006 替换**（旧装回背包、自见同文）；点主手/饰1 槽卸下；四职业各自身/头卸下成功；DB 每步读回一致，最终无复制/无丢失。
- 未验：拖到指定背包格卸下（task-171 旧构建已验）、72/72 满包、等级/绑定/性别等其他限制、限时/强化 ItemAttr 的 sidecar 回写（全程 0 字节）、普通 exe 实机。

### 3.3 职业限制（本地红框 + 服务端兜底）

![职业限制：法师帽拖向战士头槽→红框+ghost×，提示不适用；不发包、DB 不变](images/merc-v9/03-class-restriction-red-frame.png)

- 本地 `MercItemClassAllowed` 读 `CItem` 职业标志（Warrior→Warrior、Mage→Wizard、Priest→Cleric、Rogue→Thief）；不符时合法槽不亮绿、hover 槽红框+ghost×、提示「× <物品> 不适用于<职业>佣兵（职业限定）」，**松手不发包**（audit Δ0、DB 不变）；点选/双击同样本地拒。Shift+右键绕过本地 → 服务端 `MERC_PLAYER_EQUIP_DENY … reason=class` 兜底拒绝、DB 不变。
- 已验：8309 法师帽→战士头槽（本地红框，`704`）；8304 盗贼皮甲→战士（本地 + Shift+右键服务端拒绝 `D15b`）；Mage 8305 拒；Rogue 8310 拒；Priest 8304 拒。合法职业装：Warrior 8317/8316、Mage 8308/8309、Rogue 8304/8305、Priest 8310/8314 均装入正确槽位。
- 未验：**职业限定武器**（DB 无 `Need3_lv≤21` 的职业限定武器）；等级绑定/性别/其他限制；服务端兜底文案使用英文职业名（非阻断观察）。

### 3.4 默认「跟随+攻击」

![默认「跟随+攻击」：GM OFF 后佣兵自动迎战（本轮 exp +213）](images/merc-v9/04-default-follow-attack.png)

- 新雇/缺省模式 `mode=3`「跟随+攻击」（UI 交叉剑金高亮）；优先级策略：受击/仇恨/目标优先级下自动迎战，佣兵命中会重定向目标；GM OFF 后佣兵在主人旁自动打怪。
- live1：`exp 1478→1691`（+213）、`hp 788→8`（未死，state=active、mode=3）；audit 有 `MERC_SKILL … Taunt targets=1→2`；`A02-world-gm-off.png` 可见佣兵+主人+上方怪物血条。`D09b`/`E-priest-08` 等也可见交叉剑默认高亮。
- 未验：四模式 UI 切换实机、新雇默认/旧档保留（本轮）；模式切换持久化；`task-167` 为旧构建部分验证。

### 3.5 自见系统提示（仅自己可见的 `[Merc]` 黄字）

![自见系统提示：仅自己可见的左上黄色 Merc 系统行](images/merc-v9/05-owner-only-self-notice.png)

- 佣兵状态/技能提示改走 `CHATTYPE_MERC_SYSTEM(15)`，仅 owner 收到；世界左上黄色 `[Merc] …`，无玩家名、无头顶气泡、不写聊天记录；本地 `/merc` 命令回声抑制。
- live1：`E-mage-11-world-closed.png` 5 行纯黄字；`D05/D09b/704/711/717/718`、`E-mage-01-ui` 等均有；无弹窗、画面可继续操作。
- 未验：另一连接不可见/收包审计（沿用 task-154 静态/协议证明 + 本轮单客户端截图）；聊天记录 0 写入未逐项核查。

### 3.6 四职业设计造型 + 原生 8 向动画

![四职业设计造型关键姿态：Warrior/Mage/Priest/Rogue × idle/battle/attack × 4 视角（8 向 raw 离线接触表）](images/merc-v9/06-class-design-keyposes.png)

- 恢复 V4–V7 的四职业设计造型：**战士**铠甲+红披风+剑、**法师**法袍+蓝宝石法杖、**祭司**礼服+绿兜帽+金杖、**盗贼**皮甲+双刃；**8 向原画全保留**。134 张 raw = 4 职业 × 8 向 × 原生动画槽（idle3/walk6/battle_walk6/battle3/run6/attack 3–4/hurt2/die4），另 12 张 bar/bar2/bust 未改（合计 146）。
- 原生 tick 66.67ms（15fps）wall-clock；`idle` 3 姿态呼吸（头 +7/+13 raw，脚/影不动）；`run` 6 相位跑姿并镜像主人跑动节奏；`Follow/Hold/Stop` 随主人和平/战斗/PK 姿态、`Attack` 恒战斗；装备**不改外观**（按职业选 raw）。
- 实机（最终 134 raw）：四职业世界造型均看到（Warrior/Mage/Rogue/Priest）；Mage/Rogue/Priest 各 8 向×3 帧 + dir-end 共 75 张（`E-*-dir-*`，未逐向量测）；Warrior 8 向为离线 raw 校验 + 实机正面/侧向跑动；battle 待机、Follow idle、walk/run 实机可见（task-172 同 raw + live1）。
- 未验/限制：**Warrior attack 挥击 / hurt / battle_walk 实机**（仅离线 GIF/raw）；8 向实际转角/脚底锚点逐向量测未做；walk/battle_walk/battle 中间相位与 attack 蓄力/收势为确定性上身 warp（非独立 AI 原画）；旧设计 raw 固有 13 条离群 NOTE（脚底/拖尾/旧 192 cell 宽武器裁切）；`Hold` 模式下引擎整屏不重绘（非佣兵代码）导致 idle 动态只在 Follow 证明。

### 3.7 影子：脚底右上的当前帧地面投影

![世界 Warrior 职业造型 + 脚底右上贴脚影（当前帧地面投影）](images/merc-v9/07-world-shadow-warrior.png)

- V8 起 `BlendGroundShadow`：以当前帧轮廓从脚底投射到地面，固定右上光向、脚底为根、原生 50% 暗化、early pass；按各 state cell 几何（192/256/384 宽）适配；**不再使用 V7 的「轮廓平移 +24,+10」影子**。V7 旧影子对照/多图不再作为当前说明。
- live1 world 截图（`E-warrior-00`、D/E 段）及 `zoom-*-world` 复核可见脚下右侧暗影；暗草地上偏淡。本轮只做目视，无像素量测；8 向影子未逐向量测。

### 3.8 阵亡 → 复活

![阵亡态（新四槽布局）：HP 0/790、阵亡印章、技能压暗、仅复活图标；同构建 REVIVE 已验](images/merc-v9/08-dead-state-new-layout.png)

- 阵亡态：HP 0/790、佣兵窗「阵亡」印章、技能压暗、模式灰、仅 24×24 复活图标、世界倒地保留尸体；自见 `[Merc] Merc-Warrior died. Go to the hospital NPC and use /merc revive.`；`REVIVE` 后 HP 790/790、站起恢复 Warrior 造型（`718-after-revive.png`，同构建 task-173 11:38）。
- live1 未重测（沿用同构建 task-173）；**医院 NPC 旁真实点击复活成功路径未验**——阵亡/复活用管理口 `KILL`/`REVIVE force` 驱动，远处点击按设计以 `too far from hospital NPC` 拒绝。

### 3.9 四职业职业装备实装（以祭司为例）

![四职业职业装备实装（祭司示例）：8310 长袍 + 8314 圣帽，装备 2/8、DEF 63](images/merc-v9/09-four-class-equip-priest.png)

- 四职业职业限定装备实装（均 2/8、HP/DEF 刷新）：**Priest** 8310 长袍 + 8314 圣帽（DEF 63、HP 1150/1150，本图）；**Mage** 8308 长袍 + 8309 法帽（DEF 62、HP 1535/1540）；**Rogue** 8304 皮甲 + 8305 帽（DEF 65、HP 1700/1700）；**Warrior** 8317 甲 + 8316 盔（DEF 77/97、HP 1490/2181 量级）。
- 遵循「一个功能只一张图」，仅以 Priest 一张代表四职业职业装实装；Mage/Rogue/Warrior 图在 QA 证据目录，不重复入 README/Release。

### 3.10 其他已合入 / 已验（不另配图，避免同功能多图）

- **左侧常驻 HUD**：152×42 @ (8,351)：2001 脸 + 红 HP 条 + 职业色斗志条 + `/merc help`；点头像开佣兵窗；佣兵窗/状态窗打开时隐藏；700ms DETAIL 轮询；HP 400/790→790/790 实机刷新；阵亡灰脸（task-171/173/174）。
- **taunt**：AoE 6 格/8 目标/8s 强制转火锁，AI `FindTarget` 遵守；支持旧客户端 AI 新手怪（pat 250/290，ChairNum=0）的服务端追击/攻击驱动；怪物反击编码 NPC 攻击者 +10000、佣兵命中重定向。live1 audit 有 `MERC_SKILL … Taunt targets=1→2` 与 exp/HP 变化作间接旁证；**7–8 群/290 专项、Cow 目标 id=佣兵逐帧截图、GM ON 负对照本轮未验**（旧构建 taunt 图已排除，不作发布图）。
- **对佣兵施法**：玩家可对佣兵施放恢复/保护/辅助魔法（HP/保护/诅咒/短防/加速状态）；仅历史验证到「选中佣兵为目标」（task-157）；**最终版实际加血/Protection 生效过期未实机验**。
- **GM 面板 / F9 / 顶栏**：live1 经 F9 唤出 M2.1 面板→点击关闭 GM 模式成功（`B03`/`C00`，手形光标略遮开关回执字）；GM ON 负对照、跨图、快捷 143,45、自动替换、F10/overlay 操作未在本轮复验（只读哈希/mtime 未变）。
- **5 技能 / 精力 / 模式条 / 阵亡复活图标 / 装备槽 tooltip / 战斗快捷** 等 UI 元素见 `B02`/`D09b`/`704`/`717` 及 QA §1。

## 4. 修复 / 变更摘要

1. **影子**：V7 的当前帧轮廓平移贴脚 → V8 脚底右上地面投影（`BlendGroundShadow`，适配 192/256/384 宽 state cell；mask 加宽 144×96）。
2. **动画**：修复 Warrior battle 待机静态 / `nCurrentFrame` 回绕重置 tick 时钟（改 66.67ms wall-clock，`6d39d96`）；`run` 真正播放（镜像主人跑姿 + catch-up）；attack 3/4 槽 tick 表按设计版 attack1→挥击→收势（`dc5cbd2`）；站姿规则（Follow/Hold/Stop 随主人、Attack 恒战斗，`1c52337`）。
3. **装备**：协议 wire `slot=1..8` → 0-based `eq[0..7]`（`ead94a3`）；DEF 改 `GetAR_or_DH`（玩家护甲 AC，`80f23db`）；装备/替换/卸下原子 SQL 与 HP/DEF/ATK 刷新；eq2 副手/盾 ↔ eq4 铠甲在 UI 位置上按参考图与用户反馈交换（`0f51082`，数据/协议不变）；防复制/单在途去重。
4. **职业限制**：客户端本地 `CItem` 职业标志红框+提示（不发包）+ 服务端 `reason=class` 兜底（`5c603d7`/`MercEquipValidateItem`）。
5. **默认模式**：`mode=3` 跟随+攻击 + 优先级策略（`ebb1ea0`/`17a1711`）；UI 文案/几何适配（提示不溢出）。
6. **taunt**：AoE 6 格/8 目标/8s 强制目标锁 + AI 遵守 + 旧 AI 怪支持 + 反击/重定向（`900b34a`/`f018c28`）。
7. **自见提示**：`CHATTYPE_MERC_SYSTEM(15)` 仅 owner；本地 `/merc` 回声抑制（`4ec4728`）。
8. **对佣兵施法**：`ac8cfb3` + `b59a773` 观测日志。
9. **HUD**：左侧 152×42 常驻 + 点头像开窗 + 700ms HP 刷新（`eb5f9e7`）。
10. **职业设计造型**：134 张设计 raw 重排进原生动画槽（`dc5cbd2`/`8cd8ace`），保留 8 向原画与旧设计画风；装备不换外观。

## 5. 验证口径：已验 / 未验 / 已知限制

### 5.1 已验（最终共享版 live1 + 同构建 task-173）

- 新 UI 三窗同屏（`B02`）、玩家式四槽/左列、HUD 隐藏、原生物品窗/状态窗未动、顶栏完整。
- 职业限制四职业：Warrior 8317/8316 可装；8309→战士头槽本地红框、8304→Shift+右键服务端拒；Mage 8305 拒/8308+8309 装；Rogue 8310 拒/8304+8305 装；Priest 8304 拒/8310+8314 装；均 audit/DB 一致。
- 装备：拖拽、点选→点槽、Shift+右键、点槽卸下、已占槽替换、四职业身/头卸下；无复制/无丢失；DB 逐步读回并最终还原。
- 四职业世界设计造型；Mage/Rogue/Priest 8 向实拍（75 张）；Warrior 正面/侧向跑动；battle 待机/Follow idle/walk/run 实机动态；影子贴脚目视；默认跟随+攻击（exp +213、hp 788→8、mode=3、Taunt audit）；自见提示；阵亡/REVIVE（同构建 task-173）；F9 GM 面板开关（B03/C00）。
- QA 数据还原：`mercenary` 3 行、`chr_info` 全 95 非 BLOB 列与 pre 一致、inventory/equip BLOB 逐字节一致、无复制、sidecar 0 B、`chr_info2` 未变、无客户端残留（详见 QA §3）。

### 5.2 未验 / 部分验（不写“通过”）

| 项 | 状态 | 说明 |
|---|---|---|
| Buff/Heal 对佣兵实际加血 / Protection 生效过期 | **未验（最终版）** | 仅历史证实可选中佣兵为目标；最终版未实际施放 |
| taunt 最终版专项转火（自然 Cow pat250）/ 7–8 群 / 290 怪 / GM ON 负对照 | **部分/未专项复测** | live1 有 Taunt audit 与 HP/exp 间接旁证；无逐帧截图；旧构建 taunt 图不作发布图 |
| Warrior attack 挥击 / hurt / battle_walk 实机 | **未验（仅离线）** | 离线 raw/GIF 全量；live1 未拍到 |
| 8 向朝向/脚底锚点逐向量测 | 未做 | 75 张实拍 + 联系表目视 |
| 模式切换 UI 实机、新雇默认、旧档保留 | 未验（本轮） | live1 仅 admin `MODE follow` 成功 + 默认 attack；task-167 旧构建部分 |
| 72/72 满包、拖到指定空格卸下、等级/绑定等其他穿戴限制 | 未验（本轮） | 规则/DB 离线测试覆盖；本轮未实机 |
| 普通 exe（DF1B0809）实机 | 未验（本轮） | 构建 hash 一致，未单独启动；历史普通构建三窗为旧 exe |
| 跨图/过图、快捷 143,45、自动替换、F10/overlay 操作 | 未验（本轮） | 只读确认 exe/raw/ODBC/overlay 未变 |
| 自见提示「他人不可见」双连接/收包 | 未验（本轮） | 单客户端截图 + task-154 静态/协议证明 |
| 职业限定武器 | 未验 | DB 无 `Need3_lv≤21` 职业限定武器 |
| 多佣兵/并发/自动替换 | 未验 | 单 active 测试 |
| 阵亡态 live1 重测 | 未重测 | 同构建 task-173 已验（717/718） |
| 医院 NPC 旁真实点击复活成功路径 | 未验 | 管理口 `REVIVE force`；远处点击按设计拒绝 |
| 8 向影子、亮处/白天影子、Hold 下 idle | 未验/受限 | 暗草影子偏淡；Hold+静止整屏不重绘（引擎行为，非佣兵代码） |
| 多客户端并发/双击竞态/防复制压测 | 未做 | 单在途去重为代码+设计；本轮无压测 |

### 5.3 已知限制 / 非阻断观察

1. 服务端兜底拒绝文案用英文职业名（`该装备不适用于Warrior佣兵（职业限制）。`），本地 UI 为中文职业名；建议后续统一（非阻断）。
2. 世界左上 `[公告事项]` 与自见黄字/状态窗在部分镜头视觉重叠（既有 HUD 叠放，不影响操作）。
3. 阵亡印章与「斗志 100/100」轻微重叠；阵亡后 `g_status` 旧消息优先于默认提示的轻微文案问题（task-171 已记录）。
4. 装备不改外观是设计边界（造型按职业选 raw）。
5. 旧职业设计 raw 固有 13 条离群 NOTE（少数方向脚底/拖尾超旧锚点；旧 192 cell 宽武器裁切无法恢复）。
6. walk/battle_walk/battle 中间相位、attack 蓄力/收势为确定性 warp，不是新 AI 原画；如需每帧独立重绘需另生成。
7. 80 个旧名 raw 中 68 个旧名删除、12 个同名覆盖；旧 `gm_merc` 单帧 raw 已废弃；新 134 原生态 raw 为主。
8. `mercenary-schema.sql` 新库 `mode` 默认值 0→3（已有库无需迁移，服务端显式写 mode；旧行不被脚本改写）。
9. V9 是「V8 + V9 全部」的最终功能版本；旧 V7 影子/多图说明已归档 superseded（§7）。

## 6. 安装 / 更新 / 回滚

### 6.1 更新（V9 最终共享版）

1. **客户端（exe-only 即可）**：
   - GM：`dragonraja-gm.exe` = `DF51046F…`；普通：`dragonraja.exe` = `DF1B0809…`；先备份旧 exe（`backups\merc-ui-ref-task173-20261227\` 有旧 `221BE367`/`AB7B12B7`）。
   - 客户端须与 **146 张 `gm_merc_*.rgba`** 配套（134 设计造型 + 12 bar/bar2/bust）；若从 V7 或更早升级，必须同步更新 raw（旧 raw 名不兼容）。raw 源在仓库 `服务端/Client/Debug/gm_merc_*.rgba`。
2. **服务端（ODBC 版）**：98 图 `MapServer.exe` = **`734B487B…`**（1,999,360 B）；4 运行图按 peer 顺序重启；DB schema 仍 44 表（已有库无需迁移；新库使用更新后的 `mercenary-schema.sql`，`mode` 默认 3）；`mercenary.ini`（`388E5923…`）沿用；DB 备份 `backups\merc-v8-20261227\db\` 等。
3. **验证**：登录后应见左侧 152×42 HUD、新 327×359 佣兵窗四槽/左列、四职业设计造型与 8 向动画、脚底右上影子、默认交叉剑高亮；`/merc help` 可见自见黄字。E2E 与部署步骤参考 `MERC-EQUIP-PLAYER-LAYOUT报告.md`、`MERC-UI-REF-IMPL报告.md`、`MERC-V8-DEPLOY.md`、`MERC-LOOK-ANIM报告.md`。

### 6.2 回滚

- **Git**：合并后推送前可用本地备份分支 `backup/main-pre-v9-1ccfc34`（`1ccfc34`）重置；已推送后**不改历史**：`git revert -m 1 2bc6628` 生成回退提交再正常 push（`merc-v9` tag/Release 可保留或另删）。未 force。
- **运行时**（本次未部署/未触发，整链回滚未在本轮复测）：
  - 客户端：还原旧 exe（如 `D:\DragonRajaServer\backups\merc-ui-ref-task173-20261227\` 的 `221BE367`/`AB7B12B7`；更早 V8 前：`backups\merc-v8-20261227\client\` 的 `ED6AE79D`/`5B44B384`）。
  - raw：`docs\MERC-LOOK-ANIM-evidence\backup-shared\`（look-anim 部署前 146 raw）、`backup-naked-raw\`（V8/V9 裸模 146 raw）；更早 87 raw 在 `backups\merc-v8-20261227\raw\`。
  - 服务端：`backups\merc-equip-slotfix-20261227\`（slot bug 修复前 `1FF5A42E`）等各阶段备份；回滚到 V8 前用 `backups\merc-v8-20261227\odbc\`（`CAE9B15C`/`64D9703A`）。V7 更早备份见 `MERC-V7-RELEASE.md` §6 / `backups\merc-v7-20261226\`。
  - 回退前请先备份 DB（`mercenary` 行 3 条 + `chr_info` BLOB 用 HEX/--hex-blob）并关闭客户端；`mode=3` 为 V8 后新增语义，回退到更早服务端前请确认旧行 `mode` 可接受。**本次 release 未连接 DB、未改共享、未执行回滚。**

## 7. 旧 V7 材料处理

- `docs/RELEASE-V7.md`：已替换为 **superseded 归档说明**，指向 V9；不再含旧图/旧口径。
- `docs/images/merc-v7/`（18 媒体 + SHA256SUMS，16 实机图/拼图 + 2 GIF，含 V7 旧影子对照/多图/旧 UI）：**已从 `main` 移除**，README/CHANGELOG/RELEASE-V9 不再引用；旧 tag `merc-v7`（`1ccfc34`）历史仍可查。
- README 原 V7 大段（8 图）与 CHANGELOG 原 V7 段（4 图）已由 V9 段替换，不再展示旧影子/多图；历史版本通过 tag / GitHub Release `merc-v7` 查阅。
- GitHub Release **`merc-v7` 正文已更新为 superseded 说明**（不再展示旧错误影子/多图/旧 UI 图），指向 V9；旧 Release URL 保留。
- 本次 9 张 V9 图均为最终共享版素材；**未使用**旧 V7 图、旧 taunt 裸模图、旧 UI/旧 840 大窗图、带 tooltip 遮挡的过渡帧、QA 放大复核件。

## 8. 配图清单（9 张，1 功能 1 图，1/3 实际像素）

| # | 文件（`docs/images/merc-v9/`） | 功能 | 源 | 源 → 发布尺寸 |
|---|---|---|---|---|
| 1 | `01-new-ui-three-windows-four-slots.png` | 新 UI 三窗同屏 + 玩家式四槽/左列 | `live1/screens/B02-three-windows.png` | 1280×720 → 427×240 |
| 2 | `02-equip-replace-ring.png` | 装备替换：饰1 9004→9006，旧装回背包 | `live1/screens/D09b-ring-replaced-clean.png` | 1280×720 → 427×240 |
| 3 | `03-class-restriction-red-frame.png` | 职业限制：法师帽→战士头槽红框+ghost× | `MERC-EQUIP-PLAYER-LAYOUT-evidence/screens/704-wizard-hat-mid.png` | 1280×720 → 427×240 |
| 4 | `04-default-follow-attack.png` | 默认跟随+攻击（GM OFF 自动迎战） | `live1/screens/A02-world-gm-off.png` | 1280×720 → 427×240 |
| 5 | `05-owner-only-self-notice.png` | 自见系统提示（仅自己 `[Merc]` 黄字） | `live1/screens/E-mage-11-world-closed.png` | 1280×720 → 427×240 |
| 6 | `06-class-design-keyposes.png` | 四职业设计造型关键姿态（8 向 raw） | `MERC-LOOK-ANIM-evidence/montage_4class_keyposes.png` | 3440×790 → 1147×263 |
| 7 | `07-world-shadow-warrior.png` | 世界 Warrior 职业造型 + 右上贴脚影 | `live1/screens/E-warrior-00-restored-world.png` | 1280×720 → 427×240 |
| 8 | `08-dead-state-new-layout.png` | 阵亡态（新四槽布局）→ REVIVE | `MERC-EQUIP-PLAYER-LAYOUT-evidence/screens/717-dead-newlayout.png` | 1280×720 → 427×240 |
| 9 | `09-four-class-equip-priest.png` | 四职业职业装备实装（祭司示例） | `live1/screens/E-priest-08-equipped-clean.png` | 1280×720 → 427×240 |

- 缩放：Pillow 12.3.0 / LANCZOS；逐张重解码校验；比例 0.333 ~ 0.334；哈希/来源见 `docs/images/merc-v9/SHA256SUMS.txt`、`docs/images/merc-v9/SOURCES.md`。
- 原图 1280×720 保留在 `D:\DragonRajaGM\docs\MERC-V9-FINAL-QA-evidence\` 与 `MERC-EQUIP-PLAYER-LAYOUT-evidence\`（**不复制进仓库、不作 README 引用**）。
- 6 为离线接触表（同 134 raw 的 `montage_4class_keyposes.png`），其余 8 张为实机截图。

## 9. 证据索引 / 致谢

- 最终 QA：`D:\DragonRajaGM\docs\MERC-V9-FINAL-QA.md`；证据 `MERC-V9-FINAL-QA-evidence\`（live1 157 张 1280×720、run.log、DB 还原校验、`raw/zoom-*` 复核件）。
- 构建/部署/实机报告：`MERC-V8-DEPLOY.md`、`MERC-EQUIP-PLAYER-LAYOUT报告.md`（task-173 四槽/职业限制/阵亡）、`MERC-UI-REF-IMPL报告.md`（task-171 新 UI/拖拽）、`MERC-EQUIP报告.md`（task-170 装备/协议）、`MERC-LOOK-ANIM报告.md`（task-172 134 raw）、`MERC-HUD-LEFT报告.md`、`MERC-SELF-NOTICE报告.md`、`MERC-TAUNT-DEPLOY.md`、`MERC-BUFF-MAGIC报告.md`、`MERC-DEFAULT-MODE报告.md`、`MERC-ANIM-NATIVE报告.md`/`MERC-ANIM-NATIVE-AUDIT.md`、`MERC-ANIM-WARRIOR-DEPLOY.md`、`MERC-SHADOW-GROUND报告.md`。
- 发布收尾报告：`D:\DragonRajaGM\docs\MERC-V9-RELEASE.md`；配图证据 `MERC-V9-RELEASE-evidence\`（脚本/清单/哈希）。
- 致谢：V8/V9 各任务（task-150/152/154/155/156/157/158/160/162/166/167/168/170/171/172/173/174）执行者、最终 QA `merc-v9-qa`/`merc-v9-qa-2`、V7 及更早奠基（task-129/132/136/143/145/148 等）、以及 lead 的整合与裁定。

*本发布说明以最终共享版与 QA 证据为准；未验项不写通过，观测/限制如实列于 §5。*
