# 佣兵 V7（V4–V7 累积）发布说明 · 2026-12-26

> **发布口径（重要）：部分通过（PASS with gaps），未发现需要回滚 V7 的阻断证据，不回滚；不是“完整回归通过”。**
> V7 核心三项（影子贴脚当前帧 / idle 收敛 / 和平↔战斗随玩家）有实机正面证据；顶栏传送首点→F9 跨图往返 + 快捷 143,45、真实点击 `A→B` 替换/归档、`die→REVIVE` 有实机证据。`B→A` 真实点击恢复、医院 #79、普通客户端实机、run/hurt/bar 新影、follow/不叠/按钮审计等**本轮未验**，详见[验证结果](#验证结果已验--未验--历史沿用)与[未验与残余](#未验与残余如实)。

- 合并：`feature/merc-art-mirror` **`927adb1`**（含 V4–V7 累积）→ `main`，合并提交 **`c7c128a`**（父 `a6264de` × `927adb1`，`--no-ff`），合并树与 `927adb1` **逐字节一致**；随后仅追加本说明与配图的 docs 提交。
- 仓库：<https://github.com/otkdl/dragonraja>（`main`）；GitHub Release / 更新说明：<https://github.com/otkdl/dragonraja/releases/tag/merc-v7>。
- QA 终态：`D:\BuildTools\qa-batch\REPORT-merc-v7-final.md`（task-147）——**部分通过、无 V7 阻断、不建议回滚**；部署报告 `D:\DragonRajaGM\docs\MERC-V7-DEPLOY.md`（task-146）。
- 本次**只做合并、文档与配图**：不改代码、不重新部署、不动 DB、不重启任何服务；共享环境已由 task-146 部署 V7（普通 exe `AE2F7CA2…` / GM exe `CBB524A0…` + 12 个新 idle raw），4 张运行图未重启。

---

## 合并与交付范围

| 项 | 内容 |
|---|---|
| 源分支 / HEAD | `feature/merc-art-mirror` **`927adb182ae5dfb6fb30e7cbaa07c84803ba9108`** |
| 合并前 `main` | `a6264deb4da368788c9684e8fa475b21f764bbde`（= 合并前 `otkdl/main`，含 M1 收尾与用户 ODBC 脏文件在工作树、未提交） |
| 合并提交 | **`c7c128af3d0ce5f2d21fd3c5b5dd8e5326d3af81`**（`--no-ff`，父 `a6264de` + `927adb1`；无冲突） |
| 累积范围 | `main..927adb1` 共 **45 提交 / 253 文件 / +45,039 −5,845**（V4 美术与玩家协议、V5 顶栏·跟随·自动替换、V6 模板重绘与 die 修复、V7 影子/idle/随玩家） |
| 合并后核对 | `git diff --stat 927adb1 c7c128a` 为空；`git merge-base --is-ancestor 927adb1 main` = 0（是）；树 = `927adb1` |
| 树内素材说明 | `927adb1` 自身跟踪的 **80 个 `服务端/Client/Debug/gm_merc_*.rgba` 源素材**随特性提交入库（V4–V6 阶段），本合并原样保留；**未提交** `D:\DragonRajaClient\data` 的运行时 raw、任何 exe/构建产物、备份、`artifacts/`，也**未提交用户 3 个 ODBC 脏文件** |
| 用户脏文件 | `服务端/DBDemon/MySql.cpp`、`服务端/DBDemon/MySql.h`、`服务端/Library/Shared/MySqlOdbcConnection.h` 修改与 `artifacts/` 均保持未提交、未暂存、未覆盖 |
| 备份 | 本地分支 `backup/main-pre-v7-a6264de` → `a6264de`（仅本地，便于回退；未推送） |
| 无关环境 | 未动 DB/共享进程/其它工作树/quick8；未 force push；未改任何代码/素材 |

> M1（三合一面板 / 四职业 Lv20 技能 / D1·D2 修复 / DB 迁移）已在更早的 `a6264de` 合入 `main`，本次 V4–V7 累积构建在其之上，未回退、未改动 M1；M1 说明见 [MERC-M1 发布说明](MERC-M1-佣兵系统M1-发布说明.md)。

---

## 本次更新内容（V4 → V7 累积）

### V7（`927adb1`）：影子贴脚当前帧 · idle 收敛 · 和平/战斗随玩家

- **影子 = 当前帧原生轮廓**：不再用固定椭圆/旧偏移。按当前动作帧（idle/战斗/PK、run/hurt/die 等）原生剪影绘制，固定向右下投影、**贴脚锚定（+24,+10）**、50% 暗化且透出地面纹理；与旁边的原生 NPC/玩家投影方向一致。V6 旧影偏移为 `+38,+33`，肉眼像分离的“第二个深色分身”。见[图 02](#图-02影子-v6-before-vs-v7-after)、[图 03](#图-03和平战斗pk回和平-4-态)、[图 04](#图-044-职业影子)、[图 05](#图-05die--revive-影子)。
- **idle 收敛**：4 职业 × `idle1/2/3` 共 12 个 raw 重制，原生 `1,2,3,2` 节奏、约 267ms/姿态；整体无上下弹（QA 36 帧/5.183s：身体/腿/影带最佳位移均 `(0,0)`，发顶 y 恒 188；部署轮发顶 y 恒 189），但胸/臂/持剑区仍有局部形变（部署轮量级 ~1px，QA 口径约 ±2.4px，见“验证结果”）。观感请以 GIF 1:1 为准；`DR_MERC_IDLE_ANIM=0` 可完全静止。见[图 06](#图-06idle-8-帧条带)、[图 07](#图-07idle-ab-5-对照差异掩膜)、[图 17](#图-17idle-原生节奏-gif)、[图 18](#图-18idle-全-36-帧-gif)。
- **和平/战斗随玩家**：佣兵基础站姿改为镜像玩家 `Hero->peacests`（不再靠佣兵被打 `attacked` 猜），真实点击底部模式按钮：和平→战斗→PK→回和平，玩家持杖与佣兵持剑战斗姿/回 idle 同步，影子随当前帧轮廓切换。见[图 03](#图-03和平战斗pk回和平-4-态)。

### V6（`139e84a` / `78f6a38` / `0373113` 等）：模板重绘扩展态 · die 修复 · 2001 bust/bar

- **默认男女素体模板一次重绘**：4 职业以同一套男女基底 + `character-template-generation` 管线生成/重绘 **8 方向 × 6 状态**（idle/walk/walkB/battle/attack1/attack2）+ 酒吧/站立/头像；`verify_template.py` 655 PASS / 0 FAIL / 4 NOTES（76 世界 raw + 4 bust；锚点/脚轴/裁切/接线断言）。仓库内沉淀 `tools/character-template/`（模板、脚本、seed、证据、报告）。
- **扩展态 run / hurt / die**：run/run2 取自原生 run 46/48、hurt/hurt2 取自 attacked 51/50、die1–4 取自 die 53/51/50/52，经一次 ext 模板重绘生成 32 张 raw（每职业 8 张）；`GmDevMercVisual` 接线 `ACTION_RUN→ST_RUN/ST_RUN2`、`ACTION_ATTACKED→ST_HURT/ST_HURT2`、`ACTION_DIE→ST_DIE1..4`（末帧躺地保持）。逐向高度归一（0.925–1.002；die4 0.84–1.00），run/hurt/die1–2 脚轴 mass 锚点，die4 零裁切。**残余**：宽幅武器/披风 103/256 格被 cell 侧边截断（≤55 列≈16.7px，未截断 153/256）。
- **die 修复（`139e84a`）**：保留死亡佣兵尸体（不再立刻 despawn/淡出残影），广播 `CON_DEATH`，`MON1_DIE→ST_DIE1..4`，躺地保持直到 `REVIVE`/`DISMISS`；V6 实机 KILL→3s/9s/20s/22s 仍躺地→REVIVE 站立（Rogue 240/240），`MERC_DEATH`/`MERC_REVIVE` 审计无中间 spawn/remove。V7 实机（KILL→3s/5s→REVIVE 2s）影子随躺地轮廓切换。见[图 05](#图-05die--revive-影子)。
- **2001 头像 / bust 与 bar 同尺度**：4 职业 2001 风 bust 进入酒吧/佣兵窗口（168×196 头像素材 + 立绘）；酒吧 4 职业固定单帧、世界身量 66→76px、坐/站按同一身体尺度校准（V6 实拍 4/4 bust；V7 QA 本轮仅复拍 Rogue、Warrior）。见[图 13](#图-132001-风-rogue-佣兵窗口)、[图 16](#图-162001-风四职业-bustv6-历史实机)。
- **bar 2 帧呼吸**、原生轮廓影（V6 阶段 +38,+33，V7 已改为贴脚 +24,+10）等，详见仓库 `docs/MERC-ART-TEMPLATE报告.md`、`tools/character-template/`。

### V5（`50ee8f7` 等）：四职业新造型 · 顶栏 · 跟随/攻击模式 · 自动替换

- **4 职业佣兵按默认男女基底重生成**：28 张世界 raw（4 职业 × 7 态）重生成，统一透视/对比度/饱和度、二次去绿边/锐化；酒吧 4 职业固定单帧（修凳/角色跳动），世界身量 66→76px。
- **动态跟随**：按 `Get_MoveDelayTime(owner)` 与玩家节奏跟随；远离（>10 格）瞬移到玩家侧边、不叠堆；`follow_gap=4 / follow_teleport=10 / follow_stop=2`；**攻击模式按钮**（跟随/停留/停手/攻击）与 `MERC_MODE` 审计；`follow` 在 GM 观察态下按设计停手（task-136），需普通客户端或 `-NoGmMode` 验证。
- **自动替换 / 玩家协议**：真实点击雇佣触发 `A→B` 替换，旧佣兵归档且保留等级/经验/HP（`MERC_HIRE_REPLACE_RESTORE old_archived=1 restored=1`），多职业归档与唯一 active 约束；玩家路径不需要 admin/token/15400；医院治疗严格 8 格（`#79`，本轮/历史均未实机验证，见残余）。
- **顶栏三入口 + F9**：GM 顶栏 `GM | 传送 | 地图编辑 | 佣兵`；「传送」首点即开 GM 地图传送面板（F9 overlay）；搜索/列表/快捷目的地 + 确认；F9 可跨图（K_SUNG2 / MA-IN / 回 SCHOLIUM2）与快捷 `143,45`（新手村·酒馆）；跨图重握手 GM 会话。见[图 08](#图-08最终世界整窗顶栏与贴脚影)、[图 09](#图-09顶栏传送首点f9-面板)、[图 10](#图-10f9-跨图k_sung2-到达)、[图 11](#图-11f9-跨图ma-in-到达)、[图 12](#图-12f9-快捷-14345-酒馆到达)。

### V4（`d867231` 等）：2001 美术 · 酒吧/医院 · 自动替换与玩家协议首切

- 2001 pretty-realism 4 职业美术（28 张，`ac2749f`/`79b6d54`）+ 2001 bust 立绘；酒吧/医院 NPC 与按职业弹窗、原风 UI；`auto-replace` 服务端多职业归档模型 + 迁移/回滚 SQL（`ffd4bad`/`f65d79b`）；普通玩家佣兵协议与严格 8 格治疗（`9840ab6`）。
- V4 共享实机验证真实点击 4 职业 NPC 窗口/bust、真实点击雇佣 `A→B→A` 保留进度、同图传送；跨图 F9 在 V4 阶段曾 `MAP_OFFLINE`，**V5 起重握手修复并在 V6/V7 实机通过**（见上）。

---

## 配图（全部实际嵌入，来源与验证状态见下表）

> 图片均为实机截图或其裁剪/拼图（无离线渲染、无被遮挡帧冒充实机）。V7 部署轮 = task-146 共享 GM 客户端实拍（1280×720，focus=True）；V7 QA 轮 = task-147 独立 QA 实拍（1280×720）；V6 历史 = `139e84a` 轮实机。每张源文件、轮次与边界见[配图来源清单](#配图来源与有效性清单)。

### 图 01：V7 和平 idle + 贴脚影（V7 部署轮实机）

![V7 和平 idle 与贴脚影：Rogue 佣兵站在草地上，影子紧贴脚部右下](images/merc-v7/01-v7-idle-peace-shadow.png)

*1280×720 实机；Rogue Lv5 和平 idle，影子为当前帧轮廓、贴脚右下（+24,+10）。源：`merc-v7-deploy/release-screens/01-shadow-idle-peace-V7-927adb1.png`。*

### 图 02：影子 V6 before vs V7 after（3× 对照）

![V6 旧影与 V7 新影 3 倍对照：左为 V6 影子明显分离到右下，右为 V7 影子贴脚](images/merc-v7/02-v7-shadow-V6-before-vs-V7-after-3x.png)

*左 = V6（`139e84a`）旧影 +38,+33，明显脱离身体；右 = V7 实机贴脚 +24,+10（3×）。源：`merc-v7-deploy/release-screens/23-shadow-V6-before-vs-V7-after-3x.png`。*

### 图 03：和平→战斗→PK→回和平 4 态

![4 态拼图：和平 idle、战斗持剑、PK 保持战斗姿、回和平 idle，影子随当前帧轮廓](images/merc-v7/03-v7-mode-4state-peace-battle-pk-peace-3x.png)

*3× 拼图，顺序：左上和平 → 右上战斗 → 左下 PK → 右下回和平。真实点击底部模式按钮；玩家持杖/佣兵持剑姿势随模式同步。源：`merc-v7-deploy/release-screens/20-mode-4state-merc-3x-montage-V7.png`；QA 独立复拍一致（QA `screens/20-battle*`、`22-pk*`、`23-peace-return*`）。*

### 图 04：4 职业影子

![4 职业影子 3 倍拼图：战士、法师、祭司、盗贼站在草地，影子均贴脚右下](images/merc-v7/04-v7-class-shadow-4class-3x.png)

*3× 拼图：左上战士 → 右上法师 → 左下祭司 → 右下盗贼；均贴脚右下、半透明、随当前帧轮廓。**部署轮用 admin HIRE 切换拍摄**（非真实点击）；4 职业静立为同一朝向，8 向未逐向实拍。源：`merc-v7-deploy/release-screens/21-class-shadow-4class-3x-montage-V7.png`。*

### 图 05：die → REVIVE 影子

![die/REVIVE 3 倍拼图：站立、躺地 3s、躺地 5s、REVIVE 后站立，影子随躺地轮廓](images/merc-v7/05-v7-die-revive-shadow-3x.png)

*3× 拼图：左上站立 → 右上 KILL 后 3s 躺地 → 左下 5s 躺地 → 右下 REVIVE 后 2s 站起；影子随躺地轮廓切换、复活后恢复贴脚。**die 两格被 NPC 名牌/头像部分遮挡（已如实注明）**；该轮未重测其它职业 die。源：`merc-v7-deploy/release-screens/22-die-revive-shadow-3x-montage-V7.png`。*

### 图 06：idle 8 帧条带

![idle 连续 8 帧 3 倍条带，Rogue 站姿与影子，用于观察 A/B 呼吸与无上下弹](images/merc-v7/06-v7-idle-strip-8f-3x.png)

*3×，8 帧连续 idle 条带（A/B 姿态可见；无整体上下弹）。源：`merc-v7-deploy/release-screens/24-idle-strip-8f-3x.png`。*

### 图 07：idle A/B 5× 对照 + 差异掩膜

![idle A、B 两姿态 5 倍并排及差异掩膜，显示胸/臂局部形变](images/merc-v7/07-v7-idle-f00-vs-f02-5x.png)

*5×：左 A 姿态（f00）、中 B 姿态（f02）、右为差异掩膜；用于如实展示胸/臂/持剑区局部形变（QA 量测约 ±2.4px 级；整体/腿/影无位移）。源：`merc-v7-deploy/release-screens/25-idle-f00-vs-f02-5x-montage.png`。*

### 图 08：最终世界整窗（顶栏与贴脚影）

![V7 最终世界整窗：GM 顶栏显示 GM、传送、地图编辑、佣兵；玩家与 Rogue 佣兵，影子贴脚](images/merc-v7/08-v7-final-world-fullwindow.png)

*1296×779 整窗实机（含标题栏）：顶栏 `GM | 传送 | 地图编辑 | 佣兵`；红衣 Santa 是 GM 观察态下的玩家（非佣兵），白/橙衣 Rogue 佣兵与贴脚影在旁。源：`merc-v7-deploy/release-screens/29-final-world-fullwindow-V7.png`。*

### 图 09：顶栏「传送」首点 → F9 面板

![顶栏传送首点即打开 GM 地图传送 F9 面板，列出地图列表与快捷目的地](images/merc-v7/09-qa-topbar-teleport-first-click-f9.png)

*V7 QA 轮实机；顶栏「传送」**首点**（58,39）即打开 GM 地图传送面板（当前图新手村 SCHOLIUM2 149,143）。源：`qa-batch/merc-v7-final-qa/screens/30-f9-overlay-first.png`；GM 面板显示「仅 GM 模式；全部写审计」。*

### 图 10：F9 跨图 → K_SUNG2 到达

![F9 跨图后到达贺坦特城 K_SUNG2（189,188），玩家与 Rogue 佣兵同屏](images/merc-v7/10-qa-f9-cross-ksung2-arrive.png)

*V7 QA 轮实机；SCHOLIUM2 → K_SUNG2（贺坦特城，约 189,188）；GM 审计 `MAP_TELEPORT ... to=K_SUNG2:180,180 OK`。源：QA `screens/32-ksung2-arrive.png`。*

### 图 11：F9 跨图 → MA-IN 到达

![F9 跨图后到达 MA-IN 贺坦特村（189,188），玩家、Rogue 佣兵与 NPC 同屏](images/merc-v7/11-qa-f9-cross-main-arrive.png)

*V7 QA 轮实机；K_SUNG2 → MA-IN（贺坦特村，约 189,188）；审计 `MAP_TELEPORT ... to=MA-IN:180,180 OK`。源：QA `screens/35-main-arrive.png`。*

### 图 12：F9 快捷 143,45 → 酒馆到达

![F9 快捷新手村酒馆 143,45 后到达酒馆室内，四职业 NPC、玩家与 Rogue 佣兵](images/merc-v7/12-qa-f9-quick-143-45-bar-arrive.png)

*V7 QA 轮实机；F9 快捷「新手村·酒馆」自动填 X143 Y45 → 确认 → 酒馆室内（Rogue 佣兵在侧）；审计 `MAP_TELEPORT ... to=SCHOLIUM2:143,45 OK`。源：QA `screens/39-bar-arrived-143-45.png`。*

### 图 13：2001 风 Rogue 佣兵窗口

![Rogue 2001 风佣兵窗口：银发橙衣 bust，当前出战 Lv5，HP 270/270，跟随/停留/停手/攻击按钮](images/merc-v7/13-qa-2001-bust-rogue-window.png)

*V7 QA 轮实机；真实点击酒馆 NPC 弹出盗贼佣兵窗口（Lv5 当前出战，HP 270/270，2001 风 bust）。源：QA `screens/40-rogue-window.png`。*

### 图 14：真实点击替换 `A→B`（替换前）

![战士佣兵窗口：显示已保存 Lv20，当前出战为 Rogue Lv5，按钮为替换当前佣兵·恢复战士 Lv20](images/merc-v7/14-qa-hire-replace-A-before-warrior-window.png)

*V7 QA 轮实机；替换前：当前出战为 Rogue Lv5（HP 270/270），战士 Lv20 为已保存/重雇恢复，按钮「替换当前佣兵 · 恢复 战士 Lv20」。源：QA `screens/52-warrior-window-A.png`。*

### 图 15：真实点击替换 `A→B`（替换后）

![替换后战士佣兵窗口显示当前出战 Lv20、HP760/760，底部提示已自动替换 Rogue Lv5 并归档保留进度](images/merc-v7/15-qa-hire-replace-A-after-warrior-active.png)

*V7 QA 轮实机；真实点击 (450,569) 后：Warrior Lv20 当前出战 HP760/760；底部提示 `已自动替换当前佣兵：Merc-Rogue Lv.5 -> restored Merc-Warrior Lv20 (old archived; progress kept)`；DB/审计确认 Rogue 归档保留 exp265/hp270。源：QA `screens/53-after-hire-warrior.png`。**`B→A` 未执行/未验证，本图不证明 B→A。***

### 图 16：2001 风四职业 bust（V6 历史实机）

![V6 历史实机四职业 2001 bust 窗口 2×2：战士、法师、祭司、盗贼](images/merc-v7/16-v6-2001-bust-4class-2x2.png)

*由 **V6 轮（`139e84a`）历史实机截图**裁剪窗口后 2×2 拼图：战士/法师/祭司/盗贼。V7 QA 本轮仅复拍 Rogue（图 13）与 Warrior（图 14/15），Priest/Mage 窗口与 4/4 bust **本轮未复拍**；bust 素材自 V6 起未改。源：`merc-v6-final/release-screens/06-2001-bust-{warrior,mage,priest,rogue}-139e84a.png`。*

### 图 17：idle 原生节奏 GIF

![idle 原生 267ms 节奏 A/B 交替 GIF（1:1 裁剪），用于判断观感](images/merc-v7/17-v7-idle-native-rhythm-A-B-267ms.gif)

*V7 部署轮实拍的 A/B 两姿态按原生 267ms 节奏 1:1 播放（4 帧，390×360 裁剪；未加速、未修图）。**观感请以此 GIF 为准**：整体无上下弹，胸/臂/持剑区仍有轻微呼吸形变（见 图 07 与下节量测）。源：`merc-v7-deploy/release-screens/27-idle-native-rhythm-A-B-267ms.gif`。*

### 图 18：idle 全 36 帧 GIF

![idle 连续 36 帧 3 倍放大 GIF，展示完整采样周期](images/merc-v7/18-v7-idle-merc-36f-3x.gif)

*V7 部署轮连续 36 帧实拍（3× 裁剪；对应 QA 的 36 帧/5.183s 采样）。源：`DragonRajaGM/docs/MERC-V7-DEPLOY-evidence/idle-merc-36f-3x.gif`。*

---

## 验证结果（已验 / 未验 / 历史沿用）

| 项目 | 结果 | 证据与口径 |
|---|---|---|
| V7 影子：当前帧轮廓 + 固定右下 + 贴脚（+24,+10）+ 半透明 | ✅ 通过（部署方实测 + QA 4 态/对照复核；QA 未逐像素重测） | 部署实测影右缘 +24、底缘 +10~11；V6 before +38,+33；`01–08`、`20–23`；QA `10/20/22/23-*`、`evidence/qa-4state-merc-4x.png` |
| V7 idle：36 帧 / 5.183s，整体/腿/影无位移、发顶恒定 | ✅ 通过（带残余）；**胸/臂局部形变观感待用户看 GIF** | QA 重算：身体/头/影带/脚区最佳位移 (0,0)；发顶 y=188 恒定；发丝质心 ≤1.1px；橙色胸/臂质心 cy A=216.88、B=214.02/218.74 → **约 ±2.4px（峰峰 ~4.7px）**。部署轮口径：发顶 y=189 恒定、发丝质心 0.36px、橙色区 cy −1.62px、上身块 ~1px。**“仅约 1px 微动”在胸/臂不完全成立**；两口径均支持“无上下弹、腿/影钉住” |
| V7 和平→战斗→PK→回和平随玩家（真实点模式按钮） | ✅ 通过 | 真实点击 (1180,686) 三次；系统消息 + QA `20-battle*`/`22-pk*`/`23-peace-return*`；图 03 |
| V7 4 职业影子 | ✅ 部署轮实机（admin HIRE，非真实点击）；⚠️ QA 本轮未重拍；8 向未逐向实拍 | 图 04、`05–08`、`21` |
| V7 die→REVIVE 影子 | ✅ 部署轮实机；QA 本轮未重测；die 帧被 NPC 名牌/头像部分遮挡 | 图 05、`09–11`、`22`；KILL→3s/5s→REVIVE 2s |
| 顶栏「传送」首点 → F9 面板 | ✅ 通过（V7 QA） | 图 09；QA `30-f9-overlay-first*`；`run.log` L74–L77 等 |
| F9 跨图 K_SUNG2 → MA-IN → 回 SCHOLIUM2 + 快捷 143,45 | ✅ 通过（V7 QA；3 条跨图/同图 GM 审计） | 图 10–12；`run.log` L78–L117；审计见 QA §2.4 |
| 真实点击 `A→B` 替换/归档/保进度（Warrior Lv20 恢复，Rogue Lv5 exp265 hp270 归档） | ✅ 通过（V7 QA） | 图 14/15；QA `52/53`；审计 `MERC_HIRE_REPLACE_RESTORE`、`MERC_PLAYER_HIRE`；DB 1 active |
| 2001 bust / 酒吧窗口 / 坐站同尺度 | ⚠️ 部分：V7 QA 仅实拍 Rogue、Warrior；4/4 bust 为 V6 历史；Priest/Mage 窗口与坐站本轮未复拍 | 图 13（Rogue）、图 14/15（Warrior）、图 16（V6 历史 4/4）；QA `41-priest-window.png` 实为 Rogue（误标）、`44-window-priest.png` 未弹窗 → **不作配图** |
| run / hurt（实际伤害）/ bar 2 帧新影 | ⚠️ 历史 V6 验证（78f6a38/139e84a 行为证据）；**V7 新影本轮未验**（GM 观察态无法自然触发 run/hurt；未到 bar 影 spot） | 见 `docs/MERC-ART-TEMPLATE报告.md`；不冒称本轮通过 |
| 攻击/跟随按钮审计高亮、动态跟随 700/300、不叠/瞬移 | ⚠️ 历史 V5 验证（部分：700 已验，300/瞬移未验）；**V7 本轮未验**（GM 默认观察态停手） | 见 `D:\DragonRajaGM\docs\MERC-V5-DEPLOY.md` |
| die/REVIVE（行为：尸体保持至 REVIVE） | ✅ V6 实机（`139e84a`：3s/9s/20s/22s 躺地→REVIVE 240/240）；V7 仅影子 spot | `MERC-V6-FINAL-DEPLOY.md` §4.1；图 05 |
| 医院 #79 严格 8 格 | ❌ 历史与 V7 均未实机验证 | 无有效实机证据；不配图、不写通过 |
| 普通客户端实机（进入世界、无顶栏入口、玩家无 token 路径） | ❌ V7 本轮未验（仅 GM 客户端）；共享重登两次卡启动 splash | QA §3.3；见残余 |
| F10 V3 / Santa / 悬停 spot | ❌ V7 本轮未验 | 沿用历史发布说明，不写本轮通过 |
| DB / 审计 | ✅ 一致；测试后已 SQL 还原 Rogue active（**环境恢复，不是 B→A 验证**） | QA §4；3 行 / 1 active |

---

## 未验与残余（如实）

1. **`B→A` 真实点击恢复（最终 active=Rogue）未执行、未验证**：QA 脚本在关窗后角色自动行走时立即发第二次顶栏/F9，F9 未弹出、坐标失效；`56/57` 无窗口/只是走路，**不是 B→A 证据**。当前 DB 中 Rogue active 是收尾 SQL 还原（环境恢复），**不是** B→A 功能验证。需下一轮用普通客户端/`-NoGmMode` 重验（等停步→顶栏→断言 F9→快捷 143,45→断言 Rogue 窗口→点恢复→断言 DB/审计）。
2. **医院 #79 严格 8 格**：本轮与历史均未实机验证（本轮未触发受伤、未走医院；Rogue 270/270）。
3. **普通客户端实机**：本轮全部用 GM 客户端；普通 exe 已安装但未实机进世界；GM 客户端随后离线、两次重登卡启动 splash（原因未定位，不归因 `927adb1`，但与今日反复强杀/会话状态是否相关未知）；**现无客户端运行**。
4. **run / hurt / bar 新影**：V7 新影规则只由 idle/战斗/PK/回和平 4 态 + 部署轮 die/4 职业覆盖；run/hurt/bar 新影无干净实机帧（GM 观察态佣兵不跟随/不攻击）。
5. **follow / 不叠 / 瞬移 / 动态 700/300、攻击/跟随按钮高亮与审计**：GM 默认观察态停手；本 QA 未验（历史 V5 部分验证，见上表）。
6. **2001 bust 4/4、Priest/Mage 酒吧窗口、坐/站同尺度**：V7 本轮仅复拍 Rogue、Warrior；`41`/`44` 无效；历史 V6 图仅作历史证据并已标注。
7. **F10 V3 / Santa / 悬停 spot**：本轮未验。
8. **idle 残余**：整体无上下弹、腿/影 0 位移；胸/臂仍有约 1px（部署口径）～±2.4px（QA 口径）局部形变；观感由用户看 [图 17](#图-17idle-原生节奏-gif) / [图 18](#图-18idle-全-36-帧-gif) 定夺；可 `DR_MERC_IDLE_ANIM=0` 完全静止。其余 3 职业未连续帧量化。
9. **ext 美术裁切**：run/hurt/die 扩展态中 **103/256 格**宽幅武器/披风被 cell 侧边截断（≤55 列≈16.7px、≤86 行；未截断 153/256；die4 零裁切）——为保脚轴与满高度的代价（V6 `78f6a38` 素材，非 V7 新增）。
10. **战斗行走无独立美术**：战斗姿态下移动仍复用普通 run/walk 步态，没有独立“战斗行走”动作/帧。
11. **GM 观察态不跟随**：共享 GM 客户端 `gm_mode_default=1` 时按 task-136 设计佣兵停手不跟随；需普通客户端或 `gm-launcher.ps1 -NoGmMode` 才可验 follow/不叠。**非 `927adb1` 引入**（服务端未改）。
12. **其它**：8 向影子未逐向实拍（固定偏移代码 + task-145 离线覆盖）；4 职业 idle 仅 Rogue 连续帧；21:26:57 的 TRANSPORT 失败未定位（无脚本/截图/审计；不写成功能失败，也不当作正常）；玩家最后存档位置可能在 ~137,61（start 155,150）；本轮未做独立代码审查（部署报告已有 diff/构建核对）。
13. **发布口径**：**不得表述为“完整回归通过”“B→A/医院 #79/普通端/run·hurt·bar 已验”**。可表述为“V7 核心三项 + 顶栏/F9 回归 + A→B 真实替换通过（部分通过，无 V7 阻断）”。

---

## 配图来源与有效性清单

仓库内 `docs/images/merc-v7/`（18 个媒体文件：16 PNG + 2 GIF；SHA-256 清单 `docs/images/merc-v7/SHA256SUMS.txt`）。V7 部署轮 = `D:\BuildTools\merc-v7-deploy\release-screens\`；V7 QA 轮 = `D:\BuildTools\qa-batch\merc-v7-final-qa\screens\`；V6 历史 = `D:\BuildTools\merc-v6-final\release-screens\`。

| 仓库文件 | 内容 | 来源 / 轮次 | 性质与有效性 |
|---|---|---|---|
| `01-v7-idle-peace-shadow.png` | V7 和平 idle + 贴脚影 | `release-screens/01-shadow-idle-peace-V7-927adb1.png`；V7 部署轮 | 实机 1280×720，有效 |
| `02-v7-shadow-V6-before-vs-V7-after-3x.png` | 影 V6 before / V7 after 3× | `release-screens/23-…`；V7 部署轮 | 实机拼图（左 V6 旧图、右 V7 新拍），有效 |
| `03-v7-mode-4state-peace-battle-pk-peace-3x.png` | 和平→战斗→PK→回和平 4 态 | `release-screens/20-…`；V7 部署轮 | 实机 3× 拼图；QA 复拍一致，有效 |
| `04-v7-class-shadow-4class-3x.png` | 4 职业影子 | `release-screens/21-…`；V7 部署轮 admin HIRE | 实机 3× 拼图；非真实点击、同朝向，有效（已注边界） |
| `05-v7-die-revive-shadow-3x.png` | die 3s/5s→REVIVE 影子 | `release-screens/22-…`；V7 部署轮 | 实机 3× 拼图；die 帧被 NPC 名牌部分遮挡，有效（已注） |
| `06-v7-idle-strip-8f-3x.png` | idle 8 帧条带 3× | `release-screens/24-…`；V7 部署轮 | 实机裁剪拼图，有效 |
| `07-v7-idle-f00-vs-f02-5x.png` | idle A/B 5× + 差异掩膜 | `release-screens/25-…`；V7 部署轮 | 实机 5× 裁剪/分析图，如实展示局部形变 |
| `08-v7-final-world-fullwindow.png` | 最终世界整窗（含顶栏） | `release-screens/29-…`；V7 部署轮 | 实机 1296×779，有效 |
| `09-qa-topbar-teleport-first-click-f9.png` | 顶栏「传送」首点→F9 面板 | QA `screens/30-f9-overlay-first.png`；V7 QA 轮 | 实机 1280×720，有效 |
| `10-qa-f9-cross-ksung2-arrive.png` | F9 跨图到 K_SUNG2 | QA `screens/32-ksung2-arrive.png`；V7 QA 轮 | 实机，有效 |
| `11-qa-f9-cross-main-arrive.png` | F9 跨图到 MA-IN | QA `screens/35-main-arrive.png`；V7 QA 轮 | 实机，有效 |
| `12-qa-f9-quick-143-45-bar-arrive.png` | 快捷 143,45 到酒馆 | QA `screens/39-bar-arrived-143-45.png`；V7 QA 轮 | 实机，有效 |
| `13-qa-2001-bust-rogue-window.png` | 2001 风 Rogue 佣兵窗口 | QA `screens/40-rogue-window.png`；V7 QA 轮 | 实机，有效 |
| `14-qa-hire-replace-A-before-warrior-window.png` | 真实替换前（Warrior 窗） | QA `screens/52-warrior-window-A.png`；V7 QA 轮 | 实机，有效；A→B 前半 |
| `15-qa-hire-replace-A-after-warrior-active.png` | 真实替换后（Warrior 当前出战） | QA `screens/53-after-hire-warrior.png`；V7 QA 轮 | 实机，有效；A→B 后半（**不证明 B→A**） |
| `16-v6-2001-bust-4class-2x2.png` | 四职业 2001 bust 2×2 | V6 `06-2001-bust-*-139e84a.png`；V6 历史轮 | 历史实机裁剪拼图；V7 本轮仅复拍 Rogue/Warrior，已注明 |
| `17-v7-idle-native-rhythm-A-B-267ms.gif` | idle A/B 原生 267ms 节奏 GIF | `release-screens/27-…`；V7 部署轮 | 实机帧裁剪 GIF（4 帧 390×360），有效 |
| `18-v7-idle-merc-36f-3x.gif` | idle 连续帧 3× GIF | `MERC-V7-DEPLOY-evidence/idle-merc-36f-3x.gif`；V7 部署轮 | 实机连续帧裁剪 GIF，有效 |

**明确排除、未使用**：QA `41-priest-window.png`（实为 Rogue 误标）、`44-window-priest.png`（未弹窗）、`56-rogue-window-B.png`/`57-after-restore-rogue.png`（无窗口/只是走路，不证明 B→A）、`50-f9-overlay.png`/`50b-quickbar-selected.png`（被覆盖为无面板/走路帧）、`61-bar-arrived.png`/`61b-bar-settled.png`（客户端离线超时帧）、`70-00-notready.png`/`70b-after-extra-wait.png`/`71-00-retry-login.png`（启动卡 splash）；`MERC-DIE-STARTUP-evidence` 等离线 raw/渲染图未当作实机配图。

---

## 回滚说明

- **代码回滚（合并后、未 push 前）**：`git switch main && git reset --hard backup/main-pre-v7-a6264de`（仅本地、未推送时；**不 force push**）。
- **代码回滚（已推送后）**：`git revert -m 1 c7c128a` 生成新的回退提交再正常 push（不改写历史）。回退后 `main` 回到 `a6264de` 树（V7/V4–V7 累积全部退出；M1 与地图 V3/Santa 保留）。
- **运行时回滚（若需）**：`D:\BuildTools\merc-v7-deploy\deploy-v7.ps1 -Mode rollback`，备份 `D:\DragonRajaServer\backups\merc-v7-20261226\`（V6 普通/GM exe、12 个旧 idle raw、80 raw 清单、DB dump、INI、audit 快照）；**本轮未触发回滚**（QA：无 V7 阻断、不建议回滚）。
- 共享 DB：本轮 release-merge **未动 DB**；QA 收尾已 SQL 还原 `mercenary` 两行 state（Rogue active / Warrior 归档），非回滚、非 B→A 验证；详见 QA §4。

## 证据与索引

- QA 终态：`D:\BuildTools\qa-batch\REPORT-merc-v7-final.md`（部分通过；无 V7 阻断）；原始材料 `D:\BuildTools\qa-batch\merc-v7-final-qa\`（`run.log`、86 张截图、`evidence/`、`scripts/g01–g07`）
- 部署：`D:\DragonRajaGM\docs\MERC-V7-DEPLOY.md`；证据 `D:\DragonRajaGM\docs\MERC-V7-DEPLOY-evidence\`；发布截图源 `D:\BuildTools\merc-v7-deploy\release-screens\`（25 媒体 + SHA256SUMS）
- 历史：`MERC-V6-FINAL-DEPLOY.md`、`MERC-V5-DEPLOY.md`、`MERC-V4-DEPLOY.md`、`MERC-ART-MIRROR报告.md`、`MERC-ART-TEMPLATE报告.md`、`MERC-DIE-STARTUP报告.md`（均在 `D:\DragonRajaGM\docs\`，工作区外）
- 仓库内：`docs/MERC-ART-TEMPLATE报告.md`、`tools/character-template/`（模板/脚本/seed/证据）、`docs/mercenary/`、`docs/MERC-M1-佣兵系统M1-发布说明.md`
- 发布后记录（merge SHA / 远端 SHA / 推送与 GitHub Release 校验 / 配图清单 / 未提交脏文件）：`D:\DragonRajaGM\docs\MERC-V7-RELEASE.md`
