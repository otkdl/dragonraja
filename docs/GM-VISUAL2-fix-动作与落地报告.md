# task-57 — 自定义 Santa “有点飘” + 动作检查：修复报告

**状态：** 已实现固定脚底/高度、walkB 步态循环、自绘落地影；隔离实机跑通 idle/click-to-move 多方向录帧，生成联系表；待 QA 独立复核后合 main。
**分支/提交：** `fix/gm-santa-motion` based main `0319879`；提交 `2bf32be`。
**候选 exe：** `D:\BuildTools\gm-santa-motion-build\out\dragonraja-gm.exe`，SHA-256 `FE85FA5AB1991AE62EC0D183760476109F049DA6B65E00FE8D644372040B5DA1`，4,435,968 bytes。
**隔离客户端：** `D:\BuildTools\gm-santa-motion-client`（复制自 gm-visual2-client；data 含 v2 idle/walk/walkB + v1 fallback；`gm_visual=1`）。
**说明：** 未合 main、未替换用户客户端、未改 DB/共享服；并存 `[GM]+[龙族官方]`、F9 自绘/原生切换、8方向、ON/OFF、原生免伤/aggro 均保留。

## 1. 实机 trace：为什么“飘”

在旧版（基于 main 0319879 的临时 trace 构建 8A43829B）对 `GmDevVisual_DrawSanta` 采样 idle + 点击移动（267 次调用）：

- **idle（act=0）**：`sprc` 1..3；`ox` 14..15，`oy` 58，`xl` 24..25，`yl` 65，`height=0`。
  → idle 基本稳定；仅 `ox/xl` 1px 变化会让中心约 ±0.5px 抖动。
- **走路/跑（act=12 = `ACTION_RUN`；`nCurrentAction` 命中，不是没识别）**：`sprc` 44..49；`ox` 6..20、`oy` 49..62、`xl` 23..49、`yl` 55..61。
  → 旧代码 `targetH = ch->sp->yl` → 同一次行走中角色高度在 **55..61px** 间变化（约10%缩放抖动）；
  → 旧代码 `baseFootY = y - ch->sp->oy + ch->sp->yl` → 同一运动帧 `-oy+yl` 在 **+6..-1px** 之间变化（约7px垂直跳动）；
  → 且 `(void)sprc` 完全忽略 `sprc`/`nCurrentFrame`，只按 `walking` 二值画一张 walk 表 → 同一姿势滑步，无步态循环。
- QA 观察 `dir0-down-walkA` 像 idle 的原因：`walkA` 的 down 正面本身是收步/过渡姿态；真实长步在 walkB（反相步）。旧代码只用 walkA，并在 `ACTION_RUN` 下静态循环，故看起来像站着滑。
- 旧自定义 Santa 无自己的落地影；原生 shadow 用 base body 剪影（较小/形状不匹配），两者叠加或缺失时看起来“没落地/飘”。

## 2. 修复内容（`GmDevVisual.cpp` + `char.cpp`）

### A) 固定脚底锚点 + 固定高度（不随 native 帧抖动）
- 新增 `StableBaseRef(ch, d)`：取 `CharSpr[ch->sprno].sp[d][0..7]` 第一个非空 idle reference frame 的 `ox/oy/xl/yl`，**整个行走过程只按方向取固定参考**，不再用每帧 `ch->sp` 的 ox/oy/yl。
- `baseFootY = y - ref->oy + ref->yl`、`baseCenterX = x - ref->ox + ref->xl/2`：只在位置移动时改变，不再逐帧漂动。
- `targetH = kSantaHeight = 65` 固定逻辑像素（不再取每帧 `ch->sp->yl`）；所有方向/动作同一高度。实测 trace 的 `ch->height=0`，`y` 稳定，只随世界移动变化。

### B) 步态帧循环 `[walkA, idle, walkB, idle]`
- 自动加载 8方向反相长步 `gm_santa_v2_walkB.rgba`（SHA raw `395B130E…`；768×768、4×2、192×384、row-major 0..7）；`walkB` 缺文件时 fallback 为 walkA 重复（仍比静态滑步自然）。
- 每个 sheet 的 8 方向 bbox **运行时按 alpha>8 自动计算**（不再依赖硬编码 bbox；walkB 直接用其真实轮廓），v1 旧4向保留硬编码 fallback。
- 步态相位由 `ch->nCurrentFrame` 与 `ch->AnimationTable[action].nCount` 计算：`phase = (cf*4)/nCount`：
  - phase0 → walkA（一步）；phase1 → idle（收步/过渡）；phase2 → walkB（反相长步+摆臂）；phase3 → idle；
  - `ACTION_BASIC_WALK`、`ACTION_BATTLE_WALK_OWNHAND`、`ACTION_RUN`、`ACTION_BATTLE_WALK_TWOHAND` 均识别（trace 实测 `act=12 ACTION_RUN` 已命中；QA 之前看到像 idle 是 walkA down 姿态+静态循环，不是枚举未命中）。
- stride phase 时仅 1px `footBob`（脚仍着地）；idle **不做呼吸偏移**（避免再引入用户反馈的“飘”；稳定优先）。
- v1 fallback 仍按旧4向映射/row=walking。

### C) 落地影（自绘软椭圆 + 关掉 base 形影子，无双重）
- `DrawGroundShadow`：在 Santa 脚底 `baseFootY` 中心画软椭圆（rx≈targetW*0.6，ry=5，中心 footY-3，alpha 84→0 羽化，暖黑混色），在 body 前绘制，落点与脚底一致。
- `char.cpp h_DisplayPC` shadow pass：`GM_DEV_BUILD` 且 `GmDevVisual_ShouldOverride(ch)` 时**跳过**原生 `PutCompressedImageShadow`（原 base 剪影）；由自定义 DrawSanta 的椭圆影代替，避免大小/位置不匹配的第二层影。非自绘/原生模式仍走原生 shadow。

### D) 未改/回归保护
- 未改 `GmDevVisual_ActiveFor` 的并存/覆盖规则：自身 GM ON + 自绘；其他 actor 为 `IsCounselor()` + 自绘 GM_DEV 客户端；原生 `[龙族官方]` 不抑制。
- 未改 F9 外观切换逻辑、原生 armor114、GM ON/OFF、免伤/aggro、DB/IME。
- `gm_visual=0` 仍回退原生；v2 缺件回退 v1；v1 也缺则普通外观。

## 3. 实机 / 联系表

- 预 trace（旧版）：`D:\BuildTools\qa-hud\motion-trace1\`（wide_trace 中 `GM_VIS` 行；数据见§1）。Trace 仅临时用于采样，已在提交版本移除（无日志噪声）。
- 新 exe 多方向 click-to-move 录帧：`D:\BuildTools\qa-hud\motion-run2\`（idle + right/left/up/down，每方向 16 帧）、`D:\BuildTools\qa-hud\motion-diag\`（up-right/down-left/down 斜向）。
- **联系表：** `D:\BuildTools\qa-hud\motion-final\motion-contact-sheet.png`（down 正面 / back-up 背面 / diagonal up-right，各4连续帧；由最大红色连通域自动裁剪）。
- 观察：`walkA` → 收步/交换 → `walkB` 长步摆臂 → 收步 的连续姿态变化可见；down/back 方向不再始终同一姿势；斜向 transition 后进入对应朝向；Santa 在每方向的高度/脚底落点固定（代码用 stable ref+65 固定；截图中 screen footY 随实际移动变化属正常）。软椭圆影随脚底出现，native base 形影已跳过。
- **F9/并存/ON-OFF 自测：** `D:\BuildTools\qa-hud\motion-self\`（`verify-visual2-self.ps1`，exe `FE85…`）：登录/选角/世界成功；`W2-world-custom-hover.png` 可见 `[GM] Rei` + `[龙族官方]` 并存；`P0/P1/P3` F9 外观显示自绘↔原生切换文案正确；`W1-world-native-hover.png` 原生模式无[GM]；`W3-world-after-off.png` OFF 恢复普通外观/无标签；`VISUAL2_SELF_DONE` 正常退出。8方向正确性沿用 task-56 QA 全方向；本次只改绘制/动画/影子，不改变方向表索引。

## 4. 未覆盖 / 风险

- 联系表按自动红色连通域裁剪；个别帧有 Cow/野鼠遮挡（随场景），但连续姿态变化可见；未逐帧像素断言 walkA/B 相位精确边界（取决于 `nCurrentFrame/nCount`；若 QA 发现节奏过快/过慢，可调相位映射或加固定时钟）。
- walkB 是 lead 的第二次 text-only 长步版；如果后续再换 walkB 图，只需覆盖 `gm_santa_v2_walkB.rgba`，bbox 运行时自动计算，无需改表。
- 未重跑 GM_DEV observer（现有 Release observer 仍只原生）；未见走/跑时 F9 同步差异。
- idle 无呼吸（为消除“飘”刻意不加）；如需 1px 呼吸可后续加。
- 未合 main、未替换用户 76C28B46、未动 DB/共享服；Cow 仍主动10/5由 lead 回滚。

## 5. 交付
- 提交：`2bf32be`；exe SHA `FE85FA5AB1991AE62EC0D183760476109F049DA6B65E00FE8D644372040B5DA1`。
- 证据：`motion-run2/`、`motion-diag/`、`motion-final/motion-contact-sheet.png`、`motion-self/`；脚本 `D:\BuildTools\qa-hud\trace-santa.ps1`、`verify-visual2-self.ps1`。
- 待 QA task-57 独立验收后由 lead 决定合并。
