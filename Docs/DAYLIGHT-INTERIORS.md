# 白天室内：门房进光与教堂西高窗

改动针对 `ThreePlayable`。没有改 `.umap`、天空亮度、曝光补偿、泛光、主角、火炉或手持提灯。以下照片来自同一台 Mac 的打包游戏，不是编辑器预览或离线渲染。

## 光线从哪里来

- **门房遮光**：旧包中，关门时的门槛和房间中央也呈室外的灰白色。诊断时临时关闭天空光与漫反射间接光，灰白底光消失，窗格和炉火仍亮。交付版保留天空光和软件 Lumen：在门房墙体、地坪、两坡屋面和山墙内放置房间尺度的间接光遮挡体。它们不显示、不投直接阴影、无碰撞；没有拿一块完整挡板封住门窗。
- **明暗过渡**：庭院侧和背阴侧的两扇小窗各有与玻璃尺寸匹配的有阴影面光源，近处石墙和地面提供少量反射补光。门洞的入光跟随门扇**实际转动量**，不随交互按键突然开关。没有房间中央补灯。门房拱肩另有沿两块原始玻璃轮廓制作的 14 mm 石材背衬，不遮挡铅条或可见玻璃。
- **为何没有两道笔直的门房太阳光**：从窗洞内口、穿过静态导出三角形向太阳采样（忽略玻璃，保留石材和铅条）：晨间庭院侧 0/221 条穿出，正午的天光关键帧为 7/221；后窗在两者中均背阳。这个测试不是 GI 计算。小窗以漫射窗光为主，而不是人为添加两束阳光。
- **丁达尔散射**：用本地体积材质记录空气的散射和消光，不写自发光。小窗前只留很薄的浮尘，缓慢漂移的密度纹理固定在房间里，不跟屏幕走。教堂没有新增聚光灯，西高窗附近的空气由已有的太阳和遮挡照亮；横梁后仍有清楚的暗带。门关时门洞的体积不绘制，日光消退时所有日光体积退出。仅在白天且相机靠近门房或西高窗时，缩近体积雾的近裁距离；没有往整个庭院加雾。

## 验收

- [修改前后：门房、教堂地面与庭院](verification/daylight-interiors/daylight.jpg)
- [同一个新包：仅关闭 / 开启局部空气，光源、曝光相同](verification/daylight-interiors/scattering.jpg)
- [实包教堂高窗原帧](verification/daylight-interiors/chapel-window.png) · [门房原帧](verification/daylight-interiors/gatehouse.png)
- [测量与运行记录](verification/daylight-interiors/run.json) · [静态光路测量](verification/daylight-interiors/sun-audit.json)

取证设置：1280×720、固定机位和视角、100% 渲染比例、软件 Lumen、虚拟阴影贴图、体积雾。`compare.py` 读取原始 PNG，只缩放和并排、不重新曝光。区域值是截图的显示亮度码值（0–255），不是照度。`Ashen.Playable.RealInput` 通过真实输入检查：关门有窗光而无门洞光 → 推门后门洞光与散射开启 → 在床上休息到黄昏后二者熄灭。打包 smoke 使用独立存档，实际走入教堂。

## 复现

```sh
# 在 UE 项目根目录；OUT 指向一个新的绝对路径
A="$PWD/Saved/FullMigration/Archive/Mac/Play-ThreePlayable.command"
ASH_VIEWS="$PWD/Tools/daylight_review/views.csv" Tools/cinematic_review/run_route.sh "$A" "$OUT/day" -AshReviewGallery
ASH_VIEWS="$PWD/Tools/daylight_review/scattering.csv" Tools/cinematic_review/run_route.sh "$A" "$OUT/on" -AshReviewGallery
ASH_VIEWS="$PWD/Tools/daylight_review/scattering.csv" Tools/cinematic_review/run_route.sh "$A" "$OUT/off" -AshReviewGallery -AshReviewNoWindowAir
python3 Tools/daylight_review/compare.py "$OUT/off" "$OUT/on" "$OUT/air.jpg" gate-backlit west-air --labels 'Dust off' 'Dust on'
python3 Tools/daylight_review/trace_gatehouse.py
```

需要重建素材时：`window_seats.py` 从源 GLB 生成拱肩，然后用 UE Python commandlet 执行 `import_seats.py`；`build_air.py` 重建 `window_air.hlsl` 对应的体积材质。源码、美术原件与历史取证均保留。
