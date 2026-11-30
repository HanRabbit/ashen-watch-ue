# 守夜钟与门洞

门房内外听见的晨钟和放行钟，同属一口钟：第一次守夜先装钟舌，第二守完成名册和回灯后敲钟放行。模型取自本项目已署名的旧青铜钟，仅使用原铸件及与 UV 对位的表面纹理；支座、钟轭、麻绳另配。原作及改动范围见 `SourceArt/watch_fittings/CREDITS.md`。

北垛回灯原来只有铃声。栏杆上的小哨铃是另一件器物：铁皮搭接成壳，折边、锻痕和铆钉水锈按一套局部 UV 制作，底座固定在栏杆上。两处回灯都驱动它；敲门音、门房大钟和北拱风链不会。游戏音频和声响吸引巡逻的规则不变。

门房和教堂沿**原石洞**调整活动扇和铰轴，而不是挪石墙。门房闩座随之重新装配；两处固定橡木止口位于门扇背面，不跟着开门。台阶铁栅经厚度检查不需改动。

## 离线制作

游戏直接加载 `/Game/ThreePlayable/WatchFittings` 中的成品，不运行这些脚本。从工程根目录执行；让可能修改资产的编辑器先退出。下例为 Mac，引擎、Blender 和 Python 路径可替换。普通 Python 需要 NumPy、OpenCV 和 Shapely。

```sh
python3 Tools/watch_fittings/casting.py
/Applications/Blender.app/Contents/MacOS/Blender -b --python-exit-code 1 --python Tools/watch_fittings/hardware.py
E='/Users/Shared/Epic Games/UE_5.8/Engine'
ue_fittings() { "$E/Binaries/Mac/UnrealEditor-Cmd" "$PWD/AshenWatch.uproject" -run=pythonscript "-script=$PWD/Tools/watch_fittings/import_ue.py" -NullRHI -unattended -nosound -NoSourceControl -NoAssetRegistryCacheWrite -stdout "$@"; }
ue_fittings
ue_fittings -AshCheckFittings
```

第一次加载或更新网格及材质；第二次从新进程读取包，检查 9 个网格的源哈希、材质分段和绑定、两套 PBR 纹理与压缩格式。成功标记为 `ASH_FITTINGS_OK verified=9`。不为纯外观的托架、绳和止口额外生成碰撞。

## 几何和实机复查

- `python3 Tools/watch_fittings/check_fit.py`：组合原门、木板、铁件、两种维修姿态、止口和附近建筑三角形，每 0.25° 采样到全开；另算关门时所有活动件到前后墙面的净距。需要上述生成的 GLB、`Tools/threshold_craft/build_geometry.py` 的导出及 `SourceArt/Tools/export_ash_mechanisms.mjs` 的导出，见相应脚本。同目录之外的导出均放在 `Saved/`，不要提交。
- `python3 Tools/threshold_craft/check_door_swing.py`：原有的门扇互穿和全开通道回归。
- 在修改前、后分别运行 `Tools/watch_fittings/capture.sh "$PWD/Saved/<新目录>"`。必须保持相同机位、顺序、画质和分辨率；可用 `ASH_SHOTS_CSV` 指定整组路线。`python3 Tools/watch_fittings/plates.py <旧目录> <新目录> <对照.jpg>` 使用同一帧，不调色或提亮。
- 第二守的真实控制器回放 `-AshReviewRelief` 配合 `Tools/relief_review/second-dusk.json` 与独立 `-AshProfile`。除章终状态外，记录 `ASH_REPLY_SWEEP` 和 `ASH_PEAL_SWEEP`，验证两口钟真的越过了摆轴两侧，而不只验证事件已发出。
