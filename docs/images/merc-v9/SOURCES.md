# V9 发布配图来源（docs/images/merc-v9）

规则：**一个功能只一张图；全部按实际源像素 1/3 缩放**（1280×720 → 427×240；3440×790 → 1147×263）；不裁剪、不放大、不保留多张同功能图。
原图均为最终共享版证据（GM `DF51046F…` + ODBC `734B487B…` + raw 146），原始 1280×720 截图保留在 `D:\DragonRajaGM\docs\MERC-V9-FINAL-QA-evidence\` 与 `MERC-EQUIP-PLAYER-LAYOUT-evidence\`，**不复制进仓库、不作为 README 引用**。

| 文件 | 功能 | 源文件 | 源尺寸 → 发布尺寸 |
|---|---|---|---|
| `01-new-ui-three-windows-four-slots.png` | 新 UI：三窗同屏 + 玩家式四槽/左列 | B02-three-windows.png（live1 11:55:40，DF51046F + ODBC 734B487B + raw 146） | 1280×720 → 427×240（0.3336 / 0.3333） |
| `02-equip-replace-ring.png` | 装备替换（已占槽）：饰1 9004 → 9006，旧装回背包 | D09b-ring-replaced-clean.png（live1 11:56:59） | 1280×720 → 427×240（0.3336 / 0.3333） |
| `03-class-restriction-red-frame.png` | 职业限制（本地红框 + ghost×；服务端兜底） | 704-wizard-hat-mid.png（task-173 11:37:42，同 GM DF51046F + ODBC 734B487B） | 1280×720 → 427×240（0.3336 / 0.3333） |
| `04-default-follow-attack.png` | 默认「跟随+攻击」：GM OFF 后自动迎战 | A02-world-gm-off.png（live1 11:54:50） | 1280×720 → 427×240（0.3336 / 0.3333） |
| `05-owner-only-self-notice.png` | 自见系统提示（[Merc] 黄字，仅自己） | E-mage-11-world-closed.png（live1 11:58:33） | 1280×720 → 427×240（0.3336 / 0.3333） |
| `06-class-design-keyposes.png` | 四职业设计造型关键姿态（8 向动画 raw） | MERC-LOOK-ANIM-evidence/montage_4class_keyposes.png（3440×790 → 1147×263，离线渲染） | 3440×790 → 1147×263（0.3334 / 0.3329） |
| `07-world-shadow-warrior.png` | 世界 Warrior 职业造型 + 右上贴脚影 | E-warrior-00-restored-world.png（live1 12:00:34） | 1280×720 → 427×240（0.3336 / 0.3333） |
| `08-dead-state-new-layout.png` | 阵亡态（新四槽布局）+ REVIVE | 717-dead-newlayout.png（task-173 11:38:09）；718-after-revive.png 同构建已验 | 1280×720 → 427×240（0.3336 / 0.3333） |
| `09-four-class-equip-priest.png` | 四职业职业装备实装（以祭司为例） | E-priest-08-equipped-clean.png（live1 12:00:00） | 1280×720 → 427×240（0.3336 / 0.3333） |

- 校验：Pillow 12.3.0 / LANCZOS；每张重新解码校验格式/尺寸；哈希见 `SHA256SUMS.txt`。
- 06 为离线接触表（同 134 raw 的 `montage_4class_keyposes.png`），不是实机截图；其余 8 张为实机截图。
- 未使用：旧 V7 影子对照/多图、旧 taunt 裸模图、旧 840 大窗/旧 UI 图、带 tooltip 遮挡的过渡帧、QA 放大复核件（zoom-*）。
