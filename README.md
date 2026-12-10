# DRV8701 集成电驱总控

项目包含基于 STM32F103 的双路电驱控制板和手持遥控器。

| 固件 | Keil 工程入口 | 目标 |
| --- | --- | --- |
| 车端 v1.6.0 | [DRV8701_F103.uvprojx](车载电驱_v1.6.0_Keil5/DRV8701_F103.uvprojx) | `DRV8701_F103` |
| 手持端 | [Handheld_F103.uvprojx](Handheld_F103/工程/MDK-ARM/Handheld_F103.uvprojx) | `Handheld_F103` |

分别用 Keil MDK 打开对应工程并执行 **Rebuild**。基线使用 MDK-ARM 5.42、Arm Compiler 5.06 update 7 (build 960)、Keil STM32F1xx_DFP 2.2.0，器件为 STM32F103C8。两端各自带有源码、启动文件和驱动，构建输出在车端的 `Objects/` 与手持端的 `工程/build/`。

- [项目索引](docs/INDEX.md)提供原理图、PCB、PinMap、历史版本和软件资料入口。
- [开发记录](docs/DEVELOPMENT.md)记录同步范围、基线构建证据和验证边界。
- [AGENTS.md](AGENTS.md)适用于 ChatGPT、Codex、DSH 和其他协作者。访问需要私有仓库权限。