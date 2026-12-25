# MAP-OBJ-FINAL 物件真实渲染 / 物件图标面板 / Santa 全向统一 — 发布说明（2026-12-26）

- **发布结论**：已合入 `main` 并推送 `otkdl/dragonraja`；共享已部署；最终独立 QA **通过（非阻断）**。
- **代码合并 HEAD**：`aaca9f391e6ea3efffa1bab8414dae345ae4dc34`（`feature/map-obj-final`，由 `5d298d4` fast-forward；无冲突、未改行为）；随后仅追加本文档收尾 commit，最终 `main` HEAD 见 `D:\DragonRajaGM\docs\主控Handoff-2026-12-25-新需求批次.md` §6 与 `git rev-parse main`。
- **集成分支**：`feature/map-obj-final`（worktree `D:\Dragonraja-worktrees\map-obj-final`，clean，HEAD 同 `aaca9f3`）。
- **最终 QA 报告**：`D:\BuildTools\qa-batch\REPORT-map-obj-final.md`（task-103 续做；结论：通过，非阻断；证据 `D:\BuildTools\qa-batch\screens-map-obj-final\`、`D:\BuildTools\qa-batch\evidence-map-obj-final\`）。
- **部署/回滚记录**：`D:\DragonRajaGM\docs\MAP-OBJ-FINAL-DEPLOY.md`；合并冒烟证据 `D:\BuildTools\map-obj-final-deploy\`。

## 1. 提交范围

| 提交 | 内容 |
|---|---|
| `2605594` | Santa 全 8 方向 × 6 状态（idle/walkA/walkB/battle/attack1/attack2）统一为同一卡通 Santa 画风（`GmDevVisual.cpp` + 3 个 combat raw） |
| `417be42` | Santa 统一报告/证据/脚本（`docs/santa-style-all/**`） |
| `46eabb2` | 物件真实渲染修复：新增视觉物件使用合法 `animationType`/`attr` 与 base 类似动画，`F` 换帧冻结并保留选中（`GmDevMap.cpp`、`object.cpp`） |
| `9ade45b` | 物件点击图标面板：F10 物件模式选中后显示 8 图标浮动面板（`GmDevMap.cpp`） |
| `aaca9f3` | 合并 `fix/santa-style` 到 `feature/map-obj-final`（三项功能合成一个最终客户端） |

涉及源码：`Client/Debug/GmDevMap.cpp`、`GmDevVisual.cpp`、`object.cpp`，以及 `gm_santa_v2_battle/attack1/attack2.rgba`；附 `docs/santa-style-all/`。未改服务端代码。

## 2. 用户可见变化

- **物件真实渲染**：F10 物件模式 `+ 新增物件` 落位后显示真实 CSP 精灵（不再是卡槽/占位）；换帧 `F`、替换 `R`、删除 `D`、撤销 `Z`、复制 `C`、右键移动均有对应渲染/选择保持；多帧与不同尺寸素材（如 `#7 颅骨火堆` 10 帧 57×72、`#244 双牌路标`、`#1` 大尺寸）按真实帧显示。
- **物件点击图标面板**：点击已选视觉物件，在其右侧出现 2×4=8 图标浮动面板（新增/替换/删除/换帧/复制/撤销/重做/恢复），悬停有提示；面板按钮点击不穿透为地图选点；空白点击清理选中与面板；面板避开顶栏/底栏并随右缘翻转。
- **Santa 全向统一**：8 方向 × idle/walkA/walkB/battle/attack1/attack2 六状态统一为同一红衣卡通 Santa；战斗/攻击帧与正面对齐，消除旧版写实/拼接混搭；和平↔战斗切换画风一致、无跳变；新 3 个 combat raw 已随客户端部署。

## 3. 共享部署与备份（只读核对，已部署）

| 对象 | 当前共享值 | 回滚备份 |
|---|---|---|
| GM 客户端 exe | `C3DBCB8DF6AD1CDC0DCEC879D4529CCFF02C7B77401137D22909EA3537B27B51`（4,557,824 B） | `D:\DragonRajaGM\gm-client\dragonraja-gm.exe.9E5C35B9-objpanel.bak` = `9E5C35B9…`（4,550,144 B，旧版） |
| Santa battle raw | `280FA0CF322E36FE7566B670CD4FC344D937F940FDF100D69A1FE16E1C55CE4A` | 旧 `A3E94356…`，备份 `D:\DragonRajaServer\backups\batch-20261225\gm-client-data-pre-objfinal\` |
| Santa attack1 raw | `8E9E6E6583E524A470D1E721BB84A6CD39FB3CC3E4263C6BBC1497C5048A5E0C` | 旧 `4A7EFC7B…`，同上 |
| Santa attack2 raw | `5F3E4B036598034010CAF9A5058151B5901153217FB5154FD7DC231082569B58` | 旧 `2E613ABA…`，同上 |
| 98 图 MapServer | `FDC35935ABB83996E976AAE27E51143239FF9BD3E463460606D47CDB13923BB1`（**未变、未重启**） | 无需回滚（本批未改服务端） |

- `idle`/`walk`/`walkB` 未动（hash 同部署前）；未改其它 data 资源、DB、INI；`gm-dev.txt`/`gm-token.txt` 保留。
- 部署为**共享客户端 + 3 个 Santa combat raw**，未动服务端/Map/DB/Agent；构建记录见 `D:\DragonRajaGM\docs\MAP-OBJ-FINAL-DEPLOY.md` §2–§3。
- **共享 overlay 当前非部署基线**：`scholium2.gm-map.txt` 现 601 B / `7741DC51…`（mtime 00:27:46），部署基线为 456 B / `62CC229E…`（含 4 条历史 `O` 行）；差异来自共享 audit seq24–41（外部操作 + 疑似 QA 误点，seq40 与本轮 QA 失败启动时间的点击吻合）。收尾**未擅动**共享/overlay/进程，详见 QA 报告 §6，待 lead 在交付前按需处理。

## 4. QA 与残余（非阻断）

最终独立 QA（task-103）判定 **通过（合并版关键三项实机 + 部署完整性）**：合并版 exe `C3DBCB8D…` 实机物件 `+ 新增物件` → 真实 CSP 渲染、点击图标面板 8 按钮、`F`/`Delete`/`Z`/`E`、面板非穿透/空白清理、Tab 模式隔离、镜头 spot、Santa 和平/战斗/8 向；部署 exe/raw/备份/服务端只读 hash 全部 PASS，无候选阻断缺陷。

残余 / 本轮未独立重跑（均不阻断）：

1. `attack1/attack2` 新 raw 已按 hash 部署，但共享实机未触发普攻挥砍帧（前序 `REPORT-santa-style-all.md` 全矩阵验收）；F9 自绘↔原生、`[GM]`/`[龙族官方]` 并存、免伤/aggro 本轮未重跑（前序覆盖）。
2. 编辑替换落位/复制 `C`/右键移动/恢复全部按钮/右缘翻转引用前序 QA 与 task-102 冒烟；本轮实机覆盖 picker 开启+ESC、`F`、`Delete`、`Z`、重新同步按钮、空白清理。
3. picker 滚轮/搜索键入/范围按钮、地块笔刷库、悬停 Lv、倍率日志/M4b 引用前序报告；920×1080/F11、长挂机、O 256 行上限未覆盖。
4. `E` 打开替换 picker 后按 ESC 取消会一并清除选中与面板（不视为缺陷，供知悉）。
5. 隔离 quick8 已还原 `#GMMAP1` overlay（audit seq210–217 为隔离环境留痕）；共享 overlay 的运行态异常见上节与 QA 报告 §6（4 条历史 O 行之外被外部操作/疑似误点改动，非部署问题）。
6. QA 启动器注意：共享客户端运行时第二实例会被单实例检查拒绝；后续脚本点击前应强制校验目标窗口前台/标题，避免误点落到共享客户端。

## 5. 关联文档

- 最终 QA：`D:\BuildTools\qa-batch\REPORT-map-obj-final.md`；前序：`REPORT-santa-style-all.md`、`REPORT-map-obj-add.md`、`REPORT-map-obj-context-ui.md`（`D:\BuildTools\qa-batch\`）。
- 部署/回滚：`D:\DragonRajaGM\docs\MAP-OBJ-FINAL-DEPLOY.md`；合并前单项报告：`SANTA-STYLE-ALL报告.md`、`MAP-OBJ-ADD-FIX报告.md`、`MAP-OBJ-CONTEXT-UI报告.md`（`D:\DragonRajaGM\docs\`）。
- 仓库内 Santa 报告/证据：`docs/santa-style-all/SANTA-STYLE-ALL报告.md`、`docs/santa-style-all/DEPLOY.md`、`docs/santa-style-all/evidence/`。
