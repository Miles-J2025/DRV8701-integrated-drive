# DRV8701 集成电驱总控

项目包含基于 STM32F103 的双路电驱控制板和手持遥控器。仓库已归档硬件基线、开发资料和后续整车优化规格。两个当前 Keil 工程将在收到指定路径后导入。

- [项目索引](docs/INDEX.md)提供原理图、PCB、PinMap、历史版本和软件资料入口。
- [开发记录](docs/DEVELOPMENT.md)记录已归档内容、现有证据和本次验收待办。
- [AGENTS.md](AGENTS.md)适用于 ChatGPT、Codex、DSH 和其他协作者。访问需要私有仓库权限。

在本机发现的 Keil 候选工程都配置了 STM32F103C8、Arm Compiler 5.06 update 7 (build 960) 和 Keil STM32F1xx_DFP 2.2.0。最终构建入口及结果随工程导入更新。
