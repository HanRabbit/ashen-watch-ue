# 原版模型直迁：庭院与远景

打开 `/Game/Maps/ThreeOriginal`。这是原模型核对关卡，不是游戏默认地图，不依赖旧的 Blender 重建版 Blockout。相机为 `Three_ReferenceCamera`。来源是 Web 工程干净提交 `a7de377916c5c39f15acfefe524a07599197eacd`，不包含之后未提交的 Web 改动。

| 导出层 | Three 可见网格 | 源三角形 | 内容 |
|---|---:|---:|---|
| architecture | 27 | 159,759 | 原版城墙、门楼、外堡及静态场地 |
| landmarks | 15 | 71,222 | 包含礼拜堂及尖塔的地标层 |
| floors | 19 | 39,724 | 楼层、楼梯、廊桥和地下空间 |
| well | 8 | 13,400 | 游戏实际使用的井架、井圈、绞盘与吊桶，不是替代模型 |
| furniture | 70 | 199,480 | 原版静态陈设；不重复导出井 |

导出工具读取游戏运行时的 BufferGeometry 和世界变换。每层合成一个多材质静态网格，所有 Actor 在原点，世界位姿只烘焙一次。Three 世界 `(x,y,z)` 米 → UE `(100x,100z,100y)` 厘米；Three 世界 z 已经是模拟北向的负值。GLB 内含原版 PBR 贴图（本批上限 1024），重新打开已导入的 UE 关卡不依赖 `/tmp` 或 Vite。数据贴图先转成可编码的图像，WebP 解码后以 PNG 嵌入；不把自定义 GLSL 效果当作贴图。混合顶点色的网格为未着色图元补白，避免 UE 导入后墙地变红。

## 复现

1. 在上述 Web 修订的干净检出中安装锁定依赖，启动 Vite **开发**服务。导出脚本从当前 Web 工程运行，`AW_URL` 指向这份干净检出；不需要改游戏入口或发布构建。
2. 运行以下命令（`WEB` 和 `UE` 分别为两个仓库的绝对路径，`ENGINE` 指已安装 UE 的 `Engine` 目录）：

   ```sh
   AW_URL=http://127.0.0.1:4180 node "$WEB/tools/export-ue-static.mjs" "$UE/SourceArt/three" well landmarks floors architecture furniture
   "$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$UE/AshenWatch.uproject" -run=pythonscript -script="$UE/Tools/ue/import_three_slice.py" -unattended -NullRHI
   "$ENGINE/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$UE/AshenWatch.uproject" /Game/Maps/ThreeOriginal -ExecutePythonScript="$UE/Tools/ue/capture_three_slice.py" -unattended -windowed
   ```

3. 导入默认复用已有资产；更新某一层时，在导入命令前加 `AW_REIMPORT_LAYERS=architecture`（多个层用逗号分隔）。脚本校验材质引用、LOD0 三角形数和各轴包围盒（容差 1 cm）。截图保存在 `Saved/Screenshots/ThreeOriginal.png`；本次验收图在 `Docs/verification/three-original-day.jpg`。原版来源与署名清单保存在 `SourceArt/three/credits`。

## 本机验证

UE 5.8.4 导入后重新打开关卡，5 个网格 Actor 及参考相机均可读回。139 个源网格共 483,585 个三角形；本关卡关闭可能使用减面回退网格的 Nanite 后，UE LOD0 总数为 483,553（井 13,380；地标 71,218；楼层 39,722；建筑 159,753；陈设 199,480）。这是参考资产设置，不是全项目设置。每层包围盒按厘米换算与源数据的偏差均不超过 1 cm。白天实拍在独立编辑器进程中从保存的地图生成，没有切换正在工作的 Blockout 编辑器。

## 庭院实例层（2026-11-25）

同一 Web 修订的 `view.level.group` 中，藤叶 1,607、地表落叶 379、草丛 153（6 个原型分别为 5 / 5 / 11 / 34 / 53 / 45 株）。八个 UE ISM 组件合计 2,139 个实例，无额外碰撞，不使用随机位置重建。草模型异步载入完毕后才导出，离线兜底的十字草片不参与。原型 GLB 共用三组材质，单独保存每个实例的 Three 世界矩阵和线性 RGB；UE 材质读取实例数据的前三个浮点数，与基础纹理和材质底色相乘，使用原版 alpha 裁切阈值。

独立 UE 进程重开关卡后：8 个原型的 LOD0 三角数逐一匹配；每个实例均核对原点及三条局部轴的端点，最大分量误差小于 0.000001 cm，全部 6,417 个颜色分量按源浮点值读回一致。再次导入复用组件并替换实例，不会重复叠加。验收是资产与位置检查，不是帧率测试或逐像素材质等效证明。

```sh
AW_URL=http://127.0.0.1:4180 node "$WEB/tools/export-ue-instances.mjs" "$UE/SourceArt/three/instances"
IMPORT="$UE/Tools/ue/import_three_instances.py"
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$UE/AshenWatch.uproject" -run=pythonscript -script="$IMPORT" -unattended -NullRHI
AW_SCATTER_VERIFY=1 "$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$UE/AshenWatch.uproject" -run=pythonscript -script="$IMPORT" -unattended -NullRHI
```

同机位实拍：`Docs/verification/three-courtyard-scatter-day.jpg`；局部对比：`Docs/verification/three-courtyard-scatter-comparison.jpg`（左为上一批，右为本批）。

## 远景层：山谷、城堡与冷杉林（2026-11-25）

从同一干净修订的 `scenery` 根节点导出全部 43 个直接子节点，不使用当前相机的可见性作为筛选条件。仍放入 `/Game/Maps/ThreeOriginal`，不改默认地图。沿用原模型，不重新生成山形或随机种树。

| 内容 | UE 布置 | 源几何 / LOD0 |
|---|---:|---:|
| 山谷地形、山脊与路面色带 | 16 块静态网格，保留原版井道/地下入口的地表缺口 | 69,860 三角形 |
| 远堡、山口城门、沿路聚落与废墟 | 按石墙、屋面、门窗口合并为 3 个原版网格 | 3,392 / 544 / 513 三角形 |
| 近景冷杉 | 12 个 ISM 组件，760 株 | 每株 96 三角形 |
| 远景冷杉 | 12 个 ISM 组件，2,440 株 | 每株 42 三角形 |

源文件在 `SourceArt/three/scenery/`：`Scenery.glb` 包含 21 个原型，`scenery.json` 保留实例世界变换、线性 RGB 及日间空气颜色，`SceneryGrain.png` 是原版生成的 128×128 纹理。地形顶点色保留，`aBiome` 的两个权重存入 UV0。树木无碰撞，不参与游戏逻辑。地形是原版三角网格，不是重新拟合的 UE Landscape。

### 复现与只读核对

先完成上面的静态与庭院实例层，再执行：

```sh
AW_URL=http://127.0.0.1:4180 node "$WEB/tools/export-ue-scenery.mjs" "$UE/SourceArt/three/scenery"
IMPORT="$UE/Tools/ue/import_three_scenery.py"
UECMD="$ENGINE/Binaries/Mac/UnrealEditor-Cmd"
"$UECMD" "$UE/AshenWatch.uproject" -run=pythonscript -script="$IMPORT" -unattended -NullRHI
AW_SCENERY_VERIFY=1 "$UECMD" "$UE/AshenWatch.uproject" -run=pythonscript -script="$IMPORT" -unattended -NullRHI
AW_CAPTURE_SCENERY=1 "$ENGINE/Binaries/Mac/UnrealEditor.app/Contents/MacOS/UnrealEditor" "$UE/AshenWatch.uproject" /Game/Maps/ThreeOriginal -ExecutePythonScript="$UE/Tools/ue/capture_three_slice.py" -unattended -windowed
```

读取检查包含所有原型的 LOD0 面数与边界、地形渲染缓冲区顶点色和 UV0 抽检、全部 3,200 株树的位置/三轴端点及实例 RGB。为防止不同批次叠加，重跑时复用已命名的 Actor，并替换 ISM 实例。导入复用现有网格和纹理；若更换源修订，需要单独处理资产重导。

本机验证：重复导入后仍为 43 个远景 Actor；独立进程重新加载已保存的地图，21 个原型的 LOD0 面数逐一等于源数据，429 个地形三角形角点的顶点色与 biome UV0 抽检通过。对 3,200 株树逐一检查，原点与三轴端点最大分量误差约 0.000028 cm，9,600 个实例颜色分量无读回差异。之前的 8 个庭院 ISM（2,139 个实例）也独立重开复验通过。

渲染验收：`Three_ReferenceCamera` 保留原庭院机位，`Three_SceneryPanorama` 和 `Three_SceneryKeep` 使用 Web `fixedCam` 的坐标、朝向，以及 **55° 垂直视场**（16:9）。三张 1600×900 截图分别为 [庭院](verification/three-scenery-day.jpg)、[山谷全景](verification/three-scenery-panorama.jpg)、[远堡近照](verification/three-scenery-keep.jpg)；另有 [同机位对照：左 Web、右 UE](verification/three-scenery-keep-comparison.jpg)。

这是日间几何和材质输入验收，不是最终画面等效。UE 保留中性日光；与 Web 相比，远堡及山体更亮，全景左侧山口可见蓝色地平线。原版云层、天空与地平线混合、动态昼夜和最终调色待迁。交互门与灯、角色动画、玩法和性能验收也不属于这一批。
