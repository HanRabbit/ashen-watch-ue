# 守夜钟与门洞 · Mac 实机复核

- `comparison.jpg`：同机位同帧，左旧右新。依次为门房钟、北垛哨铃、门房木门、教堂门内侧。`bells-and-gate.jpg` 是前三组，`chapel-exterior.jpg` 另给出教堂外侧。图来自 ThreePlayable 游戏视口；没有重新调曝光或对比度。
- `fit.json`：关门时活动件外包范围离墙体两面的余量，单位厘米。台阶铁栅只做厚度核查；没有移动它。`swing.txt`：三个活动门扇合计 955 个开合角度，基于源三角形而非截图估算；另查全开后中央 70 cm 可通行。
- `verification.json`：UE 包回读、自动化、第二守控制器回放。实机先取名册、再去北垛收两次回灯、最后回门房敲钟。两种钟的幅度取自各自实际组件，并非动画参数表。
- 复现命令见 [制作和复查](../../../Tools/watch_fittings/README.md)。本次验证是 Mac Development，不是 Windows 打包验收。
