# M1 证据索引（GM 开发客户端 / AdminControl GM 通道）

原始证据目录：`D:\DragonRajaBuild\client-gm-x86\evidence\`（`m1-client`、`m1-admin-selftest`）；本目录是入库的精选副本。完整说明见 `docs/gm-client/M1-实施与自检报告.md`。

## 最终构建（本目录证据对应）

| 产物 | 大小 | SHA256 |
|---|---:|---|
| `dragonraja-gm.exe`（`D:\DragonRajaGM\gm-client\`，最终） | 4,395,008 | `86BF0880D4D8BFE68075BC923160A9844B38612895B769B1E4BEF9A61CBD042E` |
| `dragonraja-baseline-m1check.exe`（非 GM 回归） | 4,350,464 | `448EBFCE67CF7A424BC826A46ED6FD4FB6F77F72EC35DB8E8A62CA6B25EC915A` |
| `MapServer.exe`（`D:\DragonRajaBuild\server-gm\`，**未部署**） | 1,580,544 | `A2A223130F4A722B12C4F2584E10DAA2318B444DF83BE5D55A2E7654507F63B2` |

`build-info-gm.json` / `build-info-baseline.json` 记录构建时 gitHead=`736e6d4`（+未提交 M1 改动）；最终 GM exe 的 `builtAtUtc=2026-12-23T22:16:15Z`。

## 文件

| 文件 | 内容 |
|---|---|
| `01-gm-window-login.png` | 带菜单的完整窗口（1296×779）：顶部 6 组中文菜单 + 1280×720 登录页 |
| `02-gm-client-login.png` | 客户区 1280×720 登录页 |
| `03-gm-menu-open.png` | `GM` 菜单展开；首项动态“GM 状态：未自检 \| 地图：- \| 预览：0（点击查看）”；可点/灰项 |
| `menu-dump.txt` | 菜单文字（`GetMenuStringW`）与 GRAYED 状态（`GetMenuState`） |
| `status-dialog-login.txt` | 登录页“连接与状态...”对话框全文（config/token 隐藏/4 口 ERR/审计目录） |
| `status-dialog-world.txt` | 进图后状态：当前角色 Rei、当前地图 SCHOLIUM2、当前地图管理口 15830、预览 0、4 口 ERR |
| `about-dialog.txt` | “关于 GM 客户端...”对话框全文（最终 exe） |
| `06-world.png` | 进图（新手村 178,125；Rei Lv.13；HUD） |
| `07-world-moved.png` | 点击移动后（坐标/人物位置变化） |
| `08-world-final.png` | 移动后最终画面（关闭前） |
| `result.txt` | 最终一次 `verify-gm-client-m1.ps1 -Launch -CloseAtEnd` 完整输出（最终 exe `86BF…`） |
| `regression.txt` | 最终 baseline 无菜单；GM exe 无 `gm-dev.txt` 无菜单 |
| `shared-client-unchanged.json` | 共享 `D:\DragonRajaClient` 核对：15,911 项、mismatched=2（dragon.ini/dragonraja.exe）、extra=8 —— 与 M0 存档一致 |
| `gm-dev.txt` | 启动器生成的配置模板（不含 token；含 `gm_audit_dir=D:\DragonRajaGM\audit`、`gamemakemode=0`） |
| `m1-admin-selftest/selftest-out.txt` | AdminControl GM 自检全文：`=== RESULT: PASS (failures=0) ===` |
| `m1-admin-selftest/audit/gm-server-audit-ma_in.jsonl` | 13 条审计样本（5 阶段累计；无 token；字段齐全） |
| `m1-admin-selftest/server-build-summary.txt` | GM MapServer 构建记录（115 objects，未部署） |
| `m1-admin-selftest/server-build-MapServer-cl.log` | 编译日志（36,846 B） |

未入库的原始证据：`evidence/m1-client/archive/occluded-*.png`（自动化时前台被 `Wacom_TouchUser` 抢占抓到的旧登录画面，不作为成功证据）、`evidence/m1-client/build-info*.json` 原文件、`evidence/m1-admin-selftest/GmDevAdminSelfTest.exe`、`selftest token.txt`（自检用假 token，非生产 token）。

## 关键预期与说明

- **旧共享服务下显示 `[ERR unknown command]` 是预期**：4 张共享 MapServer 仍运行旧 `AdminControl`（M1 未部署新 exe）。GM 正向 `OK` 路径（PING/STATUS/WHO）、token 热轮换、审计、fail-closed 由隔离 `GmDevAdminSelfTest` 覆盖。真实 MapServer 部署后，状态框应显示 `[OK] … map=…`。
- **`gamemakemode=0`**：旧 `_DEBUG` 本地标志，不是 GM 授权；M1 未启用。
- **截图/自动化局限**：`04-login-filled.png`、`05-char-select.png`、`06-city.png` 在最终运行中短暂抓到菜单/旧画面（前台被抢），已归档而不入库；`result.txt` 的“character-select visible/ city-select visible”判别可能来自菜单/画面切换误报。最终 `06-world.png`、`07-world-moved.png`、`status-dialog-world.txt`（Rei/SCHOLIUM2/15830）与 `WORLD_VISIBLE=True`/`WORLD_MOVABLE=True`/`CloseMainWindow=True` 证明登录进图/移动/关闭成功；建议 QA 用真实键鼠复核中间画面。
- **无 token 泄露**：`status-dialog-*.txt` 只写“令牌有效（已隐藏）”；self-test `token_leak=0`；audit 13 行不含 token；`gm-dev.txt` 只含 `gm_token_file=gm-token.txt`。
- **未部署 / 未重启**：`D:\DragonRajaServer` 运行实例、AgentServer、MockProxy、共享 4 MapServer 均未动；部署/回滚步骤见 M1 报告 §8。
