# DRV8701 双路电驱板硬件开发说明文档

> **文档状态：软件开发阶段 / 硬件首版已焊接**  
> **主控：STM32F103C8T6**  
> **核心功能：双路有刷电机驱动、板级功率监测、本地调试控制、外部主控接管、蓝牙/NRF 扩展、人机交互**  
> **说明：本文基于当前已完成的原理图与最终 PinMap 整理。未完全定型的保护参数、器件型号和阈值统一标记为“待确认”。**

---

# 1. 项目定位

本板定位为一块带独立板级监控能力的双路有刷直流电机驱动模块。

板卡同时支持两种控制模式：

1. **外部主控模式**
   - 由上位控制器（例如 STM32F407）输出两路电机的 `EN/PWM + PH` 控制信号。
   - STM32F103C8T6 不参与实时电机控制。
   - F103 继续承担功率监测、人机显示、故障监控和通信功能。

2. **板载独立控制模式**
   - 由 STM32F103C8T6 直接输出两路电机控制信号。
   - 读取两路编码器。
   - 软件可实现速度环 PID。
   - 可配合蓝牙或 NRF24L01 形成独立的小型遥控/调试系统。

两种控制源通过 **74LVC157 四路 2:1 数字选择器**进行硬件切换，因此外部主控与板载 F103 不会直接争用 DRV8701 控制输入。

板载 STM32F103 的主要角色可以概括为：

> **板级监控 + 调试控制器 + 本地人机界面 + 通信节点 + 可选独立电机控制器。**

---

# 2. 系统功能划分

整板可划分为六个功能域：

```text
                  ┌────────────────────┐
                  │     电源输入        │
                  │ Battery / PD 调试   │
                  └─────────┬──────────┘
                            │
             ┌──────────────┼──────────────┐
             │              │              │
             ▼              ▼              ▼
         VHV / VM          5V            3.3V
             │              │              │
             │              │        ┌─────┴─────┐
             │              │        │3V3_SENSOR │
             │              │        │ TLV75533  │
             │              │        └───────────┘
             │              │
      ┌──────┴──────┐       │
      │ DRV8701 ×2  │       │
      │ H-Bridge ×2 │       │
      └──────┬──────┘       │
             │              │
          Motor1/2          外设
             │
       Encoder1/2
             │
             ▼
      ┌──────────────┐
      │ STM32F103C8T6│
      ├──────────────┤
      │ INA3221      │
      │ OLED         │
      │ EC11 / KEY   │
      │ Bluetooth    │
      │ NRF24L01     │
      │ nFAULT       │
      └──────────────┘
```

---

# 3. 电机驱动部分

## 3.1 驱动器

采用：

- `DRV8701E × 2`
- 每颗负责一路有刷直流电机
- 每路外置 4 颗 N-MOS，构成全桥
- 两路共 8 颗功率 MOS

控制接口：

```text
EN_1 / PWM_1
PH_1

EN_2 / PWM_2
PH_2
```

其中：

- `EN`：PWM / 使能
- `PH`：方向控制
- `nSLEEP`：硬件使能
- `nFAULT`：故障反馈

当前 `nSLEEP` 采用硬件开关控制，不依赖 F103。

---

## 3.2 电流检测与限流

DRV8701 的 `SP/SN` 通过低边 Rsense 检测桥臂电流。

当前设计目标：

- Rsense：**50 mΩ**
- 精度：建议 1%
- 功率：建议 **3 W**
- 具体限流阈值需结合最终 VREF/AVDD 实测确认

连接关系：

```text
H桥低边 MOS Source
        │
        ├──── SP
        │
      Rsense
        │
        ├──── SN
        │
       PGND
```

PCB 必须注意：

- SP、SN 使用 Kelvin 采样
- Rsense 主电流路径与采样线分离
- 不允许通过其他铜皮旁路 Rsense

---

## 3.3 nFAULT

两颗 DRV8701 的 nFAULT 分开接入 F103：

| 驱动器 | MCU 引脚 | 网络 |
|---|---|---|
| DRV8701 #1 | PB4 | NFAULT1 |
| DRV8701 #2 | PB3 | NFAULT2 |

nFAULT 为低有效故障输出。

软件用途：

- OLED 显示驱动器故障
- 蓝牙上报
- 本地控制模式下停止 PWM
- 故障日志记录

**注意：PB3 / PB4 属于 JTAG 相关复用脚。软件初始化时需要关闭完整 JTAG，仅保留 SWD。**

---

# 4. 双控制源切换

## 4.1 74LVC157

使用一颗 `SN74LVC157` 将：

- 外部控制器 PIN 信号
- 板载 F103 BRD 信号

进行四路同步二选一。

输出固定连接到后级缓冲/DRV8701：

| 74LVC157 输出 | 后级网络 |
|---|---|
| 1Y | EN_1_IN |
| 2Y | PH_1_IN |
| 3Y | EN_2_IN |
| 4Y | PH_2_IN |

A 组为外部控制：

```text
EN_1_PIN
PH_1_PIN
EN_2_PIN
PH_2_PIN
```

B 组为板载控制：

```text
EN_1_BRD
PH_1_BRD
EN_2_BRD
PH_2_BRD
```

选择逻辑：

```text
A#/B = 0 → 选择 A 组 → 外部主控
A#/B = 1 → 选择 B 组 → 板载 F103
```

`G#` 直接接地，保持芯片常使能。

SEL 默认由 10 kΩ 下拉，保证上电后的默认控制源明确。

---

## 4.2 模式切换注意事项

切换控制源前建议保证：

```text
EN_1 = 0
EN_2 = 0
```

避免在 PWM 高电平期间直接切换控制源。

推荐操作流程：

```text
停止电机
→ PWM = 0
→ 等待电机停止
→ 切换 74LVC157
→ 初始化新控制源
→ 再启动 PWM
```

---

# 5. 编码器输入

两路编码器均同时保留给板载 F103 使用。

## 电机 1

| 信号 | MCU | 定时器 |
|---|---|---|
| MT_E1A | PA6 | TIM3_CH1 |
| MT_E1B | PA7 | TIM3_CH2 |

使用 TIM3 Encoder Mode。

## 电机 2

| 信号 | MCU | 定时器 |
|---|---|---|
| MT_E2A | PB6 | TIM4_CH1 |
| MT_E2B | PB7 | TIM4_CH2 |

使用 TIM4 Encoder Mode。

编码器接口也同时引出给外部主控，因此 F103 与 F407 可以同时读取编码器信号。

由于两颗 MCU 均工作为数字输入，不存在推挽输出冲突。

---

# 6. 板载 F103 电机控制资源

板载控制模式下：

| 功能 | MCU | 外设 |
|---|---|---|
| EN_1_BRD | PA0 | TIM2_CH1 PWM |
| EN_2_BRD | PA1 | TIM2_CH2 PWM |
| PH_1_BRD | PA2 | GPIO |
| PH_2_BRD | PA3 | GPIO |

因此硬件资源关系为：

```text
TIM2
├── CH1 → Motor1 PWM
└── CH2 → Motor2 PWM

TIM3
└── Encoder 1

TIM4
└── Encoder 2
```

这套资源足以完成两路独立速度环 PID。

F103 无需执行 FOC 等高计算量算法，仅运行：

- PWM
- AB 编码器计数
- 两路速度 PID
- 功率采集
- UI
- UART / SPI 通信

STM32F103C8T6 的资源能够覆盖该任务规模。

---

# 7. INA3221 三路功率监测

INA3221 使用 `3V3_SENSOR` 供电。

当前三路监测对象：

| Channel | 监测网络 | 目的 |
|---|---|---|
| CH1 | VMT | 电机功率支路 |
| CH2 | VHV | 整板高压主总线 |
| CH3 | +5V | 5V 电源支路 |

这样可以得到：

```text
整板总功率
电机功率
5V 辅助电源功率
```

并可进一步软件估算：

```text
逻辑/辅助功耗 ≈ VHV 总功耗 - 电机功耗
```

INA3221 采样电阻当前采用约：

- 10 mΩ
- 功率根据对应支路最大电流计算
- 大电流支路建议 ≥1 W，并留热裕量

PCB 采样必须采用 Kelvin 连接。

---

# 8. 电源系统

当前板上存在四个主要电压域：

```text
VHV / VM
5V
3V3
3V3_SENSOR
```

## 8.1 VHV

用途：

- 电机功率级
- DRV8701
- DC/DC 前级

主要来源：

- 3S 电池
- PD 调试电源

PD 调试建议优先使用 12 V 档。

---

## 8.2 5V

采用：

- `RT7272B`

用途：

- 对外 5V
- 部分逻辑/外设
- TLV75533 输入

---

## 8.3 3.3V

采用第二路：

- `RT7272B`

用途：

- STM32F103
- OLED
- NRF / 蓝牙接口
- 数字逻辑

---

## 8.4 3V3_SENSOR

采用：

- `TLV75533`

用途：

- INA3221
- 对噪声更敏感的检测电路

电源结构体现了：

```text
DC/DC → 高效率供电
LDO   → 低噪声检测电源
```

---

# 9. 电源输入与调试供电

板卡支持：

- 电池供电
- Type-C + CH224A PD 诱骗供电

两种输入主要用于：

```text
电池 → 正常运行
PD   → 桌面调试
```

为了避免 BAT 与 PD 同时连接产生倒灌，采用硬件输入选择/跳帽策略。

软件开发初期推荐：

```text
PD = 12V
限功率运行
不带负载或小负载验证
```

待基本功能稳定后再切换到电池进行大电流电机测试。

---

# 10. STM32F103C8T6 最终 PinMap

## 10.1 电机控制

| Pin | 网络 | 功能 |
|---|---|---|
| PA0 | EN_1_BRD | Motor1 PWM / TIM2_CH1 |
| PA1 | EN_2_BRD | Motor2 PWM / TIM2_CH2 |
| PA2 | PH_1_BRD | Motor1 Direction |
| PA3 | PH_2_BRD | Motor2 Direction |

## 10.2 EC11

| Pin | 网络 | 功能 |
|---|---|---|
| PA4 | EC11A | Encoder A |
| PA5 | EC11B | Encoder B |
| PB1 | EC11K | Push Key |

## 10.3 电机编码器

| Pin | 网络 | 功能 |
|---|---|---|
| PA6 | MT_E1A | TIM3_CH1 |
| PA7 | MT_E1B | TIM3_CH2 |
| PB6 | MT_E2A | TIM4_CH1 |
| PB7 | MT_E2B | TIM4_CH2 |

## 10.4 NRF24L01 / SPI2

| Pin | 网络 | 功能 |
|---|---|---|
| PB12 | NRF_CSN | SPI Chip Select |
| PB13 | NRF_SCK | SPI2_SCK |
| PB14 | NRF_MISO | SPI2_MISO |
| PB15 | NRF_MOSI | SPI2_MOSI |
| PB0 | NRF_CE | NRF RF Enable |

IRQ 当前不使用。

## 10.5 INA3221 / I²C2

| Pin | 网络 | 功能 |
|---|---|---|
| PB10 | INA_SCL | I2C2_SCL |
| PB11 | INA_SDA | I2C2_SDA |

## 10.6 OLED / I²C1 Remap

| Pin | 网络 | 功能 |
|---|---|---|
| PB8 | OLED_SCL | I2C1_SCL Remap |
| PB9 | OLED_SDA | I2C1_SDA Remap |

软件中需要开启 I2C1 Remap。

## 10.7 蓝牙 / 调试 UART

| Pin | 网络 | 功能 |
|---|---|---|
| PA9 | BL_RX | USART1 |
| PA10 | BL_TX | USART1 |

实际接线时确认蓝牙模块 TX/RX 与 MCU RX/TX 交叉关系。

USART1 用途：

- 蓝牙无线调试
- PID 参数修改
- 状态读取
- 日志输出
- 软件命令行

---

## 10.8 按键与蜂鸣器

| Pin | 网络 | 功能 |
|---|---|---|
| PC13 | KEY1 | Button |
| PB5 | KEY2 | Button |
| PA11 | KEY3 | Button |
| PA12 | KEY4 | Button |
| PA8 | BUZZER | Buzzer GPIO |

PA11 / PA12 不再使用 USB，因此可以作为普通 GPIO。

---

## 10.9 DRV8701 Fault

| Pin | 网络 |
|---|---|
| PB4 | NFAULT1 |
| PB3 | NFAULT2 |

初始化时关闭 JTAG，保留 SWD。

---

## 10.10 调试与启动

| Pin | 功能 |
|---|---|
| PA13 | SWDIO |
| PA14 | SWCLK |
| NRST | Reset |
| BOOT0 | 10 kΩ 默认下拉，可手动拉高 |
| PB2 / BOOT1 | 默认下拉 |

PA15 当前未使用，可保留为备用 GPIO。

---

# 11. 时钟系统

主控使用：

- 8 MHz HSE 晶振
- 两颗负载电容
- 无 32.768 kHz LSE

原因：

当前系统不要求：

- RTC 掉电走时
- 超低功耗 standby RTC

8 MHz HSE 经 PLL 可以提供系统运行时钟。

PCB 布局要求：

- 晶振靠近 OSC_IN / OSC_OUT
- 不需要差分走线
- 两根晶振线短且干净
- 避开 DC/DC SW 节点、MOS Gate、电机输出
- 尽量不打过孔

---

# 12. 人机交互

板载人机由：

```text
OLED
EC11
4 × Key
Buzzer
```

组成。

建议 UI 页面：

### 首页

```text
VHV
VMT Current
Total Power
5V Current
Control Mode
Fault Status
```

### Motor 页面

```text
Motor1 Speed
Motor1 PWM
Motor1 Direction
Motor2 Speed
Motor2 PWM
Motor2 Direction
```

### PID 页面

```text
Kp
Ki
Kd
Target Speed
```

### Debug 页面

```text
INA Status
NRF Status
Bluetooth Status
nFAULT1
nFAULT2
Encoder Count
```

---

# 13. 软件总体架构建议

建议使用轻量级裸机状态机，不强制引入 RTOS。

任务可按不同周期运行。

## 高频任务：1 kHz 左右

```text
Encoder read
Speed calculation
PID update
PWM update
Fault emergency check
```

采用定时器中断驱动。

## 中速任务：20~100 Hz

```text
INA3221 measurement
Power calculation
Fault state processing
Communication state update
```

## 低速任务：5~20 Hz

```text
OLED refresh
Key scan
EC11 UI
Status page update
```

## 异步任务

```text
UART RX
SPI NRF packet
nFAULT EXTI
```

OLED 刷屏避免长时间阻塞高速控制环。

---

# 14. 建议的软件状态机

```text
POWER_ON
   │
   ▼
SELF_TEST
   │
   ▼
MONITOR
   │
   ├──── External Control
   │        │
   │        ▼
   │   EXT_MONITOR
   │
   └──── Board Control
            │
            ▼
        LOCAL_IDLE
            │
            ▼
        LOCAL_RUN
            │
            ├── Fault → FAULT
            │
            └── Stop  → LOCAL_IDLE
```

FAULT 状态建议：

```text
PWM = 0
记录 nFAULT
记录 INA3221 数据
蜂鸣器报警
OLED 显示故障原因
UART/NRF 上报
```

---

# 15. 软件开发与测试流程

## 阶段 0：上电前检查

不要接电机。

检查：

- VHV 对地阻值
- 5V 对地阻值
- 3V3 对地阻值
- 3V3_SENSOR 对地阻值
- 两路 H 桥是否存在明显短路
- MOS 方向
- Rsense 焊接
- INA3221 shunt 焊接
- nSLEEP 默认状态

---

# 阶段 1：STM32 最小系统

只验证：

```text
3.3V
NRST
8MHz HSE
SWD
```

完成：

1. ST-Link 连接
2. 下载 Blink
3. 验证 HSE + PLL
4. 检查系统时钟
5. 验证复位
6. 验证 BOOT0

通过标准：

- 可以稳定烧录
- 多次复位均正常启动
- HSE 不丢振

---

# 阶段 2：基础 GPIO / HMI

依次测试：

1. KEY1~KEY4
2. EC11 A/B
3. EC11 Push
4. Buzzer

软件先采用简单轮询，确认硬件后再加入：

- 消抖
- 长按
- 双击
- 菜单逻辑

---

# 阶段 3：OLED

测试 I2C1 Remap：

```text
PB8 → SCL
PB9 → SDA
```

步骤：

1. I2C Scan
2. OLED Init
3. 显示固定字符串
4. 数值刷新
5. 连续运行压力测试

重点确认：

- Remap 是否生效
- I²C 上拉
- 刷屏是否影响实时任务

---

# 阶段 4：INA3221

I2C2：

```text
PB10 → SCL
PB11 → SDA
```

依次验证：

1. Device ID / 寄存器读取
2. VHV 电压
3. VMT 电压
4. 5V 电压
5. 三路 shunt voltage
6. 电流计算
7. 功率计算

先在无电机状态标定零点。

再使用已知负载验证误差。

建议软件保留：

```text
CurrentOffset[]
CurrentGain[]
```

便于后期标定。

---

# 阶段 5：nFAULT

初始化：

```text
关闭 JTAG
保留 SWD
PB3/PB4 → GPIO Input
```

测试：

- 正常状态高电平
- 驱动异常时拉低
- EXTI 是否响应
- OLED 是否显示
- UART 是否记录

软件中加入 Fault Latch。

---

# 阶段 6：74LVC157 控制源切换

先不接电机。

分别验证：

```text
SEL = PIN
```

外部接口变化可以传递到：

```text
EN_1_IN
PH_1_IN
EN_2_IN
PH_2_IN
```

然后验证：

```text
SEL = BRD
```

F103 输出能够传递到相同后级。

使用示波器确认：

- PWM 波形没有明显畸变
- SEL 切换正确
- 两套输入之间不存在争用

---

# 阶段 7：电机开环

仅接一个电机。

步骤：

1. PH 固定
2. PWM 10%
3. PWM 20%
4. PWM 30%
5. 检查方向
6. 更换 PH
7. 检查反转

同时观察：

- VHV
- VMT Current
- nFAULT
- MOS 温度
- DRV8701 温度

第一阶段不要直接满占空比。

---

# 阶段 8：编码器

Motor1：

```text
TIM3 Encoder Mode
PA6 / PA7
```

Motor2：

```text
TIM4 Encoder Mode
PB6 / PB7
```

验证：

1. 手动转动电机
2. 检查计数方向
3. 检查 CPR
4. 计算 RPM
5. 正反转一致性

软件统一约定：

```text
正转 RPM > 0
反转 RPM < 0
```

---

# 阶段 9：速度 PID

先单电机。

推荐顺序：

```text
Ki = 0
Kd = 0
只调 Kp

→ 加 Ki 消除静差
→ 最后视情况加 Kd
```

第一版控制周期建议：

```text
1 ms ~ 5 ms
```

根据编码器 CPR 和电机动态再调整。

测试：

- 低速
- 中速
- 高速
- 阶跃目标
- 外部负载扰动
- 正反转

---

# 阶段 10：双电机闭环

在单路稳定后再开启第二路。

验证：

- TIM2 双 PWM
- TIM3 + TIM4 同时计数
- 双 PID
- INA3221
- OLED
- UART

观察 CPU 占用和控制周期抖动。

---

# 阶段 11：蓝牙调试

USART1 建议实现简单 ASCII 命令层，例如：

```text
motor 1 speed 500
motor 2 speed -300

pid 1 kp 1.20
pid 1 ki 0.05

read power
read fault
stop
```

优点：

- 修改 PID 不需要重新烧程序
- 可以做无线日志
- 可以在手机/电脑进行快速调试

后续可增加参数写 Flash。

---

# 阶段 12：NRF24L01

SPI2：

```text
PB13 SCK
PB14 MISO
PB15 MOSI
PB12 CSN
PB0  CE
```

开发顺序：

1. SPI Read/Write
2. 读取 NRF 寄存器
3. 单向接收
4. 遥控器通信
5. 丢包检测
6. Fail-safe

建议 Fail-safe：

```text
超过设定时间未收到遥控数据
→ PWM = 0
```

---

# 阶段 13：整板功能整合

最终同时运行：

```text
双 PID
INA3221
OLED
EC11 / Keys
Bluetooth
NRF
nFAULT
Buzzer
```

重点观察：

- 是否出现 I²C 卡死
- OLED 是否影响控制环
- NRF SPI 是否造成延迟
- UART 大量数据是否影响主循环
- nFAULT 是否误触发

---

# 阶段 14：故障注入

建议主动测试：

### 通信故障

- 拔 NRF
- 断蓝牙
- I²C 设备不响应

### 控制故障

- 编码器断线
- 编码器 A/B 单路断开

### 驱动故障

- 电机堵转
- 短时高负载
- nFAULT 触发

### 电源故障

- PD 插拔
- 电池插拔
- 低电压
- 负载突变

软件应保证：

```text
任何通信异常都不会导致电机持续失控。
```

---

# 阶段 15：压力与可靠性测试

最终至少测试：

### 30 min 空载运行

观察：

- MOS 温度
- DRV8701 温度
- RT7272 温度
- MCU 稳定性

### 30 min 典型负载

记录：

```text
VHV
Motor Current
PWM
RPM
5V Current
Fault Count
```

### 连续启停

```text
0 → 目标转速 → 0
```

至少数百次。

### 正反转

禁止直接满 PWM 反向。

推荐：

```text
减速至 0
等待
切 PH
重新升速
```

---

# 16. 软件开发阶段优先级

## P0：必须先完成

- STM32 最小系统
- HSE
- SWD
- GPIO
- OLED
- INA3221
- nFAULT
- PWM
- Encoder

## P1：核心功能

- 单路 PID
- 双路 PID
- 功率监控 UI
- Fault 状态机
- 74LVC157 本地控制验证

## P2：调试体验

- 蓝牙 UART
- PID 在线调参
- 参数保存
- EC11 UI
- Buzzer

## P3：扩展功能

- NRF24L01
- 无线遥控
- Telemetry
- 遥控 Fail-safe

---

# 17. 当前硬件关键检查点

软件开发开始前，建议确认以下硬件状态：

- [ ] 3V3 稳定
- [ ] 5V 稳定
- [ ] 3V3_SENSOR 稳定
- [ ] HSE 8 MHz 正常起振
- [ ] SWD 正常
- [ ] PB3/PB4 可在关闭 JTAG 后读取
- [ ] I2C1 Remap 正确
- [ ] I2C2 正确
- [ ] NRF SPI2 无引脚冲突
- [ ] TIM2 PWM 正常
- [ ] TIM3 Encoder 正常
- [ ] TIM4 Encoder 正常
- [ ] 74LVC157 SEL 逻辑正确
- [ ] nSLEEP 硬件开关可靠
- [ ] nFAULT 上拉正常
- [ ] INA3221 三路方向正确
- [ ] INA3221 Kelvin 采样正确
- [ ] DRV8701 Rsense 连接正确
- [ ] MOS 方向正确
- [ ] PD / BAT 输入选择逻辑正确

---

# 18. 当前主要 IC

| 功能 | 器件 |
|---|---|
| 板载 MCU | STM32F103C8T6 |
| Motor Driver | DRV8701E ×2 |
| Power Monitor | INA3221 |
| Control MUX | SN74LVC157 |
| 5V Buck | RT7272B |
| 3.3V Buck | RT7272B |
| Low-noise LDO | TLV75533 |
| PD Sink | CH224A |
| RF Extension | NRF24L01 |
| Bluetooth | UART Bluetooth Module |

---

# 19. 当前版本的设计特点

这块板的核心特色可以概括为四点：

### 1. 驱动与控制解耦

DRV8701 功率级独立存在，既可以接受外部主控，也可以接受板载 F103。

### 2. 板载 MCU 不绑定系统主控

F103 可以只做 Monitor，也可以临时升级为完整的小型电机控制器。

因此板卡可以覆盖：

```text
电驱模块
调试平台
独立小车控制器
无线遥控接收节点
电源监控节点
```

### 3. 功率路径具备可观测性

INA3221 同时监测：

- 整板高压总线
- 电机支路
- 5V 支路

软件能够直接建立整板功率画像。

### 4. 调试接口完整

板载拥有：

- SWD
- Bluetooth UART
- NRF SPI
- OLED
- EC11
- Keys
- Buzzer

非常适合后续快速调参和故障定位。

---

# 20. 下一阶段目标

当前硬件阶段已经基本结束。

接下来开发重点应由：

> “原理图是否完整”

转向：

> **“如何建立可靠的软件分层、调试链路和故障处理机制。”**

建议第一周的软件目标只完成：

```text
STM32 Bring-up
↓
OLED
↓
INA3221
↓
nFAULT
↓
PWM
↓
Encoder
↓
单路电机
```

第一路完整跑通以后，再增加：

```text
双路 PID
→ 蓝牙调参
→ NRF
→ 系统联调
```

这种顺序能够将硬件问题、驱动问题、控制问题和通信问题分层定位，避免一开始同时调试整个系统。
