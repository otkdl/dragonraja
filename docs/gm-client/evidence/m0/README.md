# M0 证据索引

本目录是 `M0-基线隔离与盘点报告.md` 的随附证据（run2 = 修复可写目录后的最终运行）。原始、完整的证据在 `D:\DragonRajaBuild\client-gm-x86\evidence\`（未全部入库）；构建日志/产物在 `D:\DragonRajaBuild\client-gm-x86\`。

| 文件 | 内容 |
|---|---|
| `01-login.png` | run2 登录页（1280×720 窗口；顶部无 Win32 菜单，`GetMenu=0`） |
| `03-char-select.png` | run2 选角页（Rei / Lv.13） |
| `05-world.png` | run2 进图后：`新手村(158,126)`、主角/HUD 可见 |
| `06-world-moved.png` | run2 点击移动后：`新手村(164,123)`、主角移动、怪物出现 |
| `result.txt` | `verify-baseline-login.ps1` 的完整 run2 输出（窗口/菜单/时间/移动/关闭） |
| `build-info-baseline.json` | 构建信息（gitHead `be3d608`、defines、SHA256 `4F76145F…C0EA3D`、字节数 4,350,464、PE/资源见报告） |
| `shared-client-unchanged.json` | 对 `D:\DragonRajaClient\client-manifest.json` 15,911 项的 SHA256 核对结果（15,909 一致；`dragon.ini`/`dragonraja.exe` 为 M0 前既有差异） |
| `shared-state-run2-compare.txt` | run2 前后共享客户端 15,919 个文件 `路径|大小|mtime` 清单完全一致（0 差异） |
| `old-gm-menu-inventory.csv` | `IDC_DRAGON` + `IDR_GM` 136 行逐项盘点（可复用/需改造/空壳/缺失 + 依据） |
| `gm-dev.txt` | 启动器生成（不含 token；token 在 `D:\DragonRajaGM\gm-client\gm-token.txt`，未入库） |
| `../..` 外的原始文件 | `D:\DragonRajaBuild\client-gm-x86\evidence\m0-baseline-launch\`（run2 全部 7 张截图：含输入/选城页）、`…\m0-baseline-launch-run1\`（run1）、`…\m0-baseline-launch-console.log`、`……-run1.log`、`…\build-baseline-console.log`、`…\shared-state-before-run2.txt`、`…\shared-state-after-run2.txt`、`…\old-menu-items.json`、`…\old-menu-id-refs.txt` |

## run2 时间线（`result.txt`）

- 05:06:09 启动器开始；05:06:10 启动 PID 5356（`dragonraja-baseline.exe -w`，cwd=`D:\DragonRajaGM\gm-client`）
- 窗口 `DRAGONRAJA_CLASS` / `DragonRaja Online`，client 1280×720；`GETMENU=0`、`MENU_ITEM_COUNT=0`
- 同时存在 `gm-dev.txt` 与旧 `dragonrajaonline_hongdoit.txt`（旧 txt 仅本轮临时放入，跑完删除）→ 仍然 `GetMenu=0`，证明 Release 不读 dev 配置
- 05:06:43 左右点击“最近离线”；`WORLD_VISIBLE=True t_ms=3022`；点击移动后 `WORLD_MOVABLE=True t_ms=6385`（质心移动 64.0 px、diff=15534）
- 05:06:52 左右 `CloseMainWindow=True`；`process_still_running=False`

> 截图来自本机 1920×1080 桌面上的 1280×720 窗口抓取；`02-login-filled.png`、`04-city.png` 含登录输入/选城画面，只保留在 `D:\DragonRajaBuild\client-gm-x86\evidence\`，未入库。
