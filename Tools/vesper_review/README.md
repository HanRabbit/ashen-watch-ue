# 烛夜：灰影手势与夜景验收

- `bind_fingers.py`（在 `Tools/two_shades` 下）读取 Web 版原 Tripo FBX。以真实指缝和皮肤厚度放置两手共 20 个指节，沿原平面加密手部三角面，不重绘 UV。仅灰影校正肘/腕枢轴及皮肤权重，黑影继续使用原 41 骨资源。`import_fingers.py` 用 UE 自带 Interchange 将无动作的变体单独导入，游戏继续绑定原纹理的 `M_TripoSuspension`。
- `review.sh` 需要签名包内启动器、尚不存在的绝对输出目录、取景模式。`hands` 是真实游戏材质和后处理下的固定步长专场，不是 AI 自发战斗；`live` 从隔离的黄昏存档自然进夜、让真实 AI 起手，用实际右键输入打断。
- `day` 从新档按固定路径取景（教程白昼）。`night` 不强制改相位，先从同一门房黄昏存档等完整黄昏，然后拍庭院、住宅、教堂、烛台。不会修改玩家的存档。视角移动后持续复制游戏镜头的测光值。所有截图为原始游戏输出；镜头切换时有固定预热时间。用旧包做基线时调用 `Tools/cinematic_review/run_route.sh`，提供相同的相机 CSV 和临时存档，但不要求旧包出新版手骨诊断。
- 导出：`uv run --with pillow python Tools/vesper_review/report.py $ABS_RUNS $ABS_OUTPUT $ABS_AUTOMATION_INDEX`；从图像测出的值是显示编码亮度，不是场景 lux。脚本检查新旧机位与渲染设置、新版所处时段、实包身份、趾骨悬空、举灯反馈以及测试结果。
