# STM32F103 实体双摇杆遥控器

用 ST-Link 将“烧录/Handheld_F103.hex”写入手持遥控器。本包与已烧录的手持仪表盘固件相同，可配合车端 1.3.1 和 1.4.0。

Keil 工程入口为“工程/MDK-ARM/Handheld_F103.uvprojx”。芯片为 STM32F103C8，使用 Arm Compiler 5.06 update 7。工程已包含所需 HAL、CMSIS 和车况协议头文件。

首页左侧竖条显示油门，右侧弧表显示转向。按任一翻页键可查看母线电压、电流、左右轮 PWM、故障和急停。WAIT 表示正在等待车况回传，STALE 表示电压回报超时。每项数据独立判断是否过期，缺数时显示横线。ACK OK 表示控制包收到了无线应答。

HEX SHA-256 为 `35aeb80dfc6041b2ba0d1c38c18c445baea0985cc0d843c43475b8a321f84fb9`。
