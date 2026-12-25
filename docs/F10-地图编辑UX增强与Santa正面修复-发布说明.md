# F10 地图编辑 UX 增强 / 纵向镜头修复 / Santa 正面修复 — 发布说明（2026-12-25）

- **发布结论**：已合入 `main` 并推送 `otkdl/dragonraja`；共享已部署；最终独立 QA **通过（非阻断）**。
- **新 main HEAD**：`bbb03cad4f73f89ca3e781de0084363202d7f40e`（由 `a9ade05` fast-forward；无冲突、未改行为）。
- **集成分支**：`feature/map-editor-ux-release`（worktree `D:\Dragonraja-worktrees\map-editor-ux-release`，clean，HEAD 同 `bbb03ca`）。
- **QA 报告**：`D:\BuildTools\qa-batch\REPORT-map-ux-final.md`（结论：通过，非阻断）；部署/回滚记录：`D:\DragonRajaGM\docs\MAP-UX-INTEGRATE-DEPLOY.md`。

## 1. 提交范围

| 提交 | 内容 |
|---|---|
| `047ec38` | MAP-UX-1：地块笔刷库（整块 TILE：back+front+roof）与撤销/恢复按钮、模式隔离、物件 `+ 新增物件` 放置（C+B+A） |
| `5b42f0d`、`01f47be`、`29b3cb8` | MSVC UTF-8 BOM、编译修复（PickerDrawThumb 声明/EditorSwitchMode 重命名/去重） |
| `ada1843` | `tools/tilebrush/gen_tilebrush.py` 笔刷库生成器 + `verify_tilebrush.py` 静态校验 |
| `8f1e1e1` | 物件新增 picker 缩略图放大到 80×80、5 行布局 |
| `d01f29f` | picker 键盘/滚轮/滚动条导航修复 |
| `afcd9a6` | F10 纵向移镜头时地面/屋顶/前景跟随 `Mapy` 相机（`map.cpp`、`gameproc.cpp`） |
| `e3b4e15` | Santa 正面（dir0）battle/attack 帧按 idle 身体重建，校准 dir0 战斗 drawH/锚点（`GmDevVisual.cpp` + 3 个 raw） |
| `a4d5998`、`bbb03ca` | 集成合并：纵向修复、Santa 正面合入 UX 分支（无冲突） |

涉及源码：`Client/Debug/GmDevMap.cpp`、`GmDevVisual.cpp`、`gameproc.cpp`、`map.cpp`、`Mapserver/HigherLayers/GmMapEditor.cpp`，以及 `gm_santa_v2_battle/attack1/attack2.rgba`；附 `tools/tilebrush/`、`docs/santa-front-fix/`。

## 2. 用户可见变化

- **F10 地图编辑 UX**：六模式隔离（属性/地块/物件/传送点/地表纹理/刷怪点各自面板与叠加，不串显）；物件模式 `+ 新增物件` → 3209 项 picker（80×80 缩略图、5 行）→ 选中进入放置 → Enter/点击落位 → `Z` 撤销；picker 支持 Up/Down/Home/End/PgUp/PgDn、滚轮、轨道点击、滑块拖动、Tab 全量↔本图已用、搜索与 Esc 取消。
- **地块笔刷库**：地块模式 `E` 打开 8166 项整块 TILE 笔刷库（分类 ground/front/roof/combo、64×64 缩略图、搜索、当前笔刷预览、撤销/恢复按钮）；落笔写 T 第 7 段（整块），旧服务端兼容（忽略未知段、按源格施工）；右键吸取保留。
- **F10 纵向镜头修复**：上下移动镜头时地面/屋顶/前景/属性叠加/物件/NPC/光标格一起跟随，不再“上下不动/标记漂移”；退出回正不变。
- **Santa 正面修复**：正面（dir0）战斗/攻击帧不再由其他方向拼接导致错位，改用 idle 身体重建并校准高度/锚点；其余方向逻辑不变。

## 3. 共享部署与备份（只读核对，已部署）

| 对象 | 当前共享值 | 回滚备份（`D:\DragonRajaServer\backups\batch-20261225\` 或 `gm-client\*.uxpre.bak`） |
|---|---|---|
| GM 客户端 exe | `9E5C35B901249E3F6CEEA76A03E2441A083DD451E48193795E799D4EEB189C5C`（4,550,144 B） | `gm-client\dragonraja-gm.exe.633D4E45-uxpre.bak` = `633D4E45…` |
| 共享 Map exe（98/98 图） | `FDC35935ABB83996E976AAE27E51143239FF9BD3E463460606D47CDB13923BB1`（1,754,624 B，ODBC 版） | `MapServer.exe.3FC20136-uxpre.bak` = `3FC20136…` |
| Santa raw ×3 | battle `A3E94356…` / attack1 `4A7EFC7B…` / attack2 `2E613ABA…` | `gm-client-data-uxpre\` = `BFCE0C1C…` / `8BAE6B7E…` / `1E0D4C19…` |
| 地块笔刷库 | `gm-tilebrush.tsv` 353,262 B `B0964249…`，`brush\*.bmp` 8166 个（纯新增） | 旧客户端不读取，可保留；彻底回滚见部署文档 §10 |

- 未部署的 clean 服务端构建 `2CA2672C…` 仅归档；共享配置需 ODBC 版。
- 共享 overlay 保持 408 B（14:10:47），部署冒烟的 9 格 T 与 1 个 O 已通过 `Z` 撤销并服务端 REVERT，无残留；4 张运行图 ma_in/k_sung2/scholium/scholium2 已重启并核对启动日志。

## 4. QA 与残余（非阻断）

最终独立 QA（task-94）判定 **通过**：roundA 的 F10 上下/左右/Shift 镜头地面与光标同步（±120/±288 px，回位一致）；roundB2 的 picker 80×80/导航/落位/Z 撤销/重进重同步/六模式隔离；roundB1 的 8166 笔刷库/落笔/拖涂/吸取/撤销/恢复；部署完整性（98/98 `FDC3`、exe `9E5C`、Santa 3 raw、8166 brush、5 备份 hash）；LoadEffect 未复现。

残余/未覆盖（均不要求本批回滚，纳入后续常规回归）：

1. 最终版上镜头上下边界 clamp/新露出补绘未由收尾轮重跑（沿用 task-83 边界验收 + 部署冒烟）。
2. T 第 7 段“源格被重涂后笔刷仍稳定”无专门对照（已验证新旧服务端兼容与落笔/撤销）。
3. Santa 正面/8 方向/行走/攻击/影子/免伤/aggro 沿用 task-93；收尾仅复看 idle/battle/peace + F9 切换与资产 hash。
4. Shift+Z“恢复全部”与按钮的最终版 audit 沿用旧构建与部署冒烟（`MAP_REVERT`）。
5. 晚轮 `KEY F10` 注入偶发未生效，相关轮次降级不作为验收证据（证据以 roundA/B1/B2 + 前置报告为准，详见 QA 报告 §2/§9）。
6. 隔离 quick8 overlay 残留 9 格 A（非共享，不影响用户）；仅测 SCHOLIUM2 180×180；1920×1080/F11、中文 IME 搜索、O 行上限压测、长时挂机未覆盖。

## 5. 关联文档

- 最终 QA：`D:\BuildTools\qa-batch\REPORT-map-ux-final.md`；前置 QA：`REPORT-map-ux.md`、`REPORT-map-ux-icon.md`、`REPORT-map-ux-nav.md`、`REPORT-map-pan-y.md`、`REPORT-santa-front.md`。
- 合并部署与回滚：`D:\DragonRajaGM\docs\MAP-UX-INTEGRATE-DEPLOY.md`；证据根：`D:\BuildTools\map-editor-ux-release-deploy\`、`D:\BuildTools\qa-map-ux-final\`。
- Santa 正面修复报告：`docs/santa-front-fix/SANTA-FRONT-FIX报告.md`、`docs/santa-front-fix/DEPLOY.md`。
