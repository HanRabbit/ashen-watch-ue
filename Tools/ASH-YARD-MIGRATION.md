# 庭院湿泥 / 轮辙 / 排水 / 脚印独立层

资源在独立的 UE 5.8.4 无模块工程导入并回读，不改原地图和碰撞；随后已接入可玩 Pawn 并完成完整 Mac Editor/Game 构建。`AshenWatch.Yard.*` 三项均通过，见 [整体验收](../Docs/FULL-MIGRATION.md)。

## 已交付

### `/Game/ThreePlayable/Yard`

- `StaticMeshes/SM_AshYardMud`：5,448 三角。保留三处泥面外扩 1 m 的 fitted soil support，
  可见轮廓始终落在这层支撑内部，不再由 `isYardMud()` 的整三角选择决定；仍沿用原石板间隙，
  没有复制整院地面或整张地形。
- `StaticMeshes/SM_AshYardDrainIron`：180 三角，13 根格栅与两端压条。
- `StaticMeshes/SM_AshYardDrainStone`：96 三角，两块不规则地漏边石。
- `StaticMeshes/SM_AshYardDrainBed`：12 三角，暗色槽底。
- `Materials/M_AshYardMud`：使用原 `brown_mud_leaves_01` 的 diff/normal/ARM，并采样 1024×1408 的
  `Textures/T_AshYardMudCoverage`。该控制图沿用 Web 控制场：R=接触裁剪后的泥面覆盖，
  G=湿度，B=轮辙/径流压痕。材质为 Masked，R 经 TemporalAA dither 形成连续软边；没有把
  可见边缘重新落回铺地三角。基色已压暗并去绿化，湿感只通过 roughness 保留
  （`0.91 - 0.34*wet - 0.12*rut`），不再用高亮颜色冒充积水。
- `Materials/M_AshYardDrainIron|Stone|Bed`：独立排水构件材质。
- `Materials/M_AshYardFootprint` + `Textures/T_AshYardFootprintMask|Normal`：运行时脚印贴花。

资源回读结果：四个 mesh 的 LOD0 三角数逐一匹配，包围盒最大误差 0.00010 cm；材质全部编译保存；
泥面视觉控制图为 1024×1408，footprint mask/normal 分别为 512×512。泥层保持 Masked 而非 Translucent，
因此脚印 deferred decal 仍写入 GBuffer。导入命令可重复执行，只会覆盖 `/Game/ThreePlayable/Yard`。

### 自包含运行时

- `AAshYardDetails`
  - 构造时挂四个 NoCollision 局部网格，位置固定在世界原点（源几何已烘焙世界坐标）。
  - `UAshYardWorldSubsystem` 只在 `ThreePlayable`/其 PIE 世界运行时生成一个 `RF_Transient` 实例。
  - 因此不需要保存地图，也不会改原 Actor/静态层。
- `UAshYardSurfaceComponent`
  - `IsMud(FVector WorldLocation)`：UE 厘米；默认只接受 Z=-15..35 cm 的 1F 脚底。
  - 精确同步 Web `isYardMud()`：覆盖阈值 0.40 + 石缝/地漏边石接触掩码。
  - CPU 掩码为 512×704（约 4.1 cm/texel），生成自当前 Web 接触查询。
  - `SimulationToWorld / WorldToSimulation` 处理 `(x,z)m -> (100x,-100z,100y)cm`。
- `UAshYardFootprintComponent`
  - 36 个 decal 的固定池，默认寿命 24 s、末 8 s 平滑淡出。
  - `SpawnFootprint()` 只会在 `IsMud()` 为真时留下脚印，并向下 trace 现有地面作为投影面。
  - 池满时复用最老的一个，不会无限增长；`ClearFootprints()` 可清场。

## 集成接口

音效最直接：

```cpp
#include "AshYardWorldSubsystem.h"
#include "AshYardDetails.h"

const bool bMud = UAshYardFunctionLibrary::IsAshYardMud(this, FootWorldLocation);
// 或保留 actor 指针：
if (AAshYardDetails* Yard = UAshYardFunctionLibrary::GetAshYardDetails(this))
{
    const bool bMudAtFoot = Yard->IsMud(FootWorldLocation);
    // Yard->GetSurfaceComponent()->IsMud(...) 也是同一个接口。
}
```

脚掌落地事件中同时留印：

```cpp
if (AAshYardDetails* Yard = UAshYardFunctionLibrary::GetAshYardDetails(this))
{
    const bool bMud = Yard->GetFootprintComponent()->NotifyFootstep(
        FootWorldLocation,          // UE cm
        CharacterForward,           // 任意世界方向；组件会去掉 Z
        bLeftFoot,
        bSprint ? 1.0f : 0.82f);
    // bMud 可用于选择 mud footstep cue；组件不依赖音频模块。
}
```

只有仿真坐标时：

```cpp
const FVector World = UAshYardSurfaceComponent::SimulationToWorld(SimX, SimZ, SimY);
```

建议沿用 Web 的 `plantId` 边沿检测：只在脚从空中变为 planted 且 `plantId` 增加时调用一次，而不是
每帧写 decal。

## 独立导入 / 重生成

```bash
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
Tools/import-ash-yard-mac.sh /Users/han/Projects/Software/JavaScript/ashen-watch
```

脚本执行：

1. `SourceArt/Tools/export_ash_yard.mjs`：通过 Vite SSR 跑当前 Web paving，导出暴露泥面、接触掩码与
   排水几何。
2. `SourceArt/Tools/generate_ash_yard_assets.py`：生成 GLB、脚印 RGBA/normal、诊断 mask PNG 和
   `Source/AshenWatch/Private/AshYardContactMask.inl`。
3. `Tools/ue/import_ash_yard.py`：在临时无模块 UE 工程中导入、建材质、编译、保存、回读。
4. 只把 `Content/ThreePlayable/Yard` 新资产拷回目标工程。

全程不调用 UBT，不加载或保存地图。导入日志留在 `Saved/AshYardImport.*/import.log`。

## 客观限制

- 现有地板与碰撞冻结，因此泥面是把 Web 相对起伏压缩成 +0.1..1.0 cm 的局部薄层；排水沟是
  +0..1.1 cm 的表面构件，不是真实开槽，格栅下仍是原地板。不能在不改静态层的前提下获得真实
  排水腔体、碰撞下沉或轮胎几何压力。
- CPU `IsMud` 保持 512×704 最近 texel 查询；视觉控制图提高到 1024×1408，并以 coverage=.40 为阈值中心。
  两者在 2–4 cm 级边界可能有差异；视觉边缘没有使用支撑网格三角形作为轮廓。
- Web 源只有泥地溅点和踩水涟漪，没有持久脚印系统；这里 24 s/8 s 的脚印淡出是新 UE 设计参数，
  可按可读性和性能调整。
- 材质保留原泥扫描和 Web 的覆盖/湿度/压痕控制，但没有迁入 Web 的全套程序化积水、反射和后期
  天气；这些仍属于其他材质/大气模块。
- 在整合后的 `ThreePlayable`，Pawn 已将左右脚落地标记和同一足底坐标同时交给脚印与音频：庭院裸泥使用三种泥脚步，门房 1F 用木声，其余石声。没有骨骼时才使用实际位移阈值。ARM 纹理在 Metal 上使用 Masks 采样，独立读取覆盖 R、湿度 G、压痕 B。
- 原独立导入记录不是最终验收；整合后的 Editor + Game 构建、Yard 三项测试和庭院实拍见 [完整运行记录](../Docs/FULL-MIGRATION.md)。
