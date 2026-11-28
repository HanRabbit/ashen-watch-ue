# 教堂门前石板（局部材质）

`Saved/PortalReview/gallery-after/chapel-steps.png` 的同机位实包近景显示：白缝跟随旧扫描的图案，阶鼻也出现沿垂面拉长的纹路。上一版只整饰粗糙度和法线，不能改正底色扫描或投影。这一版没有更改光源、几何、相机或其他表面。

- `src/render/floors.ts:addChapelApproach` 的三道踏步与平台分别每 **1.40 m / 2.00 m** 重复一次；`materialVariants.ts` 中两者本来就用 `stone_pavers`。项目已有正版 Web `T_stone_pavers_diff/arm/nor`，不重导、不改贴图；出包时由母材质硬引用。底色/法线源文件 SHA-256 与 Web 原文件一致；ARM 的 R=AO、G=粗糙度。
- 踏步 `Floor00_Rubble`、平台 `Floor07_RubbleAlt` 沿用现有门口世界遮罩。顶面沿坡向 +X 排列；立面横向沿阶宽，V 沿高度向下。阶鼻按未扰动的几何法线平滑过渡，不把顶面 UV 顺着墙拖下去。颜色、AO、粗糙度、法线使用同一套 UV、分轴权重和 mip 梯度；法线按各投影轴转回世界，再变换进原材质切线空间。保留 Web 的两组去饱和、色调与法线强度作为基准，不复刻 Web 的湿润/POM。
- 三平面采样前用同一世界遮罩和 `RepeatCm` 做 `[branch]` 提前退出。域外直接输出旧材质；门内 `Floor06_InteriorStone` 持续使用上版整饰（`RepeatCm=0`），不会采样这套扫描。Nanite 用解析世界梯度，普通栅格化在分支前取导数，分支内显式 `SampleGrad`；引擎强制 mip 的路径用它自己的 LOD 规则。

## 无窗口生成 / 重跑

在 UE 项目根目录运行；只生成或更新 `M_AW_ChapelThreshold_AO`、踏步和平台实例。门内实例原绑定和旧效果不变。脚本检查三个实例的原参数，并验证 Nanite 用途与扫描设置。

```sh
ENGINE="/Users/Shared/Epic Games/UE_5.8/Engine"
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$PWD/AshenWatch.uproject" \
  -run=pythonscript -script="$PWD/Tools/threshold_finish/apply_chapel_floor.py" \
  -NullRHI -unattended -nosplash -nosound -stdout
```

画面复核使用同机位 `chapel-steps.png`，分别看踏面砖缝、阶鼻、垂直立面和两侧遮罩过渡。NullRHI 保存/重载不代替真机画面验收。
