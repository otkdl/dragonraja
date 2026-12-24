# task-55 — GM 自绘 [GM] 徽标 + 8方向 Seedance Santa + F9 外观显示切换

**状态：** 自绘方案已恢复并跑通自身实机（自绘 Santa + [GM] 与原生 [龙族官方] 并存；F9 自绘/原生切换；GM OFF 恢复红披风/无标签并出现 Cow 攻击）。待 QA 独立复核 + observer GM 构建验证后合 main。未合 main、未替换用户客户端、未改真实 DB。
**分支/提交：** `feature/gm-visual2` 基于 main `c18e41d`；功能提交 `b95060b`。
**候选 exe：** `D:\BuildTools\gm-visual2-build\out\dragonraja-gm.exe`，SHA-256 `D76FB4BAE14AC30E81791F65653B9170C644AE66A0F4272574EF91C5329D9C09`，4,432,384 bytes。
**隔离客户端：** `D:\BuildTools\gm-visual2-client`（`gm-dev.txt` 含 `gm_visual=1`；`data/gm_santa_v2_idle.rgba`、`gm_santa_v2_walk.rgba`、`gm_santa_v1.rgba`）。
**旧自绘效果图：** 无可用实机图（125CA2C9 的 `qa-hud/santa-m22/gm-world.png` 只有旧4向Santa、无[GM]；2AC santa2 未进世界）。本次 `visual2-self1` 为第一份可用的自绘[GM]+Santa实机图。

## 1. 实现

### A) 自绘金色 [GM]（不改 ch->name）
- `GmDevVisual.cpp/h` 恢复：`GmDevVisual_DrawNamePrefix` 用旧样式 `HprintBold(..., RGB(255,206,84), "[GM]")`。
- `gameproc.cpp` 两处名字绘制（`namedisplaycount>1` 与 `>5`）均按 `GmDevVisual_NamePrefixWidth(ch)` 前缀绘制并把原名/国家后缀右移，保留原 hover/namedisplaycount 语义（不常显、不写 ch->name、聊天/DB不变）。
- 自身：`GmDevSelfGet().gmMode==1 && GmDevVisual_GetCustomEnabled()`；observer：`ch->IsCounselor()` 且本客户端处于自绘模式（仅 GM_DEV_BUILD 构建编译此覆盖）。

### B) 自定义 Seedance Santa（8方向× idle/walk）+ 旧4向 fallback
- `GmDevVisual_Load()` 优先读 v2 双表 `gm_santa_v2_idle.rgba` / `gm_santa_v2_walk.rgba`（真 interleaved RGBA，768×768，2359296B；同时兼容带512B头的2359808B封装格式：`fseek(512)`）。
- 每表 4列×2行，每格192×384；方向 row-major：0下/1左下/2左/3左上/4上/5右上/6右/7右下；`ch->direction` 直接映射 0..7；idle/walk action 选择对应表；bbox 使用 `gm-santa-v2-8dir.json` 的 idle/walk 数组（见 `GmDevVisual.cpp kBoundsIdle/kBoundsWalk`）。
- `char.cpp` 两个 `PutCharacter` 重载开头：`GmDevVisual_ShouldOverride(ch)` 时用 `GmDevVisual_DrawSanta(ch,x,y,dir,sprc)` 整身替身（脚底/中心对齐 base `ch->sp` 的 ox/oy/xl/yl），不画原 body/cloth/weapon/head；OFF/原生模式立即恢复原绘制。
- 旧 `gm_santa_v1.rgba`（4列×2行）保留 fallback：v2 任一文件缺失/尺寸不符时用旧4向表与旧4向映射。
- 所有素材不在 exe 内烘死；文件缺失时 `ShouldOverride=false`，回退普通/原生外观，不崩不黑屏。
- `gm-dev.txt` 新增 `gm_visual=0/1`（默认1）；`GmDevConfig.h/.cpp` 增加 `gmVisual`。F9 切换是运行期覆盖（见C），不改配置文件。

### C) 与原生 counselor 并存 + F9 显示切换
- **并存（用户最终决定）**：`GmDevVisual_SuppressNativeCounselorTag()` 恒为 false；原生 `[龙族官方]/[向导]` 仍由 `gameproc.cpp:3714` 绘制。名字行现在是 `[GM] Rei`，上方原生标签/nation/guild 保留。原生 Santa armor114、免伤/aggro、存档逻辑全部未改。
- **F9 面板**：把原 M2.3 placeholder 行（`soulRow`）改为“外观显示”切换控件（`GmDevPanelLayout.h kHitAppearance=10`，`GmDevPanel.cpp` click/render）：
  - 自绘：`显示：自绘 Santa + [GM] + 原生标签（点击切换）` → 8向Seedance Santa + 金色[GM] + 原生标签；
  - 原生：`显示：原生 Santa + 官方标签（点击切换）` → 不画自定义Santa/[GM]，显示原生 Santa + 官方标签；
  - 点击立即切本地 `GmDevVisual_GetCustomEnabled()`，下一帧自身外观/名字更新；gmMode/免伤/aggro不变；面板状态即时刷新并写 `GM_PANEL appearance click custom=...` trace。
- observer：同一 GM_DEV_BUILD 进程内对其他 `IsCounselor()` 角色自动覆盖；**跨进程 observer 的外观模式无法实时同步**（无协议字段，需 server 新广播；本客户端切换仅影响自身及本客户端看到的所有 counselor 角色）。现有 `gm-client-m22-observer`（423ED4FC）是普通 Release 构建，不编译 GmDevVisual，会显示原生 Santa/官方标签；需用同分支 GM_DEV_BUILD observer（去单实例）才能验自定义 observer。

## 2. 实机自测（`D:\BuildTools\qa-hud\visual2-self1\`，GM-only run）

脚本：`D:\BuildTools\qa-hud\verify-visual2-self.ps1`（基于 `qa-m22/verify-m22-near.ps1` + hover/F9切换）。  
环境说明：本机有一个“管理员身份”的 v2rayN 窗口占住前台，导致物理鼠标 Focus 失败；脚本改用 **PostMessage 鼠标/键盘输入**（登录用 WM_SETTEXT + PostClick，和产品代码无关）后成功。旧 `GM_LOGIN_FAILED` 的成因即前台/焦点+冷启动，不是 GmDevVisual 崩溃；同一候选 D76 此次正常登录进世界。

结果（新 exe D76FB4BA…）：
- 登录→选角→城市→世界成功（`WORLD_VISIBLE=True`）；`gm-world.png`：**自定义8向Santa正面整身清晰可见**（红帽白胡红衣白毛边黑腰带红靴，旧4向白碎片问题已随真 interleaved raw + 512头兼容修复消失）。
- `W2-world-custom-hover.png`（→ `zoom`可放）：**金色 `[GM]` 前缀 + 原生 `[龙族官方]` 并存**；上方原生 nation/guild/title 行仍在；Santa 自定义外观清晰；`gm-world-hover` 旧白碎片不再。
- `P0-panel-custom.png`：F9 面板“外观显示：显示：自绘 Santa + [GM] + 原生标签（点击切换）”。
- `P1-panel-native.png`：点击后立即显示“显示：原生 Santa + 官方标签（点击切换）”。
- `W1-world-native-hover.png`：原生模式下 **无[GM]**，显示原生 Santa/外观 + 原生 `[龙族官方]`。
- `P2/P3`：再次打开面板/切回自绘，状态文本正确回切。
- `P4-panel-after-off.png` + `W3-world-after-off.png`：F9 关闭 GM 模式后 → **恢复普通红披风外观、无[GM]/无官方标签**；画面出现 `被 Cow 攻击了` 红字伤害提示（Cow 主动AI），证明 OFF 后正常被怪打；GM ON 时免伤/不被打由 server 原生逻辑保持（由 task-47/48 验证）。
- 结束后 `VISUAL2_SELF_DONE`，进程正常关闭。

**未验证/限制**：
- 8方向各角度逐张截图未跑（仅当前**正面 down** 实机；8方向数组/walk/idle 双表已接入并编译；需 QA 移动八方向补图确认侧/背视角）。
- F9 切换只验证自身；observer 同见自定义需 GM_DEV_BUILD observer（见上）。
- 原生模式 W1 截图里原生 Santa 外观与正常一致；OFF 后 Cow 攻击红字可见。
- 旧 2AC60D1E 的自定义代码本身没有导致登录失败证据：失败时 `initial_focus=False`；本次相同代码路径 D76 在 PostMessage 输入下登录成功。另旧 2AC 的 v1 raw 是 4向、v2 raw 初版带SGI头导致白碎片，均已修。

## 3. 证据 / 交付物
- 截图：`D:\BuildTools\qa-hud\visual2-self1\`
  - `gm-world.png`（自定义Santa正面）
  - `W2-world-custom-hover.png`（[GM]+[龙族官方]并存、8向Santa）
  - `W1-world-native-hover.png`（原生模式无[GM]）
  - `P0-panel-custom.png`、`P1-panel-native.png`、`P3-panel-custom-again.png`（F9外观显示切换）
  - `W3-world-after-off.png`（OFF普通外观+无标签+Cow攻击提示）
- 脚本：`D:\BuildTools\qa-hud\verify-visual2-self.ps1`（GM-only）；`verify-visual2-toggle.ps1`（GM+observer旧脚本）
- 代码提交：`b95060b`；报告提交见后续。
- 未合 main、未替换用户 76C28B46、未改真实 DB/共享服；temp DB 当前普通玩家 3/11/0（lead/QA 管理），未修改。
