# 深棕守夜人 · ThreePlayable / Mac

可玩包入口：`Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command`。`Docs/verification/veiled-warden/umber-watchman.jpg` 的两张晨间图来自此包，右下是相同角色的 Metal PIE 黄昏真实举灯输入。没有对截图重新着色。

## 服装与材质

- 深兜帽、近黑的不透明面巾、过膝开衩长袍，均为同一张实际可动画的皮肤；不叠用旧帽或另一个人体。Hyper3D 原始模型、独立绑定任务及源文件哈希见 `SourceArt/characters/warden/umber-warden.json`。运行时只挂载 `AW_VeiledWarden` 和 `M_UmberWatchcloth`。
- 暖棕布、皮件和金属分开处理；源模型 97,061 个三角形，52 关节，2K 独立颜色、法线和材质属性贴图。染色写在衣料反照率里，场景白平衡和曝光不参与染色。对帽内面料局部加斜折、移除不合理的金属反射；布纹、缝线、磨旧边来自原网格和独立纹理。
- 明亮门房同一取样区域：帽顶中位显示 RGB 从 `185/198/210` 变成 `127/98/80`，下袍从 `70/74/78` 变成 `37/26/22`。这些是同机位截图值，不是材质输入。记录见 `color-review.json`。
- 实包背面曾出现小腿穿出后摆。按网格连通性隔离 6,132 个下摆顶点，重新分配左右膝权重，保留靴、腿及上身的原始绑定。最终晨间背面和运动实拍已复核。当前袍摆是骨骼蒙皮，并非可与一切物体碰撞的实时布料模拟。

## 操控与验收

- 人类站姿、行走和跑步使用重新绑定的动作，按落脚相位对齐；移动方向与镜头朝向分开。直接 W→S 先制动再转身；站定环视不再带动双脚原地打转。
- 最终开发包已从隔离存档新开局、通过全身/侧面/背面审片、从院子开教堂门走到唱经台。`player-route.mp4` 为实包玩家视角，连续 981 帧、32.7 秒、51.63 米。录制时间不是帧率基准。
- `warden-motion.mp4` 为真实键鼠输入的 Metal PIE 旁拍，423 帧、14 段、32 项通过；稳定步速 1.8 m/s、跑速 3.1 m/s。W→S 掉头有 17 个可量出的中间角度，30 Hz 录像中最大单帧转角 15.33°。
- `lantern.json`：21 项举灯检查通过。右腕与手部骨链实测，举灯时掌心上升约 72.8 cm；F 开关和 RMB 举灯均经实操输入，带灯行走时复核帽口没有可辨认的五官。最终实包也载入了提灯与壁炉带尺寸的软光源。
- 无渲染测试集 69 项通过；完整光照下的 Metal 实包及 PIE 图像另行验证。原始实拍、日志和失败候选在 `Saved/WardenReview/hero-20261127-130238/` 留档。上个灰蓝候选不是交付版本。

## 复建

在工程根目录使用带 NumPy、SciPy、Pillow 的 Python 运行 `Tools/warden/prepare.py`，从未改动的 `VeiledWatchRig.glb` 生成成衣版 `Saved/WardenImport/AW_VeiledWarden.glb`。在同一 Python 环境中运行 `Tools/textile_finish/bake.py` 复建新版毛织、补片与锁边贴图（或直接使用随项目提供的 PNG）。在 UE Python 命令行依次运行 `Tools/warden/import_warden.py` 和 `Tools/warden/material.py`，然后 `Tools/verify-playable-mac.sh package`。导入器拒绝静默采用哈希不匹配的已有皮肤；迭代时应先为旧版本留档。最终实包照片与导出文件在 `Docs/verification/veiled-warden/`。

本次服装在举灯下的进一步调校、材料来源与新实拍见[衣料与室内火光](TEXTILE-AND-PRACTICALS.md)。

后续可玩版本已把走、跑改剪成更克制的巡夜姿势，并缩短转向响应。上面的 17 个掉头中间角度是旧成衣验收记录；新版本对照、复建与实包录像见[巡行与折返](QUIET-PATROL.md)。
