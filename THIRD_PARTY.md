# 第三方组件

- Windows 运行时使用微软 Windows API 与系统图形组件。编译目标为 x64，静态链接 MSVC 运行库，分发遵守所用工具链的许可。
- NVIDIA NVML 由本机驱动提供。程序只在运行时探测系统目录中的 DLL，不在仓库或便携包中分发驱动。
- [PresentMon 2.6.1](https://github.com/GameTechDev/PresentMon/releases/tag/v2.6.1) 仅供可选的 M0 基准脚本使用，项目遵循其[上游许可](https://github.com/GameTechDev/PresentMon/blob/v2.6.1/LICENSE.txt)。本仓库不包含其源代码、可执行文件或安装程序。后续如要打包，需核对第三方组件的许可与声明。
  - 文件为 `PresentMon-2.6.1-x64.exe`。
  - SHA-256 为 `809c339627136cb618b1c702a330045614d90bed42a9a4c74f0d817d8142845a`。

上述条目仅说明当前依赖。项目自身尚未指定开源许可证。
