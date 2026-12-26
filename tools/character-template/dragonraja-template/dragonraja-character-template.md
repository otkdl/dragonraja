# DragonRaja 角色制作模板（默认素体拼图模板 → 一次重绘职业服饰 → 切分/注册/校验）

> task-141（MERC-ART-TEMPLATE），2026-12-26。适用：给本游戏 1280×720 世界的默认透视角色做/改造型（四职业佣兵、酒吧 NPC、后续新 NPC）。
> 本机资产与脚本根：`D:\BuildTools\merc-art-template-assets\`，本目录副本：`dragonraja-template\`；证据图：`evidence\`；报告：`D:\DragonRajaGM\docs\MERC-ART-TEMPLATE报告.md`。
> 交付 commit：worktree `D:\Dragonraja-worktrees\merc-art-template` @ `78f6a389117acffc31f752a39a92d90ae18238a3`（clean；5 点版 `0373113` + 追加 run/hurt/die；文档 commit 随后，不改 `Client/Debug`）。构建源=78f6a38（`gitDirty=false`）。

## 0. 一句话流程（下次照做）

1. **审计实际角色结构**（不要凭空假设）：默认 PC 素体 = `D:\DragonRajaClient\Char\001000.spr`（男，75 帧/向）与 `000000.spr`（女，75 帧/向）；状态/帧映射来自 `D:\DragonRajaClient\char\001AniTable.bin` / `000AniTable.bin`（26 action × 40 帧表）。**“不穿衣服拼图”只是用户的例子**：实际该游戏默认角色就是“素体 SPR + 可换装/武器 accessory 图层”，所以直接用默认素体作为“基础身体层”，无需也不应自行露骨化/重绘裸体。
2. `scripts/build_gender_templates.py`：按性别把默认素体按**同一网格/同一比例/同一脚底基线**拼成模板拼图（男模板→战士/法师；女模板→祭司/盗贼）。颜色纯绿 #00FF00、无文字网格线。
3. `scripts/seedance_once.py`：**每个职业只做 1 次整张重绘**（Seedance `zhenzhen-image-nb-3-lowprice`，1k，1:1；输入 = 性别素体模板 + 2001 key-art 风格参考 + 该职业 2001 设定参考）。禁止按方向/按状态独立生成。
4. `scripts/cut_once.py`：按模板固定网格切分 → 绿幕 key/去溢色 → 统一脚底锚点与**每职业一个共同 scale** → 输出 768×768 raw；**同一基底**派生 idle 呼吸帧 / bar 呼吸帧；2001 bust 独立生成 168×196。
5. **ext 状态（run/hurt/die；用户最新澄清）**：`scripts/build_ext_templates.py` 用原生素体 run46/48、hurt51/50、die53/51/50/52 拼 `ext run_hurt` / `ext die` 8×4 模板 → `scripts/seedance_ext.py` 每职业 2 次整张重绘 → `scripts/cut_ext.py` 切 32 raw（run/run2/hurt/hurt2/die1–4）→ 接 `ACTION_RUN/ACTION_ATTACKED/ACTION_DIE`。
6. `scripts/verify_template.py`（`655 PASS / 0 FAIL / 4 NOTES` 才可交付）→ `scripts/render_evidence.py` + `render_evidence_ext.py` 出离线证据 → 构建 → 实机/独立 QA。

## 1. 状态 / 武器审计（实际游戏 vs 佣兵，必须先做）

默认 PC `AniTable` 26 action（男 001 / 女 000 完全同构；`nCount` 与 `cFrames` 完整数据见 `dragonraja-template\state_audit.json`）：

| action | 名称 | nCount | 不同帧 | 循环 | 说明 |
|---:|---|---:|---|---|---|
| 0 | idle | 16 | 1,2,3 | loop | cFrame=1×4,2×4,3×4,2×4 @15fps → 4 姿态、267 ms/姿态、1068 ms 循环 |
| 1 | walk | 12 | 4–9 | loop | 6 姿态 ×2 tick |
| 2 | battle_walk | 12 | 10–15 | loop | 战斗走 |
| 3 | battle | 12 | 16,17,18 | loop | 战斗待机 |
| 4/5 | attack_sword1 / sword2 | 8 | 19,21,22 / 19,21–26 | once | 1H 剑近战 |
| 6/7/22 | attack_bong_down / jjirki / round | 8 | 27–30 / 31,33,34 / 71–74 | once | 钝器/斧/锤类 |
| 8 | attack_bow | 8 | 35–37 | once | 弓 |
| 9/10/11 | pensword2 / pensing1 / pensing2 | 15/8/8 | 38–40 等 | once | 枪/刺剑类 |
| 12 | run | 12 | 44–49 | loop | 6 姿态 ×2 tick（与 walk 不同帧！） |
| 13 | attacked (hurt) | 6 | 50,51 | once | 受击后退 |
| 14 | die | 18(男)/14(女) | 50–53 | once | 倒地（52 为躺地帧，男 18 帧） |
| 15/16/23 | magic_before / casting / casting2 | 8/5/9 | 53,54 / 55 / 42,43 | loop/once | 施法前/施法/二段 |
| 17 | sitdown | 9 | 56 | loop | 坐姿（原生无凳；d0 正面腿部遮住凳、背面 0.6–0.7 站高） |
| 18 | throw | 8 | 57–59 | once | 投掷 |
| 19/20/21 | horse / battle_walk_twohand / battle_none_twohand | 2/12/12 | 60,61 / 62–67 / 68–70 | loop | 骑乘/双手武器 |
| 24/25 | anger / victory | 6/22 | 60,61 / 20,41–43 | loop/once | 表情/胜利 |

**原生坐姿高度律**（frame56 / frame1 的 bbox 高比，实测）：男 `[0.97,0.91,0.81,0.71,0.66,0.71,0.82,0.93]`；女 `[0.95,0.91,0.79,0.66,0.61,0.65,0.78,0.91]`。→ 坐姿总高按朝向自然变矮（背面约 0.61–0.66），**“同身体尺度、总高可不同”**；V5 把 bar 全向做成近等高（0.93–1.02）反而不符合原生规律。

**武器矩阵 → 佣兵子集**（不要求佣兵覆盖全武器）：
- 默认 PC 全矩阵：剑、钝器/锤/斧、弓、枪/刺剑、投掷、魔法/施法（见上表）。
- 佣兵受职业武器限制，只生成/接入所需战斗：战士=大剑近战（attack1/attack2/battle，**无盾/弓/法杖**）；法师=法杖施法/攻击（battle/attack1/attack2，**无近战武器/弓**）；祭司=圣杖（battle/attack1/attack2，**无弓/盾**）；盗贼=双匕近战（battle/attack1/attack2，**无短弓**——2001 设计为双匕）。
- 本次每个职业 1 次重绘模板含 `idle / walk / battle / attack1 / attack2 / bar` 6 行；`attack1` 用默认 sword1 windup(19) 结构、`attack2` 用 strike(24) 结构 → 统一“起手/命中”两段；职业武器在 2001 参考中已确定，整张 48 格同一武器/甲胄。

**佣兵当前接入 vs 缺口（诚实清单）**：

| 状态 | 默认 PC 帧源 | 佣兵现状（本次后） | 缺口/后续 |
|---|---|---|---|
| idle | 1,2,3 @4tick | **已接**：ST_IDLE + idle1/2/3 呼吸循环（267ms/相，3 个不同姿态 0/1/2） | — |
| walk | 4–9 | ST_WALK 单步态帧 + idle 交替（沿用旧 [walk,idle,walk,idle]） | 未做多 phase walk |
| run | 44–49 | **已接**：ST_RUN/ST_RUN2（原生 run46/48 重绘，2 步态交替 loop；ACTION_RUN 已移出 walk 映射） | 可升级为 3+ 步态逐帧 |
| battle / attack1 / attack2 | 16–18 / 19,21,22 / 24–26 | ST_BATTLE / ST_ATTACK1 / ST_ATTACK2，按当前 action 帧映射 | 仅 8 向单帧；无连续挥砍 phase |
| hurt | 13: 50,51 | **已接**：ACTION_ATTACKED → ST_HURT(51)/ST_HURT2(50)（2 帧，once） | 若实际下发其它动作名需实机确认；可扩 3 帧 |
| die | 14: 50–53（52 躺地） | **已接**：ACTION_DIE → ST_DIE1..4（53→51→50→52，末帧躺地保持，不循环/idle）；复活回 idle/其它动作 | 实机确认 ACTION_DIE 保持/实体未立即 despawn；可升级 6+ 相 |
| bar | 17: 56 | **已接**：ST_BAR + ST_BAR2 稳定 2 帧呼吸（534ms/帧），bar==bardrink | d0 无凳/背面矮=原生规律；如实机觉得 d0 像站再单独补凳 |
| 其他武器/施法 | magic 15/16/23 等 | 未单独接入；法师/祭司战斗用 attack1/attack2（法杖动作） | 若要做施法读条，再按 magic 帧组做一套 |

> 结论：**模板必须列全状态**；佣兵只需要职业限定子集。5 点 + 一次重绘主路线 + run/hurt/die 均已落盘/接线；施法读条/walk·attack 多 phase 仍未做（明确列出）；实机未验。

## 2. 默认素体模板（`build_gender_templates.py`）

- 源：`001000.spr` 男 / `000000.spr` 女（只读）；每向 75 帧；帧为 RGB565 RLE。
- 行（6 行，8 列方向 d0..d7：正/右下/右/右上/背/左上/左/左下）：
  `idle=j1`, `walk=j6`, `battle=j17`, `attack1=j19`, `attack2=j24`, `bar=j56`。
- 模板几何：1024×1020，cell 128×170；每性别**一个共同 scale**（男 maxh=72→2.083；女 71→2.113）；脚底基线 y=160、水平居中 x=64；纯绿 #00FF00；无文字/无网格线（防模型复刻文字）。
- 产物：`templates/base_{male,female}_repaint_8x6.png`（重绘输入）、`base_{male,female}_mosaic_full.png`（8向×16帧参考全图：idle 1/2/3、walk 4–9、battle 16–18、attack1 19/21/22、attack2 23–26、bar 56）、`base_{male,female}_repaint.json`（geom/帧号/sha）。
- 为什么不是逐帧 AI：一次重绘继承同一素体的朝向/姿态/比例/脚底/镜头；8 向与状态自然一致。
- 性别映射：战士/法师=男；祭司/盗贼=女（与 V5 默认基底分配一致）。

## 3. 一次重绘（`seedance_once.py`）

- 模型：`zhenzhen-image-nb-3-lowprice`，`metadata.resolution=1k`，`size=1:1`（用户未要求更高；1k 下每格 128×170、角色约 140px 高，最终显示仅 76px，足够）。
- 输入：`[性别素体模板, 2001 key-art 风格参考(ref_asset), 该职业 2001 idle 设定参考]`；prompt 明确 “Image 1 = BODY/POSE/DIRECTION/GRID 8×6（idle/walk/battle/attack1/attack2/sit）；Image 2 = 画风；Image 3 = 服饰/角色身份，不得照抄其网格/姿势；48 格同一角色；纯绿底无影无字；row6 坐三脚木凳、与站姿同身体尺度”。
- 结果：4/4 成功（warrior `agent_1fc1…`、mage `agent_adbf…`、priest `agent_e7fd…`、rogue `agent_68f5…`；每张 ¥0.09；`seeds/<cls>_once.png`，sha 见 `compose_meta.json`）。一次通过，8×6 格全部保持，未见缺格/串行。
- 失败模式：模型某格缺失/串位/多画 → 不要逐帧补抽；重跑整张（同模板同 prompt）或降低行数分块（同模板同设定分状态组重绘），再切分。

## 4. 切分/锚点/注册（`cut_once.py`）

1. 按 128×170 固定网格切 8 列 × 6 行；绿幕 key（G−max(R,B) 阈值 28–62）、alpha、去溢色。
2. **每职业一个共同 scale**：`scale = 250 / idle_d0_bboxH`（warrior/mage/rogue 1.7606；priest 1.7730）；所有站立行动态行同 scale（不按 bbox 各自缩放 → 不缩水/不放大）。
3. 脚底锚点：**lower-body mass centroid**（最低 25% 不透明区域的 alpha 加权 x 质心）= 96、最低不透明行=361（bottom=362）。取整/缩放后迭代 8 次校正，直到 `|cx−96|<0.5` 且 bottom=362。非对称武器/衣摆不会把锚点拉偏。
4. idle/walk/bar：**零裁切**（两侧留 2px 透明边；个别过宽方向自动缩到能容纳，如 mage walk d5 约 −6%）。
5. battle/attack1/attack2：武器尖可触 cell 侧边（允许 ≤60 列溢出、实测边缘行最大：battle 69 / attack1 55 / attack2 73 行；top/bottom=0）——沿用旧 attack2 ≤96 行的约定，**仅动作态**，报告为残余风险。
6. 输出 768×768×4 raw（4×2 cell 192×384，2,359,296 B/张）：
   `idle, walk, battle, attack1, attack2, bar`（6 张）+ `idle1, idle2, idle3`（呼吸）+ `bar2`（呼吸）+ `bardrink`（=bar 字节复制，仅兼容）+ `bust`（168×196）= **12 张/职业**；另 ext 8 张（见 §4.1）= **20 张/职业，80 文件，179,833,344 B**。
7. `bardrink` 不再作为独立画面，只是 bar 的字节复制（`DR_MERC_BAR_ANIM` 旧 A/B 已删）。

### 4.1 ext 状态（run / hurt / die；`build_ext_templates.py` + `seedance_ext.py` + `cut_ext.py`）

- 模板：cell 128×256、8 向列 × 4 行、1024×1024、s_ext=2.0、基线 y=230、居中 x=64、纯绿无字。
  - `ext run_hurt` 行：run46、run48、hurt51、hurt50（原生 AniTable run=44–49、attacked=50/51）。
  - `ext die` 行：die53、die51、die50、die52（原生 DIE 50–53；52=躺地）。
- 重绘：每职业 2 次整张（与主素材同 2001 参考/同角色设定）；`seeds/<cls>_ext_{run_hurt,die}.png`（8/8 成功）；禁止逐向。
- 切分：**逐向按模板 ink 高归一**：`scale = targetH / genH`，`targetH = idle_raw_H[d] × (tpl_ext_inkH[d]/tpl_idle_inkH[d]) × (main_s/2.0)`（模板 ink 高用同 green-key 实测）→ 实测 body 高比 **0.925–1.002**（die4 0.84–1.00）；
  - run/run2/hurt/hurt2/die1/die2：**lower-body mass 锚点** x=96、bottom=362（脚轴同 idle/walk；err≤0.5 raw）；宽幅武器/披风允许 ≤48/52 列侧边截断（实测最大 55 列）。
  - die3：bbox 居中 x=96、bottom=362；允许 ≤40 列触边。
  - die4 躺地：bbox 居中、**不裁切**（缩到能容纳；每职业 1–4 格，body 0.84–1.00，记录 `ext_meta.json`）。
- 接线：`ST_RUN/ST_RUN2`（`ACTION_RUN`，`((cf%cnt)*2)/cnt` 奇偶交替，loop；已从 IsWalkingAction 移除）；`ST_HURT/ST_HURT2`（`ACTION_ATTACKED`，按帧前/后 half，once）；`ST_DIE1..4`（`ACTION_DIE`，按帧 4 等分；末相躺地保持，不循环/不落 idle）。shadow 用当前 pose（idle/bar 呼吸仍用基帧）。
- 校验：B ext 锚点（run/run2/hurt/hurt2/die1/die2 mass ≤2 raw，实测 ≤0.50；die3/die4 bbox ≤1.5，实测 0.50）；bottom==362；die4 零触边；G3 ext 高比（run/hurt/die1–3 ∈[0.92,1.08]；die4 ∈[0.84,1.08]）与截断预算（≤56 列）；E 断言接线；`ext_meta.json` 记录缩放/边缘。
- 证据：`ext_<cls>_frames_2x.png`、`run_<cls>_8dir_anim.gif`、`hurt_<cls>_8dir_anim.gif`、`die_<cls>_8dir_anim.gif`。
- 未验：实机 `ACTION_RUN/ACTION_ATTACKED/ACTION_DIE` 是否下发、`MERC_STATE_DEAD` 时实体是否保持（若服务端立即 despawn，die 不可见）。

### 4.2 ext 最终归一/脚轴/裁切实测（78f6a38）

- 高归一：`targetH=idle_raw_H[d]×(tpl_ext_inkH[d]/tpl_idle_inkH[d])×(main_s/2.0)`；`scale=targetH/genH`；实测 body 高比 **0.925–1.002**（run/hurt/die1–3 全部 ±8% 内；die4 0.84–1.00 躺地缩到容纳）。
- 锚点：**run/run2/hurt/hurt2/die1/die2 = mass（脚轴/身体轴 96，同 idle/walk；err≤0.5 raw）**；die3/die4 = bbox；608 格 bottom=362。
- 裁切：**103/256 ext 格有侧边截断（run 14/32、run2 23/32、hurt 11/32、hurt2 17/32、die1 10/32、die2 18/32、die3 10/32、die4 0/32）**；最大 55 raw 列≈16.7px（warrior run d5 披风）、最大 86 边缘行（priest run2 d5）；未截断 153/256；die4 零裁切。这是保脚轴+满高度的代价；清单见 `ext_meta.json`。
- 构建：普通 `B15599B0…`（4,489,216B）/ GM `D18E0F11…`（4,716,032B），gitHead=78f6a38, dirty=false。

## 5. 影子：参照原生（不是软椭圆）

源码事实（`char.cpp` / `Hong_Sprite.cpp`）：
- PC：`PutCompressedImageShadow(x−Mapx−1, y−Mapy−3, sp)`；NPC：`PutCompressedImageShadow(x, y−5, sp)`。
- `PutCmprsImgNOTClipingShadow565`：`x+=yl/2; y+=yl/2;`（**整个剪影向右下平移半身高**），对剪影像素 `dst=(dst&0xF7DE)>>1`（每通道减半 ≈ 50% 变暗，二值剪影，不是圆/椭圆）。
- 默认男/女 64–69px → 影偏移约 (+32,+30)。**旧 V5 的 `DrawGroundShadow` 软椭圆（rx≤22, ry=4, α96, 居中脚下）已删除。**
- 佣兵走 `h_DisplayNPC` 路径（bar NPC 与雇佣兵同）：取 NPC 规则 `(+yk/2, +yk/2−5)`，yk=世界身体高 kWorldH=76 → **偏移 (+38,+33)**；像素规则 `factor = 1 − 0.5*coverage`（3×3 抗锯齿覆盖），在**early shadow pass (`shadow==0`)** 用**同一 cell** 绘制 → 与原生一样被 tile/屋顶/前景遮挡；呼吸帧固定用基帧画影（影子不随呼吸动）。
- 证据：`evidence\shadow_native_vs_merc_2x.png`（默认男/女 j1、j56 原生影 vs 旧椭圆 vs 新剪影）；代码：`GmDevMercVisual.cpp BlendCellShadow()`。
- 注意：原生影视觉上“很大、偏右下”，这是游戏本身风格；默认男女、坐姿均如此。

## 6. idle 呼吸循环（同一基底派生）

- 原生：4 姿态（帧 1,2,3,2）× 4 tick @15fps → 1068 ms；`cFrame` 中 1 与 3 是不同姿态、2 出现两次。
- 实现：`idle` 基帧；`idle1/idle2/idle3` = `warp_lift(peak=3/6/3 raw px)`：输出行 y 采样 `y + d(y)`，`d` 在 y≥287（膝以下）为 0、向上 smoothstep 到峰值（top_y=150 以上满幅）。**行 ≥287 逐字节相同**（脚/小腿/脚底/锚点不动），仅胸/头/臂/武器上移，无水平位移。
- 时间：267 ms/相，4 相循环 1068 ms；`DR_MERC_IDLE_ANIM=0` 回退静态 idle。
- 相位：`idle(0) → idle1(+3) → idle2(+6) → idle3(+3) → idle`；**idle1 与 idle3 逐字节相同** → 实际 3 个不同姿态（0/1/2/1），与原生 1,2,3,2 同构。
- 校验：顶部（alpha>24 软边）实测抬升约 0–3 / 3–6 / 3 / ...，`verify_template.py` C 组逐向断言；`warp_lift` 下限行完全相等；foot anchor & bottom 不变；无边框 alpha。证据：`idle_frames_<cls>_2x.png`（4 行 × 8 向）、`idle_<cls>_8dir_anim.gif`（267ms/帧）。
- 实机可见性：76px 下峰值约 1.8px（raw 6px）；离线 2×/GIF 看明显，实机未逐帧验证（见报告）。
- 局限：纯竖向呼吸，无衣摆/武器独立摆动；若实机觉得弱，可升 peak 到 7–8 raw 或加 ±2 raw 水平 sway（需重跑 cut/verify）。

## 7. bar 坐姿：同身体尺度 + 稳定 2 帧

- `bar` 行来自模板 row6（原生 sit 帧 56）；**共同 scale × `BAR_BOOST=1.07`**：种子本体头宽已≈同尺度（d0：warrior 121 vs idle 106 @1.10；除 1.10 后≈110 vs 106），×1.07 用于补偿 Seedance 把带凳坐姿画缩约 6%，并使 d0 含凳总高≈站高（实测 bar/idle d0：warrior 1.008、mage 0.980、priest 1.048、rogue 1.040；显示 74.5–79.6px vs 站 76px）。
- 身体尺测（d0，raw，after）：头宽比 bar/idle：1.113 / 0.991 / 1.000 / 1.078；肩宽比：1.133 / 0.942 / 0.828 / 0.868；头颈高比：1.000 / 0.982 / 1.055 / 1.036。**对比 before(V5)**：头宽比 0.656/0.603/1.089/0.667、肩宽比 0.667/0.697/0.945/0.727 → 战士/法师原先坐姿人物明显小，已修正到同尺度量级（祭司/盗贼坐姿肩略窄是姿态）。
- 8 向总高：**按原生坐姿规律自然变化**（bar/idle 实测 vs 原生×1.07，max 偏差 0.068/0.084/0.059/0.071；背面 d4 ≈ 0.68–0.76 站高）；不再像 V5 那样全向 240 等高。→ 不能再声称“bar bbox CV 改善”：before 0.011 → after 0.141，但与原生规律一致，属“更真实”而非缺陷；如实列表。
- 锚点：bar 用 **bbox 水平居中**（而非 mass centroid）→ 全向左右 extent ≤ 22.8/23.1（旧 20.4/21.6；点击窗 ±24 内）；最宽 mage d7 缩到 ≤152 raw（约 −6%）。竖直 extent top ≤81.2px、bottom ≤1.3px，均在 [-96,14]。
- 2 帧稳定循环：`bar`（基帧）↔ `bar2`（同基帧 `warp_lift(peak=5, yk=270, top_y=200)`）：**行 ≥270（凳/座面/臀/大腿/靴）逐字节相同**；上部（胸/头/臂/杯）上移 5 raw（≈1.5px 显示）；**534 ms/帧**（2 个原生 tick）。旧独立两帧 `bar↔bardrink` 跳动循环已删；`DR_MERC_BAR_ANIM=0` → 固定 `bar` 单帧。证据：`bar_frames_<cls>_2x.png`、`bar_<cls>_8dir_anim.gif`。
- 残余：d0 正面被腿遮住凳（原生 d0 坐姿同样正面看不出凳；实机若像站，可单独补凳腿）；d4 背面只露头肩+凳（高 53–55px），属坐姿背面遮挡；若 QA 认为不可接受，后续用“V5 bar 8向坐姿为结构模板”单独重绘 bar 行（同设计参考）。

## 8. 8 向/状态一致性

- 来源：每职业 **1 张 8×6 种子**（4 张总计）→ 8 向×6 态出自同一画面：同一脸/发型/甲胄/配色/武器/头身；切分共享同一 scale/锚点。不是 V5 的 24+ 张独立抽卡。
- 量化（`verify_template.json`）：
  - idle 8向 bboxH CV：before 0.033 → after 0.034（持平；但 before 各职业主差在 mage 0.069 → after 0.034；warrior 0.017→0.040 略变差）；walk 0.014→0.036；bar 0.011→0.141（原生坐姿规律，见 §7）。
  - 饱和度 CV：idle 0.067→0.057；walk 0.060→0.045；bar 0.064→0.047（配色更统一）。
  - 视觉：before_after_* 图显示 after 8 向同一角色/甲胄/武器；V5 的换人/换甲/发色差异明显。
- before 8向 bboxH 实测（V5 50ee8f7 raw，76/250 换算）：mage idle 227–267、priest 234–265、warrior 246–258、rogue 247–252 → 用户“不同角度大小不一”的量化证据；after idle 225–261（warrior 225–254、mage 232–261、priest 234–259、rogue 232–257），高度变化主要来自侧/背姿态与武器，同一 scale。
- 证据：`after_<cls>_states_gamescale_2x.png`、`before_after_<cls>_idle_walk_bar_2x.png`、`template_to_result.png`。

## 9. 头像/职业窗 bust（与游戏内 sprite 分离）

- `gm_merc_<cls>_bust.rgba`：**168×196 RGBA 不透明整卡**（131,712 B），来自 `merc-art-2001-assets\out\gm_merc_<cls>_idle.rgba` d0 头肩裁剪（top−8 起 120px 高、x 96±60）LANCZOS 放大到卡内尺寸、叠职业色底+金边（与旧 DrawPortrait 同款）。
- 与 V5 iso 裁切 **MAD 53–67**（显著不同）→ 职业窗用 2001 美型写实设定，世界 sprite 用默认素体透视，**不强行一致**（用户点 4）。
- C++：`DrawPortrait(style==1)` 优先 `LoadBust()` 1:1 逐像素 blit（非 1280×720 时 nearest 映射）；缺 bust 文件回退旧 idle d0 crop。GM 面板小卡（56×106, style==2）仍用世界 idle d0。
- 残余：priest 边缘轻微绿边（继承 2001 源）；与 2001 preview 卡为像素级复刻（正确卡框重比 MAD 0.75/0.86/0.83/2.04，rogue 2.04 为 preview 右缘 1px 差）；与 2001 idle d0 裁切 MAD 0.4/1.1/0.9/0.8；与 V5 iso 裁切 MAD 53–67。
- 证据：`bust_preview_2x.png`、`bust_<cls>_168x196.png`。

## 10. 校验门槛（`verify_template.py`，本次 **655 PASS / 0 FAIL / 4 NOTES（G 组一致性指标仅 NOTE，非门槛）**）

| 组 | 检查 | 门槛 |
|---|---|---|
| A | 76 张世界 raw 768×768×4=2,359,296B（44 主 + 32 ext）；4 张 bust 168×196=131,712B | 全过 |
| B | 锚点：idle mass-cx |err|≤1；walk ≤11；bar bbox-cx ≤1；action mass-cx ≤1.5；run/hurt mass-cx ≤2；die bbox-cx ≤1.5；bottom==362（608 格）+ 边缘裁切（含 ext ≤96 行、die4 零触边）+ 点击窗：bar 全向 L/R≤24、T≤96、B≤14 | 全过（bar L22.8/R23.1/T79.65/B1.22） |
| C | idle 4 帧：行≥287 逐字节相同；foot/bottom/低带质心不变；顶部抬升 2–3 / 4–6 raw；4 相闭环；idle1==idle3（如实 3 姿态） | 全过 |
| D | bar2：行≥270 逐字节相同；锚点/凳底不变；顶部抬升 3–6 raw；bar==bardrink 字节相同 | 全过 |
| E | C++ 影子=50% 剪影 + NPC (+38,+33)，旧椭圆已删，早 pass/基帧；267ms/534ms；env 回退；run/hurt/die 接线断言；源码干净 UTF-8 无 BOM/乱码 | 全过 |
| G3 | ext 逐向高比：run/hurt/die1–3 ∈[0.92,1.08]、die4 ∈[0.84,1.08]；ext 侧边截断 ≤56 列；clip 清单在 ext_meta | 全过（高比 0.925–1.002，die4 0.84–1.00；103/256 格截断≤55 列） |
| F | bar vs idle 头宽/头颈高/肩宽比（0.80–1.30 带）+ bar 总高 ≥0.98 idle | 全过 |
| G | 来源=1 seed/职业；idle d0 bboxH=250；G2 bar/idle 向高比 ≈ 原生 sit/idle×1.07（max diff ≤0.16）；饱和度 CV 报告 | 全过（G2 max diff 0.059–0.084） |
| H | bust 不透明、2001 源存在、C++ LoadBust | 全过 |

`verify_template.txt` 中 G 组（含 bar/walk bboxH CV）仅为 **NOTE**，不计入 PASS/FAIL 门槛（本次 PASS 655 / FAIL 0 / NOTES 4）；解释见 §7/§8。

## 11. 常见失败与修复

| 现象 | 根因 | 修复 |
|---|---|---|
| 8 向像不同人/换甲 | 按方向/状态独立抽卡 | 一次重绘整张性别模板；禁止逐方向生成 |
| 影子像贴片/不随默认 | 自绘软椭圆 | 原生剪影规则：半身高右下偏移、50% 暗、早 pass、基帧 |
| idle 只是静帧/抖动 | 没有帧；或独立两帧 | 同基底 `warp_lift`：膝以下逐字节相同、仅上部 0/3/6/3 raw；267ms；回退 env |
| bar 两帧凳/脚跳 | 独立生成 bar/bardrink | 同基帧 warp：行≥270 冻结；bar2 派生；534ms；旧 A/B 删 |
| 坐姿明显小 | bar 用 240/250 统一高度 + 坐姿图本身小 | 同模板共同 scale、bar ×1.07、头/肩/头颈高实测；方向总高按原生坐姿律 |
| bar 点击不到/窗破 | bar 按下肢 mass 居中导致 bbox 偏心（mage d7 24.6>24） | bar 改 bbox 居中、最宽格缩到 ≤152 raw；verify 加 click 断言 |
| 锚点漂/武器被拉偏 | bbox 中心/下肢 thick-run 不稳定 | lower-body mass centroid（站立）+ bbox 居中（bar）+ 迭代校正；动作态允许武器尖触边并记录 |
| 坐姿 d0 像站/无凳 | 原生 d0 正面腿遮凳 | 如实说明；实机不接受则单独按 V5 bar 8 向模板重绘 bar 行 |
| Seedance 502/超时 | MCP 网关抖动 | retry 8 次/2s（本次首调 502 后 OK）；不要换模型；不要用逐帧生成替代 |
| 头像还是 iso 脸 | DrawPortrait 仍裁 idle | style==1 优先 LoadBust 2001 卡；缺文件才回退 |
| 只改 exe 不换 data | loader 优先 ./data | 部署必须同时写 80 raw（76 世界+4 bust）到 data（并备份旧 28；本任务未部署） |

## 12. 本机命令（下次一条链）

```powershell
$py='C:\Users\DELL\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
$A='D:\BuildTools\merc-art-template-assets'
& $py "$A\scripts\build_gender_templates.py"        # 素体 -> 8x6 模板 + 16 帧参考全图
& $py "$A\scripts\seedance_once.py" submit         # 4 职业各 1 次整张重绘（需 SEEDANCE_MCP_TOKEN）
& $py "$A\scripts\seedance_once.py" poll --wait 300
& $py "$A\scripts\cut_once.py"                     # 主 6 态切分/锚点/派生 idle1-3+bar2/2001 bust -> out
& $py "$A\scripts\build_ext_templates.py"          # ext run/hurt/die 素体模板（8x4）
& $py "$A\scripts\seedance_ext.py" submit; & $py "$A\scripts\seedance_ext.py" poll --wait 240
& $py "$A\scripts\cut_ext.py"                      # 切 ext 32 raw（run/run2/hurt/hurt2/die1-4）
& $py "$A\scripts\verify_template.py"              # 必须 PASS 655 / FAIL 0 / NOTES 4
& $py "$A\scripts\render_evidence.py" all; & $py "$A\scripts\render_evidence_ext.py"   # 离线证据（非实机）
# 构建（独立 OutRoot；不改共享）：
$w='D:\Dragonraja-worktrees\merc-art-template'
powershell -NoProfile -ExecutionPolicy Bypass -File "$w\tools\gm-client\build-gm.ps1" -ClientDir "$w\服务端\Client\Debug" -OutRoot 'D:\BuildTools\merc-art-template-build-release' -WithResources -Jobs 8
powershell -NoProfile -ExecutionPolicy Bypass -File "$w\tools\gm-client\build-gm.ps1" -ClientDir "$w\服务端\Client\Debug" -OutRoot 'D:\BuildTools\merc-art-template-build-gm' -WithResources -DevMode -Jobs 8
```

**环境开关**：`DR_MERC_NEWART=0`（整体回退原生 NPC sprite，已有）；`DR_MERC_IDLE_ANIM=0`（idle 固定基帧）；`DR_MERC_BAR_ANIM=0`（bar 固定基帧）。

## 13. 本机资产/构建/回滚

- 资产：`D:\BuildTools\merc-art-template-assets\out\gm_merc_*.rgba`（80）；worktree `服务端\Client\Debug\` 同 80；`baseline\` = V5 50ee8f7 旧 28 raw；`seeds\` = 4 张主重绘 + 8 张 ext 重绘；`templates\` = 素体模板（1 主 + 2 ext / 性别）；`state_audit.json`、`compose_meta.json`、`ext_meta.json`、`deploy-manifest.json`、`evidence\verify_template.{txt,json}`。
- 构建（最终 78f6a38）：普通 `B15599B0636B69B224D25261952A88D49F0EC21E98F5B0F37E209A2AE2187977`（4,489,216B，`merc-art-template-build-release\out\dragonraja.exe`）；GM `D18E0F11B65A0326CC30C01EFC843F61D46AE2DED9D04C84F7DB6B7DAD0803F7`（4,716,032B，`merc-art-template-build-gm\out\dragonraja-gm.exe`）；两者 `gitHead=78f6a38…, gitDirty=false`。（旧 5 点版 3234FBA8…/805A3E5C…、ext 未归一版 07E97059…/9FFEC879… 均已作废；最终以 78f6a38 的 B15599B0…/D18E0F11… 为准。）
- 回滚/部署：未部署共享。若部署（lead/发布负责）：备份共享 `gm-client\data` 旧 `gm_merc_*`（28），写入 80 新 raw（76 世界+4 bust；必须同时写 `data\` 与 exe 旁？loader 优先 `./data/`），替换 exe，备份旧 exe；回滚 = 旧 exe + 旧 28 raw；或环境变量 `DR_MERC_NEWART=0` 即时回退原生 sprite。实验开关 `DR_MERC_IDLE_ANIM=0` / `DR_MERC_BAR_ANIM=0` 可关动画。

## 14. 本次未验 / 残余（必须在报告与交付中如实转述）

1. **实机未验**：无有效实机截图（未取得 quick8 独占窗口/时间盒内未跑）；所有图均为离线合成，不能当实机通过。需 QA 独占前台实测：默认男女同屏影子、idle 多帧、bar 稳定、2001 bust、站坐并排、8 向转向、点击 bar。
2. run/hurt/die 已生成+接线（run/run2、hurt/hurt2、die1–4），但**未实机验证**：`ACTION_RUN/ACTION_ATTACKED/ACTION_DIE` 是否由当前客户端/服务端实际下发、阵亡实体是否保持（若立即 despawn 则 die 不可见）需 QA 实机确认；run 为 2 步态交替、hurt 2 帧、die 4 相；ext 部分宽幅武器/披风被侧边截断（103/256 格、≤55 列≈16.7px、≤86 行；未截断 153/256；die4 0 裁切）；die4 个别格缩小（body 0.84–1.00）。
3. 动作态武器/肢体被 cell 侧边截断：battle 69 / attack1 55 / attack2 73 行；**ext 部分宽幅武器/披风被侧边截断：103/256 格、≤55 列（≈16.7px）、≤86 行（未截断 153/256；die4 0 裁切）**；非战斗 idle/walk/bar 0 裁切。
4. idle/walk 武器尖水平 extent 超 ±24（idle L27.4/R28.0、walk L28.6/R28.3）；V5 before idle 也有 25.8–27.1/26.8，非新增；bar（点击对象）已 ≤24。
5. bar 方向高度按原生坐姿律（d4 背面 53–55px）；d0 凳被腿遮；若实机不接受需单独重绘 bar 行。
6. idle 幅度 6 raw（显示 ~1.8px），纯竖向；实机不够明显则提升 peak。
7. 8 向 “同一人” 属定性+配色/来源保证；bboxH CV idle/walk 未改善（0.033→0.034 / 0.014→0.036），bar CV 变差属坐姿自然规律；不要引用“CV 改善”。
8. bust 为 2001 preview 卡像素级复刻（正确卡框 MAD 0.75/0.86/0.83/2.04；与 2001 idle 裁切 0.4/1.1/0.9/0.8）；与 V5 iso 裁切 MAD 53–67；priest 轻微绿边。
9. 构建在 `merc-art-template-build-*`，未部署；`data\` 若不同步会加载旧 raw。

## 10. task-145（MERC-ART-MIRROR）覆盖更新 —— 优先于 §4.1/§5/§6 的旧影子/idle 描述

> 用户最终口径（2026-12-26）：**“就按当前游戏角色的逻辑来做佣兵。”** 影子 = 每当前方向/当前动作帧的 sprite 轮廓实时派生、固定右下方向；不是独立 shadow 资源，也不再用 base 帧画影。idle 用原生姿态序列/节奏，不做整体上下 warp。和平/战斗随玩家（Hero->peacests）。

### 10.1 影子（原生逻辑 + 对 76px 美术的贴脚校正）

- 原生（唯一依据）：`char.cpp h_DisplayPC`（`ch->sp = &CharSpr[sprno].sp[dir][sprc]` → `PutCompressedImageShadow(x-Mapx-1, y-Mapy-3, ch->sp)`）；`h_DisplayNPC` → `PutCompressedImageShadow(x, y-5, ch->sp)`；`Hong_Sprite.cpp PutCompressedImageShadow` → `PutCmprsImgNOTClipingShadow565`：`x+=yl/2; y+=yl/2; dst=(dst&0xF7DE)>>1`。即：**当前帧轮廓**、固定右下（不随 8 向旋转）、约半身高、约 50% 变暗、硬边二值剪影；没有独立影子图集。
- 本轮实现（`GmDevMercVisual.cpp`）：`BlendCellShadow()`（约 301 行）完全照原生像素规则：当前 cell 的 alpha>0 剪影、`dst=(dst&0xF7DE)>>1`、硬边、early shadow pass（`shadow==0`）；`DrawNpc` 用 **当前实际绘制帧** `LoadSheet(cls, state)`（含 idle1/2/3 呼吸帧、bar/bar2、run/run2、hurt/hurt2、die1..4），方向 `ch->direction`；**不再对 idle/bar 用 base 帧**。
- 偏移：原生 PC 为 `(yl/2-1, yl/2-3)`（默认 66px 男 = +32,+30；64–69px 约 32–34px）。对佣兵 76px 美术若照搬 (+38,+33)，实测影子 bbox 左缘相对身体右缘 gap = **-20..+13px**（多数方向 +4..+13px 完全脱开）→ 用户“影子分离”。本轮保留“固定右下、约半身高水平reach、50% 暗化、当前帧轮廓”，把偏移**按脚底基准校正**为 `kShadowDx=24, kShadowDy=10`（120–121 行）：影子底线在靴底下方 10px（旧 33px），各状态/方向 gap = **-34..-1px（全部与身体重叠/贴住）**；idle d0 四职业重叠 10–25px。方向永远是右下，不旋转。
- 校准对照（离线 2.4×）：`evidence-mirror/shadow-offset-variants.png`（旧 +38,+33 vs +28/+12、+24/+10、+22/+8、+26/+16 vs 原生男模 +32,+30）。
- 实机同屏：`MERC-ART-MIRROR-evidence/shadow/`：10-NEW-peace-idle-shadow-6x（与牛/玩家同屏）、11-NEW-battle-shadow-5x、12-NEW-peace-return-shadow-5x、13-NEW-idle-current-frame-shadow-follow-diff（idle 相邻帧 diff 同时落在身体与影子 → 影子随当前帧轮廓变）、00-V6-before-merc-shadow-6x（旧分离）。
- 残余：佣兵影子是**整幅重绘美术**（披风/武器）的轮廓，原生 PC 影子只取素体（不含装备层），故比原生略“胖”；为保持“按当前角色逻辑的每帧轮廓”未裁成素体。`die` 躺地/`hurt`/`run` 影子按当前帧同规则跟随（离线逻辑+代码验证；本轮未实机重拍 run/hurt/die，见报告）。

### 10.2 idle（原生 1,2,3,2 节奏；轻微、不晃）

- 原生：`AniTable action 0` = 帧 `1,1,1,1, 2,2,2,2, 3,3,3,3, 2,2,2,2`（4 tick @15fps = 267ms/姿态、1068ms；`idle1==idle3==姿态2`）。实测原生姿态差：逐行质心位移均值 0.1–0.8px、最大 1–3px（66px 素体），轮廓差异 20–212px；**没有整体上下弹**。
- V6 旧实现：`warp_lift(3/6/3 raw)` = 膝以上整体上移 0.9/1.8/0.9 屏幕像素 → 用户“像上下/失真”。
- 本轮（`gen_idle_mirror.py`，raw 直接更新：`gm_merc_<cls>_idle{1,2,3}.rgba` ×4 职业）：同一 idle 基帧派生；**膝/靴行 ≥287 逐字节相同**；上部为轻微重心横移（剪切）+ 胸廓扩张 + 0.3px 胸廓上提；**无整体上下平移、无整体缩放**；无边框 alpha。姿态顺序 1,2,3,2（`idle1==idle3`，`idle2` 为姿态 3，pose2 = 60% × pose3）。
- 最终幅度（用户 20:47 “晃动太大，减小”后收敛）：`SWAY_PEAK=3.8 raw`（头顶 ≈1.15 屏幕px；均值 0.8–2.2 raw = 0.25–0.66 屏幕px；武器尖等极值 ≤~2px）、`RISE=1.0 raw`（0.30px）、`EXPAND=0.022`；相邻相位位移 0.46–0.70 屏幕px。**相比旧 V6 整体 1.8px 上下抬升与 9 raw 试版（2.7px）均显著减小**。节奏仍 267ms/相、1068ms 循环；`DR_MERC_IDLE_ANIM=0` 回退静态。
- 证据：`evidence-mirror/idle_mirror_<cls>_strip.png`（新/旧 4 姿态对照）、`idle_mirror_<cls>_d0.gif`、`idle_mirror_verify.txt`（96/96 冻结行 PASS）；实机 `MERC-ART-MIRROR-evidence/idle/`：`idle_final_sway3.8_strip.png`、`idle_final_sway3.8_real.gif`、`final_idle_f01_vs_f02_diff.png`（变化仅在身体/影子、草地完全不变=相机静止）；实测相邻可见姿态变化 1725 px>16（旧 9raw 版 2210–2752）且身体质心位移 <0.05px 横向 / 0.44px 纵向（只余边缘 1px 内微动）。
- 局限：80 raw 每个职业只有 **1 张 idle 美术**（没有 4 张独立重绘姿态），故姿态 2/3 是同一基帧的微形变（非独立重绘）；若要做真正 4 姿态需重绘 idle 行。

### 10.3 和平/战斗镜像（随玩家，不猜“被攻击”）

- 唯一来源：`Hero->peacests`（`char.cpp SettingBasicAction` 5245 / `SettingBasicActionSub` 5196 / `SmallMenu.cpp CheckPeaceBattle` 7863）：和平按钮态=0 → `basicAction=ACTION_NONE`, `basicWalk=ACTION_BASIC_WALK`；战斗(1)/PK(2) → `peacests=1` → `basicAction=ACTION_BATTLE_NONE`, `basicWalk=ACTION_BATTLE_WALK_*`。实机按钮 和平→战斗→PK→和平 与 `peacests 0→1→1→0` 一致。
- 实现（`GmDevMercVisual.cpp` `OwnerInBattle()` 537 / `MercPose()` 547）：`Hero` 即佣兵 owner（一主一佣，服务端限制）。映射：
  - 和平 idle → `ST_IDLE` + 原生 4 相位 idle；战斗/PK idle → `ST_BATTLE`；
  - 和平 walk → `ST_WALK/ST_IDLE`（旧 2 步态）；战斗/PK walk → `ST_BATTLE` + 原 walk 2/4 gait bob（无独立 battle-walk 美术，见残余）；
  - `ACTION_RUN` → `ST_RUN/ST_RUN2`（原生 run 与模式无关）；`ACTION_ATTACKED`→`ST_HURT/HURT2`；`ACTION_DIE/MON1_DIE`→`ST_DIE1..4`（die 修复保持）；攻击 windup/strike→`ST_ATTACK1/2`，recovery → 按 owner 模式回 `ST_BATTLE`（战斗）或 `ST_IDLE`（和平）；
  - MODE=3（主人和平、佣兵主动攻击）：攻击动作本身照常 `ST_ATTACK1/2`（战斗态），恢复/待机回到 owner 的和平 idle；**待机/移动基态始终跟随 owner 模式**。
  - 不根据佣兵自身 attacked 猜模式；bar NPC 仍走各自 bar 分支（不镜像 owner）。
- 实机（GM 新候选，隔离客户端登录共享服，test01/Rei，Rogue）：`MERC-ART-MIRROR-evidence/mode/` 50-peace-full（按钮 和平，玩家无剑/佣兵 idle 双臂自然下垂）→ 51-battle-full（按钮 战斗，玩家持剑、佣兵战斗姿持剑）→ 52-pk-full（按钮 PK，玩家/佣兵战斗姿）→ 53-peace2-full（再点回 和平，玩家收剑、佣兵回 idle）；wide-*.png 为 5× 裁剪。
- 残余：80 raw 无“战斗行走”独立行，战斗态行走复用战斗站姿+gait bob（视觉可能略滑步）；原生 `ACTION_BATTLE_WALK_*` 的步态未重绘。run 保持跑步步态（原生 run 同一行）。

### 10.4 构建/验证/交付（task-145）

- 基线 `139e84a`，分支 `feature/merc-art-mirror`（worktree `D:\Dragonraja-worktrees\merc-art-mirror`）；仅客户端 C++ + 12 raw（idle1/2/3 ×4 职业）+ 本模板 + 报告；不改服务端/DB/其它工作树。
- 候选：普通 `AE2F7CA294541A440B9759CB7862099E89518696DCC7DD7381B495DAA743CD21`（4,485,120B）；GM `CBB524A061C5953C8D139D7508ACF05EA2D8871D6D5E7EF76895A343B1280084`（4,713,984B）；release 包 `D:\BuildTools\merc-art-mirror\release\`（含 exe、build-info、data/12 raw、hashes/SHA256SUMS.txt）→ **未部署共享，交 QA/lead**。
- 实机已验（GM 候选 + 隔离副本 + 新 12 raw，共享服只读）：影子贴脚/固定右下/随当前帧、idle 轻微不晃、owner 和平↔战斗↔PK↔和平四态切换、移动中影子跟随；未验：run/hurt/die 新影子实机逐帧、bar/bar2 新影子（bar2 帧影子随帧）、4 职业逐一实机、原本的 2001 bust/bar/坐站/die 回归（素材未改，沿用 task-144/V6 证据）。

## 11. task-150（MERC-SHADOW-GROUND）覆盖更新 —— 影子最终规则：脚底为根、**右上**地面投影（优先于 §5/§10.1）

> 用户最终口径（2026-12-26 晚）：“你的影子都是错的”“就算你看了原始的模型你还没理解影子和物体的关系”；随后用红线标注原生守卫：**影子从靴底向【右上】斜向拉出（屏幕 y 减小），不是右下**。V6（+38,+33 平移）、V7（+24,+10 平移）、Santa 椭圆 clone、以及右下版地面投影均作废。**不要再把直立人形剪影整体平移到旁边**。

- **模型**：影子 = 当前帧轮廓投影在**地面**上——从靴底/脚底接触点发出，沿**固定光向（右上，dx>0, dy<0）**铺在地面；近端接靴底，远端由高度决定；影子被压扁在地面（不是与人物同高的第二个黑影），方向不随 8 向旋转、不随呼吸/动作放大。
- **原生量测**（`01-world.png` 实机守卫 NPC，4× 网格量测 + 用户红线）：靴底≈(155,182)、影远端≈(193,144) → 向量≈**(+37,−37)**（≈**−45°**、长≈52px）；可见影 bbox≈**36×33px**（x160..195, y143..175），从右靴侧向右上到腰/胯高；不是整身高克隆、也不是右下小块。原生代码 `PutCompressedImageShadow` 的整轮廓平移（`x+=yl/2; y+=yl/2`）在截图里读成“向上”是因为原图 y 向下、而影带位于人物右上方（此前把方向读反，以截图为最高依据）。
- **实现**（`GmDevMercVisual.cpp BlendGroundShadow()`；`BlendCellShadow` 已删除）：对当前绘制帧（当前 direction；idle1/2/3、bar/bar2、run/run2、hurt/hurt2、die1..4）轮廓每个 alpha>0 像素：
  - 高度 `h = (kAnchorY - rawY) * kWorldScale` 世界 px（靴底 h≈0，头 h≈76）；
  - 落点 `X = anchorX + (rawX - kAnchorX)*scale*0.75 + h*0.45`；`Y = anchorY + 1 - h*0.42`（**屏幕 y 减小=右上**）；
  - 先累到 mask（避免重复变暗），再 `dst = (dst & 0xF7DE) >> 1`（原生 50% 暗化、硬边）；early shadow pass (`shadow==0`) 被地图前景遮挡；被身体覆盖部分自然隐藏（与原生守卫一致）。
- **数字**：近端 h=0 → 偏移 (0,0)（接靴底）；远端头影 h=76 → **(+34.2,−31.9)px ≈ −43°**（对齐原生 −45°）；d0 Rogue 影 bbox 相对靴底 x −8..+34、y −31..0 = **43×32px**（576 mask px）；4 职业 idle d0 影宽 42–52px、高 32px（见 metrics）；die4 躺地影在身下/右上（y −?..0，短）；影形/大小只来自当前姿态在固定投影射线上的长度，不会变成整身高黑影。
- **预览/证据**：`D:\DragonRajaGM\docs\MERC-SHADOW-PREVIEW-d0.png`（3 栏 4×：原生守卫实机+红线 / V7 before 实机 / 新候选 d0 合成预览）；`MERC-SHADOW-PREVIEW-native-direction-red.png`（按用户红线复绘，同裁剪）；`evidence/ground_shadow_4class_idle_d0_before_after_3x.png`、`ground_shadow_rogue_states_3x.png`、`ground_shadow_metrics.json`。
- **已验/未验**：离线 4 职业 idle + Rogue 多态投影 bbox/像素与合成图。**实机对照未跑**（用户验收窗口占用/shared 归用户）；**构建/提交暂停待用户认可**（此前 down-right 版 build 已作废）。如实标注“合成预览、非实机”。
- **残余**：投影参数取 0.45/0.42/0.75（对齐原生守卫 −45°/52px/36×33px）为初始值；我方影取整幅重绘轮廓（含披风/武器），比原生守卫略宽（43 vs 36px）；若用户要更短/更窄可调 `kShadowLeanX/kShadowLeanY/kShadowSquashX`。