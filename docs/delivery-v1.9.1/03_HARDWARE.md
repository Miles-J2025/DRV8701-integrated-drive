# 硬件设计整理：电源、双路 H 桥、主控、测量与交互

依据为私有仓库 2026-09-06 EDA 归档及课程设计逐网复核记录，并对照 v1.9.1 固件接口。历史早期讨论中的四路扩展、CBU6 等选型不代表最终板。此处没有重新打开本机 EDA 工程或测量实板；原始 EDA 完整保留。

## 1. 原始设计交付

- [嘉立创 EDA Pro 源工程 ZIP](../history/hardware/drv8701-eda-2026-09-06.zip)：epru、原理图、PCB 预览，原包 SHA-256 见 [索引](../INDEX.md)。
- [原理图总页](../history/course/figures/09_原理图总页.png) · [PCB](../history/course/figures/05_PCB.png) · [总体硬件框图](../history/course/figures/01_总体功能.png)。
- [双路 H 桥原理图](../history/course/figures/02_双路H桥.png) · [主控与控制源选择](../history/course/figures/03_主控与信号选择.png) · [功率采样](../history/course/figures/04_功率监测.png)。
- [完整课程设计技术说明、48引脚表、采样网络与选型](../history/course/design-review.md)；[历史开发说明](../history/hardware/development-and-test.md)；[选型过程](../history/hardware/design-discussion.md)。

![归档 PCB 预览](../history/course/figures/05_PCB.png)

## 2. 整板分块及选型理由

| 模块 | 器件/结构 | 解决什么问题 |
| --- | --- | --- |
| 控制核心 | STM32F103C8T6，LQFP48，8 MHz HSE，64KB Flash/20KB RAM | 定时器、GPIO、I²C、SPI、串口同时工作 |
| 功率驱动 | U8/U9 DRV8701ERGET ×2，NVTFS4C05NWFTAG N-MOS ×8 | 两路有刷电机双向驱动，栅极驱动与功率级分开选型 |
| 控制源 | U15 SN74LVC157A 四路 2:1 选择，U1 SN74HC125PWR 缓冲 | 板载 F103 与外部控制器共用驱动级，不直接争用输入 |
| 输入 | VIN 或 CH224A USB-PD 请求电源，SW1 选择、SW2 总电源 | 两种输入方式；实际协商档位及承载能力需核对 |
| 稳压 | RT7272BGSP ×2，TLV75533P 系列 LDO | 独立5V、数字3.3V；独立低噪声传感器供电 |
| 功率检测 | U10 INA3221，I²C 7位地址0x40，R14/R17/R20 10mΩ | 单芯片三通道测电压和电流，软件计算功率 |
| 编码器 | 两路 AB 信号、TIM3/TIM4 编码器模式 | 硬件累计边沿，计算轮速和方向 |
| 无线 | NRF24L01，车端 SPI2 轮询，手持端 GPIO 模拟 SPI | 遥控与仪表回传 |
| 人机交互 | 128×64 OLED、EC11、四键、蜂鸣器 | 不依赖电脑的显示与调参 |
| 调试扩展 | SWD、USART1、蓝牙串口接口 | 烧录、串口诊断；未声称现版实现手机 APP |

板框约77.1×48.0mm，四层（外层铜、内层 GND、内层 3V3、外层铜），约37cm²；归档显示双面布局。电机与功率路径靠近接口，控制/采样与开关回路分区。设计值不是实测最大功率、温升或整板额定值。

## 3. 电源树及采样边界

```mermaid
flowchart LR
 VIN["VIN 外部直流"] --> SW1["SW1 输入选择"]
 PD["USB-C / CH224A"] --> SW1
 SW1 --> SW2["SW2 总电源"]
 SW2 --> R17["R17 / INA CH2"]
 R17 --> VHV["VHV"]
 VHV --> R20["R20 / INA CH3"]
 R20 --> VMT["VMT 两路 H 桥及驱动供电"]
 VHV --> B5["RT7272B 5V Buck"]
 B5 --> PRE5["+5V_IN"]
 PRE5 --> R14["R14 / INA CH1"]
 R14 --> V5["+5V 编码器及外设"]
 PRE5 --> LDO["TLV75533"]
 LDO --> S["3V3_SENSOR / INA3221"]
 VHV --> B3["RT7272B 3.3V Buck"]
 B3 --> MCU["数字 3V3 / F103 等"]
```

| 物理通道 | 分流位置 | 固件名称 | 意义 |
| --- | --- | --- | --- |
| CH1 | R14：+5V_IN→+5V | 5V | 5V 母线下游 |
| CH2 | R17：VHV_IN→VHV | VHV | 两路 Buck 和电机支路的板内总输入 |
| CH3 | R20：VHV→VMT | VMT | 两路 H 桥及相关供电合计 |

三路不是互相独立可直接相加的耗电项：VHV 已包含下游支路；VMT 不代表单电机绕组瞬时电流。分流压降 / R = I，负载端 V×I = P；10mΩ 配置需核对实物及零点、增益。电流及功率未校准带星号。不要以器件数据手册额定值推导整板可承受电流。

## 4. 双路驱动与控制权

```mermaid
flowchart LR
 F103["板载 F103<br/>EN1 PH1 EN2 PH2"] --> MUX["74LVC157 四路选择"]
 EXT["外部控制器<br/>EN1 PH1 EN2 PH2"] --> MUX
 SEL["SW13 物理 SEL<br/>低: PIN / 高: BRD"] --> MUX
 MUX --> BUF["74HC125 缓冲"]
 BUF --> D1["DRV8701E #1"]
 BUF --> D2["DRV8701E #2"]
 D1 --> H1["4只 N-MOS H桥"] --> M1["电机1"]
 D2 --> H2["4只 N-MOS H桥"] --> M2["电机2"]
 SW6["SW6 公共 NSLEEP"] --> D1
 SW6 --> D2
 M1 -.AB编码器.-> F103
 M2 -.AB编码器.-> F103
 D1 -.nFAULT.-> F103
 D2 -.nFAULT.-> F103
```

PH 决定方向，EN 为 PWM/使能；PWM 归零是 DRV8701E 低边制动机制，不等于切断母线。SEL/NSLEEP 未接 MCU，外部 PIN 模式下 F103 不能覆盖外部控制器的 EN。两源输出归零、关闭硬件使能、切换、确认后再使能；不要带载切换。

重要硬件边界：课程设计的 EDA 复核指出低边 MOS 源极直接到 GND，R37/R38 未串入主电流回路；IDRIVE 与 AVDD 同网。因此不能声称有效的低边斩波限流已实现，也不能用它替代台架限流；不做堵转/短路证明。nFAULT 记录是物理驱动告警，不代表已经测量每种硬件保护动作。

## 5. MCU 接口对照

| 功能 | 车端引脚/外设 |
| --- | --- |
| 两路 PWM | PA0 TIM2_CH1、PA1 TIM2_CH2 |
| 两路方向 | PA2、PA3 GPIO |
| 编码器1 | PA6/PA7 TIM3 |
| 编码器2 | PB6/PB7 TIM4 |
| EC11 | PA4/PA5 AB、PB1 按压 |
| 按键 | PC13 K1、PB5 K2、PA11 K3、PA12 K4 |
| 蜂鸣器 | PA8 |
| 无线 | PB0 CE、PB12 CSN、PB13 SCK、PB14 MISO、PB15 MOSI |
| OLED | PB8/PB9 I²C1 remap |
| INA3221 | PB10/PB11 I²C2 |
| USART1 | PA9 TX、PA10 RX |
| SWD | PA13 SWDIO、PA14 SWCLK |
| nFAULT | **待实板核对：当前固件 board.h NFAULT1=PB4、NFAULT2=PB3；9月 EDA 课程设计表3写 PB3=1、PB4=2。** 两路均参与告警，但通道命名不能当作已证实。 |

编码器端口提供5V；输入电平、共地与上拉须实物核对，外部控制器并接 AB 应是高阻输入。完整48脚表见前述课程设计。

手持端（来自固件 main.h/adc.c）：PA3 ADC1 rank1、PA5 rank2，DMA采两轴；PB1/PB10 按键；PA8 CE、PA9 CSN、PA10 SCK、PA11 MOSI、PA12 MISO；PB8/PB9 GPIO 开漏 OLED。手持端完整独立原理图、PCB 源工程在本次可见归档中未定位，不能据固件 GPIO 推断完整供电与器件 BOM。

源码核对：[车端 board.h](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/BSP/Inc/board.h) · [车端配置](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Config/Inc/app_config.h) · [手持 main.h](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Inc/main.h) · [手持 ADC](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Src/adc.c)。
