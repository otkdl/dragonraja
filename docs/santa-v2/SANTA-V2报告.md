# SANTA-V2 报告 — 拐杖糖握持 / 战斗动作 / 8 向 × 6 状态脚底锚点 + 角色模板生成 Skill

**任务：** task-104（实现 + 自测 + 构建 + skill；**不部署共享、不改 main/共享 data/用户客户端、不动真实 DB/INI**；独立 QA 另派 task-107）。
**分支 / 工作树：** `fix/santa-v2` @ `D:\Dragonraja-worktrees\fix-santa-v2`，基于 `feature/map-obj-final` @ `aaca9f3`（task-96 全向统一）。
**新 exe：** `D:\BuildTools\santa-v2-build\out\dragonraja-gm.exe`，SHA-256 `D4DCDF07A9D6186BAEE435ABA7F9420E81DA7B0B37F2FF0D58F5484B49058342`，4,555,776 bytes（GM_DEV_BUILD，带资源；CL 16.2s / RC 0 / LINK 0.8s，rc=0）。
**新资产 / 脚本 / 证据：** `D:\BuildTools\santa-v2-assets\`（`out\`、`evidence\`、`analyze_before.py`、`idle_zoom.py`、`make_report_tables.py`）；worktree 副本 `docs\santa-v2\`。
**新 skill：** `C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`（已注册可加载）；工具包 `D:\DragonRajaGM\tools\character-template\`。
**时间：** 2026-12-26 00:31–01:0x（约 35 分钟，含构建/自测/证据/skill）。

---

## 1. 结论

| 用户反馈 | 根因（复现 + 量化） | 本次修复 | 验证 |
|---|---|---|---|
| ① 武器拿取位置/握持不对 | 旧拐杖糖坐标虽在手套中心，但**整根画在身体+手套之上**（手被完全遮住=“没握住”）；battle 拄地像拐杖、attack1 竖直贴脸、attack2 横在腰际；`fit` 平移 grip 最多 2px；握点在脸侧时糖直接盖脸（脸上半部改动 **828–3977 px**） | 合成顺序改为 `身体→拐杖→头部还原→手套盖杖`（低扫为身体→拐杖→手套盖杖）；握点 = **持械手套中心随姿态变换后的坐标**；适配只围绕 grip 缩放、**绝不平移 grip**；battle/attack1 拐杖在头后（不穿脸）、从手套中伸出 | 24/24 格：手套盖杖像素 **202–316**、握手外 14–32px 环带可见杖像素 **193–810**；脸/帽改动 **0 px**；grip 偏移 0（仅 fit 缩放） |
| ② 战斗动作不对 | 旧 battle/attack1/attack2 的**身体像素 = idle 站姿**（仅旋转糖），没有姿态变化；battle 立地、attack1 仅上举、attack2 水平横腰，三态难区分 | 以脚踝为支点做**姿态变换**（靴子逐字节不动）+ 重新设计武器动作：battle **举杖待机**（钩过帽顶、底端离地 35–42px、轻前倾）；attack1 **高举/蓄力**（钩高过帽 22–35px、斜跨头顶、后仰 4–14px、拔高 3%）；attack2 **低位横劈/下劈**（钩贴近靴前地面 0–9px、下蹲 7%、向挥击方向倾 13px、糖从手扫向对侧低位） | 24/24 格姿态判定过；目检 `after_all8x6.png` / `action_before_after_8dir.png` |
| ③ 不同角度出现在不同位置 | 旧锚点 = **bbox 中心**（帽/须/手臂/武器把 bbox 拉偏）：每向 idle 脚底中心相对 bbox 中心偏 -9~+11 cell px；8 向 × 6 状态脚底中心屏幕 x 误差极差 **5.74px**（如 idle dir2 −2.99、dir6 +1.99、attack2 dir6 +2.75）；walk 固定 drawH=65 会随步幅缩放；影子宽度跟 cane bbox 变 | `GmDevVisual.cpp` 新增 `ComputeIdleAnchors()`：**锚点 = 每向 idle 脚底中心**（最低 14% 带两只靴子 x 范围中点）；**所有 6 状态同一公式** `drawH=65*bboxH/idleBBoxH[dir]`、`anchorFrac=(idleFootCx-bboxLeft)/bboxW`；姿态以脚踝为支点（靴子不动）；影子宽度按 idle 身体宽 | 48 格重算：水平误差 **max 0.50px**、极差 **1.00px**（容差 |x|≤1.0px）；垂直静态 0px、步态 bob 1px；见 §4 全表 + `anchor_before_after.png` |
| ④ 要可复用 skill、下回一次生成 | 旧流程无参数化/无自动验收/只在任务目录 | 新 skill `character-template-generation` + `D:\DragonRajaGM\tools\character-template\`（生成器/校验器/拼图/模板/README）；**本次 Santa 素材就是用它一条命令生成** | 生成 10.8s、校验 **281 PASS / 0 FAIL**、拼图 3 组；命令与结果见 §6 |

**未做/残余（如实）：** ① Seedance MCP 本机不可用（`127.0.0.1:47821` 连接超时）→ 未重新 AI 绘制基础身体，仍以现有 idle 卡通身体为基准（用户已认可身体）；② attack2 的 **dir2/dir6** 受 192px 格宽限制，拐杖比其他方向短（约 100px vs 140px，`A` 54–58 vs 71–98）；③ 身体高度在主动姿态下有 2–4px 变化（attack1 67px、attack2 61px、battle 64.7px；脚底/锚点不动）——这是有意的后仰拔高/下蹲；④ 未实机跑（共享服务/桌面不打扰），实机截图/转向/战斗/ F9/ON-OFF/免伤/aggro/步态/影 由独立 QA task-107 复核；⑤ 无部署、未改共享 data/main/DB/INI。

---

## 2. 根因复现（before，aaca9f3 / task-96）

证据：`evidence/before_analysis.json`、`before_all8x6` 系列、`before_after_action_all8.png`、`before_game_scale_all8x6_3x.png`；脚本 `scripts/audit_before.py`。

**2.1 锚点漂移（统一脚底中心口径，前后同口径）**

idle 各向 bbox 与脚底中心（cell 坐标；脚底中心 = 最低 14% 行带两靴 x 范围中点）：

| dir | idle bbox | body bbox 中心 x | 脚底中心 x | bbox 中心 − 脚底中心 |
|---|---|---|---|---|
| d0 | (7,46,185,346) | 96.0 | 96.0 | 0.0 |
| d1 | (18,47,175,351) | 96.5 | 88.0 | +8.5 |
| d2 | (32,49,166,351) | 99.0 | 87.5 | +11.5 |
| d3 | (23,52,168,349) | 95.5 | 92.0 | +3.5 |
| d4 | (9,52,183,346) | 96.0 | 96.5 | −0.5 |
| d5 | (24,53,168,350) | 96.0 | 100.0 | −4.0 |
| d6 | (26,49,160,352) | 93.0 | 104.5 | −11.5 |
| d7 | (17,47,174,351) | 95.5 | 104.0 | −8.5 |

旧规则（idle/walk/walkB：drawH=65、anchor=bbox 中心；combat：drawH=65·bboxH/idleH、anchor=idle 身体 bbox 中心）→ 脚底中心屏幕 x 误差：idle d2 **−2.99px**、d6 **+1.99px**、d7 +1.84px；attack2 d6 **+2.75px**；**8 向 × 6 状态极差 5.74px**（>1px 容差 5 倍以上）。方向 d1→d2→d6 一转身脚底横移 ~5px，与用户“不同角度出现在不同位置”吻合。

另：旧 walk/walkB 固定 drawH=65（步幅 bbox 更高时身体被缩小）、combat drawH 随含糖 bbox 变化（battle 67 / attack1 69–73 / attack2 61）；落地影宽按含糖 bbox（同一角色不同状态影子大小不同）。

**2.2 握持 / 穿脸（旧素材逐格）**

- 旧 `battle`/`attack1` 拐杖糖在身体+手套之上：脸上半部（idle y<200 的不透明像素）被改动 **battle 828–3977 px、attack1 955–3517 px**（8/8 向都有）——即“穿脸/穿帽”。糖经过的位置把棕色手套完全盖住 → 手不可见。
- 旧 `attack2` 糖在腰际水平横跨身体（grip 在手套高度 y≈240–255），hook 仅到 y≈295–321，离地远；8 向身体仍是 idle 站姿。fit 0.626–0.864；d0/d2/d4/d6 握点被 `best_cane` 平移 ±2px（`grip_after` ≠ 手套中心）。
- 旧 `battle` 拐杖竖立在身侧、底端着地（拄拐）；`attack1` 竖直上举贴在帽/脸侧；三态身体像素完全相同（patch 只在糖）。

**2.3 旧逻辑为何“握点坐标对但看起来不对”**

旧 `gen_santa_style_unify.py` 的 `GRIP_PRIMARY` 确实取在手套中心（复测 grip 距手套 0px），但：合成顺序 `cell=body.copy(); cell.alpha_composite(layer)` → 糖盖住手套；身体无姿态变化；糖在脸前；这些共同造成“拿取位置/握持不对 + 战斗动作不对”。

---

## 3. 修复方案

### 3.1 资产（`character-template-generation` 管线生成）

文件：`D:\BuildTools\santa-v2-assets\out\gm_santa_v2_{battle,attack1,attack2}.rgba`（768×768 raw RGBA，2,359,296 bytes）；idle/walk/walkB 逐字节复制源。

| 状态 | 身体姿态（脚踝支点，靴子不动） | 拐杖糖（握在持械手套中心，随姿态变换） | 图层 |
|---|---|---|---|
| battle | 轻前倾 shear=3·facing+1（+1…+4px）、sy=0.995 | `hat_plus`: 钩顶 = 帽顶上方 0px（实测高 2–14px）；底端离靴底 35–42px；向身体中心倾 25% | 糖在头/帽后、躯干前；手套盖杖 |
| attack1 | 后仰 shear=−10·facing−4（−11…−14 / d0,d4 −4px）、sy=1.03（拔高 3%） | `hat_plus`: 钩顶 = 帽顶上方 28px（实测 22–35px）；斜跨头顶（tilt 0.92）；短端 B=10 | 同上（不穿脸） |
| attack2 | 向挥击方向倾 shear=±13、sy=0.93（下蹲 7%） | `low_sweep`: 从手套向斜下方扫到靴前低位，钩底距靴底 0–9px（gap 8）；dx `[100,-108,53,78,74,-72,-48,68]`；短端 B=8 | 糖在身体前（低于手，不过脸）；手套盖杖 |

配色/粗细沿用 task-96 拐杖糖调色板（白 `#F5ECDB` / 红 `#C92D26` / 深线 `#521F19`，宽 13.5、钩半径 20、4× 超采样），与卡通角色同调；**身体 = idle 原像素**（仅仿射姿态变换 + 头部还原，不重绘、不缩放贴图）→ 画风 100% 继承 idle。

**关键实现点（`generate_template.py`）**
- `foot_center()`：idle 最低 14% 行带（≥8 行，alpha>64）两只靴子 x 范围中点（与 C++ `ComputeIdleAnchors` 同一算法）。
- `transform_body()`：脚踝以上 `sy` 缩放 + 随高度线性 shear；`y≥pivot` 像素**逐字节复制** → 靴底/脚底中心不变。
- `pose_map()` 把手套中心按同一变换映射为 `grip`；拐杖绕 grip 绘制；`fit_cane()` 只允许围绕 grip 缩小（不再平移）；`hand over` 用变换后 body 椭圆（rx15,ry17）盖回。
- `head_region()` + 头部还原：抬杖时保证头部/帽区域 0 px 改动。

### 3.2 客户端（`服务端/Client/Debug/GmDevVisual.cpp`，+71/−26）

| 改动 | 说明 |
|---|---|
| `g_IdleFootCx[8]`、`g_IdleBBoxH[8]` + `ComputeIdleAnchors()` | Load 时从 idle 计算每向脚底中心/bbox 高（与 Python 校验同算法）；失败则 `g_UseV2=false` 回退 v1 |
| `GmDevVisual_DrawSanta` 锚点/缩放 | 所有 v2 状态统一：`drawH=round(65*bboxH/idleBBoxH[d])`；`anchorFrac=(g_IdleFootCx[d]-bounds[0])/bw`（钳制 0.05..0.95）；取代旧 `pose>=3` 特判与 bbox 中心 |
| 落地影 | `DrawGroundShadow(view, baseCenterX, baseFootY, bodyW)`，`bodyW = round(idleBBoxW*drawH/idleBBoxH)` → 影子大小/位置不随糖/姿态变化 |
| 未改 | `[GM]`+原生标签并存、F9 自绘/原生、GM ON/OFF、免伤/aggro、8 向映射（col=d%4,row=d/4）、步态序列 `[walkA,idle,walkB,idle]`、`footBob`（仅步态摆动帧 1px）、`StableBaseRef` 原生参考帧、`DrawScaledRGBA` 565 混合、v1 回退 |

**容差定义（写入校验）**：水平脚底锚点 `|err| ≤ 1.0px`（`dstX` 整数取整理论上限 1px）；垂直静态 `0px`，步态摆动 1px（沿用既有 `footBob`）。身体高度变化归因于主动姿态（见 §1 残余③），锚点/脚底不动。

---

## 4. 全 8 向 × 6 状态证据表

### 4.1 脚底锚点误差：旧规则/旧素材 → 新规则/新素材（px，相对 baseCenterX）

| dir | idle | walk | walkB | battle | attack1 | attack2 |
|---|---|---|---|---|---|---|
| dir0 | -0.50 → **-0.50** | -0.50 → **-0.50** | +0.68 → **+0.16** | -0.50 → **+0.39** | -0.50 → **-0.17** | +0.07 → **-0.25** |
| dir1 | -1.84 → **+0.16** | -2.20 → **-0.20** | -2.23 → **-0.02** | -1.84 → **-0.15** | -1.84 → **+0.04** | -1.45 → **+0.25** |
| dir2 | -2.99 → **+0.01** | -1.44 → **+0.11** | -1.67 → **-0.09** | -2.99 → **-0.38** | -2.99 → **+0.02** | -2.75 → **+0.17** |
| dir3 | -0.77 → **+0.23** | -0.86 → **-0.38** | -0.80 → **+0.24** | -0.77 → **+0.02** | -0.77 → **+0.11** | -0.93 → **+0.08** |
| dir4 | +0.11 → **+0.11** | +0.32 → **-0.17** | -1.15 → **+0.39** | +0.11 → **+0.34** | -0.28 → **+0.16** | +0.34 → **-0.22** |
| dir5 | +0.89 → **-0.11** | +0.97 → **+0.50** | +0.80 → **+0.28** | +0.89 → **-0.01** | +0.89 → **-0.45** | +1.15 → **-0.08** |
| dir6 | +1.99 → **-0.01** | +0.89 → **-0.11** | +1.01 → **+0.40** | +1.99 → **+0.17** | +1.99 → **-0.20** | +2.75 → **-0.17** |
| dir7 | +1.84 → **-0.16** | +1.09 → **-0.37** | +2.25 → **+0.13** | +1.84 → **-0.06** | +1.84 → **-0.40** | +1.82 → **-0.25** |

**全 48 格：before 极差 5.74px → after 极差 1.00px（max|err| 0.50px）；容差 ≤1.0px。垂直：静态 0px，walk/walkB 摆动 1px。**
（`anchor_table.md` 为同一数据；`anchor_before_after.png` 为 12 行×8 向十字线图：青线 baseCenterX、黄线 baseFootY、红十字脚底锚点，before 可见人物偏离青线、after 全部贴线。）

### 4.2 握持 / 姿态逐格（grip=变换后手套中心 cell 坐标；A=长段；θ=旋转；lean=顶部水平位移；sy=纵向姿态）

| dir | battle grip / fit / A / θ / lean / sy | attack1 grip / fit / A / θ / lean / sy | attack2 grip / fit / A / θ / lean / sy |
|---|---|---|---|
| dir0 | (22,240) fit 1.00 A 174 θ+5° lean +1 sy 0.99 | (21,238) fit 1.00 A 200 θ+18° lean -4 sy 1.03 | (25,245) fit 0.98 A 98 θ+123° lean +13 sy 0.93 |
| dir1 | (151,250) fit 1.00 A 183 θ-4° lean +3 sy 0.99 | (147,248) fit 1.00 A 209 θ-12° lean -11 sy 1.03 | (147,255) fit 0.94 A 98 θ-120° lean -13 sy 0.93 |
| dir2 | (107,255) fit 1.00 A 186 θ-1° lean +4 sy 0.99 | (103,253) fit 1.00 A 212 θ-1° lean -14 sy 1.03 | (109,259) fit 1.00 A 58 θ+137° lean +13 sy 0.93 |
| dir3 | (37,252) fit 1.00 A 180 θ+4° lean +3 sy 0.99 | (33,250) fit 1.00 A 206 θ+15° lean -11 sy 1.03 | (39,256) fit 0.98 A 76 θ+127° lean +13 sy 0.93 |
| dir4 | (19,244) fit 1.00 A 172 θ+6° lean +1 sy 0.99 | (18,242) fit 0.98 A 194 θ+19° lean -4 sy 1.03 | (22,249) fit 1.00 A 77 θ+130° lean +13 sy 0.93 |
| dir5 | (155,253) fit 1.00 A 180 θ-4° lean -1 sy 0.99 | (156,251) fit 1.00 A 206 θ-14° lean +3 sy 1.03 | (152,257) fit 1.00 A 72 θ-129° lean -13 sy 0.93 |
| dir6 | (84,256) fit 1.00 A 187 θ+1° lean -2 sy 0.99 | (85,254) fit 1.00 A 213 θ+2° lean +6 sy 1.03 | (81,260) fit 1.00 A 54 θ-140° lean -13 sy 0.93 |
| dir7 | (41,251) fit 1.00 A 184 θ+4° lean -1 sy 0.99 | (42,249) fit 1.00 A 210 θ+12° lean +3 sy 1.03 | (44,255) fit 1.00 A 71 θ+132° lean +13 sy 0.93 |

### 4.3 自动校验逐格结果（`verify_report.txt` 281 PASS / 0 FAIL；`summary_tables.md` 全表）

- 手套盖杖 px：**202–316**（通过线 ≥60）；握点外 14–32px 环带杖像素：**193–810**（≥40）→ 24/24 格手在杖上、杖从手中伸出。
- 脸/帽改动：**0 px**（24/24）；cell 边缘裁切：**0 px**（24/24）；`diff_outside_cane_hand = 0`（身体=变换后的 idle 原像素）。
- 靴底 == idle 靴底：24/24（无浮空/下沉）。
- 姿态：battle 钩顶 37–43 vs 帽顶 46–53（高 2–14px）、底端 294–311 vs 靴底 346–352（离地 35–42px）；attack1 钩顶 10–33 vs 帽顶 46–53（高 22–35px）、后仰 −14…+6（朝背离朝向侧 4–14px）；attack2 钩底 345–350 vs 靴底 346–352（0–9px 贴地）、sy 0.93、θ ±120°–140°。
- 渲染高度（drawH，含糖 bbox）：battle 67、attack1 69–73、attack2 61；**本体显示高 = 65×sy：battle 64.7 / attack1 67.0 / attack2 60.5**（脚底不动，属主动姿态幅度）。

**证据图（`D:\BuildTools\santa-v2-assets\evidence\`，worktree `docs\santa-v2\evidence\` 同副本）：**
- `after_all8x6.png`：6 状态 × 8 向 raw 格（新）— battle 举杖、attack1 高举起手、attack2 低位横劈，手在杖上、不穿脸。
- `action_before_after_8dir.png`、`before_after_action_all8.png`：battle/attack1/attack2 before vs after × 8 向。
- `after_game_scale_all8x6_3x.png` / `before_game_scale_all8x6_3x.png`：65px 游戏尺度 + 落地影（同规则）。
- `anchor_before_after.png`：before/after × 6 状态 × 8 向脚底十字线。
- `idle_zoom_grid.png`：idle 放大网格（选持械手套坐标依据）。

---

## 5. 改动文件 / 提交

| 文件 | 改动 |
|---|---|
| `服务端/Client/Debug/GmDevVisual.cpp` | SANTA-V2 锚点/缩放/影子规则（+71/−26）：`ComputeIdleAnchors`、全状态统一 `drawH/anchorFrac`、影子宽度按 idle 身体宽；注释更新 |
| `服务端/Client/Debug/gm_santa_v2_battle.rgba` | 新 SHA `BE0DCB010A3D0061F2B6336ECD50A80CE4B7A240CEB6CE42DFC773C208983AFB` |
| `服务端/Client/Debug/gm_santa_v2_attack1.rgba` | 新 SHA `650ED5CFFD30FD5260D8CA2EA95B9DD340FEF15871C645FB826C227A7E9895A0` |
| `服务端/Client/Debug/gm_santa_v2_attack2.rgba` | 新 SHA `7B8EE784B4F6EFA424B9D35A0AAB8739FB6CFAA4AA61B8450C01E504419F7666` |
| `docs/santa-v2/` | 报告副本、脚本副本、证据图、3 个 raw 副本、meta |
| 仓库外 | `C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`；`D:\DragonRajaGM\tools\character-template\`（生成/校验/拼图/模板/README）；`D:\BuildTools\santa-v2-assets\`；`D:\DragonRajaGM\docs\SANTA-V2报告.md` |

**未改：** `gm_santa_v2_idle/walk/walkB.rgba`（与源逐字节相同）、`gm_santa_v1.rgba`、其它 `GmDev*`/`Char*`/协议/服务端/DB/INI/IME；`[GM]`+原生并存、F9、ON/OFF、免伤/aggro、8 向映射、步态、`StableBaseRef`、v1 回退保持不变。共享 `D:\DragonRajaClient\data\gm_santa_v2_*` 6 个哈希 == aaca9f3 基线（校验通过）；未写入共享/用户客户端。

**commit：** 见 §10（代码/资产/证据 + 报告分步提交）。

---

## 6. 角色模板生成 Skill（可复用、已实际使用）

- **Skill：** `C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`（frontmatter `name/description/whenToUse`，已注册进会话技能目录，可 `skill` 加载）。
- **工具包：** `D:\DragonRajaGM\tools\character-template\`
  - `generate_template.py` 生成器（CLI + 可 import 库；参数化 `hand/facing/palette/poses`）
  - `verify_template.py` 自动验收（281 项；退出码 0=全过；产出 `verify_report.txt`/`verify.json`/`anchor_table.md`）
  - `make_sheets.py` 拼图（raw 8×6、65px 游戏尺度、before/after、脚底十字线）
  - `templates/santa.json`（本次参数）、`templates/_example_character.json`（新角色模板示例）
  - `audit_before.py`、`idle_zoom.py`（审计/选手套辅助）
  - `README.md`（流程/命令/新角色改法/本次结果）
- **Skill 内容：** 何时用；资产契约（768×768 raw、4×2 格、192×384、8 向映射、6 状态）；输入/参考图规范（已有 8 向或 Seedance 基础图提示词）；锚点/握持/不穿脸三条硬规则与容差；一次生成流程（3 条命令 + 集成）；自动校验表；before/after 证据与验收清单；常见失败与修复表（脱手/穿脸/手没握住/跳位/变小/无动作/裁切/两套画风/Seedance 不可用）。
- **本次证明（用它生成 Santa combat 素材）：**

```powershell
$py='C:\Users\DELL\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
$T='D:\DragonRajaGM\tools\character-template'
& $py "$T\generate_template.py" --config "$T\templates\santa.json"                                      # 10.8s，24 格 + meta
& $py "$T\verify_template.py" --config "$T\templates\santa.json" --out-dir D:\BuildTools\santa-v2-assets\out --evidence-dir D:\BuildTools\santa-v2-assets\evidence   # 281 PASS / 0 FAIL
& $py "$T\make_sheets.py" --before-assets D:\DragonRajaClient\data --after-assets D:\BuildTools\santa-v2-assets\out --evidence D:\BuildTools\santa-v2-assets\evidence
```

结果：`verify_template.py` → **RESULT 281 PASS / 0 FAIL**（`evidence/verify_report.txt`）；`anchor_table.md` 极差 5.74→1.00px；三组对照图已生成并目检。**一次生成可用**：输入只有 idle 基准 + 一份 JSON 参数；没有手工逐格修图。

---

## 7. 构建

```
powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\build-gm.ps1 `
  -ClientDir D:\Dragonraja-worktrees\fix-santa-v2\服务端\Client\Debug `
  -OutRoot D:\BuildTools\santa-v2-build -DevMode -Jobs 8
PCH_EXIT=0; SOURCES=101; MP_BATCH=96 IMPORT_BATCH=5; CL_EXIT=0 (16.2s); OBJECTS=102; RC_EXIT=0; LINK_EXIT=0 (0.8s); rc=0
EXE=D:\BuildTools\santa-v2-build\out\dragonraja-gm.exe
SHA256=D4DCDF07A9D6186BAEE435ABA7F9420E81DA7B0B37F2FF0D58F5484B49058342  BYTES=4555776
build-info-gm.json: gitHead=01c9cb35b7e5c83ba979ee3b0d641d56ae4d12d9（clean HEAD，含 a574a49 代码/资产提交；gitDirty=false）, defines 含 /DGM_DEV_BUILD, resources=true；sourceSnapshot 的 GmDevVisual.cpp 与 worktree 当前文件 SHA-256 相同（F739E6F1…E8B9）
```
日志：`D:\BuildTools\santa-v2-build.log`、`D:\BuildTools\santa-v2-build\logs\`。`GmDevVisual.cpp` 无新增 warning/error（cl 日志仅既有其它模块 warning）。

---

## 8. 验收清单对照

- [x] 全 8 向 × 6 状态同一卡通角色（body 像素 = idle 原像素经姿态变换；`diff_outside_cane_hand=0`；无写实帧残留）
- [x] 24/24 战斗格：手在杖上（手套盖杖 202–316px）、杖从手中伸出（193–810px）、不穿脸（0px）、不裁切（0px）、不悬空（靴底=idle，糖底≤靴底）
- [x] battle 举杖待机 / attack1 高举起手后仰 / attack2 低位横劈下蹲，三态可区分（姿态量化 + 图）
- [x] 8 向 × 6 状态脚底锚点：极差 5.74→1.00px，max|err| 0.50px（≤1px 容差）；垂直静态 0 / 步态 1px；影子稳定
- [x] 自测 281 PASS / 0 FAIL；构建通过；exe/新 raw 路径+SHA 见 §3/§5/§7
- [x] Skill 已安装可加载 + 实际驱动本次生成；工具/模板/README/证据齐全
- [x] 共享 data 哈希未变、idle/walk/walkB 逐字节同源、未改 main/DB/INI/用户客户端；未部署共享
- [ ] 隔离实机：转向/和平↔战斗/攻击帧序/ F9/ON-OFF/免伤/aggro/步态/落地影 — **task-107 独立 QA**（本任务按要求不做独立 QA、不部署）

---

## 9. 残余风险 / 已知边界

1. **动作幅度中等**：战斗姿态是 idle 原像素的剪贴+脚踝支点剪切/下蹲 + 程序化拐杖，不是逐帧重绘；battle 轻前倾、attack1 后仰拔高、attack2 前倾下蹲，可读但不如手绘大动作夸张。若产品要求“大幅挥砍/手臂抬起”，需美术重绘或 AI 出 8 向动作帧（本次 Seedance 不可用）。
2. **attack2 dir2/dir6 拐杖偏短**（A 54–58；fit 1.0，未裁切），因 192px 格宽 + 出手点靠内，横劈距离有限；其余方向 A 71–98。均为低位贴地、手握持。
3. **身体高度主动变化**：attack1 67px（+2）、attack2 61px（−4）、battle 64.7（−0.3）——脚底与锚点 0px 不变；若验收要求身体高度 6 状态严格 65px，可把 `sy` 改 1.0（动作改为纯 lean），但下蹲/拔高观感会减弱。
4. **实机未验证**：离线按 C++ 规则 1:1 复算（bbox/anchor/drawH/影子/步态 bob），但 `baseCenterX/baseFootY` 来自原生 `StableBaseRef`（每向 `ox/oy/yl`）——本规则只保证**素材内部锚点**跨向/跨状态一致（0–1px）；若实机仍见方向偏移，需 QA 抓 `StableBaseRef` 的每向 `ox/xl/oy/yl` 再定（可将 base 也按 idle 参考归一）。攻击帧序（attack1 仅 cf0、attack2 cf>0）沿用 task-59 实测；新姿态下 attack1→attack2 有 4px 下蹲/倾身过渡，属动作变化。
5. **Seedance 不可用**：未重画基础身体/未生成新 idle；沿用用户认可的多角度卡通身体。
6. **回退**：`git checkout aaca9f3 -- 服务端/Client/Debug/GmDevVisual.cpp 服务端/Client/Debug/gm_santa_v2_{battle,attack1,attack2}.rgba` 或恢复旧 exe（task-96 `D:\BuildTools\santa-style-unify-build\out\dragonraja-gm.exe` `C7A229B5…05BBE` + 旧 raw `280FA0CF…/8E9E6E65…/5F3E4B03…`）。

---

## 10. 部署清单（本轮不执行）与提交

**部署清单（lead 批准后，独立 QA task-107 通过后）：**

| 文件 | 源 | 目标 | SHA-256 |
|---|---|---|---|
| dragonraja-gm.exe | `D:\BuildTools\santa-v2-build\out\dragonraja-gm.exe` | `<gm-client>\dragonraja-gm.exe`（先备份旧 exe） | `D4DCDF07A9D6186BAEE435ABA7F9420E81DA7B0B37F2FF0D58F5484B49058342` |
| gm_santa_v2_battle.rgba | `D:\BuildTools\santa-v2-assets\out\`（同 worktree `服务端\Client\Debug\`） | `<gm-client>\data\`（junction → 共享 `D:\DragonRajaClient\data`；部署前备份） | `BE0DCB010A3D0061F2B6336ECD50A80CE4B7A240CEB6CE42DFC773C208983AFB` |
| gm_santa_v2_attack1.rgba | 同上 | 同上 | `650ED5CFFD30FD5260D8CA2EA95B9DD340FEF15871C645FB826C227A7E9895A0` |
| gm_santa_v2_attack2.rgba | 同上 | 同上 | `7B8EE784B4F6EFA424B9D35A0AAB8739FB6CFAA4AA61B8450C01E504419F7666` |

- idle/walk/walkB/v1 不部署（未变）；3 个 raw 必须与**新 exe** 一起上线（旧 exe 仍按 bbox 中心锚点，会把新姿态算偏）；部署前备份旧 exe+旧 3 raw。
- **提交：** 分支 `fix/santa-v2`，worktree `D:\Dragonraja-worktrees\fix-santa-v2`；代码+资产+证据：`a574a49348fe924fd9caed873c4260cc45279ca3`；报告：`df4fa0e2f22fbc03420ebbe8de29807d647ace2b`；报告 SHA/构建信息更新：见 `git log -1`（当前 HEAD；报告副本 `docs/santa-v2/SANTA-V2报告.md`，根 `D:\DragonRajaGM\docs\SANTA-V2报告.md` 同步）。
- **未部署共享、未改 main/共享 data/用户客户端/DB/INI；未做独立 QA（task-107）。**
