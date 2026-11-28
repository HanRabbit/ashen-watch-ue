# ThreePlayable 远堡替换（KeepCut + RidgeKeep）

状态：**离线裁剪和运行时接线已完成；UE 导入 commandlet 未在本轮执行。**

本方案真正替换旧远堡，不是在新堡上叠加。旧 KEEP 只从源 `Scenery.glb` 的 Stone / Roof / Apertures 三个网格中按连通分量删除；山地 Land、次级关口村、废塔及它们保留下来的夜窗不动。新 `SM_RidgeKeep` 由单独的 PBR 导入链负责，本轮不导入、不改它的资产或材质。地图包不保存、不修改。

## 1. 源远堡识别

源文件：`SourceArt/three/scenery/Scenery.glb`

坐标约定：源 GLB 为 Three y-up；UE 网格坐标为 `(100x, 100z, 100y)` cm。截图机位使用 Web 模拟坐标，导入相机时使用 `(100x, -100z, 100y)` cm，因此：

```text
Web 模拟机位 (58,46,-18) -> UE (5800,1800,4600) cm
Web 目标     (120,72,-70) -> UE (12000,7000,7200) cm
```

旧 KEEP 是 `SM_Stone` / `SM_Roof` / `SM_Apertures` 中位于 `x>=80 m, z>=55 m` 的孤立高象限连通分量。低处的次级关口村/废塔在 `z<=0`，不进入该门限。

实际连通分量统计：

| 网格 | 源 tris | 旧 KEEP 删除 | 保留 | 保留分量位置 |
|---|---:|---:|---:|---|
| Stone | 3,392 | 2,200 tris / 112 components | 1,192 tris / 61 components | 次级村、废塔、近处岩块 |
| Roof | 544 | 320 tris / 4 components | 224 tris / 15 components | 次级屋顶 |
| Apertures | 513 | 324 tris / 36 components | 189 tris / 21 components | 次级村/废塔夜窗 |
| **合计** | **4,449** | **2,844 tris** | **1,605 tris** | |

旧 KEEP 聚合 bounds（源 glTF 米）：

```text
min = (112.345, 30.707, 77.957)
max = (155.591, 97.045, 115.916)
```

删除的 36 个 Apertures 分量只包含旧堡窗洞；保留下来的次级夜窗顶点色和 `AperturesMID` 路径仍按原 material pass 工作。

## 2. 离线裁剪与生成

脚本：`Tools/cinematic_keep/cut_scenery_keep.py`

输出：

- `Tools/cinematic_keep/generated/SceneryKeepCut.glb`
- `Tools/cinematic_keep/generated/keep_cut_manifest.json`

算法：

1. 对 Stone/Roof/Apertures 的三角按重合位置焊接（0.0001 m）后做共享索引连通分量。
2. 只有整个分量 bounds 的 `min.x >= 80 m` 且 `min.z >= 55 m` 才归入旧 KEEP；跨越到低处的连通件不会被误删。
3. 余下 primitive 原样引用源 POSITION/NORMAL/TEXCOORD_0/COLOR_0 accessor，只新增过滤后的 index accessor；不重写 UV、法线、顶点色或顶点位置。
4. 生成三个 mesh：

```text
SM_Stone_KeepCut     1,192 tris
SM_Roof_KeepCut        224 tris
SM_Apertures_KeepCut   189 tris
```

离线运行（不启动 UE）：

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
python3 Tools/cinematic_keep/cut_scenery_keep.py
```

## 3. UE 导入 commandlet

脚本：`Tools/cinematic_keep/import_keep_cut.py`

它会：

- 导入 `SceneryKeepCut.glb` 和 `RidgeKeepFoundation.glb`；
- 写到 `/Game/ThreePlayable/DistantScenery/KeepCut/*`；
- 给 Stone/Roof/Foundation 设置 100% keep/fallback Nanite（`PERCENT_TRIANGLES`、`fallback_relative_error=0`）；
- Apertures 保持非 Nanite，以便原夜窗/遮罩材质路径稳定；
- 将四个 mesh 的槽位绑定到现有 `M_AshDistantScenery{Stone,Roof,Apertures}`；
- 验证三角数、bounds、材质和 staging 清理；
- **不导入 RidgeKeep、不加载或保存地图**。

先运行离线 fitter（生成基础并固定朝向/底高）：

```sh
python3 Tools/cinematic_keep/fit_ridge_keep.py
```

运行 UE commandlet（由用户统一在引擎主线程执行）：

```sh
UE='/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd'
PROJ='/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject'
"$UE" "$PROJ" -run=pythonscript \
  -script='/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Tools/cinematic_keep/import_keep_cut.py' \
  -unattended -NullRHI -NoSound -NoSourceControl -NoAssetRegistryCacheWrite \
  -abslog=/tmp/aw-keep-cut-import.log
```

预期最终包路径：

```text
/Game/ThreePlayable/DistantScenery/KeepCut/SM_Stone_KeepCut
/Game/ThreePlayable/DistantScenery/KeepCut/SM_Roof_KeepCut
/Game/ThreePlayable/DistantScenery/KeepCut/SM_Apertures_KeepCut
/Game/ThreePlayable/DistantScenery/KeepCut/SM_RidgeKeepFoundation
```

新堡 PBR 资产由用户负责，目标路径：

```text
/Game/ThreePlayable/CinematicDressing/SM_RidgeKeep.SM_RidgeKeep
```

## 4. 运行时替换

文件：`Source/AshenWatch/Private/AshDistantSceneryOverlay.cpp`、`Public/AshDistantSceneryOverlay.h`

顺序：

1. `LoadAssets` 加载现有远景材料和 KeepCut 三个 mesh，并检查新 `SM_RidgeKeep`。
2. `ApplyOverrides`先完成原有 43 个远景组件的材质 pass（日志字符串不改，仍为 43 组件/24 sectors/3200 trees）。
3. 不调用源组件的 `SetStaticMesh`（避开 static mobility guard）。三个 KeepCut mesh 使用 transient renderer，在新 keep + foundation 全部注册成功前，旧三个组件保持可见。
4. 新 keep + foundation 全部注册后，逐个创建三个 KeepCut transient renderer；**任一 renderer 注册失败，全部销毁新 renderer、keep 和 foundation，旧堡保持可见**。
5. 只有三个 renderer 全部成功，才一次性隐藏/关闭 Stone/Roof/Apertures 源组件的渲染和阴影；源组件保留给碰撞/导航/actor 引用。
6. KeepCut/foundation/新堡任一缺失、bounds 无效或事务任一步失败时，原旧堡保持不变，完整回退；不会出现 2/3 部分替换。
7. 新 keep 和 foundation 无碰撞、无导航、不生成 overlap，`cast_shadow=true`；场景组件仍由 transient overlay actor 持有。

新堡放置：

```text
RidgeKeep center UE cm = (14400.0, 9500.0)
Keep base UE cm        = 5005.52
Foundation bottom UE cm= 3517.06
Scale                  = 20.5
Yaw                    = 29.03107 deg
Footprint              = about 39.0 x 34.8 m
Keep top               = about 8882.44 cm
```

这些值来自实际 `SourceArt/cinematic_dressing/RidgeKeep.glb`：

- 取底部 5% 顶点的凸包（21 个 hull 点）作为新堡投影足印；
- 对 hull 边缘每条边采样 16 点，和旧 KEEP 的 Stone 主轴做 PCA 对齐；
- 在旧堡附近搜索局部山脊，选定 `(144,95)m`；该处 footprint 边缘地形为 `37.13..49.86m`，range 12.73m，较旧中心明显更均匀；
- keep base 取 edge max + 0.2m = 50.055m；
- foundation 从 keep base 向下延伸至 `35.17m`，低于 edge min 1.96m，保证边缘不入空；
- foundation 是 84 tris 的低面数闭合 frustum，顶部按实际 hull 外扩 1.02、底部外扩 1.16，使用现有 Stone MID；不是新 PBR 替身；
- 新堡保持约 39m footprint / 38.8m tower height，塔楼轮廓保留；
- 若 Hyper3D 正面朝向与 PCA 主轴不一致，只需调 `RidgeKeepYawDegrees`；当前 29.03107°。

## 5. 机位坐标

### 远堡固定验收机位（真实 Web 同机位）

```text
Web 模拟：position=(58,46,-18)  look=(120,72,-70)
UE cm：   position=(5800,1800,4600)
          look=(12000,7000,7200)
          rotation=(pitch 17.8125, yaw 39.9869, roll 0)
          55° vertical / 85.5656° horizontal (16:9)
```

### 普通游玩朝向远堡

真实玩家出生点来自 `Tools/ue/create_playable.py`：

```text
Ashen_GatehouseStart = (0, 550, 95) cm，yaw=-90°
```

若玩家在出生点面向旧堡中心，控制指向：

```text
look target = (14400.0, 9500.0, 7405.5) cm
control rotation = (pitch 22.8615°, yaw 31.8621°, roll 0°)
无碰撞过肩估算相机 = (-307.3, 450.9, 124.9) cm
```

这是第三人称相机的前方控制方向；实际相机位置还由默认 3.4 m boom、0.78 m shoulder、1.62 m pivot、碰撞/墙体遮挡决定，不能把上方控制角当作固定相机 actor。实际过肩相机由运行时相机组件求值。

## 6. 验收与边界

- [x] 旧 KEEP 仅从 Stone/Roof/Apertures 连通分量中删除，Land 不参与。
- [x] 次级关口村/废塔及其夜窗保留（Apertures 189 tris / 21 components）。
- [x] KeepCut GLB 的 UV、法线、顶点色、索引引用来自源 accessor。
- [x] 运行时先挂新堡 + foundation，再原子创建三个 KeepCut transient renderer；失败时旧堡完整保留。
- [x] 不使用源组件 SetStaticMesh，规避 static mobility guard。
- [x] 既有 smoke 的 43 components / 24 sectors / 3200 trees 日志字符串未改。
- [x] 未改地图，未导入新的 PBR RidgeKeep。
- [ ] UE commandlet 导入与最终画面/夜窗实测由用户统一执行。

不要用屏蔽 VSM 警告、整图关阴影或降低分辨率代替本替换；远堡的真实几何替换必须由 KeepCut + RidgeKeep 这条链路完成。
