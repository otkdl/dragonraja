# GM 开发客户端工具（M0）

位于 `feature/gm-dev-client` 分支，与普通客户端/普通构建完全隔离。M0 只做基线构建、独立客户端目录、启动器雏形与盘点；M1 源码方案见 [`docs/gm-client/M1-实现方案与验收清单.md`](../../docs/gm-client/M1-实现方案与验收清单.md)，M0 证据与盘点在 [`docs/gm-client/M0-基线隔离与盘点报告.md`](../../docs/gm-client/M0-基线隔离与盘点报告.md)。

## 文件

| 文件 | 用途 |
|---|---|
| `build-gm.ps1` | 独立 Win32 构建：源码快照到 `D:\DragonRajaBuild\client-gm-x86\source`，编译/链接/资源/构建信息；`-DevMode` 才加 `/DGM_DEV_BUILD`（M1） |
| `setup-gm-client.ps1` | 创建 `D:\DragonRajaGM\gm-client`：6 个大型只读 junction + 9 个本地可写小目录 + 根文件 + 启动器 |
| `gm-launcher.ps1` / `start-gm-client.cmd` | 启动器：本机校验、token、`gm-dev.txt`、管理口发现、服务检查、启动 |
| `../../docs/gm-client/**` | M0 报告、M1 方案、证据（截图/result/build-info/CSV） |

## 常用命令

```powershell
# M0 main 基线（未改客户端，带资源）
powershell -NoProfile -ExecutionPolicy Bypass -File D:\DragonRajaBuild\client-gm-x86\build-gm.ps1 `
  -WithResources -OutputName dragonraja-baseline.exe -Jobs 8 -DeployDir D:\DragonRajaGM\gm-client

# 首次准备/校正 GM 客户端目录（幂等）
powershell -NoProfile -ExecutionPolicy Bypass -File tools\gm-client\setup-gm-client.ps1

# 启动（默认为窗口 1280x720；-Fullscreen 用 -f；-DryRun 只打印计划）
D:\DragonRajaGM\gm-client\start-gm-client.cmd
D:\DragonRajaGM\gm-client\start-gm-client.cmd -DryRun -NoServerCheck
```

构建根：`D:\DragonRajaBuild\client-gm-x86\`（`out/` 产物、`logs/`、`source/` 私有快照、`obj-baseline/`、`obj-gm/`、`evidence/`）。普通构建 `D:\BuildTools\client-x86\build.ps1` 与 `D:\DragonRajaClient` 不修改。

## 隔离要点（M0 实测）

- `D:\DragonRajaGM\gm-client` 只读 junction：`Char`、`data`、`effect`、`map`、`object`、`sound`（6 个）。
- 本地可写副本：`character`、`CustomerService`、`skill`、`event`、`magic`、`script`、`Item`、`itemdata`、`itemtable`（9 个）。登录会写 `character\*.qm2`、`skill\skill.bin`、`CustomerService\*.log`；放本地避免写穿共享 `D:\DragonRajaClient`（M0 首次全 junction 曾写穿，已修复并复测：共享目录运行前后文件清单/大小/mtime 完全一致）。
- M4 地图编辑前**不要**用旧 Map Attr/MapObject 工具直接写 `map` junction；需先做本地可写地图副本/overlay。
- `gm-token.txt` 为本机随机 32 字节 hex；不入库/不打印/不进审计；`gm-dev.txt` 是键值配置，普通 Release 不读（M0 实测 `GetMenu=0`）。
- 旧 `dragonrajaonline_hongdoit.txt` 不再被任何构建读取；GM 构建不启用旧 `SystemMenuProcess` 与无鉴权 debug CMD。

## 启动器参数

`-Fullscreen`（`-f`）、`-DryRun`、`-NoServerCheck`、`-StrictServer`、`-Wait`、`-Executable <name>`、`-ServerRoot <path>`（默认 `D:\DragonRajaServer`）。日志写 `gm-client\launcher.log`、`last-launch.json`、`gm-admin-ports.json`。`-NoServerCheck` 只跳过 Agent/Proxy 端口告警，不影响管理口发现与 `gm-dev.txt` 生成。

## 已知边界

- M0 的 `dragonraja-baseline.exe` 是未改 main 客户端：即使 `gm-dev.txt` 存在也没有 GM 菜单/通道（这是预期；`GetMenu=0` 证明 Release 不读 dev 配置）。
- `SafeMem_040317.exe` 未随仓库提供，仅被排除的 `SecuritySystem.cpp` 引用；`build-gm.ps1` 只在私有构建快照放 0 字节占位供 `rc` 通过。
- 中文 GM 菜单与 `[GmDev]` 服务端通道属于 M1，尚未实现；本轮未改客户端/服务端源码。
