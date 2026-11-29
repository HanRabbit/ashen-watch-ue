# 氛围、光影与沉浸感大修（Look Layer）

目标：原工程的画面问题不在“缺资产”，而在**光比太平**。天光（填充）和太阳（主光）
几乎一样强，石墙在所有方向都是同一层灰；空气是均匀的雾，没有方向；夜里所有表面
一起沉进黑色。这一轮不改地图、不改玩法；新增的东西都叠在一个独立的 **look layer**
上，只在镜头细节档位（`AAshCinematicLightingRig` ≥ Medium，即 pawn Quality High/Cinematic）
生效。Low 档保持原样，原有 sky key 字段和测试固定的数值一个都没动。

## 1. 光比：主光压过填充光

`FAshAtmosphereSkyKey` 新增 `Look` 分类（`AshAtmosphereTypes.h`）：

| 字段 | 晨 | 午 | 暮 | 夜 | 作用 |
|---|---:|---:|---:|---:|---|
| `KeyGain` | 3.3 | 2.8 | 2.4 | 3.6 | 太阳/月亮强度倍数（只放大，不缩小） |
| `FillGain` | 0.78 | 0.82 | 0.84 | 0.88 | 天光倍数（0.2–1） |
| `GroundMist` | .055 | .030 | .070 | .060 | 第二层贴地雾密度 |
| `MistHeightFalloff` | 1.5 | 1.9 | 1.4 | 1.3 | 贴地雾高度衰减 |
| `ShaftForward` | .62 | .45 | .70 | .55 | 体积雾前向散射相函数 g |
| `ShaftBloom` | .07 | .04 | .10 | .03 | 主光 light-shaft bloom |
| `AshFall` | .55 | .40 | .85 | 1.0 | 飘灰密度（Failed 结局 1.6） |
| `Damp` | 1.0 | .45 | .70 | .90 | 石面潮湿/积水（MPC） |

- 晨光受光面比 v0 亮约 1.7 EV，背光面只暗约 1/3 EV：形体靠受光面立起来，阴影里的
  砖缝仍可读。
- 主光放大后，体积散射强度**只吃掉约 1/3 的增益**
  （`VolumetricScattering * (1 + (KeyGain-1)*.32) / KeyGain`），否则西窗变成探照灯。
- 主光加接触阴影（`ContactShadowLength .06`），石块与地面、桶与墙的接缝不再漂浮；
  有 `ShaftBloom` 时开启 light shaft bloom，颜色跟随太阳。
- 夜里月亮 `KeyGain 3.6`，并把 Lens 档的夜间曝光补偿从 −1.84 EV 改为 −1.62 EV，夜间
  局部曝光阴影对比降到 0.80：夜色读作“月光”而不是“欠曝”。

`BlendSkyKeys` 对新字段做与原字段一致的插值（`KeyGain`/`ShaftBloom` 跟随天体交接的 `KeyT`）。

## 2. 空气：贴地雾 + 方向性散射

`AAshAtmosphereDirector::UpdateFog`：

- 使用 `ExponentialHeightFog` 的 `SecondFogData` 做一层陡峭贴地雾（高度偏移 −40 cm），
  与原有的呼吸节律、威胁加浓同步。Low 档第二层密度为 0。
- 体积雾相函数改为 `ShaftForward`，空气朝主光方向发亮（晨窗光柱、夜里的月晕），而不是
  各向同性地把画面抬灰。
- 体积雾反照率随夜色从中性灰过渡到偏冷蓝。

## 3. 悬尘：让入射光显形，不画独立灰片

门房窗、敞开的门洞、教堂西高窗和回廊复用原有的局部体积。入射光沿窗内的浓淡变化形成光束，门洞的空气随门叶开启。`ash.AshFall.Scale 0` 可关闭额外悬尘，保留普通高度雾和窗光。Mac 电影档按视口面积调整体积网格。原生 720p 使用 10 px，1080p 使用 15 px，均为 96 层和两次历史缺失采样。

灰影的胸腹和袍摆由一个体积的两层密度表示。袍摆的雾随身体移动稍微滞后，传送时重置。`ash.GreyDust.Scale 0` 可关闭伴身浮灰。技能轨迹另按每只鬼的主攻手腕采样。

## 4. 潮湿石面：`MPC_AW_Weather.Damp`

`Tools/overhaul/build_damp_surfaces.py` 把 `Tools/overhaul/damp_mask.hlsl`（自定义节点
`AW_DampMask`）接进 `M_AW_SceneSurface_AO / _NoAO / M_AW_ChapelThreshold_AO`：

- 朝上的面按 `Damp` 变暗（最多 −36%）、粗糙度降一半；低洼处由世界空间噪声生成积水
  （粗糙度 0.05，法线拉平），所以清晨的鹅卵石之间有反光的水洼。
- 地下室、门楼、中殿用干燥盒排除。
- director 每帧把 `CurrentSky.Damp` 写入 MPC（变化 > .002 才写）。Low 档为 0。

## 5. 镜头

`UpdatePostProcess` 的 Lens 段：

- 边缘轻微色散（`SceneFringeIntensity .32`，从画面 58% 半径开始），TSR 后锐化 `.42`。
- 分离调色：阴影去饱和偏冷 `(.86,.88,.94)`，高光白天偏暖、夜里偏冷。

## 6. 生命体征进入画面（`AAshPlayPawn`）

`CalcCamera` 里对 Quality>0、非菜单、非标题场景叠加：

- **寒冷**（`Day.Cold / HearthColdThreshold` 的 0.55–1 段）：去饱和、偏蓝、暗角收紧。
- **被幽灵击中**（`HurtFlash`）：瞬间偏红、色散 +2.4、运动模糊 +.45，然后 1/6 秒级退去。
- **虚弱**（Health 55→15）：画面变窄（暗角 +.55）、去饱和。

只改该视图的后处理；不改曝光，不影响玩法与模拟。

## 7. 验证

- `Tools/overhaul_review/run_game.sh OUT {morning|midday|dusk|night}`：编辑器 `-game`
  快速 look-dev 回路（约 40 s/次），与打包画面一致；`views.csv` 是 9 个固定机位。
- `Tools/overhaul_review/capture.sh LAUNCHER OUT {morning|midday|night}`：打包 Metal 画廊，
  随后 `check_package.py` 检查材质回退 / VSM 溢出。
- `Tools/overhaul_review/sheet.py OUT.jpg DIR...`：对比图。
- `Tools/verify-playable-mac.sh test`：82/82 通过。

### 上一版基线亮度（打包 Metal、Cinematic、1280×720；灰度均值 / 近黑像素占比）

| 机位 | 原·晨 | 新·晨 | 原·夜 | 新·夜 |
|---|---:|---:|---:|---:|
| court | 75.8 / .07 | 83.8 / .04 | 14.7 / .61 | 19.8 / .33 |
| well | 48.3 / .14 | 51.8 / .12 | 10.2 / .80 | 13.2 / .68 |
| chapel | 30.9 / .33 | 32.9 / .35 | 9.0 / .83 | 13.7 / .70 |
| nave | 20.4 / .62 | 26.6 / .56 | 7.5 / .94 | 8.7 / .90 |
| bench | 23.9 / .25 | 19.6 / .37 | 5.3 / .99 | 7.4 / .96 |
| west-window | 50.7 / .37 | 79.6 / .13 | 20.1 / .66 | 23.1 / .64 |
| keep | 96.6 / .00 | 96.4 / .01 | 21.2 / .19 | 23.9 / .07 |
| ridge-walk | 95.7 / .06 | 95.5 / .05 | 22.8 / .19 | 27.6 / .09 |

晨间受光面更亮，阴影有了方向；夜间近黑像素大幅减少（court .61 → .33），但仍然是夜。
bench 晨间稍暗是有意的：它在投影里。三次打包画廊都通过了 `check_package.py`
（`vsm_queue_warnings 0`，无材质回退），日志有 `ASH_ASH_FALL mounted=1 flakes=4000` 和
`ASH_DAMP_WEATHER bound=1`。

对比图：[晨](verification/atmosphere-overhaul/morning.jpg) ·
[夜](verification/atmosphere-overhaul/night.jpg) ·
[午（仅新）](verification/atmosphere-overhaul/midday.jpg)

以上为历史画廊，不能用于推算当前体积雾 GPU 帧耗时。本轮的实包画面与帧时间见[悬尘、门面与双鬼复核](verification/ash-motion-finish/README.md)。

## 8. 资产与工具

- 新：`Content/ThreePlayable/Atmosphere/MPC_AW_Weather.uasset`
- 灰影伴身悬尘使用 `Content/ThreePlayable/Atmosphere/Materials/M_AW_SuspendedDust.uasset`
  （`Tools/chapel_ash/build_dust.py` + `suspended_dust.hlsl`，可重复运行）
- 改：三张场景表面材质加入 `AW_DampMask`（`Tools/overhaul/build_damp_surfaces.py`，
  重复运行只刷新 HLSL）

```
UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript -script=Tools/chapel_ash/build_dust.py -unattended -NullRHI
UnrealEditor-Cmd AshenWatch.uproject -run=pythonscript -script=Tools/overhaul/build_damp_surfaces.py -unattended -NullRHI
```
