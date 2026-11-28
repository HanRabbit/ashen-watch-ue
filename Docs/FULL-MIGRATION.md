# 灰烬守夜 · UE5 原生迁移

> 后续画面与动作验收：[本轮实拍、走跑对照和更新的 Mac 包](/Users/han/Projects/Software/JavaScript/ashen-watch-ue/Docs/PRESENTATION-REVIEW.md)。以下 58 项等数字是前一轮记录。

**游玩入口：`/Game/Maps/ThreePlayable`**。编辑器打开这个关卡后 Play；macOS 独立包请运行 `Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command`（与 `AshenWatch.app` 放在一起）。工程默认仍为 `Blockout`，`ThreeOriginal` 保留作对照。游戏不依赖浏览器、Vite 或联网。旧的[日间检查点](DAY-CHECKPOINT.md)仅供查历史，不是本版范围。

## 从标题到晨钟

- 新游戏先校准亮度，然后在门房拿提灯、读任务板，开门进入庭院。白天收集木、铁、油与热食；可修门闩、栅门和壁灯，为壁炉和火盆备燃料。查看任务、暂停或打开修复页不会消耗游戏时间。
- 睡在门房床铺或等待时钟到达黄昏，会在**黄昏第零秒**保存。黄昏可在壁炉等待入夜。夜里去礼拜堂开匣取钟舌，在天亮前返回，黎明安装钟舌、敲钟结算。双鬼有独立导航、视线、听觉、避灯与攻击状态；在安全壁炉旁等候、受寒、受伤、燃料耗尽与失败重试均由模拟驱动。
- 北拱风链按本局种子运行；白天听兆、挂钩和拉链、夜里有无碰响、吸引或跳过干扰、结算见闻不是固定演出。余火、举灯、木/石/泥脚步、门叶/门闩/祭台匣与晨钟也使用运行态，而非静态替代图。
- WASD 移动，Shift 冲刺，鼠标转向，E 交互/确认，Q 取消修复，F 开关灯，右键按住举灯，H 热食，Tab 任务，P/Esc 暂停。纯鼠标模式：左键前进，右键短按交互、长按举灯，中键工具栏，滚轮切换冲刺。设置含九个可改键位、音量、灵敏度、亮度与三档画质。
- 存档兼容 Web 的 v3 黄昏 JSON 和 v2 旧档；不会直接读取浏览器 localStorage。默认保存在 UE `Saved/SaveGames/AshenWatch/` 下，`checkpoint.json` 与 `preferences.ini` 分离。可用 `-AshProfile=/绝对路径` 指定独立存档目录；测试使用全新的目录，不碰个人存档。

## 资源与来源

| 部分 | UE 中的实现与来源 |
|---|---|
| 建筑、地面、静物、远景 | 沿用已核验的三层场地、2,139 份庭院散布、3,200 株林木和山谷/远堡；参见[静态导入记录](THREE-ORIGINAL.md)。 |
| 可动物件、庭院泥地 | 运行时门叶、门房与祭台五金、15 节风链；从当前 Web `isYardMud` 生成泥片和排水构件，左右脚落地时按同一足底坐标触发脚印与木/石/泥声。UE 的衰减脚印为附加效果，不改冻结场地碰撞。[泥地重建](../Tools/ASH-YARD-MIGRATION.md)。 |
| 人物与生物 | Hunter 原骨架、Idle/Walk/Jog/Sprint、默认双面深色兜帽与披风（非布料模拟），Reaper 灰影及四足布条幽影；提灯跟手、越肩镜头避障。原模型及可选 Tripo 资产的来源见[角色署名](../Tools/ue/character_CREDITS.md)。 |
| 天空、火光、音效 | 原昼夜色键驱动太阳/月光、星穹、雾、火焰、火星和光晕；42 个本地音频资源（含风链和环境声）。[音画资源与生成脚本](../Tools/ash_atmosphere/README.md)。 |
| 后处理 | 显示空间 LUT、分档 bloom、暗角、颗粒随时段切换，不叠第二次 tonemap；[与 Web 后期的对应关系及不同之处](../Tools/ash_film/README.md)。 |

基线为 Web `a7de377916c5c39f15acfefe524a07599197eacd`；风链、湿泥、脚步、指引和分档后期另参照本地工作树。原版无风链干扰的输入回放与本批新增风链事件分开测试，避免拿同一份 UE 输出充当预期值。

## 如何重验

```sh
Tools/verify-playable-mac.sh build        # Mac Development：Editor + Game
Tools/verify-playable-mac.sh test         # 全套 UE Automation，隔离存档，NullRHI
Tools/verify-playable-mac.sh gpu          # 独立 Metal 编辑器；真实控制器输入、截图、报告
Tools/verify-playable-mac.sh package      # 重新 cook/stage/archive（UE_ENGINE 可覆盖引擎路径）
Tools/verify-playable-mac.sh smoke        # 启动归档内游戏，独立 profile，20 秒退出
node Tools/sim/day-parity.mjs --source-root /tmp/aw-clean
Tools/sim/run-ghost-parity.sh
node Tools/sim/export-night-replay.mjs /tmp/aw-clean   # 从原 TS 重导 C++ 回放数据
```

`assemble` 只用于重新装配日间地图与门/道具，不需要在正常构建前调用。补充资产的导入入口分别为 `Tools/ue/import_characters.py`、`SourceArt/Tools/import_ash_mechanisms.sh`、`Tools/import-ash-yard-mac.sh`、`Tools/ash_atmosphere/` 和 `Tools/ash_film/`。辅助层在 `ThreePlayable` 运行时实例化，不需要重写两张旧地图。

## 实际画面

从 Metal PIE 游戏视口读回，不是导出器或静态相机预览：[标题](verification/full-run-title.jpg) · [亮度校准](verification/full-run-calibrate.jpg) · [门房出生点](verification/full-run-tutorial.jpg) · [穿过庭院门槛](verification/full-run-court.jpg) · [从黄昏档入夜，在壁炉前举灯](verification/full-run-night.jpg)。这组机位用于发现并修正中文 Canvas 字形缺失、猎人参考姿态被放大、披风单面回退、火焰贴图横向、提灯枢轴以及泥面/火光的 Metal 采样器不匹配。

## 验收边界

本次 UE Automation **58/58**；另开 Metal 编辑器的两条真实输入路线 **2/2**。Mac Development 游戏重新烘焙、归档后，以独立进程和独立 profile 载入 `ThreePlayable`，运行 20 秒正常退出。[结构化验收记录（测试名、包校验值及原始报告位置）](verification/full-run-verification.json)。

- 源码输入回放从教程到晨钟为 **31,298 个活动步**（1/60 秒）。终点模拟坐标 `(1.19959, 1.37661)`，位置误差小于 1 mm；生命 100、木 3、铁 4、提灯油 0，活动钟 521.633333 秒、夜钟 360.016667 秒。完整回放跑原生模拟；真实输入 PIE 另覆盖从标题到床铺写盘，以及从黄昏档继续、在壁炉入夜、暂停/恢复和举灯。没有把模拟通关说成人工玩通打包版。
- Web 端同一工作树 66 个测试文件、411 个用例通过。独立日间 TS/C++ 51 项观测、鬼怪导航比对通过。两张既有对照/默认地图未为本批重存。
- 没有声称两个渲染器逐像素一致。Web 定制 SSR、体积阴影、玻璃焦散等没有在 UE 逐着色器复刻；局部泥地是贴地薄层，不会造成新的真实沟槽。Windows 打包、全程手动试玩和硬件帧时间基准未验收。

运行日志仍报非 Nanite 网格的 VSM 阴影标记队列溢出；不要把本机可运行解读为目标帧率达标。音频验证包括 cue 资源注册与 CoreAudio 初始化，不是听感验收。
