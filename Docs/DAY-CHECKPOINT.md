# 全量迁入：首个原生可玩关卡（2026-11-26）

**入口：`/Game/Maps/ThreePlayable` → Play。** 如果编辑器在本次 C++ 构建之前已经打开，请在保存自己的工作后重启编辑器，或另开已编译的新进程。旧的 `Blockout` 仍是工程默认地图；`ThreeOriginal` 仍是中性日光的只读对照。新地图首次从对照地图另存，随后只在新地图更新玩法资产。保留后续对新地图的修改，不会在每次导入时重新复制整张地图。

### 当前可以玩什么

出生在门房。鼠标转向，WASD 移动，Shift 疾跑，靠近并面向目标时按 E。先拿提灯，再打开任务板并按 E 收起，才会进入白天并允许打开门房门。F 开关灯，按住右键举灯；H 进食。修复时显示木铁成本，E 确认、Q 取消；任务板/修复窗口打开时不推进活动时间。移动和交互在 B1、1F、2F 使用与 Web 相同的逻辑米制坐标，不依赖 UE 默认物理碰撞或导航网格。

- 运行时参考冻结在 `a7de377916c5c39f15acfefe524a07599197eacd`，与已导入场景一致。之后未提交的浏览器改动（含风链）未并入本检查点。
- `AshenSim` 接收相对镜头的输入，每步 1/60 秒，以 double 计算圆体解穿、门洞辅助、楼梯支撑、楼层、区域和视线。世界呈现映射为 `(100*x, -100*z, 100*y)` 厘米，与 Three 参考图一致。
- 原版 20 个交互点已接入白天目标选择和状态提示。包括一次性物资、三处维修、炉灶、提灯耗油/补油、火盆、门栓及关门防夹；仅夜间可用的目标显示禁用原因。日间到达黄昏或使用床铺后停在交接点，**不会声称已写盘存档或进入夜晚**。
- 场景由原建筑、庭院实例和远景组成，再附上 4 片可动门扇（3 道门）、24 组日间道具（89 个源网格）。道具/门使用运行时 Actor Tag，游戏不依赖编辑器标签或外部 Web 服务。提灯拾取、物资清空、楼层油瓶、修灯前后等可见性与状态相连。
- 当前相机为便于验证拾取/通行的第一人称；不是原版越肩镜头或角色动画。光源使用 UE 本地灯；没有迁入 Web 火焰/烟雾/余烬与英雄材质自定义效果。门闩/栅门的破损和修复五金外观也没有完整状态动画。

### 重建

在本仓库根目录运行（`UE_ENGINE` 可覆盖默认的本机 UE 5.8 安装路径）：

```sh
Tools/verify-playable-mac.sh build       # Game + Editor
Tools/verify-playable-mac.sh assemble    # 保留原图，只在新图装配
Tools/verify-playable-mac.sh test        # UE Automation；报告位置打印在末尾
Tools/verify-playable-mac.sh package     # 单独 Mac Development 包到 Saved/FullMigration/Archive
```

以上使用已导出的 `SourceArt/three`。若需再生成，先按 `THREE-ORIGINAL.md` 启动干净修订的 Vite 开发服务，然后在 Web 仓库运行（`UE` 为 UE 仓库绝对路径）：

```sh
AW_URL=http://127.0.0.1:4180 node tools/export-ue-doors.mjs "$UE/SourceArt/three/doors"
AW_URL=http://127.0.0.1:4180 node tools/export-ue-day-props.mjs "$UE/SourceArt/three/day-props"
```

重新覆盖已导入的门/道具时分别显式使用 `AW_DOORS_REIMPORT=1` 和 `AW_DAY_PROPS_REIMPORT=1`；检查保存后的资产可改用 `AW_DOORS_VERIFY=1` 和 `AW_DAY_PROPS_VERIFY=1` 的对应脚本。原版地面、碰撞、日间交互对照脚本和数据在 `Tools/sim/`。移动测试的期望值由 `export-walk-oracle.mjs <干净检出>` 调用真实 Web `step()` 生成，包含 11 条路线、1,553 个固定步和 96 个对照点，不是在 UE 内重算期望值。

### 本机实测与包入口

- UE Automation 15/15 通过。真实 Play In Editor 测试经 PlayerController 输入完成移动 → 拾灯 → 切灯 → 查看/收起任务板 → 开门 → 穿越门槛，并核对了门扇实际转动。另做了有画面的拾灯验证；[出生机位实拍](verification/three-playable-gatehouse.jpg) 来自 PIE 游戏视口，不是静态参考相机。
- 16,021 个地面采样点与原版一致，51 组日间观测经独立 C++/TS 对拍一致；干净 Web 源中选跑关卡、楼层、门洞、流程、通关共 72 个测试全部通过。[验收摘要](verification/three-playable-checkpoint.json)。
- macOS Development 独立包已编译、烘焙、归档，并用 Metal 有画面启动：日志确认加载 `ThreePlayable`、选择 `AshPlayMode`，运行 20 秒正常退出。请使用归档内的 **`Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command`**；与同文件夹的 `AshenWatch.app` 一起保留。直接启动 `.app` 在此 Mac 上会打开工程默认 `Blockout`，脚本通过显式地图参数解决，不修改其他人的工作入口。
- 渲染时观察到非 Nanite 几何的 VSM 阴影队列溢出警告；尚未做帧时间验收。未验证 Windows 包。

### 后续全量清单

1. 接上黄昏快照写盘、继续/重试，以及完整夜间时钟；验证恢复顺序和状态兼容性。
2. 移植导航图寻路、双鬼感知/追逐/避灯、伤害与攻击仲裁，打通夜取钟舌至晨钟结局。
3. 恢复角色骨骼与原版越肩镜头、天空昼夜、动态火光、音频、菜单与无障碍提示。
4. 比对全程通关；分别验收 macOS/Windows 包和性能。当前截图与逻辑对拍不替代性能验收。
