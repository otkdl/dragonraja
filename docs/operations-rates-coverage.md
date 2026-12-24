# 工作技能倍率覆盖矩阵（MapServer v1）

日期：2026-12-24；范围：`服务端/Mapserver`；依据：`database/dragonraja.sql` 的 `skillmain` 98 行、`Skill.cpp`、`skill_lsw.cpp`、`SkillMgr.cpp`、`AutoPlayServer.cpp`（行号按实施前 main `6120188`，入口名在实现后不变）。
本文是实现前的服务端覆盖清单；工作技能判定使用运行时 `SkillTbl[skillno].MotherSkillType`，不写死在工种类上。

## 1. 判定与统一公式

- **工作技能判定**：`MotherSkillType` 为 7–22 的工种/生产技能，以及 `SKILL_TAMING`(75)。其他技能（战斗、陷阱、潜行、音乐、鉴定/知识、GM、骑乘等）不属于工作技能，全部工作倍率保持原值 100 路径。
- **R-01 工作技能经验**：仅 `AddSkillExp`（`Skill.cpp`）写入 `skillexp[MotherSkillType]` 前的 `expadd` 乘以 `WorkSkillExpPercent/100`，`round_half_up`；`AddSkillExp2Exp` 仍用原 `hitrate` 和原 `expadd` 计算角色经验，不受影响；之后仍走原 `MAX_JOB_LEVEL`/999999 封顶。100% 不执行缩放，完全保留原路径。
- **R-02 成功率**：仅工作技能最终成功比较用的概率 `hitrate` 乘 `WorkSuccessPercent/100`，`round_half_up` 后截到 0–100；用于输出公式/经验的原基础 `hitrate` 不变。配方路径在 `SkillTargetTypeItemMake` 的成功次数循环中使用缩放后的有效 hitrate。100% 直接使用原值（保留旧代码可能给出 >100 的实际结果）。
- **R-03 产出**：只放大成功后的基础产出数量 `max(1, round_half_up(qty*WorkOutputPercent/100))`；基础 qty=0 不产。材料、工具耐久、成功率、所需等级、配方判断不因本项改变。采集资源点/怪物剩余采集次数按原基础量扣减，不随产出倍率多扣；多产物配方逐项应用。稀有判定/稀有属性生成/额外特殊掉落不读取 WorkOutput。100% 直接使用原 qty，不走额外 RNG。
- **R-02 特别 > 边界**：屠宰(34)/剪毛(41)原代码是 `r > hitrate` 才失败（即 `r <= hitrate` 成功，`hitrate=0` 时 `r=0` 仍成功）。100%时由 `OperationsWorkSpecialSuccess` 保留 `roll <= baseHitrate` 原语义；非100%统一严格 `effective>0 && roll<effective`（等价 `effective<=0 || r>=effective` 失败），修正 +1% 偏移与0命中仍1%成功。其余工作技能原判定为 `r>=hitrate` 失败或 `r<hitrate` 成功/公式，非100%均使用严格 `r<effective`，100%通过 `ApplyOperationsWorkSuccess` 恒等返回原值。
- **R-04 速度**：方案 A，**仅 `WorkSpeedPercent != 100` 的工作技能**启用毫秒路径：`RecvSkillInfo` 设置 `exetime_skill_ms`（`ULONGLONG`，`GetTickCount64()` 截止点），公式 `max(100, round_half_up((Time_judge/10)*1000*100/WorkSpeedPercent))` 毫秒；`exetime_skill_ms != 0` 时旧 `CheckSkillTimeElapsed` 不处理该技能，改由每 150ms very-short tick 的 `CheckWorkSkillTimeElapsed` 结算并清 `cur_skillno`/`exetime_skill_ms`，不会重复结算。**100% 或缺省时不写 ms 字段，走原 `exetime_skill < g_curr_time`、450ms normal_terms/秒级 `g_curr_time` 路径，保留 100% 的旧实际延迟（含1–2s/3–4s粗粒度）**。非工作/战斗技能不写 ms 字段，始终走旧秒级路径。
- **连续工作 2s 门控**：旧 `dwSkillTime=timeGetTime()+2000` 在非100% 工作技能上被独立 `work_skill_gate_ms` 替代：`max(100, round_half_up(2000*100/WorkSpeedPercent))` 毫秒（100%从不使用该字段），不读写/不污染 `dwSkillTime`；使200%连续工作间隔降到1s而不是被旧2s卡住，50%为4s。100%和其它/战斗技能仍走旧 `dwSkillTime` 检查，保持原行为。`AutoPlayServer::QueryWork` 若 `work_skill_gate_ms!=0` 返回其毫秒剩余，否则返回旧 `dwSkillTime` 的毫秒剩余；完成等待优先 `exetime_skill_ms`，100%仍返回旧 `dwSkillTime`/`exetime_skill`。
- **R-05 掉落**：`SkillMgr.cpp` 的 `GT_SKB_FILE`/`GT_SCRIPT` 普通掉落仍按 `NpcDropDrawPercent`（现 10–10000）用 `ScaleOperationsDrawsWithSafetyCap` 缩放；特殊物品、金币直接掉落不走它。新增可选 `[Operations] DropDrawsSafetyCap`（默认 10000，0=关闭；非负整数，非法阻断并报 key）：每次掉落循环期望抽数超过 cap 时截到 cap，并记录 `Operations drop draws capped: site=normal/class expected=... actual=... cap=...`；cap=0 时不限制（若结果超 INT_MAX 仍按原逻辑拒绝）。
- **R-06 金币**：仅对 `GenerateNPCItem2` 中 `if ((rand()%100) < 30)` 内的正数 `iMoney` 乘 `GoldDropPercent/100`（10–10000），`round_half_up`、正数最低 1、按 `INT_MAX` 截断；30% 判定本身和次数不变；`iMoney<=0` 不产生金币；其它金币来源不变。金币与工作产出共用逻辑已拆为 `ScaleOperationsPositiveQuantityWithLimit`：GoldDrop 传 10000 上限，WorkOutput 传 1000 上限。
- **R-07 战斗经验 10000 上限与饱和拆分（R-15）**：仅 `ChangeUpAddExp(useCombatRate=true)` 且 `CombatExperiencePercent` 在新增的 **1001–10000** 区间时走 `ScaleOperationsExperienceTotal` + `ApplyOperationsExperienceChunks`（10–1000 旧范围仍走原 `ScaleOperationsExperience`+`IncExperience` 路径，结果/拒绝条件完全不变；100% 同样不变）：总额按当前 `NPC_Lev_Ref[level].nMaxExp` 边界拆为逐级 chunk，逐笔调用现有 `isLevelUp`（发升级消息/CHR_LOG/SAVE）；到 `MAX_EXP_LEVEL` 后剩余丢弃，累计不超 MAXDWORD（超 MAXDWORD 部分计入 over_maxdword 丢弃），不回绕/负数。每笔有实际发放/丢弃/拆分次数日志 `Combat experience rate applied: ...`。`100%` 与正常单笔可容纳范围仍走原 `IncExperience(nExp*fPlusRate)` 路径，结果不变；非100% 的单次可容纳范围亦等价。`ScaleOperationsExperience` 单值 helper 上限升至 10000（超 INT_MAX 仍拒绝，供旧测试/兼容）。
- 所有倍率只在启动时读取：`[Operations]` 三项（`CombatExperiencePercent`/`NpcDropDrawPercent`/`GoldDropPercent`）10–10000，工作四项 10–1000；缺省100；`DropDrawsSafetyCap` 可省略（缺省10000，0=关闭，0..INT_MAX）；任一非法阻断启动并在日志中指明 key；日志/`operations-loaded.json` 保留旧 `ExperiencePercent`/`DropPercent` 并新增 `DropDrawsSafetyCap`。

## 2. 逐入口矩阵

状态说明：**已接入**=该倍率在此真实入口生效；**不适用**=该入口没有该语义（如无随机判定的确定性操作）；**未启用**=SkillMain 有数据但 SkillMapper/服务端无实际处理函数（本次不造假入口）。

### 2.1 采集/对物动作

| ID | 技能/入口 | WorkSkillExp | WorkSuccess | WorkOutput | WorkSpeed | 依据 |
|---:|---|---|---|---|---|---|
| 21 | Reclaim（`skill_Reclaim`） | 已接入 | 不适用：无随机成败，成功由 reclaim 点/上限决定；hitrate 用于恢复量公式，不缩放 | 不适用：增加 `EarthPower.reclaim` 资源量，不是最终入包物品/金币 | 已接入：非 TABLE 请求走 ms 计时 | Skill.cpp:2652 |
| 22 | Sow（`skill_Sow`） | 已接入 | 不适用：无随机判定；hitrate 仅作 0 值门槛，保留原门槛，不缩放成功量 | 不适用：无物品入包，仅生成种子地物与生长上限 | 已接入 | Skill.cpp:2720 |
| 24 | Havest（`skill_Havest`） | 已接入 | 不适用：成熟即可收，无随机判定（`ReturnSkillProbablity` 只加经验） | 已接入：`amount=min(5, RESERVED0)` 为 base，缩放后掉落；`RESERVED0` 按 base 扣减 | 已接入 | Skill.cpp:2824 |
| 26 | Mining（`skill_Mining`） | 已接入（ReturnSkillProbablity->AddSkillExp） | 已接入：`r >= 有效hitrate` 才失败；输出公式/选表仍用原 hitrate | 已接入：原 `amount` 公式为 base，掉落入包量缩放；`ep->mining` 扣 base（资源点不被倍率加速耗尽） | 已接入 | Skill.cpp:2904 |
| 28 | Fish - Hooking（`skill_Fish`） | 已接入 | 已接入 | 已接入；`ep->fishing` 扣 base | 已接入 | Skill.cpp:2996 |
| 30 | Netting（`skill_Netting`） | 已接入 | 已接入 | 已接入；`ep->fishing` 扣 base | 已接入 | Skill.cpp:3086 |
| 32 | Cutting（`skill_Cutting`） | 已接入 | 已接入 | 已接入；`ep->cutting` 扣 base | 已接入 | Skill.cpp:3174 |
| 33 | Lumbering（`skill_Lumbering`） | 已接入（join 概率路径） | 已接入 | 已接入：原单个结果物品为 base=1，按倍率多次 `AddItemList`，仍只删一个地面原料 | 已接入 | Skill.cpp:3255 |
| 34 | Butchering（`skill_Butchering`） | 已接入 | 已接入 | 已接入：Meat/Skin 各自 base=1 独立缩放后掉落；怪物 `Meat_amount`/`Skin_amount` 各按 base 扣 1；坐骑/无效种族过滤不变 | 已接入 | Skill.cpp:3321 |
| 36 | Digging（`skill_Digging`） | 已接入 | 已接入 | 已接入；`ep->digging` 扣 base | 已接入 | Skill.cpp:3448 |
| 41 | Shear（`skill_Shear`） | 已接入 | 已接入 | 已接入：Wool base=1 缩放后掉落；`Wool_amount` 按 base 扣 1 | 已接入 | Skill.cpp:3538 |

### 2.2 配方/制作/驯养

| ID | 技能/入口 | WorkSkillExp | WorkSuccess | WorkOutput | WorkSpeed | 依据 |
|---:|---|---|---|---|---|---|
| 42/43 | Carpentry/Blacksmithy 及所有 `itemjoin` 配方（`SkillTargetTypeItemMake`，`targettype=TABLE`） | 已接入：每次尝试 `AddSkillExp` | 已接入：`r=(rand()%100)+1; r<有效hitrate`；`iTryMakeCount`、稀有/额外判定不改 | 已接入：每个成功的普通基础产物数量 `DIVIDE_ITEM?1:join.item_amount` 缩放后逐个 `GenerateItem`/入包/落地；`iAttr3` 稀有标记产物保持原数量不缩放；材料删除次数不变；稀有属性成功判定只执行原逻辑，不另加 RNG 或额外物品 | **不适用（无延迟）**：TABLE 请求直接 `SkillTargetTypeItemMake`，不写 `cur_skillno/exetime` | Skill.cpp:1142，1190-1244，1285-1331；skill_lsw.cpp:1192 |
| 42/43 | `skill_Manufacturing` 非 TABLE 分支 | 不适用（stub 直接 return 1） | 不适用 | 不适用 | 不适用 | Skill.cpp:3592，SkillMapper 4847-4856 |
| 44 Cooking / 45 Clothing / 47 Tailoring / 48 Bowcrafting / 49 Fletching / 50 MakePotion / 51 MakeMetal / 52 MakeBottle / 53 Candlemaking | 非 TABLE 单函数为原 stub（返回 `-999` 或 1）；实际 TABLE 配方走上一行 `SkillTargetTypeItemMake` | 仅 TABLE 配方已接入；stub 无逻辑 | 仅 TABLE 已接入；stub 无逻辑 | 仅 TABLE 已接入；stub 无逻辑 | TABLE 不适用；stub 无等待逻辑 | Skill.cpp:3592-3606，4847-4900 |
| 75 | Taming（`skill_Taming`） | 已接入：AddSkillExp 用基础 hitrate 计算后乘经验倍率 | 已接入：`r < EffectiveWorkSuccess(hitrate)`；等级/可驯服/已驯服/绑主条件不变；`hitrate max95` 原本先封顶，100%=原值 | 不适用：`ReturnTamingPoint` 增加 tame 点数不是入包基础数量，不乘 WorkOutput，防止改变驯服阈值语义 | 已接入 | Skill.cpp:3743-3831 |
| 42/43 等制作 | `TryRareItem` 稀有/额外奖励 | 不接入：其内部 `SendSkillExp` 是 rare 累计，不是 AddSkillExp 工作经验 | 不接入：rare 概率/RNG 不变 | 不额外放大：不调用 WorkOutput 改变 rare 类型/次数/额外物品；`iAttr3` 非0的稀有标记产物在主产物循环中保持基础数量，不乘 WorkOutput；其它额外资源/特殊掉落不接入 | 不适用 | skill_lsw.cpp:1192-1341；Skill.cpp:1247 |

### 2.3 未启用/明确排除

| ID | 数据中的入口 | 处理 | 说明 |
|---:|---|---|---|
| 23 | Cultivate | 未启用 | `skillmain` 有行（Mother7，Time15），但 `SkillMapper` 无 case/无 `skill_Cultivate` 实现；保留数据不动 |
| 25 / 35 | Detect Mineral / Detect Herb | 未启用 | 有数据，`SkillMapper` 无对应调用；非采集产出 |
| 27 | Refine | 未启用（stub） | `skill_Refine` 仅 `SendSkillResult(-999); return1`，无成功/产出/经验逻辑；不伪造倍率入口 |
| 29 / 31 / 38 / 39 / 40 / 46 / 54 / 55 / 56 | Baitmaking/Sailing/Herding/Milking/Midwifery/Dyeing/waxing/Repairng/Reutilizing | 未启用 | SkillMain 有数据，但当前 MapServer 无 `SkillMapper` 分发/处理函数（尤其 Repairng=55：未找到实际修理实现）；如后续补实现必须接入统一四倍率与测试 |
| 37 | Makepowder | 未启用（stub） | `skill_Makepowder` 仅 `SendSkillResult(-999); return1` |
| 54 对应 `skill_Oiling` | Oiling 函数（无 SKILL_OILING 常量/分发） | 未启用 | 函数体存在但 SkillMapper 未接入，按不可达路径处理；不能把它计为已覆盖 |
| 65 | Snooping | 明确排除，非工作技能 | MotherSkillType=24，潜行观察他人背包；继续走原 `ReturnSkillProbablity`，WorkSuccess 等不生效 |
| 67 | Merchant | 明确排除，非工作技能 | MotherSkillType=25，无当前生产路径 |
| 74 | Makefire | 明确排除，非工种可选工作技能 | 数据 Select_* 全9；无随机成功/数量；仅点火开关，保留原逻辑 |
| 79-84 / 85-86 | Arms lore / Evaluate / Anatomy / Item ID / Taste / Appraisal / Healing | 明确排除 | MotherSkillType>=30 的信息/知识/治疗；即使部分走 `ReturnSkillProbablity`，`IsOperationsWorkSkill` 返回 false，不受任何工作倍率影响 |
| 1-20, 57-64, 66, 68-73, 76-78, 87+ | 战斗技能/音乐/潜行/陷阱/炸弹/大师/GM/骑乘等 | 明确排除 | MotherSkillType 不在7-22且非75；`ReturnSkillProbablity`/`AddSkillExp` 在这些路径保持原值，WorkSpeed 不写 ms 字段，仍走原秒级战斗/技能计时 |

## 3. 非工作技能与其它边界确认

- 战斗经验仍仅由既有 `CharInfo.cpp::ChangeUpAddExp(useCombatRate=true)` 乘 `CombatExperiencePercent`；工作经验倍率不进入该函数。工作经验的角色经验部分 `AddSkillExp2Exp` 固定原值，不受战斗经验/工作倍率。
- `SkillMgr::GenerateNPCItem2` 两次普通掉落抽数路径继续使用 `NpcDropDrawPercent` + `ScaleOperationsDraws`，公式不变；不覆盖 `GiveSpecialItem`、直接金币、任务/商店/出售金币。
- 金币只改 `GenerateNPCItem2` 的 30% 分支中 `iMoney>0` 的生成数量（`IATTR_MUCH`）；旧币/新币种类选择、>5 硬币粒度只按缩放后的金额走原条件，概率 `(rand()%100)<30` 不动，抽取 `Money_min..Max` 的 RNG 次数不动，不重置/额外消耗随机数。`INT_MAX` 封顶避免 `GenerateItem` 数量溢出。
- 工作技能基础表 `skillmain/itemjoin/skillmaptable`、升级曲线、配方材料、工具耐久、所需等级、战斗暴击/命中/技能概率均不改。
- `operations-loaded.json` 旧字段 `ProcessId/ExperiencePercent/DropPercent` 保持；新增 7 个与 INI 完全同名键。写文件仍用原临时文件+原子替换；写失败仍仅 Fatal 日志不虚报成功。
