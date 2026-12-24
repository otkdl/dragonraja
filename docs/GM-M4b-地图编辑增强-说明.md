# GM 地图编辑增强（M4b）说明

> 2026-12-25。基于 M4a（F10 游戏内地图编辑）的用户实测反馈：方向键移镜头；带缩略图/中英文名/搜索的物件替换；地面纹理素材绘制；独立刷怪点编辑（怪物/数量/范围/刷新秒 + 全局默认 + 按图定制清单）；顶部菜单入口。原 `.map` / `.toi2` / `.skb` 一律不修改，编辑仍写 overlay + 备份 + 审计。

## 1. 入口与总览

- `F10`（需 GM ON，F9 面板）进入地图编辑；`Tab` 在 6 个模式间循环：
  **属性 → 地块（可视块复制）→ 物件 → 传送点 → 地表纹理 → 刷怪点 → 属性**。
- 顶部 **GM** 菜单（M4b 新增项；旧菜单保留）：
  - `打开/关闭地图编辑（F10）`
  - `物件替换/复制（F10）`（直接进入物件模式）
  - `地表纹理绘制（F10）`（直接进入地表模式）
  - `刷怪点编辑（F10）`（直接进入刷怪模式）
  - `还原上次地图修改（Z）` / `恢复原始地图（Shift+Z）` / `切换自绘/原生外观`
- 退出仍用 `F10` / `Esc`；`Z` 撤销上次、`Shift+Z` 恢复原始、`R` 重新同步。**刷怪模式**的 `Z` / `Shift+Z` / `R` 作用于刷怪 overlay 自己的 undo 栈。
- 方向键（`Shift` 加速）在编辑模式移动镜头（10 / 24 px 每帧），限制在地图边界内；**地面、roof、front 层与物件/人物/属性叠加层一起按同一相机原点平移**（M4b-fix：`MapDisplay` 与 `smallmap_CalcOrder` 在编辑模式改用 `Mapx/Mapy` 像素相机计算 tile 范围，边界外补绘；实机 700ms 右移 120px 截图 `camfix-pan-before/after.png`：地面、树/围栏、帐篷、NPC、属性斜线全部同步移动）；退出时镜头回正到角色居中（`GM_MAP editor exit` 后 mapxy=2432,608 基线）；鼠标拾取/点击使用同一镜头坐标（实机验证）。
- 输入法注意：中文 IME 激活时字母快捷键可能被聊天框/候选窗吞掉（实机复现）；请切到英文输入（Shift / Ctrl+Space）或使用界面按钮。`F10`、`Tab`、方向键、数字不被 IME 影响。M4b 地表/物件/刷怪模式已补鼠标按钮作为回退。

## 2. 地表纹理绘制（MODE_GROUND）

- 按 `E` 或点顶部 `选择纹理 E` 打开素材选择器：**435 个本图已用地表纹理**（SCHOLIUM2 的 `unique back = 435`，恰为 1..435），每项 **64×64 缩略图** + `地表 #N / Ground #N` + `#N · 源包 <MA-IN/K_SUNG2/...> · 本图使用 n 格`；支持输入英文/数字/ID 搜索（不支持中文 IME 输入）、↑↓、PgUp/PgDn、滚轮、单击行/Enter 应用、Esc 取消。
- 选中后左键拖涂（`[` `]` 调 1/3/5/7 笔刷；右键拖不擦除，而是右键**吸取**光标处地表的 `back` id）；只改 **`TILE.back`**，保留 `front`、`roof`、`empty__1`、`rooftype`、`frontoffset`、`show_roof` 与全部属性位。
- 写现有 `gm-map-overlay\<mapkey>.gm-map.txt` 的 **`G <tileIndex> <back>`** 行（与 A/T/W/O 同文件、同 undo 栈；`G` 与 `T` 同时存在时先 T 后 G，即 G 只覆盖 back；之后若 `T` 复制到同格，会清除该格 G）；`Z` 撤销、`Shift+Z` 恢复原始。
- 服务端新 op：`GMDEV_MAP_OP_GROUND=8`，payload `"x0,y0,x1,y1,back"`；`ApplyGround` 只改 `TileMap[x][y].back`，写 overlay + 审计 `MAP_GROUND_PAINT`；`ApplyTile` 对同格清 G；`ApplyAllOverridesToRuntime` 在 T 后应用 G。
- 素材来源：客户端已加载 `Sou[]`（`.sou2` 映射 + 11 个 `.sou` 源包；SCHOLIUM2 1080 个槽、435 个本图已用 back）；本机用离线解码生成 `gm-client\data\gm-thumbs\tile\<id>.bmp` 与 `gm-thumbs\gm-ground-tiles.tsv`（GBK）。**纹理无官方中英文名**（客户端/旧编辑器/DB 均无名称表）；显示为 `地表 #id / Ground #id` + 源包/使用次数，搜索用 id 或英文别名 Ground。旧编辑器（`DragonRajaMapEditor`）也只显示 `#id`。

## 3. 物件选择/替换（MODE_OBJ）

- 现有能力保留：左键选择、右键移动、`C` 复制、`Delete` 删除（`O M/C/D` 行）；M4b 新增：
  - `E` / `Enter` 或 `替换 E` 按钮 → **物件选择器**；
  - `F` 或 `换帧 F` 按钮 → 切换多帧物件的 `curframe`（`O F <idx> <frame>`，固定 `animationType=0` 便于查看不同帧）；
  - 顶部 `替换 E / 换帧 F / 删除 Del / 撤销 Z / 恢复全部 / 重新同步 R` 鼠标按钮。
- 选择器：默认 **`本图已用`**（SCHOLIUM2 实测 232 条 toi2 记录 / 142 个唯一 id，客户端保留 230 个 Mo；按使用次数降序）；`Tab` 或点击切换 **`全部物件`**（3209 个 CSP id；目录 0,2–7 共 5662 个 csp 文件，8 个 id 在 0/5 重叠）。每项 **64×64 缩略图** + **中文 / English 别名** + `#id · 帧数 · WxH`；搜索英文/数字/ID（不支持中文 IME 输入）；单击行/Enter 应用；Esc 取消；支持滚轮/↑↓/PgUp/PgDn/Home/End。
- 替换：`O R <idx> <newId>`（服务端只存不透明行，≤200B；客户端 `ReplayObjectOps` 重放时按当前索引改 `Mo[idx].id`，懒加载新 CSP 并置 `curframe=0`，保留 `offx/offy`；若 `newId` 未加载过则调 `LoadMapObjectCSP`）。`Z` 撤销后重放恢复。
- **关于“旋转”**：实测原版地图物件 `Mo[].dir` 在 `DisplayMapObject / DisplayMapObjectAfter` 中**完全不参与渲染**（只使用 `MoImage[id-1].spr[curframe]`；SCHOLIUM2 的 toi2 dir 全 0；旧外部编辑器里的 Dir 也只是裸字段）。CSP 帧是整张预渲染动画帧（如栅门开/关），不是八方向素材。因此 M4b **没有做“假旋转”**：本轮落地的是 **替换（E）+ 换帧（F）+ 删除 + 移动/复制**；真 90°/任意角度旋转需要新增一个 GM-only 的旋转渲染层（解码 CSP → 绕锚点旋转 → 遮罩原渲染），列为 M4c，不在本轮伪造。
- 名称来源：**物件/纹理没有官方中英文名**（客户端、旧编辑器、DB 都没有名称表；旧编辑器只显示 `Object #id`）。本机为 142 个本图已用物件按缩略图起了**工作别名**（非官方文案，如 `阔叶树 / Broadleaf Tree`、`木栈桥A / Wooden Bridge A`、`草药招牌 / Herb Sign`），其余 3067 个为 `物件 #id / Object #id`；可改 `gm-client\data\gm-objects.tsv`（GBK / tab 分隔：id、中文、English、帧数、宽、高）后重启客户端生效。`gm-client\data\gm-thumbs\obj\<id>.bmp` 为 3209 个 64×64 缩略图。

## 4. 刷怪点编辑（MODE_SPAWN）

### 4.1 游戏数据与语义（调研结论）

- `resources/map/<MAP>.skb` 40B/条；`skillno==6` 是 NPC 生成点；`LoadSkillMapTable` 调 `NPCGeneratePosition(type_Num, x, y, probability, tile_Range)`。真实语义：**`type_Num = npcindex`（`NPC_Gen_Ref` 下标 = DB `npc_generation_sp.no`，1..397）、`tile_Range = maxno`（数量，不是范围）、`probability = eventno`**。
- `NPC_AutoCreationProc` 旧逻辑：约每 10s、每点补 1 只；`maxno>1` 才在 ±3 格随机（+ `NPC_AdjustPosition` ±2 搜索可走格）；`maxno<=1` 定点点；`curnpc` 在 `NPC_Create(GT_SKB_FILE)` ++、`RemoveNPCList` --。SCHOLIUM2 的 326 个点 `tile_Range` 全为 1（定点、1 只）。
- SCHOLIUM2 = 180×180；**326 点 = 266 可编辑野生怪 + 60 受保护**：牛 30×100、羊 53×94、鼠 2×39、鸡 28×33；受保护 = 守卫 18/19/20 ×24 + 假人 92/94/95 ×16 + 功能/事件 NPC（71–80、22、56）×20。`hunt_info` 800 只有 place(115,85)、`hunt_monster_info` 0 条；`event_monster` 无 5830；`event_npc` 一行已过期 → 农场动物全部来自 SKB，hunt/event 不参与。
- 怪物模板目录来自 DB **`npc_generation_sp`（397 行、no 1..397、UTF-8）**：`Name` 是英文模板名；`han_name` 是**韩文**；`SprNO` 121 个去重（仅外观，不是目录键）；`LvMin..LvMax` 为等级范围（`NPC_Create` 实际随机取等级；6 行 LvMin>LvMax 原样保留）。M4b 选怪器使用本地生成 `gm-client\data\gm-monsters.tsv`（GBK；397 行 no/中文/英文/等级/kind；**中文名为工作翻译**，非官方中文文案；monster 293、npc 104；含狂暴 97 / 附魔 64 / 首领 13 等；298–300 源数据为 null → `狂暴·未知怪物`）。选择器只列 **293 个可刷怪模板**，每行显示 `Lv.min-max · 模板 #no · 怪物`。
- 允许刷怪模板 = `NpcRace∈{5,6,8,9} ∧ AppearType==0 ∧ 非保护 npcindex`；保护点只读（服务端拒绝修改），不触碰 GT_HUNT/GT_EVENT/GT_SCRIPT/GT_SKILL 等非 SKB 来源。

### 4.2 设计：全局默认 + 按地图定制

- **全局文件**：`<资源根>\gm-spawn-overlay\_spawn-global.gm-spawn.txt`（`enabled`、`default_count`、`default_range`、`default_respawn`、`max_count`、`max_range`、`max_total_alive`；默认 `1 1 0 60 20 10 480`）。`enabled=0` 表示**不应用 GM 刷怪 overlay**（原 SKB 刷怪仍照旧），不是关闭原版刷怪。全局文件由各 MapServer 启动时读取；改全局后当前图立即重算，其他图重启/重载后生效。
- **按图 overlay**：`<资源根>\gm-spawn-overlay\<mapkey>.gm-spawn.txt`（`#GMSPAWN1`）：
  - `S B <idx> [npc=N] [x=..] [y=..] [count=N] [range=R] [respawn=S]`：覆盖一个可编辑 base 点（只写有变更的字段）；
  - `S D <idx>`：禁用 base 点；
  - `S A <id> <npc> <x> <y> count=N range=R respawn=S enabled=0|1`：新增自定义点；
  - `S N <nextId>`：下一个自定义 id（初始 100001）。
- **点 id**：base 点 = 0..baseCount-1（SKB 中 skillno==6 的 0-based 顺序）；自定义点 ≥100001（删除不复用）。
- **清单**：刷怪面板列出**当前地图全部 326+ 点**（滚轮/▲▼/↑↓；`#id 名称 (x,y) x数量 r范围 [经典]` + 状态 `默认/已定制/新增/已禁用`；只读点灰色）；顶部显示 `本图 N · 可编辑 M · 定制 K`，每点直接记录是否被定制（`edited`）及 `origin`（base/新增）、`editable`；当前地图已定制 N 点。**跨地图的“已定制地图总清单”未做**（全局设置里仅说明当前图；可按 overlay 文件自行查看）；全局默认值 + 本图清单已覆盖用户要求的“全局 + 当前图是否被定制”。
- **全局设置弹窗**（`G` 或 `全局设置` 按钮）：切换全局 overlay 开关；`±` 调整默认数量 / 默认范围 / 默认刷新秒；`保存并应用` → `GMDEV_MAP_OP_SPAWN_GLOBAL`（`enabled=.. default_count=.. default_range=.. default_respawn=..`，可只给部分字段），写全局文件 + 审计 `MAP_SPAWN_GLOBAL`；`取消`。修改 `enabled` 会清/重建本图 overlay 活体；默认值只影响之后未显式字段的新增点。max 上限/默认值范围：count 1..20、range 0..10、respawn 5..3600、custom ≤128、base+custom ≤1000、总活体默认 ≤480（只拦增加，下调放行）。
- **刷新频率**：`respawn` 为秒。`respawn=0` 仅表示 base 原始“经典”时序（旧死亡→尸体→移除→约 10–15s 补位；SCHOLIUM2 动物约 125–135s 一轮）；修改任何自定义/覆盖点后默认 respawn=60。`respawn>0` 时在 `OnNpcKilled` 里把 `deadcount=2`（约 5s 后移除）并记 `due=kill_ms+respawn_sec*1000`，`gmspawn::Tick` 到点补位；`respawn=0` 走旧时序。UI `±` 步进 15s（0→+ 先 60；最小 5、最大 3600）。
- **范围**：`range` 为半径（格，0..10），新点/覆盖点在 `[x-range, x+range] × [y-range, y+range]` 内找 `FreeTile` 位置（夹在地图边界内）；旧未改点仍按原 ±3 规则。`count` 为目标活体数量（1..20）；修改后清该点旧 GT_SKB_FILE 活体并按新参数立即补位；`A` 新增点也立即补位。
- **修改即生效**：`base/baseoff/baseon/basereset/add/set/disable/enable/del/revert last|all` 均先 `PushUndo`（`<AuditDir>\gm-spawn-backups\<mapkey>\undo-*.txt`，最多 400）→ 写 overlay → 应用/重建；`revert all` 清空全部覆盖/新增与 undo，恢复 SKB 原样。审计写既有 `gm-server-audit-<mapkey>.jsonl`，op `MAP_SPAWN_EDIT` / `MAP_SPAWN_GLOBAL`（读 sync 不审计）。
- **运行**：`gmspawn::LoadAtStartup(auditDir)` 在 `LoadSkillMapTable`（SKB）之后、`gmmap::LoadAtStartup` 之后；受控点使用 `NPCgeneratePosition[baseCount..]` 稳定槽，旧 `NPC_AutoCreationProc` 跳过受管槽，`gmspawn::Tick()` 由 `NPC_AutoCreate()` 每约 600ms 调用；`RemoveNPCList` 回 `OnGenerationRemoved`，`killCharacter` 回 `OnNpcKilled`。原 `.skb`、DB 不改；未启用/无 overlay 时零影响。
- **协议**：沿用 `CMD_GM_DEV_MAP=14995` / ACK 14996（token/HMAC/ts±120/nonce/角色/GM ON）。`SPAWN=9`（mutation 文本）、`SPAWN_SYNC=10`（分片读，seq=offset，ACK total/dataLen）、`SPAWN_GLOBAL=11`（全局设置）。`SPAWN_SYNC` 体：`V 1` / `G enabled defCount defRange defRespawn maxCount maxRange maxTotal` / `C baseCount customCount nextId` / 每点 `P id npc x y count range respawn enabled editable origin edited`（有效值，覆盖后）/ `E`。保护点也返回（editable=0）用于显示。
- 顶部说明“共 326 个 SKB 生成点”是基线数（266 可编辑 + 60 只读）；新增 custom 后以右侧面板“本图 N 点 / 清单”与状态栏为准。
- **UI 操作**：`Tab` 切到刷怪点（或顶部菜单/按钮）；地图彩色标记 + 右侧面板；单击标记或清单行选择（再次点已选中的点可取消）；`E` 或 `更换 E` 选怪；`A` 在光标处新增（先选好怪物模板；默认牛 #30）；`X` 启停；`Delete` 还原 base / 删除 custom；`+/-` 改数量/范围/刷新；`Z`、`Shift+Z`、`R`；`G` 全局设置。标记颜色：绿=默认野生怪、橙=已定制、青=新增、灰=只读、红=已选；另有 `+ 新增`、`全局设置`、`撤销`、`同步`、`▲▼` 鼠标按钮。

## 5. 构建与部署（2026-12-25 01:2x）

| 产物 | 路径 | 大小 | SHA256 |
|---|---|---|---|
| 客户端 `dragonraja-gm.exe`（M4b 最终） | `D:\BuildTools\gm-map-build\out\` | 4,525,056 B | `0EDDB9C24E914A1063F8BEBB06B9CD110E00F52EFF2B75ADA71AED74008BB766` |
| 服务端 `MapServer.exe`（M4b + 本机 ODBC DSN 补丁） | `D:\BuildTools\m4b-spawn-build\out-root\out\` | 1,750,528 B | `FBC1D30EF7BDDB95590FC3F85DB65BDEB94F5B0977A0F10A2F0ACBBA1F9E6447` |

- 服务端源码 = `D:\Dragonraja-worktrees\gm-map-editor` 当前 M4b 改动 + 本机未提交 `D:\BuildTools\quick8-test-env\map-odbc-dsn.patch`（ODBC DSN 分支）；构建副本 `D:\BuildTools\m4b-spawn-build\src`；不改 worktree 的 ODBC 文件。客户端源码 = worktree 当前改动（无 /utf-8；GmDevMap.cpp 保持 UTF-8 BOM）。
- 客户端运行数据（不进仓库，需随部署拷贝；`gm-client\data`）：
  - `gm-monsters.tsv`（GBK；397 行；来源 DB `npc_generation_sp` + 工作中文别名）；
  - `gm-objects.tsv`（GBK；3209 行；142 个本图已用物件别名来自 `D:\BuildTools\m4b-research\aliases\object_aliases.tsv`，其余通用 `#id`）；
  - `gm-thumbs\obj\<id>.bmp`（3209 个 64×64；CSP frame0 解码/裁切）；
  - `gm-thumbs\tile\<id>.bmp`（435 个 64×64；`.sou2/.sou` back 图解码）与 `gm-thumbs\gm-ground-tiles.tsv`（GBK；id/中文/英文/使用次数/源包/tile）；
  - 缺 catalog 时 picker 会提示检查 `gm-client\data`。
- 隔离环境：`D:\BuildTools\quick8-test-env`（Map 5400/Admin 15400，MySQL 13306、Proxy 3300、RajaDB 4200、Agent 7200/7201）；`gm-spawn-overlay` 位于 `server\resources`，`audit` 位于 `audit-m22`。
- 共享环境部署：按 M4a 相同方式替换 98 张图 `MapServer.exe`（运行中 4 张重启）；保留 98 份 `MapServer.ini` 的 `[GmDev]`；刷怪 overlay 自动在 `D:\DragonRajaServer\resources\gm-spawn-overlay`；旧 exe/ini 备份在 `D:\DragonRajaServer\backups\m4a-20261224`（M4b 部署备份另记）。客户端 exe 替换 `D:\DragonRajaGM\gm-client\dragonraja-gm.exe`（旧 77965DB3 已备份）。

## 6. 实机验证（隔离服；详见 QA 报告/截图）

- 相机：方向键/Shift 移镜头、边缘 clamp、退出回正、光标拾取一致（QA `REPORT-m4a-camera-pan.md`，pan-*.png）。
- 地表：435 项选择器、64×64 缩略图、搜索 id、选 #8 拖涂 3×3 → `G` 9 行 + `MAP_GROUND_PAINT` + 截图地面变化；右键吸取 #175 重涂；`Z` 撤销；详见 QA M4b 报告。
- 刷怪（进行中/以 QA 最终报告为准）：`GmSpawn: loaded base=326 custom=0 overrides=0 globalEnabled=1`；客户端 `spawn sync points=326 editable=266 edited=0`；面板显示 326 点、清单分页、选点详情、换怪/数量/范围/刷新/新增/启停/还原/全局设置按钮；具体 mutation/持久化以 QA 结果与 overlay/audit 为准。
- 物件选择器：实测打开 **141 项**（本图 client `Mo[]` 的 unique id；全 toi2 为 142 类/232 条）、64×64 缩略图、中文/English 别名、`范围: 本图已用`、Esc/关闭（QA `m4b-c06-obj-picker.png`）；**替换/换帧 F/Delete/Z 的实机应用未在 QA 时间窗内闭环**（QA 两次点选坐标未落在真实 marker 中心，无 `O R` audit；非 hit-test 失败证据）。最终客户端已把 marker 改为 18×18 深色外框 + 金色内框（更显眼）；lead 在共享客户端也遇到同样“点偏”后用手算 marker 中心继续验证，但受用户并发操作影响未完成 `O R` 记录，故替换链如实列为待补验（代码：`R idx newId` → `O R` 行 → `ReplayObjectOps`）。
- QA 报告：`D:\BuildTools\qa-m4a\REPORT-m4b.md`；截图 `qa-m4a\screens\m4b-*.png`；快照 `qa-m4a\snapshots\m4b-final\`。
- 刷怪（FBC1 修复后实测）：`GmSpawn: loaded base=326 custom=2 overrides=1 globalEnabled=1`（重启后 custom 保留；曾发现 `S A ... enabled=1` 解析被拒导致 custom 丢失，已修并重编）；客户端 sync 328 点/可编辑 268/已定制 3；base #5 换为 Rat、count 2→3、range 1→2、respawn 60、baseoff/baseon；新增 custom 100001/100002（Rat，x84/85,y119/123，count2 range1 respawn60）且世界实际刷出；`del`；`revert last`/`all`；全局保存（default_count=2,default_range=1,default_respawn=60）；审计 `MAP_SPAWN_EDIT`/`MAP_SPAWN_GLOBAL`、`gm-spawn-overlay\\scholium2.gm-spawn.txt` 与 `_spawn-global.gm-spawn.txt` 均核对；详见 QA 报告/截图（m4b-*.png）。
- **尚未实测/限制**：物件 `O R` 替换/换帧/Delete/Z 链（picker/缩略图/别名已验，替换动作待补验）；真 90° 物件旋转（见 §3；M4c）；跨地图“已定制地图清单”；中文 IME 直接输入搜索（用英文/数字/ID 或鼠标）；文字/物件/怪物的官方中文名（当前为工作别名）；旧 hunt/event 刷怪不改；全库 94 图 16281 点只对已启动并加载的图生效；重启后 spawn overlay 持久化需 QA 实测；全局改动在其他图需重启/重载。

## 7. 关键文件

- 客户端：`服务端/Client/Debug/GmDevMap.cpp/.h`（picker、ground、spawn UI/sync、camera pan、菜单模式入口）；`dragon.cpp`（WM_SYSKEYDOWN F10、WM_MOUSEWHEEL）；`GmDevMenu.cpp` / `gm_dev_menu.rc` / `resource.h`（顶部菜单）；`gameproc.cpp`（Mapx/Mapy 后 ApplyCamera）；`GmDevVisual.cpp`（[GM] 徽标）；`map.cpp/.h`（g_MapBuildEpoch）。
- 服务端：`服务端/Mapserver/HigherLayers/GmMapEditor.cpp/.h`（G ground op/overlay）；`GmSpawnEditor.cpp/.h`（spawn overlay/undo/global/runtime）；`AdminControl.cpp`（ops/audit/load）；`NPC_pattern.cpp`、`Npclist.cpp`、`OP_Battle.cpp`（运行时钩子）；`MapServer.vcxproj`；`Library/Shared/GmDevMapProtocol.h`。
- 构建/数据：`D:\BuildTools\m4b-research\spawn-design.md`、`assets-ui-design.md`、`aliases\`；`D:\BuildTools\m4b-spawn-build\build.ps1`；`D:\Dragonraja\tools\gm-client\build-gm.ps1`。
- 相关：[M4a 游戏内地图编辑说明](./GM-M4a-游戏内地图编辑-说明.md)。

## 8. 已知限制与后续（M4c 候选）

1. 真物件旋转（任意/90°）：需 GM-only 旋转渲染层 + 隐藏原绘制；当前仅替换/换帧/删除/移动/复制；不伪造。
2. 跨地图已定制刷怪清单（全局面板只看当前图；可加 `M map customCount` 行）；全局默认热重载（其他图）。
3. 中文 IME 直接搜索/letter hotkeys：当前用英文/数字/ID 或鼠标按钮；后续可在编辑模式临时切英文/禁用 IME 并在退出恢复。
4. 官方中文素材名：DB 仅韩文+英文；当前为工作翻译别名；可在 TSV 中人工改名。
5. 刷怪范围/时机对旧尸体/隐藏时序的影响、Boss/守卫/假人保护规则、总活体上限（480）与 500 槽 NPCList 的边界，需要更多实机压力与重启验证。
6. 普通客户端仍看不到 M4a/M4b overlay 的地图/物件更改；spawn overlay 只在启用 `[GmDev]` 的 GM MapServer 生效。M4b 不替代 NPC 任务编辑器/离线编辑器/RajaGM。
