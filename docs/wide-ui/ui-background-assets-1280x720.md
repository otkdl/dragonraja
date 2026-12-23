# Dragonraja 1280×720 UI 背景素材需求与生图规格

> 任务：DR-WIDE-ART-001（task-14）｜整理：docs-release｜状态：**需求与规格，尚无成品，未接入客户端**

## 给 lead 的摘要

本清单覆盖已确认审计的 **10 项**：**6 张 P0 全屏底图必须首轮新绘**；P1 两项中，`start_etc.dat#29`（游戏说明）建议次轮新绘，底部 HUD 条已由 B3 程序化补底，仅保留为可选美术替换；P2 两项只列候补规格，待确认实际使用后再排期。因此，**必须新绘 7 张**（6 张 P0 + 游戏说明页），**可选 1 张**（HUD 条），**候补 2 张**（致谢、StartLogo）。建议产出顺序：**登录 → 加载 → 选角 → 创角基础 → 选城 → 连接**，再做游戏说明；HUD 美化插空，P2 最后。

统一方案是旧 UI 按 **1:1 原像素**留在中央，只新增外围背景，不拉伸、不重排、不重画旧控件。对生图模型的要求只是“补边”；每张的最终母版必须把原图原像素合成回去，**不能把模型生成的整图直接当成品**。本文没有声称已生成任何图片、已打包或已在游戏内验收。

## 1. 口径、依据与坐标

### 1.1 事实来源与已做核对

- 素材清单、优先级、原图尺寸、B3 程序化补底及 P2 待定状态：来自 lead 下发的 task-14；B3 运行效果未由 docs-release 重新实测。
- 素材路径位于现有完整客户端的 `D:\DragonRajaClient\data\`，相对路径记为 `data/...`；这些运行资源不在主工作区源码树中。
- docs-release 只读解析了实际 `.dat` 的文件头和帧索引，确认下表路径存在、索引存在且声明尺寸相符：`loading.dat` 为 800×600；八张 799×600 的候选/使用帧实际为登录、选角、`start_etc` 的 #18/#29、选城、连接、致谢及 StartLogo；HUD 为 799×109。解析只用于核对事实，不是解包/回封工具交付。
- 使用入口行号来自当前主工作区源码；文件名、帧号到菜单图片类型的对应关系沿用 task-14 的审计结论。`mytypes.h:84-85` 仍定义旧基线 `SCREEN_WIDTH=800`、`SCREEN_HEIGHT=600`。
- 各节风格关键词来自对既有帧的只读预览；生图时仍应把原图作为参考输入，不能只靠文字复刻。

### 1.2 画布、原点与外扩带（建议，待实现冻结）

坐标 `(x,y)` 均指 1280×720 母版的左上原点，单位是原生像素。**推荐统一取旧 800×600 逻辑框的左上角为 `(240,60)`**，不重采样旧图；799 宽素材少掉的 1 列由右侧新增背景补齐。

| 原图 | 建议母版 | 原图左上角 | 原图像素覆盖（含端点） | 仅新增的外围背景 |
|---|---|---|---|---|
| 800×600 | 1280×720 | `(240,60)` | x=240…1039，y=60…659 | 左、右各 240，上、下各 60 |
| 799×600 | 1280×720 | `(240,60)` | x=240…1038，y=60…659 | 左 240、右 241，上、下各 60 |
| 799×109（HUD 特例） | **1280×109** | `(240,0)` | x=240…1038，y=0…108 | 仅左 240、右 241；不向上下扩成 720 |

说明：

- “居中”存在整数取整。推荐 `(240,60)`；若实现最终选 `(241,60)`，必须统一冻结并同步修订验收偏移，不能在批次中混用。
- **整块原图都是安全区**。标题、文字、按钮、人物、纹章、版权字样等是原图内容，原样保留是允许且必须的；“禁止假文字/假按钮/假 logo”限制的是**新生成的外围区域**，不是要求擦除旧图已有的内容。
- 蒙版只覆盖原图之外的待生成区域，不能把模型重绘或羽化的像素带入安全区。接缝的亮度、纹理、线条需向原边缘自然续接。
- 本轮只定 1280×720，不把 1920×1080 或更高分辨率算作已覆盖。

## 2. 优先级与制作范围

| 编号 | 优先级 | 资源与帧 | 原尺寸 | 画面/用途 | 建议目标 | 新画结论 |
|---|---|---|---|---|---|---|
| P0-1 | P0 | `data/loading.dat`（单图，无索引） | 800×600 | 启动/加载标识页 | 1280×720 | **必须新画，首轮** |
| P0-2 | P0 | `data/NewStartLoginMenu.dat#0` | 799×600 | 登录 | 1280×720 | **必须新画，首轮** |
| P0-3 | P0 | `data/NewSelectCharacter.dat#0` | 799×600 | 选择角色 | 1280×720 | **必须新画，首轮** |
| P0-4 | P0 | `data/start_etc.dat#18` | 799×600 | 创建角色基础页 | 1280×720 | **必须新画，首轮** |
| P0-5 | P0 | `data/NewSelectMap.dat#0` | 799×600 | 选择出生城镇 | 1280×720 | **必须新画，首轮** |
| P0-6 | P0 | `data/NewConnecting.dat#0` | 799×600 | 连接/过渡页 | 1280×720 | **必须新画，首轮** |
| P1-1 | P1 | `data/start_etc.dat#29` | 799×600 | 游戏说明（INTRO） | 1280×720 | **建议次轮新画** |
| P1-2 | P1 | `data/NewMainInterface.dat#0` | 799×109 | 底部 HUD 条 | **1280×109** | **不强制新画**；B3 已有程序化补底，可选美术替换 |
| P2-1 | P2 | `data/NewShowCredit.dat#0` | 799×600 | 致谢页 | 1280×720 | 候补；待确认使用，不排期 |
| P2-2 | P2 | `data/StartLogo.dat#0` | 799×600 | 启动标识/标题候选 | 1280×720 | 候补；待确认使用，可优先复用旧图，不排期 |

**复用关系：**所有项都复用原图作为中央内容，不能用旧图拉伸、裁切或镜像充当宽幅成品；HUD 的程序化补底已能兜底，不等待美术；P2 在用途确认前保留旧样，若后续启用可先评估旧图居中加简洁底色是否足够。只有 6 张 P0 与 P1 游戏说明属于本轮承诺的人工新绘背景。

## 3. P0：六张必须首轮新绘的全屏底图

### P0-1｜加载标识页 `loading.dat`

- **文件/尺寸/目标：**`data/loading.dat`，单张精灵，800×600 → 1280×720；原图贴 `(240,60)`，四周外扩左/右各 240、上/下各 60。
- **使用入口：**`PutStartLodingImg()` 加载 `./data/Loading.dat` 并按屏幕中心绘制，见 [SmallMenu.cpp:5274](../../服务端/Client/Debug/SmallMenu.cpp#L5274)-[5285](../../服务端/Client/Debug/SmallMenu.cpp#L5285)；属于启动/加载标识画面，不是带进度条的连接页。
- **必须保留：**整张原图均为保护内容：暖象牙/赭色龟裂石面或羊皮纸质感底、中央深色巨型公会/龙徽与 `DRAGON RAJA` 字样、两处红色龙形标记、底部合作方 logo、网址及版权小字。不得重排、重绘、翻译或删减这些已烘入的内容。
- **新背景风格：**只在四周接续暖象牙、米黄、赭褐裂隙与局部浅灰磨损的石质/纸面纹理，保持颗粒尺度和光照过渡；外围更安静，不再放第二个徽章或品牌焦点。
- **禁止：**新增任何文字、字母、数字、假 logo、水印、按钮、图标、界面边框；不得复制、镜像或拼贴中央徽标；不得把原有赞助商标识向外重复；不得拉伸或明显模糊。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Outpaint/extend only the outer background of the attached 800×600 title screen to a full-bleed 1280×720 (16:9) opaque RGB image. Keep the entire original image pixel-for-pixel intact at 1:1, with its top-left at (240,60); do not scale, crop, move, redraw, retype, translate or erase anything inside it. Fill only the surrounding margins with a seamless continuation of the aged, cracked warm ivory and ochre stone-parchment texture and soft pale wear. Match the original grain scale, lighting and tonal falloff at the joins. No new words, letters, numbers, logos, watermarks, icons, buttons or UI; no repeated or mirrored patterns, no hard seams, no frame borders and no black bars.
```

### P0-2｜登录 `NewStartLoginMenu.dat#0`

- **文件/尺寸/目标：**`data/NewStartLoginMenu.dat#0`，799×600 → 1280×720；原图贴 `(240,60)`，左侧新增 240、右侧 241，上/下各 60。
- **使用入口：**`StartMenuSet2()` 以 `MAINSTART_LOGIN_IMG` 注册 `MN_LOGIN`，见 [kh_menuset.cpp:2970](../../服务端/Client/Debug/kh_menuset.cpp#L2970)；账号/密码框、进入、新账号、制作小组、简介、离开等热点在同块 [2974](../../服务端/Client/Debug/kh_menuset.cpp#L2974)-[2989](../../服务端/Client/Debug/kh_menuset.cpp#L2989) 注册。task-14 审计对应到本资源帧 #0。
- **必须保留：**整张原图：上方大字标题与褪色英文标识、冷色玄幻群像/披甲人物与右侧跪坐人物、中央半透明登录面板、账号/密码位置、纵向按钮组、底部版权字样。原图已有的文字、按钮和人物都不改。
- **新背景风格：**续接冷灰蓝、亮白的水墨/水彩冰雪幻想氛围：雾、冰雪崖壁、流动的墨色笔触与上方微暖天光。靠近接缝的裁切人物轮廓只能柔和融入雾中；外围以环境气氛为主，不另造夺目英雄或新面孔。
- **禁止：**不得把登录面板、按钮、标题或版权向两侧复制；新区域不得出现人物新面孔/新角色、怪物、可读文字、数字、符文、假 logo、水印、按钮或输入框；不得用暗角/粗框硬切画面。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Perform background-only outpainting around the attached 799×600 login artwork. Output a full-bleed 1280×720 (16:9) opaque RGB image. Lock the complete original at 1:1, with its top-left at (240,60): do not scale, crop, move, retouch, regenerate, translate or erase any title, logo, character, login field, button or copyright text inside it. Extend only the outer margins with a seamless cool grey-blue and white watercolour fantasy atmosphere: icy cliffs, storm mist and soft pale ink washes; at the joins, fade cropped existing silhouettes gently into fog. No new heroes, faces or creatures; no new letters, numbers, logos, watermarks, buttons, borders or UI widgets; no repeated patterns, hard seams, black bars or vignette frame.
```

### P0-3｜选择角色 `NewSelectCharacter.dat#0`

- **文件/尺寸/目标：**`data/NewSelectCharacter.dat#0`，799×600 → 1280×720；原图贴 `(240,60)`，左侧新增 240、右侧 241，上/下各 60。
- **使用入口：**`MN_SELECT_CHARACTER` 的整屏底图注册见 [kh_menuset.cpp:3058](../../服务端/Client/Debug/kh_menuset.cpp#L3058)；四张角色卡、按钮及命中区见 [3060](../../服务端/Client/Debug/kh_menuset.cpp#L3060)-[3114](../../服务端/Client/Debug/kh_menuset.cpp#L3114)。task-14 审计对应到本资源帧 #0。
- **必须保留：**整张原图：暗色石壁浮雕与中央人物群像、四角赭橙色大理石纹角色信息卡、卡内所有槽位与文字（角色名称、工作、职业等）、底部三个深色按钮及边框。特别是四张卡和底部操作按钮的位置与全套文字原样保留。
- **新背景风格：**向四周接续低饱和的灰绿、灰褐、赭石色风化石窟/石壁浮雕质感：浅浮雕阴刻轮廓、裂纹、岁月磨蚀与柔和深阴影；靠外可逐渐压暗，保持中央界面清楚。只延伸石雕纹样与环境质感，不新绘可辨认的真实人物或雕像脸。
- **禁止：**新生成角色、新面孔、怪物、姓名/字母/数字、假按钮、图标、徽章、UI 框或水印；不得复制四张角色卡、底部按钮或中心群像；不得产生镜像花纹、生硬拼接线或强对比光斑。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Outpaint only the outer margins of the attached 799×600 character-select artwork into a full-bleed 1280×720 opaque RGB image. Keep the entire original at 1:1 with its top-left at (240,60); do not move, scale, crop, redraw, retype, brighten or remove any character card, slot, title, button or artwork inside it. Continue only the surrounding dark, weathered grey-olive and umber carved-stone bas-relief texture, cracks and deep soft shadows, fading toward a restrained outer edge. Do not add new heroes, faces, creatures, names, letters, numbers, icons, buttons, emblems, frames or UI; no mirrored repetition, hard seams, black bars or muddy blur.
```

### P0-4｜创建角色基础页 `start_etc.dat#18`

- **文件/尺寸/目标：**`data/start_etc.dat#18`，799×600 → 1280×720；原图贴 `(240,60)`，左侧新增 240、右侧 241，上/下各 60。
- **使用入口：**`MN_MAKECHARACTER_BASIC` 设为 `(0,0)`、图片索引 18、类型 `START_ETC`，见 [MenuStartSet.cpp:511](../../服务端/Client/Debug/MenuStartSet.cpp#L511)-[515](../../服务端/Client/Debug/MenuStartSet.cpp#L515)；`START_ETC` 加载 `./data/start_etc.dat` 见 [SmallMenu.cpp:6897](../../服务端/Client/Debug/SmallMenu.cpp#L6897)-[6898](../../服务端/Client/Debug/SmallMenu.cpp#L6898)。task-14 审计确认第 18 帧为创角基础页。
- **必须保留：**整张原图：古典神庙式矩形外框、顶/底/两侧雕花檐口和基座、粉褐纹理大理石内壁、缠藤凹槽石柱、上方两处石雕头像、顶部金色中文“人物创建”及中央/两侧的动态角色与属性界面区。不得改框内空白面板、文字或藤蔓。
- **新背景风格：**向外接续古典石构建筑与自然共生氛围：暖玫瑰米色纹理大理石、赭褐/古铜色雕饰、雕花柱头、舒展的常春藤与苔绿、旧金色漫射光。接外侧时延续已有檐口/柱/藤蔓的透视与走线，可画退入阴影的侧廊或相邻石壁；避免把原有矩形框整圈复制成新外框，不重复石雕头像。
- **禁止：**新文字、中文/外文字形、数字、第二套“人物创建”标题、假按钮、槽位、输入框、图标、纹章、logo 或水印；不得改动或重绘原图石像面孔、标题、藤蔓与大理石纹；不得用镜像边框、重复贴砖、拉伸或硬边。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Perform background-only outpainting around the attached 799×600 character-creation artwork. Output a full-bleed 1280×720 opaque RGB image. Preserve the complete original at 1:1 with its top-left at (240,60): do not resize, crop, shift, redraw or alter its marble panels, inscription, carved heads, columns, ivy, borders or slots. Extend only beyond its edges with matching ancient temple architecture: warm rose-beige veined marble, carved stone entablature, receding columns wrapped in green ivy, antique bronze and amber lighting. Continue the existing mouldings outward without duplicating the whole rectangular frame, faces, titles, ornaments or patterns. No new text, glyphs, numerals, logos, buttons, icons, portraits, UI or watermarks; seamless joins, no black bars.
```

### P0-5｜选择城镇 `NewSelectMap.dat#0`

- **文件/尺寸/目标：**`data/NewSelectMap.dat#0`，799×600 → 1280×720；原图贴 `(240,60)`，左侧新增 240、右侧 241，上/下各 60。
- **使用入口：**`StartMapSelectMenuSet()` 用 `NEW_START_MAP_IMG` 注册整屏 `MN_START_MAP`，见 [kh_menuset.cpp:2811](../../服务端/Client/Debug/kh_menuset.cpp#L2811)-[2816](../../服务端/Client/Debug/kh_menuset.cpp#L2816)；由 [3196](../../服务端/Client/Debug/kh_menuset.cpp#L3196) 调用，底部返回/游戏连线/最近离线热点见 [2815](../../服务端/Client/Debug/kh_menuset.cpp#L2815)-[2822](../../服务端/Client/Debug/kh_menuset.cpp#L2822)。task-14 审计对应到本资源帧 #0。
- **必须保留：**整张原图：大幅黄色羊皮纸世界地图、淡黄山峦与白色区域、中文地名和图标/城堡标记、地图细边框、底部三枚深色按钮及其文字，以及地图之外原有的深色石雕底纹。地图和所有地名标记都不得换字、修图或重排。
- **新背景风格：**只向左右和上下接续地图后的暗灰褐石壁环境：风化雕刻壁面、旧石浮雕的柔和阴影、灰橄榄与棕褐旧色调，匹配原边缘受光；外围低对比、无独立焦点。不要延伸羊皮纸、地理轮廓或道路。
- **禁止：**新地名/字母/数字/符号/图例/标记/图标/假按钮/界面/水印；不得把地图、边框或三枚按钮向两侧复制；不得新造地图内容、人物或生物，不做镜像纹理或明显拉伸。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Outpaint only outside the central 799×600 town-selection artwork, producing a full-bleed 1280×720 opaque RGB image. Keep the entire original exactly at 1:1 with its top-left at (240,60); never scale, crop, move, repaint or regenerate the parchment map, place names, markers, stone figures, buttons or any other original pixel. Fill only the outer margins by continuing the dark grey-brown weathered carved-stone relief backdrop with subtle texture, cracks and soft sepia shadows that match the existing edges. Do not extend or copy the map, routes, letters, names, numbers, symbols, banners, frames, buttons or other UI; no new figures, faces, logos or watermarks; no mirrored or tiled texture, hard seams, black bars or blur.
```

### P0-6｜连接/过渡页 `NewConnecting.dat#0`

- **文件/尺寸/目标：**`data/NewConnecting.dat#0`，799×600 → 1280×720；原图贴 `(240,60)`，左侧新增 240、右侧 241，上/下各 60。
- **使用入口：**`MN_LODING` 用 `CONNECTING_IMG` 注册，见 [kh_menuset.cpp:3149](../../服务端/Client/Debug/kh_menuset.cpp#L3149)；其进度叠层字段在相对位置 `(183,82)` 使用同资源的 #1…16 帧，见 [3159](../../服务端/Client/Debug/kh_menuset.cpp#L3159)-[3160](../../服务端/Client/Debug/kh_menuset.cpp#L3160)。这里的 `MN_LODING` 是连接过场，不是 P0-1 的标识页。
- **必须保留：**整张原图：中央白色符文圆弧环绕的黑发尖耳人物、下方金褐色衣袍与白色光点、背景盘错的亮金黄/橄榄色巨树根枝与光雾、左下原有装饰性标识；保留进度条将来叠加的中央区域。此次只改 #0 底图，#1…16 进度等叠层仍是原帧，不得重画。
- **新背景风格：**向外延续金橙、亮黄、橄榄绿与墨线的手绘/水彩玄幻有机形态：盘曲老树根、枝桠、林间暖金逆光、少量白色漂浮光尘；由内向外逐渐变暗、简化，给旧圆环和人物留出对比。不要新造发光法阵、第二个圆环或神像/精灵。
- **禁止：**新人物、新面孔、眼睛、怪物、法阵、圆弧、符文、文字、数字、logo、水印、按钮、界面控件；不得复制中央白环、人物或左下标识；不得用镜像、重复纹样、过曝或黑框收边。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Extend only the outer background of the attached 799×600 connection illustration into a full-bleed 1280×720 opaque RGB image. Lock the complete original at 1:1 with its top-left at (240,60); do not scale, shift, crop, redraw, retype or remove the white rune ring, elf figure, golden trees, logo, progress-gauge area or any original detail. Beyond its edges continue the luminous golden-yellow, ochre and olive ink-and-watercolour organic forest: gnarled roots, branches, warm backlight and a few drifting white sparkles, fading gently to calmer, darker edges. No new characters, faces, eyes, rune circles, symbols, letters, numbers, logos, watermarks, buttons or UI; do not repeat the ring; seamless joins, no hard seam, black bars or frame.
```

## 4. P1：游戏说明与底部 HUD 条

### P1-1｜游戏说明 `start_etc.dat#29`

- **文件/尺寸/目标：**`data/start_etc.dat#29`，799×600 → 1280×720；原图贴 `(240,60)`，左侧新增 240、右侧 241，上/下各 60。
- **使用入口：**`MN_INFO` 的 x/y 为 0、索引 29、类型 `START_ETC`，并设置 `FT_INFO_PUT` 的正文区于相对 `(234,180)`，见 [MenuStartSet.cpp:2061](../../服务端/Client/Debug/MenuStartSet.cpp#L2061)-[2071](../../服务端/Client/Debug/MenuStartSet.cpp#L2071)；登录页的简介按钮转到 `MN_INFO`，见 [kh_menuset.cpp:2985](../../服务端/Client/Debug/kh_menuset.cpp#L2985)。原帧同样由 [SmallMenu.cpp:6897](../../服务端/Client/Debug/SmallMenu.cpp#L6897)-[6898](../../服务端/Client/Debug/SmallMenu.cpp#L6898) 的 `START_ETC` 路径加载。
- **必须保留：**整张原图：浅色受光粗糙洞窟岩拱/岩框、黄绿苔藓与裂隙、中央冷蓝灰至近黑的烟雾洞腔、上方已有金色 `INTRO` 字样及动态说明正文区域。动态正文仍由原叠层绘制，宽屏底图不得侵入或遮挡它。
- **新背景风格：**向四周接续暖米色、砂岩灰、苔绿、赭黄的自然溶洞岩壁与洞顶轮廓，保持石质肌理层次与柔和高光；外围逐步过渡到较暗、较冷的洞窟阴影，压低对比，不与中央正文或旧标题抢焦点。不要将原岩拱整圈重复成多重画框。
- **禁止：**新增任何可读文字、字母、数字、符号、符文、假标题、logo、水印、按钮、图标、额外岩框或 UI；不得重画/翻译 `INTRO` 与说明内容，不新加人物、生物或宝物；不得镜像岩纹、拉伸、硬缝或遮暗正文区。
- **可直接使用的提示词（英文，配合原图/外扩蒙版）：**

```text
Outpaint only outside the attached 799×600 game-intro artwork to a full-bleed 1280×720 opaque RGB image. Keep the complete original at 1:1 with its top-left at (240,60): do not scale, move, crop, redraw, retouch, translate or erase the pale rock arch, mossy stones, dark blue smoky interior, existing INTRO title or any text and UI area. Extend only the outer margins with matching sunlit weathered cavern rock, pale sandstone ridges, moss green-gold lichen and gradually deeper cool shadows at the corners. Do not duplicate or nest rock frames, letters, words, symbols, logos, buttons, ornaments or icons; no new text, watermark, people or creatures; seamless joins, no black bars.
```

### P1-2｜底部 HUD 条 `NewMainInterface.dat#0`（可选美术替换）

- **文件/尺寸/目标：**`data/NewMainInterface.dat#0`，799×109。**特例：不是全屏 1280×720。**若以后替换美术，建议单条母版 **1280×109**，原图贴 `(240,0)`，仅向左右各新增 240/241 px，y 方向不扩。运行时仍由实现方按底部锚点摆放。
- **使用入口与现状：**`MN_MAININTERFACE` 使用 `MAININTERFACE_IMG` 帧 #0 注册，见 [kh_menuset.cpp:3692](../../服务端/Client/Debug/kh_menuset.cpp#L3692)；其余头像、血蓝条、快捷栏、聊天等大量叠加字段从 [3696](../../服务端/Client/Debug/kh_menuset.cpp#L3696) 起。task-14 已确认 **B3 已有程序化补底**，因此它**不是当前阻塞项，不需要新画**；是否再追求雕刻质感统一由 lead 决定。
- **必须保留：**整张原 799×109 HUD 条：象牙/旧羊皮纸色雕纹边框、中央深色信息槽和空格、头像与各功能图标、右侧中性中国风纹饰及原始文字标记；不要重画任何槽位、图标或数值。所有动态生命、法力、快捷栏等仍走原码与原叠层。
- **新背景风格（仅开始可选任务时）：**只在 HUD 左右缺口延长相同语言的古旧象牙白/羊皮纸雕饰横梁、磨损金铜色描边、暗色内嵌槽底和重复但不镜像的卷草/云纹；延续原水平线、受光与密集雕饰尺度。外侧收口自然，不新增独立徽章或大图案。
- **禁止：**新图标、数值、文字/字形、logo、水印、按钮、额外插槽、人物、标记或可点击控件；不要复制中心头像、技能图标、地图/战斗字样，不镜像中心花纹，不把中心拉伸填满，不生成上下装饰；没有明确需求时不要做半透明发光边。
- **可直接使用的提示词（英文，仅在决定做可选 HUD 美化时配合原图/外扩蒙版）：**

```text
Outpaint and extend only the left and right missing ends of the attached 799×109 bottom HUD strip to a 1280×109 opaque RGB image. Keep the original strip at 1:1 with its top-left at (240,0); never stretch, crop, mirror, recolor, redraw or alter any existing icon, slot, number, text, carved ivory-parchment border, gold rail or dark recess. Fill only the empty side margins with a seamless continuation of the antique carved ivory and parchment frame, weathered gold-bronze trim and dark recessed inner strip, matching grain, lighting and line weight. Do not add new buttons, icons, symbols, letters, numbers, logos, watermarks, widgets, characters, handles or focal motifs; do not mirror the centre ornaments; no hard seam or frame.
```

## 5. P2：候补，不纳入当前制作承诺

### P2-1｜致谢页 `NewShowCredit.dat#0`（待确认使用）

- **文件/尺寸/目标：**`data/NewShowCredit.dat#0`，799×600；若启用且决定加宽，建议 1280×720，原图贴 `(240,60)`，左/右各约 240、上/下各 60。
- **使用入口与状态：**源码中存在 `MN_CREDIT` 到 `SHOW_CREDIT_IMG` 的注册（[kh_menuset.cpp:3176](../../服务端/Client/Debug/kh_menuset.cpp#L3176)-[3194](../../服务端/Client/Debug/kh_menuset.cpp#L3194)），登录页“制作小组”按钮的 `nWillDo=MN_CREDIT` 见 [2983](../../服务端/Client/Debug/kh_menuset.cpp#L2983)。task-14 将其列为 **P2 待确认使用**；源码注册不作已播放/已验证的结论，不排期、不要求新绘。
- **若启用：必须保留**整张原图：灰蓝石质/金属浮雕人物群像、英文职务与制作人员姓名、右下红色标识及黑色渐变区域；绝不能改写、翻译或让模型重排原有文本与肖像。
- **新背景风格：**只在外围延续左侧低饱和炭灰石壁/浮雕暗纹，以及右侧接近纯黑的渐变与安静留白；低对比过渡，不另设主体。
- **禁止：**新姓名、职务、字母、数字、logo、水印、肖像/面孔/人物、按钮、图标或界面；不得复制或补写署名名单；“禁止假文字”针对新增外围，原图已有姓名必须原样保留。
- **可直接使用的提示词（英文，仅在确认启用并需要宽版时配合原图/外扩蒙版）：**

```text
Perform background-only outpainting around the attached 799×600 credits artwork. Output a full-bleed 1280×720 opaque RGB image. Keep the complete original at 1:1 with its top-left at (240,60): do not scale, crop, move, redraw, correct, translate, replace or erase any name, role title, portrait, logo or background detail. Beyond its edges, continue only subdued charcoal-grey weathered stone texture on the left and the quiet near-black gradient on the right, with low-contrast smooth transitions and no new focal point. Do not generate new names, letters, words, numbers, logos, watermarks, portraits, faces, figures, buttons, icons or UI; no repeated pattern, hard seam, black bars or decorative border.
```

### P2-2｜启动标识候选 `StartLogo.dat#0`（待确认使用）

- **文件/尺寸/目标：**`data/StartLogo.dat#0`，799×600；若启用且需要宽版，建议 1280×720，原图贴 `(240,60)`，左/右各约 240、上/下各 60。
- **使用入口与状态：**task-14 列为待确认使用；本次在主工作区源码中未定位到可明确对应此文件的调用入口，因此不推断它已显示或已废弃，不排期。它更可能是**复用旧图 + 简洁底色**即可的候补，不进入必须新画数量。
- **若启用：必须保留**整张原图：白底、青色英文 DRAGON RAJA/Second 字样、蓝色龙形标识、五名 Q 版角色、右下红色 Sof 标识；已有文字与人物都作为不可改旧内容。若复用旧图留白足够，可直接采用旧图居中加同色背景，不强行生成纹理。
- **新背景风格（真要生图时）：**只延伸接近纯白的暖纸色留白，接缝附近允许几乎不可见的淡蓝灰水彩晕染；外围干净低对比，不增加构图元素。
- **禁止：**任何新字母、文字、数字、logo、徽章、符号、第二只龙、新角色/生物、按钮、图标、装饰边框、阴影物件或水印；不得对原标识换色或重绘。
- **可直接使用的提示词（英文，仅在确认启用并需要生成宽版时配合原图/外扩蒙版）：**

```text
Perform background-only extension around the attached 799×600 logo splash into a full-bleed 1280×720 opaque RGB image. Lock the entire original at 1:1 with its top-left at (240,60); do not scale, crop, move, redraw, recolor or erase the cyan DRAGON RAJA lettering, blue dragon, anime characters, white field or red Sof logo. Extend only the surrounding plain warm-white paper background with an almost imperceptible pale blue-grey watercolour wash near the joins, keeping it clean and low contrast so the original remains the sole focus. No new text, letters, numbers, logos, emblems, symbols, characters, creatures, ornaments, frames, buttons, icons, shadows or watermarks; seamless joins, no black bars.
```

## 6. 通用验收清单（母版 → 打包 → 游戏内）

### A. 文件、尺寸与颜色

- [ ] 六张 P0、游戏说明及启用的 P2 为 **1280×720 整幅精灵（sprite）底图**；可选 HUD 为 **1280×109**。输出四边出血，无黑边、白边、透明空条或额外画框。
- [ ] 美术母版采用 **8 bit/通道、RGB 真彩、PNG，无透明通道（全不透明）**，按 sRGB 显示；颜色以与原图并排核对为准。生图不得输出带半透明接缝、棋盘格或渐变遮罩的 PNG 作为终稿。
- [ ] 需要旧式调色板、RGB565/555、颜色键、压缩行或索引格式时，由打包阶段按实际加载器转换并回读；透明/遮罩语义沿用原图人工确认，不让生成模型猜。PNG 母版不是可直接改名的 `.dat`。

### B. 中央旧 UI 与 1:1 清晰度

- [ ] 中央旧像素由**原帧无损合成**，不是在扩散模型输出上“看起来差不多”。贴入原点与坐标表一致，无缩放、无旋转、无裁边、无亚像素重采样、无生成羽化侵入。
- [ ] 对同一颜色转换规则与解码基准，中央区域逐点一致；至少做 100% 叠加/差分对照和 1:1 目视确认。RGB565 展开到 RGB888 只能是确定性格式转换，不能由模型补画/修色造成偏差。
- [ ] 旧图字体、细线、图标、卡片边缘、半透明面板、版权小字仍锐利；没有模型涂抹、重影、锐化光晕或压缩糊。800 宽图右侧 240 px、799 宽图右侧 241 px 均清楚；旧逻辑位置与命中区不变。
- [ ] 原叠层资源保持原样：`NewConnecting` 的 #1…16 进度条/其他帧、`start_etc` 的 #18/#29 之外帧、HUD 动态字段等不在本次重画范围；`start_etc#29` 的动态说明正文相对 `(234,180)` 投影区不被改底色破坏可读性。

### C. 接缝与背景质量

- [ ] 在 100% 和 200% 下逐边检查左、右、上、下及四角：无色温/亮度断层、硬线、错位纹理、镜像轴、重复贴砖、低清放大、涂抹过渡或矩形蒙版印。
- [ ] 新画背景接住原边缘的纹理走向、线条、受光、景深与颗粒；外侧渐次安静。没有把中央图案、人物、边框、地图、按钮向外复制或“续写出第二个”。
- [ ] 新区域无任何可读/半可读字母、数字、伪文字、乱码、签名、水印、假 logo、假标题、假按钮、假槽位、假图标、可误认成可点击控件的内容。
- [ ] 原图已烘入的文字/按钮/标识没有擦除、翻译、重排或换字体；旧 UI 仍是唯一操作层，在整体画面中清楚可辨。
- [ ] 全幅在原生 1:1 像素下有实际细节（非仅放大低分辨率图）；没有新增强焦点、直射光斑或高对比物件压过旧 UI。

### D. 交付前集成与游戏内复验（均待后续完成）

- [ ] 锁定的宽屏资源命名/替换策略已经实现；旧 800×600 行为有回退或隔离方案，不直接覆盖唯一原件。
- [ ] 打包回读后检查文件大小、尺寸、帧数、目标帧索引、颜色数据以及中央区域与原帧基准一致；未改帧仍与原件一致。
- [ ] 在隔离运行的 1280×720 客户端实际触发并截图：加载标识、登录、选角、创角基础、选城、连接过场、游戏说明（启用 HUD/P2 时另测）。检查对象是否居中、旧 UI 是否完整清晰、文字输入/按钮/焦点/点击命中和页面切换未回归，无闪烁、黑条、异常资源占用或错误日志。
- [ ] 只有完成回读和游戏内复验，才可写“游戏内验收通过”。美术母版评审通过、模型出图、离线拼接检查均不等于游戏内验收；1920×1080 等更高规格不在本清单通过范围。

## 7. 母版命名与转客户端精灵包（提案，尚未实现）

### 7.1 母版命名提案

以下只是命名规则，**本次未创建这些素材文件**。用 ASCII 小写、稳定用途名、尺寸与三位版本号；未经评审的候选不放进 `DragonRajaClient\data`，不占用正式帧号。

| 来源 | 建议母版文件名 |
|---|---|
| `loading.dat` | `wide_loading_1280x720_v001.png` |
| `NewStartLoginMenu.dat#0` | `wide_login_1280x720_v001.png` |
| `NewSelectCharacter.dat#0` | `wide_select_character_1280x720_v001.png` |
| `start_etc.dat#18` | `wide_make_character_basic_1280x720_v001.png` |
| `NewSelectMap.dat#0` | `wide_select_map_1280x720_v001.png` |
| `NewConnecting.dat#0` | `wide_connecting_1280x720_v001.png` |
| `start_etc.dat#29` | `wide_game_intro_1280x720_v001.png` |
| `NewMainInterface.dat#0`（可选） | `wide_hud_bar_1280x109_v001.png` |
| `NewShowCredit.dat#0`（P2） | `wide_credit_1280x720_v001.png` |
| `StartLogo.dat#0`（P2） | `wide_start_logo_1280x720_v001.png` |

建议同时用随附清单记录来源文件、帧号、原尺寸、坐标、原图哈希、母版哈希、生成/合成人、验收状态；评审候选可用 `_candidate`，不得把它或同名 PNG 当成已接入运行资源。

### 7.2 后续转包步骤（待实现，不在本次改动范围）

1. **冻结接入方式。**实现方先决定宽图是新增独立 `.dat`、追加为现有包的宽屏帧，还是替换某帧；推荐保留旧资源可用、用显式宽屏标识区分，避免旧 800×600 读取路径误读尺寸。文件模式未冻结前不对客户端资源落盘。
2. **抽帧和参考准备。**从原 `.dat` 提取目标帧的无损 RGB 原样作为受保护层和生图参考；只对原图外围建生成蒙版。现有旧格式由 `LoadOpenningSpr` 等读取（帧数/偏移、行结构及 `convert565to555` 转换分别见 [MenuStart.cpp:4584](../../服务端/Client/Debug/MenuStart.cpp#L4584)-[4636](../../服务端/Client/Debug/MenuStart.cpp#L4636)、[SmallMenu.cpp:5274](../../服务端/Client/Debug/SmallMenu.cpp#L5274)-[5285](../../服务端/Client/Debug/SmallMenu.cpp#L5285)、[convert565to555.cpp:21](../../服务端/Client/Debug/convert565to555.cpp#L21)-[64](../../服务端/Client/Debug/convert565to555.cpp#L64)）；实际打包器和对宽图的支持尚未在本任务实现或验证。
3. **生成、合成、评审。**用第 3–5 节提示词做带原图参考的外扩/重绘蒙版，不以纯文生图代替。把生成背景对齐到 1280×720 后，最后合成原帧到锁定坐标，保留原色与锐度；评审只用合成后的母版与差分/截图，不把模型原始输出直接给客户端。
4. **转成客户端精灵格式。**由打包工具转成加载器接受的像素/行压缩格式，核对帧数、帧索引、偏移、调色和叠层边界。改动只限获准的背景帧；未获准的背景、进度帧、文字、图标、HUD 等保持原字节或回读一致，输出记录哈希。
5. **回读、运行和回归。**先对打包件回读并复核尺寸/中央像素，再在客户端候选副本的 1280×720 模式逐屏触发截图和交互回归；确认原先由 B3 程序化补底的 HUD 不受可选美术影响。通过后再由 lead/QA 决定纳入哪个分支、构建或发布包；本文不授权也不宣称已进行这些动作。

## 8. 未决点、风险与禁止夸大

- **无成品：**当前只有需求与规格 Markdown。没有任何已生成宽幅图、已打包 `.dat`、已修改的客户端资源或已验证的运行截图。
- **P2 待定：**`NewShowCredit.dat#0` 有源码注册但仍按任务单归为待确认；`StartLogo.dat#0` 本次未找到明确调用入口，不能写成正在使用或已废弃。二者不阻塞本次 7 张必需背景。
- **HUD 是尺寸特例：**它是 799×109 条，且已有 B3 程序化补底；不建议为它生一张 1280×720 全屏图。本文建议的可选条尺寸 1280×109 和 `(240,0)` 待实现确认。
- **几何仍需冻结：**`(240,60)` 与 799 宽右余 241 px 是建议的整数像素口径；若客户端最终按 `(241,60)` 居中，应同步更新坐标和验收，不可边做边改。
- **生成模型的局限：**提示词不能保证精确像素、无缝或绝对不写字。必须靠参考图/蒙版、人工修补、原像素覆盖合成及逐项验收兜底；出现乱码、假控件、重复旧 UI、接缝或旧字不清晰时返工，不上游戏。
- **风格与范围：**风格关键词是对旧图的整理，不代表已批准重新设计；不改旧 UI 布局和功能是硬约束。更高分辨率、额外界面、未审计资源均不在清单内，不能据此声称已经覆盖。
