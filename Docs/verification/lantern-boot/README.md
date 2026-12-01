# 提灯启动页 · Mac 实机复核

`mac-loading.jpg` 来自 Mac Development 归档包正在加载 ThreePlayable 时的 75% 帧，裁掉了系统标题栏，无调色。工程模块在地图加载之前开始绘制，随包里的中文字体已正常载入；HUD 首帧将进度置为 100%，随后淡出并从视口移除。测试在独立存档目录运行。

复测入口：[Tools/lantern_boot](../../../Tools/lantern_boot/README.md)。
