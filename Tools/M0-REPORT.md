# M0 环境验证记录（2026-11-25）

| 项 | 结果 |
|---|---|
| 机器 | Apple M3 Max，36 GB，macOS 27.3，Xcode 27.2，Metal 工具链 27B47 |
| 引擎 | UE 5.8.4（changelist 58902052，Launcher 预编译版，43 GB） |
| Xcode 27.2 | 引擎 `Apple_SDK.json` 的 `MaxVersion` 为 27.9.0；编辑器与游戏目标均编译通过（约 20 秒） |
| macOS 游戏包 | `BuildCookRun` 成功（1 分 56 秒，产物 893 MB）；`ApplePostBuildSync` 无 “Bad file descriptor”，UE-396802 在 5.8.4 上对 Mac 游戏目标已修复 |
| 打包产物启动 | `-nullrhi` 无头启动并正常退出；未做有画面的启动 |
| MCP | 编辑器可无头启动（`-NullRHI -ModelContextProtocolStartServer -ModelContextProtocolPort=8000`），只监听 127.0.0.1:8000；HTTP 握手、`tools/list`、`list_toolsets`（52 个工具集）、读写调用均通过 |
| 写能力 | 放置 PointLight → 读回变换 → 删除，均成功（在 `/Temp/Untitled_1` 临时关卡内） |

## 过程中修掉的问题
1. 游戏目标链接失败：`AshenWatchModule.cpp` 缺 `IMPLEMENT_PRIMARY_GAME_MODULE`。
2. 测试模块被打进 Game 目标：从 `AshenWatch.Target.cs` 移除，`.uproject` 里改为 `UncookedOnly`。
3. 烹饪失败（ExitCode 25）：`ProjectID` 须为 32 位十六进制；并补 `GameFeatureData` 的 PrimaryAssetTypesToScan。

## 对方案的修正
- `AllToolsets` 插件名正确；MCP 本身只暴露 3 个入口工具：`list_toolsets`、`describe_toolset`、`call_tool`。
- `call_tool` 的 `tool_name` 不带工具集前缀；Python 工具集的名字形如 `editor_toolset.toolsets.scene.SceneTools`。
- 放置 Actor 用 `SceneTools.add_to_scene_from_class`；还有 `ProgrammaticToolset.execute_tool_script`（未试）。
- 描述文字是中文（跟随编辑器语言），参数名是英文。

## 未验证
- 有画面的编辑器和有画面的游戏启动（本次均用无头模式）。
- Windows 打包途径。
- Nanite / Lumen 硬件光追在本机的实际表现（M3 起步）。
