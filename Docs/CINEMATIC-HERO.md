# Cinematic Hero — Courtyard Stone Well

本轮只处理 `ThreePlayable` 中旧井的**可见模型替换**。不修改地图、不修改 `AshSim` 碰撞、不改变交互、
不重跑 build/cook。实得 GLB 已离线取证。主线程已完成一次 staging import，日志在
`/tmp/pres-import_cinematic_hero_well.log`；首跑因把 Nanite fallback `9,748` 当成 source 而中止，
最终资产尚未验收。本线程只负责 runtime gate 与最终文档，导入脚本由主线程继续修、跑。

## 1. 实得资产事实

源文件：

```text
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/SourceArt/cinematic_hero/Well.glb
27,809,936 bytes
sha256 c2642b3c5d446892338c07575bba417ef2206b932a3a7e6645f33c52ca57a401
```

几何与场景：

| 项目 | 实测 |
|---|---:|
| triangles | 300,000 |
| vertices | 290,883 |
| nodes / meshes / primitives | 1 / 1 / 1 |
| materials | 1，双面 `doubleSided=true` |
| UV0 | 有 |
| NORMAL | 有，单位长度 |
| TANGENT | 无；UE 从 UV0/NORMAL 自动求切线 |
| glTF bounds min | `(-0.704842, -0.952916, -0.655061)` m |
| glTF bounds max | `(0.705708, 0.949856, 0.651910)` m |
| UE bounds min | `(-70.484, -65.506, -95.292)` cm |
| UE bounds max | `(70.571, 65.191, 94.986)` cm |
| UE size | `141.055 × 130.697 × 190.277` cm |
| UE bounds center | `(0.043, -0.158, -0.153)` cm |
| pivot | `(0, 0, 0)` cm，节点无 TRS |

形状不是井圈占位体，而是完整庭院石井：

- 圆形石砌井圈与低矮圆/多边形基座；
- 双坡石瓦/木瓦屋顶与裸露木梁；
- 木井架、绞盘轴、绳、木桶；
- 井圈内部有封闭盘面/井内表面；
- **没有额外的大地面平面**，没有超出井体的大地台。基座直径 1.31 m，和井体是一体的，不是场景地面。

模型整体归一化在约 `1.9 m` 高，pivot 在几何中心附近而不是脚底。因此不能直接把它放回
`Three_well` 的原点；必须按包围盒脚底和平面中心重新锚定。证据图：

![Authored well evidence](../Tools/cinematic_hero/evidence/well_authored_evidence.png)

## 2. PBR / 纹理体检

| 角色 | 图片 | 尺寸 | 结论 |
|---|---|---:|---|
| base color | `texture_diffuse` | 2048² | 非空、非纯色，sRGB |
| tangent normal | `texture_normal` | 2048² | 非空，RGB 均值约 `(127.1, 127.1, 252.2)`，线性 |
| packed MR | `texture_metallic-texture_roughness` | 2048² | 非空，G=roughness，B=metallic |

离线像素抽样：MR 的 G 均值约 `235/255 = 0.922`，B 均值约 `7.3/255 = 0.029`。
这符合石/木/绳的粗糙非金属表面，不存在“石材被整片做成金属”的打包错误。

材质无 occlusion、无 emissive、无 alpha；不透明、双面。导入器不依赖 Interchange 自动生成的
通用材质，而是用上述三张纹理创建专用材质：

```text
/Game/ThreePlayable/CinematicHero/Materials/M_AW_CinematicHero_Well
```

材质固定：

- `TwoSided = true`
- `BaseColorTexture` → `MP_BASE_COLOR`
- `NormalTexture` → `MP_NORMAL`
- `MR.G` → `MP_ROUGHNESS`
- `MR.B` → `MP_METALLIC`
- `TextureCoordinate(0)`，tiling `1,1`

## 3. 旧井锚点与等比缩放

旧井（现役 `Three_well`）实测：

| 项目 | 实测 |
|---|---:|
| UE size | `250.529 × 250.598 × 273.849` cm |
| UE bounds min | `(174.650, -1425.085, -8.508)` cm |
| UE bounds max | `(425.179, -1174.487, 265.340)` cm |
| UE bounds center | `(299.915, -1299.786, 128.416)` cm |
| pivot | `(0, 0, 0)` cm，几何烘在世界坐标中 |
| 碰撞圆柱 | center `(300, -1300)` cm，radius `130` cm，base `0` cm |
| 碰撞高度 | `105` cm；视觉总高 `273.849` cm |

实得新井比旧井紧凑，宽深比也不同。按旧井**视觉总高**做等比缩放，而不是非等比拉伸：

```text
uniform scale = 273.84855 / 190.27727 = 1.43920791
placed size   = 203.007 × 188.100 × 273.849 cm
```

相对旧井：X `-19.0%`，Y `-24.9%`，Z `+0.0%`。这是有意选择：

- 高度、屋檐顶线、玩家视高一致；
- 新井没有旧井那圈过大的地面裙边，避免把石材/地面重复铺满庭院；
- 若按旧井 250 cm 平面尺寸缩放，模型高度会到约 3.4–3.5 m，明显高过旧井，故拒绝；
- 若只保留 1:1 的 190 cm 原高，井体又明显小于现役碰撞与庭院视高，故也拒绝。

运行时由旧组件包围盒算出同一比例，并按旧井 bounds 的平面中心和最低点落位。预期临时视觉组件
pivot 位置为：

```text
(299.852, -1299.559, 128.636) cm
```

缩放后 bounds 仍为：

```text
min(-8.508 … 265.340) cm Z
center(299.915, -1299.786, 128.416) cm
```

朝向：实得模型的 gable/桶正对 glTF `-Z`，即 UE `-Y`（庭院来向）。首版 `HeroYawOffsetDegrees = 0`，
让正立面和桶朝向主要接近方向。它与旧井屋顶脊线并不完全同向（旧脊线约绕 Z 偏 12.6°，新模型内部
屋顶脊线与绞盘轴又互相垂直）；所以不强行扭到旧脊线，先以模型自身正面和可读性为准。
如果最终画面要求匹配旧屋顶轮廓，才把 C++ 常量改到约 `102.6°`。

## 4. 生成资产路径

导入成功后只生成以下 cook 可见资产（全部位于已配置 `DirectoriesToAlwaysCook` 的
`/Game/ThreePlayable` 下）：

```text
/Game/ThreePlayable/CinematicHero/StaticMeshes/SM_AW_CinematicHero_Well
/Game/ThreePlayable/CinematicHero/Materials/M_AW_CinematicHero_Well
/Game/ThreePlayable/CinematicHero/Textures/T_AW_CinematicHero_Well_BaseColor
/Game/ThreePlayable/CinematicHero/Textures/T_AW_CinematicHero_Well_Normal
/Game/ThreePlayable/CinematicHero/Textures/T_AW_CinematicHero_Well_MetallicRoughness
```

网格设置（导入契约，主线程脚本负责落实）：

- source 三角形必须从 **source mesh description** 读取：
  `get_static_mesh_description(0).get_triangle_count() == 300,000`。
  不能用 `get_num_triangles(0)` 代表 source；首跑显示的 `9,748` 是自动 Nanite fallback。
- Nanite enabled，`KeepPercentTriangles = 1.0`，`ExplicitTangents = true`。
- Fallback：`GenerateFallback = Enabled`，`FallbackTarget = PercentTriangles`，
  `FallbackPercentTriangles = 1.0`；full fallback 应约 300,000 tris（允许极小剔除，runtime 阈值 290,000）。
- `GetNumNaniteTriangles()` 返回 **Nanite input triangles**，预期仍约 300,000；它不是 build log 的 cluster stream。
  首跑 build log 的 `614,308` 是 cluster 展开后的三角形数，只作诊断，不能拿去和 source 或 fallback 比。
- 单材质槽；
- bounds 与离线 GLB 转换值误差 ≤ 1 cm。

导入器使用临时 `CinematicHero/Staging`，确认单网格 + 三张纹理后再重命名到稳定路径；成功后清空
staging，避免重复打包一份未引用网格。

## 5. Runtime 挂载规则

`UAshCinematicHeroWellSubsystem` 只在 map name 包含 `ThreePlayable` 时运行（PIE 的
`UEDPIE_0_ThreePlayable` 同样覆盖）。

执行顺序与边界：

1. 延迟到下一 tick，让现有 `AshThreeSceneMaterialSubsystem` 的旧井材质统计先正常完成；
2. 按旧网格 package `/Game/ThreeOriginal/well/well/StaticMeshes/well` 找到**唯一**旧井组件；
3. 校验新网格：存在、位于 `/Game/ThreePlayable/CinematicHero/`，然后走**独立**渲染密度 gate：
   - `fallback_lod0_tris >= 290,000`（full fallback 路径），或
   - `HasValidNaniteData()` 且 `nanite_input_tris >= 290,000`（Nanite 路径；不是 614k cluster 数）。
   两者可以同时满足。若 Nanite 数据缺失但 full fallback 完整，允许 fallback-only 挂载；
   网格必须只有一个材质槽，且槽位必须精确指向
   `M_AW_CinematicHero_Well` 且 `IsTwoSided()` 为真；
4. 校验源比例、等比缩放和平面漂移：
   - source height/plan ∈ `[0.85, 1.45]`；
   - 等比缩放后 X/Y 只允许缩小 ≤ 30%、放大 ≤ 10%；
5. 在旧 Actor 上创建**一个** transient visual-only `UStaticMeshComponent`，无碰撞、无导航、无 overlap；
6. 新组件按旧井 bounds 的 XY 中心、最低 Z 对齐，误差 > 1 cm 就拒绝；
7. 只有全部通过后，才 `SetVisibility(false)` 旧可见网格（不向子级传播）；
8. 旧组件继续保留，旧碰撞、旧 Actor、旧材质 pass 全部不动；新组件不参与 gameplay。

因此不存在“新模型 + 旧可见模型”叠模，也不会把新井地面/旧井地面重复铺开。若新资产缺失、
full fallback 与 Nanite 两条路径都不达标、比例不合格或锚点漂移，旧井保持原样。

成功日志（fallback 与 Nanite input 都应约为 300,000；build log 的 cluster 数不出现在此 gate）：

```text
ASH_CINEMATIC_HERO_WELL_MOUNTED mesh=/Game/ThreePlayable/CinematicHero/StaticMeshes/SM_AW_CinematicHero_Well
path=nanite+full_fallback fallback_lod0_tris=300000 nanite_input_tris=300000 valid_nanite=1
scale=1.439208 source=(141.1 x 130.7 x 190.3) cm placed=(203.0 x 188.1 x 273.8) cm
anchor=(299.92, -1299.79, -8.51) bottom_error=0.0000 height_error=0.0000 legacy_collision_preserved=1
```

如果运行时 `HasValidNaniteData()` 为 false，但 `fallback_lod0_tris` 仍是约 300,000，会记录
`path=full_fallback` 并正常挂载；这覆盖非 Nanite runtime。低于两个阈值才安全回退。
若只有 Nanite 路径达标而 fallback 仍低，会额外记录 `ASH_CINEMATIC_HERO_WELL_FALLBACK_LOW`，
非 Nanite target 会保持旧井而不显示低面 fallback。

安全回退日志：

```text
ASH_CINEMATIC_HERO_WELL_SKIPPED ... legacy visible mesh and collision preserved.
```

## 6. 确切命令

### 6.1 离线复检（不启动 UE）

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue

python3 Tools/cinematic_hero/inspect_well_glb.py \
  --target SourceArt/cinematic_hero/Well.glb \
  --reference SourceArt/three/well.glb \
  --json Tools/cinematic_hero/well_inspection.json \
  --summary-only
```

输出：`Tools/cinematic_hero/well_inspection.txt`（人读）和 `well_inspection.json`（完整证据）。
若目标 GLB 不存在，命令仍成功，状态为 `reference_only`，并明确提示不得生成 UE 资产。

### 6.2 导入（不加载/保存地图）

推荐包装命令：

```sh
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_hero/import-cinematic-hero-well-mac.sh
```

等价直连命令：

```sh
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject" \
  -run=pythonscript \
  -script="/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_hero/import_cinematic_hero_well.py" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding -NoAssetRegistryCacheWrite
```

只验证已有资产、不重导：

```sh
AW_CINEMATIC_HERO_VERIFY=1 \
"/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd" \
  "/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject" \
  -run=pythonscript \
  -script="/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_hero/import_cinematic_hero_well.py" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding -NoAssetRegistryCacheWrite
```

导入成功必须看到：

```text
ASH_CINEMATIC_HERO_IMPORT_OK
```

并生成：

```text
Tools/cinematic_hero/well_import_report.json
```

### 6.3 你统一执行的 build / 验收（本线程未运行）

```sh
"/Users/Shared/Epic Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh" \
  AshenWatchEditor Mac Development \
  -Project="/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject" \
  -WaitMutex -NoHotReloadFromIDE

"/Users/Shared/Epic Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh" \
  AshenWatch Mac Development \
  -Project="/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject" \
  -WaitMutex -NoHotReloadFromIDE
```

验收时只需在 ThreePlayable/PIE 日志 grep：

```sh
grep -E 'ASH_CINEMATIC_HERO_WELL_(MOUNTED|SKIPPED)' /path/to/editor.log
grep -E 'AshThreeSceneMaterials: evaluated .* replaced 33 on 7 component' /path/to/editor.log
```

预期第一条是 `MOUNTED`；第二条仍为原来的 33/7，证明旧材质 pass 未被破坏。若第一条是 `SKIPPED`，
旧井仍在，直接看括号里的拒绝原因。

打包仍使用现有：

```sh
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/verify-playable-mac.sh package
```

不需要修改 `Config/DefaultGame.ini`：`/Game/ThreePlayable` 已经是 always-cook 根。

## 7. 文件清单

```text
Tools/cinematic_hero/inspect_well_glb.py
Tools/cinematic_hero/import_cinematic_hero_well.py   # 主线程继续修/跑；runtime 只依赖最终资产契约
Tools/cinematic_hero/import-cinematic-hero-well-mac.sh
Tools/cinematic_hero/well_inspection.json
Tools/cinematic_hero/well_inspection.txt
Tools/cinematic_hero/evidence/well_authored_evidence.png
Source/AshenWatch/Public/AshCinematicHeroWellSubsystem.h
Source/AshenWatch/Private/AshCinematicHeroWellSubsystem.cpp
Docs/CINEMATIC-HERO.md
```

## 8. 当前边界

- 本线程未运行 UE/build/cook；主线程首跑 staging import 已记录在
  `/tmp/pres-import_cinematic_hero_well.log`，最终资产由主线程重跑。
- 未保存地图。
- 未修改交互、碰撞、地图或其他 SourceArt。
- 没有 GLB 时：importer 在启动 UE 前直接退出；runtime 找不到生成网格也保持旧井可见。
- 导入失败时：旧井仍是唯一可见井；已导入的 staging 不参与 runtime。
- 首跑 `9,748 triangles` 是 Nanite fallback，不是 source。最终验收必须分开看：
  source mesh description `300,000`、fallback LOD0 `~300,000`、Nanite input `~300,000`、
  build log cluster stream `614,308`（仅诊断，不参与 source/fallback 判定）。

## 9. Motion review final14（2026-11-27）

最终可信 motion replay：

```text
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Saved/MotionReview/replay-UfUljylN
```

Automation `Success`，45 checks / 0 failed，336 data rows、333 film frames、11 stage keys。冻结输入：
`/private/tmp/aw-cinema-baseline.Ohp09nd7/Saved/MotionReview/replay-YxVVYjH0`。

关键回归：

- Walk quiet-foot proxy `0.0818 -> 0.0174 cm`；planted 3D median left `0.3376 -> 0.0175 cm/frame`，right `0.6594 -> 0.2810 cm/frame`。
- Sprint quiet-foot proxy `0.2507 -> 0.0499 cm`；左脚 planted median 仍高于 old（`0.7245 vs 0.2507`），保留为视觉复核 residual。
- Diagonal forward-right quiet-foot proxy `0.0571 -> 0.0227 cm`。
- Stop and diagonal-stop final both feet planted, zero quiet dual-airborne frames；详情见报告。

最终 A/B、JPEG、CSV、JSON、timeline 和 checksums：

```text
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-report.md
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-ab.mp4
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-walk-planted.jpg
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-stop-closed.jpg
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-diag-stop-closed.jpg
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14.csv
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-report.json
/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/verification/cinematic/aw-motion-final14-SHA256SUMS.txt
```
