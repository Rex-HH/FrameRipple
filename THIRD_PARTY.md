# 第三方组件

- Windows 运行时使用微软 Windows API 与系统图形组件。编译目标为 x64，静态链接 MSVC 运行库，分发遵守所用工具链的许可。
- 独立编辑器使用系统 .NET Framework 4.x 的 WPF、Windows Forms 显示器枚举与 System.Web.Extensions。构建使用 Framework64 目录下的 C# 编译器。安装包不携带 .NET 运行库。
- NVIDIA NVML 由本机驱动提供。程序只在运行时探测系统目录中的 DLL，不在仓库或便携包中分发驱动。
- [PresentMon 2.6.1](https://github.com/GameTechDev/PresentMon/releases/tag/v2.6.1) 的 PresentData 及部分 CommonUtilities 按[上游 MIT 许可](https://github.com/GameTechDev/PresentMon/blob/v2.6.1/LICENSE.txt)在构建时静态链接。源码锁定在提交 `95d0312ab564d89f4b98278a3501ba347259f6cb`，文件清单与哈希见 cmake/presentmon.sha256。微澜提供精简的日志、异常与计时适配层，不编译上游桌面控制台、服务和调试输出。发布程序需随附本文件和 PresentMon-LICENSE.txt。
  - Copyright (C) 2017-2026 Intel Corporation
  - Copyright (c) 2025 NVIDIA CORPORATION & AFFILIATES. All rights reserved
- 另有可选的 M0 基准脚本，首次使用才下载上游控制台程序。它不随微澜便携包分发。
  - 文件为 `PresentMon-2.6.1-x64.exe`。
  - SHA-256 为 `809c339627136cb618b1c702a330045614d90bed42a9a4c74f0d817d8142845a`。

上述条目仅说明当前依赖。项目自身尚未指定开源许可证。
