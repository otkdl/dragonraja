# MERC-ANIM-NATIVE 报告（task-152）— 佣兵严格按原生玩家 AniTable 逐帧动画

日期：2026-12-26（Asia/Shanghai）｜执行：merc-anim-native（素材/代码/初版构建/预览）→ **merc-anim-native-2**（接手、复核、owner 姿态规则、离线校验、最终构建、审计/报告）
分支：`feature/merc-anim-native`｜worktree：`D:\Dragonraja-worktrees\merc-anim-native`（基于 V7 `927adb1`，**不含**影子 `c9604f5`）
代码提交：`34381ef`（原生帧逐 tick 播放 + 134 raw，WIP）→ **`1c523373319bad1740e3c2e4e62a00d9b6000eab`**（owner 姿态规则 + 自动取模式 + 离线校验；**最终构建源**）；文档-only 提交在其后，不改 exe/hash。

> **一句话结论**：佣兵动画已按默认玩家 `001/000AniTable.bin` 的**原始帧序列/逐帧 tick**重做（idle 16t 1,2,3,2；walk 12t 4–9；battle_walk 12t 10–15；battle 12t 16–18/17；run 12t 44–49；attack 8t 职业原生序列；hurt 6t 51/50；die 男 18t 53/51/50/52、女 14t 24/51/50/52），**8 向 × 4 职业全量 134 张原生帧 raw** 已接通；`idle` 脚底基线原生 **0.00 px（全向/全职业）**、无自造 warp/整身起伏；修复 `MON1_ATTACKED=2` 被误当 walk。按用户新规则实现 **Follow/Hold/Stop 随 owner 和平/战斗/PK、Attack 恒战斗姿态**。普通+GM 新候选已构建（`gitDirty=false`）；**未实机、未部署**（窗口归用户；共享/DB/INI/raw 未动）。MVP=原生素体帧+职业配色，无武器/甲 overlay。

---

## 1. 根因（V7 `927adb1` 的问题）

- idle 不是原生帧：`idle + idle1/2/3` 由同一 base 做垂直 warp 自造呼吸（`rows>=287` 冻结），用户看到“整身起伏/脚没固定”。
- walk 实际只 1 个步态：`[walk, idle, walk, idle]`（4 相位、2 张图）。
- run 仅 `run/run2` 2 步态按奇偶交替；battle 只 1 张静态；attack 仅 `attack1`（windup）/`attack2`（strike）2 相；hurt 2 张但映射的是 `ACTION_ATTACKED=13`，而佣兵是 NPC（`ANIMATION_TYPE_MON1`），实际受击动作是 `MON1_ATTACKED=2`，旧代码把 2 当成 `ACTION_BATTLE_WALK_OWNHAND`→走动画；die 4 张按 `cf*4/nCount` 4 等分。
- 结果：帧数、帧序、姿态、脚底运动都与原生玩家动作表不符 → “移动没动画、攻击缺帧、全部缺帧、闲置上下起伏”。

## 2. 交付结果（Before → After）

| 动作 | V7 旧（927adb1） | task-152 新（134 raw / 4 职业 / 8 向） | 原生 action |
|---|---|---|---|
| idle | 4 张 warp 自造（267ms/相，1,2,3,2） | **3 张原生帧 1,2,3；16 ticks（1×4,2×4,3×4,2×4）1067ms loop；脚底 0.00** | 0 |
| walk | 1 张 + idle 交替（[walk,idle]×2） | **6 张 4–9；12 ticks（各 ×2）800ms loop** | 1 |
| battle_walk | 无（回退 battle 单帧+bob） | **6 张 10–15；12 ticks 800ms loop** | 2 |
| battle | 1 张静态 | **3 张 16,17,18；12 ticks（16×3,17×3,18×3,17×3）800ms loop** | 3 |
| run | 2 张（run/run2）奇偶交替 | **6 张 44–49；12 ticks 800ms loop** | 12 |
| attack 战士 | 2 张（windup/strike） | **3 张 19,21,22；8 ticks 533ms** `19×3,21,22×4` | 4 sword1 |
| attack 法师/祭司 | 2 张 | **4 张 27–30；8 ticks 533ms** `27×2,28×3,29,30×2` | 6 bong_down |
| attack 盗贼 | 2 张 | **3 张 41,42,40；8 ticks 533ms** `41×5,42,40×2` | 11 pensing2 |
| hurt | 2 张（映射 ACTION_ATTACKED=13，MON1 实际 2 → 走错） | **2 张 51,50；6 ticks 400ms** `51,50,50,50,51,51`；**MON1_ATTACKED=2→hurt 已修** | 13 |
| die | 4 张 4 等分 | **4 张原生帧**：男 53,51,50,52（18t 1200ms）/ 女 24,51,50,52（14t 933ms）；末帧 52 躺地保持；REVIVE 恢复 | 14 |
| bar/bar2/bust | 旧美术 | **不变**（旧 12 raw 保留：bar/bar2/bust ×4；bardrink 不再引用并删） | 17 / — |

- 帧表逐字来自 `001AniTable.bin`（男）/`000AniTable.bin`（女）；完整审计（含 cFrames/时长/loop/来源行号/Rogue 选 pensing2 依据）见 **`D:\DragonRajaGM\docs\MERC-ANIM-NATIVE-AUDIT.md`**。
- 素材合计：V7 80 raw（185.8MB）→ **146 raw = 134 新（420.0MB）+ 12 旧保留（18.5MB）**；删旧动画 raw 68。
- 资产位置：worktree `服务端\Client\Debug\` + `D:\BuildTools\merc-anim-native-assets\out\`；脚本/证据 `D:\BuildTools\merc-anim-native-assets\{scripts,refs,evidence}` 与 worktree `tools\character-template\merc-anim-native\`。

## 3. 脚底固定证据（`verify_native_anim.py` → **PASS 0 FAIL / 6 NOTE**）

证据：`D:\DragonRajaGM\docs\MERC-ANIM-NATIVE-evidence\native_anim_verify.txt|json`（原始输出）。

- **量法**：raw cell 不透明 alpha 的 `bottom`（最下不透明行）与 `footCx`（底部 12% 带中点）；位移=各 tick 相对 anchor 的极差 ×0.304（world px）。原生帧同规则量（相对 origin ox,oy）。
- **idle**：原生 `bottomΔ = 0.00`（**8 向 × 4 职业全 0**）；`footCxΔ` 原生 ≤0.58（底带质心亚像素）；raw `bottomΔ` ≤0.30（=1 raw px，Lanczos 取整）、`footCxΔ` ≤1.22。**d0 正面：原生 0.00/0.00；raw bottom 0.00（女）/0.30（男，1 raw px）；raw footCx 0.00**。→ 无整身升降、无自造 bob、脚底基线固定。
- **battle**：d0 = 0.00/0.00；原生 3 姿态战斗待机在部分方向自带重心变化（bottom ≤1.17 world≈1 native px；女 d4 底带质心 4.09 world≈3.5 native px）。**这是原生 16/17/18 帧本身，不是我们加的动作；未 warp**（按“严格原生帧”优先，如实 NOTE）。
- **walk / battle_walk / run**：原生自然步态（bottom ≤8.18 / 12.67 / 11.52 world；footCx ≤11.52 / 14.39 / 30.98），非漂移。
- **attack / hurt / die**：原生起手前踏 / 受击后仰 / 倒地（bottom ≤10.36 / 1.17 / 29.14），die 末帧 52 保持。
- **放置精度**：134 raw × 8 向 × 各 slot，raw 不透明 bbox 相对“原生 bbox×S + origin 钉到 (ax,ay)”：**bbox 最大误差 0.97 raw px（0.29 world）**、bottom 行最大误差 0.95 raw px。无逐帧各自缩放；无源帧被 cell 裁切。
- 预览（用户已看）：`MERC-ANIM-PREVIEW-d0.png/.gif` + `MERC-ANIM-d0-{idle,walk,run,battle,attack,hurt,die}.gif`（盗贼 d0，PC vs 佣兵并排，66.67ms/tick）。`preview_metrics.json`：盗贼 d0 idle bottom/footCx 0.0、battle 0.0；walk 8.18/8.77、run 5.85/8.18、attack 3.51/2.34、hurt 1.17/0、die 17.54/3.51（原生步态/动作）。

## 4. 代码接入（`GmDevMercVisual` / `MercPose`）

改动文件（`927adb1..1c52337` 代码 4 文件，+348/-195；另 134 raw + 68 删除 + tools 证据）：
- `服务端\Client\Debug\GmDevMercVisual.cpp`：`MercPose` 重写为**原生 tick 时钟**（`tick = elapsed*15/1000`；66.67ms/tick）；`DesiredNativeState` 按 MON1 语义映射；`BaseStance` 读 owner 姿态规则；`kIdleTicks/kWalkTicks/kBattleWalkTicks/kBattleTicks/kRunTicks/kHurtTicks/kAttackSword1/kAttackBongDown/kAttackPensing2/kDieMale/kDieFemale` 共 11 张 tick 表（脚本已逐项对齐 manifest 与 `*AniTable.bin` cFrames）；`LoadSheet(cls,state,slot)` 按几何/槽位加载新 raw；`BlendCell`/`BlendCellShadow`/`BlendCrop` 传 `SheetGeom`；`~16 槽 MercAnimMemo` 做“动作变化/`nCurrentFrame` 归零重置/one-shot 播满/末帧保持”；`bob` 恒 0。
- `GmDevMercVisual.h`：新增纯函数 `GmDevMercBaseStanceIsBattle(mode, battlePeace, peacests)`（可离线单测）。
- `GmDevMerc.cpp` / `GmDevMerc.h`：新增 `GmDevMercOwnerMode()`（0 Follow/1 Hold/2 Stop/3 Attack，来自 `g_d.mode`）；进世界自动拉一次 DETAIL（无窗口时，2s 重试直到有回包）；无窗口收到 OK/ERR 清除 `g_detailSeen` 以重读模式；DETAIL 解析置 `g_detailSeen=true`。
- 保留：`bar/bar2` 稳定呼吸（`DR_MERC_BAR_ANIM`）、bust、`DR_MERC_NEWART=0` 回退、die→REVIVE/尸体保持、攻击/跟随/自动替换/顶栏/F9 等逻辑；**不动**影子规则（仍 927adb1 `BlendCellShadow`）、服务端/DB/INI/协议。

### 4.1 owner 姿态规则（用户 2026-12-26 新增，已实现 + 离线测试 **16/16 PASS**）

`GmDevMercOwnerMode()` = 0 Follow / 1 Hold(停留) / 2 Stop(停手) / 3 Attack(攻击)（= server `MercenaryManager.cpp:47-50` `MERC_MODE_*` 同序；client 取 owner 自己佣兵的 DETAIL/MODE `g_d.mode`）。
owner 状态：`GetBattlePeace()` = 0 和平 / 1 战斗 / 2 PK（`SmallMenu.cpp:7842` `main_interface.data[IF_BATTLE_PEACE]`；PK 只能从这里看出，因 `SettingBasicAction` 把 `peacests` 归一为 0/1，PK→1；`SmallMenu.cpp:7854` `num2peacebattle[]={0,0,1}`）。

| 佣兵模式 \ 玩家状态 | 和平（peacests 0, battlePeace 0） | 战斗（1,1） | PK（1,2） |
|---|---|---|---|
| **Follow 跟随 (0)** | 和平 idle / walk | battle / battle_walk | **battle / battle_walk** |
| **Hold 停留 (1)** | 和平 idle / walk | battle / battle_walk | **battle / battle_walk** |
| **Stop 停手 (2)** | 和平 idle / walk（同 Follow，与玩家状态一致） | battle / battle_walk | **battle / battle_walk** |
| **Attack 攻击 (3)** | **battle / battle_walk（默认战斗姿态，即使玩家和平）** | battle / battle_walk | **battle / battle_walk** |

- 实现：`OwnerInBattle()`（`GmDevMercVisual.cpp:587`）返回 `GmDevMercBaseStanceIsBattle(mode, GetBattlePeace(), Hero->peacests)`；`BaseStance()` = `OwnerInBattle()? ST_BATTLE : ST_IDLE`；移动时 = `OwnerInBattle()? ST_BATTLE_WALK : ST_WALK`。
- Attack 模式：无目标/待机/行走均保持战斗姿（battle / battle_walk）；**不会因玩家和平回 idle**；attack / hurt / die 等 one-shot 照常覆盖，结束后回到**模式推导的 base stance**（Attack→battle）。
- Follow/Hold：随 `GetBattlePeace()`（和平/战斗/PK）实时切；PK 与战斗同为战斗姿。Stop：用户未单列 → 按“跟随玩家状态”处理（同上；至少不会回错误战斗态）。
- 模式获取：`GmDevMercOwnerMode()` 读 `g_d.mode`（DETAIL 的 `md=` / MODE 回包后 refresh）；新增进世界自动 DETAIL 一次（无窗口也拉，避免重登后已保存的 attack 模式未知）；无窗口收到 OK/ERR 后重读；面板打开时沿用原 1.5s 刷新。
- 离线测试：`scripts/test_stance_rule.cpp` 直接 `#include` worktree 的真实头文件，编译运行 **RESULT: PASS (16/16 checks)**（4 模式×3 状态 + 4 条 PK-stale 防御；输出 `evidence/stance_rule_test.txt`）；**未实机**（见 §7）。

## 5. 预览 / 审计 / 证据

- 预览：`D:\DragonRajaGM\docs\MERC-ANIM-PREVIEW-d0.png`、`MERC-ANIM-PREVIEW-d0.gif`、`MERC-ANIM-d0-{idle,walk,run,battle,attack,hurt,die}.gif`（d0 盗贼，原生 PC vs 佣兵同帧；用户已看/待反馈）。
- 审计：`D:\DragonRajaGM\docs\MERC-ANIM-NATIVE-AUDIT.md`（原生帧表/来源行号/各职业 attack 依据/Rogue pensing2 依据/Before→After/脚底量测/几何/残余）。
- 证据目录：`D:\DragonRajaGM\docs\MERC-ANIM-NATIVE-evidence\`：`native_anim_verify.txt|json`、`stance_rule_test.txt`、`test_stance_rule.cpp`、`verify_native_anim.py`、`preview_metrics.json`、`manifest.json`、`build-info-{baseline,gm}-1c52337.json`、`build-{release,gm}-1c52337.log`。
- 仓库内：`tools\character-template\merc-anim-native\{scripts,evidence,manifest.json}`（含本次校验/姿态测试/构建日志/构建信息）。

## 6. 构建（普通 + GM；最终构建源 `1c52337`，clean）

| 模式 | 路径 | SHA256 | 字节 | build-info |
|---|---|---|---|---|
| 普通 | `D:\BuildTools\merc-anim-native-build-release\out\dragonraja.exe` | **`8979DEC0BDA3D2F959020F4BD6747948E9ECAA36CA2E6C8AF98DA96FCA6755D2`** | 4,490,752 | `gitHead=1c523373319bad1740e3c2e4e62a00d9b6000eab`、`gitDirty=false`、`statusCount=0`、`sha256` 一致 |
| GM | `D:\BuildTools\merc-anim-native-build-gm\out\dragonraja-gm.exe` | **`5B0FCEB3504E7EDE93A46435B1AB440FED74F411614259F1B1D38D8ADE96EC94`** | 4,717,568 | 同上（`gitHead=1c52337…`、`gitDirty=false`、`sha256` 一致） |

- 构建命令：`powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\build-gm.ps1 -ClientDir <worktree>\服务端\Client\Debug -OutRoot <独立> -WithResources [-DevMode] -Jobs 8`；日志 `build-{release,gm}-1c52337.log`（PCH_EXIT=0 / CL_EXIT=0 / RC_EXIT=0 / LINK_EXIT=0；104 sources / 105 objects）。
- 普通构建用 `build-gm.ps1`（不加 `-DevMode`）；`client-x86/build.ps1` 因预存 `CReadArgument` 类型库错误失败，与本改动无关（沿用前序结论）。
- 注：链接产物非位级可复现（PE 时间戳），每次重建 SHA 会变；上表为**最终构建源 `1c52337` 的构建**。文档-only 提交（本报告/审计 + 证据）在其后，不改 exe；因此 build-info 的 `gitHead` 为代码提交 `1c52337`，worktree HEAD 为其后的 docs commit（clean）。
- 共享未动：共享 GM 当前 `5B44B384…` / 普通 `ED6AE79D…`（影子 c9604f5）保持原样；用户 GM 客户端 PID416828 未触碰；**未部署**。
- 候选目录保留：`D:\BuildTools\merc-anim-native-build-release`、`...-build-gm`（未清理）。

## 7. 已验 / 未验

**已验（离线/构建）**
- 原生帧表 ↔ manifest ↔ C++ tick 表三方一致（4 职业 × 8 状态；`verify_native_anim.py` B/C 组全部 PASS）。
- 134 raw 文件齐全、字节数=几何；8 向 cell；锚点/尺度 bbox 误差 ≤0.97 raw px；无源帧裁切；idle 原生 bottomΔ 0.00 全向；battle/d0 0.00；自然步态/攻击/受击/倒地量测见 §3。
- 姿态规则纯函数 16/16 PASS；owner 模式→姿态对照表（§4.1）。
- 普通+GM 构建成功、`gitDirty=false`、hash/大小/build-info 一致；`34381ef` 旧交接构建已被 `1c52337` 取代。
- 预览 d0 已由前序产出（用户已看）。

**未验（需 lead 排实机；本轮不占窗口）**
- 真实客户端中：idle/walk/run/battle/attack(4 职业)/hurt/die/bar/revive 的观感与帧数；`MON1_ATTACKED=2` 受击是否按 6 ticks 显示；`MON1_DIE` 完整倒地 + 尸体保持 + REVIVE 恢复；战斗/PK/Attack 模式站姿切换（Follow/Hold/Stop/Attack × 和平/战斗/PK）；自动 DETAIL 在进世界时返回模式（重登后 attack 模式是否即时生效）；`battle_walk` 新状态在战斗/PK/Attack 行走；`d0` 与 8 向在实机上的脚底观感；1920 拉伸；多佣兵/多 owner 场景。
- 已知 `run` 不被 MON1 wire 触发（§8-2）；66.67 vs 60ms（§8-3）。

## 8. 残余 / 风险（如实）

1. **未实机**（见 §7）；本报告不把未实机项写成通过。
2. **run 兼容路径**：`ACTION_RUN=12` 已接 `ST_RUN`（44–49，12t）；但 `char.cpp:4250-4259 CharDoAni_Moving` 对 MON1 恒 `basicWalk=MON1_BATTLE_WALK`，不会发 `ACTION_RUN`；`AttackAction` 对 MON1 恒 `MON1_BATTLE_ATTACK=4`。→ 实机移动为 walk / battle_walk；run 帧不触发（V7 同样未验）。若需佣兵跑，需改核心分派（非本轮）。
3. **66.67ms/tick vs 60ms 主循环**：按任务口径 `nCount/15.0`=66.67ms；`FrameMgr.h:16 FRAME_DELAY=60` 使原生主角实际约 60ms/帧（idle 实际 ≈960ms vs 佣兵 1067ms，约慢 11%）。若要逐帧同速，一处常量（`elapsed*15/1000` → 60ms）即可；本轮按 66.67ms 未改，实机可感知请 lead 定。
4. **battle 原生自带重心变化**：d0 0.00；部分方向 bottom ≤1.17 world（1 native px）/ 女 d4 底带质心 4.09 world；未 warp（原生保真优先）。若用户要求战斗待机也绝对静止，需另议（不建议改原生帧）。
5. **模式来源**：client 无逐实体 owner/mode wire 字段；`g_d.mode`（本地 owner）。同屏其它玩家佣兵会套本地 owner 的 mode（多人场景需协议扩展；当前单 owner 共享测试无影响）。进世界首次 DETAIL 若失败每 2s 重试（直到有回包）；若服务端不回 DETAIL，模式默认 Follow（战斗/PK 仍随 owner，但 Attack 模式不会生效直到窗口/回包）。
6. `MercAnimMemo` 16 槽满覆盖 slot0；指针复用可能相位沿用（单佣兵无影响）。
7. MON1 6..10（STAND_UP/CASTING/ATTACK2/3/JUST）仍被 `IsAttackAction` 当 attack（未观察到该 wire 值；低速残余）。
8. MVP 美术=原生素体+职业配色，**无武器/甲 overlay**（大剑/法杖/圣杖/双匕/甲胄未叠加）；`IdleAnimEnabled`/`IsWalkingAction` 成未用函数（告警，不报错）；`DR_MERC_IDLE_ANIM` 不再生效。
9. **影子未合**：基于 927adb1，仍右下轮廓剪影；共享 c9604f5 右上地面影未包含；`GmDevMercVisual.cpp` 有交叠，部署前需与影子合并/重新构建（本轮按要求不改影子）。
10. 本候选未部署、未跑 QA；实机由 lead 安排。

## 9. 部署 / 回滚（本轮未执行）

- **部署前置**：①合并影子 c9604f5（`BlendGroundShadow`）到本分支并重建（否则部署后影子回退到 V7 右下剪影）；②把 **134 个新 raw**（`gm_merc_<cls>_{idle,walk,battle_walk,battle,run,hurt,attack,die}_<slot>.rgba`，420MB）复制到部署客户端 `data\`；**保留** `gm_merc_<cls>_{bar,bar2,bust}.rgba` 12 张；旧 68 张动画 raw 可留/可清；③备份现共享 exe。
- **仅换 exe 不补 raw** → 新 idle 加载失败 → 自动回退旧 NPC 美术（不崩溃，但非新动画）。
- **不改**：服务端/DB/INI/协议/共享运行目录（本轮均未动）；影子由 lead 统一合。
- **回滚**：恢复备份 exe（共享当前 GM `5B44B384…` / 普通 `ED6AE79D…`）+ 移除 134 新 raw（或还原 data 快照）；无 DB/服务端变更，无需回滚数据。

## 10. 给 lead（≤200 字）

> task-152 收尾：134 raw（4 职业×8 向×8 状态）已接原生 AniTable 逐帧：idle 16t(1,2,3,2)、walk 12t(4–9)、battle_walk 10–15、battle 12t(16–18/17)、run 12t(44–49)、attack 8t（战 19/21/22、法祭 27–30、贼 41/42/40）、hurt 6t(51/50)、die 男 18t/女 14t；已修 MON1_ATTACKED=2→hurt。idle 原生脚底 0.00（全向）；raw 量化≤0.30px；raw bbox 误差≤0.97raw。owner 姿态规则已实现（Follow/Hold/Stop 随和平/战斗/PK；Attack 恒战斗），离线 16/16 PASS。构建源 1c52337 clean：普通 `8979DEC0…`(4,490,752B)、GM `5B0FCEB3…`(4,717,568B)（`D:\BuildTools\merc-anim-native-build-{release,gm}\out\`）。**未实机/未部署**；候选不含影子 c9604f5（部署前需合）；run 不被 MON1 触发；66.67ms vs 主循环 60ms 请定；MVP 无武器甲 overlay。详见 `D:\DragonRajaGM\docs\MERC-ANIM-NATIVE报告.md`。
