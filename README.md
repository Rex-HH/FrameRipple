# 微澜 · FrameRipple

为 Windows 游戏电脑设计的 7 英寸性能副屏。游戏时能一眼看清帧率与硬件状态，卡顿后能回看长帧前后发生了什么。

**当前进度 · 0.3 布局与设置预览**　Windows x64 原生监控配独立中文设置工具。支持硬件卡片拖动、主题导入导出、选屏、游戏长帧回看和摘要导出。游戏页上方诊断布局固定，双屏实机验证待完成。

## 快速开始

安装 Visual Studio 2022 C++ 桌面开发组件和 CMake 后，在仓库目录运行以下命令。首次配置联网获取指定版本的 PresentMon 源文件，逐个校验 SHA-256。运行时不下载文件，无需另装 PresentMon。

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release --parallel 4
ctest --test-dir build -C Release --output-on-failure
.\build\Release\FrameRipple.exe
```

双击 `FrameRipple.Studio.exe`，选择「掉帧排查」或「默认主题」，选择 16:10 横向扩展副屏，保存并应用。没有副屏时可用窗口预览。设置窗口可以关闭。也可以直接双击 `FrameRipple.exe`，**右键或 S** 打开设置。

进入《三角洲行动》前台会自动切到游戏页。切出后在微澜窗口按 **R** 回看，**← / →** 移动，**Tab** 切换显示与提交，**E** 导出摘要。**G** 开关游戏采集，**L** 切换配色，**F** 切换到唯一的 1920×1200 扩展副屏，**Esc** 退出。

详见 [0.3 使用、主题与实测](docs/10-studio.md) · [0.2 使用与实测](docs/09-live.md) · [初版实验记录](docs/08-m0.md) · [依赖清单](THIRD_PARTY.md)。

## 产品目标

144 FPS 下，每帧预算约为 6.94 ms。如果其中一帧耗时 48 ms，下一次看副屏时 FPS 可能已恢复。微澜会保留曲线尖峰、最近一次长帧的时长与距今时间。回到主屏，点击事件可查看前 30 秒和后 15 秒的系统状态，以及哪些数据缺失。

日常只需选择屏幕、选主题、选游戏。系统指标可独立运行，游戏帧采集单独开关。产品默认本地运行，不修改游戏、驱动或系统性能设置。

## 设计导航

| 想了解的问题 | 文档 |
|---|---|
| 哪些需求优先，怎样算做好 | [需求、操作流程与验收](docs/01-requirements.md) |
| 能读哪些值，精度和权限有何限制 | [指标字典与掉帧算法](docs/02-metrics.md) |
| 哪些进程常驻，如何降低开销 | [架构与技术决策](docs/03-architecture.md) |
| 7 英寸上怎样排版、编辑和保存 | [显示与主题](docs/04-design.md) · [可导入主题](examples/studio.json) |
| 如何分离副屏、采集和绘制各自的影响 | [验证与性能实验](docs/05-validation.md) |
| 先做什么，什么情况要调整路线 | [里程碑与任务](docs/06-roadmap.md) |
| 如何查询需求、实现和后续变更 | [追踪表](docs/07-trace.md) · [变更日志](CHANGELOG.md) · [协作规则](AGENTS.md) |

## 技术路线

- Windows 11 x64。原型先验证 C++20、Win32、Direct2D、DirectWrite、DXGI。主屏编辑器使用按需启动的 C# / WPF。
- 系统数据走 Windows 接口，NVIDIA 数据按能力调用驱动内的 NVML。用 Windows ETW 与可选的 PresentMon 解析模块处理游戏帧，不要求常驻第三方监控套件。
- 逐帧记录、按需采样、低频绘制。先测副屏接线本身的代价，再测程序增量。渲染后端以实测结果决定。
- [M0 可行性验证](docs/06-roadmap.md#m0) 已取得目标游戏短时样本，仍需验证连续前台对局、实际副屏与游戏性能。

公开仓库仅收录设计、合成样例和经过审核的汇总。机器探测、真实游戏会话和原始性能跟踪保留在本地。
