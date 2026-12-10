# PPT 制作资料包：先展示能用，再说明为什么能用

建议题目：**高集成度双路直流电机驱动与无线测控系统**。这是 PPT 素材及讲稿结构，不是已经制作完成的 PPT。建议先做实物体验约1分钟，再介绍结构；每页一个问题、一张图、一个结论。不要先堆 STM32 外设名。

## 推荐讲解顺序（12页，可按答辩时长缩减）

| 页 | 标题 | 核心讲解与素材 |
| --- | --- | --- |
| 1 | 项目是什么 | 一块集成供电、双电机驱动、无线控制、编码器和三路功率测量的板，加手持遥控器；放 PCB 和实物照片（实物照片待补） |
| 2 | 实物功能演示 | 上电→回中→前后转向→看车端和遥控端→调限幅→保存；[新手路线](01_BEGINNER.md) |
| 3 | 系统为何分成这些模块 | 输入、控制、执行、观测、配置；[图 S01](04_SOFTWARE.md#1-系统总体数据流图-s01) |
| 4 | 硬件总体架构 | 供电、双路 H 桥、控制选择、编码器、INA、F103；[原始总体图](../history/course/figures/01_总体功能.png) |
| 5 | 电机如何正反转 | PH 决定方向、PWM 决定占空比、DRV8701E 驱动8只外部 MOS；[双路 H桥图](../history/course/figures/02_双路H桥.png) |
| 6 | 电源与功率测量 | VIN/PD 选择，双 Buck 和 LDO，5V/VHV/VMT 三路；[采样图](../history/course/figures/04_功率监测.png)、硬件图 H01 |
| 7 | PCB 和外设分配 | 77.1×48mm、四层、双面布局；TIM2、TIM3/4、双 I2C、SPI、UART；[PCB](../history/course/figures/05_PCB.png)、[主控图](../history/course/figures/03_主控与信号选择.png) |
| 8 | 软件如何运行 | 分层、初始化、1/10/100ms调度；S02/S03 |
| 9 | 双轮差速控制算法 | T±S、比例归一化、限幅、映射、斜坡；用 T=600/S=400、30% 上限示例 |
| 10 | 无线控制与监看的解耦 | 上行控制、下行遥测、500ms普通失联归零回中恢复；S04/S05 |
| 11 | 标定与交互 | 五页车端、三页遥控器、编码器 CPR、摇杆归一化、双页 Flash；S06/S07/S08 |
| 12 | 测试与结论 | 用户报告整机调试完成；区分 GNU/ELF/CI 软件证据与实测记录；[验收索引](06_EVIDENCE.md) |

## 直接可用图库

[10 张独立可编辑 Mermaid 源文件](diagrams/README.md) 已归档；与手册中的内嵌流程图一致。

硬件原理图及 PCB 来自历史 EDA 归档；其原始图片保留在仓库，不重新生成虚构的电路。软件流程图以当前代码为准，不直接采用旧课程设计中的 PID/5ms 规划图。

| 图号 | 图名 | 位置 |
| --- | --- | --- |
| H01 | 电源树与三路采样 | [硬件第3节](03_HARDWARE.md#3-电源树及采样边界) |
| H02 | 双路驱动与控制源 | [硬件第4节](03_HARDWARE.md#4-双路驱动与控制权) |
| H03 | 原理图总页 | [PNG](../history/course/figures/09_原理图总页.png) |
| H04 | PCB 预览 | [PNG](../history/course/figures/05_PCB.png) |
| S01 | 双端数据流 | [软件第1节](04_SOFTWARE.md#1-系统总体数据流图-s01) |
| S02 | 初始化与调度 | [软件第3节](04_SOFTWARE.md#3-车端初始化与周期调度图-s02) |
| S03 | 手持输入与发送 | [软件第4节](04_SOFTWARE.md#4-手持端输入标定与发送图-s03) |
| S04 | 车辆控制与失联恢复 | [软件第5节](04_SOFTWARE.md#5-车端控制混控与状态恢复图-s04) |
| S05 | V3 无线时序 | [软件第6节](04_SOFTWARE.md#6-v3-无线协议与遥测图-s05) |
| S06 | 测速、功率与监看 | [软件第7节](04_SOFTWARE.md#7-反馈测量与显示图-s06) |
| S07 | 轮向/编码器标定 | [软件第8节](04_SOFTWARE.md#8-标定与参数生命周期图-s07s08) |
| S08 | 双页参数存储 | 同上 |

上述 Mermaid 在 GitHub Markdown 中可查看，也可复制到 Mermaid 编辑器导出 SVG 供 PPT 使用；本次没有运行 SVG 导出或渲染校验。建议将电源路径标成橙色、控制蓝色、反馈绿色，注意实际硬件图的原始图例。

## 当前 OLED 实际渲染素材

以下链接锁定 v1.9.1 源码提交，而非 Chat R2 或早期设计稿：

| 车端实际绘制测试图 | 说明 |
| --- | --- |
| [CAR](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/car.png) | 双轮输出、限幅、电源 |
| [MOTOR](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/motor.png) | PWM / RPM |
| [PWM](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/pwm.png) | 历史输出 |
| [POWER](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/power.png) | 三路功率 |
| [LINK](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/link.png) | 通信诊断 |
| [SETTINGS](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/settings.png) | 设置 |
| [校准图集](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_rendered/README.md) | 真实绘制代码测试帧 |

手持端 [实际 Dashboard 源码](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Src/Dashboard.c) 与 [使用说明](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/使用说明.md) 是本版依据。仓库另有 [早期手持参考图](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/oled_reference/04_remote_main)，只用于了解设计演进，不能当成 v1.9.1 的实测截图。答辩建议补拍当前两块实际屏幕及整机照片。

## 可直接讲的1分钟说明

这套系统解决的是两台直流电机如何被同一个遥控器协调控制，以及运行情况怎样被实时看到。摇杆经过 ADC 变成数字油门和转向量，经 NRF24L01 发给车上的 STM32。主控算出左右两个电机的方向和占空比，再由 DRV8701 与外部 MOS H 桥提供电机实际功率。板上还通过编码器读取轮速，通过 INA3221 测量三条电源支路。车端和遥控器各有 OLED，可以看数据、修改限幅和保存配置。控制和监看互相独立，正常回传丢失不会阻断有效控制；普通控制断开后归零，重新回中即可继续。整个系统由供电、控制、执行、测量和交互构成完整链路。

## 答辩不要误称

- RPM 是测量，不是闭环转速控制；PWM 百分比不是实测速度百分比。
- 三路功率有包含关系，不可直接相加；没有测量每个电机绕组瞬时电流。
- 77.1×48mm 是 EDA 尺寸，未给出实测连续最大功率或功率密度。
- 无线丢包、过流保护、温升、真实掉电等不能用仿真结果替代实测。
- 不用早期 PID 规划图冒充现版代码。硬件 nFAULT 通道编号冲突待复核。
