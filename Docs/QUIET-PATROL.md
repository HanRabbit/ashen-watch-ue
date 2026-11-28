# 守夜人的巡行与折返

本次只改可玩兜帽主角的移动和表演。不改相机转速、关卡碰撞、游戏步速、原皮肤、光照或动感模糊。旧的绑定和原始 Walk / Run 文件仍在，角色实际挂载的是同一骨架上的两条 `AW_PatrolWalk` / `AW_PatrolRun`。

## 两个不同的表演问题

- **走路**：用原脚跟与脚尖滚动的相位，缩短纵向足迹并提高相应播放节奏；膝盖仍然弯曲，腾空脚略低。肩带少拧，肘靠近袍子两侧，仍然反向摆臂。骨架空间中，左右腕相对骨盆的前后行程均值从 **46.1 cm 到 22.9 cm**，骨盆上下行程从 **7.2 cm 到 4.3 cm**。
- **跑步**：原跑姿并不是摆臂太多，而是双肘张开、双手架在胸前。改为肋骨略前倾，以对侧踏步带动收拢的手肘。肘到身体中线的平均横向距离从 **32.0 cm 到 25.6 cm**；手腕反而从几乎静止的 **5.6 cm** 恢复至 **21.3 cm** 前后摆幅。持灯时另由真实手臂求解，抬高手相对压低肩膀的支撑位置，避免每一步都把灯往下带。
- 数字取自未缩放成角色身高以前的 UE 骨架，一周期且不重复计算末帧；不是从画面像素估算。闭环、原始支撑段脚踝高度、UE 压缩后局部关节偏差均有单独检查。没有增加运行时的程序化摆臂。

## 操作与回放

身体朝向继续固定步长更新、渲染插值。输入第一步即启动转身，反打不再等待原角速度放完；临近目标收尾，45°斜切也保留中间姿势。位移单独沿输入方向加速、卸掉旧方向速度，反向不在旧方向上跑圆弧。松键时身体不继续追已经取消的指令。稳定时仍是走 1.8 m/s、跑 3.1 m/s。

`verification/quiet-patrol/turns.json` 记录的是**最终显示模型**进入并保持在目标 ±10° 的时间，从切换输入前的最后一个采样计起；不是硬件到屏幕的时延。`warden-ab.mp4` 为同一固定步长、相同键盘输入和镜头朝向的前后旁拍。`player-route.mp4` 单独来自最终 Mac 开发包，用玩家肩后镜头通过庭院、教堂门和中殿；不是性能基准。`archive-identity.json` 对应此次实包。

## 复建与验收

1. 在编辑器 Python commandlet 中运行 `Tools/warden/quiet_watch_assets.py` 导出原片的本地骨骼轨道。用带 NumPy、SciPy 的 Python 运行 `Tools/warden/cut_quiet_watch.py`。在 `AW_QUIET_BAKE=1` 下再次运行编辑器脚本，生成两条独立动画，不覆盖成衣导入资源；另开进程用 `AW_QUIET_VERIFY=1` 对照压缩后的轨道。
2. `Tools/verify-playable-mac.sh package` 与 `test`。`Ashen.Walk.WardenPatrolResponse` 直接测步行/冲刺急转、首步响应、反向前冲、反打、松键和对角限速。
3. `MOTION_FILM=1 Tools/motion_review/run_mac.sh <旧旁拍目录>`；运行时不要启动其他会抢焦点的窗口（UE 失焦会释放按住的键）。`Tools/motion_review/quiet_patrol_ab.py <旧旁拍目录> <新旁拍目录> <输出目录>` 只接受通过检查且镜头朝向、按键分段与捕获帧匹配的真实回放，不补帧或调速。`Tools/lantern_review/run_baseline_mac.sh` 独立验证举灯。完整实包录像使用 `Tools/cinematic_review/run_route.sh`，保留 `ASH_ROUTE_SHOTS=1`，并传 `-AshReviewRouteFilm`。
