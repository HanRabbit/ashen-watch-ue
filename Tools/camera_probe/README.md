# CameraClearT spatial-acceleration probe

本目录只做离线、单线程 standalone 验证；不启动 UE、不触发 Cook。

## 方法

`Source/AshenSim/Private/AshCollision.cpp` 的 `CameraClearT` 改为 camera-only BVH：

- 索引只包含 `CameraClearT` 原本会测试的静态盒子；
- parapet 的 `H += 0.85` 在建索引时预展开一次，不再每 ray `strcmp`；
- 只保留 `GProps.H > 1.2` 的 prop；
- 门仍按当前 `FDoors` 动态判断，走原 3 个 door 盒；
- BVH 只是候选筛选，命中的每个盒子仍调用原 `SegBox3T`；
- `Best` 是各盒 `T` 的最小值，查询顺序不影响结果；
- 没有修改 `SolidBoxes`、`MoveCircle`、`HasLineOfSight`、其他 ray 或任何 collision data。

`camera_probe.cpp` 内部保留旧暴力实现作为 oracle，逐 case 对优化版做 **bitwise double** 比较（`memcmp`），不是近似比较。

## 覆盖

- 全部 8 种门开关组合；
- Y0、Y0-1e-9、边界中点、H、H-1e-9、H+1e-9 等高度；
- 每个静态盒的 x/z 轴、斜向、恰好边界端点；
- 3 个门盒的全部门组合；
- 14 个实际院内 anchor；侧 fan 和背 fan；12 个 yaw、3° 步进、pitch 档；
- 20,000 个 deterministic random rays，含零长度、不同高度、出界扩大坐标；
- 177,020 个 case。

## 运行

```sh
cd /Users/han/Projects/Software/JavaScript/ashen-watch-ue
bash Tools/camera_probe/run.sh
```

脚本使用本机 `clang++ -std=c++20 -O2 -DNDEBUG -DASHEN_COLLISION_STANDALONE`，单进程单线程运行；输出写入 `Tools/camera_probe/results.txt`。

## 本机结果

本轮实际输出：

```text
COLD first_call_us=305.459
ORACLE cases=177020 bitwise_mismatches=0
BENCH brute median_ms=32.181042 us_per_ray=2.1454 rays=15000
BENCH bvh median_ms=2.675375 us_per_ray=0.178358 rays=15000
BENCH speedup_x=12.0286
BENCH fan_brute median_ms=10.788125 us_per_ray=2.16108 rays=4992
BENCH fan_bvh median_ms=0.888459 us_per_ray=0.177977 rays=4992
BENCH_FAN speedup_x=12.1425
```

其中：

- `median_ms` 是 7 轮 all-case 或 5 轮 fan-only 的中位总耗时；
- `us_per_ray` 是 `median_ms / ray_count`；
- cold first call 包含 BVH 构建（约 212 µs），之后是相机热路径；
- 结果收益足够，因此保留 BVH；如果后续 collision data 增加独立家具数据，本 probe 仍需按本目录方法重新跑。
