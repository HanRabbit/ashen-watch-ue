# 双影值夜 · Mac 实包验收

双鬼使用同一套 Tripo Ash Wraith（41 骨）蒙皮，灰影和黑影分别驱动，不替换主角。

- `two-shades.mp4`：1280×720，121 张连续实包截图，8.07 秒。按 15 帧/秒编排输出，用于对看动作，不是帧率测试，也不是 AI 自发的双鬼战斗。采样时最多 117 个丝雾/灰屑实例，不含腕迹。
- `live-warning.png` / `live-repel.png`：实际昼夜过渡、仇恨、出招许可、右键举灯及退却。
- `posted-notice.png` / `duty-order-720.png` / `duty-order-540.png`：门房木板实体，以及在 1280×720 和 960×540 下实际按 E 阅读的界面。两次都通过收起验证。
- `automation.json`：76/76 通过，含 1 项引擎联网探测超时告警，0 失败。五次独立实包均无检测到的材质回退和 VSM 队列溢出。可执行文件、启动器、pak/utoc/ucas 已逐项比对交付目录内容。
- macOS Apple Silicon Development 归档 SHA-256：`ad9539c7a4b29f03962abab271849b68dc65106cac553d88b16bc6a5a0c8704e`。
