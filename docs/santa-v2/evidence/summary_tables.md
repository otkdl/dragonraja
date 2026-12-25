### 握持/姿态逐格表（8 向 × battle/attack1/attack2）

| dir | battle grip / fit / A / θ / lean / sy | attack1 grip / fit / A / θ / lean / sy | attack2 grip / fit / A / θ / lean / sy |
|---|---|---|---|
| dir0 | (22,240) fit 1.00 A 174 θ+5° lean +1 sy 0.99 | (21,238) fit 1.00 A 200 θ+18° lean -4 sy 1.03 | (25,245) fit 0.98 A 98 θ+123° lean +13 sy 0.93 |
| dir1 | (151,250) fit 1.00 A 183 θ-4° lean +3 sy 0.99 | (147,248) fit 1.00 A 209 θ-12° lean -11 sy 1.03 | (147,255) fit 0.94 A 98 θ-120° lean -13 sy 0.93 |
| dir2 | (107,255) fit 1.00 A 186 θ-1° lean +4 sy 0.99 | (103,253) fit 1.00 A 212 θ-1° lean -14 sy 1.03 | (109,259) fit 1.00 A 58 θ+137° lean +13 sy 0.93 |
| dir3 | (37,252) fit 1.00 A 180 θ+4° lean +3 sy 0.99 | (33,250) fit 1.00 A 206 θ+15° lean -11 sy 1.03 | (39,256) fit 0.98 A 76 θ+127° lean +13 sy 0.93 |
| dir4 | (19,244) fit 1.00 A 172 θ+6° lean +1 sy 0.99 | (18,242) fit 0.98 A 194 θ+19° lean -4 sy 1.03 | (22,249) fit 1.00 A 77 θ+130° lean +13 sy 0.93 |
| dir5 | (155,253) fit 1.00 A 180 θ-4° lean -1 sy 0.99 | (156,251) fit 1.00 A 206 θ-14° lean +3 sy 1.03 | (152,257) fit 1.00 A 72 θ-129° lean -13 sy 0.93 |
| dir6 | (84,256) fit 1.00 A 187 θ+1° lean -2 sy 0.99 | (85,254) fit 1.00 A 213 θ+2° lean +6 sy 1.03 | (81,260) fit 1.00 A 54 θ-140° lean -13 sy 0.93 |
| dir7 | (41,251) fit 1.00 A 184 θ+4° lean -1 sy 0.99 | (42,249) fit 1.00 A 210 θ+12° lean +3 sy 1.03 | (44,255) fit 1.00 A 71 θ+132° lean +13 sy 0.93 |

### 自动校验证据（每格）

| 状态 | dir | 手套盖杖 px | 杖近手 px | 脸/帽改动 px | 裁切 px | 靴底==idle | 身体 bbox → 显示高 | 姿态判定 |
|---|---|---|---|---|---|---|---|---|
| battle | dir0 | 288 | 342 | 0 | 0 | ✓ | [7, 39, 186, 346] → 67px | hook above hat (37<=44), lower end off ground (294<=326) |
| battle | dir1 | 309 | 443 | 0 | 0 | ✓ | [19, 39, 177, 351] → 67px | hook above hat (37<=45), lower end off ground (304<=331) |
| battle | dir2 | 316 | 634 | 0 | 0 | ✓ | [33, 40, 169, 351] → 67px | hook above hat (38<=47), lower end off ground (310<=331) |
| battle | dir3 | 307 | 395 | 0 | 0 | ✓ | [23, 45, 170, 349] → 67px | hook above hat (43<=50), lower end off ground (307<=329) |
| battle | dir4 | 216 | 340 | 0 | 0 | ✓ | [6, 45, 184, 346] → 67px | hook above hat (43<=50), lower end off ground (298<=326) |
| battle | dir5 | 307 | 374 | 0 | 0 | ✓ | [23, 45, 168, 350] → 67px | hook above hat (43<=51), lower end off ground (307<=330) |
| battle | dir6 | 311 | 582 | 0 | 0 | ✓ | [24, 40, 160, 352] → 67px | hook above hat (38<=47), lower end off ground (311<=332) |
| battle | dir7 | 311 | 429 | 0 | 0 | ✓ | [16, 39, 174, 351] → 67px | hook above hat (37<=45), lower end off ground (305<=331) |
| attack1 | dir0 | 287 | 243 | 0 | 0 | ✓ | [5, 25, 184, 346] → 70px | hook high above hat (top=23, hat=46), lean back=-4 |
| attack1 | dir1 | 312 | 298 | 0 | 0 | ✓ | [13, 18, 172, 351] → 71px | hook high above hat (top=16, hat=47), lean back=-11 |
| attack1 | dir2 | 315 | 552 | 0 | 0 | ✓ | [28, 12, 156, 351] → 73px | hook high above hat (top=10, hat=49), lean back=-14 |
| attack1 | dir3 | 304 | 252 | 0 | 0 | ✓ | [19, 26, 164, 349] → 71px | hook high above hat (top=24, hat=52), lean back=-11 |
| attack1 | dir4 | 204 | 193 | 0 | 0 | ✓ | [5, 35, 182, 346] → 69px | hook high above hat (top=33, hat=52), lean back=-4 |
| attack1 | dir5 | 307 | 257 | 0 | 0 | ✓ | [25, 27, 170, 350] → 71px | hook high above hat (top=25, hat=53), lean back=+3 |
| attack1 | dir6 | 313 | 465 | 0 | 0 | ✓ | [30, 12, 162, 352] → 73px | hook high above hat (top=10, hat=49), lean back=+6 |
| attack1 | dir7 | 313 | 288 | 0 | 0 | ✓ | [17, 19, 176, 351] → 71px | hook high above hat (top=17, hat=47), lean back=+3 |
| attack2 | dir0 | 287 | 347 | 0 | 0 | ✓ | [9, 64, 190, 346] → 61px | low hook (bottom=346, boots=346), crouch sy=0.93, sweep theta=123 |
| attack2 | dir1 | 300 | 514 | 0 | 0 | ✓ | [12, 65, 171, 351] → 61px | low hook (bottom=350, boots=351), crouch sy=0.93, sweep theta=-120 |
| attack2 | dir2 | 313 | 810 | 0 | 0 | ✓ | [35, 67, 176, 351] → 61px | low hook (bottom=347, boots=351), crouch sy=0.93, sweep theta=137 |
| attack2 | dir3 | 306 | 431 | 0 | 0 | ✓ | [23, 70, 174, 349] → 61px | low hook (bottom=348, boots=349), crouch sy=0.93, sweep theta=127 |
| attack2 | dir4 | 202 | 232 | 0 | 0 | ✓ | [7, 70, 188, 346] → 61px | low hook (bottom=345, boots=346), crouch sy=0.93, sweep theta=130 |
| attack2 | dir5 | 302 | 417 | 0 | 0 | ✓ | [18, 71, 169, 350] → 61px | low hook (bottom=350, boots=350), crouch sy=0.93, sweep theta=-129 |
| attack2 | dir6 | 312 | 739 | 0 | 0 | ✓ | [16, 67, 157, 352] → 61px | low hook (bottom=347, boots=352), crouch sy=0.93, sweep theta=-140 |
| attack2 | dir7 | 305 | 513 | 0 | 0 | ✓ | [21, 65, 180, 351] → 61px | low hook (bottom=350, boots=351), crouch sy=0.93, sweep theta=132 |

### 哈希

- `idle`：`BD87019268940FDB44EA6729E352F2D4233EB2163310E6F0699994DB1D559B43`（与源逐字节相同）
- `walk`：`938A854A8E0A23346497BFEBB7714B8359EFAB14FE2A4A7B89766F07E3D5793C`（与源逐字节相同）
- `walkB`：`395B130E7B4F75B3734E19068F7D9A271AA83C860FF12E8591AF012A844D2795`（与源逐字节相同）
- `battle`：`BE0DCB010A3D0061F2B6336ECD50A80CE4B7A240CEB6CE42DFC773C208983AFB`
- `attack1`：`650ED5CFFD30FD5260D8CA2EA95B9DD340FEF15871C645FB826C227A7E9895A0`
- `attack2`：`7B8EE784B4F6EFA424B9D35A0AAB8739FB6CFAA4AA61B8450C01E504419F7666`

### 共享 data 哈希（只读校验，未改）

- `idle`：`BD87019268940FDB`（aaca9f3 基线，未改）
- `walk`：`938A854A8E0A2334`（aaca9f3 基线，未改）
- `walkB`：`395B130E7B4F75B3`（aaca9f3 基线，未改）
- `battle`：`280FA0CF322E36FE`（aaca9f3 基线，未改）
- `attack1`：`8E9E6E6583E524A4`（aaca9f3 基线，未改）
- `attack2`：`5F3E4B0365980340`（aaca9f3 基线，未改）
