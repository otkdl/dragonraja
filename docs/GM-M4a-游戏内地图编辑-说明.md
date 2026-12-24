# 龙族 GM M4a · 游戏内地图编辑说明（F10）

> 本说明对应 2026-12-24 的 M4a 游戏内地图编辑实现。功能只在 **`GM_DEV_BUILD` 客户端** + **启用 `[GmDev]` 的 MapServer** 上可用；普通 Release 客户端和未启用 GM 命名空间的地图服没有这个入口，也不会加载 overlay。

M4a 是在游戏内直接编辑**当前地图**的 GM 工具：GM 模式 ON 后按 `F10`，在现有地图画面上叠加属性层、用笔刷涂/擦，复制地块外观，移动/复制/删除视觉 MapObject，并放置 GM 传送点。所有改动由服务端保存为 **overlay**，**不修改原始 `.map` / `.toi2`，也不写共享客户端资源**。

先看三条边界：

1. **只写 overlay**：原 `.map`（地形/属性）与 `.toi2`（物件）不改；共享客户端的地图/物件文件不改。
2. **普通客户端看不到**：overlay 只在该 GM 客户端按 `F10` 时同步并应用到本地内存；其他普通客户端仍按原资源渲染。要让所有玩家看到，需后续把结果发布到普通客户端 `map`/`object` 文件（本轮未做）。
3. **MapObject 仅视觉**：只移动/复制/删除客户端 `objectoritem == 0` 的视觉物件，不改服务端碰撞、门、箱、NPC、刷怪或传送；服务端门/箱等物件编辑属于后续 **M4a-2**。

---

## 0. 快速开始

1. 在**当前地图实例**的 `MapServer.ini` 配置 `[GmDev]`：`Enabled=1`、`TokenFile` 指向与 GM 客户端同一份 `gm-token.txt`、`AuditDir` 指向审计/备份根目录；重启该 MapServer 实例。
2. 用 `start-gm-client.cmd` / `gm-launcher.ps1` 启动 GM 客户端并进入世界；按 `F9` 确认 GM 模式为 **ON**（`gm_mode_default=1` 时进入世界会自动 ON）。
3. 按 **`F10`** 进入地图编辑，等底栏显示“已同步”。`Tab` 切模式；`1–5` 选属性层，`[` `]` 调笔刷；左键涂/拖，右键擦/吸源/移动。
4. 改完用 `Z` 撤回一步、`Shift+Z` 恢复原始；`F10` 或 `Esc` 退出。
5. 重新按 `F10`、重登或重启 MapServer 可验证 overlay 持久化。**普通客户端仍看不到改动**，这是预期的限制，不是 bug。

---

## 1. 设计：服务端权威 overlay

```
GM 客户端（GM_DEV_BUILD）                    MapServer（[GmDev] Enabled=1）
  F10 → 分片拉取 overlay（SYNC）      ←────  overlay 文本 + 元信息
  编辑 → CMD_GM_DEV_MAP（14995，HMAC） ────→  校验 token / 时间窗 / nonce / GM ON
                                              写 overlay + undo 快照 + JSONL 审计
  收到 ACK → 重读本地 base map         ←────  ACK（14996）
  重放 overlay 到 TileMap / Mo[]              更新服务端 TileMap 并生效玩法钩子
```

- **服务端权威**：服务端保存 overlay 和 undo 栈；客户端每次收到编辑 ACK 后会重新全量同步 overlay，并用本地原始 `.map` + overlay 重新构建 `TileMap` / 视觉 `Mo[]`，因此画面上看到的以服务端状态为准。
- **只读原文件**：服务端只用 `MapReadFile` 读 `map/<MapName>.map`，写入仅限 overlay、undo 快照和审计；客户端也只读取 `./map/<MapName>.map`，不写共享资源。
- **只影响当前地图实例**：overlay 按地图名分文件、按地图实例加载；A 图的修改不会带到 B 图，也不会广播给其他在线客户端。
- **单线程**：地图编辑包在 `HandleUserCommand` 的主线程处理，传送点由 MapServer 主循环 `gmmap::Tick()` 检查；overlay 的读写和 `TileMap` 修改都在主线程完成。

### 1.1 新增命令

| 项 | 值 |
|---|---|
| 客户端 → 服务端 | `CMD_GM_DEV_MAP = 14995` |
| 服务端 → 客户端 | `CMD_GM_DEV_MAP_ACK = 14996` |
| 请求包 | `GmDevMapReqHeader(28B)` + `data[≤2048B]` + `HMAC-SHA256(32B)`；HMAC 覆盖 header+data |
| 应答包 | `GmDevMapAckHeader(28B)` + `data[≤2048B]` |
| 请求 magic / 版本 | `0x50334D47`（`GM3P`）/ `1` |
| 应答 magic / 版本 | `0x41334D47`（`GM3A`）/ `1` |
| 认证 | 复用 GM 自操作通道的 `gm-token.txt`（64 位 hex），只发 HMAC，不在报文/日志/审计里出现 token |

服务端处理顺序：`[GmDev] Enabled` → `TokenFile` 可读 → HMAC → 时间戳 ±120 秒 → 连接上有角色 → nonce 未重放 → 该会话 **GM 模式 ON** → 地图编辑器已就绪 → 解析 payload。门控任一步失败都会返回对应错误码，不进入编辑。

协议操作（`GmDevMapProtocol.h`）：

| op | 值 | payload | 说明 |
|---|---|---|---|
| `GMDEV_MAP_OP_SYNC` | 1 | 空；`seq` = 当前字节偏移 | 分片拉取 overlay 文本；ACK 的 `total` 为全文长度，`data` ≤2048B |
| `GMDEV_MAP_OP_ATTR` | 2 | `x0,y0,x1,y1,mode,mask` | 地块坐标（含端点矩形）；`mode` 0=叠加、1=清除、2=异或（客户端只用 0/1）；`mask` 为 5 位属性掩码 |
| `GMDEV_MAP_OP_TILE` | 3 | `srcx,srcy,x0,y0,x1,y1` | 从源格复制可视 TILE 字段到目标矩形 |
| `GMDEV_MAP_OP_OBJ` | 4 | `M idx x y` / `C idx x y` / `D idx` | 视觉物件移动/复制/删除；服务端只保存不透明文本，由客户端按序重放 |
| `GMDEV_MAP_OP_WARP` | 5 | `add x y w h map tx ty name` / `move id x y` / `del id` / `target id map tx ty` | GM 传送点 |
| `GMDEV_MAP_OP_REVERT` | 6 | `last` / `all` | 还原上一次 / 恢复原始（同时清空 undo 栈） |
| `GMDEV_MAP_OP_PING` | 7 | 空 | 返回 `MAPOK`；只用于连通性 |

错误码：`OK=0`、`DISABLED=-1`、`AUTH_FAILED=-2`、`BAD_REQUEST=-3`、`STALE=-4`、`REPLAY=-5`、`NO_CHAR=-6`、`AUDIT_FAILED=-7`、`UNSUPPORTED=-8`、`TOKEN_MISSING=-9`、`NOT_GM_MODE=-10`、`FAILED=-11`、`TOO_LARGE=-12`、`IO_FAILED=-13`。

### 1.2 为什么需要 GM 模式

地图编辑不是只靠 token：服务端在每次地图请求中检查 `g_gmSelfSessions[cn].gmMode`（即 F9 面板的 GM ON/OFF），OFF 时返回 `NOT_GM_MODE`（“gm mode is off”）。客户端也在 `TokenReady()` 里同时要求 `gm-dev.txt` 可用、token 有效、`gmMode == 1`，并在编辑过程中一旦 GM OFF / 切图 / 换角色就自动退出编辑器。

---

## 2. 启用前提与入口

### 2.1 MapServer 配置

在当前地图实例的 `MapServer.ini` 中启用 GM 命名空间，例如：

```ini
[GmDev]
Enabled=1
TokenFile=D:\DragonRajaGM\gm-client\gm-token.txt
AuditDir=D:\DragonRajaGM\audit
Operator=local-gm
AllowLegacyDebugCmd=0
```

- `Enabled=1` 时 MapServer 才加载该图 overlay（`gmmap::LoadAtStartup`）、接受地图编辑；否则编辑通道返回 `gm disabled`，且**不会**应用已有 overlay。
- `TokenFile` 必须与 GM 客户端使用的 `gm-token.txt` 是同一份 64 位 hex token，两端不一致会得到 `AUTH_FAILED`。token 不写日志、不进审计。
- `AuditDir` 是审计 JSONL 和 undo 备份的根目录（未配置时默认 `D:\DragonRajaGM\audit`）。
- 修改 `[GmDev]` 后需重启该 MapServer 实例。启动日志应出现 `GmDev: GM namespace enabled (map=... audit=...)` 与 `GmMap: loaded overlay map=...`；若 overlay 有格式错误行，会记录 `overlay had malformed lines (ignored)` 并忽略坏行。

> 注意：`GameServerDataPath` 来自 `MapServer.ini` 的 `[network] path`（资源根，示例为 `...\resources`）。overlay 写在 `<资源根>\gm-map-overlay\`，不是写进 `runtime\maps\<实例>\`。

### 2.2 客户端前提

- 使用 **`GM_DEV_BUILD`** 的 GM 开发客户端（`dragonraja-gm.exe`）；普通 Release 客户端没有 F10 编辑器与 `14995/14996` 通道。
- 客户端目录有 `gm-dev.txt`：`enable_menu=1`、`gm_enabled=1`、`gm_mode_default=1`（建议；进入世界自动 GM ON）、`gm_token_file=gm-token.txt`（默认）。`gm-token.txt` 为 64 位 hex 且与服务端一致。正常通过 `start-gm-client.cmd` / `gm-launcher.ps1` 启动会自动准备这些文件。
- 已登录并进入世界；F9 面板可打开；**当前会话 GM ON**。
- 若 GM 壳已就绪但 GM 模式为 OFF，按 `F10` 会提示“请先在 GM 面板 (F9) 开启 GM 模式，再使用 F10 地图编辑。”，不会进入编辑器。若尚未进入世界、缺 `gm-dev.txt`/token 等导致 GM 壳不可用，`F10` 维持原按键处理（不会进入编辑器）。

### 2.3 入口、退出与兼容

- **`F10`**：进入 / 退出地图编辑。进入只响应首次按下（长按不会反复开关）；退出可用 `F10` 或 `Esc`。
- **`F10` 也是装备快速切换热键**：`SmallMenu.cpp` 的 `kein_KeyProc` 已加 `GmDevMapActive()` 守卫，编辑器激活期间 F10 归地图编辑，不再触发装备切换。普通 Release 客户端/未进入编辑时 F10 行为不变。
- **`F9` 兼容**：编辑激活时仍可开关 F9 GM 面板；地图编辑键不吞 F9。面板打开时其区域优先处理鼠标，其余区域交给地图编辑。
- **`Esc` 兼容**：地图编辑激活时先退出地图编辑；之后再按 `Esc` 才由 F9 面板处理（收起面板）。聊天输入框得到焦点时也走同一顺序（`EditWndMgr.cpp` 先路由 `GmDevMapOnKeyDown`，再 `GmDevPanelOnKeyDown`）。
- **模态**：编辑激活时，除 F9 面板、F11 全屏与编辑器热键外，键盘和鼠标由编辑器消费（聊天输入框也无法输入、不能点 HUD/其他界面）。需要聊天、打开其他窗口或操作 HUD 时，先按 `F10` 或 `Esc` 退出编辑。
- 进入世界后切图、切换角色或 GM 模式变为 OFF 时，`GmDevMapTick()` 会自动退出编辑器并清理本地 overlay 状态。
- 进入时拉取服务端 overlay；**同步完成（底栏“已同步”）后才能编辑**。大 overlay 分片拉取期间底栏显示“同步中”。

---

## 3. 界面与热键

顶部条：`GM 地图编辑 — F10 / Esc 退出  Tab 切换模式: [当前模式]  地图 <MAP> <W>x<H>  光标 (x,y)`。
底部状态栏：最近一次状态/错误、`等待服务端回执… / 已同步 / 同步中`、`Z 还原上次 / Shift+Z 恢复原始`。

| 键 | 作用 | 备注 |
|---|---|---|
| `F10` | 进入 / 退出地图编辑 | 进入需 GM ON；退出后不再拦截编辑键 |
| `Esc` | 退出地图编辑 | 先退出编辑；再按 Esc 才收起 F9 面板 |
| `Tab` | 模式循环：属性 → 地块 → 物件 → 传送点 → 属性 | 切换时取消拖拽/选择 |
| `1`–`5` | 属性模式切换图层：1 禁行 / 2 禁攻 / 3 禁魔 / 4 原禁战 / 5 决斗区 | 默认 `1 禁行` |
| `[` / `]` | 笔刷大小 −2 / +2（范围 1–7，默认 3） | 属性与地块模式共用；实际覆盖 `N×N` 格 |
| `R` | 重新同步服务端 overlay | 等待回执中会延后到回执之后 |
| `Z` | 还原上一次修改 | 恢复最近一份 undo 快照；无快照时提示 `no undo snapshot` |
| `Shift+Z` | 恢复原始地图状态 | 删除全部 undo 快照并重载 base；**不可反向撤销** |
| `F11` / `F12` | 不拦截 | F11 仍为全屏切换；F12 交原逻辑 |

> 鼠标滚轮调笔刷的函数 `GmDevMapOnWheel` 当前没有挂到 WndProc，实际请用 `[` `]`。

模式相关操作：

| 模式 | 鼠标 | 键盘 |
|---|---|---|
| 属性 | 左键拖动涂（叠加当前层）、右键拖动擦（清除当前层）；单点也会形成一个格子的拖拽矩形 | `1–5` 选层、`[` `]` 调笔刷 |
| 地块 | 右键吸取源格；已有源格时左键拖动 stamp；右键可随时改吸源格 | `Tab` 进入、`[` `]` 调笔刷 |
| 物件 | 左键点选视觉物件；右键把选中物件移到光标格中心 | `C` 复制选中物件到光标格中心；`Delete` 删除选中物件 |
| 传送点 | 左键点选传送点；右键把选中传送点起点移到光标格 | `N` 在光标新增；`T` 目标预设；`G` 目标=当前图/角色格；`Delete` 删除 |

`Z` / `Shift+Z` / `R` 在任意模式可用；`Z` 等待回执时会被拒绝并提示“请稍候”。

---

## 4. 属性叠加与笔刷

属性层以 32×32 地块为单位叠加；同一格可同时显示多层。5 个**可编辑**图层：

| 键 | 图层 | 叠加样式 | overlay 位（mask） | 语义 |
|---|---|---|---|---|
| `1` | 禁行 | 红斜线 | bit 0 = `1`（`attr_dont`） | 原 TILE 禁行位；客户端寻路 + 服务端 `FreeTile` 路径检查 |
| `2` | 禁攻 | 橙斜线 | bit 3 = `8`（GM no-attack） | 本轮新增 GM 位；`CanBattleArea` 使用 |
| `3` | 禁魔 | 紫交叉 | bit 4 = `16`（GM no-magic） | 本轮新增 GM 位；`FilterStart` / `FilterMagic` 使用 |
| `4` | 原禁战/有害魔法 | 黄横线 | bit 1 = `2`（`attr_no_battle`） | 原 TILE 的禁战/有害魔法位 |
| `5` | 决斗区 | 青竖线 | bit 2 = `4`（`canmatch`） | 原 TILE 的决斗区标记 |

- **左键涂**：拖拽矩形内每格 `cur | mask`（叠加当前层）；**右键擦**：`cur & ~mask`（清除当前层）。松开鼠标时提交一次请求；拖动中显示当前层颜色的范围框，未拖动时显示白色笔刷框。`[` `]` 每次改变 2，因此笔刷实际为 1/3/5/7 格；取矩形外扩 `(N-1)/2`。
- **一行记录完整掩码**：overlay 的 `A <tileIndex> <mask>` 保存该格 **5 位有效掩码**（`tileIndex = y * width + x`），不是“只保存新增层”。所以既能叠加新层，也能清除原有的 `attr_dont` / `attr_no_battle` / `canmatch`。没有 `A` 行的格子回退到基础 `.map` 的 TILE 位。
- **无变化不写**：一次拖拽若没有任何格子的有效掩码变化，服务端返回 `no change`，不写备份也不改 overlay。
- 属性叠加在**所有编辑模式**下都会绘制（方便对照）；物件标记只在物件模式显示，传送点矩形只在传送点模式显示，源格/笔刷预览只在属性或地块模式显示。
- **只读角标**（每格 5×5 小方块，只显示；不参与笔刷，也不会写入 overlay）：
  - 蓝 = `inside`（`attr_inside`）
  - 深浅蓝 = `river`（`attr_river`）
  - 白 = `light`（`attr_light`）
  - 绿 = `event`（`attr_map`）
  - 黄绿 = `skill`（`attr_skill`）
  - 粉 = `magic陷阱`（`attr_magic`）
  - 青绿 = `room`（`attr_room`）
- 只读位来自基础图；地块 stamp 也不会改它们。编辑它们不在 M4a 范围。

---

## 5. 地块 stamp（仅可视字段）

- `Tab` 切到“地块”模式。
- **吸取源格**：右键点击光标格；或在尚无有效源格时，第一次左键点击会先吸取源格（不立即绘制）。源格显示黄色边框并提示“源格 = (x,y)”。源格只能是**当前地图已有图块**，不会新增 `.sou2` 资源。
- **复制**：有源格后左键拖动，把源格的可视字段复制到拖拽覆盖的矩形（含笔刷扩展）。仅在 `[` `]` 调整的范围内复制。
- **只复制可视字段**：`back`、`front`、`empty__1`、`rooftype`、`roof`、`show_roof`、`frontoffset`（即 `TILE` 的 8 字节可视部分）；**目标格的属性位保持目标原值**（包括已有的 `A` 覆盖与只读位），不会被源格覆盖。
- 右键可随时重新吸源格；`Tab` 离开/返回不会丢失源格（除非退出编辑器或切图）。
- 每次有效改动写一行 `T <tileIndex> <16位hex>`（整格 8 字节 TILE 快照：可视字段来自源格，属性位仍为目标格当时的值）到 overlay，并记一份 undo 快照；客户端重同步后下一帧即重绘 `TileMap`。
- 只改服务端/当前 GM 客户端的内存与 overlay；**不写 `.map`，不新增图块资源**。
- 示意（非真实数据）：`T 1235 0123456789abcdef`。

---

## 6. 服务端强制点与属性语义

这是 M4a 最重要的边界：

| 层 | 强制点 | 实际行为 |
|---|---|---|
| 禁行 `attr_dont` | 客户端寻路 + 服务端 `Path.cpp` 的 `FreeTile()` | `FreeTile()` 在入口检查 `TileMap[x][y].attr_dont`，为真即失败；服务端移动/路径校验走这里。客户端路径、鼠标落点、移动判定也读 `attr_dont`。这是原版就有的位，本轮只让它可被 overlay 覆盖。 |
| 禁攻（GM，bit 8） | `OP_Battle.cpp` 的 `CanBattleArea(a, d)` | 攻击者或防御者任一站在涂过的格上即返回 `false`；`a->Race == GUARD` 时跳过该 GM 位检查（守卫不因这个新位被拦）。与原 `attr_no_battle` 独立。`CanBattleArea` 的 4 个调用点为 `FilterNpcAttack`、`FilterAttack` 与两个 `FilterCombat` 重载。 |
| 禁魔（GM，bit 16） | `BattleManager.cpp` 的 `FilterStart()` 与 `FilterMagic()` | 施法者**当前所在格**被涂时拒绝施法，并给施法者 `MK_WARNING, 1, 4` 提示。两处都只检查 `pCaster->MoveSx/MoveSy`，不检查目标格。 |
| 原禁战/有害魔法 `attr_no_battle` | 原版逻辑：非 GUARD 的 `CanBattleArea`；`IsPlaceMagic` 对有害魔法目标格；`Skill.cpp` 偷取技能目标格等 | 本轮不改原语义；overlay 可以设置或清除这一位。 |
| 决斗区 `canmatch` | 原 TILE 位 | 本轮把它纳入叠加显示、可涂/擦并写回 `TileMap`；静态检索服务端只发现 `Map.h`/编辑器读写，未发现玩法消费点，不能把它当作本轮新增的服务端强制规则。 |

补充说明：

- 禁攻/禁魔是 **GM overlay 的运行时掩码**（服务端 `g_noAttack` / `g_noMagic`），不写进 TILE 位，也不影响普通 MapServer 或普通客户端；overlay 的 `A` 行 mask 位 8/16 只是记录编号。
- `CanBattleArea` 的 4 个调用点覆盖经过这些过滤器的战斗入口；绕过 `CanBattleArea` 的伤害路径（脚本、环境伤害等）未逐一核对。实机验证以 QA 结果为准。
- 以上钩子只在 `[GmDev] Enabled=1` 且编辑器已加载 overlay 的 MapServer 生效；普通地图服不加载 overlay，也不检查 GM 位。
- 若希望某个 GM 新位在普通服也生效，需要后续把它落到普通客户端/服务端发布的 `.map` 或 TILE 位方案（本轮未做）。

---

## 7. 视觉 MapObject（仅 `objectoritem == 0`）

- `Tab` 切到“物件”模式，画面会为每个 `objectoritem == 0` 的视觉物件画一个黄色 14×14 标记（选中为红色）；非视觉物件没有标记、也不能选。
- **左键点选**：在点击格中心附近（物件锚点 14px 内）选最近的视觉物件，状态显示 `#index id= x= y= 当前 Mo 总数=`。
- **右键移动**：把已选物件移到光标格中心（写入 `M <index> <worldX> <worldY>`）。
- **`C` 复制**：把已选物件复制一份放到光标格中心（`C <index> <worldX> <worldY>`）；新副本追加到 `Mo[]` 末尾，仍需在 `MAX_MAPOBJECT_`（5000）以内；复制后取消选择。
- **`Delete` 删除**：从 `Mo[]` 移除已选物件（`D <index>`），后面的物件下标前移；删除后取消选择。
- 操作只写入 overlay 的 `O` 行（每条 payload ≤200 字符、最多 256 条）；服务端**只保存不透明文本**，由客户端重同步时按追加顺序从基础 `Mo[]` 重放。因为删除会移动下标，请不要手工编辑 `O` 行。
- **只影响当前 GM 客户端的视觉数组**：不改 `.toi2`，不改服务端碰撞/门/箱/NPC/刷怪/传送，也不会让普通客户端看到变化。服务端门/箱等物件编辑属于后续 **M4a-2**；本轮也不支持凭空创建全新物件类型（只能复制已有可见物件）。
- 退出编辑器后再次按 `F10` 进入该图（或重登后再进 `F10`）时，客户端重新载入基础 `.toi2`，再按 overlay 重放 `O` 行；`Z` / `Shift+Z` 会同步回滚视觉数组。

---

## 8. GM 传送点

GM 传送点是 overlay 里独立的 `W` 记录，**不修改**原版出入口、`.ent`、`event_mapmove`、脚本或 SKB；原版传送仍然保留。

- **左键选择**：点中传送点触发格（含 4px 容差，优先最上层）后状态显示 `已选 #id 触发格 (x,y) WxH -> MAP (tx,ty)`，并把目标栏改成该点的当前目标。
- **`N` 新增**：在光标所在格新增一个 **1×1** 触发格，使用当前“新增/目标”栏的地图名与目标坐标；服务端分配 `id = 当前最大 id + 1`，`name` 为 `warp`。
- **右键移动**：把已选传送点的**起点**移到光标格；`w/h` 与目标保持不变（不能改大小）。
- **`T` 目标预设**：循环 3 个预置目标：`1` `MA-IN` `(216, 65)` → `2` `RENES_C` `(222, 208)` → `3` `BARANTAN` `(410, 176)`。若有选中传送点，会**立即改写该传送点目标**；没有选中时只是设置下一次 `N` 的目标。
- **`G` 当前图/角色格**：目标地图 = 当前地图，目标坐标 = 角色当前所在格（`Hero->x >> 5, Hero->y >> 5`）；有选中传送点则立即改写其目标，否则设置下一次 `N` 的目标。
- **`Delete`**：删除选中传送点。
- 限制：最多 64 个传送点；新增时 `w/h` 1–32（界面固定 1×1），起点必须在当前地图内；目标地图名 1–40 字符，只允许字母、数字、`_`、`-`、`.`；目标坐标 0–4096。
- **触发方式**：MapServer 主循环每轮调用 `gmmap::Tick()`（在 `AdminControlProcess()` 后；主循环等待超时约 100ms）。它遍历在线连接，取服务端 `ch->MoveSx/MoveSy` 当前格；**当当前格与 `g_lastWarpTile` 记录不同且落在某个 W 矩形内**时，记录日志 `GmMap: warp fired cn=... char=... tile=... -> <target> <tx> <ty>` 并调用 `MapMove(cn, target, tx, ty)`；触发后该连接的记录被置为 `-1`。`MapMove` 是入队异步执行，若角色在传送完成前仍停在同一格，后续 Tick 可能再次尝试触发；重叠时按 overlay 中 `W` 行的先后取第一条。连续触发/离开再进入的实际表现以实机 QA 为准。
- **跨图前提**：目标地图必须有已启动并完成目录协商的 MapServer；目标图未启动时 `MapMove` 无法完成。**本轮实机只验证了传送点新增/还原，未踩点实测；跨图传送还需目标 MapServer 在线。**预设只是客户端写死的便捷坐标，不代表目标图在线。

---

## 9. 持久化、备份、还原与审计

### 9.1 overlay 文件

- 路径：`<资源根>\gm-map-overlay\<mapkey>.gm-map.txt`（`<资源根>` = `MapServer.ini` 的 `[network] path`，如 `...\resources`）。
- `<mapkey>`：地图名转小写（字母数字保留，`-`/`_` 归一为 `_`，其他字符忽略）。例：`SCHOLIUM2` → `scholium2.gm-map.txt`；`MA-IN` → `ma_in.gm-map.txt`。
- 文本格式（UTF-8/ASCII，LF；写入为 `.tmp` + `MoveFileEx` 原子替换，读取上限 4 MiB）：

```text
#GMMAP1
A 1234 9
T 1235 0123456789abcdef
W 1 10 20 1 1 MA-IN 216 65 warp
O M 42 320 480
```

  以上为示意。`A <tileIndex> <5位mask>`、`T <tileIndex> <16位hex>`、`W <id> <x> <y> <w> <h> <target> <tx> <ty> <name>`、`O <客户端不透明命令>`。
- 启动加载：`[GmDev] Enabled=1` 时调用 `gmmap::LoadAtStartup(auditDir)`，读 overlay、应用到 `TileMap`，并写日志 `GmMap: loaded overlay map=... size=WxH attrs=... tiles=... warps=... obj=... undo=...`。**未启用 `[GmDev]` 的 MapServer 不会加载 overlay**。
- 编辑后服务端立即更新内存 `TileMap` 并保存 overlay；客户端每次 ACK 后重新 `SYNC` 全量拉取（`V 1` + `M <MapName> <w> <h> <undoCount> <mapKey>` + overlay 行 + `E`，≤2048B 分片），再重读本地基础 `.map` 并重放 overlay。
- 同步/元信息：`V 1`、`M` 行、`#GMMAP1` 头与 `E` 行是文本协议的一部分；`#` 开头行会被忽略。

### 9.2 undo 备份与还原语义

- 路径：`<AuditDir>\gm-map-backups\<mapkey>\undo-00001.txt`、`undo-00002.txt` …
- 每次**有效**修改前，服务端先把“修改前的完整 overlay 文本”写成一份 undo 快照（`PushUndo`），再应用修改、写 overlay。没有变化的操作（`no change`）不写快照。
- 快照按编号递增命名（从目录里已有的最大编号继续）；保留最近约 400 份，超出时丢弃最旧一份。
- **`Z` 还原上次**（`revert last`）：读取最新一份 undo 快照 → 用快照重建内存（重载基础 `.map` + 应用快照）→ 删除该快照 → 写回 overlay。连续按 `Z` 可逐步回退。
- **`Shift+Z` 恢复原始**（`revert all`）：删除该图全部 undo 快照 → 清空 overlay 状态 → 重载基础 `.map` → 写回空 overlay。**不可反向撤销，也不保留历史**；如需保留历史，请先手工备份 AuditDir 下的 undo 目录。
- **没有 redo**：`Z`/`Shift+Z` 只回退，不能前进；撤销后重新编辑会生成新的快照。
- `Z` / `Shift+Z` 是全局操作，在任意编辑模式都会发送；`Shift` 由 `GetKeyState(VK_SHIFT)` 判定。等待回执时按键会被拒绝并提示。
- 无快照时 `revert last` 返回成功并提示 `no undo snapshot`，不改 overlay。

### 9.3 审计 JSONL

- 路径：`<AuditDir>\gm-server-audit-<mapkey>.jsonl`（与 undo 同一 `AuditDir`；如 `audit-m22\gm-server-audit-scholium2.jsonl`）。
- 每次**变更类**请求经 token/HMAC/时间/nonce/GM 校验后，服务端追加一行 JSON（append + flush）：
  `ts`、`audit_seq`、`operator`、`remote`（`127.0.0.1`）、`map`、`mapfile`、`port`、`op`、`target`（角色名）、`args`、`result`（`OK`/`ERR`）、`detail`。
- `op` 值：`MAP_ATTR_PAINT`、`MAP_TILE_PAINT`、`MAP_OBJ_EDIT`、`MAP_WARP_EDIT`、`MAP_REVERT`；HMAC 认证失败会记 `AUTH_FAILED`（`target="-"`）。
- `SYNC` / `PING` 属于只读请求，不写变更审计；每次变更同时写 MapServer 日志 `GmDev: map op ... ok=... audit=...`。
- 审计写失败时 ACK 返回 `AUDIT_FAILED`（不会把该次操作报告为成功）；token 从不进入审计或日志。
- 服务端在每次变更后返回简短消息（如 `attr rect=... changed=N`、`warp added`、`last reverted`），客户端显示在底部状态栏。

---

## 10. 已知限制与未完成项

1. **overlay 未写回普通客户端**：普通客户端（甚至未按 `F10` 进编辑的 GM 客户端）看不到属性/地块/物件/传送点叠加；要让玩家看到需后续发布到普通客户端 `map`/`object` 文件。这是当前最大的范围边界。
2. **服务端门/箱等物件未做**：MapObject 仅视觉、只支持 `objectoritem == 0`；服务端碰撞体、门、箱、NPC、刷怪、传送点结构均不改。后续 **M4a-2** 才考虑服务端门/箱物件。
3. **跨图传送未实测**：GM 传送点触发依赖目标 MapServer 已启动并完成目录协商；本轮隔离环境只有 `SCHOLIUM2`，跨图实测与预设目标的在线性留待后续 QA。同图传送触发尚未实机验证（代码已加自循环保护）。
4. **F10 需 GM ON**：GM 模式 OFF 时按 F10 只会提示开启 GM 模式；GM 壳不可用（未进世界/缺 `gm-dev.txt`/token）时 F10 回到原按键逻辑。F10 装备热键守卫仅在地图编辑激活时生效。
5. **仅 GM 客户端**：编辑器只在 `GM_DEV_BUILD` 中编译；普通 Release 没有 F10 入口、不能发 `14995` 通道，也不会应用 overlay。
6. **未整合**：未接入 RajaGM、AppearanceTool、离线地图编辑器（旧 `DragonRajaMapEditor` 仍仅有源码、未编译）；顶栏 GM 菜单未加入 M4a 项，入口只有 F10。M4b（完整地形/贴图/高度/碰撞）未评估完成。
7. **不广播**：修改不实时广播给其他在线客户端；只有正在编辑的 GM 客户端在每次 ACK 后重同步。另一个 GM 客户端需要自行重进 F10/按 `R` 才能拉到最新 overlay。
8. **属性语义有限**：禁攻只在 `CanBattleArea` 的 4 个调用点生效；禁魔只看施法者当前格；决斗区 `canmatch` 仅覆盖显示/写回，未发现服务端新玩法消费点；`attr_dont` 仍依赖原版客户端寻路和 `FreeTile`。
9. **容量/边界**：地图 ≤ 720×720（`VILLAGE_SIZE`）；overlay 文件读取上限 4 MiB（超大范围涂满可能超过，建议局部编辑）；传送点 ≤64；`O` 行 ≤256 条、每条 ≤200 字符；客户端 `Mo[]` ≤ `MAX_MAPOBJECT_`（5000）；矩形自动裁剪到地图内（越界开始格/目标非法会报错）。
10. **无 redo**；`Shift+Z` 会删除全部 undo 快照；Undo 只保留最近约 400 份。
11. **权限模型**：只有“本地 GM 客户端 + token + GM ON”这一层，没有分角色/分操作员权限；`Operator` 只是审计显示名。请妥善保管 `gm-token.txt`，不要在共享客户端目录放 token。
12. **滚轮未接入**：`GmDevMapOnWheel` 未挂到 WndProc，用 `[` `]`。
13. **MapServer 必须启用 `[GmDev]` 才重放 overlay**；普通服、未启用 GM 命名空间的实例不会应用编辑；overlay 按地图名分文件，不跨图共享。
14. **编辑期间为模态**：大部分键盘按键与鼠标由编辑器接管（F9 面板、F11 全屏除外）；聊天输入、HUD 点击等需先退出编辑。

---

## 11. 常见故障排查

| 现象 | 优先检查 |
|---|---|
| F10 没反应，或仍触发装备切换 | 是否 `GM_DEV_BUILD` 的 `dragonraja-gm.exe`；是否已进入世界；`gm-dev.txt` 是否存在且 `enable_menu=1`、`gm_enabled=1`；`gm-token.txt` 是否 64 位 hex；客户端 `GM_MAP` trace。真实 F10 是系统键（`WM_SYSKEYDOWN`），旧版 72479234 及以前只接 `WM_KEYDOWN` 会出现按 F10 卡一下然后无反应；请用 77965DB3… 或更新的客户端。顶部 GM 菜单也可用「打开/关闭地图编辑（F10）」。 |
| 按 F10 弹出“请先在 GM 面板 (F9) 开启 GM 模式” | F9 切 GM ON；或把 `gm-dev.txt` 的 `gm_mode_default=1`；编辑过程中 GM OFF 会自动退出。 |
| 一直“同步中”，或状态“编辑失败: …” | 看服务端回执：`gm disabled` → `[GmDev] Enabled=1`；`gm not configured`/`token file …` → `TokenFile`；`auth failed` → 两端 token 不一致；`stale timestamp` → 两端时钟相差 >120 秒；`replay` → 重试；`gm mode is off` → GM ON；`map editor not ready` → 服务端未加载好/未启用；`too many warps`/`too many object edits` → 达到上限。 |
| 重启 MapServer 后改动丢了 | 确认 `[GmDev] Enabled=1`；确认 overlay 文件在 `<资源根>\gm-map-overlay\<mapkey>.gm-map.txt`；启动日志有 `GmMap: loaded overlay ... attrs/tiles/warps/obj`；地图名与 `<mapkey>` 对应。 |
| 普通客户端看不到改动 | 预期行为：overlay 未发布到普通客户端，需后续发布流程。 |
| 切换「自绘/原生外观」文字变了但人物不变 | 检查 `gm-client\data\gm_santa_v1.rgba` 与 6 个 `gm_santa_v2_*.rgba` 是否存在；缺资源会加载失败并回落原生外观（本机 gm-client 已补齐）。 |
| 踩传送点没反应 | 是否踩进触发格（角色移动后所在格 `MoveSx/MoveSy`）；目标地图是否已启动并注册；看 MapServer 日志 `GmMap: warp fired`；目标名只能 `[A-Za-z0-9_.-]`。可先离开触发格再走回，排除 `g_lastWarpTile` 同格跳过；若目标在自身触发矩形内会被跳过；同格只触发一次，需离开再进入。 |
| `Z` 后后悔，想恢复 | 无 redo。可从 `<AuditDir>\gm-map-backups\<mapkey>\` 的 undo 快照恢复，或重新编辑；`Shift+Z` 会清空全部 undo 快照，请先备份。 |
| `backup failed` / `overlay write failed` | `AuditDir` 或资源目录不可写、磁盘满、路径被占用；检查目录权限与路径是否存在；这类失败不会把操作报成功。 |
| 服务端日志看什么 | MapServer 日志里的 `GmMap:` 前缀（加载、warp fired、错误）与 `GmDev: map op ...`；审计看 `<AuditDir>\gm-server-audit-<mapkey>.jsonl`。 |

---

## 12. 构建与验证状态

本轮候选构建（工作区外，未随源码提交）：

| 产物 | 路径 | 大小 | SHA256 |
|---|---|---|---|
| GM 客户端 `dragonraja-gm.exe`（最终，含 F10 系统键/顶部菜单/外观与 GM 徽标修复） | `D:\BuildTools\gm-map-build\out\` | 4,470,784 B | `77965DB3E3DF41001DA8B39854422E24D6E2A9508CE19EBB35FE8FF76AF89F44` |
| 服务端 `MapServer.exe`（带本机 ODBC DSN 构建补丁） | `D:\BuildTools\qa-m4a\map-server-build\out\` | 1,687,040 B | `83A15201F9443E2CFA65D4C75F9A542EB8471AB8C6F4367ADCDFFBCE6E2642C6` |

- 以上大小与 SHA256 已在本文成稿时对构建产物复核。
- **本轮实机验证（共享服 `D:\DragonRajaServer`，2026-12-24 23:31–23:36）**：
  - 已将 98 张共享地图的 `MapServer.exe` 升级为 `83A15201…`（1,687,040 B；来源：worktree + 本机未提交 ODBC DSN 补丁 `D:\BuildTools\quick8-test-env\map-odbc-dsn.patch`，在 `D:\BuildTools\qa-m4a\server-src-patched` 构建，不提交该 ODBC 差异），并给 98 份 `MapServer.ini` 追加 `[GmDev]`（Enabled=1 / TokenFile=`D:\DragonRajaGM\gm-client\gm-token.txt` / AuditDir=`D:\DragonRajaGM\audit` / Operator=local-gm / AllowLegacyDebugCmd=0）；旧 exe 备份 `D:\DragonRajaServer\backups\m4a-20261224\MapServer.exe.shared-old`，旧 ini 备份在同目录 `ini\`。只重启 4 张运行图（ma_in/k_sung2/scholium/scholium2），AdminControl 端口 15000/15010/15300/15830。
  - 客户端 `77965DB3…`（4,470,784 B）已部署 `D:\DragonRajaGM\gm-client\dragonraja-gm.exe`；旧 `72479234` 备份 `.72479234-pre-menu.bak`，旧 `2A6E39DB` 备份 `.2A6E39DB-pre-m4a.bak`，F9 面板：**GM 模式自动 ON 成功**（`gm mode=1`，审计 seq #1），**鼠标移到面板上游戏手型光标正常跟随**（修复 `MouseProcess` 在面板消费事件前更新 `g_pointMouseX/Y`）。
  - F10 进入编辑器成功（`GM_MAP editor enter` / `sync complete`），中文 HUD 正常（修复：字面量为 CP936，改按 CP_ACP 解码）；属性模式左键涂 3×3 禁行：overlay 写入 9 条 `A`、审计 `MAP_ATTR_PAINT`、截图红粉斜线；`Z` 撤销 → overlay 空、`MAP_REVERT last`；Tab→地块：右键吸源格 + 拖动：overlay 写入 19 条 `T`、审计 `MAP_TILE_PAINT`；Tab→传送点：光标处 `N` 新增 → `W 1 168 144 1 1 MA-IN 216 65 warp`、`MAP_WARP_EDIT`；`Shift+Z` → `MAP_REVERT all`、overlay 清空。
  - **尚未实机**：MapObject 选择/移动/复制/删除、踩点传送（`MapMove` 触发）、禁攻/禁魔实战拒绝、重进地图/重启持久化、普通客户端发布。QA 子代理在构建部署阶段 transport 失败，这部分留待补测；不写成通过。
  - 其它 review 修复：warp `Tick` 不再把 `g_lastWarpTile` 重置为 -1 且跳过“目标落在自身触发格”的自循环；同图 MapMove 重载用 `g_MapBuildEpoch` 触发 overlay 重放；F10 退出后 500ms DInput 守卫；`KeyboardProc` 编辑态守卫；对象命中改用真实鼠标像素；HUD 区域不落笔；基地图路径改用 `GetCurrentWorkingDirectory()`。
- **第二轮反馈修复（2026-12-25 00:38–00:41）**：
  - **F10 真实键盘无效/卡一下**：根因是真实 F10 走 `WM_SYSKEYDOWN`（系统键），原代码只在 `WM_KEYDOWN` 调 `GmDevMapOnKeyDown`；自动化 SendMessage `WM_KEYDOWN` 所以此前测通。`dragon.cpp` 现对 `WM_SYSKEYDOWN` 的 F10 先路由地图编辑/GM 面板并返回 0，同时吞掉 `WM_SYSKEYUP` 的 F10，避免激活窗口菜单；`EnsureEnter` 现在自动收起 F9 面板。真实按键验证：客户端 trace 出现 `GM_MAP editor enter` / `sync complete`，随后用户实际完成了属性涂改与撤销。
  - **顶部 GM 菜单入口**：`gm_dev_menu.rc` / `resource.h` / `GmDevMenu.cpp` 新增并接线：`打开/关闭地图编辑（F10）`（ID_GM_OPEN_MAP 33045）、`还原上次地图修改（Z）`（ID_GM_MAP_UNDO 33046）、`恢复原始地图（Shift+Z）`（ID_GM_MAP_RESET 33047）、`切换自绘/原生外观`（ID_GM_TOGGLE_VISUAL 33048）；菜单还原在未开编辑时先自动进入并等同步完成后发送，弹出提示与 F10 一致。已确认 4 条菜单字符串编进 exe（UTF-16 资源）。
  - **切换外观不变**：根因是部署目录 `D:\DragonRajaGM\gm-client\data` 缺少 7 个 Santa 资源（`gm_santa_v1.rgba`、`gm_santa_v2_idle/walk/walkB/battle/attack1/attack2.rgba`），`GmDevVisual_Load()` 加载失败后只会回落原生外观。现已从 `D:\Dragonraja\服务端\Client\Debug` 复制到 `gm-client\data`；重启后自绘 Santa 正常显示，`自定义 ↔ 原版` 可切换。部署注意：**只复制 exe 不够，必须同时部署 `data\gm_santa_*.rgba`**。
  - **GM 徽标通用于原版模式**：`GmDevVisual_NamePrefixWidth`/`DrawNamePrefix` 改走独立的 `GmDevVisual_GmBadgeFor()`（自己=GM ON；其他 counselor=1），不再依赖自绘 Santa 开关；原版外观下 `[GM]` 仍显示，并与原生 `[龙族官方]` 并存。注意名称标签沿用原版显示规则（悬停/可见时显示）。
  - 以上客户端改动已提交并推送（待补：原版外观下 `[GM]` 悬停截图、顶部菜单点击的截图级证据；代码路径与资源已核对）。
- 代码实现范围：服务端 overlay/undo/审计/门控/钩子 + 客户端 F10 编辑器/同步/输入/渲染；普通客户端发布、M4a-2 服务端门/箱物件、跨图实测、RajaGM/AppearanceTool/离线编辑器整合不在本轮。

---

## 13. 代码索引

| 位置 | 内容 |
|---|---|
| `服务端/Library/Shared/GmDevMapProtocol.h` | M4a 协议：magic/版本、`GmDevMapOp`、`GmDevMapResult`、5 位属性位、请求/应答头、HMAC 校验与组包 |
| `服务端/Mapserver/HigherLayers/GmMapEditor.cpp/.h` | overlay 加载/解析/保存；`ApplyAttr`/`ApplyTile`/`ApplyObject`/`ApplyWarp`/`ApplyRevert`；`PushUndo`/`ScanUndoFiles`；`Tick()` 传送触发；`IsNoAttack`/`IsNoMagic`/`IsNoWalk` |
| `服务端/Mapserver/AdminControl.cpp` | `GmDevMapHandlePacket`（CMD 14995）；token/HMAC/时间窗/nonce/GM ON 校验；审计 `AppendGmAudit`；启动时 `gmmap::LoadAtStartup` |
| `服务端/Mapserver/HigherLayers/DragonServer.cpp` | `HandleUserCommand` 路由 `CMD_GM_DEV_MAP` |
| `服务端/Mapserver/main.cpp` | 主循环调用 `gmmap::Tick()` |
| `服务端/Mapserver/HigherLayers/OP_Battle.cpp` | `CanBattleArea` 的 GM 禁攻钩子 |
| `服务端/Mapserver/HigherLayers/BattleManager.cpp` | `FilterStart` / `FilterMagic` 的 GM 禁魔钩子 |
| `服务端/Mapserver/HigherLayers/Path.cpp`、`OP_Magic.cpp` | 原 `attr_dont` 禁行/落点检查（未改语义，overlay 覆盖后自然生效） |
| `服务端/Client/Debug/GmDevMap.cpp/.h` | F10 编辑器：overlay 同步/分片、`TileMap`/`Mo[]` 重放、属性/地块/物件/传送点输入与 GDI 叠加、HUD、热键、ACK/超时/重试 |
| `服务端/Client/Debug/dragon.cpp` | WndProc `WM_KEYDOWN` 与 `MouseProcess` 路由到 `GmDevMapOnKeyDown`/`GmDevMapMouse` |
| `服务端/Client/Debug/EditWndMgr.cpp` | 聊天/EDIT 获得焦点时先路由 `GmDevMapOnKeyDown`，再路由 F9 面板 |
| `服务端/Client/Debug/SmallMenu.cpp` | `kein_KeyProc` 的 `GmDevMapActive()` 守卫（F10 装备热键） |
| `服务端/Client/Debug/gameproc.cpp` | `GmDevMapTick()`、`GmDevMapRenderWorld()`、`GmDevMapRenderHud()` 调用点 |
| `服务端/Client/Debug/network.cpp`、`Network2.h` | `CMD_GM_DEV_MAP_ACK` 路由与命令号 |
| `服务端/Client/Debug/GmDevConfig.cpp`、`GmDevSelf.cpp` | `gm-dev.txt`/`gm-token.txt` 读取；GM 会话 ON/OFF 状态；`GmDevSelfCanSend` |
| `tools/gm-client/README.md`、`start-gm-client.cmd`、`gm-launcher.ps1` | GM 客户端隔离启动、token、`gm-dev.txt` 与端口发现（M4a 复用其通道/会话） |

---

## 14. 相关文档

- [GM 圣诞增强版 · 功能图文说明](GM-圣诞增强版-功能图文说明.md)（GM 面板、Token 通道、隔离环境与历史验证）
- [GM 工具与登录器](../tools/gm-client/README.md)
- [CHANGELOG](../CHANGELOG.md)
- [README](../README.md)
