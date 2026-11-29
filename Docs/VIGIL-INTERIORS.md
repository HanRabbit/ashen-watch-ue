# 守夜空间：地窖、教堂与双鬼避光

## 可见层与玩法层

- 五件专门生成的 Rodin PBR 模型保留在 `SourceArt/cinematic_dressing`。独立的生成 ID、SHA256、三角面数和贴图角色见 `Tools/cinematic_dressing/import-report.json`。导入器把 Nanite 用途写入项目自己的五个材质实例，不改引擎 Interchange 父材质。
- 入地窖先见低矮的箍桶架，穿过通道才见封存织物的柜子和拱龛。两区不重复摆同一套道具。B1 泥地单独用扫描土面替代：`floors_11` 只存在于地窖及短通道，F1 出生点旗石不变。旧储藏室的烛台有真实烛芯、单个软光源、距离裁剪；不是安全区，不改变灯油和难度。
- 上层唱诗席背靠南侧墙面；守钟人木雕固定于东墙，在原有烛台、旗帜和主过道之外。`Tools/vigil_interiors/seats.py` 对原场景三角面采样，不用碰撞平面猜地面。实际渲染包围盒接入现有玩家、摄像机和双鬼移动；鬼与玩家之间的视线还按箱体的垂直范围判断。
- 提灯持续有效时模拟层会把 `ModeSeconds` 重置为零。因此受光反应采用角色自己的表现时钟，跨 `Recoil → Flee` 不重播第一拍，离开保护态后再淡出。黑影的后撤来自脚底接触，灰影的袖、手背和兜帽分拍侧转。该时钟不发伤害、不控制 AI 和攻击权。
- 体积尘光不从摄像机发射。西窗和门房用已有体积格，在现有噪声预算附近做低频密度变化；地窖仅在 S1 深端新增一个按日向和接收墙裁剪的体积。暗处与夜间不保留假日光柱。院内两处原有近地薄雾略抬高，未增加粒子池或提高全屏雾分辨率。

## 重建、检查

1. 用工程 UE Python commandlet 运行 `Tools/cinematic_dressing/import_dressing.py`、`Tools/daylight_review/build_air.py` 可从已存 GLB/HLSL 重建。本地资产已就绪，直接玩不需要在线生成。
2. `bash Tools/verify-playable-mac.sh package`、`test`、`gpu`。实机优先检查**实际**可见几何、材质 usage 和相机碰撞；成功退出或三角数大于零本身不代表挂载成功。
3. `Tools/vigil_interiors/capture.sh` 需要新证据目录和绝对路径的打包启动器。`proof.py` 另需同条件旧包 `before`、`pre-GreyFlight`、`pre-BlackPatrol`。输出不调色；短片按原 30 fps，同机位并排，是动作研究，不是真实 AI 对局。另跑 `live`（真实提灯输入）和 `route`（实际过门）。
4. `perf.sh` 对固定的西窗、梯口视角进行两轮开/关局部体积采样，其他灯、色调、档位保持不变。`air_timings.py` 读真实渲染器 CSV，不把固定步长的动作录制用作性能数据，也不将局部样本外推成全图帧率。
