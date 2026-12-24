# task-47 M2.2 独立复核报告（04049b5 / 595b013 / 3dd3c0c）

## 结论：**通过**（含非阻断/残余；近场 hide/show/OFF 独立实机验证通过）
- 未改源码；未动用户 gm-client(76C28B46)/共享服/真实DB；仅使用隔离 m22legacy env/隔离客户端/临时DB。
- 证据：`D:\BuildTools\qa-m22\near\`（独立近场轮 A–K 截图、result、GM trace、observer trace、audit seq1–18）；`D:\BuildTools\qa-display\m22-selftest-rerun.txt`、`m22-layout-rerun.txt`；gm-client 原始 `docs/gm-client/evidence/m2.2/dual/`。

## 1. 静态/证据复核（gm-client seq5–11）
- HEAD `04049b5`（595b013 代码 + 3dd3c0c 断线加固 + docs/evidence）；报告 §7/§8 与 audit/trace 一致：
  - seq5 GM_MODE_ON ACK gm=1 hidden=0；seq6 HIDE nearby=1；seq7 WHO count=2 shown=2；seq8 WHERE x=3856 y=4656 hidden=1；seq9 SHOW restoring=1 nearby_before=0；seq10 HIDE nearby=1；seq11 OFF hidden_cleared=1。
  - 全部 `OK`；WHO 审计仅 count/shown，无名单/token/密码/HMAC。
  - observer trace `chars` 51→50→51→50→51（visible=22 不变；GM 在屏幕外仅 actor 表变化）；GM trace 的 `hit=7/8/9` 与 ACK op4/6/7/5/4/2、nonce/seq 对应。
- **独立重跑**：`GmDevSelfProtocolTest-m22.exe` → **RESULT: PASS (failures=0)**，56 个 ok（含 NOT_IN_GM_MODE、WHO/WHERE、hide/show/幂等/OFF hidden_cleared、reset、审计 fail-closed、no token in audit 等）；`GmDevPanelLayoutTest-m22.exe` → **63 checks / 0 fail PASS**。
- **协议/安全代码审阅**：
  - 新 ACK 1120B（hidden+payload1024）；客户端 `OnAck` 按 `offsetof(hidden)` 前缀兼容旧92B ACK（memset+min copy），校验 magic/version/op(1..7)/pending nonce/op；新 op 在旧 server 得 UNSUPPORTED；HMAC/±120s/nonce 重放/per-cn 角色绑定沿用并通过 selftest。
  - hide/show 要求 gmMode=ON（否则 NOT_IN_GM_MODE+审计不改状态）；先审计成功再改状态；幂等；ON/OFF 清 hidden（OFF hidden_cleared=1 并恢复可见）；`ResetSession`/角色变化/断线清会话；`GmDevSelfIsHidden` 校验 gmMode+hidden+当前 cn 角色名匹配（防死/复用 cn 残留）。
  - `Area.cpp`：hide 仅对同图其他已连接 PC 双向 `EraseConnectionAreaEntry(type1)` + USER_REMOVE，不动 NPC/Item 边、不动 HP/bAlive/viewtype；show 仅对 ADD_AREA_X/Y 内 PC 重建双向 pair + USER_ADD（hadReverse 时显式补发）；`EnsurePlayerAreaPair` hidden 门禁；`CastMe2Other`/`SendAddArea` hidden 过滤；`CleanUpConnection` 调 GmDevSelfResetSession。
- WHO/WHERE payload：本图在线角色/坐标/自身/坐标/隐身/地图；最多12条（shown）；审计仅计数；无越权目标参数（只影响自身 cn）。

## 2. 独立近场双端实机（m22legacy env，GM 148ED4C7 + observer 423ED4FC）
- 环境核对：env MapServer `E126FC99…` = `D:\DragonRajaBuild\server-gm-m22-legacy\MapServer.exe`；audit `audit-m22` 原 seq1–11；GM exe `148ED4C7…`；observer test exe `423ED4FC…`（测试去双单实例，不入库/不部署）。
- 近场构造：临时DB把 Obs 位置置到 Rei 旁（seed 3930,4670 → server 实际落点 **3920,4656**；Rei 3856,4656）；未移动 GM；GM/observer 均直登 world（GM2.5s / Obs2.55s）。
- **视觉（observer 屏幕，1280×720）**：
  - `A-observer-both-visible.png`：Obs（中心）与 **Rei（左红披风，屏内）** 同时可见。
  - `D-observer-after-hide.png`：hide 后 **Rei 精灵消失**，只剩 Obs/场景。
  - `H-observer-after-show.png`：show 后 **Rei 重新出现**（同位置）。
  - `I-observer-hidden-again.png`：再次 hide 消失；`K-observer-after-mode-off-restore.png`：GM 模式 OFF 后 **自动恢复可见**。
  - observer trace `chars` 87→86→87→85→86 / `visible` 25→24→25→24→25，与 A/D/H/I/K 一致（近场精灵实际移除/添加，不是仅 actor 数）。
- **GM 面板/WHO/WHERE/OFF**（`near/E-gm-who.png`、`F-gm-where.png`、trace）：
  - auto ON ACK seq12；hide hit7→op4 seq13 nearby=1；WHO hit8→op6 seq14 `count=2 shown=2`，面板显示 `在线2人/自己 Rei(3856,4656)·隐身/其他 Obs(3920,4656)`；WHERE hit9→op7 seq15 x3856 y4656 hidden=1；show hit7→op5 seq16 restoring=1；再 hide→seq17；OFF hit4→op2 seq18 hidden_cleared=1。
  - audit seq12–18 全部 OK（完整2端审计见 `near/audit-gm-server-audit-scholium2.jsonl`）；无 token/名单。
- **HP/死亡副作用**：近场截图 GM 血条/HP 7078/7078 保持；未出现 GHOST/死亡/掉落；hide/show 仅改 area 边与观察者 actor；selftest 覆盖 HP/bAlive/viewtype 未改。
- 房间/切窗：observer 始终 foreground 截图；双端关闭正常；无 QA 进程残留。

## 3. 阻断/非阻断与残余
- **无阻断项**：近场精灵消失/恢复、actor数、WHO/WHERE、OFF自动恢复、审计、协议/自检均通过。
- **语义（报告已披露，非缺陷）**：hidden GM 自身也看不到其他玩家；隐藏期间 GM 的玩家聊天/动作 area 广播被抑制（CastMe2Other return）；观察者看到 GM 消失且不在 actor 表，无法正常选中。
- **残余/未直测**：
  1. 按名 whisper/邮件等非 area 定向直发未逐一过滤（报告 §4）；普通客户端不可见时通常无法选中，伪造/直发为后续加固项。
  2. 死亡时不会自动取消隐藏（无死亡钩子）；本次未触发死亡；HP/bAlive/viewtype 未改，无死亡/GHOST 副作用观察。
  3. 真实断线/切图恢复仅 selftest + CleanUpConnection 代码确认，未做真断线/切图实机。
  4. 观察者攻击/侦鬼/AOE 直接发包未实测；近场已证明 actor 不在观察者 actor 表/不可见；无死亡/HP副作用。
  5. 1920×1080 视觉未测；observer exe 为测试去单实例（不部署）；近场为在临时DB预置 Obs 位置（仅测试）。
  6. 旧客户端/旧 server ACK 兼容为代码+selftest覆盖，未做旧客户端连新 server 实机。
- **建议**：M2.2 可通过；残余项列入后续（定向包过滤/死亡消除隐藏/断线切图实机/1920）。
