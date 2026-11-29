# Ash Atmosphere

独立的大气/灯火/音频层。只新增 `Source/AshenWatch/{Public,Private}/AshAtmosphere*`、本目录和
`Content/ThreePlayable/Atmosphere/`；没有改 Pawn/Mode/Day/Build.cs，也没有主动运行 UBT 构建或保存地图。

## 已交付

- `AAshAtmosphereDirector`
  - 自动绑定地图已有的 `Three_Sun`、`Three_Atmosphere`、`Three_SkyLight`。
  - 找不到时用隐藏的运行时 fallback，不依赖改地图。
  - 从 `AAshPlayPawn::DayState()` 自动读取 Tutorial/Day/Dusk/Night/Dawn/Failed。
  - 天光 handoff：黄昏/晨曦在太阳和月亮之间先压暗、换方向、再升起，避免亮源穿天。
  - 高度雾密度/颜色按昼夜渐变，并做慢速双频“呼吸”和威胁增厚。
  - 星星穹顶/曝光/泛光/暗角/饱和度/对比度随 key 过渡。
  - 自动登记 `HeldLantern`、四个已知火盆/壁炉位置以及标签 `AshAtmosphere.Fire` 的点光，做动态火光。
- `UAshAtmosphereVfxComponent`
  - 交叉面片可见火舌，按炉火/壁灯/两处火盆真实位置和楼层显示。
  - 火星柱、烟囱烟柱、热食碗蒸汽。
  - 提灯核心光晕 + 外层宽晕；举灯时放大增强。
  - 举灯照到灰影/黑影或鬼处于 recoil/flee 时，出现冷白烟与冷色光晕；晨曦消散时出现灰烟。
  - 所有效果随状态淡入淡出；无活动时隐藏对应组件并跳过粒子更新/绘制提交。
- `UAshAtmosphereAudioComponent`
  - 7 条外部录音循环：院风、壁炉、教堂、地窖、远雷、呼吸和拖链。
  - 51 条录音单发，含石/木/泥的走、跑各 3 条独立步点，开关门和衣摆。
  - `bAudible=false` 时不进入 mixer；风链三段严格执行该门。
  - 3D 单发使用运行时球体衰减，2D 环境声按区域/夜晚/炉火/威胁混音。
- `UAshAtmosphereWorldSubsystem`
  - 仅在 `/Game/Maps/ThreePlayable`（含 PIE 前缀）运行时创建一次 director。
  - 不保存、不修改地图。
- 内容
  - `/Game/ThreePlayable/Atmosphere/Audio/` 58 个 SoundWave。
  - 4 张程序生成纹理：星空、火焰、烟、径向光晕。
  - 4 个材质：星穹 `M_AshAtmosphereStarDome`、火焰 `M_AshAtmosphereFlame`、烟 `M_AshAtmosphereSmoke`、光晕 `M_AshAtmosphereGlow`。
- 测试
  - `AshenWatch.Atmosphere.SkyEvaluationAndHandoff`
  - `AshenWatch.Atmosphere.DeterministicFireFlicker`
  - `AshenWatch.Atmosphere.WindChainAudioGateAndSite`
  - `AshenWatch.Atmosphere.PackageAssetsPresent`

## 集成接口

自动路径无需 Pawn 改动：运行时 subsystem 创建 director，director 自动绑定天光、火光、玩家位置和
`DayState()` 的 phase/clock/hearth。

完整工程已由 `AAshPlayPawn::PresentEvents()` 消费一次性音效，并在落脚时按木/石/泥分派脚步。以下是供其他 Pawn 复用的等效接线示例：

```cpp
#include "AshAtmosphereDirector.h"
#include "AshAtmosphereWorldSubsystem.h"

TArray<Ashen::FDayEvent> DayEvents;
Ashen::DrainDayEvents(Day, DayEvents);
if (AAshAtmosphereDirector* Atmo = UAshAtmosphereFunctionLibrary::GetAshAtmosphereDirector(this))
{
    for (const Ashen::FDayEvent& Event : DayEvents)
    {
        Atmo->PlayDayEvent(Event, Day, Walker);
    }
}

TArray<Ashen::FGhostEvent> GhostEvents;
Ashen::ConsumeGhostEvents(GhostWorld, GhostEvents);
for (const Ashen::FGhostEvent& Event : GhostEvents)
{
    if (Atmo) Atmo->PlayGhostEvent(Event);
}
```

注意：当前 `FDayEvent` 支持可选门扇定位 `DoorSource`。`PlayDayEvent()` 对风链
`wind-chain-rattle/gust/hook` 使用固定北拱声源并重算 16 m + LOS 可听性；门扇使用门框空间坐标；其他 day SFX 走 2D。
`FGhostEvent` 本身有坐标，所以直接做 3D 定位。这个差异是当前 C++ 接口的真实情况，不需要改 Day
也能工作。

手动覆盖：

```cpp
Atmo->SetManualPhase(EAshAtmospherePhase::Dusk, 45.0f);
Atmo->SetAudioContext(EAshAtmosphereZone::Courtyard, /*bHearthLit=*/true);
Atmo->SetDanger(/*Threat=*/0.8f, /*GreyNear=*/0.6f, /*WraithNear=*/0.2f);
Atmo->PlayWindChainCue(EAshWindChainCue::Gust, /*bAudible=*/true);
Atmo->RegisterFireLight(MyPointLight);

// VFX 默认自动读取 Pawn；需要手动驱动时：
Atmo->GetVfxComponent()->bAutoFollowAshPlayPawn = false;
Atmo->GetVfxComponent()->SetFireIntensities(1.0f, 0.0f, 0.8f, 0.0f);
Atmo->GetVfxComponent()->SetMealSteamVisible(true);
Atmo->GetVfxComponent()->SetLanternHaloState(true, LanternWorldLocation, true);
Atmo->GetVfxComponent()->SetGhostReaction(0, GhostChestWorldLocation, true, false, 0.8f);

// mud=true 使用新的湿泥脚步三变体。
Atmo->GetAudioComponent()->PlayFootstep(false, false, true);
```

风链声源 UE 坐标：`FAshAtmosphereDirector` 内部为 `(237, -2714, 145) cm`。音效 ID 固定为
`wind-chain-rattle`、`wind-chain-gust`、`wind-chain-hook`。

## 重新生成/导入（以下仅纹理与材质；音效见 `Tools/field_audio/README.md`）

```bash
python3 Tools/ash_atmosphere/generate_assets.py --out Tools/ash_atmosphere/generated
"$ENGINE/Engine/Binaries/Mac/UnrealEditor-Cmd" "$UE/AshenWatch.uproject" \
  -run=pythonscript -script="$UE/Tools/ash_atmosphere/import_atmosphere_assets.py" \
  -unattended -NullRHI -NoSourceControl
```

导入脚本只创建/保存 `/Game/ThreePlayable/Atmosphere/*`，不加载或保存任何地图。最初迁移时主工程
`AshenWatch` editor dylib 暂缺，因此使用 `/tmp` 的无模块临时 UE 工程完成同一路径导入，再只拷贝
新增的 Atmosphere 资产回工作区。资源已通过 commandlet 回读验证：6 条循环均为 looping、42 个音频、
4 张纹理和 4 个材质均可加载；VFX 材质均为 Unlit，星穹/光晕为 Additive，火焰/烟为 Translucent。
三个 VFX 材质均打开 `Used with Instanced Static Meshes`，并在导入后读回确认：
`M_AshAtmosphereFlame`、`M_AshAtmosphereSmoke`、`M_AshAtmosphereGlow` 的该标志均为 true。
另用新的 commandlet 进程做了持久化读回，临时工程与工作区三个材质文件的 SHA-256 完全一致。

本轮没有主动运行 UBT 构建。`build8` 的 UE Editor 构建已成功；在最后的火光/光晕参数调整后，
`AshAtmosphereVfxComponent.cpp`、其余 4 个 atmo cpp 和 atmo 测试又使用各自 UBT `.rsp` 的
sanitized 版本执行了 `clang++ -fsyntax-only`，退出码均为 0。

## 约束与注意

- 音效全部剪自外部实地录音或真人拟音；运行时不联网。
- CDO 使用硬 `FObjectFinder` 引用音频和全部 Atmosphere 材质，打包会发现依赖。
- Director 自动生成属于运行时行为，不是 `.umap` 修改。
- `FireFlickerStrength=0` 只保留稳定的基础火光；默认值为 1。
- 若现有关卡后续改成多套 DirectionalLight/SkyAtmosphere，请关闭 `bAutoBindScene` 并显式设置绑定。
