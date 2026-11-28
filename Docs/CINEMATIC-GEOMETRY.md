# ThreePlayable 巨型场景网格与 VSM 非 Nanite 队列

状态：**已落地 alpha-section 资产与运行时替换；尚不能宣称全局消除警告。**

本轮把 `architecture`、`floors`、`landmarks`、`furniture` 四个超大源网格拆成 opaque / non-opaque 子网格，opaque 使用 Nanite，non-opaque 保持普通渲染。地图包、`ThreeOriginal` 资产、`well` 源引用均未改写。30 秒 Metal `-game` 冒烟中 4 个 section 替换已生效，但 VSM 警告仍出现 1 次，因此剩余非 Nanite 大范围几何仍需单独定位。

## 1. 基线证据

- 入口：`cat /tmp/awcine-before`
- 实际基线目录：`Saved/CinematicReview/before-195438/`
- 基线日志：`Saved/CinematicReview/before-195438/game.log`
- 警告位置：帧 34，地图加载后约 0.4 秒：

```text
[VSM] Non-Nanite Marking Job Queue overflow. Performance may be affected.
This occurs when many non-nanite meshes cover a large area of the shadow map.
```

- 同一次加载中，既有 33 槽材质替换全部成功：

```text
AshThreeSceneMaterials: evaluated 33 mapped slot(s), replaced 33 on 7 component(s); missing=0.
```

- 只读资产审计：`Saved/CinematicGeometry/three-playable-audit.json`。当前地图静态网格组件全部非 Nanite；其中远景 scenery 有 43 个组件，单个 bounds 最大约 218 m，明显大于近景城市巨网格。

## 2. 源 GLB 审计

源材质必须按 glTF `alphaMode` 判断，不能以 UE Interchange 后的槽 blend mode 反推。

| 层 | 源 LOD0 triangles | Opaque | Non-opaque | 处理 |
|---|---:|---:|---:|---|
| architecture | 159,759 | 159,703 | BLEND 54 + MASK 2 | 2 sections |
| floors | 39,724 | 39,724 | 0 | opaque only |
| landmarks | 71,222 | 66,746 | BLEND 2,242 + MASK 2,234 | 2 sections |
| furniture | 199,480 | 183,877 | BLEND 14,968 + MASK 635 | 2 sections |
| well | 13,400 | — | — | **不触碰，由井子代理负责** |

结论：

- 不能把整城源网格直接 duplicate 后整体开 Nanite；BLEND primitive 不适合 Nanite，且会造成默认/回退材质风险。
- 需要按源 GLB primitive 的 `alphaMode` 拆成 opaque 与 non-opaque；拆完仍绑回原 `/Game/ThreeOriginal/.../Materials/*`。
- 源 GLB 不含 `TANGENT` 属性；本轮不重写 `POSITION`、`NORMAL`、`TEXCOORD_0`、`COLOR_0` 或索引 accessor，切线仍由 UE 从未改动的 UV0/NORMAL 生成。
- floors 的 `_RELIEFCARVING` 自定义属性也原样保留在派生 GLB 中。

## 3. 已实现资产

### 3.1 离线 section 生成

工具：`Tools/cinematic_geometry/split_three_sections.py`

- 读取 `SourceArt/three/{architecture,floors,landmarks,furniture}.glb`。
- 按 primitive 材质 `alphaMode` 分桶：`OPAQUE` 与 `BLEND`/`MASK`。
- primitive 原样复制，accessor / bufferView / buffer 不改写，UV、法线、顶点色、索引不变。
- 只生成占位 glTF 材质，不把源贴图再次导入 `/Game/ThreePlayable`。
- 生成文件位于 `Saved/CinematicGeometry/sections/`，属于可再生构建中间物，不提交 327 MB 的派生 GLB。

### 3.2 UE 导入与绑定

工具：`Tools/cinematic_geometry/build_three_playable_sections.py`

- 导入到临时目录 `/Game/__ThreeSectionStaging/...`。
- 每个最终 slot 逐槽匹配并绑定回原 ThreeOriginal MI，禁止保留 staging 材质或贴图。
- 只对 opaque 资产启用 Nanite；non-opaque 显式关闭 Nanite。
- opaque 使用 `PERCENT_TRIANGLES`、`keep=100%`、`fallback=100%`、`fallback_relative_error=0`。注意：只改属性不会重建；脚本使用 `StaticMeshEditorSubsystem.set_nanite_settings(..., True)` 正规 Apply。
- 最终删除 staging，避免 `DirectoriesToAlwaysCook=/Game/ThreePlayable` 把重复材质/贴图烘进包。
- 不加载、不保存任何地图；不写 `well`。

最终资产（共 7 个，约 12 MB）：

| 资产 | 三角数 / 源 section | 槽 | Nanite |
|---|---:|---:|---|
| `SM_AW_Scene_Architecture_OpaqueNanite` | 159,697 / 159,703 | 21 | 是 |
| `SM_AW_Scene_Architecture_NonOpaque` | 56 / 56 | 5 | 否 |
| `SM_AW_Scene_Floors_OpaqueNanite` | 39,722 / 39,724 | 14 | 是 |
| `SM_AW_Scene_Landmarks_OpaqueNanite` | 66,742 / 66,746 | 13 | 是 |
| `SM_AW_Scene_Landmarks_NonOpaque` | 4,476 / 4,476 | 2 | 否 |
| `SM_AW_Scene_Furniture_OpaqueNanite` | 183,877 / 183,877 | 55 | 是 |
| `SM_AW_Scene_Furniture_NonOpaque` | 15,603 / 15,603 | 9 | 否 |

少量差值来自 UE 导入剔除退化三角，未改变 UV/法线/索引数据。

结构化验收：`Saved/CinematicGeometry/sections-import.json`。每个资产的 `material_paths` 都位于原 `/Game/ThreeOriginal/.../Materials`，且 staging 目录已删除。

## 4. 运行时替换

文件：`Source/AshenWatch/Private/AshThreeSceneMaterials.cpp`

执行顺序：

1. 保持原逻辑先完成 33 槽替换，因此既有 `replaced 33 on 7 component(s); missing=0` 不变。
2. 对 4 个 source mesh 创建渲染子组件：
   - opaque renderer：Nanite 子网格；
   - non-opaque renderer：普通子网格；
   - floors 没有 non-opaque renderer。
3. 子组件材质逐槽从“已解析后的 source component”复制，因此映射槽拿到 Scene MI，未映射槽保留原 MI。
4. 只有两个变体和所有材质槽都解析成功，才：
   - 新建渲染子组件的 collision = `NoCollision`；
   - 将 source component 的渲染可见性关闭、CastShadow/CastHiddenShadow 关闭；
   - **source component 本身继续保留，碰撞、导航、actor 关系不变**。
5. 任一变体缺失或材质槽无法完整解析时，不隐藏 source component，完整回退原网格。
6. 仅对地图名包含 `ThreePlayable` 的世界执行；不保存地图，不影响 `ThreeOriginal`/`Blockout`。

本轮日志：

```text
AshThreeSceneMaterials: evaluated 33 mapped slot(s), replaced 33 on 7 component(s); missing=0.
AshThreeSceneMaterials: section split 4 source component(s) into 4 opaque Nanite + 3 nonopaque renderer(s); collision components retained.
```

## 5. 当前 VSM 结果与未完成部分

30 秒 Metal `-game` 冒烟日志：`Saved/CinematicGeometry/vsm-after-sections-20261126.log`。

section 替换确实生效；但同一日志仍有 1 次：

```text
LogRenderer: Warning: [VSM] Non-Nanite Marking Job Queue overflow.
```

因此当前结论是：

- 近景 4 个城市巨网格 + furniture 的 opaque 部分已经不再按整网格非 Nanite 覆盖阴影；
- 队列警告仍未在整张 ThreePlayable 上消除，不能把它记成“全局已修复”；
- 剩余高概率来源是 43 个远景 scenery 组件（最大 bounds 约 218 m，当前全部非 Nanite），以及仍保留的非 Nanite `well`、8 个 Masked scatter、props/doors；
- 后续不要用屏蔽警告、整体关阴影或降低分辨率冒充修复。

下一步应只做有证据的增量：优先审计远景 `SM_Land_*`、`SM_Stone`、`SM_Apertures`、`SM_Roof` 的 Nanite/材质 alpha 可行性，并继续隔离 `well` 的所有权。远景覆盖与材质替换在 `AshDistantSceneryOverlay.cpp`，不在本轮授权写入范围。

## 6. 重建命令

生成派生 GLB（离线）：

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
python3 Tools/cinematic_geometry/split_three_sections.py
```

导入、绑定原 MI、设置 Nanite 并验收（会启动 UE commandlet，需在统一引擎主线程窗口执行）：

```sh
/Users/Shared/Epic\ Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd \
  AshenWatch.uproject -run=pythonscript \
  -script="$PWD/Tools/cinematic_geometry/build_three_playable_sections.py" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding -NoAssetRegistryCacheWrite \
  -abslog=/tmp/aw-three-sections-import.log
```

当前工作树若仍被其他代理的既有 `-Werror` 警告阻断，Editor 构建可用以下临时命令行参数；这不属于修复内容，也不改变源码：

```sh
/Users/Shared/Epic\ Games/UE_5.8/Engine/Build/BatchFiles/Mac/Build.sh \
  AshenWatchEditor Mac Development \
  -Project=/Users/han/Projects/Software/JavaScript/ashen-watch-ue/AshenWatch.uproject \
  -WaitMutex -NoHotReloadFromIDE -NoUBA \
  '-CompilerArguments=-Wno-error=unreachable-code-loop-increment'
```

## 7. 验收清单

- [x] 源 GLB 按 primitive alphaMode 拆分，不改 accessor 数据。
- [x] opaque 4 个资产 Nanite；non-opaque 3 个资产保持普通。
- [x] Nanite keep/fallback 均 100%，`StaticMeshEditorSubsystem` Apply 后验证三角数。
- [x] 7 个资产全部槽绑定原 ThreeOriginal MIs。
- [x] staging 材质/贴图已删除，不进入 cook。
- [x] 33 槽运行时替换日志保持 `33 on 7 component(s); missing=0`。
- [x] source component 保留碰撞；新 renderer 禁止 collision/navigation/overlap。
- [x] 未改写地图、ThreeOriginal 或 well 引用。
- [ ] 整张 ThreePlayable 的 VSM 警告归零（本轮冒烟仍 1 次，交由统一实测继续定位远景）。
