# SANTA-FRONT-FIX 报告 — 自绘圣诞老人正面（direction 0）和平/战斗造型不一致修复

**任务：** task-92（实现 + 自测 + 构建；独立 QA 由 task-93 负责；未部署、未改 main、未动真实 DB/INI/共享 gm-client data）
**分支 / 工作树：** `fix/santa-front` @ `D:\Dragonraja-worktrees\fix-santa-front`（基于 main `a9ade05`）
**最近 exe：** `D:\BuildTools\santa-front-fix-build\out\dragonraja-gm.exe`
**exe SHA-256：** `0A9C134F3C931B8FF96B7B66783CC78477F302EB3944CF12060DD8DE706E31CD`（4,531,712 bytes，GM_DEV_BUILD，带资源）
**提交：** 分支 `fix/santa-front`，worktree `D:\Dragonraja-worktrees\fix-santa-front`，`git log -1`（父 `a9ade05`；19 files changed：源码 1 + raw 3 + docs/santa-front-fix 15）。

---

## 1. 结论

- **根因是素材设计不同，不是缩放/锚点算错：** `gm_santa_v2_{battle,attack1,attack2}.rgba` 的 direction 0（col0,row0）三帧来自另一套/另一轮生成的正面设计——脸更窄、帽/须更小、肩身更瘦、腿更长，在 65px 显示高度下与 `idle/walk/walkB` 的「大头、宽身、大胡子」圣诞老人明显不是同一造型。原代码的 `drawH`（battle 67 / attack1 86 / attack2 66）和 `FootCenterFrac` 锚点只是按各表身体高度/脚底重心做补偿，无法（也不应）把两套设计变成一致。
- **修复（最小风险）：** 只重绘 **direction 0** 的 `battle`/`attack1`/`attack2` 三帧：以 **idle 正面身体**为基底（帽/须/脸/躯干/腰带/腿/靴/比例/配色完全相同），把旧战斗帧里的「拐杖糖 + 握杖手 + 袖口 + 袖子」部件抠出装回，并擦掉被替换一侧的 idle 手臂；其它 7 个方向、`idle/walk/walkB`、`gm_santa_v1.rgba`、共享数据全部不动。
- **代码：** `GmDevVisual.cpp` 仅对 `d == 0 && pose >= 3` 改两块：`drawH = round(65 * bboxH / 300)`、`anchorFrac = 0.5`（与 idle 一致），保证正面战斗身体恒为 65px、与和平同 anchor；其它 7 方向保持原 `drawH`/`FootCenterFrac`。F9 自绘/原生、`[GM]`+`[龙族官方]` 并存、ON/OFF、免伤、aggro、DB/IME 等逻辑一行未动。
- **验证：** 构建通过（101 sources / 102 objs / rc=0 / link=0）；dirs 1..7 与基线**逐字节相同**；`idle/walk/walkB` 未变；共享 `D:\DragonRajaClient\data\gm_santa_*` 未变；按 `GmDevVisual_DrawSanta` **同一套运行期规则**做离屏 before/after 渲染：正面 four-pose 人物比例/帽须/配色/身形一致，动作（持杖/举杖/劈落）与落地影可读（见 §5）。**隔离实机截图本轮未做**（原因见 §6），由 task-93 独立 QA 复核。

## 2. 根因分析（before 证据）

`GmDevVisual.cpp` 资产约定：768×768 raw RGBA，4 列 × 2 行，每格 192×384，方向 `d` 对应 `col = d%4, row = d/4`；`ComputeBounds` 按 alpha>8 自动算每格 bbox；idle/walk/walkB 走 `drawH=65` + `anchorFrac=0.5`；battle/attack 走 `drawH=67/86/66` + `FootCenterFrac`。

direction 0 的实测（192×384 源格，before）：

| 帧 | bbox (alpha>8) | 源身体高 | 旧 drawH | 显示身体高 |
|---|---|---|---|---|
| idle | (7,46,185,346) | 300 | 65 | 65px |
| battle | (0,90,168,337) | ~242 | 67 | ~65px |
| attack1 | (0,42,185,345) | ~229（含举杖 bbox 303） | 86 | ~65px |
| attack2 | (38,117,173,325) | ~208 | 66 | ~65px |

=> 显示高度其实已被旧 drawH 校准到 ~65px，**不是“被缩小”**；真正差异是设计本身（头/帽/须/脸宽、身体宽度、腿长比例、面部画风）。before 截图见：
- `D:\BuildTools\santa-front-fix-assets\evidence\before_dir0_all6.png`（idle/walk/walkB 是宽身大胡子；battle/attack1/attack2 是瘦身小头）
- `D:\BuildTools\santa-front-fix-assets\evidence\before_after_dir0_all6.png`（上 before / 下 after）
- `D:\BuildTools\santa-front-fix-assets\evidence\zoom_4x.png`（before 上 / after 下，游戏 1:1 尺度离屏合成 4× 放大）

## 3. 修复方案与资产

### 3.1 资产生成（可复现）

脚本：`D:\BuildTools\santa-front-fix-assets\gen_santa_front_fix.py`（worktree 副本 `docs/santa-front-fix/gen_santa_front_fix.py`）
输入：`D:\DragonRajaGM\gm-client\data\gm_santa_v2_{idle,battle,attack1}.rgba`（**只读**；备份在 `D:\BuildTools\santa-front-fix-assets\baseline\`）
输出：`D:\BuildTools\santa-front-fix-assets\out\gm_santa_v2_{battle,attack1,attack2}.rgba`，并复制到 worktree `服务端\Client\Debug\`（**未写共享数据**）。

操作（坐标均在 192×384 正面格内，脚本带注释）：
- **idle 基底**：`LARM` 擦除左臂/袖口/手套（x≤52, y175–274），`RARM` 擦除右臂（x≥156, y175–273）；躯干、腰带、下摆保留。
- **battle**：从旧 `battle` 抠 `BT`（弯钩杖头 + 握杖手 + 白袖口 + 红袖 + 下段杖身），平移 `(-8, 0)` 叠到 idle 左臂位 → 站立持杖，与原 idle 同一身体。
- **attack1（windup）**：从旧 `attack1` 抠 `A1`（举起的拐杖糖 + 握杖手 + 袖口 + 袖），平移 `(-23, -18)` → 杖举到帽侧上方，身体仍是 idle。
- **attack2（strike）**：把 `BT` 水平镜像后平移 `(8, 30)` 叠到 idle 右臂位（右臂已擦除）→ 拐杖从右上（钩）斜劈向左下，形成「持杖 → 举杖 → 劈落」的可读序列。
- 只替换 `col0,row0` 一格；其余 7 格直接沿用基线字节。`idle/walk/walkB` 未参与生成。

**说明/取舍：** 旧 `attack2`（蹲步、双手持杖、另一手后甩）的姿态无法在 idle 身体上复刻而不重画；本轮用同一装配件镜像下劈替代蹲姿，保证「人物外观一致」优先、动作仍可读。旧拐杖臂/手套是统一红白 + 棕手套配色，与 idle 手臂风格一致；袖口/袖子在 65px 下与 idle 红色肩部衔接自然。raw 3× 放大时可在肩部/腰侧看到轻微拼接边与旧袖口白边（见 `out_files_dir0_3x.png`），游戏 1:1 尺度不可见。

**新 raw 哈希（SHA-256）：**

| 文件 | SHA-256 | 大小 |
|---|---|---|
| gm_santa_v2_battle.rgba | `A3E943560A3C4F7748227D4EFDEBF0471451342A566E611CAE60FFFABDBF8D3D` | 2,359,296 |
| gm_santa_v2_attack1.rgba | `4A7EFC7B8D37E67531D62B95A574A61F88A2AD0C1BC71B4227FD827CD88E82AD` | 2,359,296 |
| gm_santa_v2_attack2.rgba | `2E613ABA8CC3082B5C52FA3C4505527050ACDBA1A3B37E3CEE12F61686D6730B` | 2,359,296 |

### 3.2 代码改动（`服务端/Client/Debug/GmDevVisual.cpp`）

1. `GmDevVisual_DrawSanta` 的 `drawH` 段：`if( g_UseV2 ) { if( d == 0 && pose >= 3 ) drawH = (int)(65.0 * bh / 300.0 + 0.5); else { 原 switch(pose)… } }`
   - 正面战斗帧身体均为 idle 的 300 源像素高 → 新值：battle 65、attack1 70（bbox 322，身体 65.2px）、attack2 65；idle/walk/walkB 仍 65。
2. 锚点：`if( g_UseV2 && pose >= 3 && sheet && d != 0 ) anchorFrac = FootCenterFrac(...)`；正面固定 `0.5`（= idle 的 bbox 居中），拐杖不会把身体推歪，且与 idle 完全同 x。
3. 文件头注释补充正面修复说明。没有其它逻辑改动。

## 4. 改动文件

- `服务端/Client/Debug/GmDevVisual.cpp`（正面 combat 的 drawH + anchor + 注释）
- `服务端/Client/Debug/gm_santa_v2_battle.rgba`、`gm_santa_v2_attack1.rgba`、`gm_santa_v2_attack2.rgba`（仅 dir0 重绘）
- `docs/santa-front-fix/`（生成脚本、离屏渲染/证据脚本、before/after 图、diff_report；报告副本）
- 未改：`char.cpp`、`gameproc.cpp`、服务端、协议、DB/INI、IME、`gm_santa_v1.rgba`、`idle/walk/walkB`、共享 `gm-client`/`D:\DragonRajaClient\data`、main。

## 5. 验证

**构建（隔离输出 `D:\BuildTools\santa-front-fix-build`）：**
```
powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\build-gm.ps1 `
  -ClientDir D:\Dragonraja-worktrees\fix-santa-front\服务端\Client\Debug `
  -OutRoot D:\BuildTools\santa-front-fix-build -DevMode -Jobs 8
PCH_EXIT=0; SOURCES=101; MP_BATCH=96 IMPORT_BATCH=5; CL_EXIT=0 (10.6s); OBJECTS=102;
RC_EXIT=0; LINK_EXIT=0 (0.6s)
EXE=D:\BuildTools\santa-front-fix-build\out\dragonraja-gm.exe
SHA256=0A9C134F3C931B8FF96B7B66783CC78477F302EB3944CF12060DD8DE706E31CD  BYTES=4531712
```
（`build-info-gm.json` 记录 gitHead=a9ade05 + dirty 工作树；exe 由本工作树源码 + `GM_DEV_BUILD` 构建，raw 为运行期外置资产，exe 内不含 raw。）

**素材/方向回归（`evidence/diff_report.txt`，脚本 `make_evidence.py`）：**
- `battle/attack1/attack2`：`dirs1..7 == baseline` → **True**；`changed_dirs=[0]`；`shared_unchanged=True`（未写共享）。
- `idle/walk/walkB` 共享与 worktree 哈希不变（`BD870192…` / `938A854A…` / `395B130E…`）。
- 8 方向 spot check 图：`evidence/all8_before_after.png`（battle/attack1/attack2 各 8 向，before/after；只有 col0 变化）。

**正面 before/after（离屏模拟，`render_sim.py`）：** 按 `GmDevVisual.cpp` 同规则：192×384 格、bbox alpha>8、双线性 RGBA→RGB565、`DrawGroundShadow`、固定 `baseCenterX=slot+60 / baseFootY=118`、各帧 bbox、旧/新 drawH 与 anchor。结果：
- before：idle 头/帽宽 ~19px、身体宽 ~32px；battle/attack 同为 ~65px 高但头 ~15px、身 ~25px、脸型/胡须不同 → 一眼两种 Santa。
- after：idle/battle/attack1/attack2 均为同一正面头部（帽/须/脸/腰带/配色/身形一致），身体高 65.0 / 65.0 / 65.2 / 65.0 px；battle 持杖（左手）、attack1 举杖过肩、attack2 拐杖下劈；阴影与脚底位置与 idle 一致（anchor=0.5 固定）。
- 图：`evidence/before_after_front_game_scale_3x.png`、`evidence/zoom_4x.png`、`evidence/before_after_dir0_all6.png`、`evidence/out_files_dir0_3x.png`。

**未做/未验证：**
- **隔离实机截图未执行。** 原因：共享 GM 客户端 `gm-client\data` 是指向 `D:\DragonRajaClient\data` 的 junction（共享 raw 就在这里，任务禁止覆盖）；历史隔离目录 `D:\BuildTools\gm-visual2-battle-client` 已不存在，现有 `qa-m22\gm-*` 目录 junction 全部悬空，新建隔离客户端需复制/重建 472 项 data 并在共享桌面/服务上登录，超出本轮时间盒且可能打断并行 QA 流程；本机共享 MapServer/RajaDB/MockProxy 未启动/连接/重启，未写 DB/INI。**交由 task-93 独立 QA 在隔离客户端做正面多帧 + 8 方向 + F9/ON/OFF/aggro 实机复核。**
- 离屏模拟与真实客户端仍有差异（如 DDraw 真实像素格式/捕获、阴影 pass 顺序、native 参考帧 `StableBaseRef` 的 baseFootY/baseCenterX 由地图/角色位置决定；本模拟中四帧共用同一 base 点以对比）；实际屏幕位置验证需实机。

## 6. 残余风险 / 已知边界

1. **姿态语义变化：** 正面 battle 不再有「举拳戒备」、attack2 不再「蹲步后甩手」，改为站立持杖/举杖/镜像下劈；动作与拐杖糖仍清晰可读，但若产品要求保留原蹲姿/防守手势，需要美术重绘（本轮未生成新图）。
2. **拼接痕迹：** 正面战斗帧的持杖臂/手套沿用旧帧部件（配色一致），raw 3× 可见肩部轻微拼接边/旧袖口白边；65px 游戏尺度不可见。
3. **其它 7 方向未统一：** 其它方向的 battle/attack 仍是旧的「另一套设计」，用户本轮只反馈正面；本次仅修 dir0，未引入其它方向回归（字节不变验证）。若后续要求全 8 方向统一，需要同法逐向重绘（臂装配件可按方向复用）。
4. **代码对「缺表」的兜底：** 若某目标机器缺少 `battle/attack1/attack2` 任一 raw，`d==0` 仍按 `pose>=3` 校准 `drawH`，但此时会回退到 idle/其它旧帧（与既有可选表兜底逻辑一致）；本轮部署三张 raw 必须齐全。
5. 未改 `[GM]`/原生标签/F9/ON-OFF/免伤/aggro/IME/DB 代码与资源；未部署共享、未合 main。

## 7. 部署清单（本轮不执行；待 lead 批准/后续部署）

| 文件 | 源 | 目标 | SHA-256 |
|---|---|---|---|
| dragonraja-gm.exe | `D:\BuildTools\santa-front-fix-build\out\dragonraja-gm.exe` | `<gm-client>\dragonraja-gm.exe`（先备份旧 exe） | `0A9C134F3C931B8FF96B7B66783CC78477F302EB3944CF12060DD8DE706E31CD` |
| gm_santa_v2_battle.rgba | `D:\BuildTools\santa-front-fix-assets\out\` | `<gm-client>\data\`（注意：现 `gm-client\data` 为 junction → `D:\DragonRajaClient\data`，即共享目录；部署前备份旧文件） | `A3E94356…8D3D` |
| gm_santa_v2_attack1.rgba | 同上 | 同上 | `4A7EFC7B…82AD` |
| gm_santa_v2_attack2.rgba | 同上 | 同上 | `2E613ABA…730B` |

- 其余 raw（idle/walk/walkB/v1）**不需部署**（未变）。
- 回滚：`D:\BuildTools\santa-front-fix-assets\baseline\` 有旧 battle/attack1/attack2/idle 原件；worktree `a9ade05` 有旧提交版本。
- 生成脚本需 `Pillow`（本机 `C:\Users\DELL\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe`）。

## 8. 提交与交付

- 分支：`fix/santa-front`（worktree `D:\Dragonraja-worktrees\fix-santa-front`）；commit 见 `git log -1`（父 `a9ade05`），19 files changed（源码 1 + raw 3 + docs/santa-front-fix 15）。
- exe：`D:\BuildTools\santa-front-fix-build\out\dragonraja-gm.exe`（SHA-256 `0A9C134F…31CD`）。
- 资产/脚本/证据：`D:\BuildTools\santa-front-fix-assets\`（`out/`、`baseline/`、`evidence/`、`gen_santa_front_fix.py`、`render_sim.py`、`make_evidence.py`、`DEPLOY.md`）。
- worktree 副本：`docs/santa-front-fix/`（脚本/证据/本报告）；新 raw 在 `服务端/Client/Debug/`。
- 未部署共享、未覆盖用户 gm-client、未改 main、未动真实 DB/INI。
