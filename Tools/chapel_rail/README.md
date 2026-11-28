# 教堂中殿木背栏修复

**范围**：ThreePlayable 中殿中央过道两侧、每侧三张教堂长凳的雕花木背栏。不是远处的楼梯铁栏。只改 `SM_AW_Scene_Furniture_NonOpaque` 的六个木栏槽和对应的新材质实例；不改关卡、原始家具资产、书/布垫、不透明网格、门、相机、碰撞或渲染设置。

## 依据

- 已有实包连续帧 `Saved/StrideReview/package-film/walk-film/frames/00688.png`–`00700.png`：右侧近景木栏的扶手/端板有不连续的亮暗跳变。`walk-film/index.csv` 中对应路线为中殿主过道（例如 700 帧人物 `x=21.134, z=16.443 m`）。左右两排背栏中心分别在 UE `Y=-1450` 与 `-1900 cm`，每排 `X=2030/2210/2390 cm`。
- UE 导出的 `Saved/SurfaceOwnership/Furniture_NonOpaque.faces`（MD5 `00bd721a5929a98d1c8480fdf9d2080b`）把六组各 2480 个三角形对应到 `furniture_8/11/13/15/17/19`。相邻长凳间距 180 cm，木栏宽 195 cm，每个接缝重叠 15 cm。逐三角形投影验证：四个接缝各有 241 对面满足 `|dot(n1,n2)| > 0.99999`、离面最大距离 `<0.08 cm`、投影交叠 `>0.005 cm²`；其中包括完全共面的面。这个计数是三角形对数，不是唯一表面计数。
- 实际 UE 材质为 `BLEND_Translucent`，对应 `SourceArt/three/furniture.glb` 的 `BLEND`；六槽的 BaseColor 源图内容相同。Alpha 值为 0 的像素约 32.4%，为 255 的约 53.4%；它带的是雕花的镂空轮廓，并不需要整片木面走透明合成。

## 修复及验证

木栏仅沿 X 以原中心从 195 cm 压至 178 cm，四处接缝净距均为 2 cm；原槽顺序、拓扑、UV 和 Y/Z 不变。六个局部材质实例改为双面 `Masked`、阈值 0.5；保留所有原纹理与材质参数。非木栏三个槽的绑定和三角形坐标未变。材质保存在现有 `ThreePlayable/NaniteBindings` 对应路径下，沿用 `AshThreeSceneMaterials.cpp` 已有的 canonical package 映射，不需要新增运行时调用或修改配置。

从项目根目录运行以下命令，只读验证原版或已修复资产。若确需在原版资产上重做，在命令前加 `ASH_CHAPEL_RAIL_APPLY=1`；脚本只接受已知源指纹或已验证的修复指纹。重新生成整个 Furniture alpha-section 可能覆盖修复，届时应重新执行本工具。

```sh
ENGINE="${UE_ENGINE:-/Users/Shared/Epic Games/UE_5.8/Engine}"
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$PWD/AshenWatch.uproject" \
  -run=pythonscript "-script=$PWD/Tools/chapel_rail/repair.py" \
  -unattended -NullRHI -NoSound -NoSourceControl -NoLiveCoding -NoAssetRegistryCacheWrite
```

`ASH_CHAPEL_RAIL_VERIFIED` 表示从盘上重读后确认了 15,603 个三角形、六个 Masked 材质及原参数、四处 2 cm 净距、完整 MeshDescription 位置指纹和原 UV 指纹。未做修复后渲染，运动观感交给共用实包路线复测：重点对照原 688–700 帧附近的右排背栏，同时扫过左排，检查端板及扶手亮暗是否稳定、雕花孔洞是否仍保留。
