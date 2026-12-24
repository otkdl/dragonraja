# task-59 — 自绘 Santa 战斗模式 + 固定拐杖糖（实施与实机自测报告）

**状态：** 已实现并实跑通过（真实 `ACTION_THROW=18` 攻击命中、phase 修复后实拍 windup→strike）；待 QA 独立复核，**未合 main**、未替换用户客户端、未改 DB/共享服。
**基线/分支：** main `69894a2` → `feature/gm-visual2-battle`，worktree `D:\Dragonraja-worktrees\gm-visual2-battle`；功能提交 `f3fc215`。
**最终 exe：** `D:\BuildTools\gm-visual2-battle-build\out\dragonraja-gm.exe`
SHA-256 `534548CB72722A2B2AA0285EEB4BDB786972026776109F782412B042BE5799BF`，4,439,040 bytes。
**隔离客户端：** `D:\BuildTools\gm-visual2-battle-client`（`data` 内含 v2 idle/walk/walkB/battle/attack1/attack2 六个 raw + v1 fallback；`gm-dev.txt gm_visual=1`；供 QA 继续使用）。

---

## 1. 动作枚举（实测 `mytypes.h`，符号名分类）

`ACTION_NONE=0, BASIC_WALK=1, BATTLE_WALK_OWNHAND=2, BATTLE_NONE=3, ATTACK_ONESWORD1=4, ATTACK_ONESWORD2=5, ATTACK_BONG_DOWN=6, ATTACK_BONG_JJIRKI=7, ATTACK_BOW=8, ATTACK_PENSWORD2=9, ATTACK_PENSING1=10, ATTACK_PENSING2=11, RUN=12, ATTACKED=13, DIE=14, MAGIC_BEFORE=15, MAGIC_CASTING=16, SITDOWN=17, THROW=18, HORSE=19, BATTLE_WALK_TWOHAND=20, BATTLE_NONE_TWOHAND=21, ATTACK_BONG_ROUND=22, MAGIC_CASTING2=23, ANGER=24, VICTORY=25`。

> 注：任务文字里的数字整体比实际枚举 +1；代码一律按符号名，不使用任务数字。

分类（`GmDevVisual.cpp`，**自动按 action，无 F9 战斗开关**，用户已确认“角色切换战斗相关模式就出现”）：

| 类别 | actions | 表现 |
|---|---|---|
| idle | 默认 / `ACTION_NONE` | 现有 idle（无杖） |
| walk/run 步态 | `BASIC_WALK`、`BATTLE_WALK_OWNHAND`、`RUN`、`BATTLE_WALK_TWOHAND` | 现有 `[walkA,idle,walkB,idle]`（**不持杖**，按用户确认“战斗才持杖”） |
| **战斗待机** | `ACTION_BATTLE_NONE=3`、`ACTION_BATTLE_NONE_TWOHAND=21` | 新 `gm_santa_v2_battle.rgba`（8方向战斗戒备 + 固定斜持拐杖糖） |
| **攻击** | 全部 `ACTION_ATTACK_*`（4,5,6,7,8,9,10,11,22）、`ACTION_THROW=18`、`ACTION_MAGIC_BEFORE=15`、`ACTION_MAGIC_CASTING=16`、`ACTION_MAGIC_CASTING2=23` | 共用拐杖糖攻击序列：windup=`attack1`、strike=`attack2`（可选 recover=`attack3`） |
| 受击/死亡/情绪 | `ACTION_ATTACKED=13`、`ACTION_DIE=14`、`ACTION_ANGER=24`、`ACTION_VICTORY=25` | 保持现有语义：不匹配 battle/attack 时回 idle（本轮未新增受击/死亡美术）；`SITDOWN=17`、`HORSE=19` 同前（idle/原逻辑） |
| 武器 | 所有自绘状态 | 整身替换在 `PutCharacter` 早期 return，**原武器/投掷物不再绘制**；battle/attack sheet 自带统一红白拐杖糖；idle/walk 保持无杖 |

---

## 2. 实机 trace 定位（关键：攻击其实很短，旧 phase 让画面一直举杖）

用临时 `GM_VIS_ACT` trace（build `9B1E5406`，已从最终 exe 移除）在真实点击攻击时采样：

```
act=18 cf=0 cnt=8 sprc=57 dir=3 peace=1 ... t=73693107
act=18 cf=1 cnt=8 ...                          t=73693184
act=18 cf=2 cnt=8 ...                          t=73693244
act=18 cf=3 cnt=8 sprc=58 ...                  t=73693311
→ 下一帧 act=3 (battle stance)
```

- **真实攻击是 `ACTION_THROW=18`（当前武器/攻击类型；THROW=18 与所有 ATTACK_* 共用同一 phase 逻辑）**，`nCount=8` 但客户端实际只渲染 `cf=0..3`（约 0.28 秒）就回到 act3 战斗待机。
- **不是 GM/阵营/和平拦截**：`peace=1`，trace 正常进入 `act=18`。成功触发条件：HUD“和平”按钮点一次→“战斗”（聊天“转换为战斗模式，采取战斗姿势”，右下角显示“战斗”）；先靠近/选中近身野鼠，再左键点它。
- 失败尝试的真实原因：
  - 点击自己/脚下 → `HeroActionPoint` 选到 Hero 或空地，只有选中/无动作；
  - 点击太远的怪 → `DoHeroAttack()` 的 `TileLineCheck`/攻击范围判断直接 return，不会走过去；超出范围/被挡时只选中不攻击；
  - 先 `clickonly 710 350` 可走近；再点近身目标才进入 `ACTION_THROW`。
- **旧代码根因**：旧 `phase=(cf*3)/cnt`（nCount=8）令 `cf=0,1,2` 全部 `phase=0→attack1`（举杖 windup）；而实际动作只有 cf0..3，所以用户看到“主要都在抬起武器”。修复前 burst 也只拍到 cf3 后回到 battle stance（`hit-3` 等）。
- **修复（`f3fc215`）**：
  - `cf==0` → `attack1`（windup）；
  - `cf>=1` → `attack2`（strike；本动作 cf1..3 全为挥下/击打）；
  - 仅当提供 `attack3` 且到最后一帧才用 `attack3`；未提供时末帧仍 attack2，动作结束下一帧回 `act3` 战斗待机；
  - 保留原游戏攻速/攻击动作时长（不拖慢服务器动作）。
  - **未提供 attack3**：当前 3 张素材（battle/attack1/attack2）已接；recover 由动作结束回 battle stance 完成；以后若提供 `gm_santa_v2_attack3.rgba` 会自动加载并用于末帧（bbox 运行时自动算）。

---

## 3. 战斗素材接入 / 尺度 / 锚点 / 影子

- 新 raw（已复制到 worktree Debug + `gm-visual2-battle-client\data`，并提交进分支）：
  - `gm_santa_v2_battle.rgba` SHA `BFCE0C1C…`（战斗待机，右手斜持拐杖糖+左手护）
  - `gm_santa_v2_attack1.rgba` SHA `8BAE6B7E…`（举杖蓄力 windup）
  - `gm_santa_v2_attack2.rgba` SHA `1E0D4C19…`（挥杖击打/弓步 strike）
  - 768×768 interleaved RGBA；4列×2行；192×384；方向 row-major 0..7；运行时按 alpha>8 **自动计算每张表8方向 bbox**（JSON bbox 与实算一致，无需硬编码新表）。
- **身体尺度校准**（避免“bbox 含高举拐杖→把 Santa 缩小”）：
  - idle 身体~300px→65px；实测 alpha 行宽：battle 身体~242px/bbox247→**targetH=67**；attack1 身体~229px/bbox303（含高举杖）→**targetH=86**；attack2 lunge 身体208/bbox208→**targetH=66**；
  - battle/attack 的 drawH 使用上表（idle/walk 仍 65/既有尺度），保证 Santa 身体和 idle 视觉同高，拐杖不把角色压小。
- **x 锚点**：battle/attack 的 bbox 被拐杖拉宽，不用 bbox 中心；`FootCenterFrac()` 取 **bbox 底部15% alpha 加权质心** 相对 bbox 宽度的比例作为脚底中心，对齐 native 稳定身体中心，避免左右横移。脚底 y=稳定参考帧锚点（task-57 方案，不随逐帧 sp->oy/yl 抖）；固定高度/影复用。
- **影子**：沿用 task-57 `DrawGroundShadow` 软椭圆 + shadow pass 跳过 native base 形影；battle/attack 下同样有落地椭圆影。
- **并存/F9**：`GmDevVisual_SuppressNativeCounselorTag=false`（`[GM]` 与 `[龙族官方]/[向导]` 并存）；F9 自绘/原生两态不变；原生模式走原生 Santa/武器/标签。
- observer 边界照旧：只有 GM_DEV_BUILD 构建对 `IsCounselor()` 角色覆盖；当前普通 Release observer(423ED4FC) 只原生。

---

## 4. 实机触发与回归

### 触发方式（可复现）
1. 起 `gm-visual2-battle-client\dragonraja-gm.exe`，登录 `test01` → 选角 → 城市“最近离线” → 进世界。
2. 点击右下 HUD “和平”按钮（1280×720 坐标约 **1170,680**；PostMessage 点击即可）→ 按钮变“战斗”，聊天区出现“转换为战斗模式，采取战斗姿势/设定成基本战斗模式…”（实际 `peace=1`）→ 立刻进入 **battle stance + 拐杖糖**（`battle-00.png`）。
3. 靠近/选中近身野鼠：先 `clickonly 710 350` 或直接点近身怪；选中后（鼠标 hover 出现“野鼠 …”标签）点击该怪 → 服务器驱动 `ACTION_THROW=18`（cf0..3），Santa 举杖→挥下→回战斗 stance；不造成伤害的测试可用任意近身怪。
4. 若点击怪仅选中不触发：说明不在 range/被 `TileLineCheck` 挡；先走近再点（实测 `clickonly` 后下一击成功）。

### 实拍证据（`D:\BuildTools\qa-hud\battle-trace5\`，trace build 9B1E；最终 534548 去掉 trace，仅同日志差异）
- `battle-00.png`：**down 战斗 stance + 拐杖糖**（peace→battle 后，HUD 右下“战斗”）。
- `atk-2-006.png`：战斗 stance（动作前）。
- `atk-2-007` / `010`：**act18 cf0 = attack1 windup（拐杖糖举起）**。
- `atk-2-011` / `013` / `016` / `017` / `020`：**act18 cf1/cf2/cf3 = attack2 strike（转身/弓步挥下；拐杖糖在手中）**。
- `atk-2-021.png`：攻击完回 **act3 battle stance**。
- **带 action/cf 标注联系表：** `attack-contact-readable.png`（2×5：f006 stance → f007/f010 `act18 cf0` windup → f011/f013/f016 `act18 cf1/cf2` strike → f017/f020 `act18 cf3` strike → f021 stance）；全 26帧标注版 `attack-contact-labeled.png`；原始完整帧 `atk-2-000..120.png`。
- trace 文件：`D:\BuildTools\gm-visual2-battle-client\wide_trace.log`（`GM_VIS_ACT` 行；最终 exe 已移除该临时日志）。
- **down 攻击帧本轮未命中**（多次点下方怪为超出范围/自身，表现为只走近/不攻击）；已覆盖 **dir3 斜向/背向** 的真实 windup→strike→recover；down 的 battle stance 已拍。QA 可用 `clickonly→atk` 补 down/其他方向。

### 回归（最终 exe `534548CB…`）
`D:\BuildTools\qa-hud\battle-final-self\`（`verify-visual2-self.ps1`，GM-only）：
- 登录→选角→城市→世界成功（`WORLD_VISIBLE=True`），`VISUAL2_SELF_DONE`。
- `W2-world-custom-hover.png`：**金色 `[GM] Rei` + 原生 `[龙族官方]` 并存**、8方向 idle 自定义 Santa（无杖，符合“战斗才持杖”）。
- `P0-panel-custom.png` / `P1-panel-native.png` / `P3-panel-custom-again.png`：F9 外观显示 自绘↔原生即时切换文案/状态正确。
- `W1-world-native-hover.png`：原生模式无[GM]/原生外观；`W3-world-after-off.png`：F9 OFF → 普通外观、无[GM]/官方标签。
- **DB/IME**：本功能只改 `GmDevVisual.cpp` + 3 个 raw，无 DB/协议/IME/char 逻辑改动；未写 DB/未动真实库；temp DB 仍 3/11/0（lead/QA 管理）。IME 相关代码未触碰，沿用 task-52/55 既验修复。
- 首轮操作错误产生的 `battle-run1/2` 等只作调试记录，**不作为攻击证据**；trace1 确认了 `THROW=18` 与旧 phase 根因。

---

## 5. 已知边界 / 待 QA
- **DOWN attack** 本轮未拍；斜向 dir3 已覆盖。`attack-contact-readable.png` 中 strike 帧为 back/斜向视角，已能看到杖从举起→挥下；QA 可换近身目标补 down。
- 只有 battle/attack1/attack2 三张素材，无 attack3；recover 末帧用 attack2 后回 battle stance；如加 `attack3` 自动接入（可选）。
- 当前角色攻击动作实测为 `ACTION_THROW=18`；`ACTION_ATTACK_*`/`MAGIC_*` 等走完全相同的分类/phase 逻辑（代码按符号名），但本轮没有实际触发其他攻击枚举的实机图。
- observer：GM_DEV observer 未跑；普通 Release observer 只原生（边界同 task-56）。
- 原武器/投掷物已被整身替换隐藏；idle/walk 无杖是用户确认设计；battle/attack 持同一拐杖糖。
- 未合 main、未替换用户 76C28B46、未占 env；测试进程已关闭，可交 QA。

## 6. 交付路径
- 提交：`f3fc215`（代码+3 raw）；报告见本文件后续 commit。
- 最终 exe：`D:\BuildTools\gm-visual2-battle-build\out\dragonraja-gm.exe`（SHA `534548CB72722A2B2AA0285EEB4BDB786972026776109F782412B042BE5799BF`，4,439,040B）。
- 隔离运行：`D:\BuildTools\gm-visual2-battle-client`（exe + 6 raw + gm-dev.txt）。
- 证据：`D:\BuildTools\qa-hud\battle-trace5\`（真实攻击帧+联系表）、`battle-trace4/5`（登录/战斗 stance/trace）、`battle-final-self\`（F9/ON-OFF回归）；脚本 `battle-interactive3.ps1`（`clickonly→atk` 快速抓帧）、`verify-visual2-self.ps1`。
