# MERC-ART-TEMPLATE 报告（task-141，2026-12-26）

> 执行：`merc-art-template-2`（重试会话；旧 `merc-art-template` 调研/只读复核交接并已停写）。
> 基线：`merc-v5-release` 50ee8f7 / worktree `D:\Dragonraja-worktrees\merc-art-template`（branch `feature/merc-art-template`）。
> 最终 commit：**`0373113095c6165084971b133df6c892f5c95a23`**（clean；前序检查点 `0271f35`）。
> 时间盒：2026-12-26 18:23 起（约 42–45 分钟，含影子/idle/bar/模板/skill/构建；实机未跑）。
> **所有图片证据均为离线合成/复刻，不是实机截图。实机未验。**

## 0. 结论（先看）

- **采用用户最新方法**：审计实际默认素体（`001000.spr` 男 / `000000.spr` 女，每向 75 帧）→ 按性别拼成 **8 向 × 6 行素体模板**（1024×1020）→ 每职业 **只做 1 次整张 Seedance 重绘**（战士/法师用男模板，祭司/盗贼用女模板）→ 固定网格切分/统一锚点/共同 scale → 48 raw。**不再逐方向/逐状态独立生成**（V5 是 24+ 张独立抽卡，这是“不同角度像换人”的根因）。
- **4/4 职业一次重绘成功**：8 列方向 × 6 行（idle/walk/battle/attack1/attack2/bar）全部保持，同一角色/甲胄/武器/配色；`seeds/<cls>_once.png`。
- **用户 5 点**：① 影子改为**原生剪影影子**（50% 暗、右下偏移半身高；佣兵/NPC 路径 `(+38,+33)`），删旧软椭圆；② idle 真循环（同基帧 4 帧 0/+3/+6/+3 raw、267ms/相，3 个不同姿态；膝以下逐字节冻结）；bar 稳定 2 帧呼吸（同一基帧，凳/脚行≥270 逐字节冻结，534ms）；③ 每职业 1 seed 统一 8 向/6 态 + 模板/skill 落盘（`dragonraja-character-template.md`）；④ 职业窗 bust 改用 **2001 设定美型写实 168×196 卡**，与世界 sprite 独立；⑤ bar 坐姿与站姿同一模板 common scale（×1.07 补偿），d0 含凳总高 74.5–79.6px ≈ 站 76px；头/肩/头颈高实测修正（before 头宽比 0.60–0.67 → after 0.99–1.11）；bar bbox 居中使点击窗 ±24 内。
- **自动校验：`567 PASS / 0 FAIL / 4 NOTES（G 组一致性指标仅 NOTE，非门槛）`**（`evidence/verify_template.txt`）；**构建干净**（`gitDirty=false`，`gitHead=0373113…`）。
- **未做/未验（如实）**：实机未验；run/hurt/die 未接（已审计+模板列缺口）；action 态武器尖触 cell 边；idle/walk 武器尖超 ±24（V5 before 亦如此）；bar 背视 d4 矮/正面 d0 凳被腿遮；bar/walk bboxH CV 变差（bar 属原生坐姿规律）；idle 幅度仍偏细（纯竖向 6 raw≈1.8px）。**未部署共享、未改 DB/INI/其它工作树、未合 main。**

## 1. 新增方法：默认素体拼图模板 → 一次重绘职业服饰 → 切分/注册/校验

详版：`D:\DragonRajaGM\tools\character-template\dragonraja-character-template.md`（skill `character-template-generation` 增 §11）。脚本/模板副本：`D:\DragonRajaGM\tools\character-template\dragonraja-template\`。

| 步 | 脚本/产物 | 说明 |
|---|---|---|
| 审计 | `state_audit.json`、`templates/base_*_mosaic_full.png` | 默认 PC 26 action 帧表（AniTable）；实际素体 75 帧/向；状态/武器审计见 §3 |
| 模板 | `build_gender_templates.py` → `templates/base_{male,female}_repaint_8x6.png`（1024×1020，sha 男 `73d0d5a5…` 女 `3d8c2a7a…`） | 行：idle j1 / walk j6 / battle j17 / attack1 j19 / attack2 j24 / bar j56；共同 scale（男 2.083/女 2.113）；脚底 y=160、居中 x=64；纯绿无字 |
| 一次重绘 | `seedance_once.py` → `seeds/{warrior,mage,priest,rogue}_once.png`（1024×1024） | 模型 `zhenzhen-image-nb-3-lowprice`，1k，1:1；输入 = 性别模板 + 2001 key-art 风格 + 2001 职业 idle 参考；每张 ¥0.09；4/4 成功 |
| 切分/注册 | `cut_once.py` → `out/gm_merc_*.rgba`（48） | 固定网格 128×170 切 8×6 → key/去溢色 → 共同 scale + 锚点 → 768×768 raw；派生 idle1–3/bar2；2001 bust |
| 校验/证据 | `verify_template.py`（567/0（+4 NOTES））、`render_evidence.py` | 断言组 A–H；离线图/GIF 全部在 `evidence\` |
| 构建 | `build-gm.ps1` 独立 OutRoot | 普通/GM，见 §5 |

**产物**：`D:\BuildTools\merc-art-template-assets\{templates,seeds,scripts,out,evidence,baseline,compose_meta.json,state_audit.json}`；worktree `服务端\Client\Debug\` 同 48 raw + `GmDevMercVisual.cpp`。

### 1.1 状态/武器审计要点（详表见模板 §1）

- 默认 PC 26 action：idle(16,帧1/2/3)、walk(12,4–9)、run(12,**44–49**)、battle(12,16–18)、attack_sword1/2(19,21,22 / 19,21–26)、bong/锤/斧(6/7/22)、bow(35–37)、pensword/pensing、hurt `attacked`(6,50/51)、die(18/14,**50–53,52 躺地**)、magic(15/16/23)、sit(9,**56**)、throw、horse、twohand、victory 等。
- **佣兵受武器限制只做子集**：战士=大剑近战；法师=法杖施法/攻击；祭司=圣杖；盗贼=双匕（无弓）。全武器矩阵仅用于审计默认角色。
- **佣兵当前接入**：idle(+3 呼吸帧)、walk、battle、attack1、attack2、bar(+bar2)、bust。⚠ **缺口（未接，如实）**：`run` 仍复用 walk 素材（ACTION_RUN 走 walk）；`hurt`(ACTION_ATTACKED) 与 `die`(ACTION_DIE) 落回 ST_IDLE（会站着挨打/不倒地）；未做施法读条与多 phase 挥砍。后续：模板加 run(44/46/48)、hurt(50/51)、die(53/51/50/52) 行，同法一次重绘并接 `MercPose`。**模板已列全状态，未静默漏掉。**

## 2. 用户 5 点逐项

### ① 影子参考自带角色 ✅（离线复刻+源码对齐；实机未验）

- 源码：`h_DisplayPC` → `PutCompressedImageShadow(x-Mapx-1, y-Mapy-3, sp)`；NPC → `(x, y-5)`；`PutCmprsImgNOTClipingShadow565`：`x+=yl/2; y+=yl/2`，剪影像素 `dst=(dst&0xF7DE)>>1`（**整幅剪影向右下偏移半身高、50% 变暗**；不是椭圆）。默认男/女 yl≈66 → (+32,+30)。
- 本次：`BlendCellShadow()` 用同规则（`factor=1-0.5*coverage`），佣兵/bar 走 `h_DisplayNPC` → NPC 规则 `(+yk/2, +yk/2-5)`，yk=`kWorldH=76` → **(+38,+33)**；在 **early shadow pass (`shadow==0`)** 用**同一 cell**；呼吸帧固定用基帧画影；**旧 `DrawGroundShadow` 软椭圆已删**。
- 证据：`evidence\shadow_native_vs_merc_2x.png`（默认男/女 j1 与 j56 原生影 vs 旧椭圆 vs 新剪影）；代码 diff；verify E 组。**注意**：原生影视觉上就是很大的右下暗剪影（默认男女同款），非 bug。

### ② idle 闲置动画 ✅（离线帧/GIF+逐字节校验；实机未验）

- 原生：idle 16 tick = 姿态 1,2,3,2 ×4tick @15fps = 1068ms（4 姿态 267ms）。
- 本次：`idle` 基帧 + `idle1/idle2/idle3 = warp_lift(+3/+6/+3 raw)`；**行 ≥287（膝/靴/脚）逐字节相同**；锚点/bottom/低带质心不变；267ms/相；`DR_MERC_IDLE_ANIM=0` 回退。**idle1==idle3 逐字节相同 → 实际 3 个不同姿态（0/1/2/1）**，与原生同构。
- 证据：`idle_frames_<cls>_2x.png`（4 帧×8 向）、`idle_<cls>_8dir_anim.gif`（267ms/帧）；verify C 组（逐向：冻结行相等、抬升实测 2–3/4–6 raw、锚点 0 位移）。实机 76px 下峰值≈1.8px，**偏细**（纯竖向，无水平衣摆/武器独立摆）；如实机不够明显可升 7–8 raw。

### ③ 8 向/状态一致 + 模板/skill ✅（模板/skill 已落盘；量化如实）

- 来源：每职业 **1 张 8×6 种子**（`compose_meta.json` 记录 seed sha），48 格同画面 → 同脸/发/甲/配色/武器/头身；共享 class scale + 锚点。对比 V5：每态每向独立抽卡。
- 量化（`verify_template.json`）：饱和度 CV idle 0.067→0.057、walk 0.060→0.045、bar 0.064→0.047；idle 8向 bboxH CV 0.033→0.034（mage 0.069→0.034 改善，warrior 0.017→0.040 略差）；walk 0.014→0.036；bar 0.011→0.141。
  - **bar CV 变差不是缺陷**：原生 sit/idle 高比男 `[0.97,0.91,0.81,0.71,0.66,0.71,0.82,0.93]`、女 `[0.95,0.91,0.79,0.66,0.61,0.65,0.78,0.91]`；after bar/idle 实测与该律×1.07 最大偏差仅 0.059–0.084（verify G2）。V5 全向 240 等高反而不真实。
  - V5 before idle 8向 bbox 高差：mage 227–267、priest 234–265、warrior 246–258、rogue 247–252（用户“不同角度大小不一”）；after idle 225–261（同一 scale，差异来自姿态/武器）。
- 证据：`after_<cls>_states_gamescale_2x.png`（8向×6态）、`before_after_<cls>_idle_walk_bar_2x.png`、`template_to_result.png`、`templates/base_*_mosaic_full.png`。
- **不能说“bbox CV 全面改善”**；身份/配色/甲胄一致性来自一次重绘，属结构性改善。

### ④ 职业窗 2001 设定头像 ✅（离线预览；实机未验）

- `gm_merc_<cls>_bust.rgba`：**168×196 RGBA 不透明整卡（131,712B）**，2001 设定 idle d0 头肩 + 职业色底 + 金边；与 V5 iso 裁切 **MAD 53–67**（显著不同）→ 与游戏内 sprite 分离（用户点 4）。
- C++ `DrawPortrait(style==1)` 优先 `LoadBust()` 1:1 逐像素 blit（非 1280×720 用 nearest；报告注明）；缺文件回退旧 idle 裁切；GM 小卡仍用世界 idle d0。
- 证据：`bust_preview_2x.png`（before iso 裁切 vs after 2001 卡）、`bust_<cls>_168x196.png`；verify H 组。残余：priest 边缘轻微绿边（继承 2001 源）。bust 实为 2001 preview 卡的像素级复刻（正确卡框重比 MAD 0.75/0.86/0.83/2.04；对 2001 idle 裁切 MAD 0.4/1.1/0.9/0.8），与 V5 iso 裁切 MAD 53–67 → 与世界 sprite 分离。

### ⑤ 坐/站同尺度 ✅（离线量测；实机未验）

- 同一素体模板 common scale；`bar` 行 × `BAR_BOOST=1.07`（种子本体头宽已≈同尺度；补偿 Seedance 把带凳坐姿画缩约 6%）。
- d0 实测（raw，after；显示 k=0.304）：bar bboxH 252/245/262/260 → **76.6 / 74.5 / 79.6 / 79.0 px** vs 站 250 → 76.0px（before V5：240 → 73.0px，且身体小）。
- 身体尺测（bar/idle 比）：**头宽 1.113/0.991/1.000/1.078；肩宽 1.133/0.942/0.828/0.868；头颈高 1.000/0.982/1.055/1.036**；before：头宽 0.656/0.603/1.089/0.667、肩宽 0.667/0.697/0.945/0.727 → 战士/法师原先“坐姿明显小”已修正到同尺度量级（祭司/盗贼坐姿肩略窄为姿态）。
- 8向总高：遵循原生坐姿律（d4 背面 ≈0.68–0.76 站高，53–55px；d0/d1 ≈站高）；**不能再声称总高一致**（含凳可不同）。
- 点击窗：bar 改 **bbox 水平居中**；最宽 mage d7 缩至 ≤152 raw（约 −6%）；after bar extents **L22.8 / R23.1 / T79.65 / B1.22 px**（before L20.4/R21.6）→ 在 ±24 / [-96,14] 内；verify 新增 click 断言（bar/bar2/bardrink）。
- 证据：`stand_sit_compare_2x.png`（before/after idle d0 vs bar d0 + 数字）、`bar_frames_<cls>_2x.png`、verify F/G2/click。

### ⑥ bar 2 帧稳定（附加，用户点 2 延续）✅（离线；实机未验）

- 同一 `bar` 基帧 `warp_lift(+5 raw, yk=270, top_y=200)` → `bar2`；**行 ≥270（凳/座面/臀/大腿/靴）逐字节相同**；顶部抬升实测 3–5 raw；锚点/bottom 不变；`bar↔bar2` @534ms；`bardrink==bar` 字节相同；**旧独立 bar↔bardrink 跳动循环已删**；`DR_MERC_BAR_ANIM=0` 固定单帧。证据：`bar_frames_<cls>_2x.png`、`bar_<cls>_8dir_anim.gif`、verify D 组。

## 3. 校验结果（`evidence/verify_template.txt`：**567 PASS / 0 FAIL / 4 NOTES（G 组一致性指标仅 NOTE，非门槛）**）

- A raw 契约：44 世界 raw（768×768×4=2,359,296B）+ 4 bust（168×196=131,712B）；总 104,335,872B。
- B 锚点/边缘/点击：idle mass-cx |err|≤1；walk ≤11（个别缩格）；bar bbox-cx ≤1；action mass-cx ≤1.5；352 格 bottom==362。边缘：idle/walk/bar/idle1-3/bar2 全 0 触边；action 侧边触边行 battle 69 / attack1 55 / attack2 73（≤80，top/bottom 0）。点击：bar L22.8/R23.1/T79.65/B1.22 在窗内；idle/walk 水平武器尖超 ±24（见残余）。
- C/D 动画：见 §2②⑥。E 影子/代码：见 §2① + C++ 干净 UTF-8（无 BOM/乱码；从 `0271f35` 干净原文用 Python 重放行改）。F 站坐：见 §2⑤。G 来源/尺度/bar 方向高律：见 §2③⑤。H bust：见 §2④。
- 构建日志/信息：`evidence\build-{release,gm}.log`、`build-info-{baseline,gm}.json`。

## 4. 构建（干净树、独立 OutRoot；未部署）

| 模式 | 路径 | SHA256 | 字节 | build-info |
|---|---|---|---:|---|
| 普通 | `D:\BuildTools\merc-art-template-build-release\out\dragonraja.exe` | `3234FBA810755929773A3D4143D041960A7326F799E9D97009E3FEF8BA82C14D` | 4,488,192 | `gitHead=0373113095c6165084971b133df6c892f5c95a23`, `gitDirty=false`, rcExit 0 |
| GM | `D:\BuildTools\merc-art-template-build-gm\out\dragonraja-gm.exe` | `805A3E5C92C1D1D690E8E82530669AB3A3C33698CD2058FE219B2EAC23DDB7D8` | 4,715,008 | 同 HEAD, `gitDirty=false`, rcExit 0 |

- 构建命令：`tools\gm-client\build-gm.ps1 -ClientDir <worktree>\服务端\Client\Debug -OutRoot <独立> -WithResources [-DevMode] -Jobs 8`。
- 早期 18:36/18:40 两次构建在 C++ 临时编码问题期间，**作废**；最终 18:45（UTC 10:45）为干净重建（本表为准）。
- 回滚/部署：**未部署**；无共享改动、无 DB/INI、未合 main。若 lead 部署：备份共享 `gm-client\data` 旧 28 `gm_merc_*` → 写入 48 新 raw（`data\` 优先；exe 旁可选）→ 备份旧 exe → 替换；回滚=旧 exe+旧 28 raw；或 `DR_MERC_NEWART=0` 即回原生 sprite；`DR_MERC_IDLE_ANIM=0` / `DR_MERC_BAR_ANIM=0` 关动画。

## 5. 资产清单（48 raw；`out\` == worktree `服务端\Client\Debug\`）

- 每职业 12：`idle, idle1, idle2, idle3, walk, battle, attack1, attack2, bar, bar2, bardrink(=bar), bust`；4 职业 = 44×2,359,296B + 4×131,712B = **104,335,872B**。
- 基线备份：`baseline\` = V5 50ee8f7 旧 28 raw（before 对比用，不删）。
- `compose_meta.json`：seed sha、scale/scaleBar、每格 bbox/锚点/边缘/body 指标；`state_audit.json`：AniTable + 原生坐姿律 + 佣兵映射/缺口/武器矩阵。

## 6. 已验 / 未验 / 残余 / 后续

**已验（离线/构建）**：一次重绘 4/4 来源与 8×6 网格；48 raw 契约；锚点/边缘/点击窗；idle 4 帧冻结行与锚点、bar 2 帧冻结行与锚点；影子公式/代码/早 pass；站坐头肩量测；bar 方向高比 vs 原生律；bust 168×196 独立；干净构建 hash。
**未验（如实）**：
1. **实机未验**：未取得 quick8 独占窗口/时间盒内未跑；全部图为离线复刻（非实机截图），不能当实机通过。建议 QA 独占前台复测：默认男女 vs 佣兵影子/大小、站坐并排、idle 连续帧、bar 稳定、4 职业 bust、8 向转向、点击 bar（±24/[-96,14]）。
2. **run/hurt/die 未接**（模板/审计已列，缺口与后续方案见 §1.1）；`run` 复用 walk 素材。
3. action 态武器尖触 cell 侧边（battle 69 / attack1 55 / attack2 73 行；仅动作帧，非战斗/bar 0 裁切）。
4. idle/walk 武器尖水平 extent 超 ±24（idle L27.4/R28.0、walk L28.6/R28.3；V5 before idle 亦 25.8–27.1/26.8；非点击目标）。
5. bar 背视 d4 高 53–55px、正面 d0 凳被腿遮（原生 d0 同）；如实机不接受，可用 V5 bar 8向作结构模板单独重绘 bar 行。
6. idle 幅度 6 raw（显示约 1.8px）纯竖向；实机不够明显则提高到 7–8 raw 或加 ±2 raw sway（重跑 cut/verify）。
7. 8 向 bboxH CV 未改善（idle/walk 持平/略差、bar 变差属坐姿自然规律）；请不要引用“CV 改善”。
8. bust 为 2001 preview 卡像素级复刻（正确卡框 MAD 0.75/0.86/0.83/2.04；与 2001 idle 裁切 0.4/1.1/0.9/0.8）；与 V5 iso 裁切 MAD 53–67；priest 轻微绿边。
9. 构建未部署；若只换 exe 不换 `data\` 会加载旧 raw。
10. 旧 `merc-art-template` 会话只读复核结论已并入（影子 NPC +38/+33、267ms、bar 点击窗、bar 方向高律、编码问题修复）；最终版复核结果以 lead 汇总为准。

## 7. 关键路径

- 模板/skill：`D:\DragonRajaGM\tools\character-template\dragonraja-character-template.md`；`C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md` §11；脚本/模板/证据副本 `D:\DragonRajaGM\tools\character-template\dragonraja-template\`。
- 报告：本文件；资产：`D:\BuildTools\merc-art-template-assets\`；构建：`D:\BuildTools\merc-art-template-build-{release,gm}\out\`。
- worktree：`D:\Dragonraja-worktrees\merc-art-template` @ `0373113095c6165084971b133df6c892f5c95a23`（clean）。
- 证据图索引：`shadow_native_vs_merc_2x.png`、`idle_frames_<cls>_2x.png`/`idle_<cls>_8dir_anim.gif`、`bar_frames_<cls>_2x.png`/`bar_<cls>_8dir_anim.gif`、`stand_sit_compare_2x.png`、`bust_preview_2x.png`、`after_<cls>_states_gamescale_2x.png`、`before_after_<cls>_idle_walk_bar_2x.png`、`template_to_result.png`、`verify_template.{txt,json}`。
