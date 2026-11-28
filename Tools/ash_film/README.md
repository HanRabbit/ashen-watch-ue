# Ash Film — 原版高优先级后期层

本目录只负责 `grade.ts`、`bloom.ts`、湿反射预算与 `shadowVolume.ts` 对应的**电影色彩/高光/画质元数据**。它不创建新的天气/灯光 director，也不修改 `AAshAtmosphereDirector`、关卡地图或其他 C++。

## 交付

- `UAshFilmComponent`
  - 可直接绑定 `UCameraComponent` 或专用 `UPostProcessComponent`。
  - 只读取 `AAshAtmosphereDirector::GetCurrentSkyKey()` / `GetActivePhase()`；不会调用 director 的写接口。
  - 只写入自身 LUT、薄膜颗粒、Bloom 阈值及（可选的）自有 Bloom/暗角/SSR 字段。
  - 所有写入字段先缓存；target 改变、禁用、EndPlay、PIE 结束时逐项恢复。未触碰字段不会被恢复逻辑覆盖。
  - 默认优先级 `150`，高于现有 director 的 unbound PP `100`；但只对自身设置过 `bOverride` 的字段生效。
  - 默认不接管 `BloomIntensity` / `VignetteIntensity`（现有 director 已使用同一源数值），仅修正 `BloomThreshold=1.10`，并新增源颗粒。
  - 为 LUT 把 director 的简化 `ColorSaturation/ColorContrast` 归一到 1；源 LUT 已包含完整饱和/对比/分离色调，避免二次调色。
- `AshFilmTypes`
  - 四套源 RIG：晨/昼/暮/夜。
  - 源 bloom/vignette/grain/sat/contrast/tintS/tintH 与高光 knee。
  - 三档画质的原始预算：SSR 44/24/12/6、8 m、0.08 m、半分辨率；GTAO 16/8 与 12/6；air-volume 32×半分辨率 / 18×三分之一分辨率；shadow 2048 VSM / 2048 PCF / 1024 PCF；Bloom 全分辨率 / 64% / 关闭；low 960×540 上限与 5 Hz 阴影预算。
- `/Game/ThreePlayable/Film/Textures/`
  - `T_AshFilmLUT_Morning/Day/Dusk/Night`：UE 5.8 内置 legacy LDR LUT 所需的 256×16（16³）atlas。布局固定为 `Y=G`、`X=B*16+R`；运行时 `PF_B8G8R8A8` 内存明确写为 B,G,R,A。
  - `T_AshFilmGrain`：源 `filmNoise` 公式生成的 256×256 颗粒纹理，UE tonemapper 会在采样时按平均能量归一化。
- `Tools/ash_film/generated`
  - `LUT32/`：保留源 `grade.ts` 的 32³ 采样，供审计/外部 DCC 使用。
  - `LUT16/`：导入 UE 的 16³ 采样。
  - `manifest.json`：源参数、质量预算、资产哈希、限制说明。

## 集成接口

自动路径（推荐）：把组件加到玩家 Pawn / CameraActor，保留默认值。组件会：

1. 自动找 owner 上的 `UCameraComponent`；
2. 自动找现有 `AAshAtmosphereDirector`；
3. 约 30 Hz 读取当前 sky key 并刷新自身 film 层；
4. 不改 director 的天空、曝光、雾、灯光或地图。

```cpp
#include "AshFilmComponent.h"

UAshFilmComponent* Film = NewObject<UAshFilmComponent>(Pawn, TEXT("AshFilm"));
Film->RegisterComponent();
Film->SetCameraTarget(Camera);              // 或 SetPostProcessTarget(DedicatedPP)
Film->SetQualityTier(EAshFilmQualityTier::Cinematic);
Film->RefreshOwnedSettings();
```

使用专用 PP（能显式控制 priority）：

```cpp
UPostProcessComponent* PP = NewObject<UPostProcessComponent>(Pawn);
PP->SetupAttachment(Pawn->GetRootComponent());
PP->bUnbound = true;
PP->RegisterComponent();
Film->SetPostProcessTarget(PP);
```

手动相位（不依赖 director；使用源时钟）：

```cpp
Film->SetFilmFrame(UAshFilmFunctionLibrary::MakeAshFilmFrameFromSkyKey(
    AshAtmosphere::EvaluateSky(EAshAtmospherePhase::Dusk, 45.0f), 0.022f));
// 或精确按源 rig 混合 grain：
Film->SetPhaseState(EAshAtmospherePhase::Dusk, 45.0f);
```

自定义 LUT：

```cpp
Film->SetLUTOverride(MyLUT);
Film->SetLUTOverride(nullptr); // 恢复运行时源 LUT
```

运行时 LUT 是 transient `UTexture2D`，按 `grade.ts fillLUT()` 原公式在显示空间生成，走 UE 单次 tonemap 后的内置 `ColorGradingLUT`，不会额外套 ACES 或自定义 tonemap。

手动 `Add` 后若不想让自动跟随覆盖手工相位，先把 `bAutoFollowAtmosphereDirector` 设为 `false`。

## 生成与导入

```bash
python3 Tools/ash_film/generate_assets.py
python3 Tools/ash_film/test_assets.py

# 独立 UE Python commandlet；不会加载/保存地图
"$ENGINE/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UE/AshenWatch.uproject" \
  -run=pythonscript -script="$UE/Tools/ash_film/import_assets.py" \
  -unattended -NullRHI -NoSourceControl -nosplash
```

如果主工程 editor dylib 尚未构建，可在一个无模块临时 `.uproject` 中执行同一 import 脚本，只把 `Content/ThreePlayable/Film/Textures/*` 拷贝回来。本次资产即用此方式导入并回读；**没有主动执行 UBT 编译或构建**。

导入脚本只创建/替换 `/Game/ThreePlayable/Film/Textures` 下的五张纹理，并校验：

- LUT：256×16、`ColorLookupTable`、`TC_Default`、NoMipmaps、sRGB off、Bilinear、Clamp、NeverStream。
- Grain：256×256、`Cinematic`、`TC_HDR`、NoMipmaps、sRGB off、Bilinear、Wrap。

## 真实边界

- **LUT 精度**：源是 32³。UE 5.8 内置 `ColorGradingLUT` 的 legacy LDR 采样是 16 切片，因此实际驱动 UE 的是同一公式的 16³ atlas；32³ 仅作为审计 LUT，不冒充 UE 运行格式。
- **Bloom**：Web 是 five-mip `UnrealBloomPass`（radius 0.30），还有暖色高光 mask（0.10..0.43）。UE stock bloom 没有等价的 radius/mask 字段。组件只应用源阈值 1.10，强度交给现有 director；不声称视觉 1:1。
- **Film grain**：相位强度是源数据；颗粒纹理来自源 hash，但 UE film grain 的时间序列/滤波与 Web 双帧插值不逐像素一致。并且 UE 在内置 ColorGradingLUT **之前**乘颗粒，源在 LUT **之后**加颗粒；本层只做受支持的近似。
- **Vignette**：现有 director 使用源强度，UE 的径向曲线与 Web 自定义 `smoothstep(0.34,0.88,distance)` 不完全一致，且同样发生在 LUT 前。默认不重复写暗角。
- **Wet reflections**：源是只针对水洼、半分辨率、44/24 步、wet mask 的自定义 SSR，不是 UE stock SSR。组件保留完整预算；`bApplyStockSsrApproximation` 默认关闭，打开也只是“stock SSR 近似”，不是原 pass。
- **Shadow volume**：源是自绘半分辨率/三分之一分辨率 ray-marched air pass，包含 chapel window transport、PCF/VSM moments、四邻域 gather。UE stock post process 没有对应字段；组件只记录 32/18 steps、2/3 divisor、VSM/PCF 等预算，不修改雾或灯光。
- **Low tier**：组件可在自己的 camera/dedicated PP 上压掉 director 的 Bloom/Vignette/Saturation/Contrast/Grain 后处理，但不改 sky、fog、exposure、volumetric fog、shadow map 或全局 CVar。若要求低档连光照采样预算也 1:1，需要未来单独实现 UE 渲染 pass。
- **Tonemap**：保留 UE 现有单次 tonemap；不启用 `ToneCurveAmount=0`、`BL_ReplacingTonemapper` 或自定义 ACES 输出。源 Three ACES 与 UE 当前 tonemapper 不是数值恒等。
