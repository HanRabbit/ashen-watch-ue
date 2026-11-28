# 门房、唱经台与守夜人的提灯 · ThreePlayable / Mac Metal

**怎么验看**：从 Mac 正式归档的开发包新开局，看炉灶锅底与炉壁；到教堂唱经台看石缝与三支蜡烛。黄昏在门房外按 F 点灯，按住右键举灯，观察灯芯、照亮的披肩与帽口。并排图左旧右新，没有二次调色或曝光匹配。

- [晨间壁炉与教堂（实包）](verification/textile-interiors/rooms.jpg) · [黄昏举灯（真实输入 PIE）与晨间后摆（实包）](verification/textile-interiors/cloth-and-lantern.jpg) · [机位、报告与取样](verification/textile-interiors/run.json)。
- **布面**：直接替换现有守夜人蒙皮槽的着色。扫描毛织小样提供纱线的方向、色差及粗糙度；独立 2K 裁片蒙版和 2K 锁边图将绒面、磨损、后摆补片与斜向针脚约束在原衣料上。靴、腰带和扣件不吃这层毛织响应。此轮的中尺度褶纹只改变光照。后续[真实表面起伏](SURFACE-DEPTH.md)为部分袍褶增加了实际顶点偏移，仍不改动作。
- **油灯**：手提灯与修好的壁灯都用有尺寸的光源及美术设计的 IES 灯罩曲线，上盖与底座方向的出光逐渐减弱；瞄准补光不再制造重复的镜面高光。曲线不接管游戏强度，F、举灯、燃油和火焰波动仍由原逻辑驱动。
- **炉灶**：冷灰、炭块和不规则裂隙共用原有炭床；熄火时裂隙不发光。换成由气流拉开、分叉的火舌和更小的火星，锅与炉膛不再架在一块橙色发光板上。
- **石材**：保留原扫描纹理，只在门房与教堂墙面的限定区域压低磨平石面的法线起伏和光泽，保留凹处的石缝。四处局部投射分别表现炉背积炱、烛烟与墙脚盐析。三支蜡烛合用沿烛排的有限尺寸光源；没有调全场曝光、加全局雾或替换出生地面。
- **验收**：同设置 17 个机位；最终实包另走过院子、开门进入教堂并截取 8 个视口。两次实包日志均未检出材质回退或 VSM 队列溢出。69 项无渲染自动化、另一次 Metal PIE 举灯 21 项检查通过。黄昏举灯时，在同一块披肩上取样（排除灯罩和灯芯），显示亮度的第 95 百分位约从 196 降至 167（8 位）；不是物理照度，也不是帧率评测。

## 复建与复拍

1. 用带 NumPy、Pillow、SciPy 的 Python 运行 `Tools/textile_finish/bake.py` 和 `Tools/interior_review/bake.py`。布纹源使用同级 Web 仓库已有的 Fabric030；文件哈希在 `SourceArt/characters/warden/textile/source.json`。
2. 编译 Editor 后，在 Unreal Python 中分别执行 `Tools/textile_finish/material.py`、`Tools/interior_review/materials.py`、`masonry.py`、`profile.py`（后两者同目录）；它们保存可烘焙的材质/灯罩，而不改地图。运行 `Tools/verify-playable-mac.sh package`。
3. 将 `ASH_VIEWS` 指向 `Tools/interior_review/views.csv`，以 `-AshReviewGallery` 运行 `Tools/cinematic_review/run_route.sh`；使用 `LANTERN_FRONT=1 Tools/lantern_review/run_baseline_mac.sh` 录制实际举灯。`Tools/interior_review/report.py` 读取含前后两份机位与正式测试日志的目录，核对包身份并生成此报告的图片和 JSON。
