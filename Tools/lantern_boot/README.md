# 「正在点亮提灯」启动页

移植网页版的 `#boot`：冷石色底、琥珀色六角提灯线稿、中文衬线标题和细进度线。它只负责游戏首次启动，不覆盖普通交互、读档提示或暂停菜单。

`AshLanternBoot` 在 `PreLoadingScreen` 阶段注册 UE 的 `EngineLoadingScreen`。加载线程只读取实际完成的节点，不读取世界对象。百分比是四个启动阶段的进度，不是纹理字节占比：引擎就绪（25%）、开始打开 ThreePlayable（50%）、场景 Actor 初始化（75%）、可玩 HUD 首帧（100%）。准备好后同一张卡片在视口上做约 0.55 秒的淡出，不人为延长关卡加载，也不拦截鼠标或键盘。无渲染运行、命令行工具、编辑器 PIE，以及显式的 `-NoLoadingScreen` 不显示。

字体从仓库已授权的 Watch Register 保留首屏所需字形，因此不依赖操作系统安装中文字体。重建：在 `fontTools` 已安装的 Python 下执行 `python3 Tools/lantern_boot/subset_font.py`。字体目标在构建回执里显式加入 UFS；发行时随 `Content/ThirdPartyNotices/WatchRegister-OFL.txt` 一起分发。

## Mac 复测

先构建 `AshenWatchEditor Mac Development`。从工程根运行 `Tools/lantern_boot/verify_macos.sh`，核对加载页实际绘制、加载中文字体、标题首帧、淡出移除及跳过参数。可传入已打包的 `AshenWatch.app/Contents/MacOS/AshenWatch` 验证归档包。脚本用独立本地测试存档，日志位于 `Saved/LanternBoot/`。
