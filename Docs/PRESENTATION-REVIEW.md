# ThreePlayable · 远景、庭院与主角动作验收

本次按画面与运动表现验收，通关回放不能替代这两项。下列图像是同一台 M3 Max 的实际渲染读回；没有在拼图时调曝光、锐化、生成画面或用离线渲染代替游戏。视频是 30 Hz 固定步长的侧面跟拍，不是帧率基准。

## 怎么看

- [远堡与山谷：黄昏 Web / UE](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/distant-comparison.jpg)；[城内向外看的树冠局部](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/forest-detail.jpg)；[同座远堡夜色](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/night-keep-comparison.jpg)。远堡和全景没有本轮旧版同机位截帧，因此不拿旧图片冒充修复前证据。
- [庭院：Web 原版 / UE 修前 / UE 本版](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/courtyard-comparison.jpg)。上下两排分别是面向教堂与从内庭看城墙外的山林。
- [步行、奔跑、急停、侧移和后退 MP4](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/walk-run-comparison.mp4)；[实际玩家跟随相机](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/player-camera.jpg)；[机器可读的相机、速度和脚踝数据](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/measurements.json)。

## 本轮改了什么

1. **远景轮廓。** 从 Web 导出的两种原始树冠保留了低频的实心覆盖、渐变顶梢和折叠枝面；近处再叠 31 簇不等宽、错层的枝梢，远处只叠 8 簇。近/远原型分别为 747/66 个三角面。没有新增一排贴片掩盖远山：24 个扇区仍是原来的 3,200 个实例，沿用每棵树的世界变换和 RGB。替代层无碰撞、无投影。山体、塔身和屋顶保留导入的顶点着色/纹理细节，用动态空气色与夜色分开山脊、森林、石堡。夜色越过阈值后，远堡窗洞按原版逐窗顶点亮度亮起，不是把整幢塔打亮。
2. **天空与明暗。** 将 Three 的渲染方向与模拟坐标分开，修正光向和 sRGB 色板解释。云层在天空方向空间移动，有前后层、云隙透光和盘面，夜间可见星点；间接光改用无太阳热点的阴天天光探针。单独处理夜空受室内自动曝光抬白的问题，保留门房内的适应与玩家亮度设置。庭院实拍中还修正了法线被二次解码导致墙地压黑的问题。
3. **可走近的表面。** 2 个主材质、32 个材质实例、33 个材质槽绑定（7 个组件；两扇教堂门共享同一材质实例）。从源 glTF 读色因子、法线强度与金属/粗糙因子，采样原 UV0/原贴图；石面用低频色差和洞隙 AO，木门保留木纹、降低镜面反射。仅匹配当前组件上确切的源材质，不覆盖任意已有的自定义材质。地表轮廓不是新做的几何置换。
4. **动作。** 位移而非按键驱动相位，混合站立/走/慢跑/疾跑；支撑脚用世界空间目标与两段腿 IK，收步后停稳，转身与侧退不再强行跑前进循环。帽兜、披肩、短斗篷取自运行中的 Web 角色，绑头和上胸，随加减速与转身摆动，不再把整件旧外套套在腿上。

## 对照条件

UE 5.8.4 / Mac arm64 / Metal SM6，`ThreePlayable` 真实 PIE；另验烘焙后的独立游戏启动。Web 端使用同一台机器的 Chromium ANGLE Metal，质量档 High，垂直视角 55°。黄昏对照相机（Web 模拟坐标，单位米）如下：

| 机位 | 相机 → 目标 | Web 参考时钟 |
|---|---|---:|
| 教堂庭院 | (−9.35, 1.75, 26.50) → (15.8, 5.2, 15.3) | 2 s |
| 城墙外山林 | (4, 2, 1.2) → (0.5, 3, 19.2) | 4 s |
| 远堡 | (58, 46, −18) → (120, 72, −70) | 13 s |
| 山谷全景 | (−30, 70, 70) → (60, 45, −50) | 15 s |

Web 截图来自可运行的冻结版本 `a7de377916c5c39f15acfefe524a07599197eacd`。本地 Web 正在拆分天空模块，直接启动该工作树在 `src/render/view.ts` 遇到 `RIGS is not defined`；没有为截图清理或覆盖那些修改。两端独立运行，运动中的云位置、自动曝光、阴影不承诺逐像素同步。

## 实际结果（2026-11-26）

| 真实输入 | 稳定段速度 | 周期频率（本版） | 较静止脚踝的每帧水平位移中位数：修前 → 本版 |
|---|---:|---:|---:|
| W 步行 | 1.80 m/s | 1.45 Hz | 4.789 → 0.043 cm |
| W + Shift 疾跑 | 3.10 m/s | 1.89 Hz | 11.219 → 0.601 cm |

同一输入序列和固定 30 Hz，共 217 帧。跳过每档开头 0.4 s，逐帧取左右脚踝中水平位移较小的一个；步行 43 对、疾跑 34 对。这个指标用于比较滑步，**不是鞋底接触点的绝对滑移误差**。视频省略最初切相机的 3 帧，214 帧，7.13 s。

- [UE Automation 报告](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/FullMigration/report-32lkDWif/index.json)：62/62 报告成功；其中需 GPU 的动作录制在 NullRHI 全套中仅注册/跳过，另跑 [Metal 动作验收](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/Presentation/review-khT4f2Ww/index.json) 才真正执行。另有 [真实输入与黄昏读档入夜](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/FullMigration/gpu-xdIycSUm/index.json) 2/2 成功。
- [Mac Development 独立游戏启动器](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command) 已随新包归档。独立 profile 启动 20 秒并正常退出，[打包版日志](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/FullMigration/packed-HHbwFpO9/stdout.log) 同时记录 43 个远景组件、3,200 棵树、33 个近景材质槽且缺失为零。不是宣称在打包版手动玩通。
- [原始 Web 参考帧](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/web-reference)、[修前 UE 原始帧和骨骼样本](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/Presentation/review-ibMpDOLh)、[修后 UE 原始帧和骨骼样本](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/Presentation/review-khT4f2Ww)、[验收路径与包/地图 SHA-256](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/presentation/verification.json)。`Blockout`、`ThreeOriginal`、`ThreePlayable` 三个地图包与本轮开始时的校验值均相同。

## 边界

这不是两个渲染器逐像素等价。UE 黄昏庭院的阴影仍比 Web 更实，地面铺石边界、湿泥反射、远坡的对比度仍不同；最远山脊沿用原始地形轮廓，不是可探索的新场景。窗光是远景几何的自发光，不照亮整座山。Web 定制 SSR、玻璃焦散和体积阴影未逐项复刻。Metal 实拍仍报告非 Nanite 网格的 VSM 阴影标记队列溢出；没有测目标硬件帧时间或做 Windows 验收。
