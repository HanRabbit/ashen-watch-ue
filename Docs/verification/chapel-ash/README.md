# 悬尘、灰影与教堂入口 | ThreePlayable · Mac Metal

本页保留上一版 QuietAsh 的实包数据。本轮的悬尘架构与测试见[后续实包复核](../ash-motion-finish/README.md)。

本次只换环境悬尘和灰影的表现，修入口模型的接触。没有重新调曝光、提高天空光、移动角色脚底或改变碰撞逻辑。

- **门房、教堂、庭院**：三个固定的软边密度场，叠加在已有的局部窗光散射上。材质无自发光、无颗粒纹理，不向摄像机提交飘灰面片。房内用慢变的密度层次表现悬尘，不给每粒灰自己的轮廓。关闭额外悬尘不会关掉高度雾和窗光。
- **灰影**：仍用 Tripo GreyHands。石墨灰袍保留原始褶皱的明暗分布、法线与悬浮下摆。两个小雾体分别跟随胸腹和略微滞后的袍摆；位移跳变时重新定位。只有技能动作留下较细的手腕痕迹，安静时没有围身的亮点。黑影的材质和橙红技能未改。
- **入口**：延伸平台底面入土（+15 → −6 cm），不动 45 cm 踏面；四根细柱与石座的 5 mm 缝改为 1 mm 搭接。四条祈祷布带分别按石拱实面贴合顶边，保留下端垂摆；门底的正常间隙与已落地的烛架保持原状。详见 `contact-measures.json`。

## 复核方法

1. `Tools/chapel_ash/seat_portal.py` 从源 glTF 独立重算目标坐标。`UnrealEditor-Cmd AshenWatch.uproject -run=AshSeatChapel -Apply` 只更新两个正在使用的 Nanite 渲染网格；不加 `-Apply` 为只读复核。两份网格的拓扑、顶点数、材质槽数不变，旧 UV 和各层 LOD 构建设置不重置。
2. `Tools/chapel_ash/build_dust.py`、`Tools/two_shades/import_grey_finish.py` 为 UE Python 材质生成脚本。`Tools/verify-playable-mac.sh build|test|package` 编译、测试、打包。运行时须看到 `ASH_SUSPENDED_DUST static_media=3 flake_quads=0`、`ASH_GREY_DUST media=2 ambient_cards=0`、`ASH_GREY_CLOTH M_TripoGreyGraphite`。
3. `Tools/chapel_ash/review.sh ABS_LAUNCHER ABS_OUT` 串行启动独立的临时存档。实际游戏视口 1280×720；光雾 A/B 用电影档、100% 屏幕比例，同一个中午、视角和存档；只调整 `ash.AshFall.Scale`，不锁定或人为改动眼适应。灰影对比使用同一个固定步长回放第 25 帧。图像只裁切/缩放，没有为前后对比单独调色。
4. `contact_sheet.py` 生成 `suspended-air.jpg`、`chapel-light.jpg`、`grey.jpg`、`contact.jpg` 和 `screens.json`。屏幕亮度为 8-bit 显示值，不是物理光照测量。`cook.json` 记录实际归档的 SHA-256；不把安装包和整段 PNG 序列提交到仓库。

## 最终结果（2026-11-29）

- Editor 与 Mac Development 构建、Cook、签名校验通过；83/83 项自动化测试成功。其中一项通过时记录了网络探测超时警告，没有失败。
- 六次实包回放来自同一份归档：悬尘开/关各 6 个机位、入口 5 个机位、双鬼姿态、夜间 AI 实际蓄力与提灯击退、步行开门穿过门槛。两次光雾对比和步行路线均未报告 VSM 队列溢出或材质回退。未据此宣称 GPU 性能提升。
- 灰袍背光固定区域的平均显示值：旧版 43.9，第一轮 13.9（过暗），最终 **20.2**；没有改全场曝光。灰影脚尖最低离地 **41.35 cm**，与旧回放相同。
- 入口实际修改的是 4 + 52 组位置（包括 UV 接缝处的重合顶点，共 12 + 208 个网格顶点）；新进程回读待移动数均为 0。
- 回放及归档校验见 `checks.json`。材质以实包挂载标记和实际 Metal 视口交叉核对，不仅凭编辑器预览。

![教堂西窗实机](chapel-light.jpg)

[同包悬尘开关](suspended-air.jpg) · [灰影固定姿态](grey.jpg) · [入口接触前后](contact.jpg)
