# task-42 / DR-RENDER-ACTOR：进世界后地图/HUD 已画但主角/NPC 全不显示 — 根因与修复

- 分支：`fix/world-actor-render`，基线 `main 29e9494`
- 修复 commit：`c7ce0ff84a8bf42f713d9544057fa3c7dcde254d`（3 文件，+81/-29）
- 隔离构建：`D:\BuildTools\world-render-build\out\dragonraja.exe`
  - SHA256 `C4789514D967061E1413EC0C81D3124153DAAEECAB7572081B83C1EEABEACBAC`，4,352,000 B
  - baseline 对照：`D:\BuildTools\qa-display\baseline-build\out\dragonraja.exe`，SHA256 `5FA345FD…`，4,354,048 B
- 隔离实跑目录：`D:\BuildTools\world-render-client`（`dragonraja.exe`=修复版，`dragonraja-baseline.exe`=原基线）

## 1. 现象（QA task-39 证据）

- `normal-r3`（baseline 5FA345FD）：window 29.0s → 登录 → dwell 8s → 选角 → 选城 → recent-offline。
  world 3.1s 起地图、顶栏、HUD、右下红剑全部正常绘制，但主角与全部 NPC 不显示；
  `green=0 / diff≈160812` 持续 60 帧/90.18s 至 `WORLD_TIMEOUT`，`fgIsGame=True` 每帧（未切窗）。
  `normal-r3\world-step-2.png` … `world-step-60.png`；`normal-r3.log`、`result.txt`。
- `normal-r2`（同 baseline）：world 3.3–7.6s 同类（地图/HUD 有、actor 无），随后恢复（切换段被污染，仅取恢复前的 wide_trace）。
- `normal-r4`（同 baseline）：world ≤2s 完整、切窗恢复，健康对照。
- 用户侧反馈：“需要切换窗口才刷新显示”，与 “最小化/切窗/重载 DDraw 后恢复” 一致。
- 任务范围外线索：normal 冷启动 window 21.6–32.4s、Ghost “未响应” ~16s（另 task-40，见 §6）。

## 2. 根因链（证据 + 代码）

1. **卡住时 `Mapx/Mapy=0,0`，但 `g_Map` 正常**。`normal-r2\wide_trace.log`（baseline 已有 B8 埋点）：
   - `32650130 GAME_FRAME active=1 loading=0 hero=1 next=1 orders=0 surfaces=1`
   - `32650147 ACTORS chars=16 visible=0 hero_sp=1 hero_spr=0 mapxy=0,0 gs=1280x720`
   - 同样的 `orders=0 / visible=0 / mapxy=0,0` 每 ~250–500ms 重复 ~6.4s；
   - `32655949 GAME_FRAME active=0 ... surfaces=0` → `32656497 active=1 orders=15 visible=15 mapxy=4416,3936`（一帧内恢复）。
   - `normal-r4\wide_trace.log` 健康对照：`33532473 ACTORS chars=16 visible=16 ... mapxy=4416,4000`。
   - `normal-r3` 顶栏坐标来自 `kh_menuset.cpp:4902-4908` 的 `FT_XY_DISPLAY`：
     `mapx = g_Map.x + g_pointMouseX/TILE_SIZE`（鼠标格坐标，不是 Hero 坐标）。
     r3 world-step-2 起显示 `156,141`→之后 `164,143`，说明 **`g_Map.x/y` 已按 START_GAME/StartSetView 正确设置并变化**，地图/物件/顶栏也按 `g_Map` 绘制；只有缓存变量 `Mapx/Mapy` 停在 0。
2. **actor（含主角）是否进入绘制取决于 `Mapx/Mapy`**。`IsScreenArea`（`map.cpp:1433`）/`IsScreenAreaCSP`（`map.cpp:1472`）用 `Mapx,Mapy,GAME_SCREEN_*` 做屏幕裁剪；`CalcOrder`（`gameproc.cpp:560`）对每个角色 `if (IsScreenArea(ch))` 才加入 `g_OrderInfo`。`Mapx=Mapy=0` 时 Hero/NPC 坐标 ~4400 全部在屏幕外 → 全部剔除 → `g_OrderInfo.count=0` → `NewOrderC=0` → `DisplaySprite()` 无 actor 可画（HUD/地图不走该列表，所以照常绘制）。
3. **`Mapx/Mapy` 的唯一每帧刷新点是 `MouseProc()`**：
   `gameproc.cpp:996-997 Mapx = g_Map.x*TILE_SIZE - g_Map.oX; ...`（release 下另一个写点 `map.cpp:2264 OutputSmallMap` 仅 `_DEBUG` 的 Tool F9，不参与正常流程）。
   `MouseProc()` 仅在 `UpdateInputState() == DI_OK` 时调用（`gameproc.cpp:529-535`；菜单同理 `:402-405`）。
4. **`UpdateInputState()` 在设备未 acquire 时会永久失败**（`directinput.cpp:109-137` 旧实现）：
   - 它只在 `GetDeviceState` 返回 `DIERR_INPUTLOST` 时循环 `Acquire()`；
   - 若返回 `DIERR_NOTACQUIRED`（设备被 Unacquire 而尚未重新 Acquire）则直接 `return hResult`，**不重试 Acquire**；
   - `SetAcquire(bFlag)`（`directinput.cpp:89-106`）在 `WM_ACTIVATE`（`dragon.cpp:1312-1367`）里调用 `Acquire()` 但**忽略返回值**：窗口激活瞬间若 Acquire 失败（前台切换竞态），`g_bIsActive` 已为 TRUE 而设备保持 unacquired，且不会再收到激活消息 → `UpdateInputState` 每帧失败 → `MouseProc` 每帧被跳过 → `Mapx/Mapy` 停在进图前的 0 → actor 全灭，直到下次 `WM_ACTIVATE`（切窗/最小化还原）重新 `SetAcquire(TRUE)` 才恢复。
   - 轨迹吻合：r2 卡住时 `active=1`（不是 “inactive 不画”）；且恰在 `active=0→1` 后一帧 `mapxy` 从 0,0 跳到 4416,3936 并恢复。
5. **不是 B8 camera snap 三提交的问题**：`2cb2f34/22f52ab/98dda3f` 的 `StartSetView(Hero)` / `g_WideSnapViewPending` 只改 `g_Map.tox/toy/x/y`（`map.cpp:1621-1627`），不写 `Mapx/Mapy`；r2 卡住时 `g_Map` 已正确（见 1）。retry 也在 `MouseProc` 内，同样被 DInput 门控跳过。B8 的 `StartSetView` 只是让 `g_Map` 在进图时更快到位，未引入本缺陷。
6. **不是 sprite/资源/AOI/角色列表问题**：`ACTORS chars=16 hero_sp=1`（Hero 与 16 个角色都在列表里，sprite 指针非空）；`orders=0` 是裁剪结果而非加载失败；切窗后同一批角色立刻出现（`visible=15/16`），与资源加载无关。

### 为什么 r4 健康、r2/r3 卡住（差异条件）

- 世界加载由 `LoadingGameData()`（`dragon.cpp:1581`，由 `kh_menuset.cpp:3313` 加载菜单每帧调用）分步执行；`LGDS_STEP9`（`dragon.cpp:1726-1731`）才 `StartSetView(Hero)` 设置 `g_Map`，随后 10/11/12 步还要再过 3 个菜单帧才 `SMenu[MN_MAININTERFACE].bActive=TRUE` → `START_GAME_`（`dragon.cpp:645-661`）。
- 这几个菜单帧的 `StartMenuProc → MouseProc` 会用新的 `g_Map` 刷新 `Mapx/Mapy`。若其间 `UpdateInputState` 正常（r4/r1-r4 修复版），进世界时 `Mapx/Mapy` 已是 4416,4000；若 `UpdateInputState` 在加载末段或进图时失败（r2/r3），这几次 `MouseProc` 被跳过 → 进世界时 `Mapx/Mapy` 仍是加载前/菜单初期的 0；之后 `GameProc` 的 `MouseProc` 同样被跳过 → 永久 0 → 卡住。
- 因此触发条件是「**`Mapx/Mapy` 在进图时仍为陈旧值（0）**」+「**DirectInput 读状态失败使 MouseProc 停摆**」两者叠加；单独 DInput 失败不必然 0 actor（见 §5 强制对照）。

## 3. 修复（最小，3 文件）

### `服务端/Client/Debug/directinput.cpp`
- `UpdateInputState()`：`GetDeviceState` 失败（**任何**错误，含 `DIERR_NOTACQUIRED`）时重试 **一次** `Acquire()` + `GetDeviceState()`；`Acquire()` 失败（真实非前台时返回 `DIERR_OTHERAPPHASPRIO`/`0x80070005`）立即返回错误，**无 while 忙等/死循环**；`g_lpKeyboard==NULL` 行为不变。
- `SetAcquire()`：记录 `Acquire()` 的 `hr` 到 `INPUT_ACQ` 埋点（`active/fg/focus/hr`），返回值仍为 `DI_OK`（调用方忽略）。
- `#include "WideStartUi.h"`。

### `服务端/Client/Debug/gameproc.cpp`
- `GameProc` 把 `UpdateInputState()` 结果存 `trInpHr`；`trInpHr == DI_OK` 路径与原先完全一致（KeyboardProc+MouseProc）。
- 新增 `else` 回退分支：即使本帧 `UpdateInputState != DI_OK`，也执行
  `g_WideSnapViewPending` 重试（`StartSetView`）→ `SetView(Hero, Hero->sight)` → 重算 `Mapx/Mapy`。
  镜头跟随与 `Mapx/Mapy` 不再依赖 DirectInput；正常帧不重复调用 `SetView`（不会双倍移动相机）。
- 诊断：`GAME_FRAME` 增 `inp=0x%08lX mouse=%d map=%d,%d tox=%d,%d fg=%d focus=%d`（`inp` 为**上一帧** UpdateInputState 结果，因日志在函数开头）；`MouseProc` 入口累计 `trMouseProcCalls`；回退首次进入/错误码变化时 `VIEW_FALLBACK`。
- 未改 `MouseProc` 本身（鼠标命中/相机/点击逻辑保持原样）。

### `服务端/Client/Debug/dragon.cpp`
- `WM_ACTIVATE/WM_ACTIVATEAPP` 入口增 `WM_ACTIVATE` 埋点：`msg/wParam/active/fg/focus`（只读诊断，不改激活/DDraw 生命周期逻辑）。

**行为影响**：正常（输入可用）路径与原代码逐条一致；仅当 `GetDeviceState` 失败时多一次 `Acquire` 重试，并在该帧用回退刷新镜头/`Mapx/Mapy`。窗口失活（`WM_ACTIVATE` inactive → `Unacquire`）时每帧重试 `Acquire` 会失败返回（`DIERR_OTHERAPPHASPRIO`），不会获取键盘、无副作用；回退在失活帧同步 `Mapx/Mapy` 也保持正确值（`VIEW_FALLBACK hr=0x80070005 active=0 … mapxy=4416,4000`）。

## 4. 复测结果（QA，修复版 C4789514，隔离目录 `D:\BuildTools\world-render-client`）

QA 脚本：`display-qa.ps1` cold → 登录 → dwell 8s → 选角 → 选城 → recent-offline → 世界观察 → minimize/restore → Alt+Tab → 点击红剑新/旧位 → 正常关窗。
证据：`D:\BuildTools\world-render-runs\wr-fix-r{1..4}\`（result.txt、wide_trace.log、world-step-*.png、04-world.png、10..15 cut 图）。

| run | t_window | 世界完整 | min/restore 0.4s | Alt+Tab 回 0.4s | 红剑新位 / 旧区 | 新图标点击 diff |
|---|---|---|---|---|---|---|
| wr-fix-r1 | 26.2s | 3.18s 采样仍过渡，<4s 完整（green90） | green=90 | green=90 | 2057 / 9 | 1860 |
| wr-fix-r2 | 24.1s | ≤1.6s 采样已完整 | green=90 | green=90 | 2057 / 9 | 2451 |
| wr-fix-r3 | 23.2s | ≤1.8s 采样已完整 | green=90 | green=90 | 2057 / 9 | 3630 |
| wr-fix-r4 | 23.3s | ≤1.9s 采样已完整 | green=90 | green=90 | 2057 / 9 | 1194 |

- 4/4：无 `WORLD_TIMEOUT`/stuck；`green=90`（centroid 656.5,295.0）；红剑 bbox `1239..1279,570..611`、旧区红 0（与 baseline 正常时一致）；min/restore 与 Alt+Tab 后 0.4s 即 green90；`CloseMainWindow=True`，无残留进程。
- 4/4 `wide_trace` 世界段：`GAME_FRAME active=1 … orders=16 inp=0x00000000 mouse=431→674 持续增长 map=138,125 tox=138,125 fg=1`；`ACTORS chars=16 visible=16 mapxy=4416,4000` 全程稳定（对照 r2 卡住：`orders=0 visible=0 mapxy=0,0`）。
  - r1 首帧：`34202455 … orders=0 … inp=0x00000000 mouse=454 map=138,125 tox=138,125 fg=1 focus=1` → 下一采样 `orders=16 visible=16 mapxy=4416,4000`。
  - `mouse` 单调增长说明 `MouseProc` 每帧运行（旧 bug 时 `mouse` 冻结）；`inp=0` 说明 `UpdateInputState` 正常。
  - `focus=0` 的多数帧仍 `inp=0` → DirectInput 不依赖 `GetFocus()==主窗口`，排除“隐藏 Edit 抢焦点”猜想。
  - r2 有 2 行 `inp=0x80070005`，经查是 `GAME_FRAME` 记录“上一帧”结果：上一帧处于失活（`VIEW_FALLBACK ... active=0`），激活后下一帧即恢复 `inp=0`、mouse 继续增长，属正常失活路径，非卡住。
- 失活期间 `VIEW_FALLBACK hr=0x80070005 active=0 hero=1 map=138,125 tox=138,125 mapxy=4416,4000 fg=0 focus=0`：回退分支在 inactive 时仍把 `Mapx/Mapy` 保持正确（旧代码此时直接跳过，仍需等下次激活才刷新）。
- 输入/鼠标：新图标点击 `diff_world_after_new` 1194–3630、Esc 回退、旧位点击差异小（391–1709）、二次新位点击有反馈；说明 `MouseProc`/点击链路在修复版正常。

## 5. 确定性/强制对照（诚实记录局限）

为验证“DInput 失败 → MouseProc 停摆 → actor 全灭”是否单独成立，在隔离目录额外做了两组临时构建（不进入提交，仅本机诊断）：
`wr-qa.ps1` 为 `display-qa.ps1` 加 `-WorldMs` 的副本。

1. **`wr-simold-fail`**：old-sim = `29e9494` + 仅诊断埋点（无修复）+ `DR_SIM_INPUT_FAIL=1` 开关（START_GAME_ 起强制 `UpdateInputState` 返回 `DIERR_NOTACQUIRED`）。
   结果：`inp=0x8007000C` 持续 59 帧、`mouse=251` 冻住（MouseProc 确实被跳过），**但 world 仍 healthy**：`orders=16 visible=16 mapxy=4480,4096 green=90`。
   原因：该次运行中 `Mapx/Mapy` 在 LoadingGameData 的菜单帧已被刷新为 4480（`g_Map` 已设），所以 DInput 失败本身不必然导致 0 actor；必须叠加“进图时 `Mapx/Mapy` 仍为陈旧 0”。→ 该对照**未能单独复现 stuck**，只验证了机制的一半（DInput 失败会冻结 mouse 计数），已如实记录。
2. **`wr-sim2old-fail`**（把失败开关移到 `LGDS_STEP9` StartSetView 之后，试图复现 r2 的 Mapx=0 + DInput 失败精确状态）：
   该次运行在登录前就停在发行商 logo/白屏（`00-login.png`，corner=255,255,255），120s `LOGIN_NOT_READY`，未进入世界、无 wide_trace；为不占用 QA/gm-client 桌面已强制结束（PID 49960）。**不是有效的 actor 对照结果**，归为冷启动类现象（task-40）。
3. 旧 `normal-r2` 的原始 wide_trace 仍是根因链的核心实证（`active=1 + orders=0 + mapxy=0,0`，`active=0→1` 后同一 exe 立刻 `mapxy=4416,3936/visible=15`）。本次修复同时消除两个环节：Acquire 重试（恢复输入/鼠标）与 `Mapx/Mapy` 与输入解耦（即使输入仍不可用，actor 也不会被全剔除）。

## 6. 未覆盖 / 残余风险

- **未再自然复现原 stuck**：修复版 4/4 全过；假设旧缺陷概率 ~2/3 且独立，4 连健康概率约 1/81。未做 90s 长稳观察；建议合并后在更长时间/更多轮次（含 GM 客户端）观察。
- **触发 DirectInput 未 acquire 的确切时序未完全钉死**：现有证据指向激活/焦点竞态下 `WM_ACTIVATE` 时 `Acquire()` 失败被忽略（`SetAcquire` 无返回值检查）且旧 `UpdateInputState` 不重试 `DIERR_NOTACQUIRED`；但 r2/r3 当时的 `INPUT_ACQ hr` 未被记录（埋点为本次新增）。修复对“Acquire 一时失败”、“g_bIsActive=TRUE 但设备 unacquired”与“Mapx/Mapy 陈旧”均有覆盖。
- **输入完整可用性**：4 轮验证了鼠标点击/红剑/Esc/新图标与 `mouse` 计数；未逐键验证键盘移动/技能（`KeyboardProc` 依赖 `g_aCurrentKeys`；修复恢复 `GetDeviceState` 后应与原版一致）。若将来出现“Acquire 在前台一直失败”的极端状态，actor 仍可见（回退），但键盘/鼠标操作可能失效——本轮未观测到。
- **GM 客户端 M2.1 候选 `F401D31C`** 不含本修复（task-41 QA 2/2 stuck）；需 gm-client 合入 `c7ce0ff` 后重出候选复验（含默认 ON / NoGmMode / R1）。
- **1920×1080 / F11 全屏** 未复测；`Mapx/Mapy`/`SetView` 逻辑与分辨率无关，但未实跑。
- **与 task-36（client-hud-ui）** 有 `服务端/Client/Debug` 写范围重叠：本修复只改 3 文件（directinput.cpp/gameproc.cpp/dragon.cpp），HUD 分支若也改 `gameproc.cpp` 需合并/重放冲突；`dragon.cpp` 的 B3F/菜单 WM_SETFOCUS 门控代码未动。
- **冷启动慢**（window 23–26s、Ghost 未响应 ~16s、本轮 sim2 还遇到登录前 logo 白屏 120s）不属本任务，未改；线索已提供给 task-40：`LoadingGameData` 分步加载（MapBuild/LoadMapSource2/LoadCharSprite 同步 I/O）、StartMenuProc 阻塞时无消息泵。
- 基线/构建：修复版 4,352,000 B（baseline 4,354,048 B，差异来自新增诊断字符串/回退分支）；x86 Release 全量 97 sources/98 objects、RC、link exit0（`D:\BuildTools\world-render-build\logs\`）。

## 7. 证据索引

- QA 原始：`D:\BuildTools\qa-display\normal-r3.log`、`normal-r3\result.txt`、`normal-r3\world-step-*.png`；`normal-r2\wide_trace.log`、`normal-r2\04-world.png`；`normal-r4\wide_trace.log`；`REPORT-task39.md`。
- 修复版 QA 4 轮：`D:\BuildTools\world-render-runs\wr-fix-r{1..4}\`（含 `result.txt`、`wide_trace.log`、`04-world.png`、`world-step-*.png`、min/alt-tab 截图）。
- 强制对照：`D:\BuildTools\world-render-runs\wr-simold-fail\`、`wr-sim2old-fail\`；旧/新 sim 构建 `D:\BuildTools\world-render-sim\build-old|build-fix|build2-old|build2-fix\out\`。
- 修复构建：`D:\BuildTools\world-render-build\`（`out\build-info-baseline.json`、`logs\cl-baseline.log` 等）。
- 代码行号（29e9494 基线）：`gameproc.cpp:529/560/593/949/996`；`directinput.cpp:89-137`；`map.cpp:1433/1472/1488/1621`；`dragon.cpp:645-661/1312-1367/1581/1726`；`kh_menuset.cpp:4902-4908`。
