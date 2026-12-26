# DragonRaja 游戏内角色生成流程（本游戏专用流水线）

> 适用：给 1280×720 原生客户端做「佣兵/NPC/玩家外观」这类**在世界里 1:1 显示**的 2D 角色。
> 来源：task-134（`MERC-ART-SCALE`，2026-12-26）实测定标 + 2001 新造型事故复盘。
> 配套脚本/证据：`D:\BuildTools\merc-art-scale-assets\`（`scripts\`、`out\`、`evidence\`）；
> 工作树副本：`D:\Dragonraja-worktrees\merc-art-scale\tools\character-template\merc-art-scale\`。
> 相关：`MERC-ART-2001报告.md`（造型）、`MERC-ART-SCALE报告.md`（本次比例/清晰度/跳动）、
> skill `character-template-generation`（8向×6态确定性模板，Santa 用）。

---

## 0. 一句话流程（下次一次通过）

1. **先量基准**：默认男/女玩家 1:1 高度、头/肩、脚底、影；确定目标显示高度（不是先定素材像素）。
2. **定 cell 契约**：768×768 RGBA，4×2 格，每格 192×384，脚底/凳脚锚点固定 `(96,362)`，每格可独立测锚点。
3. **AI 只生成"一个状态的一张 8 向 sheet"作为基底**（idle 或 bar）；其余坐/举杯/战斗状态**从同一基底派生**，不独立生成。
4. **合成**：绿幕 key → 每格 LANCZOS 缩放 → 贴到 96,362 → 重测锚点（`compose_sheets_2001.py` 的 `foot_anchor`）。
5. **后处理**：post-compose 去绿边 → unsharp（raw 级）→ 饱和度小幅提升；**alpha 一字节不改**。
6. **校验**：锚点 1546 项（`verify_sheets_scale.py`）+ 循环稳定性/比例/点击窗（`verify_bar_scale.py`）+ 游戏尺度渲染 before/after。
7. **构建**：普通 + GM（`tools\gm-client\build-gm.ps1`），记录 hash / bytes / gitHead。
8. **部署清单**：exe + **28 个 raw 放客户端根目录或 `.\data\`**（`LoadSheet` 先查 `.\data\` 再查 exe 旁！）；回滚开关。
9. **实机**：独占前台（无其它游戏/浏览器/DSH 窗口遮挡）再截图；离线 1:1 复刻绘制只是"离线证据"，不能冒充实机。

---

## 1. 默认玩家比例基准（1280×720，1:1 原生像素，2026-12-26 实测）

原生角色 1:1 绘制（`D:\BuildTools\batch-hover-client\Char`，`000000.spr` 女 / `001000.spr` 男，dir0 idle）：

| 参考 | 帧尺寸 (xl×yl) | 屏幕高度 | 可见头高 | 肩/身宽 | 头身比 |
|---|---|---|---|---|---|
| 默认男玩家 | 30×64、39×66 | **64–66 px** | ~8 px（第0–7行宽≤8） | ~29–35 px（满肩） | ≈7–8 头身 |
| 默认女玩家 | 24×67、24×65 | **65–67 px** | ~7 px | ~18–22 px | ≈8–9 头身 |

- 实测场景：`evidence\s03_wide.png`（1280×720 实机截图 4× 放大）中英雄约 66 px。
- 以上是**唯一基准**：新角色"身量"= 与默认玩家同量级；不能按 raw 大图（250 px）或立绘观感定大小。
- 2001 佣兵旧值 `kWorldH=66`：站立 bbox 66 px，但含武器尖/披风，**实际身体只有 ~60–63 px**、肩宽 ~22 px，且 bar 目标 240 raw → **63 px（含凳）**，在同屏里明显比默认玩家窄小 ≈ 用户反馈"比例偏小"。
- 本次新值 `kWorldH=76`（`GmDevMercVisual.cpp`）：站立 76.0–76.6 px（四职业），bar 含凳 72.0–73.3 px（旧 62.1–63.4）；头 ~10.3 px、肩 ~25.7 px；相对默认玩家 +14–18%（补偿 2001 写实窄身 + 头身更高），**不算巨人**。
- `kWorldScale = kWorldH / kIdleCellH`，`kIdleCellH=250`（idle 合成后 bbox 高）。所有状态共用同一 `kWorldScale`，只有 bob=1（走）另加。**不要按状态单独缩放**，否则切态会变大小。

### 1.1 坐姿（bar）为什么也要按这个基准量
- 坐姿合成目标 `TARGET_BAR_H=240`（含凳），同一 `kWorldScale` → 72–73 px（含凳），头到臀/腿约 60 px，与 66 px 站立玩家同量级；不要再"坐姿按 240 当独立基准"缩小。
- 坐姿放大后必须验证：不遮桌（bar 摆在桌椅前，坐高 73 px 不会顶到桌面）、不被屏幕裁切（cell 顶 362-241=121 raw → 36.8 px，底部 0；1280×720 内安全）、名签/点击窗不被破坏（见 §5）。
- 四职业尽量同高：本次 idle 76.0–76.6（极差 0.6 px）、bar 72.0–73.3（1.3 px）= 合成 target 240 + 锚点残差所致，可接受；若要求极差 ≤1 px，在 composer 里对 bar 目标高做逐职业归一。

---

## 2. Cell / seat anchor / 椅 / 影 / 脚底 契约

| 项 | 规则 |
|---|---|
| 输出 | 768×768 RGBA（2,359,296 B，无头）；4 列×2 行；方向 `d` → col=d%4,row=d/4；d0 正前、d1 右前、d2 右、d3 右后、d4 后、d5 左后、d6 左、d7 左前 |
| cell | 192×384；角色/凳必须完整落在格内且不碰左右边（非攻击态左右 edge alpha ≤12 行；攻击态可到 60 行） |
| 锚点 | 所有 cell 统一 `(96,362)` = 粗支撑脚/凳脚中点与最低行；`foot_anchor()` 用底部 60 行"厚支撑列"的中点，忽略细武器尖/披风丝；合成后**重测并整数平移**，必要时缩 scale |
| 脚底 | 站立脚底/坐姿凳脚底 = 锚点行 362；`footY = y - ch->height + 1`（沿用原 NPC 绘制）；屏幕脚底不能随状态/方向变 |
| 影 | 自己画椭圆影（`DrawGroundShadow`），早于角色层、随 ground pass 被屋顶/前层遮挡；原生 NPC 影跳过。站立 `shadowW=30`、bar `shadowW=40` → rx=clamp(10..22) ≈18/22、ry=4、cy=footY-2；**只随锚点，不随 bbox** |
| 椅子 | **只允许一层**。本作 bar NPC 的 `ChairNum=0`（非原生坐椅 NPC；`GmDevMercIsClickableNpc` 只认独酌/医院；`GmDevMercVisual_ShouldOverride` 在 `BeforeDrawChair` 路径之前 return），因此椅子只由 raw 里的凳子提供；**不要**再让原生 `DrawChair`/`92000x.spr` 或额外程序化椅叠上来（会双椅/双动）。若未来用原生椅：raw 内必须去掉凳子，锚点改"臀部落点"，并实测椅子静止 |
| 名签/点击窗 | 名签/选中来自 `ch->x/y/height`，与 raw 高度无关；点击窗 `gameproc.cpp HeroActionProc`：`dx∈[-24,24], dy∈[-96,14]`（相对 NPC 世界点）。本次 bar 全向最大 extent：左 -20.4 / 右 +21.6 / 上 -74.8 / 下 +1.2 → 在窗内；Merc 不在可点集合；全状态（含攻击）武器尖最大 26.1 px，比 ±24 多 2.1 px，仅影响不可点状态，未来若让 Merc 可点需把 ±24 调 ±28 并复测 |
| 窗口 bust | 职业窗 bust = idle d0 裁切 `sx=96±60, sy=top-8..+120`，按可用框等比缩放；不受 `kWorldH` 影响（独立 scale） |

---

## 3. 动画：**同一固定基底派生**，不是独立生成两帧（本次核心教训）

### 3.1 失败模式（真实事故，task-132）
`bar` 与 `bardrink` 是**两次独立 Seedance 生成**的两张 8 向 sheet，再各自合成到同一锚点。共同锚点只锁"最低一行"，不锁凳腿/凳面/胯/膝/手臂/杯：

- 4 职业×8 向 raw 对比：bbox top 差 −5…+5 raw px、质心 x 差 −9.3…+7.9 raw px、bottom 差 −3…+1 raw px。
- 66 px 显示时：**每 650 ms 切换有 19.4%–90.5%（均值 50–77%）的 sprite 像素改变**；轮廓 bbox 跳 ≤1.32 px 垂直 / ≤2.46 px 水平；凳腿/膝/杯/上身整块换画。
- 用户在实机看到的就是"**凳子和角色都在跳**"。锚点/画布/scale 本身没有随 bbox 变（这些已固定）；**根因=两帧不是同一基底**。
- 其它失败模式：①两帧独立生成（本例）；②椅子双绘（raw 带凳 + 原生 `DrawChair`/ChairNum）；③锚点随 bbox/质心变（按 bbox 居中或按状态改 drawH）；④每帧不同 canvas/scale；⑤把 drink 帧从另一方向/另一角色"借"来；⑥循环计时器每帧重算导致相位错位。

### 3.2 规则
- **一个动态 = 一个固定基底 + 局部区域改写**：基底（椅子、臀部、脚、躯干、披风主体）在两帧**逐像素相同**；仅允许手臂/杯/头小幅动作，且在同一坐标内重绘/合成。
- 两帧必须：相同 seat anchor、相同画布、相同 scale、相同椅图层、相同影；**不允许 bbox 重新居中**。
- 若做不到"基底像素完全相同"，**宁可用稳定单帧**（本次选择）。
- 自动循环校验（`verify_bar_scale.py`）：按运行时 650 ms 相位回放 ≥16 帧（4 轮×[sit,sit,drink,drink]）；统计逐帧 changed px、bbox/foot/质心位移；**允许区域外 changed=0、椅/脚/躯干位移 ≤1 px**。两帧派生时允许区域=手/杯/头 mask，并在此之外 assert 0。
- 证据：before/after 接触表、逐帧位移表、GIF（`evidence\before_bar_4class.png`、`after_bar_4class.png`、`jump_metrics.json`、`bar_before_*.gif`、`bar_after_*.gif`）。

### 3.3 本次修复（commit `d230682`）
- `GmDevMercVisual_DrawNpc`：bar NPC 一律 `state = ST_BAR`（g_m_merc_<cls>_bar 基底），不再按 650 ms 相位切 `ST_BARDRINK`。16 帧×4 职业×8 向 **0 changed px / 0 位移**（before 均值 50–77%）。
- A/B 开关：`DR_MERC_BAR_ANIM=1` 恢复旧 `[bar,bar,bardrink,bardrink]` 循环（复现/对比/回滚用；默认关闭）。
- `gm_merc_<cls>_bardrink.rgba` 仍保留在资产契约（28 张）里供未来"从 bar 基底派生"的正式 drink 帧，但默认世界绘制不使用。
- 若后续要"真·举杯"：只允许基于 `bar` 基底做局部手臂/杯替换（mask 外逐像素相同），或重新生成一套"同基底两帧"再跑同一循环校验；**不要再独立生成两帧**。

---

## 4. 清晰度：在"目标显示尺寸"上验收

> 关键认知：显示尺寸只有 ~73–76 px；素材 768 / 角色 250 px 高只是"可下采样预算"。**清晰度 = 显示像素 + 去污染 + 边缘/局部对比**，不是文件分辨率数字。

本次（`enhance_sheets.py`，不改 alpha/锚点）：
1. **post-compose 去绿边**：task-132 在缩放前 key 绿幕；PIL 对 RGBA 缩放不预乘，alpha=0 的绿色 RGB 又被混回半透明边缘。实测 28 张共 **54,488 个边缘 px 的 chroma>22（最高 255，如 [186,255,186,26]）**——这就是"绿边/发糊"。二次 despill：`chroma=g-max(r,b)>18 → g=max(r,b)+min(chroma,10)`；unsharp 后再兜底 `>20 → max(r,b)+8`。结果 edge green **0**（`enhance_stats.json`）。
2. **raw 级 unsharp**：`UnsharpMask(radius=1.8 raw px ≈0.55 显示 px, percent=90, threshold=3)`；不要更大 radius（会出白边/破坏写实）。
3. **饱和度 +6%**（围绕 luma），让甲片/发丝/脸在 16-bit 下不灰。
4. **显示放大**：66→76 px（+15% 线性像素；五官/甲片多 ~15% 像素）+ 影随宽度。
5. **验收**：目标 1:1 渲染（`render_evidence.py` 复刻 3×3 超采样 + RGB565 混合 + 影），4× 最近邻放大看；对比 `before_bar_4class.png`/`after_bar_4class.png`/`scale_default_vs_merc.png`。
6. **未做/后续可选**：Seedance 更高分（seed 1024 已用，每角色约 250 px 高，显示 76 px 为 3.3× 下采样，重生成收益有限）；真超分（Real-ESRGAN 等）；身体分层（头/甲/武器独立层）后再缩。若做：保持 768×768×28 资产契约和锚点校验，alpha 不可变。
7. 色板保持 2001 美型写实：钢灰/古铜/暗红、象牙白/苔绿、黑皮+余烬橙；不要 Q 版/旧怪物（本次只做去污染+锐化，未重画）。

---

## 5. 改动前必做的量测（本次命令）

```powershell
$py='C:\Users\DELL\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
$S='D:\BuildTools\merc-art-scale-assets\scripts'
& $py "$S\body_metrics.py"        # 默认男/女/佣兵 行宽剖面（头/肩/身高）
& $py "$S\analyze_raw.py"         # 28 张 raw 逐格 bbox/质心/bottom（bar vs bardrink 位移表）
& $py "$S\enhance_sheets.py"      # 去绿边+unsharp+sat → out\（alpha 保持）
& $py "$S\render_evidence.py"     # 1:1 游戏尺度 before/after 帧、GIF、对比表、比例图
& $py "$S\verify_sheets_scale.py" # 1546 项锚点/边距/哈希校验（基于 verify_sheets_2001 仅改 OUT）
& $py "$S\verify_bar_scale.py"    # 循环 0 像素差 + 比例/点击窗/裁剪 22 项
```

实际结果：`verify\verify.json` 1546 PASS/0 FAIL；`evidence\verify_bar_scale.json` 22 PASS/0 FAIL；
`jump_metrics.json`（before 位移/差异）；`enhance_stats.json`（alpha identical 28/28、edge green 0）。

---

## 6. 构建 / 资产部署清单

```powershell
# 普通（baseline，无 GM_DEV_BUILD）
powershell -NoProfile -ExecutionPolicy Bypass -File `
  'D:\Dragonraja-worktrees\merc-art-scale\tools\gm-client\build-gm.ps1' `
  -ClientDir 'D:\Dragonraja-worktrees\merc-art-scale\服务端\Client\Debug' `
  -OutRoot 'D:\BuildTools\merc-art-scale-build-release' -WithResources
# GM（+ /DGM_DEV_BUILD）
... 同一脚本 ... -OutRoot 'D:\BuildTools\merc-art-scale-build-gm' -DevMode -WithResources
```

本次（`d230682`，build-info `gitHead=d2306823…`、`gitDirty=false`）：

| 产物 | SHA-256 | bytes |
|---|---|---|
| 普通 `dragonraja.exe` | `2860E8850FC4CB8EC0C63370F1CD5797876E6A016F2EBDD129A7A61960A54D65` | 4,484,096 |
| GM `dragonraja-gm.exe` | `F5F28BF0D48EE69178430739876A6FC869D72404F2A90D400FCF8339EDAA170E` | 4,709,888 |
| raw 包（28 张，enhanced） | bundle `24383d610fe45d9db36dd02dd7ab5067fe0dd01b6007de12984240716dfc4114`（逐文件见 `enhance_stats.json`） | 28×2,359,296 |

部署 = **exe + 28 raw（`gm_merc_<cls>_<state>.rgba`）**：
- `LoadSheet` 顺序：`./data/gm_merc_*.rgba` → `./gm_merc_*.rgba`（exe 旁）。**`./data` 优先**：若客户端 data 目录有旧 raw，会盖过 exe 旁的新 raw（本次隔离客户端 data 无 gm_merc，不影响）。
- 目标：`<client>\data\`（推荐）或 `<client>\`；exe 同目录即可。
- 回滚：`DR_MERC_NEWART=0` 或移除 raw → 回旧 NPC 精灵；A/B 旧跳动：`DR_MERC_BAR_ANIM=1`；回退 exe 到 `D90E8D43…`（V4 普通）/`5A2F4A38…`（V4 GM）并还原 2001 raw。
- 本任务**未部署共享**；仅 `D:\BuildTools\merc-art-scale-assets\` 与候选构建根；共享仍 V4。

---

## 7. 实机验收注意（本次踩坑）

- **前台独占**：DSH 浏览器 / 其它客户端置顶时，`Save-Shot`（屏幕抓取）会把遮挡窗口截进去；`SetForegroundWindow` 后 DSH 很快抢回 → 抓图无效。实机前关掉/最小化会抢前台的窗口，或让 lead 协调独占 2–3 分钟；`fgIsGame=False` 时自动 click 会退化为 PostMessage（可能不触发）。
- **角色位置**：quick8 还原 baseline 后角色在出生草原（cows），不在酒吧；需 GM 客户端 F9 坐标传送/走位到酒吧；旧证据坐标：bar NPC ≈ (624/656/688/720, 265)（1280×720）。
- **只读**：实机仅截图/真实点击/只读 admin STATUS；不写 DB/INI/rollback；不碰共享 PID 352196。
- **本次实机**：隔离客户端登录进世界成功，但截图被前台 DSH 遮挡、且未到酒吧；**实机未验**，证据不采用（`live\` 保留现场，报告标未验）。离线 1:1 复刻 + 代码审计 + 构建 + 自动校验为已验范围；由独立 QA 在无遮挡时补：默认男女 vs 4 职业站/坐、连续帧 0 变化、点击 4 职业窗/bust。

---

## 8. 一页检查清单（提交前逐项打勾）

- [ ] 默认男/女基准已量（64–67 px、头 ~7–8 px、肩 ~18–35 px）；目标显示高写入代码常量并注释。
- [ ] 28 张 768×768 raw 锚点 `(96,362)`：`verify_sheets_scale.py` 0 FAIL。
- [ ] bar/bardrink：同一固定基底；默认单帧或派生帧 mask 外 0 变化；`verify_bar_scale.py` 0 像素差/位移 ≤1 px。
- [ ] 4 职业显示高极差 ≤1.5 px；坐姿含凳 72–73 px；不遮/不裁；点击窗与名签不破。
- [ ] 无绿边（edge green=0）、raw unsharp 参数记录；alpha 与上一版逐字节相同。
- [ ] before/after 接触表 + GIF + 位移表 + 比例并排图已存 `evidence\`。
- [ ] 普通+GM 构建 hash/bytes/gitHead/gitDirty；asset bundle hash 记录。
- [ ] 部署清单/回滚开关；未部署共享要写明。
- [ ] 实机（若允许）：独占前台、到酒吧、连续 ≥4 帧、点击 4 职业窗、截图归档；失败/被遮挡就如实标"实机未验"。
