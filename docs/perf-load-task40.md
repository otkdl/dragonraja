# task-40 / DR-PERF-LOAD：客户端冷启动卡顿/加载慢定位与优化

- 工作树：`D:\Dragonraja-worktrees\perf-load-fix`，分支 `fix/load-perf`，基线 `main 5c6389b`
- 代码 commit：**`cecf6570df044f29f4ea17e8c2b655c4cd27f239`**（7 文件 +185/-20）
- 最终隔离构建：`D:\BuildTools\perf-load-final\out\dragonraja-perf3.exe`
  - SHA256 **`19128FDBB9B3EDA065561CA661583736B7E63502F01DF6CFB2730390515AC755`**，4,354,560 B
  - 隔离客户端目录 `D:\BuildTools\perf-load-client`（`dragonraja.exe`/`dragonraja-perf3.exe`=最终版；`dragonraja-perf2.exe`=带逐 WAV 日志的实测版；`dragonraja-perf1.exe`=仅异步音效；`dragonraja-diag3.exe`=仅埋点基线）
- 未改：`D:\DragonRajaClient` 原件、`user gm-client`、共享 MapServer 进程/配置、main；**未手动改真实 DB**；只在隔离副本/临时 exe 上测试。
- **测试环境说明（更正）**：`D:\BuildTools\perf-load-client\dragon.ini` 直接复制自 `D:\DragonRajaClient\dragon.ini`（未改动，mtime 2026-12-23 21:05:42；与 `client-smoke-b7s`、`world-render-client` 同一份：`port=7100 / proxy_port=3000 / agent_port=7100 / host=127.0.0.1`）。因此本报告的 **journey 类 run 实际连接的是 3000/7100 的共享实例 `D:\DragonRajaServer`**（AgentServer pid8108 + RajaDB pid3320），以 test01 账号做了常规登录/选角/进世界/点击（会写 test01 的登录记录与角色状态，如位置）；**冷启动类 run 只观察到登录页、未点登录**（无账号登录/DB 写入）。更早 task-42 的 3 个 sim run（`wr-olddiag-r1`、`wr-simold-fail`、`wr-sim2old-fail`，经 `world-render-client` 同一 ini）同样连 7100。没有修改任何服务器配置、没有重启服务、没有手动 SQL；但**并非在隔离 7200/3300 env 下测试**，特此更正。后续 task-51 复测应使用隔离副本（`dragon.ini` 指向 7200/3300 的 `D:\BuildTools\quick8-test-env`）而不是 `perf-load-client`。
- 测试脚本：`D:\BuildTools\perf-load-runs\{perf-cold.ps1, perf-cold-async.ps1, perf-journey.ps1}`；证据各 run 子目录（`result.txt`、`wide_trace.log`、截图）。

## 1. 结论摘要

冷启动（进程启动 → 登录页可交互）原为 **~30s**。分段埋点（`BOOT/SND/STARTSET/LOGINMENU`）拆到毫秒后，耗时集中在 3 块，其余全部 <0.6s：

| # | 位置 | 基线耗时 | 性质 | 处置 |
|---|---|---|---|---|
| 1 | `InitSfx` → `InitFixedSounds`：启动时同步加载 **166 个 static WAV**（5.8MB） | **24.7s**：`IDirectSound_CreateSoundBuffer` 166 次共 **23.45s**（均值 **141ms/个**，max 226ms）；`WaveLoadFile` 0–1ms、`DSFillSoundBuffer` 0ms、3D QI 0ms；`InitGlobals`(DirectSoundCreate)=1.3s | 主线程同步阻塞 ~25s，无消息泵 → Windows Ghost “未响应” | **fix1 `InitSfxAsync`**：把 `InitGlobals+InitFixedSounds` 移到 worker 线程；`DR_SOUND_SYNC=1` 回滚旧同步路径 |
| 2 | `StartMenuSetting→StartMenuSet→StartMenuSet2→CallLoginMenu`：`Release()` Sleep1000 + `Initialize()` Sleep300 + `CallLoginMenu` Sleep1000 | **2.3s**（2400 行菜单赋值仅 ~0.03s，不是瓶颈） | 旧 Winsock 收尾/重建等待 + 登录菜单切换等待 | **fix2 `DrBootDelay()`**：>50ms 旧延迟默认降为 20ms；`DR_LEGACY_BOOT_DELAYS=1` 完整恢复旧值 |
| 3 | `WinMain` 开头 `::Sleep(1000)`（注释：오토패치=auto-patcher 遗留） | **1.0s** | 无自动更新器在跑的遗留等待 | **fix2** 同上 |

其他（合计 ~2.2s）：`CrackMgr.GetAverageClock()` 内 `Sleep(1000)`=1.0s（RDTSC 反加速校准，**保留不动**）；`InitApplication`=0.28–0.56s（含 WSA `Initialize()` Sleep(300)，fix2 已减）；`InitInstance`=0.11–0.13s；`InitDirectDraw`+`InitDirectInput`+splash=0.15–0.19s；`LoadEffect`=0.03–0.06s、`LoadItemTableData`=0.01–0.02s、`LoadMenuData(0)/(4)`=0.01s；`InitStartMenu`=0.31–0.32s；`LoadSoundList`/`InitNation`/其余表 ≈0.05s。

**修复后：登录页首帧 30311ms → 1943ms（dt，WinMain 起）/ 2183ms（进程启动起），约 14–15×；完整旅程 t_window 26805ms → 2524ms；世界加载 1.96s 与回滚对照 1.93s 相同；异步音效 25.2s 后台完成（`async-preload-done-ok`）后 `SND_PLAY` 正常。**

> 卡顿主因不是资源表/菜单/战斗逻辑，而是 **legacy 同步音效预载 + 3 个 1s 级固定 Sleep**。

## 2. 测量方法

- `dragon.cpp`：`BootTrace()` → `wide_trace.log` 的 `BOOT` 行，带 `dt=`（相对 WinMain 入口 ms）：WinMain→Sleep→Crack→InitApplication→InitInstance→DDraw/DInput→splash→各 Load*→LoadMenuData→StartMenuSetting→首帧 `StartMenuProc`（`first-StartMenuProc-done` = 登录页已画出）等 ~35 个点。
- `directsound.cpp`：`SND`（InitSfx/InitGlobals/InitFixedSounds 起止、loaded 数）；实测版另有 `SND_WI`（每 WAV load/create/fill）、`SND_WAVE`、`SND_PLAY`（`PlayWave` 进入路径，前 32 次）；最终版已清理逐 WAV 噪声，仅保留 `SND` 摘要 + `SND_PLAY`。
- `MenuStart.cpp`：`STARTSET`；`kh_menuset.cpp`：`LOGINMENU`（CallLoginMenu 的 Release/Initialize/Sleep 前后）。
- 运行方式（`perf-load-runs`）：
  - `perf-cold-async.ps1`：自然启动（不 Focus/不点击），从 trace 读 `first-StartMenuProc-done`、`async-preload-done-ok` 时刻，同时记录进程 CPU、峰值 working set；随后关窗测 `exit_ms`。
  - `perf-cold.ps1`：QA `cold-activation.ps1` 同款自然启动观察（截图/自然前台/Ghost/登录页）；登录页出现后**立即关窗** → 验证“预载进行中退出”。
  - `perf-journey.ps1`：QA `display-qa.ps1` 同款完整旅程（登录→选角→选城→世界→min/Alt+Tab→红剑点击），证据截图齐全。
- 构建：`perf-load-fix\tools\gm-client\build-gm.ps1`（baseline 模式，无 GM_DEV_BUILD）。97 sources/98 objects、RC、link exit0。

## 3. 基线分段（diag3 冷启动，`dt`=WinMain 入口后 ms）

来源 `D:\BuildTools\perf-load-runs\baseline-diag3\wide_trace.log`（任务中断前那次 cold，量级与 QA 之前 window 21.6–36s、登录 14–23s 一致）。

| 阶段 | dt(ms) | 本段耗时 |
|---|---:|---:|
| winmain-entry | 0 | — |
| after-sleep-1000 | 1005 | **1005ms**（WinMain Sleep） |
| after-crack-start | 2007 | **1002ms**（CrackMgr.GetAverageClock 内 Sleep(1000)，保留） |
| after-InitApplication | 2582 | 575ms（含 WSA Initialize Sleep(300)+WSAStartup、LoadGameInfo） |
| after-InitInstance | 2694 | 112ms |
| after-InitDirectDraw / after-InitDirectInput | 2695 / 2813 | 118ms |
| after-InitEditWnd / after-splash-flip | 2848 / 2854 | 41ms（splash 已画出） |
| **SND InitSfx**（InitGlobals + InitFixedSounds） | 2854 → 27570 | **24716ms** |
| ↳ InitGlobals（DirectSoundCreate=1195ms） | 2854 → 4158 | 1304ms |
| ↳ InitFixedSounds 166 个 WAV | 4158 → 27568 | **23410ms**（158 成功 / 8 为原始缺失或坏 WAV；create 合计 23448ms、avg 141.3ms、max 226ms） |
| after-LoadConditionTable → after-InitHorseAniTable | 27570 → 27630 | ~60ms（LoadEffect 25ms、LoadItemTable 9ms 等） |
| LoadMenuData(0)/(4) | 27630 → 27640 | 10ms |
| **StartMenuSetting** | 27640 → 30293 | **2653ms**：InitStartMenu ~320ms；`StartMenuSet`=2.33s（=`CallLoginMenu`: Release Sleep1000 + Initialize Sleep300 + Sleep1000）；其余 ~0.03s |
| first-StartMenuProc-done（登录页首帧） | **30311** | — |

## 4. 修复（低风险、可回滚）

### fix1：异步音效预载（`directsound.cpp/.h`、`dragon.cpp`、`MenuStart.cpp`）

- 新增 `BOOL InitSfxAsync(HWND)`：`dragon.cpp` 原 `InitSfx` 调用点改为 `InitSfxAsync`（`SysInfo.effect` 条件不变）。
  - 默认：`CreateThread` 启动 worker → `CoInitialize(NULL)` → `InitGlobals(hWnd)`（DirectSoundCreate/primary/3D listener）→ `InitFixedSounds()`（原逐字逻辑：166 static WAV `WaveInit`+`WaveGetBuffers`）→ 全部成功且未被取消 → `g_SoundInfo.bInitialized = TRUE`，`async-preload-done-ok`；失败/取消 → `FreeGlobals()`，`bInitialized` 保持 FALSE（与旧“无音频设备/InitSfx 失败 → 无声继续”一致）。
  - **`SetThreadPriority(worker, THREAD_PRIORITY_BELOW_NORMAL)`**：实测无优先级时 worker 抢 CPU，使世界加载 1.9s→4.8s；加优先级后回到 1.96s（与 sync 对照 1.93s 相同），同时异步总时长 24.5–25.2s。**这是必要的一步**。
  - **回滚**：`DR_SOUND_SYNC=1` → 直接走原同步 `InitSfx()`（旧行为/旧耗时）；线程创建失败 → 自动回退同步 `InitSfx()`。
- 安全性（避免 login 前音效异常/竞态）：
  - `bInitialized` 在全部 buffer 建好前保持 FALSE（沿用原门控）；补守卫：`IsPlaying()` 未初始化→FALSE；`StopWave/MoveWave/SetListener` 未初始化→return；`MP3()` 先判 `g_SoundInfo.bInitialized`（否则走 `PlayListAutoSounds`，其内部已判 `bInitialized` 返回 0）；`PlayWave` 原 `if (bInitialized)` 不变。→ 预载中所有音效调用保持 no-op，不触碰未建好的 buffer；`CheckAutoWave`（仅扫非 static）不会碰到 worker 正在创建的 static buffer；`Effect.cpp` 的原始 `lpDirectSoundBuffer[slot]==NULL` 检查只读指针（非 NULL 时跳过播放）→ 安全。
  - `FreeSfx()`：worker 存在 → `g_soundPreloadStop=1` → `WaitForSingleObject(thread, 8000ms)`；worker 每加载一个 WAV 检查 stop（单次 ≤~250ms，若在 InitGlobals 1.3s 内也能等完）；join 成功后才 `FreeFixedSounds/FreeGlobals`；超时则跳过释放（避免 use-after-free，进程退出）。预载中关窗已验证正常退出。
  - worker 内 `CoInitialize/CoUninitialize` 配对；主线程在 `bInitialized=TRUE` 前不调用 DirectSound 对象；`WaveLoadFile` 为独立 mmio 句柄；`GetCurrentWorkingDirectory()` 返回只读全局 `g_szCWD`。退出路径 `FreeSfx()` 在 `CoUninitialize()` 之前。

### fix2：启动固定 Sleep 缩减（`dragon.cpp/.h`、`network.cpp`、`kh_menuset.cpp`）

- 新增 `int DrBootDelay(int legacyMs)`（`dragon.h` 声明）：默认 `legacyMs > 50 ? 20 : legacyMs`；**`DR_LEGACY_BOOT_DELAYS=1`** 时原样返回（完整旧行为，回滚）。
- 替换（纯等待，不改协议/状态机）：
  - `dragon.cpp` WinMain `::Sleep(1000)`（autopatch 遗留）→ `Sleep(DrBootDelay(1000))`
  - `network.cpp` `Initialize()` `::Sleep(300)` → `DrBootDelay(300)`
  - `network.cpp` `Release()` `Sleep(1000)` → `DrBootDelay(1000)`
  - `kh_menuset.cpp` `CallLoginMenu()` `::Sleep(1000)` → `DrBootDelay(1000)`
- 未动：`CrackMgr::GetAverageClock()` Sleep(1000)（RDTSC 校准/反加速，保留）；`DragonRaja.b` 自动更新路径的 Sleep(300)×2（仅 AutoPatch 产物存在时）；网络重试/错误路径 Sleep(30/1000)。

### 诊断（保留，供 QA/后续定位）
`BOOT`（dragon.cpp）、`SND`/`SND_PLAY`（directsound.cpp）、`STARTSET`（MenuStart.cpp）、`LOGINMENU`（kh_menuset.cpp）；逐 WAV 的 `SND_WI/SND_WAVE` 仅在实测版（perf2）有，最终版已清理。只写 `./wide_trace.log`（原机制）。

## 5. 实测（before / after）

### 5.1 冷启动（perf-cold-async；不 Focus/不点击）

| 指标 | 基线（perf2 + DR_SOUND_SYNC=1 + DR_LEGACY_BOOT_DELAYS=1） | fix2b（默认：异步音效+延迟缩减） | 变化 |
|---|---:|---:|---|
| 登录页首帧（进程启动起） | **33372 ms** | **2183 ms** | **-93.5%（15.3×）** |
| WinMain→登录页首帧 dt（trace） | 30311 ms（diag3） | **1943 ms** | -93.6% |
| 进程 CPU @ 登录页 | 7.41 s | **1.34 s** | -82% |
| 音效就绪 | 30550 ms（同步，阻塞） | **25208 ms**（后台，不阻塞）；CPU@完成 13.28s | 登录页先出 ~23s |
| 峰值 working set | 83.1 MB | 78.8 MB | — |
| 关窗→进程退出 | 1303 ms | 1383 ms | 无挂起 |

fix2b 分段（`fix2b-cold-a` trace）：`after-sleep-1000`=21ms（原1005）；`after-crack-start`=1032（保留）；`InitApplication`=279ms；`InitInstance`=118ms；`InitDirectInput`=153ms；`after-splash-flip`=1618；异步 worker 启动=1619；`LoadEffect`=1680 等；`StartMenuSetting`=1870（原 30293）；`LOGINMENU`: 21/34/29ms（原 1000/300/1000）；**`first-StartMenuProc-done`=1943**。
（diag3 基线 vs fix2b 的完整逐点见两 run 的 wide_trace。）

### 5.2 完整旅程（`perf-journey.ps1`，cold + dwell8s + 登录→选角→选城→世界→min/Alt+Tab→红剑点击→关窗）

| 指标 | 基线回滚（`DR_SOUND_SYNC=1`，sleep 默认已减） | fix2b（默认） |
|---|---:|---:|
| `t_window_ms`（Responding+窗口 → 登录可用） | 26805 ms | **2524 ms** |
| 世界首次 green=90 采样 | 1693 ms | **3073 ms** |
| 世界加载（LOAD_CHARSPRITE 首→GAME_FRAME） | 1.93 s | **1.96 s**（无优先级时曾 4.8s，加 BELOW_NORMAL 后恢复） |
| min/restore 0.4s | green=90 | **green=90** |
| Alt+Tab 回 0.4s | green=90 | **green=90** |
| 新图标点击 diff_world_after_new | 505→（改动） | **878**（有反馈） |
| 关窗 | OK | **OK，无残留进程** |

- 音效实测：fix2b journey `SND async-preload-done-ok`（dt≈26.1s）后出现 `SND_PLAY idx=521/506/1000`（32 条上限）；说明 `bInitialized` 完成后 `PlayWave` 正常进入。登录/选角阶段（预载未完成）菜单音效按设计 no-op（与旧无音频设备路径一致）。
- 预载中退出：`fix2-cold-natural`（登录页一出现≈3.1s 即关窗，此时 worker 仅进行 ~1.4s）→ `process_still_running=False`，无挂起；trace 末尾 `SND async-preload-done-fail`（stop 生效）→ 正常退出。
- 回滚对照：`DR_SOUND_SYNC=1`（只关异步）→ `t_window=26805ms`；`DR_SOUND_SYNC=1 DR_LEGACY_BOOT_DELAYS=1` → 登录 33372ms/sound 30550ms（回到基线）。

### 5.3 说明：本轮 journey 的 green 探针
`perf-journey` 的 green 探针只看屏幕中央 x 384..896。本次角色存档位置 + `Hero->sight` 使 `SetView` 把 `tox` 夹到 `LimitMapSx=140`（Hero 在屏幕 x≈893，后一局 x≈784）：x≈893 时探针 miss（green=0），但 `04-world.png` 显示主角/NPC/地图完整；换位置后 x=784 → green=90。**世界渲染正常**（截图可证），非本次修改导致（`SetView`/`map.cpp` 未改；main 5c6389b 相对 29e9494 的 map.cpp 无变化）。QA 复测 green 时如遇 0 可核对主角屏幕位置。

### 5.4 QA 独立复测（task-51，通过；隔离 env quick8-test-env 7200/3300，未用共享/perf-load-client）

报告 `D:\BuildTools\qa-display\REPORT-task51.md`；隔离副本 `D:\BuildTools\qa-m22\perf3`（dragon.ini 改 7200/3300/7200，exe=perf3 19128FDB）；证据 `D:\BuildTools\qa-m22\perf3-runs\`。

- 冷启动（隔离，无登录）：`login_ready=2137ms`（=我方 2.18s 一致）；`async-preload-done`=30494ms（高负载下比 25.2s 长）；CPU 19.98s、peakWS 174MB；exit_ms=1604、无残留。
- 回滚 cold（`DR_SOUND_SYNC=1`+`DR_LEGACY_BOOT_DELAYS=1`）：`login_ready=25984ms`、`sound_done=23204ms sync=True` → 回到旧同步/旧 Sleep 路径（方向正确；绝对值受环境负荷影响）。
- **完整 journey3**（隔离 7200/3300，exit0）：`t_window_ms=2092`；world `green=94244` @ **1961ms**；红剑新位 bbox=1180,570..1279,639 / 旧区7；点击新位 diff1914→Esc 1489；min/restore 0.4/1.6/3.1s green90；Alt+Tab 出局/回 1 次 green90；`CloseMainWindow=True`、`process_still_running=False`。
- 音效：`SND async-preload-thread-spawned dt=1756` → `async-preload-done-ok` at WinMain+19039ms → `SND_PLAY` 32 条（idx 1216/521/523/506 等）→ 预载完成后播放路径恢复。听感未验。
- 预载中关窗（`qa-perf3-preload-close`）：window 1339ms、login 186ms 后关窗 → `SND loaded=6 stop=1` → `async-preload-done-fail`，`Close=True/process_still_running=False`、exit0，无挂起。
- QA 为 session 后段前台锁做了**测试脚本**补丁（WM_SETTEXT 填账号 + Alt/minimize/restore 聚焦 `M22FG.dll`），产品未改；未用 `perf-load-client`/共享 3000/7100。
- 非阻断局限（同 §6）：听感、无音频设备/初始化失败实机、预载完成前菜单静音、回滚未分单开关、同步基线世界加载引用我方数据。

## 6. 未覆盖 / 残余风险

- **听感未验证**：只能从 `async-preload-done-ok` + `SND_PLAY` 路径证明初始化与播放调用恢复；需 QA/用户实听登录/菜单/世界/战斗音效。
- **异步 + DirectSound 线程**：worker 内创建 DirectSound 对象（`CoInitialize` STA）并在完成后由主线程使用（DirectSound COM 线程安全；FreeSfx 先 join）。已在实机验证登录/世界/点击/退出；极端旧驱动未覆盖（`DR_SOUND_SYNC=1` 可回滚）。
- **无音频设备/初始化失败**：worker 失败后 `bInitialized=FALSE`（与旧同步失败一致，无声继续）；本机有设备未实测禁用声卡场景（逻辑同旧路径）。
- **登录后前 ~23s 菜单音效 no-op**：预载完成前按旧未初始化语义静音；预载完成后正常（后台 24–25s）。若要更早听到菜单音，可后续只同步预载少量 UI 音（未做，避免增加复杂度）。
- **CPU**：异步期间总 CPU 13.3s（含登录页约 20s 的实时渲染 + 音效创建；基线阻塞时 CPU 7.4s 到登录）。登录可交互提前 ~31s；后台 worker 设 BELOW_NORMAL 后不再拖慢世界加载。
- 未单独实测 `fix1`（仅异步、旧 Sleep）：`fix1` exe 在 `D:\BuildTools\perf-load-fix1\out\dragonraja-perf1.exe`（SHA 2AD263FE…），未独立跑 journey；fix2 的分项贡献由 BOOT/LOGINMENU 分段直接给出。
- 未优化：Crack 校准 1.0s、InitStartMenu 0.31s、InitInstance 0.12s、DInput 0.15s、LoadEffect 等 0.1s。
- 未测：切图/回城、菜单打开、游戏内移动耗时（范围大，另评估）；1920/F11；GM 客户端（共享同一 WinMain/InitSfx 路径，预计受益；需 gm-client 合并后复测）。
- 仅改 main 基线客户端 7 文件；不影响协议/服务端/DB/用户 gm-client。

## 7. 证据索引

- 基线：`D:\BuildTools\perf-load-runs\baseline-diag3\`（`wide_trace.log`）、`cold-diag-r4\`（同上）、`cold-diag-r1\`（cold-natural 截图/`login_natural_ms`）。
- 修复实测：`fix2-cold-a`（异步冷启动 + CPU）、`fix2b-cold-a`（最终策略冷启动）、`fix2-cold-natural`（自然冷启动 + 预载中退出）、`fix2-journey`（无优先级版 journey）、`fix2b-journey`（最终策略 journey）、`sync-journey`（`DR_SOUND_SYNC=1` 回滚对照）、`baseline-sync-cold`（双开关回滚冷启动）。
- 构建：`D:\BuildTools\perf-load-diag3\`（埋点基线）、`perf-load-fix1\`、`perf-load-fix2\`（实测版）、**`perf-load-final\`（最终版 perf3）**；日志 `logs\cl-baseline.log` 等。
- 代码：`directsound.cpp`（InitSfxAsync / SoundPreloadThreadProc / FreeSfx / 守卫）、`dragon.cpp`（BootTrace / DrBootDelay / InitSfxAsync 调用）、`network.cpp`、`kh_menuset.cpp`、`MenuStart.cpp`、`dragon.h`、`directsound.h`。
