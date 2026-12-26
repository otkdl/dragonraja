# MERC-ANIM-NATIVE-AUDIT — 原生玩家 AniTable 帧表审计与佣兵帧实现对照（task-152）

日期：2026-12-26（Asia/Shanghai）｜执行：merc-anim-native（素材/代码/初版构建）→ merc-anim-native-2（接收、复核、姿态规则、审计/报告、最终构建）
分支：`feature/merc-anim-native`，worktree `D:\Dragonraja-worktrees\merc-anim-native`（基于 V7 `927adb1`）
代码提交：`34381ef`（原生帧逐 tick 播放 + 134 raw，WIP 交接）→ **`1c523373319bad1740e3c2e4e62a00d9b6000eab`**（owner 姿态规则 + 自动 DETAIL 取模式 + 离线校验；最终构建源）。文档-only 提交在此之后，不改 exe。

> **结论（一句话）**：佣兵动画已从 V7 的“1–2 帧/自造 warp/固定 2 帧交替”彻底改为**原生玩家帧本体（001000/000000）+ 职业配色**逐帧播放：8 状态 × 8 向 × 4 职业 = **134 张新 raw**，每 tick 严格按 `001/000AniTable.bin`（男）/`000AniTable.bin`（女）的 `cFrames` 序列与 66.67 ms/tick 时钟；无重绘、无 warp、无自造 bob、无改时序。idle 脚底基线原生 **0.00 px（全 8 向、4 职业）**；walk/run 为原生自然步态；attack/hurt/die 为原生起手/受击/倒地全程。

---

## 1. 原生数据源（只读）

| 项 | 路径 / 证据 |
|---|---|
| 默认玩家素体（男） | `D:\DragonRajaClient\Char\001000.spr` — 8 向 × 75 帧，RGB565 RLE |
| 默认玩家素体（女） | `D:\DragonRajaClient\Char\000000.spr` — 8 向 × 75 帧 |
| 玩家动作表（男） | `D:\DragonRajaClient\char\001AniTable.bin` — 26 actions；文件头 21 B（20×0xCC + checksum），每条 record 404 B（`nCount`@0，`cFrame[0..39]`@4） |
| 玩家动作表（女） | `D:\DragonRajaClient\char\000AniTable.bin` — 26 actions，同构 |
| 佣兵 sprite 表 | `081/083/084/085AniTable.bin`：24 records（0-based `cFrame`），**不是**玩家表，仅驱动 wire 动作计数；`MercenaryManager.cpp:133` `kClassSprNo={1,81,84,85,83}` → 战 081 / 法 084 / 祭 085 / 贼 083 |
| 帧号 → 姿态元数据审计 | `D:\DragonRajaGM\tools\character-template\dragonraja-template\state_audit.json`（26 action × nCount/cFrames/distinct/loop，任务前序已产出） |
| 佣兵 wire 动作语义 | `network.cpp:1596-1599`：NPC 入图 `nCurrentAction=MON1_NONE`、`basicAction=MON1_NONE`、`basicWalk=MON1_BATTLE_WALK`、`animationType=ANIMATION_TYPE_MON1` |
| 动作枚举 | `mytypes.h:306-334` `ACTION_*`（0..25）；`mytypes.h:336-350` `MON1_*`（0..10） |
| 每 tick 名义时长 | `char.cpp:2759`：`nCount / 15.0` 秒 → **66.67 ms/tick**（15 fps 口径） |
| 实际主循环 | `FrameMgr.h:16` `FRAME_DELAY = 60`（ms）；`char.cpp:3711` / `char.cpp:4118` 每主循环 `nCurrentFrame++`（见 §9 残余：60 vs 66.67 ms） |

## 2. 原生玩家动作帧表（task-152 用到的动作；cFrames 逐字来自 `*AniTable.bin`）

`ticks = nCount`；`ms = ticks × 66.667`；cFrames 1-based 帧号（= SPR 帧索引）。

| action | 名称 | nCount/ticks | cFrames（tick 0→N-1） | 不同帧 | 时长 | 循环 | 佣兵用途 |
|---:|---|---:|---|---|---:|---|---|
| 0 | idle | 16 | `1,1,1,1, 2,2,2,2, 3,3,3,3, 2,2,2,2` | 1,2,3 | 1067 ms | loop | idle（和平 base） |
| 1 | walk | 12 | `4,4,5,5,6,6,7,7,8,8,9,9` | 4–9 | 800 ms | loop | 和平行走 |
| 2 | battle_walk | 12 | `10,10,11,11,12,12,13,13,14,14,15,15` | 10–15 | 800 ms | loop | 战斗/PK/攻击模式行走 |
| 3 | battle | 12 | `16,16,16,17,17,17,18,18,18,17,17,17` | 16,17,18 | 800 ms | loop | 战斗/PK/攻击模式待机 base |
| 4 | attack_sword1 | 8 | `19,19,19,21,22,22,22,22` | 19,21,22 | 533 ms | once | **战士**攻击（大剑近战） |
| 5 | attack_sword2 | 8 | `19,21,22,22,23,24,25,26` | 19,21–26 | 533 ms | once | 未用（二连击式；见 §4） |
| 6 | attack_bong_down | 8 | `27,27,28,28,28,29,30,30` | 27–30 | 533 ms | once | **法师/祭司**攻击（法杖/圣杖） |
| 9 | attack_pensword2 | 男 15 / 女 9 | 男：全 0；女：`38×9` | 单姿态 | — | once | 未用（女表仅单帧占位） |
| 10 | attack_pensing1 | 男 8 / 女 10 | 男：`27,27,28,28,28,29,30,30`；女：`39×4,40×5,4` | 女含行走帧 4 | — | once | 未用（女表尾帧 `4` 是 walk 帧，非干净攻击序列） |
| 11 | attack_pensing2 | 8（男女同长） | **女：`41,41,41,41,41,42,40,40`**；男：`38,38,38,39,40,40,40,39` | 女 3 帧 | 533 ms | once | **盗贼**攻击（双匕；女素体） |
| 12 | run | 12 | `44,44,45,45,46,46,47,47,48,48,49,49` | 44–49 | 800 ms | loop | run（ACTION_RUN；见 §8 残余） |
| 13 | attacked/hurt | 6 | `51,50,50,50,51,51` | 51,50 | 400 ms | once | hurt（受击） |
| 14 | die（男） | 18 | `53,53,51,51,51,50,50, 52×11` | 53,51,50,52 | 1200 ms | once（末帧保持） | 战士/法师死亡 |
| 14 | die（女） | 14 | `24,24,24,24,51,51,51,50,50,50,50,52,52,52` | 24,51,50,52 | 933 ms | once（末帧保持） | 祭司/盗贼死亡 |
| 17 | sitdown | 9 | `56×9` | 56 | — | loop | bar 仍用旧独立美术（未改） |
| 15/16/23 | magic_before / casting / casting2 | 8 / 5(男)·15(女) / 9(男)·6(女) | `53×4,54×4` / `55×…` / `42…43` | — | — | — | **未接入**（佣兵 NPC 攻击 wire 走 MON1_BATTLE_ATTACK=4，不播 magic 动作；后续若需施法可加） |

> 完整 26 action 数据见 `state_audit.json`；本表只列 task-152 采用 / 对照 / 明确不用的动作。

## 3. 佣兵 wire 动作（MON1）→ 视觉状态映射（修复点）

佣兵是 **NPC**（`SPRITETYPE_NPC/MONSTER`，`animationType=ANIMATION_TYPE_MON1`）。`nCurrentAction` 是 `MON1_*` 数值，与玩家 `ACTION_*` 数值**部分重叠但语义不同**：

| 触发路径（源码） | wire 值 | MON1 语义 | V7 旧代码（927adb1） | task-152 新代码 |
|---|---:|---|---|---|
| `char.cpp:4250-4259 CharDoAni_Moving`：MON1 恒用 `basicWalk` | 1 | `MON1_BATTLE_WALK` | 当玩家 walk；`[walk,idle,walk,idle]` | `ST_WALK`(和平) / `ST_BATTLE_WALK`(战斗/PK/攻击模式)；12 ticks 全帧 |
| `BattleMgr.cpp:1074` / `2853`：`CharDoAni(..., MON1_ATTACKED)`；`char.cpp:5157-5161` | **2** | `MON1_ATTACKED` | **误当 walk**（2 == `ACTION_BATTLE_WALK_OWNHAND`）；hurt 永不触发 | **`ST_HURT`**（`action==2 && animationType==ANIM_TYPE_MON1`）；6 ticks `51,50,50,50,51,51` |
| `BattleMgr.cpp:2876` / `CharDoAni(..., MON1_DIE)`；`char.cpp:5171-5183 DieAction` | 3 | `MON1_DIE` | 4 相位 `cf*4/nCount` | `ST_DIE` 原生完整 tick 表（男 18 / 女 14）；末帧保持；REVIVE/REMOVE 恢复 |
| `char.cpp:4914-4928 AttackAction`：MON1 恒返回 `MON1_BATTLE_ATTACK` | 4 | `MON1_BATTLE_ATTACK` | 2 相（windup/strike） | `ST_ATTACK` 8 ticks 职业原生攻击序列 |
| 施法/技能（MON1） | 5 | `MON1_BATTLE_MAGIC` | 2 相 | `ST_ATTACK`（`IsAttackAction` 含 5） |
| `char.cpp:3711/4118` 主循环 `nCurrentFrame++` | — | — | 相位由 `cf*4/nCount` 等比例 | 66.67 ms 时钟；`cf` 变化用于同动作重触发检测；不按佣兵表 nCount 映射 |
| 玩家路径（非 MON1，防御性保留） | 12 / 13 / 14 | `ACTION_RUN` / `ACTION_ATTACKED` / `ACTION_DIE` | 已映射 | `run` / `hurt` / `die` 同表 |

- 攻击：`AttackAction()`（`char.cpp:4914`）对 `ANIMATION_TYPE_MON1` **恒返回 `MON1_BATTLE_ATTACK`（4）**，不看职业武器；因此实机佣兵攻击 wire 值=4。视觉上按职业选用**默认玩家对应武器攻击序列的帧**（§4），四者均为 8 ticks=533 ms，与原生 action 4 时长一致；`MercPose` 允许 one-shot 播满 8 ticks 再回 base stance，不受佣兵自身 AniTable nCount 影响。
- 受击：旧版只认 `ACTION_ATTACKED=13`，而佣兵 MON1 实际为 2 → 旧 hurt 素材永不显示、且被当 walk。**本次已修为 `MON1_ATTACKED=2 → ST_HURT`**。
- 死亡：`MON1_DIE=3` 与旧 `ACTION_BATTLE_NONE=3` 数值冲突，旧代码 `action == MON1_DIE` 已能捕获；本次保留该语义并改为原生完整 tick 表。`gameproc.cpp:1355` 的“佣兵尸体保留（dieani==1 不删除）”与 `network.cpp:1639` 的 REVIVE/DISMISS 即时移除逻辑**未改**。
- 待机：`MON1_NONE=0`；base stance 由 owner 姿态规则决定（§7：和平 → idle；战斗/PK/攻击模式 → battle）。

## 4. 各职业 attack action 选择依据

| 职业 | 素体 / 佣兵 sprite | 武器（美术设定） | 选用原生 action | 帧序列 | 依据 |
|---|---|---|---|---|---|
| 战士 warrior | 男 001000 / 081 | 大剑近战 | **4 `attack_sword1`** | 19,19,19,21,22,22,22,22（3 姿态） | 原生近战剑第一式；8 ticks 与 MON1 攻击时长一致；19（起手）→21（挥砍）→22（收势）完整。未选 action 5（`attack_sword2`，19,21–26 为二连击式）。 |
| 法师 mage | 男 001000 / 084 | 法杖 | **6 `attack_bong_down`** | 27,27,28,28,28,29,30,30（4 姿态） | 原生钝器/法杖向下挥击；4 姿态起手→下挥→收势；8 ticks。 |
| 祭司 priest | 女 000000 / 085 | 圣杖 | **6 `attack_bong_down`** | 27,27,28,28,28,29,30,30（4 姿态；女表同） | 同上；女表 action 6 与男表一致。 |
| 盗贼 rogue | 女 000000 / 083 | 双匕近战 | **11 `attack_pensing2`** | 41×5,42,40,40（3 姿态） | **女表 pensing 系唯一干净完整的 8-tick 攻击序列**：action 9 `pensword2` 女表 9 ticks 全 frame 38（单姿态占位）；action 10 `pensing1` 女表 10 ticks `39×4,40×5,4`（尾帧 4 是行走帧）；action 11 为 3 姿态、8 ticks=533ms = 原生 action 4 时长、与 MON1 攻击时长对齐。男表 action 11 帧号为 38–40（性别 SPR 不同）。 |

> 说明：这是“以默认玩家对应武器的原生动作帧作为姿态/节奏模板”的 MVP 选择，不是从佣兵自身 081/084/085/083 AniTable 取帧（那是 24-record 怪物表，0-based 帧号且与玩家动作不同构）。实机 wire 仍是 MON1 的 action 4；四套序列均 8 ticks，故 one-shot 时长完全一致。此选择依据为帧表数据 + 动作语义；**实机逐职业攻击观感仍需 lead 安排验证**。

## 5. Before（V7 `927adb1`）→ After（task-152）帧数对照

| 状态 | V7 旧实现 | task-152 新实现（每职业 × 8 向） |
|---|---|---|
| idle | 4 张（`idle` + `idle1/2/3`，同一 base 垂直 warp 自造呼吸；267 ms/相，1,2,3,2）；用户看到整身起伏 | **3 张原生帧 1,2,3**；16 ticks `1×4,2×4,3×4,2×4` = **1067 ms loop**；脚底基线 0.00；无 warp/无 bob |
| walk | 1 张 `walk`；映射 `[walk, idle, walk, idle]` 仅 4 相位（实际只 1 个步态） | **6 张原生帧 4–9**；12 ticks（每帧 ×2）= **800 ms loop** |
| battle_walk | 无（战斗走路回退 `battle` 单帧 + bob） | **6 张原生帧 10–15**；12 ticks = **800 ms loop** |
| battle | 1 张静态 `battle` | **3 张原生帧 16,17,18**；12 ticks `16×3,17×3,18×3,17×3` = **800 ms loop** |
| run | 2 张（`run`/`run2`）按帧奇偶交替（非完整 44–49） | **6 张原生帧 44–49**；12 ticks = **800 ms loop** |
| attack 战士 | 2 张（`attack1` windup / `attack2` strike；`cf<=0` / `cf>=cnt-1` 分相） | **3 张**（19,21,22）；**8 ticks = 533 ms once** `19×3,21,22×4` |
| attack 法师/祭司 | 同 2 张 | **4 张**（27–30）；**8 ticks = 533 ms once** `27×2,28×3,29,30×2` |
| attack 盗贼 | 同 2 张 | **3 张**（41,42,40）；**8 ticks = 533 ms once** `41×5,42,40×2` |
| hurt | 2 张（`hurt` 51 / `hurt2` 50），但仅映射 `ACTION_ATTACKED=13`（MON1 实际 2 → 永走错） | **2 张**原生 51,50；**6 ticks = 400 ms once** `51,50,50,50,51,51`；**MON1_ATTACKED=2 → hurt 已修** |
| die | 4 张（`die1..4`），按 `cf*4/nCount` 4 等分 | **4 张**原生帧（男 53,51,50,52 / 女 24,51,50,52）；**男 18 ticks = 1200 ms / 女 14 ticks = 933 ms**，末帧（52 躺地）保持；REVIVE 后随 action 变化恢复 |
| bar / bar2 / bust | `bar`/`bar2`（534 ms 稳定呼吸）+ `bust` 168×196 | **完全不变**（旧 12 张 raw 保留：bar/bar2/bust ×4 职业）；`bardrink` 不再引用并移除 |

**资产数量**：V7 80 raw（每职业 20：3 bar/bust + 17 旧动画）= 185.8 MB → 现在 **146 raw**：**134 新动画 raw**（420.0 MB）+ 12 旧保留（18.5 MB）；旧动画 raw 删除 68 张。每职业新 raw：战士 33、法师 34、祭司 34、盗贼 33。
新文件命名：`gm_merc_<warrior|mage|priest|rogue>_<state>_<slot>.rgba`，`state ∈ {idle, walk, battle_walk, battle, run, hurt, attack, die}`；`slot` = 该状态不同原生帧按首次出现顺序去重编号（见 `manifest.json` 的 `slots_frames` / `ticks`）。旧 `bar/bar2/bust` 仍用无后缀名。

## 6. 几何 / 锚点 / 世界尺度

| state | sheet (w×h) | cell (cw×ch) | 4×2 向布局 | anchor (ax,ay) | S（raw px / native px） | 世界高度 |
|---|---|---:|---|---:|---:|---|
| idle / walk | 768×768 | 192×384 | d→col=d%4,row=d/4 | (96,338) | 男 250/66=3.7879；女 250/65=3.8462 | 76 px（`kWorldH`，保持） |
| battle_walk / battle | 1024×768 | 256×384 | 同上 | (102,330) | 同上 | 76 px |
| run | 1024×768 | 256×384 | 同上 | (129,330) | 同上 | 76 px |
| hurt | 1024×768 | 256×384 | 同上 | (106,330) | 同上 | 76 px |
| attack | 1536×768 | 384×384 | 同上 | (192,305) | 同上 | 76 px |
| die | 1536×768 | 384×384 | 同上 | (192,265) | **3.55**（宽躺姿适配） | 世界高 76×3.55×0.304≈82 px（躺地宽幅） |
| bar / bar2 | 768×768 | 192×384 | 同上 | (96,362) | 旧值（未改） | — |

- **锚点定义**：原生 SPR 帧的 origin `(ox,oy)`（脚底/落地原点）钉到 raw cell 的 `(ax,ay)`：`px=round(ax-ox*S)`，`py=round(ay-oy*S)`；世界层 `kWorldScale = 76/250 = 0.304`，cell 的 `(ax,ay)` 映射到屏幕 `(centerX, footY)`（`centerX=x`，`footY=y-ch->height+1`，与旧实现同一地面线）。
- 影子：本轮**不改** `BlendCellShadow` 规则（保持 `927adb1` 的“当前帧剪影 + 右下固定偏移 24/10 + 原生 50% 减半”）；只把各 state 的几何传进去（按当前帧 raw 出影）。**不含**共享已部署的 c9604f5 右上地面影（见报告 §部署/合并）。
- 旧的 `kWorldH=76`、`kIdleCellH=250`、`kWorldScale` 保持不变；`bob` 参数恒 0（不再有自造升降）。

## 7. 脚底/帧位移量测（全 4 职业 × 8 向；`verify_native_anim.py`，PASS 0 FAIL / 6 NOTE）

**量法**：在每个 raw cell 上量不透明 alpha：`bottom` = 最下一行不透明行；`footCx` = 帧 bbox 底部 12% 带内不透明像素的 `(min+max+1)/2`；**位移 = 各 tick 的 `(bottom-ay)` / `(footCx-ax)` 极差 × 0.304（world px）**。原生帧在同一规则下量（相对 origin `(ox,oy)`）；raw 由同一原生帧按固定 S/Lanczos 生成，故 raw 应复现原生位移。

| 状态 | 原生 bottomΔ（world） | 原生 footCxΔ（world） | raw bottomΔ（world） | raw footCxΔ（world） | 判定/说明 |
|---|---:|---:|---:|---:|---|
| **idle** | **0.00（8 向全 0）** | 0.58 | 0.30 | 1.22 | **脚底基线 0 漂（原生全向 0.00）**；footCx 为原生底带质心亚像素（0.58）与 raw Lanczos/取整（≤1.22 = 4 raw px）；无整体升降 |
| battle | 1.17 | 4.09 | 1.22 | 1.22 | 原生 3 姿态战斗待机的自带重心变化（d0 = 0.00/0.00；非自造；未 warp）；见 NOTE |
| walk | 8.18 | 11.52 | 8.51 | 7.90 | 自然步态（脚交替），非漂移 |
| battle_walk | 12.67 | 14.39 | 12.46 | 12.77 | 自然步态 |
| run | 11.52 | 30.98 | 11.25 | 28.42 | 自然步态 |
| attack | 10.36 | 22.45 | 10.34 | 22.34 | 原生起手/前踏/收势 |
| hurt | 1.17 | 8.77 | 1.52 | 6.69 | 原生受击后仰 |
| die | 29.14 | 36.69 | 29.18 | 43.62 | 原生倒地全程；末帧 52 保持 |

- **idle d0（正面，各职业）**：原生 bottomΔ 0.00 / footCxΔ 0.00（4 职业全部）；raw bottomΔ 0.00（女/祭司/盗贼）或 0.30（男/战法，=1 raw px，Lanczos 取整）；raw footCxΔ 0.00。`preview_metrics.json`（盗贼 d0，17 态 tick 逐帧）同样 idle `bottomSpreadWorld=0.0 / footCxSpreadWorld=0.0`。
- **battle d0**：原生 0.00/0.00；raw bottom 0.00、raw footCx 0.61（女）。
- **battle NOTE**：原生帧 16/17/18 本身在部分方向有 1 个原生像素内的落地线重心变化；女素体 d4（背向）底带质心 4.09 world（≈3.5 native px）属原生战斗站姿的腿部重心变化，d0 为 0。**未做任何 warp**（按“严格原生帧”优先）；若用户实机认为战斗待机也不该有该原生重心变化，需另行决定（不建议改原生帧）。
- **放置精度（D 组检查）**：raw 不透明 bbox 与“原生帧 bbox×S + origin 钉到 (ax,ay)”的期望位置，全部 134 raw × 8 向 × 各 slot：**bbox 最大误差 0.97 raw px（≈0.29 world px）；bottom 行最大误差 0.95 raw px**。即锚点/尺度忠实，无逐帧各自缩放。
- 所有 raw cell 的期望 bbox 都在 cell 内（无帧被 cell 裁切）；`edgeCells` 仅 Lanczos 边缘 alpha 触边的计数，未发生源帧越界（脚本硬检查通过）。

## 8. 资产清单 / 文件

- `D:\BuildTools\merc-anim-native-assets\`：`scripts\{native_frames,build_raws,build_preview,verify_native_anim,test_stance_rule}.*`、`refs\`（原生帧 PNG + `native_frames_meta.json`）、`out\`（134 新 raw）、`evidence\`（`preview_metrics.json`、`native_anim_verify.{txt,json}`、`stance_rule_test.txt`、构建日志）、`manifest.json`。
- worktree：`服务端\Client\Debug\`（134 新 + 12 旧 raw）+ 上述 `tools\character-template\merc-anim-native\{scripts,manifest.json,evidence}`。
- 预览（用户已看）：`D:\DragonRajaGM\docs\MERC-ANIM-PREVIEW-d0.png`、`MERC-ANIM-PREVIEW-d0.gif`、`MERC-ANIM-d0-{idle,walk,run,battle,attack,hurt,die}.gif`（盗贼 d0，原生 PC vs 佣兵并排，tick 66.67ms；见预览脚本）。
- 证据（本次）：`D:\DragonRajaGM\docs\MERC-ANIM-NATIVE-evidence\`（`native_anim_verify.txt/json`、`stance_rule_test.txt`、`preview_metrics.json`、`build-info-*-1c52337.json`、构建日志、脚本、`manifest.json`）。

## 9. 未做 / 残余（如实）

1. **未实机**：窗口/共享/用户客户端归用户；本轮只做离线校验 + 构建，动画在真实客户端中的观感/逐职业攻击/受击/死亡/复活/战斗走路**待 lead 安排 QA 实机**。
2. **run 为兼容路径**：`ACTION_RUN=12` 已映射 `ST_RUN`（44–49，12 ticks）；但客户端 `CharDoAni_Moving`（`char.cpp:4250-4259`）对 MON1 恒用 `basicWalk=MON1_BATTLE_WALK`，不会把佣兵设成 `ACTION_RUN`；`AttackAction` 对 MON1 也恒为 4。→ **实机行走是 walk / battle_walk，run 帧不会被 wire 触发**（与 V7 相同；V7 的 run 亦未验证）。如需佣兵“跑”，需改核心动作分派（非本任务范围）。
3. **66.67 ms/tick vs 60 ms 主循环**：按任务/AniTable 名义 `nCount/15.0`（66.67ms）；但 `FrameMgr.h:16 FRAME_DELAY=60` 使原生主角实际 `nCurrentFrame++` 约 60ms/帧（idle 实际 ≈960ms vs 佣兵 1067ms，慢约 11%）。若要求与主角逐帧完全同速，只需把 `MercPose` 的 `elapsed*15/1000` 改为 60ms 口径（一处常量）；本轮按 66.67ms 任务口径未改，实机若可感知请 lead 决定。
4. **MON1 6..10 稀有动作**：`IsAttackAction` 仍把 6..10 当 attack（如 `MON1_STAND_UP=6` 会播攻击帧）；当前实测/预期佣兵只会收到 0/1/2/3/4（5 魔法），未观察到 6..10；属低速残余。
5. **`MercAnimMemo` 16 槽**：静态最多记 16 个 CCharacter*；超出时复用 slot0（会重置该实体的相位）；指针复用可能让新实体承接旧 t0（从序列中间起播）。共享测试为单佣兵，不受影响；多人多佣兵需扩大/清理。
6. **MVP 美术**：原生玩家**素体帧 + 职业配色**（无武器/甲胄 overlay：大剑/法杖/圣杖/双匕/铠甲未叠加）；配色分区按 body 高度带（PAL）。用户已认可先做姿态/动态一致，服饰后续。
7. **模式来源限制**：client 无逐实体 owner/mode wire 字段；`GmDevMercOwnerMode()` 取本地 owner 的 DETAIL/MODE 缓存（进世界自动拉一次 DETAIL，见报告 §7）。若同屏有**其他玩家**的佣兵，会用本地 owner 的 mode 决定其基础站姿（多人场景需协议扩展）；当前共享为单 owner。
8. **`DR_MERC_IDLE_ANIM` 不再生效**：旧 warp idle 已移除（`IdleAnimEnabled()` 成为未用函数，仅告警）；`DR_MERC_BAR_ANIM` 对 bar 仍有效；`DR_MERC_NEWART=0` 仍可整体回退旧 NPC 美术。
9. **60/66.67 之外**：出生/复活时的 `nCurrentFrame` 相位/动作起始由引擎控制；`MercPose` 用 wall-clock 且以 action 变化或 `nCurrentFrame` 归零作为重触发判定；若 server 在同一动作中重置帧而未改变 action，可能不重启（现有 wire 未观察到）。
10. **bar/bust 未改**：仍用旧 2001 美术（与动画无关）；`bardrink` 文件不再引用（保留/删除均可；worktree 已删）。

## 10. 待部署清单（本轮不部署）

- 普通 exe + GM exe（hash 见报告 §8）。
- **必须**把 134 个新 `gm_merc_<cls>_<state>_<slot>.rgba` 放入客户端 `data\`（`D:\DragonRajaClient\data\`；若 GM 客户端另用 data 目录亦同）。**不要删** `gm_merc_<cls>_{bar,bar2,bust}.rgba`（12 张，仍被引用）。旧 68 张动画 raw 可留（无引用、无冲突）或按清单清理。
- 若只换 exe 不补 134 raw：`LoadSheet(cls, ST_IDLE, 0)` 失败 → `GmDevMercVisual_ShouldOverride` 返回 false → 回退旧 NPC 精灵（不会崩溃，但不是新动画）。
- 影子：本候选基于 927adb1，影子仍为旧右下剪影；共享 c9604f5 的右上地面影**未包含**，合入/部署前需先合并影子改动（与 `GmDevMercVisual.cpp` 有交叠，需手工合并或后续 cherry-pick）。不改服务端/DB/INI/raw 旧文件。
- 回滚：恢复旧 exe（共享当前 GM `5B44B384…` / 普通 `ED6AE79D…` 备份）+ 移除 134 新 raw（或还原 data 快照）；无 DB/服务端变更。
