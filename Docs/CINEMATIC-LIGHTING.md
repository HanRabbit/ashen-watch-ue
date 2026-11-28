# 庭院-教堂电影光照、体积与反射分级

本轮只改：

- `Source/AshenWatch/Public/AshAtmosphereDirector.h`
- `Source/AshenWatch/Private/AshAtmosphereDirector.cpp`
- `Source/AshenWatch/Public/AshCinematicLighting.h`
- `Source/AshenWatch/Private/AshCinematicLighting.cpp`
- `Docs/CINEMATIC-LIGHTING.md`

没有运行 UE、UBT、UAT 或打包命令；没有改 `Content`、地图、`Config`、`Tools`、`Build.cs`。

## 1. 现场事实

### 玩家路线

从 `AAshPlayPawn` 的模拟起点出发：

- 门房出生点：`Walker = (X 0, Y 0, Z -5.5)`，地图 `PlayerStart` 为 `(0, 550, 95)`。
- `AshCourtyardReview` 的真实步行路线（模拟坐标，米）：
  `(-0.35, 8.5) → (0.35, 13.6) → (2, 16.3) → (7, 16.5) → (11.7, 16.5) → (14.65, 16.5)`。
- 教堂正门最后一段对应 UE 世界约 `X=1465 cm, Y=-1650 cm`；两扇门铰链在 `X=1325 cm, Y=-1560/-1740 cm, Z=45 cm`。

因此本轮不添加教堂门上方的点光，也不伪造“门框自发光”。教堂门口的光束来自**真实祭台火盆**：

- 原始 Web `Props` 中的 `chapel brazier flame` 点光，在 UE 由 `AAshPlayPawn` 的 chapel brazier fixed light 对位；位置 `(2700, -1850, 145) cm`。
- UE `UAshAtmosphereVfxComponent` 的真实火焰卡片在 `(2700, -1850, 135) cm` 同一火盆上，因此点光、火焰和这里的 spot 共源。
- 只在这支火盆点燃且礼拜堂正门打开时，从火盆向门口投射狭窄锥形光，目标约 `(1325, -1650, 155) cm`。门关闭或火盆熄灭时，锥形光隐藏。
- 没有在 `(1325, -1650, 340)` 或任何门框位置新建点光。

### 真实灯

项目的 `ThreePlayable` 只有三支 authored 全局天光：`Three_Sun`、`Three_Atmosphere`、`Three_SkyLight`。Pawn 在运行时创建的四支实体光与 `HeldLantern` 均在 `AAshPlayPawn` 中：

| 实体 | UE 世界位置（cm） | 初始强度/半径 |
|---|---:|---:|
| `Hearth` | `(-272, 440, 58)` | 1000 / 800 |
| wall lamp | `(-500, -2880, 270)` | 1000 / 800 |
| chapel brazier | `(2700, -1850, 145)` | 1000 / 800 |
| side brazier | `(-920, -1400, 500)` | 1000 / 800 |
| `HeldLantern` | Pawn 相对 `(12, 18, 115)` | 750 / 700 |

其中 chapel brazier 的原始 Three.js 定义在 `ashen-watch/src/render/props.ts` 的 `localPoint('chapel brazier flame', ...)`，并挂在火盆 `flame` 子组上；它不是门口的自发光点。`AshAtmosphereDirector` 已有 `AshHeightFog` 运行时体积雾；没有另建全局雾或全局补光灯。

### 现有 Metal / UE5.8 事实

- 本机：Apple M3 Max，Metal 4，UE 5.8.4 / Mac arm64 / Metal SM6。
- 本机 UE5.8 的 Metal RHI 源码在 `Engine/Source/Runtime/Apple/MetalRHI/Private/MetalDevice.cpp` 中通过 `Device->supportsRaytracing()` 设置 `EMetalFeaturesRayTracing`；`MetalRHI.cpp` 再设置 `GRHISupportsRayTracing`、`GRHISupportsRayTracingShaders` 和 inline RT 能力。
- 当前工程设置把 `r.RayTracing` 留在默认 `0`；现有 Metal 日志明确记录：
  `Ray tracing is disabled. Reason: disabled through project setting (r.RayTracing=0).`
- 工程已启用 Lumen GI、Lumen Reflections 和 VSM：
  `r.DynamicGlobalIlluminationMethod=1`、`r.ReflectionMethod=1`、`r.Shadow.Virtual.Enable=1`、`r.GenerateMeshDistanceFields=True`。当前 Lumen 走软件/SDF 路径；不能把 `r.Lumen.HardwareRayTracing=1` 当成已经启用的硬件 RT，实际仍受进程级 `r.RayTracing` 和 `GRHISupportsRayTracing` 约束。
- 现有日志 `Saved/FullMigration/gpu-xdIycSUm/editor.log` 和
  `Saved/FullMigration/packed-HHbwFpO9/stdout.log` 都有非 Nanite VSM 标记队列溢出警告。警告来源是当前大量非 Nanite 场景网格覆盖大范围阴影，不是本轮新增的局部光。本轮没有改内容来“修掉”它，也不把 VSM 全局设置写进代码。

## 2. 光照结构

新增 `AAshCinematicLightingRig`，由 `AAshAtmosphereDirector` 在 `ThreePlayable` 运行时创建一次。它不保存地图、不需要 Content 资产、不需要 Build.cs 新模块。

组件预算刻意很小，且所有光束都有真实 source：

1. `ChapelBrazierBeam`：与真实 chapel brazier fixed light 同源、同位置；只在火盆点燃且正门打开时向门口投射。
2. `WallLampBeam`：绑定 `AAshPlayPawn` 的真实 wall lamp 点光和 wall lamp 实体/火焰；只有该实体灯可见时才出现。
3. `SideBrazierBeam`：绑定真实 side brazier 点光和火盆；只有火盆点亮时才出现。
4. `HeldLanternBeam`：跟随真实 `HeldLantern` 点光和实体提灯；只有提灯举起/点亮时才出现。

没有新增庭院中心补光、没有全院点光阵列、没有门框自发光点、没有额外假体积片/材质。体积光束由 `USpotLightComponent` 自己产生，源位置和真实灯/火焰绑定。

### 黄昏散射天光

`AAshAtmosphereDirector::UpdateSky` 对已经绑定的 `Three_SkyLight`（或隐藏 fallback）做 dusk-only 强度修正：

- 光源仍是现有的 `AshDayProbe` neutral sky cubemap；只按当前 `HemisphereSkyColor` / `HemisphereGroundColor` tint，不是门灯、不是点光、也不是自发光贴片。
- 只在 `Day` 末段（`StarIntensity` 开始抬升后）和 `Dusk` 生效，夜晚/正午关闭；接近 Night 时自动淡出，不参与夜色。
- 以现有 neutral sky probe 的同一 `2.35x` 基准计算额外 intensity，目标是 High 档约 `0.85 EV`、Cinematic 档约 `0.98 EV` 的天空 diffuse 增益；Low/Medium 分别约 `0.43/0.64 EV`。
- 不修改 `Three_Sun`、不修改 Pawn 火光、不修改 `AutoExposure`/曝光 bias/雾色；它只改变现有 SkyLight 的间接强度。
- UE5.8 的渲染器实际是 `SkyLightStack` 只使用最近启用的 SkyLight（`RendererScene.cpp`），所以这里**不创建第二个 SkyLight**，避免把原有 `Three_SkyLight` 顶掉。

### 局部光的约束

- 新 spot 带 `AshCinematicLighting.IgnoreAutoFire` 组件标签，避免被 `AAshAtmosphereDirector::AutoBindFireLights` 错误登记成新的源点光；源仍由 Pawn 的真实 fixed point light 提供。
- 默认不把新 spot 作为 VSM 阴影投射者；其他 spot 始终关闭阴影。
- `High`/`Cinematic` 只允许 chapel brazier-to-door spot 使用一次距离场阴影；若当前项目支持 DF shadow 才启用。
- 可选硬件 RT 阴影默认关闭；只有调用
  `SetOptionalHardwareRayTracedShadows(true)`，且当前进程已经有
  `r.RayTracing != 0`、`GRHISupportsRayTracing != 0` 时，才会给 chapel brazier-to-door 这一支 spot 打 RT 阴影。
- `bRequireChapelDoorOpen` 默认 true；正门关闭时不显示这条教堂光束，避免穿门。
- 不启用 path tracing，不写 `r.PathTracing`，不在运行时打开不支持的 RT 配置。
- 门房的 hearth 和天光仍由既有实现负责；本轮没有给 hearth 加第二个锥体。chapel brazier 的锥只从自身源出发。

### 质量档

`EAshCinematicLightingQuality`：

| 档位 | 本地光源 | 黄昏散射 | 体积雾 | Lumen 反射 | 阴影 |
|---|---|---:|---:|---:|---|
| `Auto` | 当前工程通常会解析到 `High`；无雾/无 Lumen 时降到 `Low` | 随解析档 | 随解析档 | 随解析档 | 随解析档 |
| `Off` | 全部关闭 | 0 | 保持基线 | 不覆盖 | 无 |
| `Low` | chapel brazier→door 锥（源必须已点燃） | ≈0.43 EV | 0.72× extinction | quality 0.45 / roughness 0.15 | 无 |
| `Medium` | chapel brazier→door + 持灯锥 | ≈0.64 EV | 0.88× | quality 0.65 / roughness 0.25 | 无 |
| `High` | chapel/墙灯/侧火盆/持灯四支源绑定锥 | ≈0.85 EV | 1.00× | quality 0.85 / roughness 0.35 | chapel DF shadow（支持时） |
| `Cinematic` | 同 `High`，光强与半径上限略高 | ≈0.98 EV | 1.15× | quality 1.10 / roughness 0.50 | chapel DF shadow；可选 RT shadow |

`PracticalIntensityScale`（默认 `1.0`）是局部 practical 的统一缩放，范围 0–2。局部光的 attenuation radius 最大 1030 cm，单灯强度上限 3000，避免从庭院中心溢出到全场。

所有局部 spot 都关闭 `AffectGlobalIllumination` 和间接贡献，避免 Lumen GI 把局部火光二次扩散成全院补光；反射和直接照明保留。祭台/墙灯/侧火盆/提灯各自保持源色和少量局部镜面反射。

### 昼夜与 gameplay 门控

`AAshCinematicLightingRig::SetAtmosphereState()` 每帧从
`AAshAtmosphereDirector` 读取已经平滑后的 `FAshAtmosphereSkyKey`：

- `Dusk`：门房 practical 至少 0.42 的可见度。
- `Night`：practical 满强度。
- `Dawn`：随 `StarIntensity` 快速收束。
- `Morning/Day`：所有本轮 practical 关闭。
- `Failed`：保持低亮可读，不切换成白色补光。
- `Ended`：只残留很短的祭台/实体灯余辉。

实体灯还受 Pawn 的真实状态门控：

- chapel brazier：`Day.Braziers.Chapel > 0`、`Day.Doors.ChapelFront` 为真，且源点光可见；
- wall lamp：`Day.LampBurn > 0` 且源点光可见；
- side brazier：`Day.Braziers.Side > 0` 且源点光可见；
- held lantern：`Day.HasLantern && Day.LanternOn` 且源点光可见。

因此没有“火盆灭了但光束还在”、“门关着却穿门发光”或“提灯没举却从镜头方向扫光”的情况。

## 3. 观察方法

以下只描述你统一跑引擎时的观察方式；本轮没有执行。

### 运行时能力与绑定

进入 `ThreePlayable` 的 PIE / standalone Development 后，在控制台执行：

```text
Ash.CinematicLighting.Report
```

会输出一行，包含：

- 当前 `Quality` 与解析后的 `EffectiveQuality`；
- `r.RayTracing`、`GRHISupportsRayTracing`、平台 RT、shader RT、inline RT；
- Lumen GI/reflection、`r.Lumen.HardwareRayTracing`；
- VSM 和非 Nanite coarse-page 设置；
- 距离场是否可用；
- `duskSkyFill` 是否开启及实际 EV；
- chapel 锥阴影是 DF 还是硬件 RT；
- 当前 chapel brazier/墙灯/侧火盆/持灯源是否绑定；
- 体积雾缩放。

也可以执行：

```text
Ash.CinematicLighting.Debug 1
```

每秒在屏幕显示同样的报告。`Ash.CinematicLighting.Debug 0` 关闭。

手动切换档位：

```text
Ash.CinematicLighting.Quality 0   # Auto
Ash.CinematicLighting.Quality 1   # Off
Ash.CinematicLighting.Quality 2   # Low
Ash.CinematicLighting.Quality 3   # Medium
Ash.CinematicLighting.Quality 4   # High
Ash.CinematicLighting.Quality 5   # Cinematic
```

可选硬件 RT 测试开关（只有在当前进程已经启用 RT 时才会真正生效）：

```text
Ash.CinematicLighting.RTShadows 1
Ash.CinematicLighting.RTShadows 0
```

### 建议观察路线

1. 从门房出生点出发，走 `(-0.35, 8.5) → (0.35, 13.6) → (2, 16.3) → (7, 16.5) → (11.7, 16.5) → (14.65, 16.5)`。
2. 在最后一段看教堂正门：先点亮祭台火盆并打开正门，确认暖色锥从真实火盆 `(2700,-1850,145)` 向门口落下；没有门上方独立点光或门框自发光。
3. 关闭正门或熄灭祭台火盆：确认 chapel 锥立即消失，而不是穿门/在无火源时继续发光。
4. 走到门口再回看：确认门口光只覆盖门洞和接近路线，没有出现整块庭院被染成橙色的“全院灯”。
5. 打开/关闭 wall lamp 或 side brazier 对应玩法状态，确认相应锥在源点光隐藏的同时消失。
6. 拾取并举起提灯：确认 `HeldLanternBeam` 只跟随提灯位置，关闭提灯后立即消失。
7. 黄昏和夜晚各看一次：黄昏应看到石井、角色和墙面阴影侧被一层温和冷/暖天光抬起，`duskSkyFill=1` 且 `ev` 约 0.8–1.0；夜晚应保留石头轮廓、门框和路线，不应把黑处抬成灰白天光。

### 画面与性能观察

```text
stat unit
stat scenerendering
stat gpu
r.VolumetricFog 1
r.Lumen.Reflections.Allow 1
r.Shadow.Virtual.Enable 1
```

- 当前默认 `r.RayTracing=0`，所以 `Report` 中硬件 RT 不会是活动路径；这属于预期。
- 如果要验证可选硬件 RT，必须另开受控实验分支，显式启用工程 RT 并重新启动进程；本轮不替你改配置，也不在运行时强开。
- 检查非 Nanite VSM 警告是否仍在：现有警告本来就会在大量非 Nanite 网格覆盖阴影图时出现；本 rig 新增的 spot 默认不投 VSM 阴影，chapel 最多使用一个 DF shadow，因此不应把本警告变成大量新阴影源。
- 不要用 `r.PathTracing` 作为画质验证。它和本样片的实时 practical/体积方案不是同一条路径，且当前 Metal/工程设置没有把它作为默认。
- 建议同时截取 `High` 和 `Cinematic` 的门口、庭院中段、转身回看三张图，比较局部光束边缘、地面石材读数和暗部是否仍能辨认。
- 如果黄昏 shadow side 仍偏暗，只调 `DuskSkyFillEV`（High 默认 0.85）；不要用曝光 bias/整屏曝光或新增门灯去补。`0.80–1.00` 是本轮目标区间。

## 4. 为什么没有改更多

- 没有改 Pawn：真实固定灯和路线已经由 `AAshPlayPawn` 持有，rig 只读状态并绑定源。
- 没有改地图/Content：所有组件运行时创建，避免把测试灯、代理或材质写进 `ThreePlayable`；教堂光束只复用真实祭台火盆。
- 没有改 Config：`r.RayTracing` 是当前进程级项目设置；强行写 CVar 或路径追踪会突破本轮边界。
- 没有把 VSM 溢出当成代码能单独修复的问题：它来自现有非 Nanite 场景几何和阴影覆盖，真正修复需要内容/项目级方案；本轮只避免新增更多 VSM 投射者。
- 没有新增测试文件：按你限定的可写范围，验证入口以运行时 `Report` 和 Metal 观察为准；代码未运行 UBT/UE。
