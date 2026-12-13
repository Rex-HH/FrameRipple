# 02　指标、采集与长帧判定

## 数据契约

每条指标声明稳定 ID、设备作用域、原始类型、基本单位、来源、统计口径、支持的控件、成本、默认周期、原始时间窗和过期规则。主题绑定逻辑 ID 与设备选择器，当前驱动的枚举次序不进入主题。每个样本携带 `source / device / startQpc / endQpc / receivedQpc / value? / quality / sequence`。采集窗口未知时留空并记录调用时段。用 [QPC](https://learn.microsoft.com/en-us/windows/win32/api/profileapi/nf-profileapi-queryperformancecounter) 对齐同机数据，保存频率与 UTC 锚点用于导出。

- 设备能力分可用、不支持、权限受限、暂时失败。运行时再区分预热、有效、陈旧、缺口。首次差分前显示「预热」，超过 max(3 个周期，2 秒) 标灰并显示数据年龄，超过 10 个周期清空。事件流用心跳与目标状态判断结束，不能把低帧率当作离线。
- 真实零值保留。缺失值为 null，图线断开，统计报告覆盖率。切源、设备重置、计数器回绕和休眠后切段。显示数值可平滑，统计、导出和告警保留原值。字节统一存 B，容量默认 GiB，传输显示 MiB/s 或 Mbit/s。
- 下表为建议查询周期，随订阅合并，驱动的内部测量窗口独立于查询周期。只读取被显示、记录、派生计算或告警依赖的项目。系统级数据旁标「整机」，按 PID 和启动时刻识别进程。

## 来源矩阵

| 类别与代表 ID | 建议首发内容 | 接口、默认周期与限制 |
|---|---|---|
| 帧 `frame.present.fps` / `frame.display.ms` | 提交 FPS、显示 FPS、每帧间隔、P99、1% Low、长帧数、未显示帧、最长帧 | Windows ETW 逐事件，PresentMon 解析，4 Hz 汇总。两路分开记录，受限时只呈现可证实的一路 |
| 逐帧细分 | GPU Busy、GPU Wait、显示延迟、帧类型、呈现模式 | 可选，验证字段、图形 API、开销和支持情况。显示延迟不等于鼠标到光子的端到端延迟 |
| CPU `cpu.total.busy` | 全机忙碌、最忙逻辑处理器、逐逻辑处理器历史、游戏进程 CPU | [GetSystemTimes](https://learn.microsoft.com/en-us/windows/win32/api/processthreadsapi/nf-processthreadsapi-getsystemtimes) 和 PDH Processor Information，500 ms。总忙碌 = 1 − ΔIdle / (ΔKernel + ΔUser)，内核时间包含空闲。进程用 GetProcessTimes 差分除墙钟和逻辑处理器数 |
| CPU 扩展 | P/E 分组、Utility、系统报告频率、处理器队列 | GetSystemCpuSetInformation 按效率类别并结合拓扑分组，未知时按逻辑号。PDH 1 s。Utility 与忙碌时间分开，报告频率不当作有效频率。跨处理器组另测 |
| GPU `gpu.busy` / `gpu.temp.core` | 驱动忙碌率、核心温度、图形与显存时钟、风扇目标百分比、板卡功耗、时钟限制标志 | [NVML Device Queries](https://docs.nvidia.com/deploy/nvml-api/latest/api/group__nvmlDeviceQueries.html)。负载与时钟 500 ms，温度、功耗、风扇 1 s。逐函数探测。目标百分比不换算为 RPM，功耗单位 mW 转 W |
| GPU 引擎 | 3D、Copy、计算、编解码、游戏进程引擎 | PDH GPU Engine 1 s，按适配器、物理设备、引擎编号聚合对应进程，区分共享引擎。最忙引擎单列，不能将多个引擎直接相加。高基数时按需启用 |
| 显存 `gpu.memory.used` | 板卡已用与总容量、WDDM 专用与共享用量 | NVML 或 PDH GPU Adapter Memory 1 s。分开标注。进程显存另取 GPU Process Memory。DXGI QueryVideoMemoryInfo 属于调用进程的预算与用量，不能作为整卡读数 |
| 内存 `ram.used` | 总量、可用、已用、提交量与上限、进程私有字节、工作集、内存页读入 | [GetPerformanceInfo](https://learn.microsoft.com/en-us/windows/win32/api/psapi/nf-psapi-getperformanceinfo) 页数乘页大小，已用 = 总量 − 可用。PDH 1 s。提交量、物理内存与硬缺页分开 |
| 存储 `disk.read.rate` | 每物理盘读写吞吐、IOPS、平均读写延迟、队列、卷剩余空间 | PDH PhysicalDisk 1 s，卷空间 60 s。无操作时延迟为空。明确盘与卷的对应关系，游戏跨盘可手选 |
| 网络 `net.rx.rate` | 每接口收发、错误与丢弃数、链路速率 | [GetIfTable2](https://learn.microsoft.com/en-us/windows/win32/api/netioapi/nf-netioapi-getiftable2) 1 s 字节差分，以 LUID 区分 VPN、虚拟和实体网卡。默认选活动路由网卡，可手选。吞吐量不能代替游戏 Ping 或服务器丢包 |
| 存储与硬件增强 | NVMe 健康温度、主板风扇、CPU 封装温度与功耗、GPU 热点与显存结温 | [存储协议查询](https://learn.microsoft.com/en-us/windows/win32/api/winioctl/ns-winioctl-storage_protocol_specific_data) 30–60 s 按需，不唤醒休眠盘。其余仅在可靠来源和授权条件具备时开放。首版不给未验证的传感器造数 |
| 应用自身 | 丢事件计数、采样延迟、每秒提交次数、工作集、数据年龄 | 调试页 1 s，默认不占游戏页。记录版本、能力与实际来源，便于复测 |

中文 Windows 优先 [PdhAddEnglishCounterW](https://learn.microsoft.com/en-us/windows/win32/api/pdh/nf-pdh-pdhaddenglishcounterw)，通配符按本地化路径展开，按计数器检查状态与首样，实例变化时重建。显卡驱动[采样窗口](https://docs.nvidia.com/deploy/nvml-api/620/api/structnvmlUtilization__t.html)可达一秒；例如 Ampere 消费卡的常规功耗读数为一秒平均值，不能解释某个 20 ms 的尖峰。[任务管理器](https://devblogs.microsoft.com/directx/gpus-in-the-task-manager/)的最忙引擎和 NVML 忙碌率定义不同。微软说明 [Win32_TemperatureProbe](https://learn.microsoft.com/en-us/windows/win32/cimwin32prov/win32-temperatureprobe) 的 CurrentReading 未填充，ACPI 热区也不直接标成 CPU 封装温度。

## 帧口径与统计

按 [PresentMon 字段定义](https://github.com/GameTechDev/PresentMon/blob/main/README-ConsoleApplication.md) 固定集成版本和输入样例。始终按进程生命周期、交换链、统计段分组。优先显示连续可用的显示变化间隔，另提供提交轨道。显示数据缺失时明确切换成「提交」，不在同一窗口混算。

- 提交间隔为相邻 Present 的时间差，未显示提交也计入此轨。显示间隔采用相邻有效显示变化的时间差，未显示帧不生成零时长。不同版本的 DisplayedTime 和 MsBetweenDisplayChange 指向的帧不同，统一映射到区间起止。保留重复、生成和未知类型，无法辨认帧生成时禁用「纯渲染 FPS」。CPUStartQPC 是 CPU 帧起点，不能直接当显示时间。
- 当前 FPS 用过去 1 s 内事件数除以有效窗口秒数，预热时显示状态。汇总 FPS 用有效间隔数量 × 1000 / 总间隔毫秒。P99 取升序第 ceil(0.99N) 项。1% Low 取最慢 ceil(0.01N) 个间隔的算术平均，再用 1000 除以该均值。默认滚动 30 s，至少 100 个完整间隔，显示实际覆盖时长。P99 的倒数另行命名。
- 例子：1000 个间隔，990 个为 7 ms、9 个为 14 ms、1 个为 48 ms。P99 = 7 ms，1% Low ≈ 57.47 FPS，最长帧 = 48 ms。单看 P99 会错过异常。
- 曲线按时间分桶，保留每桶最大值、最小值和末值，长帧标记独立存放。切换 10 / 30 / 60 秒窗只重新分桶。显示绘制在 2 Hz 也要看见一次 48 ms 事件。

## 可调整的初版判定规则

1. 目标帧预算 B = 1000 / 目标 FPS。144 FPS 对应 6.94 ms。未设上限时用此前 2 秒有效间隔中位数 M 作 B。预热 2 秒或至少 30 个间隔，取较晚者，期间保留原始数据。
2. 长帧阈值先取 max(2B, 2.5M, 16.67 ms)，超过即记录。若达到 max(4B, 3M, 33.33 ms) 标为严重。稳定 144 FPS 时 18 ms 会标记，48 ms 为严重。门槛属于产品启发式，可按游戏修改。另以连续 2 秒 FPS 低于目标 80% 标记持续低帧，避免自适应中位数掩盖持续下降。
3. 同轨相邻异常间隔不超过 500 ms 时合并成事件，保留每个长帧、最坏值和总超预算时长。前台切换、加载标记、丢事件和切链分段，保留上下文，默认排除在对局统计外。加载未被可靠识别时允许事后人工标记。
4. 缺少后续帧时显示「等待下一帧」，待有证据再区分长停顿、退出或追踪中断。每次事件以起点前 30 s 至末尾后 15 s 为回看范围，重叠窗口复用，过长片段按 2 分钟切分。手动标记在无帧源时也有效。
5. 诊断只描述证据。比如「该帧显示间隔 48 ms，同窗 GPU Busy 6 ms；最近半秒最忙逻辑处理器 98%，暂无线程级证据」。温度、磁盘或网络单点异常都不自动判因。若提交稳定而显示抖动，优先复查呈现模式、同步和双屏对照。两轨均稳定时单列网络、输入或游戏逻辑体感问题。
