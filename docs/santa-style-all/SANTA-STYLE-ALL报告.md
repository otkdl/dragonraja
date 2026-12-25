# SANTA-STYLE-ALL 报告 — 自绘圣诞老人 全 8 方向 × 全 6 状态统一为同一画风

**任务：** task-96（实现 + 自测 + 构建；独立 QA 由 task-97 负责；**未部署共享、未覆盖用户 gm-client、未改 main/共享 data、未动真实 DB/INI**）。
**分支 / 工作树：** `fix/santa-style` @ `D:\Dragonraja-worktrees\fix-santa-style`（基于 main `5d298d4`）。
**新 exe：** `D:\BuildTools\santa-style-unify-build\out\dragonraja-gm.exe`
**exe SHA-256：** `C7A229B5DE1600CBC8993204C3CBAC4DD7901AC18C30C0BEDAF84C7317205BBE`（4,548,608 bytes，GM_DEV_BUILD，带资源，20.6s，rc=0 / link=0）。
**提交：** `fix/santa-style` @ `2605594fd8ea4b5e5101e6893431f2923b224c08`（父 `5d298d4`）。
**新资产 / 脚本 / 证据：** `D:\BuildTools\santa-style-unify-assets\`（`out/`、`gen_santa_style_unify.py`、`make_sheets.py`、`verify.py`、`evidence/`、`DEPLOY.md`）；worktree 副本 `docs/santa-style-all/`。
**时间：** 2026-12-25 22:40–23:05（约 24 分钟）。

---

## 1. 结论

- **根因确认（审计）：** 当前共享素材实际有 **3 套设计**：
  1. `idle / walk / walkB` **全部 8 方向** = 同一套「圆脸、大头、宽身、亮红」卡通手绘风（24 格全部一致）；
  2. `battle / attack1 / attack2` 的 **dir0** = task-92 用 idle 正面身体贴旧拐杖糖臂的补丁 → 与 idle 同设计（3 格）；
  3. `battle / attack1 / attack2` 的 **dirs 1–7** = 另一轮生成的「瘦身、小头、脸部更写实、偏暗」旧设计（21 格）。
  → 用户看到“卡通/偏写实两风格在正面与侧面来回显示”与此完全吻合；仅贴 dir0 反而把原先“和平（卡通）↔战斗（写实）”的差异变成正面/侧面**同状态内**的跳变，观感更严重。
  详见 `evidence/before_all8x6.png`（6 状态 × 8 方向）；`evidence/zoom_baseline_d1.png`（idle / 旧 battle / 旧 attack1 / 旧 attack2 同向放大）。
- **基准选择：** 以 **idle / walk / walkB 的卡通大头设计**为唯一基准（24 格全一致 + action dir0 3 格 = 27 格占多数；且即用户附图左侧“卡通”版）。未选旧 action 写实设计（只有 21 格且分散在 3 状态）。
- **修复：** `battle / attack1 / attack2` **全部 8 方向**重建为「**该方向 idle 身体原像素** + 程序化拐杖糖道具」合成；idle/walk/walkB 一字未动。6 状态 × 8 方向现在共享**逐像素相同的角色本体**（帽/须/脸/比例/配色/服装全部等于 idle）。
  - `battle` = 拐杖糖拄地站立（钩在肩/头侧，底端落地）；
  - `attack1`（windup）= **举杖**：拐杖糖上举，钩高过头顶、下端离地（约腰高）；
  - `attack2`（strike）= **劈/扫**：拐杖糖横向下劈到身前低位（钩靠近地面）。
- **代码：** `GmDevVisual.cpp` 一处统一映射（所有 8 方向、所有状态同一规则）：action 帧 `drawH = 65 × bboxH / idleBboxH[dir]`、`anchorFrac = (idle 身体 bbox 中心x − bbox左) / bbox宽`，使**角色本体恒为 65px 高、恒在 idle 身体 x**，只补偿被拐杖糖撑大的 bbox。删除仅服务旧写实 action 的 `FootCenterFrac` 与 dir0 特判。
- **验证：** 构建通过；自测 **138 PASS / 0 FAIL**（`evidence/verify_report.txt`）；共享 data / `gm-client\data` 哈希未变；idle/walk/walkB 与源**逐字节相同**；action 帧相对 idle 的改动像素 **100% 落在拐杖糖 bbox 内**（`diff_outside_cane=0`），靴底行未被改动/未下移；全 8 向 × 6 状态 before/after 图见 §6。
- **未做：** 隔离实机截图/真实客户端交互（按分工由 **task-97** 独立 QA；本机共享服务/桌面不宜打扰）。无实机证据前，本报告结论限于素材、构建与离线同规则渲染。

## 2. 审计（before）

证据：`evidence/before_all8x6.png`、`evidence/before_game_scale_all8x6_3x.png`（旧规则 65px 同规则渲染）、`evidence/before_after_action_all8.png`、`evidence/zoom_baseline_d1.png`、`evidence/audit_before.json`。

| 状态 | dir0 | dirs 1–7 | 结论 |
|---|---|---|---|
| idle | 卡通大头 | 卡通大头 | 8/8 一致（基准） |
| walk | 卡通大头 | 卡通大头 | 8/8 一致 |
| walkB | 卡通大头 | 卡通大头 | 8/8 一致 |
| battle | 卡通大头（task-92 补丁，身体=idle） | **旧写实瘦身** | **混用** |
| attack1 | 卡通大头（task-92 补丁） | **旧写实瘦身** | **混用** |
| attack2 | 卡通大头（task-92 补丁） | **旧写实瘦身**（蹲步/弓步） | **混用** |

旧 action 体型参照（`docs/refs/gm-santa-v2-8dir.json` / task-92 报告）：battle 身体 ~242/bbox 247、attack1 身体 ~229/bbox 303、attack2 身体 ~208/bbox 208；而 idle 身体 ~300–304。同屏 65px 下表现为“正面大头卡通 65px、侧面瘦小写实”，即用户反馈。

## 3. 方案（为何不是重新 AI 生图）

1. **Seedance 不可用：** 本机 Seedance MCP 端点 `http://127.0.0.1:47821/mcp` 于 22:45 探测返回 **HTTP 502 Bad Gateway**（`probe_mcp.py`），无法重新生成；仓库/构建目录历史中也无同风格 action 候选素材（`git log --all -- '*gm_santa_v2*'` 仅 `b95060b` idle/walk、`2bf32be` walkB、`f3fc215` 旧写实 action、`e3b4e15` task-92 dir0）。
2. **确定性合成：** 每个方向的 action 帧 = 该方向 idle 格原样 + 拐杖糖。角色本体**不重绘、不缩放、不改色** → 8 向 × 6 状态角色设计天然 100% 统一，不可能再出现“某角度/某状态换人”。
3. **拐杖糖：** `gen_santa_style_unify.py` 按现有拐杖糖取色（白 `#F5ECDB` / 红 `#C92D26` / 深红描边 `#521F19`）用 PIL 4× 超采样手绘：粗描边+白芯+斜红纹+暗侧影；按方向在 idle 手套中心（`evidence/grid_idle.png` 网格 + 棕色手套连通域检测得到，见 `detect_gloves.py` / `gloves.json`）绕握点旋转摆放；所有 8 向同柄同纹同尺寸；若超出 192×384 格或底端低于 idle 靴底则围绕握点等比缩小/微平移（`after_meta.json` 记录每格 grip/theta/fit/shift）。
   - `battle`: 竖直拄地（A=150,B=78），8/8 fit=1.0、shift=0；
   - `attack1`: 上举（A=200,B=8，钩高过头顶、底端离地 ~70px），8/8 fit=1.0、shift=0；
   - `attack2`: 横劈（θ=±100°，朝该格空间较大一侧；dirs 2/6 受格子宽度限制等比缩到 0.63），fit 0.63–0.86，shift 仅 −2/0/+2px（仍在手套内）。
4. **渲染规则（`GmDevVisual.cpp`，全向统一）：** 见 §1 / §4。因为 action 帧的身体像素与 idle 同坐标，`drawH`/`anchorFrac` 用 **idle 的 bbox 身高与 bbox 中心**做基准，把“含拐杖糖的 bbox”换算回“身体 65px、身体中心=idle 中心”，**取代**原来按状态硬编码的 67/86/66 与 dir0 特判，也取代 FootCenterFrac。

## 4. 改动文件

| 文件 | 改动 |
|---|---|
| `服务端/Client/Debug/GmDevVisual.cpp` | 文件头注释更新为 SANTA-STYLE-ALL；删除 `FootCenterFrac()`（仅旧写实 action 用）；`GmDevVisual_DrawSanta` 的 drawH/anchor 改为统一规则：`g_UseV2 && pose>=3` → `drawH=round(65*bboxH/idleBboxH[dir])`，`anchorFrac=(idleBbox中心x-bbox左)/bbox宽`（钳制 0.05..0.95）；idle/walk/walkB 保持 `65 / 0.5` 原样。`+29 / −60` 行。 |
| `服务端/Client/Debug/gm_santa_v2_battle.rgba` | 新（8/8 dir 重建）SHA `280FA0CF322E36FE7566B670CD4FC344D937F940FDF100D69A1FE16E1C55CE4A` |
| `服务端/Client/Debug/gm_santa_v2_attack1.rgba` | 新（8/8 dir 重建）SHA `8E9E6E6583E524A470D1E721BB84A6CD39FB3CC3E4263C6BBC1497C5048A5E0C` |
| `服务端/Client/Debug/gm_santa_v2_attack2.rgba` | 新（8/8 dir 重建）SHA `5F3E4B036598034010CAF9A5058151B5901153217FB5154FD7DC231082569B58` |
| `docs/santa-style-all/` | 生成/证据/自测脚本、before/after 图、3 个新 raw 副本（本报告副本亦在此） |

**未改：** `gm_santa_v2_idle/walk/walkB.rgba`（逐字节同源）、`gm_santa_v1.rgba`、其它 `GmDev*`/`Char*`/协议/服务端/DB/INI/IME、`[GM]`+原生`[龙族官方]`、F9 自绘/原生、GM ON/OFF、免伤/aggro、8 向映射表（col=d%4,row=d/4 不变）、落地影（`DrawGroundShadow` 不变）、步态（walk/walkA/walkB/idle 序列、footBob 不变）。

## 5. 构建

```
powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\build-gm.ps1 `
  -ClientDir D:\Dragonraja-worktrees\fix-santa-style\服务端\Client\Debug `
  -OutRoot D:\BuildTools\santa-style-unify-build -DevMode -Jobs 8
PCH_EXIT=0; SOURCES=101; MP_BATCH=96 IMPORT_BATCH=5; CL_EXIT=0 (16.3s); OBJECTS=102; RC_EXIT=0; LINK_EXIT=0 (0.8s)
EXE=D:\BuildTools\santa-style-unify-build\out\dragonraja-gm.exe  SHA256=C7A229B5...05BBE  BYTES=4548608
build-info-gm.json: gitHead=5d298d4aaf4a845fc25738abcd81ac47762aed4c, gitDirty=true (仅 4 个预期改动), defines 含 /DGM_DEV_BUILD, resources=true
```

## 6. 自测 / 证据

脚本：`verify.py`（全部只读共享 data）、`make_sheets.py`、`audit.py`。日志：`evidence/verify_report.txt`（**138 PASS / 0 FAIL**）、`evidence/verify_cells.json`。

**A. 素材不变量**
- 共享 `D:\DragonRajaClient\data\gm_santa_v2_*` 6 个哈希 == 开工前；`D:\DragonRajaGM\gm-client\data`（junction）同哈希 → **未写共享/用户 data**。
- `out/` 的 idle/walk/walkB 与源逐字节相同（SHA `BD870192…` / `938A854A…` / `395B130E…`）；battle/attack1/attack2 为新哈希。
- 逐格（24 格）：相对 idle 的改动像素比例 5.7%–26.3%（仅拐杖糖）；**`diff_outside_cane = 0`**；`cell bbox 底 == idle 靴底`（无悬空/无下移）；格四边无 alpha>8（**无裁切**）。
- 逐格渲染数学（与 C++ 同公式复核）：所有 action 格 **身体显示高 64.71–65.43px**（整数 `drawH` 取整误差 ≤0.43px），**身体 x 偏移 ≤0.5px**（`int(anchor*targetW+0.5)` 取整误差）；idle/walk/walkB 仍 65.0px / 0.5。

**B. 画面（同一套 65px 规则离线渲染，含落地影）**
| 文件 | 内容 |
|---|---|
| `evidence/before_all8x6.png` / `evidence/after_all8x6.png` | 6 状态 × 8 方向 原始 192×384 格（全局对照） |
| `evidence/before_after_action_all8.png` | battle/attack1/attack2 × 8 方向 before/after 对照（6 行 × 8 列） |
| `evidence/before_game_scale_all8x6_3x.png` / `evidence/after_game_scale_all8x6_3x.png` | 同规则 65px 游戏尺度（3× 放大）+ 落地影，6 状态 × 8 方向；before 清楚复现“dir0 卡通大头 vs dirs1–7 瘦小写实”，after 全 48 格同一角色 |
| `evidence/zoom_baseline_d1.png`、`evidence/grid_idle.png` | 审计辅助（旧 action 与 idle 同向放大；idle 手套坐标网格） |

**C. 结论对照验收点**
- 全 8 方向 × 6 状态同一角色设计（帽/须/脸/比例/配色/服装=idle 原像素）→ before/after 图 + 像素差证据（diff 只在拐杖糖）。
- 转向 8 方向无风格跳变 → 8 向角色本体同为 idle；无写实帧残留（旧写实行全被替换）。
- 和平↔战斗无风格跳变 → idle 与 battle 仅差一根拐杖糖，身体像素/高度/anchor 相同。
- 拐杖糖/动作可读性 → battle 拄地、attack1 高举起杖、attack2 低劈横扫；8 向朝向正确（复用各向 idle 身体）。
- 锚点/高度/落地影/步态 → 身体 65px、x 偏移 ≤0.5px、bbox 底=靴底；`DrawGroundShadow`、walk/walkB 序列、footBob 未改。
- `[GM]`+原生标签、F9、GM ON/OFF、免伤/aggro、DB/IME → 相关代码零改动（`git diff` 仅 `GmDevVisual.cpp` 1 个源文件）。

## 7. 残余风险 / 已知边界

1. **姿态简化（最大取舍）：** 旧 action 的瘦身写实角色有蹲步/弓步/大幅转身；统一后身体=idle 站姿，动作只靠拐杖糖的「拄地→高举起杖→低位横劈」表达。8 向姿态可读、但不如旧图“大幅挥舞”夸张；这是“同一角色设计”与“保留旧动作”不可兼得时的取舍（与 task-92 在 dir0 的取舍一致，本次推广到全 8 向）。
2. **拐杖糖为程序化绘制**：粗描边/斜红纹/暗侧影与角色手绘厚涂略有质感差（轮廓更“干净”）；8 向同柄同纹、与角色红白配色一致；raw 3× 放大可见矢量感，65px 下不明显。`attack2` 的 dirs 2/6 因格子宽限制等比缩到 0.63（糖略短），其余 0.80–0.86；8 向仍都清晰可读。
3. **拐杖糖层级在身体前**：battle 的 dirs 2/6 糖拄在靴前（遮住少量靴/小腿像素，属拐杖糖 bbox 内，报告已量化）；dir0 等糖不遮靴。未做“糖在身后”的分层。
4. **实机未跑：** 本机共享服务/桌面未启，未做登录→选角→世界→转向→和平/战斗→攻击的实机截图与 F9/ON-OFF/aggro/IME 回归；由 **task-97** 在隔离客户端复核。离线渲染已按 `GmDevVisual_DrawSanta` 规则 1:1 复现（包含 565 前的 bbox/anchor/drawH 与椭圆影），但与 DDraw 真实像素仍有理论差异。
5. **缺表兜底：** 若某机缺 battle/attack1/attack2 raw：`g_UseV2` 只看 idle/walk；action 会回退 idle/walk（仍统一卡通，不会回到写实）；部署必须 3 个 raw 齐全。`attack3` 未提供（原有逻辑）。
6. 若产品坚持要“动态大姿态/写实版”：需要可用生图/美术重绘全 8 向×3 状态（Seedance 恢复后按 idle 参考图重生成），本次未做；回退见 §8。

## 8. 部署清单与回滚（本轮不执行）

**部署清单（lead 批准后）：**
| 文件 | 源 | 目标 | SHA-256 |
|---|---|---|---|
| dragonraja-gm.exe | `D:\BuildTools\santa-style-unify-build\out\dragonraja-gm.exe` | `<gm-client>\dragonraja-gm.exe`（先备份旧 exe） | `C7A229B5DE1600CBC8993204C3CBAC4DD7901AC18C30C0BEDAF84C7317205BBE` |
| gm_santa_v2_battle.rgba | `D:\BuildTools\santa-style-unify-assets\out\` | `<gm-client>\data\`（junction → 共享 `D:\DragonRajaClient\data`，部署前备份旧文件） | `280FA0CF…CE4A` |
| gm_santa_v2_attack1.rgba | 同上 | 同上 | `8E9E6E65…5E0C` |
| gm_santa_v2_attack2.rgba | 同上 | 同上 | `5F3E4B03…9B58` |

- idle/walk/walkB/v1 **不部署**（未变）。3 个 raw 必须一起替换。
- 详见 `D:\BuildTools\santa-style-unify-assets\DEPLOY.md`。

**回滚到 task-92 当前版本（A3E9/4A7E/2E61，含 dir0 混搭）：**
`git checkout 5d298d4 -- 服务端/Client/Debug/GmDevVisual.cpp 服务端/Client/Debug/gm_santa_v2_{battle,attack1,attack2}.rgba`（或拷 `D:\BuildTools\santa-front-fix-assets\out\` 的 3 个 raw + `santa-front-fix-build\out\dragonraja-gm.exe` 0A9C…）；同时恢复旧 exe 与旧 raw 备份。
**回滚到 task-92 之前（BFCE/8BAE/1E0D，全 8 向旧写实 action，但和平卡通↔战斗写实仍两风格，不推荐）：**
拷 `D:\DragonRajaGM\docs\refs\gm_santa_v2_{battle,attack1,attack2}.rgba`（或 `D:\BuildTools\santa-front-fix-assets\baseline\` 同哈希）进 `data`，exe 用 5d298d4 之前/或本 exe 的代码也能跑（新规则对全写实 action 也能让身体 65px 且同 anchor，但旧写实 action 的身体像素≠idle → 设计不一致仍在）。**此回退仅为候选，需 lead/用户确认；不得静默部分上线。**

## 9. 提交与交付

- 分支：`fix/santa-style`（worktree `D:\Dragonraja-worktrees\fix-santa-style`）；父 `5d298d4`；commit：**`2605594fd8ea4b5e5101e6893431f2923b224c08`**（`2605594`，24 files: 源码 1 + raw 3 + `docs/santa-style-all/` 20）。
- exe：`D:\BuildTools\santa-style-unify-build\out\dragonraja-gm.exe`，SHA-256 `C7A229B5DE1600CBC8993204C3CBAC4DD7901AC18C30C0BEDAF84C7317205BBE`，4,548,608 bytes。
- 新资产/脚本/证据：`D:\BuildTools\santa-style-unify-assets\`；worktree 副本 `docs/santa-style-all/`。
- **未部署共享、未覆盖用户 gm-client、未改 main、未动真实 DB/INI、未做独立 QA（task-97）。**
