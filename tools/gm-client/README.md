# GM 开发客户端工具（M0 → M2.2c）

已合并至 `main`（M0–M2.2c），与普通客户端/普通构建完全隔离。M0 做基线构建、独立客户端目录、启动器与盘点；M1 完成 `GM_DEV_BUILD` 中文壳菜单、只读状态/自检、本机 token GM 通道、逐请求审计、旧无鉴权 debug CMD 门控；M2.1 增加 F9 GM 面板与默认 GM 模式；M2.2 增加可见性 / Who / Where；M2.2b 接入原生 counselor 仇恨例外与 save mask；M2.2c 增加自绘 8 方向 Santa、`[GM]`/`[龙族官方]` 并存、F9 外观切换与固定拐杖糖战斗。完整图文见 [`docs/GM-圣诞增强版-功能图文说明.md`](../../docs/GM-圣诞增强版-功能图文说明.md)。

- M1 结果与证据：[`docs/gm-client/M1-实施与自检报告.md`](../../docs/gm-client/M1-实施与自检报告.md)
- 下一批（GM 模式默认开启、游戏内浮层面板、圣诞装/可见性/灵魂/移速、旧功能候选）：[`docs/gm-client/M2-后续功能设计与拆单.md`](../../docs/gm-client/M2-后续功能设计与拆单.md)
- M1 方案/验收：[`docs/gm-client/M1-实现方案与验收清单.md`](../../docs/gm-client/M1-实现方案与验收清单.md)
- M0 报告/盘点：[`docs/gm-client/M0-基线隔离与盘点报告.md`](../../docs/gm-client/M0-基线隔离与盘点报告.md)

## 文件

| 文件 | 用途 |
|---|---|
| `build-gm.ps1` | 独立 Win32 构建：源码快照到 `D:\DragonRajaBuild\client-gm-x86\source`；`-DevMode` 才加 `/DGM_DEV_BUILD`、rc `/c 936`、输出 `dragonraja-gm.exe`；不加 `-DevMode` 产出无 GM 的 baseline |
| `build-gm-server.ps1` | 从 `D:\Dragonraja-worktrees\gm-dev-client` 构建 GM MapServer 测试产物到 `D:\DragonRajaBuild\server-gm\MapServer.exe`（**仅构建，不部署**；本机路径按需修改） |
| `verify-gm-client-m1.ps1` | M1 客户端冒烟/证据：`-Launch -CloseAtEnd` 经启动器启动 GM exe，校验菜单/状态框/登录进图/移动/关闭并写 `evidence/m1-client`；M1-fix 起状态框用**真实点击“确定”**关闭（不用 WM_CLOSE） |
| `setup-gm-client.ps1` | 创建 `D:\DragonRajaGM\gm-client`：6 个大型只读 junction + 9 个本地可写小目录 + 根文件 + 启动器 |
| `gm-launcher.ps1` / `start-gm-client.cmd` | 启动器：本机校验、token、`gm-dev.txt`（含 `gm_audit_dir`）、管理口发现、服务检查、启动 |
| `../../服务端/tests/GmDevAdminSelfTest.cpp` | x64 隔离 AdminControl 自检 harness（真实 `AdminControl.cpp` + stubs；5 阶段、审计/门控断言） |
| `../../docs/gm-client/**` | M0/M1 报告、M2 设计、方案与证据 |

## 常用命令

```powershell
# GM 客户端（M1 最终形态；-DevMode 才启用 GM_DEV_BUILD）
powershell -NoProfile -ExecutionPolicy Bypass -File D:\DragonRajaBuild\client-gm-x86\build-gm.ps1 `
  -DevMode -WithResources -OutputName dragonraja-gm.exe -Jobs 8 -DeployDir D:\DragonRajaGM\gm-client

# 非 GM baseline 回归（无 -DevMode）
powershell -NoProfile -ExecutionPolicy Bypass -File D:\DragonRajaBuild\client-gm-x86\build-gm.ps1 `
  -WithResources -OutputName dragonraja-baseline-m1check.exe -Jobs 8

# GM MapServer（只构建，不部署/不重启共享服务）
powershell -NoProfile -ExecutionPolicy Bypass -File D:\DragonRajaBuild\client-gm-x86\build-gm-server.ps1

# AdminControl GM 自检（现有 exe；工作目录参数即证据目录）
D:\DragonRajaBuild\client-gm-x86\evidence\m1-admin-selftest\GmDevAdminSelfTest.exe `
  D:\DragonRajaBuild\client-gm-x86\evidence\m1-admin-selftest

# 启动（默认窗口 1280x720；-Fullscreen 用 -f；-DryRun 只打印计划）
D:\DragonRajaGM\gm-client\start-gm-client.cmd
D:\DragonRajaGM\gm-client\start-gm-client.cmd -DryRun -NoServerCheck

# M1 客户端冒烟（需要共享旧服务可达；约 2–3 分钟）
# 测试账号不入库：由 -TestAccount/-TestPassword 或环境变量 GM_TEST_ACCOUNT/GM_TEST_PASSWORD 传入
powershell -NoProfile -ExecutionPolicy Bypass -File D:\DragonRajaBuild\client-gm-x86\verify-gm-client-m1.ps1 -Launch -CloseAtEnd
```

- 构建根：`D:\DragonRajaBuild\client-gm-x86\`（`out/` 产物、`logs/`、`source/` 私有快照、`obj-baseline/`、`obj-gm/`、`evidence/`）；服务端产物 `D:\DragonRajaBuild\server-gm\`、日志 `logs-gm\`。
- 普通构建 `D:\BuildTools\client-x86\build.ps1` 与 `D:\DragonRajaClient` 不修改。
- M1 最终构建：GM exe SHA256 `86BF0880…BD042E`（4,395,008 B）；baseline 回归 `448EBFCE…5EC915A`（4,350,464 B）；MapServer `A2A22313…7F63B2`（1,580,544 B，**未部署**）。

## 隔离要点（M0 实测，M1 沿用）

- `D:\DragonRajaGM\gm-client` 只读 junction：`Char`、`data`、`effect`、`map`、`object`、`sound`（6 个）。
- 本地可写副本：`character`、`CustomerService`、`skill`、`event`、`magic`、`script`、`Item`、`itemdata`、`itemtable`（9 个）。登录会写 `character\*.qm2`、`skill\skill.bin`、`CustomerService\*.log`；放本地避免写穿共享 `D:\DragonRajaClient`。
- M4 地图编辑前**不要**用旧 Map Attr/MapObject 工具直接写 `map` junction；需先做本地可写地图副本/overlay。
- `gm-token.txt` 为本机随机 32 字节 hex；不入库/不打印/不进审计；`gm-dev.txt` 是键值配置（含 `gm_audit_dir=D:\DragonRajaGM\audit`），普通 Release 不读。
- 旧 `dragonrajaonline_hongdoit.txt` 不再被任何构建读取；GM 构建不启用旧 `SystemMenuProcess` 与无鉴权 debug CMD。

## M1 行为要点

- **菜单**：`GM_DEV_BUILD` 且 `gm-dev.txt` 的 `enable_menu=1` 时用 `IDR_GM_DEV`(245)：GM/刷怪/NPC/地图/角色物品/调试 6 组；M1 仅启用 连接与状态、GM 通道自检、打开审计目录/客户端目录/查看启动器日志、关于；其余 GRAYED。`WM_INITMENU` 动态更新首项“GM 状态：… | 地图：… | 预览：0（点击查看）”。32000–33099 的 GM 命令永不落到旧处理器。
- **1280×720**：加菜单后 outer=1296×779，client=1280×720（`InitInstance` 与 `WM_GETMINMAXINFO` 都按 `enable_menu` 计菜单高度）。
- **配置 fail-closed**：`gm-dev.txt` 缺失或 `enable_menu=0` → 无菜单；非 GM baseline 即使有 `gm-dev.txt` 也无菜单（均实测 `GetMenu=0`）。
- **GM 通道**：服务端 `AdminControl` 监听 `127.0.0.1`、拒绝非 loopback；`GM\t<token>\t<PING|STATUS|WHO>`；错误码 `AUTH_REQUIRED/AUTH_FAILED/GM_DISABLED/GM_NOT_CONFIGURED/NOT_IMPLEMENTED/UNKNOWN_OP/BAD_REQUEST/AUDIT_FAILED`；`[GmDev] Enabled/AllowLegacyDebugCmd/TokenFile/AuditDir/Operator`。
- **审计**：`D:\DragonRajaGM\audit\gm-server-audit-<map>.jsonl`，每请求 append+flush，字段 `ts/audit_seq/operator/remote/map/mapfile/port/op/target/args/result/detail`，**无 token**；写失败 fail-closed。
- **旧 CMD 门控**：31 个旧 GM/调试 CMD 在 `HandleUserCommand` 单点默认拦截；`[GmDev] AllowLegacyDebugCmd=1` 才放行（仅本机调试）；正常 CMD 不拦。`CMD_SV_SEND_MESSAGE_ALL`（AgentServer）与 `CMD_MAKE_GHOST` 的 Counselor 复用是已知残余（见 M1 报告 §7）。
- **客户端自检**：连接与状态（登录页/进图）与 About 均可开；令牌仅显示“有效/已隐藏”；状态对旧共享 AdminControl 显示 `[ERR unknown command]` 是预期（共享服务未部署新 exe）；正向 OK 路径由隔离 self-test 覆盖。
- **M1 未改 `D:\DragonRajaServer` 运行实例，未重启共享 MapServer**；GM MapServer 仅构建在 `D:\DragonRajaBuild\server-gm`，部署/回滚步骤见 M1 报告 §8。

## 启动器参数

`-Fullscreen`（`-f`）、`-DryRun`、`-NoServerCheck`、`-StrictServer`、`-Wait`、`-Executable <name>`、`-ServerRoot <path>`（默认 `D:\DragonRajaServer`）、**`-NoGmMode`**、**`-GmModeDefault 0|1`**（M2.1）。日志写 `gm-client\launcher.log`、`last-launch.json`、`gm-admin-ports.json`。`-NoServerCheck` 只跳过 Agent/Proxy 端口告警，不影响管理口发现与 `gm-dev.txt` 生成。

## M2.1 行为要点

- **默认 GM 模式**：`gm-dev.txt` 的 `gm_mode_default`（默认 1；launcher `-NoGmMode` → 0，`-GmModeDefault 0|1` 覆盖，未给时保留旧合法值）。进入世界自动 `GM_MODE_ON(reason=default-on)`（=0 时仅 `QUERY`），token-HMAC（`GmDevSelfProtocol.h`）经自身游戏连接 `CMD_GM_DEV_SELF` 发送；服务端 ACK 校验 magic/version/op/nonce，pending 5s 无回包显示“未确认（无回包）”。
- **游戏内 GM 面板（F9）**：默认不显示；F9 呼出/隐藏（非文本热键，聊天 message 模式也生效；Esc 在聊天激活时让给游戏）；可拖标题栏；模式开关按钮（开/关/重试）、刷新 QUERY、隐藏/关闭；可见性/装备外观(M2.2)、灵魂/技能(M2.3)、移速(M2.4)、Who/Where(M2.2) 为灰色占位行。1280×720 原生 + 1920×1080 按视图尺寸缩放；`GmDevPanelLayoutTest` 53 checks PASS。
- **顶栏收敛**：`gm_dev_menu.rc` 只保留一个 `GM` 顶层组：打开 GM 面板（F9）/连接与状态.../GM 通道自检（只读）.../还原全部预览（灰）/审计目录/客户端目录/启动器日志/关于；动态标签含 GM 模式状态。旧 6 组顶层菜单已移除（历史 M1 构建仍保留旧菜单）。
- **M2.0 自操作**：`CMD_GM_DEV_SELF 14997` / `_ACK 14998`；服务端 `AdminControl.cpp GmDevSelfHandlePacket`（token HMAC、时间窗、nonce replay、按连接角色绑定、ON/OFF/QUERY 全审计、失败关闭）；当前仅有 GM 状态钩子（M2.2–M2.4 留空）。共享旧 MapServer 无此 handler：M2.1 候选 auto-ON 会超时为“未确认（无回包）”，不回 ACK；真实 ON/审计需部署新 `D:\DragonRajaBuild\server-gm\MapServer.exe` 做隔离端到端。
- **GUI 修复（B2431ABF）**：面板背景/文字全部走同一 GDI DC（FillRect/TextOutA + GdiFlush + 重置 TextAlign/BkMode/ROP2/ClipRgn），修复 chat 激活时旧字残影；Chat/ChatTarget/Common/Mail 子 EDIT WndProc 前置转发 F9/Esc（真实键在聊天焦点下也切换/隐藏面板；面板可见时 Esc 即使 chat=1 也隐藏）。QA chat=0/1 验证通过。\n- **部署隔离**：用户 `D:\DragonRajaGM\gm-client` 当前是稳定 GM+actor `76C28B46…`（main d604dc6：B3F 红剑 + M1-fix3 + actor 修复，**无 M2.1 WIP**；旧 `7C0E` 备份 `.7c0e-actor-before.bak`）；M2.1 候选（当前 `B2431ABF…`，含 GUI 修复）只在 `D:\DragonRajaGM\gm-client-m21-wip` 与构建 `out`，验收后再部署。
## M3 地图传送（task-124，`feature/gm-map-teleport`）

- **入口**：进世界后 `F9` 打开 GM 面板 → 底部新增 **`地图传送…`** 按钮 → 独立「GM 地图传送」浮层（1280×720 逻辑坐标，随视图缩放）。浮层打开时独占键鼠（F9/Esc 关闭），关闭后 F9/F10/聊天/HUD 恢复。
- **UI**：当前角色/地图（中文名+mapfile）/坐标；左侧 102 条 `data/map_info.bin` 地图列表（`#ID 中文名 [MAPFILE]`、当前图标记、搜索 ID/英文名、滚轮与 ↑↓/PgUp/PgDn 滚动、滚动条）；右侧目标摘要/尺寸、X/Y 输入（tile，非空/数字/范围校验）、6 个快捷目的地、状态/错误区；`确认传送` 需**两次点击**确认；`关闭`/Esc 取消。
- **快捷目的地**（坐标均经 base `.map` `attr_dont=0` 校验）：新手村·出生点 `SCHOLIUM2 119,143`、新手村·酒吧 `102,39`、新手村·医院 `108,16`（MERC-M1-DEPLOY 附录 A 酒吧#76/医院#79 所在格）、贺坦特村 `MA-IN 245,115`、雷诺斯市 `RENES_C 210,175`、巴拉坦 `BARANTAN 325,98`（后三个为服务端 `NationSys/LTSSupport` 既有传送坐标）。
- **协议**：复用 token-HMAC `CMD_GM_DEV_MAP`，新增 `GMDEV_MAP_OP_TELEPORT=12`，payload `"<MAPFILE> <x> <y>"`；服务端要求 **GM 模式 ON**，校验地点/范围/可走/等级/移动类型/目标图在线；同图 `MovePc()`，跨图 `MapMove()`（既有 GotoMap/Agent 流程）；**每次尝试写审计** `op=MAP_TELEPORT target=角色 args=from=… to=… result=OK/ERR`；失败码映射中文提示。
- **文件**：新增 `服务端/Client/Debug/GmDevTeleport.cpp/.h`；改 `GmDevPanel.cpp`（按钮）、`dragon.cpp`/`EditWndMgr.cpp`/`gameproc.cpp`/`network.cpp`（挂接）、`Library/Shared/GmDevMapProtocol.h`、`Mapserver/AdminControl.cpp`。未改地图编辑器/Merc/倍率/HUD。
- **候选（隔离实测，未部署）**：客户端 `D:\BuildTools\gm-map-teleport-client\out\dragonraja-gm.exe` SHA256 `BF2B4AB31D784F1AF796D70E34D4E820388785E474CEEB378DD6A0EAD440CAF9`（4,646,912 B）；MapServer 候选见 `D:\BuildTools\gm-map-teleport-server\out\`（clean/ODBC 两版，部署清单见报告）。
- **报告**：`D:\DragonRajaGM\docs\GM-MAP-TELEPORT报告.md`（入口/UI/协议/服务端/坐标来源/截图/验证/残余/部署清单）。
- **边界**：中文 IME 搜索未做（仅 ID/英文名/ASCII）；`Home/End` 不绑定（聊天激活时游戏会重贴 `VK_END`）；跨图需目标图在线且 map-to-map/Agent 流程正常，客户端 4 秒未切换会提示可重试；佣兵跨图跟随/召回、F10 overlay 跨图回归未专门覆盖；独立 QA 另派 task-125。

## 已知边界 / M2 方向

- **M1-fix（2026-12-24）**：修复 GM 状态/关于 MessageBox 关闭后登录输入失焦（账号/密码为空）：`GM_DEV_BUILD` 下 `WM_SETFOCUS` 重定向到登录隐藏 EDIT、`ShowInfo`/`WM_EXITMENULOOP` 恢复激活与 EDIT 焦点；详见 `docs/gm-client/M1-fix-登录失焦修复报告.md`。验收脚本已改为真实点击“确定”关状态框。
- 本 M1 未实施下一批用户需求；`M2-后续功能设计与拆单.md` 已给出：GM 模式 **默认开启**（`gm_mode_default=1`，`-NoGmMode` 覆盖）、游戏内 GM 浮层面板、可见性/灵魂/移速/属性、Santa 新资源，以及旧功能候选与拆单。
- 本机 ACP=936；中文菜单 rc 必须 GBK 且 `dragon.rc` 在 include 前 `#pragma code_page(936)`（否则乱码，细节见 M1 报告 §3）。
- 自动化冒烟受本机 `Wacom_TouchUser` 抢焦点影响，角色选择/选城截图可能短暂抓到旧画面（`evidence/m1-client/archive/`）；world/moved/status/result 已证明进图与移动成功，QA 需人工复核中间画面。
- `SafeMem_040317.exe` 未随仓库提供，仅被排除的 `SecuritySystem.cpp` 引用；构建快照放 0 字节占位供 `rc` 通过。
