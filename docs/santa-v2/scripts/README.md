# character-template — 角色模板一次生成工具包

配套 DSH skill：`C:\Users\DELL\.dsh\skills\character-template-generation\SKILL.md`
（`name: character-template-generation`；先加载 skill 再按流程操作）。

一次生成 2D 角色 **8 方向 × 6 状态**（idle/walk/walkB/battle/attack1/attack2）raw RGBA 模板：
以每方向 idle 身体像素为唯一画风基准，做脚踝支点姿态（前倾/后仰/下蹲），程序化绘制
调色板武器并**握在手套中心**、手盖在杖上、抬杖在头后不穿脸；所有状态统一用
**idle 脚底中心** 锚点 + `drawH=65*bboxH/idleBBoxH`。自带自动校验与 before/after 证据图。

## 文件

| 文件 | 作用 |
|---|---|
| `generate_template.py` | 生成器（CLI + 可 import）：`--config templates/santa.json [--out-dir ...] [--source-dir ...]` |
| `verify_template.py` | 自动验收：281 项检查（body/face/grip/clip/ground/pose/anchor）；退出码 0=全过；写 `verify_report.txt`、`verify.json`、`anchor_table.md` |
| `make_sheets.py` | before/after 对照图 + 65px 游戏尺度 + 脚底十字线图 |
| `templates/santa.json` | Santa 参数（手位/朝向/武器调色板/三种姿态）；新角色复制后改 |
| `templates/_example_character.json` | 字段说明版空模板 |
| `audit_before.py` | 基准审计：旧素材脚底漂移/穿脸/握点复现（本次用，路径可改） |
| `idle_zoom.py` | 生成 8 向 idle 放大网格图，选手套坐标用 |
| `evidence/` | 本次运行的 `meta.json`/`verify*`/`anchor_table.md`/`before_analysis.json`（工作副本） |

## 一条命令（本次 Santa，已实际执行）

```powershell
$py='C:\Users\DELL\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
$T='D:\DragonRajaGM\tools\character-template'
& $py "$T\generate_template.py" --config "$T\templates\santa.json"
& $py "$T\verify_template.py"   --config "$T\templates\santa.json" --out-dir D:\BuildTools\santa-v2-assets\out --evidence-dir D:\BuildTools\santa-v2-assets\evidence
& $py "$T\make_sheets.py"       --before-assets D:\DragonRajaClient\data --after-assets D:\BuildTools\santa-v2-assets\out --evidence D:\BuildTools\santa-v2-assets\evidence
```

- 生成输出：`D:\BuildTools\santa-v2-assets\out\gm_santa_v2_{battle,attack1,attack2}.rgba` + `meta.json`
  （idle/walk/walkB 原样复制，不重绘；共享 `D:\DragonRajaClient\data` 只读）。
- 校验输出：`evidence/verify_report.txt`（本次 **281 PASS / 0 FAIL**）、`anchor_table.md`、
  `anchor_before_after.png`、`after_all8x6.png`、`before_after_action_all8.png`、
  `action_before_after_8dir.png`、`after_game_scale_all8x6_3x.png`、`before_game_scale_all8x6_3x.png`。
- 集成：把 3 个 raw 拷到 `服务端\Client\Debug\`，客户端 `GmDevVisual.cpp` 需含 SANTA-V2 规则
  （`ComputeIdleAnchors()` + 所有状态统一 `drawH/anchor` + 影子按 idle 宽度）。

## 新角色怎么改

1. 准备 8 向 idle/walk/walkB raw（同一角色/同一画风；AI 生图规范与提示词见 SKILL §3）。
2. 复制 `templates/santa.json` → `templates/<name>.json`：
   - `prefix`（文件名前缀）、`source_dir`/`out_dir`；
   - `hand[8]`：每向持械手手套中心（用 `idle_zoom.py` 输出的放大网格图目检）；
   - `cane` 调色板/粗细/钩半径；`poses` 三种姿态参数（见 SKILL §5）。
3. 跑上面三条命令；`verify_template.py` 0 FAIL + 目检证据图；按 SKILL §7 清单验收。
4. 客户端若新角色不走 Santa 分支，把 `ComputeIdleAnchors`/锚点规则移植到该角色绘制函数。

## 本次结果（2026-12-26，fix/santa-v2）

- 锚点漂移（8 向 × 6 状态脚底中心屏幕 x 误差极差）：**5.74px → 1.00px**（max|err| 0.50px，容差 ≤1.0px；垂直静态 0，步态 bob 1px）。
- 穿脸：battle/attack1 头部区域改动 **0 px**（旧 828–3977 px）。
- 握持：24/24 战斗格手套像素盖在杖上（288–320 px），杖在握手外 14–32px 环带可见（≥160 px）。
- 姿态：battle 钩顶高于帽顶 2–14px 且底端离地 35–42px；attack1 钩顶高于帽顶 22–35px + 后仰 4–14px；attack2 钩底距靴底 0–9px + 下蹲 7% + 向挥击方向倾 13px。
- 画风：`diff_outside_cane_hand = 0`（身体 = 经姿态变换的 idle 原像素）；idle/walk/walkB 与源逐字节相同；共享 data 哈希未变。
- 残余：attack2 的 dir2/dir6 受 192 格宽限制，武器比其它方向短（约 100px vs 140px）；Seedance MCP 不可用，未重新 AI 绘制基础身体；实机由独立 QA 复核。
