# DRV8701 高集成度双路直流电机驱动与无线测控系统

## 当前交付入口（v1.9.1-dev）

**第一次使用：先体验遥控，再理解系统。** [整机交付资料总览](docs/delivery-v1.9.1/00_README.md) 是本次用户报告实物测试结束后的统一入口。

| 目的 | 文档 |
| --- | --- |
| 我想马上体验 | [五分钟新手手册](docs/delivery-v1.9.1/01_BEGINNER.md) |
| 我想知道菜单和参数 | [功能字典](docs/delivery-v1.9.1/02_FUNCTIONS.md) |
| 我想看原理图、PCB、引脚和器件 | [硬件设计](docs/delivery-v1.9.1/03_HARDWARE.md) |
| 我想做答辩或理解程序 | [软件设计与流程框图](docs/delivery-v1.9.1/04_SOFTWARE.md)、[PPT 图库](docs/delivery-v1.9.1/05_PPT.md) |
| 我想复现最终测试版本 | [版本及验证证据](docs/delivery-v1.9.1/06_EVIDENCE.md) |

当前操作固件： [赵中义仓库 v1.9.1-dev，固定提交](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c82570b2f10ff2e379c358ecafdb87e9adbb79da)。**此私有仓库根目录原有工程仍为旧基线，不能直接当作 v1.9.1 编译。** 本次仅整理文档，未改动原有工程。

## 原有私有仓库说明（历史基线）

项目包含基于 STM32F103 的双路电驱控制板和手持遥控器。

| 固件 | Keil 工程入口 | 目标 |
| --- | --- | --- |
| 车端 v1.6.0 | [DRV8701_F103.uvprojx](车载电驱_v1.6.0_Keil5/DRV8701_F103.uvprojx) | `DRV8701_F103` |
| 手持端 | [Handheld_F103.uvprojx](Handheld_F103/工程/MDK-ARM/Handheld_F103.uvprojx) | `Handheld_F103` |

分别用 Keil MDK 打开对应工程并执行 **Rebuild**。基线使用 MDK-ARM 5.42、Arm Compiler 5.06 update 7 (build 960)、Keil STM32F1xx_DFP 2.2.0，器件为 STM32F103C8。两端各自带有源码、启动文件和驱动，构建输出在车端的 `Objects/` 与手持端的 `工程/build/`。

- [项目索引](docs/INDEX.md)提供原理图、PCB、PinMap、历史版本和软件资料入口。
- [开发记录](docs/DEVELOPMENT.md)记录同步范围、基线构建证据和验证边界。
- [AGENTS.md](AGENTS.md)适用于 ChatGPT、Codex、DSH 和其他协作者。访问需要私有仓库权限。