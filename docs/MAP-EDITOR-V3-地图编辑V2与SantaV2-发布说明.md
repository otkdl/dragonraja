# MAP-EDITOR-V3 地图编辑 V2 × Santa V2 — 发布说明（2026-12-26）

- **发布结论**：已合入 `main` 并推送 `otkdl/dragonraja`；共享已部署；最终独立 QA-111 **通过（合并版核心实机，非阻断）**。
- **代码合并 HEAD**：`cff339500af3636280d8efe87213be897c157353`（`merge: integrate feature/map-editor-v3 (2695263) into main`；父提交 `0ae6ae1e27b2f194733a15ff2704514bd4e31551` × `2695263b32c29d62d3d344ab4c3e24eebb701ac3`）；集成分支 `feature/map-editor-v3`（worktree `D:\Dragonraja-worktrees\map-editor-v3`，clean）。随后仅追加本文档收尾 commit，最终 `main` HEAD 见 `D:\DragonRajaGM\docs\主控Handoff-2026-12-25-新需求批次.md` §7 与 `git rev-parse main`。
- **合并说明**：`main` 在共同基线 `aaca9f3` 后已有 2 个文档提交（`4b939e6` MAP-OBJ-FINAL 收尾、`0ae6ae1` README 日期），无法 fast-forward；以 `--no-ff -X ours` 合并，唯一冲突为 `README.md` 文档段（main 既有发布段 vs 分支“待 QA/集成”的 V2 草稿段），保留 main 段、草稿由本次正式发布说明取代；代码与资产逐字来自 `2695263`，未改代码，未发生代码/资产冲突。
- **最终 QA 报告**：`D:\BuildTools\qa-batch\REPORT-map-editor-v3.md`（QA-111；通过，非阻断；证据 `D:\BuildTools\map-editor-v3-qa\`，副本 `D:\BuildTools\qa-batch\qa-map-editor-v3\`）；前序 `REPORT-map-editor-v2.md`、`REPORT-santa-v2.md`。
- **部署/回滚记录**：`D:\DragonRajaGM\docs\MAP-EDITOR-V3-DEPLOY.md`（顶部 §0 收尾）；集成/部署冒烟证据 `D:\BuildTools\map-editor-v3-deploy\`；本次收尾只读基线 `D:\BuildTools\release-merge-v3\`。

## 1. 提交范围

| 提交 | 内容 |
|---|---|
| `b25ac01` | 地图编辑 V2：地块笔刷左面板多选随机、镜头速度滑杆、传送点编辑面板、移除地表纹理 UI（保留旧 `G` 兼容） |
| `5fdecc2` | 面板搜索/传送输入取得键盘焦点（脱离聊天 EDIT）；HUD 点击后恢复 Tab/Z |
| `22f8787` | 分支 README 草稿（未带入 main，由本发布说明取代） |
| `c0d028a` | P0 键盘归属：编辑激活时 `Z` 不再泄漏 AutoPlay，保留 Z/Tab/输入焦点 |
| `5e994e3` | P0 传送点：W 同步行按 10 字段解析（`sscanf` 返回 9 的漏解析修复） |
| `a574a49` | Santa V2：拐杖糖握持/战斗动作/8 向脚底锚点统一 + `character-template-generation` Skill/工具包 |
| `df4fa0e` / `01c9cb3` / `acee895` | Santa V2 报告/证据、报告 SHA 回填、clean HEAD 重建 exe 与 build-info |
| `2695263` | 合并 `acee895` 到 `map-editor-v3`（无冲突）—— 已部署并通过 QA 的集成 HEAD |
| `cff3395` | 合入 `main`；之后仅追加文档收尾 commit |

涉及源码：`服务端/Client/Debug/GmDevMap.cpp`、`GmDevMenu.cpp`、`GmDevVisual.cpp`、`SmallMenu.cpp`、`gm_dev_menu.rc`、`服务端/Library/Shared/GmDevMapProtocol.h`、`服务端/Mapserver/HigherLayers/GmMapEditor.cpp`，Santa 3 个 combat raw，以及 `docs/santa-v2/**` 报告/证据/脚本。未改 DB/INI。

## 2. 用户可见变化

### 2.1 F10 地图编辑 V2

- **地块笔刷库常驻左面板**：1280×720 左上 x=20..385、y=150..600；顶部搜索框（英文/数字/ID，如 `back 8`、`#123`）、全部/地面/前景/屋顶/复合 5 个分类按钮（带图标、数量、选中态）、4 列 64px 缩略图网格（分类色条、已选序号徽章、`#id`，滚轮/滚动条/上下/PgUp/PgDn/Home/End）、状态行 `已选 N/8 + 清空`。单击缩略图多选（最多 8）：单选=固定笔刷；多选=落笔时每个目标格从已选中随机抽一个（server `ApplyTile` 可选第 8 段调色板，同一 undo 快照，整笔一次 `Z` 可撤销）；右键吸取保留并同步选择；`E/B` = 搜索聚焦/收起/展开。原 8166 项 `gm-tilebrush.tsv` 与搜索/分类数据不变。
- **镜头速度滑杆**：HUD 标题行右侧（x≈836..1260）`镜头速度` 轨道 8..32 px/帧，默认 10，显示当前值与 `Shift` 值；点击/拖动即时生效；`Shift` 保留 2.4×（10→24）；各模式共用，HUD 区内不穿透绘制。
- **传送点编辑面板**：右侧 858..1272 × 128..668，列出当前地图全部 overlay `W` 行（基础 `.map` 无传送点表，故无 base 行）；选中后可编辑目标地图/目标 X/目标 Y/名称（兼作类型标签），支持 +/- 步进、预设 `T`、当前图 `G`、应用修改、取消、定位、删除、`A/N` 光标新增 1×1、撤销/恢复全部/重同步；非法字符/空值/超范围红色提示且不发送。写 overlay `W` + audit；新增服务端命令 `set <id> <map> <tx> <ty> <name>`（一次 undo）。修复 W 同步行 `sscanf` 字段数（`5e994e3`）与编辑时键盘归属 P0（`c0d028a`/`5fdecc2`）。
- **移除地表纹理模块 UI**：`Tab` 改为 5 模式（属性→地块→物件→传送点→刷怪点；`MODE_SPAWN` 下标 4）；顶部 GM 菜单删除“地表纹理绘制”项、`ID_GM_MAP_GROUND` 不再分发；旧 `G` 行解析/应用、`ApplyGround` 服务端能力、旧 overlay 与 legacy `PK_TILE` 代码保留（不删数据、不改旧图）。原因：整块 TILE（back+front+roof）已严格覆盖仅 back 的地表纹理。

### 2.2 Santa V2（握持 / 动作 / 8 向站位 / 角色模板 Skill）

- **握持**：合成顺序改为 `身体→拐杖→头部还原→手套盖杖`（低扫为 `身体→拐杖→手套盖杖`）；握点 = 持械手套中心随姿态变换后的坐标，适配只围绕握点缩放、绝不平移握点；battle/attack1 拐杖在头/帽后（不穿脸）、从手套中伸出。24/24 格握手盖杖、脸/帽改动 0 px、grip 偏移 0。
- **战斗动作**：以脚踝为支点做姿态变换（靴子逐字节不动）并重新设计武器动作——battle 举杖待机（钩过帽顶、底端离地 35–42px、轻前倾）；attack1 高举/蓄力（钩高过帽 22–35px、斜跨头顶、后仰 4–14px、拔高 3%）；attack2 低位横劈/下劈（钩贴近靴前地面 0–9px、下蹲 7%、向挥击方向倾 13px）。24/24 格姿态判定通过。
- **8 向站位**：`GmDevVisual.cpp` 新增 `ComputeIdleAnchors()`，锚点 = 每向 idle 脚底中心（最低 14% 带两只靴子 x 范围中点）；6 状态统一 `drawH=65*bboxH/idleBBoxH[dir]`、`anchorFrac=(idleFootCx-bboxLeft)/bboxW`，影子按 idle 身体宽；48 格重算水平误差 max 0.50px、极差 1.00px（容差 |x|≤1.0px），垂直静态 0px、步态 bob 1px。
- **角色模板生成 Skill**：`character-template-generation` 已注册（`C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`，可 `skill` 加载）；工具包 `D:\DragonRajaGM\tools\character-template\`（生成/校验/拼图/模板/README）；仓库副本 `docs/santa-v2/scripts/`、`docs/santa-v2/scripts/templates/santa.json`。本次 Santa 素材即由该管线一条命令生成（生成 10.8s、校验 281 PASS / 0 FAIL）。Skill 覆盖 8 向 × 6 状态模板、握持/锚点/不穿脸硬规则、自动校验与常见失败修复。

## 3. 共享部署与备份（只读核对，已部署）

| 对象 | 当前共享值 | 旧值 / 回滚备份 |
|---|---|---|
| GM 客户端 exe | **`E911CC4F73095CE1731DB88EA3A2EB2DB53C290E7F174479C266633F461D9F9C`**（4,587,008 B），`D:\DragonRajaGM\gm-client\dragonraja-gm.exe` | `C3DBCB8D…`（4,557,824 B），`dragonraja-gm.exe.C3DBCB8D-v3pre.bak` |
| Santa battle raw | **`BE0DCB010A3D0061F2B6336ECD50A80CE4B7A240CEB6CE42DFC773C208983AFB`** | `280FA0CF…`，`D:\DragonRajaServer\backups\batch-20261225\gm-client-data-pre-v3\gm_santa_v2_battle.rgba` |
| Santa attack1 raw | **`650ED5CFFD30FD5260D8CA2EA95B9DD340FEF15871C645FB826C227A7E9895A0`** | `8E9E6E65…`，同目录 `gm_santa_v2_attack1.rgba` |
| Santa attack2 raw | **`7B8EE784B4F6EFA424B9D35A0AAB8739FB6CFAA4AA61B8450C01E504419F7666`** | `5F3E4B03…`，同目录 `gm_santa_v2_attack2.rgba` |
| Santa idle/walk/walkB | `BD870192…` / `938A854A…` / `395B130E…`（**未替换、未变**） | 同目录另存 6 个文件 |
| 98 图 MapServer（ODBC） | **`4A2E216D4A4D0C88F1382D33DFDDC2A042C30FC15ED9CD3119294055F6A3A7C5`**（1,756,672 B），98/98 唯一 hash，4 运行图已重启 | `FDC35935…`（1,754,624 B），`MapServer.exe.FDC35935-v3pre.bak`（单份代表 98 图） |
| overlay `scholium2.gm-map.txt` | **`7741DC51B172609E135CFBEF7C8C44A617600B4CAAD36133C32DFFF1012E7C0D`**，601 B（基线；含 4 条历史 `O` 行） | `map-editor-v3-deploy\evidence\overlay-before.txt`（逐字节相同） |
| audit `gm-server-audit-scholium2.jsonl` | `2936CBBC…C0279`，25,819 B / 97 行（82 基线 + 15 冒烟全 OK；QA-111 未触碰） | `map-editor-v3-deploy\evidence\audit-before.jsonl`（82 行） |

- 共享 4 运行图 PID（收尾只读核对）：ma_in **175444**、k_sung2 **207392**、scholium **294812**、scholium2 **301420**；共享客户端 PID **301624** 仍在世界运行（未关闭/未操作）。
- 未动：`idle/walk/walkB`、其它 data 资源、`gm-dev.txt`/`gm-token.txt`/笔刷库、真实 DB、INI、用户脏 ODBC 文件；未重部署/未重启服务。
- 隔离 quick8（5400/15400）为 QA 测试环境，PID 302660，非共享；本次不动。

## 4. QA 与残余（非阻断）

最终独立 QA（QA-111，`REPORT-map-editor-v3.md`）判定 **通过（合并版核心实机），无阻断**；只读核对共享 exe/98 图/Santa 3 raw/旧备份/4 运行图/overlay/audit/worktree 一致，PID 301624 未动。QA-only 副本 + 隔离 quick8 实测：

- F10 地块左面板 8166 项/5 分类、多选 3 随机拖涂（`palette=3`、30 格/笔、整笔一条 audit/undo）→ `Z`×2 整笔撤销且无 AutoPlay → `Shift+Z` → `R`；
- 传送点 `A` 新增 → 改 4 字段应用写 `W`/audit → `R` → 删 → `Z` → `Shift+Z`；Tab 5 模式回环、全程无地表纹理入口；
- 物件 picker/新增真实 CSP/8 图标面板/`F` 换帧/`Z`/`Shift+Z`；**`F` 后 `objs` 5→6 已澄清 = overlay 中 `O` 命令行数 +1（`F` 追加 `O F id frame`），非多出对象**（始终 1 柜、换帧可见、可撤销）；
- Santa 和平↔战斗切换与 8 向握杖 spot 正常。

残余 / 本轮未独立复测（均非阻断）：

1. **Santa 攻击动作**：attack1/attack2 实机未触发（仅资产 hash=源 + 候选级 QA 报告与模板校验）；8 向/战斗为静态单帧，未逐帧量测切换瞬间脚底锚点/跳动。
2. **传送实走**：未踩 1×1 触发格验证实际 MapMove→MA-IN；仅编辑/audit/持久化/重载/撤销；非法输入、取消回填、N/按钮新增沿用前序 v2 QA。
3. **旧 G 语义**：未在合并版重新注入旧 `G` 行并重启重载；引用前序 v2 QA §5.2 的 `ground=1` 证据（合并差异仅 Santa/资产）。
4. **`E` 替换 / `Delete` 删除 / `C` 复制 / 面板图标点击 / 右键移动**：本轮仅验 `A` 新增 + `F` 换帧 + 撤销；其余沿用前序未覆盖或部分覆盖。
5. **镜头 `Shift` 2× 实测**：本轮未按键实测（前序仅界面文案与 8/32/9 档）；四向镜头未在合并版复测。
6. **地块左面板细项**：搜索/分类/滚动/8 上限/右键吸取/按钮沿用前序通过；本轮重验 8166/分类计数/多选 3/拖涂/撤销；搜索计数徽标仍显示 8166 为前序已知观察项。
7. **UI 裁切（既有非阻断）**：传送点右面板右缘帮助/提示文字在 1280 宽下于 x≈1272 被窗口右缘截断；核心字段/按钮可操作，非合并引入。
8. **中文 IME**：全程英文 US 布局；中文布局吞 Z/A/N 等字母的既有平台残余未独立复测。
9. **其它**：ma_in/k_sung2/scholium 未登录/未操作（仅只读 hash+进程+日志）；DB/Agent/MockProxy/MySQL 未动；1280×720 以外分辨率/F11/断线/并发 GM 未测；悬停 Lv/倍率 UI 未复测（前序已验）。
10. **连续 `F` 换帧**：每次追加一条 `O F` 行，undo 可撤；长期频繁换帧不撤销会累积 overlay 行数（当前无上限/损坏，建议观察）。

## 5. 关联文档

- 最终 QA：`D:\BuildTools\qa-batch\REPORT-map-editor-v3.md`；前序：`REPORT-map-editor-v2.md`、`REPORT-santa-v2.md`（`D:\BuildTools\qa-batch\`）。
- 部署/回滚：`D:\DragonRajaGM\docs\MAP-EDITOR-V3-DEPLOY.md`；集成部署报告：`D:\DragonRajaGM\docs\MAP-EDITOR-V2报告.md`、`D:\DragonRajaGM\docs\SANTA-V2报告.md`。
- 仓库内 Santa V2 报告/证据：`docs/santa-v2/SANTA-V2报告.md`、`docs/santa-v2/evidence/`、`docs/santa-v2/scripts/`；旧版 `docs/santa-style-all/` 仍保留。
- 角色模板 Skill：`character-template-generation`（`C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`）；工具包 `D:\DragonRajaGM\tools\character-template\`。
