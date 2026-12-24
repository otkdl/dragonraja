# 龙族 GM 圣诞增强版 · 功能图文说明（2026-12-24）

![GM 圣诞增强版首图](images/gm-hero.png)

本说明对应 `main` 分支 **2026-12-24** 的「GM 圣诞增强版」。在保留原版登录、选角、地图、战斗、网络协议与数据库结构的前提下，本版新增了 GM 工具链、自绘 8 方向圣诞老人外观、原生 `[龙族官方]` / 自绘 `[GM]` 并存、F9 外观切换、固定拐杖糖战斗动作、16:9 适配，并修复了输入法切换卡死、切窗返回冻结、关窗存档污染、启动慢等问题。

**动态演示（GIF）**

![GM 工具演示](images/gm/gm-showcase.gif)

![圣诞老人演示](images/gm/santa-showcase.gif)

> 快速入口：`F9` 呼出 GM 面板 → `外观显示` 切换自绘/原生 → 点 HUD 右下 `和平` 切 `战斗` → 靠近并点击怪物，即出现持杖战斗与挥杖动作。

---

## 1. GM 面板（F9）与原生 counselor 机制

GM 模式沿用游戏原生 **counselor** 身份，而不是另造一套角色系统：

- `chr_info.nation` 是一个位域，bits 16–17 为 `counselor`（1 = 官方运营者，2 = 游戏内运营者）。
- GM ON 时服务端把 `name_status.counselor` 置 1，原版逻辑随即将 `equip[AT_ARMOR]` 设为 114，对应 `item_armor.Item_id = 147`（Santa Shirts / 聖誕老人裝，shape 114）；名字提示使用原版 `menustring.txt` 的 `[龙族官方]`。
- 原生 `IsCounselor()` 分支保留：怪物不主动选该角色为目标；GM 不结算怪物伤害；GM 攻击仍保留原版行为。
- `F9` 面板：GM 模式 ON/OFF、其他玩家可见性隐藏/显示、Who 在线（只读）、Where 自身（只读，带审计）；GM 默认进入自动 ON，可随时切换 OFF。
- GM OFF / Reset：恢复会话开始前保存的 `name_status` 与 `accessory[0..3]`，并做 `USER_ADD` / 装备刷新，前端立刻回到普通红披风。
- 断线 / 关窗保存同样走 save mask：`updateCharacterStatusToLoginServer`（DBDemon `CMD_UPDATE_CHAR_DB`）写入原始 identity；**ON 状态直接关窗也不会把 `65539/114/1` 写进 DB**。

相关提交：`659ca91`、`8ee2107`、`05d9510`、`e48bd89`；合并记录 `1e8d71a`、`70af92f`、`c18e41d`。

### 1.1 GM 工具与登录器（gm-launcher）

GM 工具链在 `tools/gm-client/`，**登录器**是 `start-gm-client.cmd` + `gm-launcher.ps1`（本地控制台启动器，不是另一个 GUI 程序）：

- **启动器** `gm-launcher.ps1` / `start-gm-client.cmd`：双击启动；拒绝从共享普通客户端目录 `D:\DragonRajaClient` 启动；优先选择 `dragonraja-gm.exe`；确保本机 `gm-token.txt`（32 字节随机 hex，不入库）；生成/更新 `gm-dev.txt`（`enable_menu=1`、`gm_mode_default=1`、`gm_visual=1`、audit dir、loopback admin ports）；只保留 `127.0.0.1` 上实际监听的 AdminControl 端口；检查 Agent/Proxy 端口；写 `launcher.log`、`last-launch.json`、`gm-admin-ports.json`；最后在隔离目录启动客户端。
- **参数**：`-Fullscreen` / `-f`、`-NoGmMode`、`-GmModeDefault 0|1`、`-DryRun`、`-NoServerCheck`、`-StrictServer`、`-Wait`、`-Executable <name>`、`-ServerRoot <path>`。
- **隔离安装** `setup-gm-client.ps1`：创建独立 GM 客户端目录（6 个大型只读 junction + 9 个本地可写目录 + 根文件/启动器），不改共享客户端资源。
- **构建 / 验证**：`build-gm.ps1 -DevMode`（`GM_DEV_BUILD` 客户端，非 DevMode 为 baseline）；`build-gm-server.ps1`（GM MapServer，仅构建）；`verify-gm-client-m1.ps1`、`verify-gm-client-m22-dual.ps1`（冒烟与双端验证）。
- **游戏内入口**：F9 GM 面板 + 顶栏 `GM` 菜单（打开 GM 面板 / 连接与状态 / 通道自检 / 审计目录 / 客户端目录 / 启动器日志 / 关于）；本机 token-HMAC 自操作通道、逐请求审计、旧 debug CMD 默认门控。
- 详细工具说明见 [`tools/gm-client/README.md`](../tools/gm-client/README.md)。

---

## 2. 自绘 8 方向圣诞老人（Seedance 素材）

### 2.1 素材

8 个方向按行优先排列（4 列 × 2 行，每格 192 × 384，768×768 真 RGBA 透明底）：

`0 下（正）/ 1 左下 / 2 左 / 3 左上 / 4 上（背）/ 5 右上 / 6 右 / 7 右下`

![8 方向待机素材](images/gm/gm-santa-8dir-idle.png)

![8 方向行走素材](images/gm/gm-santa-8dir-walk.png)

- `gm_santa_v2_idle.rgba`：8 方向战斗外待机；
- `gm_santa_v2_walk.rgba`：8 方向行走 A（长步）；
- `gm_santa_v2_walkB.rgba`：8 方向反向步行走 B（相反腿/手臂）；
- `gm_santa_v2_battle.rgba`：8 方向战斗待机（固定拐杖糖）；
- `gm_santa_v2_attack1.rgba`：8 方向举杖蓄力（windup）；
- `gm_santa_v2_attack2.rgba`：8 方向挥杖击打（strike）；
- 另保留旧 4 方向 `gm_santa_v1.rgba` 作为 fallback。

### 2.2 脚底锚点、步态与落地影

- **固定锚点**：不再使用每帧 native `ch->sp->oy/xl/yl` 作为缩放基准（旧版行走时 `oy/yl/xl` 逐帧变化，导致 55↔61px 缩放与脚底 7px 上下跳，看起来“飘”）。改为按 sprno/direction 取 idle 参考帧 + 固定 Santa 高度（idle 65px；battle 67、attack1 86、attack2 66 的含杖校准），脚底保持稳定。
- **步态**：按 `nCurrentFrame / AnimationTable[action].nCount` 驱动 `[walkA, idle, walkB, idle]` 四相位；走/跑不再单张图滑行。
- **落地影**：脚底单层软椭圆 `DrawGroundShadow`；custom 模式跳过 native base 剪影，避免双影；原生模式仍走原生影。
- 实测见 [GM-VISUAL2-fix-动作与落地报告.md](GM-VISUAL2-fix-动作与落地报告.md)、[GM-VISUAL2-实施与自测报告.md](GM-VISUAL2-实施与自测报告.md)。

---

## 3. `[GM]` 与原生 `[龙族官方]` 并存 + F9 外观显示切换

按用户确认，**自绘 `[GM]` 与原生 `[龙族官方]` 并存**，不抑制原生国家 / 公会 / 称号 / 名字行：

- 自绘模式：Seedance Santa + 名字行前金色 `[GM]`（`HprintBold`，RGB `255,206,84`）+ 原版 `[龙族官方]` 提示 + 原生国家 / 公会 / 称号行。
- 原生模式：原版 Santa + 原版官方提示，**不画 `[GM]`**。
- F9 面板的 `外观显示` 一行点击即可切换 `自绘 Santa + [GM] + 原生标签` ↔ `原生 Santa + 官方标签`，只影响外观显示，不改 GM 模式、免伤、仇恨、名字数据与 DB。
- GM ON / OFF 自动跟随外观：OFF 回到普通红披风，不显示 `[GM]` / 官方标签。

![自绘模式：金色 [GM] 与原生 [龙族官方] 并存](images/gm/gm-custom-coexist.png)

![原生模式：原生 Santa 与官方标签，无 [GM]](images/gm/gm-native-mode.png)

![F9 GM 面板—外观显示切换](images/gm/gm-f9-toggle.png)

> 边界：普通 Release 版观察者只会看到原生 Santa / `[龙族官方]`（无 `[GM]`）；`GM_DEV_BUILD` 且 `gm_visual=1` 的观察者才应用自绘覆盖。

---

## 4. 战斗模式与固定拐杖糖

进入战斗时自动切换，不需要额外开关：

- **战斗待机**：`ACTION_BATTLE_NONE(3)` / `ACTION_BATTLE_NONE_TWOHAND(21)` → 8 方向持杖战斗姿态。
- **攻击序列**：`ACTION_ATTACK_*`（4–11、22）、`ACTION_THROW(18)`、`ACTION_MAGIC_BEFORE(15)` / `CASTING(16)` / `CASTING2(23)` → 统一 8 方向挥杖序列。
- **固定武器**：同一把红白螺旋纹弯钩拐杖糖；整身替换后不绘制原武器 / 投掷物。`idle` / `walk` 仍不持杖。
- **真实攻击（当前投掷类武器）实测为 `ACTION_THROW=18`、`nCount=8`，但客户端只渲染 `cf0..3` 约 280ms**：

  | `nCurrentFrame` | 画面 |
  |---|---|
  | `cf0` | `attack1` 举杖蓄力（仅 1 帧，~70–80ms） |
  | `cf1..3` | `attack2` 挥杖击打（约 150ms） |
  | 动作结束 | 回 `battle stance` |

  旧映射 `cf*3/cnt` 会把 `cf0..2` 全落在 `attack1`，视觉上“主要都在举杖”；本版已改为 `cf0 → attack1`、`cf>=1 → attack2`（若存在 `attack3` 仅末帧使用），**不改原游戏攻速**。

![战斗待机：持杖、脚步站定、血条/名称正常](images/gm/gm-battle-stance.png)

![真实 THROW18 攻击连续帧：windup → strike → 回战斗待机](images/gm/gm-attack-sequence.png)

复现方式（隔离服）：进世界 → 点 HUD 右下 `和平` 切换为 `战斗`（聊天提示“转换为战斗模式，采取战斗姿势”）→ 靠近 / 选中野鼠 → 点近身怪物触发真实攻击。太远或点自己只会走近，不会攻击。

详细报告：[GM-VISUAL2-battle-战斗与拐杖糖报告.md](GM-VISUAL2-battle-战斗与拐杖糖报告.md)。

---

## 5. 稳定性与性能修复

### 5.1 切换输入法导致 UI 卡死

旧 `CheckChineseInput()`（`dragon.cpp`，处理 `WM_INPUTLANGCHANGE`）在切到非中文输入法时直接 `lpClipper->Release(); lpClipper=NULL;`，但窗口模式 primary surface 仍持有该 clipper，下一次 `Blt` 使用悬空 clipper → 画面卡死 / 登录框无响应。

修复（`e48bd89`）：windowed 模式不再释放 / 重建 clipper，只更新 `chinese_input`；fullscreen 释放前先 `SetPrimaryClipper(NULL)`，重建成功后重新绑定。QA 验证真实 Win+Space 中↔英、Shift、登录 EDIT 真实键盘输入、F9/ESC/点击全部正常。详见 [GM-IME切换卡死-修复报告.md](GM-IME切换卡死-修复报告.md)。

### 5.2 GM ON 直接关窗导致 DB 被写入 GM 身份

旧 `save mask` 只覆盖 `updateCharacterStatus`（SAVE_MAP 路径）；正常关窗走 DBDemon 的 `CMD_UPDATE_CHAR_DB`，原样写入了 `65539/114/1`。修复（`05d9510`）：`updateCharacterStatusToLoginServer` 也使用保存的 `saveNation` / `saveAccessory[0..3]`，并记录 `save mask applied in CMD_UPDATE_CHAR_DB` 日志。QA A/B/C：ON 直接关窗、ON→OFF→关窗、关窗后重登，DB 均为 `3/11/0`。

### 5.3 启动 / 加载慢

- 原因：`InitFixedSounds` 顺序加载 166 个静态 WAV 的音效缓冲约 24.7s；`StartMenuSetting` 内 3 个 Sleep 2.3s；`WinMain` 1s。
- 修复（`cecf657`，合并 `44ae4ee`）：异步音效预载（低优先级线程，退出时停止并 join；`DR_SOUND_SYNC=1` 可回滚）；缩短 legacy 启动延迟（`DR_LEGACY_BOOT_DELAYS=1` 回滚）。
- 隔离 QA：冷启动 login ready **2137ms**（两者回滚 25984ms）；世界加载 ~1.96s；红剑 / 最少 / 还原 / Alt+Tab 均正常。

### 5.4 窗口失焦后返回：登录页冻结 / 无鼠标 / Windows 白光标

- 旧逻辑：windowed `WA_INACTIVE` 时 `CleanupDirectDraw()` 释放全部 surfaces；再次激活时 `WideStartUi` 处于 **800×600** 菜单布局，重建的 back surface 为 800×600（pitch=1600），而 CPU 画布始终为 1280×720（需 pitch=2560）→ `UploadCanvasToBack` 每帧失败，`FlipScreen` 直接 return → **前端整帧冻结**。OS 光标被隐藏、游戏自绘光标也不更新，看起来“鼠标没了”；后台窗口消息仍可处理，所以会“后台有反应、前端卡住”。
- 白鼠标：点回窗口走 `WA_CLICKACTIVE` 分支重建后没有 `SetCursor(NULL)`，也没有 `WM_SETCURSOR` 处理，EDIT 的 I-beam / 系统箭头会顶替游戏自绘手型光标。
- 次因：`WA_ACTIVE` 未重置 `FrameMgr` 时间基，长时间失焦后 `skipCount=dwTimeGab/60` 巨大；已所有激活路径 `InitTime()` 并 cap。
- 修复（`0f6e477`）：windowed 失焦不再 Cleanup DD（fullscreen 保持原逻辑）；windowed back 按 CPU canvas 1280×720 创建；WA_ACTIVE / ACTIVATEAPP / CLICKACTIVE 统一 `InitTime` + `SetCursor(NULL)`；主 WndProc 与 6 个 EDIT 子类拦截 `WM_SETCURSOR → SetCursor(NULL)`。
- 验证：旧版 trace `pitch=1600 need=2560 upload_FAIL`；新版 trace `upload ok=54 fail=0 / FLIP hr0=332 fail=0`，L1 快速切窗 ≥10 次后登录页正常、输入有效；最终 exe `2A6E39DB` 在 3s / 30s 失焦返回后点击登录 514–544ms 进入选角，3s 返回 OS cursor flags=0（由游戏自绘手型）。**残余**：QA 自动化未能稳定完成世界内／2min 全循环（回程被其他窗口抢前台）；fullscreen 未验证。

### 5.5 16:9 分辨率适配（1280×720 / 无边框全屏）

16:9 适配随 main 一起提供（不是仅 GM 面板）：

- **逻辑画布**：RGB565 CPU 画布按 1280×720（16:9）运行期布局渲染（B1/B2）；窗口默认 1280×720，F11 或 `-Fullscreen / -f` 可切换**无边框原生全屏**：720p 逻辑画面按显示器比例拉伸，鼠标坐标与命中矩形同步重映射（B7）。
- **界面锚定**：主 HUD 左右锚定与命中同步（B3）；商店/背包/队伍/大地图浮窗/确认框按运行期宽度居中或右缘锚定（B4）；登出确认独立居中；战斗快捷红剑图标锚定真实末尾（B3F）。
- **渲染 / 可见性**：CPU→DDraw back 按实际画布尺寸与 pitch 上传（B1/B8 hotfix）；进入世界相机直接对齐主角；`Mapx/Mapy` 与 DirectInput 状态解耦，修复进图偶发 actor/NPC 不显示（B8/B8-fix）；服务端 AOI 宽屏与高水位扫描（`1a12682`/`38ca987`）。
- **验证范围**：1280×720 窗口/全屏实机通过（task-39/41 及后续回归）；`GmDevPanelLayoutTest` 53 checks PASS；**1920×1080 实机未单独验收**（按同一 720p 逻辑画布拉伸 + 鼠标映射；列为残余）。

---

## 6. 隔离验证摘要

以下均在独立 `quick8-test-env`（MySQL 13306、MockProxy 3300、RajaDB 4200、Agent 7200/7201、Map 5400）完成，**未使用共享服务或真实玩家 DB**：

| QA 任务 | 范围 | 结果 |
|---|---|---|
| task-50 | 原生 counselor ON/OFF、Santa、`[龙族官方]`、攻击对象 / 仇恨 / 免伤 | 通过 |
| task-51 | 异步音效预载 + 启动延迟、回滚开关、Alt+Tab、退出 | 通过 |
| task-53 | IME 中↔英 / Shift / 真实键盘登录、F9、ESC、点击 | 通过 |
| task-54 | ON 直接关窗 / ON→OFF→关窗 / 重登 DB 3/11/0 | 通过 |
| task-56 | 自绘 `[GM]` 并存、8 方向、F9 外观切换、ON/OFF、DB | 通过 |
| task-58 | Santa 固定锚点 / 步态、落地影、多帧、并存回归 | 通过 |
| task-60 | 真实 THROW18 攻击（down + 4 个方向）、windup→strike 相位、回归 | 通过 |
| task-62 | 切窗返回冻结 hotfix：trace 对照、L1 ≥10 次快速激活、最终 exe 3s/30s 回窗 | 核心通过；世界/2min 循环未闭合（QA 自动化回程失败，非产品失败） |

补充覆盖（task-60）：真实 `THROW18` 触发 8 次，覆盖 `0 down / 1 leftdown / 2 left / 5 rightup / 6 right`；down 实测 `cf0 attack1` → +78ms `cf1 attack2` → +155ms `cf3` → +231ms 回 `battle`。

---

## 7. 代码索引

| 位置 | 内容 |
|---|---|
| `服务端/Client/Debug/GmDevVisual.cpp/.h` | 自绘 8 方向素材加载、固定锚点、落地影、步态 / 战斗序列、`[GM]` 前缀 |
| `服务端/Client/Debug/GmDevPanel.cpp/.h`、`GmDevPanelLayout.h` | F9 面板：GM ON/OFF、可见性、Who/Where、外观显示切换 |
| `服务端/Client/Debug/GmDevSelf.cpp` | GM 会话、ACK、Hero counselor 同步、reset 恢复 |
| `服务端/Client/Debug/gameproc.cpp` | `[GM]` + 原生名字行绘制、原生 counselor 标签保留 |
| `服务端/Client/Debug/dragon.cpp` | `CheckChineseInput` / `WM_INPUTLANGCHANGE` 修复、启动延迟 |
| `服务端/Mapserver/HigherLayers/MySql.cpp` | `updateCharacterStatus` / `updateCharacterStatusToLoginServer` save mask |
| `服务端/Mapserver/HigherLayers/BattleManager.cpp`、`AIManager.cpp`、`PhysicalAttack.cpp`、`AttackMagic.cpp` | GM ON 怪物仇恨例外与伤害守卫 |
| `服务端/Client/Debug/gm_santa_v2_*.rgba` | 8 方向 Seedance 精灵表（idle / walk / walkB / battle / attack1 / attack2） |

---

## 8. 验证边界（未阻断）

- 普通 Release observer 只显示原生外观；GM_DEV observer 未单独跑过（构建边界，已知）。
- 8 方向 idle 与 `walkA/walkB` 已逐向验证；真实攻击已覆盖 5 个方向，`3 leftup / 4 up / 7 rightdown` 及其他 `ATTACK_*` / `MAGIC*` 枚举未逐一触发（共用同一相位逻辑）。
- 中文输入法候选窗 / 真实断线未单独测试；IME 中↔英 / Shift 真实键盘、ESC、点击已验。
- 本说明中的截图来自隔离 QA 实机截图；素材为 Seedance（`zhenzhen-image-nb-3-lowprice`）生成的 8 方向图集。

历史详报：[GM-IME切换卡死-修复报告.md](GM-IME切换卡死-修复报告.md)、[GM-VISUAL2-实施与自测报告.md](GM-VISUAL2-实施与自测报告.md)、[GM-VISUAL2-fix-动作与落地报告.md](GM-VISUAL2-fix-动作与落地报告.md)、[GM-VISUAL2-battle-战斗与拐杖糖报告.md](GM-VISUAL2-battle-战斗与拐杖糖报告.md)。

---

## 9. 开发中 / 尚在验证（尚未计入已完成）

- **1920×1080 实机适配**：16:9 逻辑画布（1280×720）、HUD/弹窗/商店/大地图/队伍背包/快捷栏锚定、F11 无边框 720p 拉伸与鼠标映射已完成，实机仅验 1280×720；1920×1080 与 GM 面板全屏未单独实机验收。
- **GM_DEV observer 的自绘外观**：普通 Release observer 只显示原生 Santa / `[龙族官方]`（无 `[GM]`）；GM_DEV observer 尚未单独跑。
- **战斗动作其余方向 / 技能枚举**：真实 `THROW18` 已覆盖 0 down / 1 leftdown / 2 left / 5 rightup / 6 right；3 leftup / 4 up / 7 rightdown 及其他 `ATTACK_*` / `MAGIC_*` 共用相位逻辑，未逐项实机；当前真实攻击为投掷类武器（`THROW=18`），其他武器类型未逐一验证。
- **中文输入法候选窗 / 真实断线**：IME 中↔英、Shift、登录真实键盘已验；中文候选窗与真实断线未单独测。
- **切窗返回长时 / 世界内闭环**：3s / 30s、≥10 次快速激活与 trace（upload/flip 0 fail）通过；世界内、2min 长循环 QA 自动化未闭合（非产品失败，回程被其他窗口抢前台）。
- **GM 工具 / 登录器**：`gm-launcher.ps1` 负责隔离启动、token、AdminControl 端口发现与服务检查；登录器 GUI 外壳不在当前范围。
- **地图编辑（M4a）后续**：F10 属性叠加/笔刷、地块 stamp、视觉 MapObject、GM 传送点、`Z`/`Shift+Z` 与 overlay/备份/审计已实现（仅 `GM_DEV_BUILD` 客户端 + `[GmDev]` MapServer，候选构建已产出，核心实机已验（F9+GM ON、F10 属性/地块/传送点新增、Z/Shift+Z；其余待补测））；剩余：普通客户端 `map`/`object` 发布、M4a-2 服务端门/箱物件、跨图传送实测、与 RajaGM / AppearanceTool / 离线地图编辑器整合。详见 [M4a 游戏内地图编辑说明](GM-M4a-游戏内地图编辑-说明.md)。

---

## 10. 其他工具 / 编辑器现状

- **游戏内 GM 客户端（gm-client）已实现**：登录器（隔离启动、token、`gm-dev.txt`、AdminControl 端口发现、服务检查、日志、`-Fullscreen/-NoGmMode/-GmModeDefault/-DryRun`）；F9 面板：GM ON/OFF、可见性、外观显示、Who/Where、刷新/隐藏；顶栏 GM：打开面板、连接与状态、GM 通道自检、审计目录、客户端目录、启动器日志、关于。
- **未迁移 / 占位**：`还原全部预览`（M2，灰置）、`移动速度`（M2.4 占位）；旧版调试工具（强制移动、强制下线、幽灵、复活、本图/全服公告、角色基础信息、战术数据、技能经验、生成物品、旧地图属性、SKB 工具）、刷怪（M2）、NPC 列表/属性/移动（M3）、角色/物品（M5）、公告（M6）均未实现；地图属性/MapObject/传送点/还原已由 M4a F10 游戏内地图编辑提供（见 [M4a 说明](GM-M4a-游戏内地图编辑-说明.md)，顶栏菜单仍未接入）；当前顶栏只保留 GM 组，不再列出灰置占位。
- **RajaGM 管理台**（本地独立 .NET WinForms 工具，v0.3.0，`D:\DragonRajaGM\app\RajaGM.exe`，未入库）：概览、账号管理、角色管理（lev/exp/money/bankmoney）、背包与装备、邮件、公告/踢人、地图倍率（7 项 [Operations] × 98 图）、连接设置；仅本机测试服。
- **AppearanceTool**（`D:\DragonRajaGM\appearance-tool`，未入库）：独立 .NET 7 外观/资源工具，P0/P1 A 档 MVP + B0 完成（外观映射工作副本、`.csp`↔PNG、`.spr` 帧替换、备份/回滚/审计）；真实客户端/MySQL 发布未授权，C 档动画时间轴未做。
- **地图编辑器**（`D:\DragonRajaMapEditor\Dragonraja-Mapeditor-main`）：外部 SDL2 + ImGui 旧工程，支持 `.map`/`.toi2` 打开/保存、首次保存 `.bak`、物件拖拽、撤销/重做；**仅有源码、未编译、未接入 gm-client**。M4a 游戏内地图编辑已实现（F10，仅 `GM_DEV_BUILD` 客户端 + `[GmDev]` MapServer；服务端 overlay + undo 备份 + 审计，不改原 `.map`/`.toi2`），详见 [M4a 游戏内地图编辑说明](GM-M4a-游戏内地图编辑-说明.md)；剩余：普通客户端 `map`/`object` 发布、M4a-2 服务端门/箱物件、跨图传送实测、与 RajaGM / AppearanceTool / 旧编辑器整合。M4b（完整地形/贴图/高度/碰撞）未评估完成。
