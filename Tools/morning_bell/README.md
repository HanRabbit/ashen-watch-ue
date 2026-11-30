# 院外晨钟（独立演员）

> 本文记录第一版门房晨钟的制作。当前游戏已替换钟壳、支座、侧杠和拉绳，北垛另设小哨铃；现用资产和复测方法见 [守夜钟与门洞](../watch_fittings/README.md)。

适用于 ThreePlayable 的门房外晨钟；与北拱风链是不同装置。

## 已交付内容

- `AAshMorningBell`：单演员组合钟架、钟体、钟舌和拉绳。
- 钟体使用新的铸造轮廓、口沿、铸带和六枚低浮雕铸钉；钟舌独立摆动。
- 默认 `bSuppressLegacyActorsOnBeginPlay=true`，运行时把旧三段
  `AW_Prop_morningBell / AW_Prop_bellClapper / AW_Prop_bellMount`
  隐藏并禁用其碰撞。保留旧网格引用，不在世界退出时向渲染器重新注册组件。
- 公开 Blueprint 接口：
  - `RingBell(Strength)`：一次钟声摆动。
  - `RingBellSequence(3, 1.25, Strength)`：三次晨钟摆动。
  - `SetClapperInstalled(bool)`：钟舌安装/取下。
  - `NotifyMorningBellEvent(EventId)`：方便把现有 `bell` 事件转发进来。
  - `SuppressLegacyBellActors()` / `RestoreLegacyBellActors()`：替换对照。
-  authored hinge pivot：UE 世界坐标 `(136, -104, 300)` cm；演员旋转应为 `(0,0,0)`。
## 生成与导入（不打包）

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
Tools/morning_bell/build_morning_bell.sh
```

脚本只做：

1. Blender 生成 `Tools/morning_bell/generated/AshMorningBell.glb` 和 review 图。
2. Unreal Python 导入四个网格，创建五个材质。
3. 再跑一次只读验证。

如果只想重建源模型：

```sh
/Applications/Blender.app/Contents/MacOS/Blender \
  -b --python Tools/morning_bell/build_model.py
```

如果只想导入：

```sh
UE_CMD='/Users/Shared/Epic Games/UE_5.8/Engine/Binaries/Mac/UnrealEditor-Cmd'
"$UE_CMD" AshenWatch.uproject -run=pythonscript \
  -script=Tools/morning_bell/import_morning_bell.py \
  -unattended -NullRHI -NoSourceControl
```

强制重导入网格：

```sh
AW_MORNING_BELL_REIMPORT=1 ... import_morning_bell.py
```

## 游戏中的接线

`AAshPlayPawn::BeginPlay` 在 ThreePlayable 的原铰轴处生成一个 `AAshMorningBell`。**不要再往地图里放第二个演员。** `Present` 同步钟舌安装状态；`PresentEvents` 只在 `Sfx:bell` 时调用 `RingBell()`。第一声晨钟和第二守的放行钟都能触发，其他警报和北垛的 `ring` 不会误摇钟体。音频继续由现有实录音效播放。重开游戏时机构复位，静止时不 tick。

`verify_replacement.py` 只读检查编辑器地图的历史标签；`Tools/courtyard_touchup/review.sh` 检查实际运行中的替换演员、钟舌和敲钟后的往返摆幅。

## 资产与审查

- `/Game/ThreePlayable/MorningBell/StaticMeshes/SM_AshMorningBell_Frame`
- `/Game/ThreePlayable/MorningBell/StaticMeshes/SM_AshMorningBell_Bell`
- `/Game/ThreePlayable/MorningBell/StaticMeshes/SM_AshMorningBell_Clapper`
- `/Game/ThreePlayable/MorningBell/StaticMeshes/SM_AshMorningBell_Rope`
- `/Game/ThreePlayable/MorningBell/Materials/M_AshMorningBell_Bronze`
- `/Game/ThreePlayable/MorningBell/Materials/M_AshMorningBell_Inner`
- `/Game/ThreePlayable/MorningBell/Materials/M_AshMorningBell_Iron`
- `/Game/ThreePlayable/MorningBell/Materials/M_AshMorningBell_Timber`
- `/Game/ThreePlayable/MorningBell/Materials/M_AshMorningBell_Rope`

源模型与 manifest 在 `Tools/morning_bell/generated/`，审查渲染在
`Tools/morning_bell/review/`。网格为非 Nanite、无碰撞，运行时由组件驱动。

### Metal 材质

钟身使用自制线性腐蚀遮罩、局部高度与原生材质混合节点；内腔、铁件、木梁、麻绳分别使用自身的 PBR 输入。旧版 Custom HLSL 不参与着色。`repair_materials.py` 可重新生成材质连接；`verify_materials.py` 只读核对五个材质、四个网格与钟身氧化分布所用贴图。
