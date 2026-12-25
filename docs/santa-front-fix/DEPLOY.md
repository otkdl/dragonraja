# SANTA-FRONT-FIX 部署清单（本轮未执行部署）

生成/证据根：D:\BuildTools\santa-front-fix-assets\ ；worktree：D:\Dragonraja-worktrees\fix-santa-front（分支 fix/santa-front）

## 产物
- exe: D:\BuildTools\santa-front-fix-build\out\dragonraja-gm.exe
  SHA-256 0A9C134F3C931B8FF96B7B66783CC78477F302EB3944CF12060DD8DE706E31CD  4,531,712 bytes (GM_DEV_BUILD, resources)
- raw: D:\BuildTools\santa-front-fix-assets\out\gm_santa_v2_{battle,attack1,attack2}.rgba
  battle  A3E943560A3C4F7748227D4EFDEBF0471451342A566E611CAE60FFFABDBF8D3D
  attack1 4A7EFC7B8D37E67531D62B95A574A61F88A2AD0C1BC71B4227FD827CD88E82AD
  attack2 2E613ABA8CC3082B5C52FA3C4505527050ACDBA1A3B37E3CEE12F61686D6730B
- 源码: 服务端\Client\Debug\GmDevVisual.cpp（仅 dir0 combat drawH + anchor）；raw 已提交在 服务端\Client\Debug\。

## 部署步骤（待 lead 批准；不覆盖共享前先备份）
1) 备份目标 gm-client\dragonraja-gm.exe 与 data\gm_santa_v2_{battle,attack1,attack2}.rgba。
2) 复制 exe -> <gm-client>\dragonraja-gm.exe
3) 复制 3 个 raw -> <gm-client>\data\（注意当前 gm-client\data 是指向 D:\DragonRajaClient\data 的 junction，即共享数据目录；本任务未写）
4) 启动验证：F9 自绘模式、正面 idle vs battle vs attack1/attack2；8 方向 spot check；ON/OFF/免伤/aggro/F9 原生/[GM]+原生标签。
5) 回滚：baseline\ 旧 raw + 旧 exe；或 worktree a9ade05 的旧 raw。

## 未变（不需部署）
gm_santa_v1.rgba、gm_santa_v2_{idle,walk,walkB}.rgba、服务端/DB/INI、main。
