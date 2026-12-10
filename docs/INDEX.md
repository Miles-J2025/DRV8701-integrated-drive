# 项目索引

当前交付资料：[v1.9.1 整机资料](delivery-v1.9.1/00_README.md)。原有索引如下，历史固件及早期设计目标不等于现版实现。

| 主题 | 资料与证据 |
| --- | --- |
| 历史硬件源文件 | [嘉立创 EDA Pro 备份，2026-09-06](history/hardware/drv8701-eda-2026-09-06.zip)，含 epru、原理图和 PCB 预览。SHA-256 为 `5faf34142c2446ca3cf363107267f37d8e9fc0414c928606daa14be1bf3a972e` |
| 原理图、PCB 与 PinMap | [原理图总页](history/course/figures/09_原理图总页.png)、[PCB](history/course/figures/05_PCB.png)、[基于 EDA 焊盘和网络整理的 PinMap，见表 3](history/course/design-review.md)、[历史开发说明第 10 节](history/hardware/development-and-test.md) |
| 早期讨论与软硬件调试 | [选型讨论](history/hardware/design-discussion.md)、[开发说明与软件测试流程](history/hardware/development-and-test.md)。早期 PinMap、分流阻值及 INA3221 通道定义与 9 月 EDA 备份存在差异 |
| 双路控制、测速及功率监测 | [课程设计版本的电路与软件说明](history/course/design-review.md)、[车端候选版使用说明](history/firmware/car-v1.6.0/使用说明.md)、[面板与故障说明](history/firmware/car-v1.6.0/面板与故障说明.md) |
| OLED 界面、整车控制及遥控通信 | [车载屏参考](history/firmware/car-v1.6.0/车载屏.png)、[车端遥控映射](history/firmware/car-v1.6.0/遥控映射.md)、[手持端候选版说明](history/firmware/handheld/user-guide.md) |
| 历史固件线索 | [车端 v1.4.0 使用说明](history/firmware/car-v1.4.0/user-guide.md)。本机另有车端 v1.5.0 历史工程。当前车端 v1.6.0 和手持端的 Keil 入口见 [README](../README.md) |
| 整车软件优化 | [整车逻辑深化版 Rev. 2](plans/vehicle-logic-v1.7-rev2.md)，原稿标注 2026-12-10 待实施，包含五页 OLED、双轮校准、三路监测、整车状态机和遥控协议阶段规划。其 GitHub 树引用指向原资料使用的另一个仓库 |
| 实施与验证线索 | [开发记录](DEVELOPMENT.md)记录双端的独立 Keil 重建。当前实现以仓库中的固件源码为准 |

历史资料中的性能指标、故障流程及测试步骤按原文保留。引用时核对对应版本和实测记录。
