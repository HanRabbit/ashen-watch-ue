# 教堂与门房近景

> 本文记录石棱、木板和五金的初版制作。门扇和接收件现已退进框内，请使用[守夜钟与门洞](../watch_fittings/README.md)中的装配及摆幅检查；不要按旧的外凸安装尺寸复位。

教堂沿现有外圈拱线装配 30 段有断缝和不规则倒角的石棱，突出 1.3–2.5 cm。原有教堂木门、铰链、门环和门房活动门闩继续提供主体形状。门房双面各有七片薄橡木板，板边起伏 5–8 mm，原门芯衬在拼缝后方。两条原铁带各加三枚铆钉。三个网格各有一个材质段，合计 1,456 个 LOD0 三角形。动态门上的木板和铆钉跟随原门轴，碰撞仍由原场景负责。

石和木各复用已有底色、切线法线和 ARM 贴图。石棱按块偏移 UV，木板 UV 顺着板长，并在不同的扫描带取样。铁件实例沿用原纹理和法线方向，分别调整锻造铁带、门房铁件和手触门环的粗糙度。

## 生成和回读

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
D=$(cat Saved/current-dust-perf)
ENGINE='/Users/Shared/Epic Games/UE_5.8/Engine'
python3 Tools/threshold_craft/build_geometry.py
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$PWD/AshenWatch.uproject" \
  -run=pythonscript -script="$PWD/Tools/threshold_craft/import_assets.py" \
  -NullRHI -unattended -nosplash -nosound -NoSourceControl -stdout \
  -abslog="$D/craft-import.log"
"$ENGINE/Binaries/Mac/UnrealEditor-Cmd" "$PWD/AshenWatch.uproject" \
  -run=pythonscript -script="$PWD/Tools/threshold_craft/import_assets.py" \
  -AshVerifyThresholdCraft -NullRHI -unattended -nosplash -nosound -NoSourceControl -stdout \
  -abslog="$D/craft-verify.log"
```

导入日志应有 `ASH_THRESHOLD_CRAFT_IMPORT_OK`，磁盘回读应有 `ASH_THRESHOLD_CRAFT_RELOAD_OK`。生成物位于 `/Game/ThreePlayable/ThresholdCraft`。回读覆盖包路径、材质绑定、导入轴向和尺寸、网格段数、三角形数、简单碰撞和铁件标量。

## 实机固定机位

用包含本改动的同一个 Development 包做开关对照。`run_route.sh` 使用临时存档，新游戏两处门均关闭。保留一致的时段、分辨率和质量选项。

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
D=$(cat Saved/current-dust-perf)
GAME='/absolute/path/to/packaged/Mac/Play-ThreePlayable.command'
export ASH_VIEWS="$PWD/Tools/threshold_craft/review.csv"
export ASH_REVIEW_PERCENT=100
Tools/cinematic_review/run_route.sh "$GAME" "$D/craft-off" -AshReviewGallery -AshNoThresholdCraft
Tools/cinematic_review/run_route.sh "$GAME" "$D/craft-on" -AshReviewGallery
rg 'ASH_THRESHOLD_CRAFT' "$D/craft-on/game.log"
```

| PNG | 检视位置 |
| --- | --- |
| `chapel-portal.png` | 庭院侧整拱和原双扇门，观察石棱是否过亮或抢主体 |
| `chapel-arris.png` | 贴近拱脚斜看石棱倒角、断缝和旧石面连接处 |
| `chapel-iron.png` | 门扇铁带和门环在同一光照下的反射差异 |
| `gatehouse-oak.png` | 门房外侧橡木纤维方向、拼缝和每片板的变化 |
| `gatehouse-rivets.png` | 铁带铆钉是否贴合，边缘受光是否稳定 |
| `gatehouse-bolt.png` | 室内侧木板和原门闩亮度层次 |

开启版挂载日志应含 `chapel_arris=1 gatehouse_oak=1 gatehouse_pins=1` 和 `missing_assets=0`。再从玩家视角推开门房门，确认木板与铆钉保持在门扇上，门闩状态仍与原玩法一致。
