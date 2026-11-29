# Ashen Watch · Windows x64 安装包

在 **Windows x64** 构建机上使用本工程对应的 UE **5.8** Windows 发行版（开发基线 5.8.4，须含 Win64 目标）、该引擎支持的 Visual Studio C++ 桌面游戏工具链及 Windows SDK、Git LFS、Inno Setup 6.3+。建议使用简短的检出路径，如 `C:\src\ashen-watch-ue`。不需要原 three.js 仓库、重新导入美术资源或把 Mac 打包目录复制过来。

在干净的 UE 仓库根目录打开 PowerShell：

```powershell
git lfs pull
.\Tools\windows\package.ps1
```

脚本默认检测 `C:\Program Files\Epic Games\UE_5.8` 和 PATH 或默认安装目录中的 `ISCC.exe`；非默认安装可指定 `-EngineRoot 'D:\UE_5.8' -Iscc 'D:\Inno Setup 6\ISCC.exe'`，也可设置 `UE_ROOT` 和 `INNO_ISCC`。`EngineRoot` 是含 `Engine` 子目录的目录。如果本机策略阻止运行脚本，可用 `powershell -NoProfile -ExecutionPolicy RemoteSigned -File .\Tools\windows\package.ps1` 只对这次进程应用策略（仍需符合组织策略）。

脚本先校验 LFS 和 SDK，编译 Editor 以供 cook，然后编译、烘焙并归档 **Win64 Shipping**。Windows 的默认地图为 `/Game/Maps/ThreePlayable`。封装前检查 x64 PE 游戏程序、IoStore 数据、VC++ 运行库及资源许可声明。输出在 `Saved\Deliveries\Windows\<提交>-<运行标识>\Installer`；只分发此目录内的文件。若包体较大，安装器采用 `Setup.exe` + `.bin` 分卷，**必须放在同一目录**。`SHA256SUMS.txt` 列出全部安装介质的摘要。默认产物未做 Authenticode 签名。

**手动 GitHub Actions：** 给专用 Windows x64 自托管 runner 添加 `ue-5.8` 标签，并确保 runner 服务账号可访问上述工具。只从 `main` 手动运行 **Windows installer**，成功后下载并解压整个 `AshenWatch-Win64-…` artifact。此任务不会在 push 或 PR 时自动运行。

**交付验收：** 在干净的 Windows x64 游戏机上核对全部 SHA-256，运行 Setup，从开始菜单启动游戏（使用 UE 的 `AshenWatch.exe` 引导并处理运行库），进入庭院，验证步行、提灯、长按 E、声音与存档；退出并卸载。编译成功或存在 `.exe` 不能替代这一步。
