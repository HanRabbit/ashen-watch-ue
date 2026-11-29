# UE 5.8 在 Apple Silicon 上做实时写实渲染：灰烬守夜取舍

2026-11-28 · 针对 `ThreePlayable`、M3 Max / Metal SM6。网络调研：一个 DeepSeek V4.1 Flash 子代理；工程侧另行核对了下列 Epic 页面（固定 5.8 版本）、本地 GPU 捕获与同机位截图。**这里不把发布说明、其他平台的帧率或实验性功能当作本工程已验证的能力。**

## 最值得先做什么

先拿教堂西窗验光：把窗洞、石框、透明玻璃和铅网分别看作光路中的不同物体。白天窗外亮、背光面暗是合理的；但如果镜头只剩烛火和一块地面，就不该用曝光或 AO 把整间屋子拉回来。先查**射线是否穿过真实窗洞**和**命中墙体后是否有可取样的反弹光照**。院落则适合检验离屏反射：镜头转开湿石所映的目标时，反射是否还在，比一张看上去更亮的截图更有说服力。

| 问题 | 一手资料支持什么 | 对本项目意味着什么（工程判断） |
|---|---|---|
| 全局光追在 Mac 上到底是哪一条路径？ | [1][2][3] 软件 Lumen 可使用距离场；硬件 Lumen 可以用三角形查询交点，再由 Surface Cache 查光照。Inline 与完整 RayGen/Hit Lighting 不是同一能力。Epic 的 macOS 表把硬件 Lumen 列为实验性。 | 本台机器报告 `supportsInline=1, supportsRaygen=0`。比较**软件 Lumen**与**Inline GI + 反射**，保留距离场回退。以 GPU 捕获出现探针和反射着色器为证，不以项目复选框或仅有加速结构构建为证。不要把路径追踪算为游戏实玩效果。 |
| 为什么教堂在切换后会黑？ | [2] Surface Cache 的 Cards 从不同方向采样表面；覆盖不足会丢失反弹光，反射可发黑。默认网格的采样预算有限，整个房间合为一个网格尤其难处理。 [5] 实时 Lumen 不是彩色玻璃透射阴影解算器。 | 用 Surface Cache 可视化查粉色缺口，用距离场和 Nanite fallback 视图查错误遮挡。拆墙段/地板/屋顶/窗扇，别拆成每块石头；必要时只增加关键网格的 Cards。可见彩玻、实体窗框和有方向的窗光分别处理；若投彩色纹样，应标作美术近似。 |
| AO 应做到什么程度？ | [2][4] GI 的空间采样与近接细节不是一回事；短程遮蔽可补探针分辨率难以保留的局部接触。 | 本项目实见 `ShortRangeAO_ScreenSpace_VisibilityBitmask`，电影档 3 个方向 × 4 步、全分辨率、bent normal。**这是屏幕空间 AO，不是 RTAO，也不是材质预烘 bent-normal 贴图。** 在柱脚、椅腿、叶缘看接触，横移看黑边和闪动。真正浮空先改模型落点。 |
| 提灯怎样柔和但不糊？ | [6] VSM 的 SMRT 沿阴影图采样来估计有限尺寸光源的半影，不要求 raygen。投影图重画和阴影采样是两类不同的成本。 | 灯壳遮挡、真实灯芯位置和半影范围分别查。固定光强、调到与灯具相称的光源半径；接触附近仍有轮廓，投到远墙才应变软。动灯如出现掉帧，先分清是 `Shadow Depths` 重画还是 `Shadow Projection` 采样，不给所有灯一律加射线。 |
| 怎样看见窗光，又不让房间像烟房？ | [7] 体积雾按视锥网格采样并使用时间历史；快动灯可能拖尾。局部灯雾影可独立开关，点/聚光灯的表面 Source Radius 不能直接推出体积阴影的软度。 | 别把增大全局雾密度当成丁达尔光束。明窗是稳定光源，窗口内的局部尘雾和实际遮挡决定光束；手提灯默认优先表面光影，单独测试其雾散射和转身拖尾。 |

## 工程观测，不是 Epic 的性能承诺

- 试验包的 GPU 捕获有 `LumenDirectLightingHardwareRayTracingCS`、`LumenScreenProbeGatherHardwareRayTracingIndirectArgsCS`、随后的 `HardwareRayTracingCS`、`ReflectionHardwareRayTracingCS` 及独立的短程 AO pass。证据来自 **1280×720、电影档、M3 Max**，没有外推到所有 Mac 或 Windows。
- 同机位晨光，中殿画面显示亮度中位数（8 位，**不是 lux**）从旧包的 **17** 降到直接开启全局光追的 **6**。给详细表面参与缓存并增大 Cards 预算后中位数仍是 **6**。这个消融结果不支持「单靠加卡片就能恢复室内」的解释。
- 将恢复的玻璃/铅网对从 inline 射线的封闭遮挡中排除（可见玻璃和 VSM 保留），并给西窗一项独立的、带阴影的白天漫射天光。55 cd 候选中位数 **31**；同包把西窗降为 **18 cd** 时为 **24**。这是玻璃处理与窗光的**组合**，不能把恢复都归因到其中一项。没有提高全场曝光。
- 正午图集有一次后台渲染图清理任务崩溃；调用栈本身不足以断言是 Lumen 的缺陷。没有据此宣布全天候稳定、没有把单帧显卡捕获当作路线性能。普通启动保留软件 GI + 局部投影；全局路径作为候选单独验收。

![固定镜头：原有光照、只开启全局光追、校正西窗后的试验](ue58-metal-nave.jpg)

## 建议的五组 A/B（不是已完成的测试清单）

所有组固定渲染分辨率、曝光、太阳时刻与镜头。预热后留同机位截图，另录不截屏的实走帧时间；分别记 GPU 中位数、P95。不要将重叠的异步 GPU pass 的毫秒数直接相加。[4]

| 优先级 | 一次只改什么 | 能否保留的判据 |
|---|---|---|
| 1 | 中殿：保持西窗 cd 不动，只替换窗洞硬件遮挡表示；另取一组同几何、只调西窗 cd。 | 看同一扇窗和背光墙，正午不泛白、清晨看得见栏杆、夜间不增亮；检验两项各自贡献。 |
| 2 | 门房→院落：距离场 GI/反射 vs Inline + Surface Cache；增加一次关闭屏幕追踪的诊断，两档都做。 | 同时比较门开合与离屏湿石反射。记录探针/反射 dispatch、加速结构更新和整帧 P95。有离屏收益且达到目标帧预算，才考虑推广默认。 |
| 3 | 柱脚与落叶：短程 AO 关/开，材质 AO 与实例位置不变。 | 地面接触更清楚但叶缘无黑晕；沿墙横移不闪。GPU 捕获定位实际 AO pass，不把浮空烘成黑影。 |
| 4 | 提灯：单灯、等光强，比较两种与灯身尺度相符的半径。 | 同墙距离拍静止、走路、转身；看灯条状伪影、远墙半影过渡、VSM 页重画与投影成本。 |
| 5 | 固定窗光与雾，单独切提灯的 `Cast Volumetric Shadow`。 | 逆光绕柱、有遮挡时可读，快速转身不拖尾；比较雾注入/积分及整帧 P95。收益太小就关闭手灯雾影，不牺牲窗束。 |

## 一手来源（全部为 UE 5.8 版本）

1. [Epic · macOS Development Requirements](https://dev.epicgames.com/documentation/en-us/unreal-engine/macos-development-requirements-for-unreal-engine?application_version=5.8) — 平台支持等级，不代表特定项目或设备帧时。
2. [Epic · Lumen Technical Details](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-technical-details-in-unreal-engine?application_version=5.8) — 屏幕/场景射线、距离场、Surface Cache、可视化及模块化资产限制。
3. [Epic · Ray Tracing Performance Guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/ray-tracing-performance-guide-in-unreal-engine?application_version=5.8) — Inline 与 Full 模式、加速结构成本。
4. [Epic · Lumen Performance Guide](https://dev.epicgames.com/documentation/en-us/unreal-engine/lumen-performance-guide-for-unreal-engine?application_version=5.8) — 探针、反射、质量分级及异步计算的性能归因。
5. [Epic · Using Colored Translucent Shadows](https://dev.epicgames.com/documentation/en-us/unreal-engine/using-colored-translucent-shadows-in-unreal-engine?application_version=5.8) — 彩色透射阴影的渲染器兼容范围。
6. [Epic · Virtual Shadow Maps](https://dev.epicgames.com/documentation/en-us/unreal-engine/virtual-shadow-maps-in-unreal-engine?application_version=5.8) — SMRT、半影、缓存与移动光源。
7. [Epic · Volumetric Fog](https://dev.epicgames.com/documentation/en-us/unreal-engine/volumetric-fog-in-unreal-engine?application_version=5.8) — 体积网格、局部灯雾影、时间重投影及限制。
