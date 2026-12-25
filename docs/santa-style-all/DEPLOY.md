# SANTA-STYLE-ALL 交付/部署/回滚清单（本轮未部署）

## 新 exe
- 源: D:\BuildTools\santa-style-unify-build\out\dragonraja-gm.exe
- SHA-256: C7A229B5DE1600CBC8993204C3CBAC4DD7901AC18C30C0BEDAF84C7317205BBE
- 大小: 4,548,608 bytes; 模式: GM_DEV_BUILD (resources=true); gitHead=5d298d4 (+4 dirty files)

## 新 raw（必须 3 个一起部署；idle/walk/walkB/v1 未变，不部署）
| 文件 | 源 | 目标 | SHA-256 | 大小 |
|---|---|---|---|---|
| gm_santa_v2_battle.rgba | D:\BuildTools\santa-style-unify-assets\out\ | <gm-client>\data\ | 280FA0CF322E36FE7566B670CD4FC344D937F940FDF100D69A1FE16E1C55CE4A | 2,359,296 |
| gm_santa_v2_attack1.rgba | 同上 | 同上 | 8E9E6E6583E524A470D1E721BB84A6CD39FB3CC3E4263C6BBC1497C5048A5E0C | 2,359,296 |
| gm_santa_v2_attack2.rgba | 同上 | 同上 | 5F3E4B036598034010CAF9A5058151B5901153217FB5154FD7DC231082569B58 | 2,359,296 |

注意: <gm-client>\data 是 junction -> D:\DragonRajaClient\data（共享）；部署前先备份旧 exe/旧 raw；本轮**未**写入共享。
部署后核对: idle BD87019268940FDB44EA6729E352F2D4233EB2163310E6F0699994DB1D559B43; walk 938A854A8E0A23346497BFEBB7714B8359EFAB14FE2A4A7B89766F07E3D5793C; walkB 395B130E7B4F75B3734E19068F7D9A271AA83C860FF12E8591AF012A844D2795 应保持不变。
回滚（task-92 版 3 raw）: git checkout 5d298d4 -- 服务端/Client/Debug/GmDevVisual.cpp 服务端/Client/Debug/gm_santa_v2_{battle,attack1,attack2}.rgba（或 D:\BuildTools\santa-front-fix-assets\out\; exe 用 santa-front-fix-build\out\dragonraja-gm.exe 0A9C134F...）。
回滚（task-92 之前全旧写实 action，仅候选需确认）: 拷 D:\DragonRajaGM\docs\refs\gm_santa_v2_{battle,attack1,attack2}.rgba 到 data。