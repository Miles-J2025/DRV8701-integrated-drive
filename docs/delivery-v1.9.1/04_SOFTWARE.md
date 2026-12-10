# 软件设计：从用户输入到实际输出，再到反馈与配置

本章按 v1.9.1-dev 实际实现描述。课程设计早期提出的 PID 目标不等于已实现功能：本版为双轮差速 PWM 开环控制，编码器只用于测速监看。无线控制、遥测、配置保存各自承担不同职责；正常驾驶无需 ARM、Session 授权或标定完成。

## 1. 系统总体数据流（图 S01）

```mermaid
flowchart LR
 subgraph H["手持端 STM32F103"]
  ADC["两轴摇杆 ADC + DMA"] --> N["归一化 / 轴映射 / 死区 / 响应"]
  N --> TX["DRIVE 或 PAUSE"]
  K["双键 / 设置 / 标定"] --> N
  K --> Q["限幅 / 保存 / 明确 STOP"]
  RX["遥测解析 / 独立时效"] --> OLEDH["手持 OLED"]
  HP["本机双页 Flash"] --> N
 end
 TX --> RF["NRF24L01 V3 上行"]
 Q --> RF
 subgraph C["车端 STM32F103"]
  IN["接收 / 校验 / 去重 / 时效"] --> VC["等待中位 / 差速控制"]
  VC --> MC["限幅 / 斜坡 / 换向"]
  MC --> PWM["TIM2 PWM + GPIO PH"]
  ENC["TIM3/TIM4 AB 计数"] --> SPEED["RPM 计算"]
  INA["INA3221 I2C2"] --> PWR["V / I / P 快照"]
  SPEED --> SNAP["独立车况快照"]
  PWR --> SNAP
  MC --> SNAP
  SNAP --> OLEDC["车端 OLED"]
  SNAP --> RSP["STATE / WHEELS / POWER"]
  UI["EC11 / 本地菜单 / 标定"] --> CP["配置 RAM / 双页 Flash"]
  CP --> VC
  FLT["nFAULT / K4 / 控制超时"] --> VC
 end
 RF --> IN
 PWM --> DRIVE["DRV8701E / MOS H桥 / 左右轮"]
 DRIVE -.编码器反馈.-> ENC
 RSP --> RETURN["NRF24L01 下行"]
 RETURN --> RX
```

控制闭合的是“操作指令→执行”；测速仅形成观测链，没有把 RPM 送入 PI/PID 计算目标 PWM。回传无效也不阻塞上行驾驶。

## 2. 分层与源码索引

| 层 | 车端实际文件 | 职责 |
| --- | --- | --- |
| 启动及 HAL | [Core/Src/main.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Core/Src/main.c) | 时钟、外设初始化、主循环 |
| BSP | [BSP](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/BSP) | PWM、编码器、输入、蜂鸣器、故障引脚 |
| 外设驱动 | [Devices](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Devices) | NRF、INA3221、SSD1306 |
| 业务控制 | [vehicle_control.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Services/Src/vehicle_control.c)、[motor_control.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Services/Src/motor_control.c) | 控制帧接受、混控、输出时序、测速 |
| 采集通信 | [power_monitor.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Services/Src/power_monitor.c)、[communication.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Services/Src/communication.c) | 功率快照、V3、UART 命令、遥测 |
| 参数标定 | [parameters.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Services/Src/parameters.c)、[wheel_calibration.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Services/Src/wheel_calibration.c) | 候选配置、验证、提交、保存 |
| 应用 | [app.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/App/Src/app.c)、[panel.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/App/Src/panel.c)、[ui.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/App/Src/ui.c) | 周期调度、菜单、显示、诊断 |

手持端 [Core/Src](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Src)：main/adc/dma/gpio/tim 为基础，Rocker 为采样，stick_math 为输入换算，Key 为按键，NRF24L01 为无线，Menu 为应用主循环和配置，Dashboard/OLED 为显示，handset_parameters 为 Flash。共享 [协议编解码](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Shared/car_protocol_v2.c) 文件名仍 v2，实际 CP_VERSION=3。

## 3. 车端初始化与周期调度（图 S02）

```mermaid
flowchart TD
 A["上电：HAL / 时钟 / GPIO / TIM / I2C / SPI / UART"] --> B["BSP 电机、编码器、按键初始化"]
 B --> C["读取配置 / 故障 / 电机与整车控制 / 标定"]
 C --> D["功率、通信、面板、OLED 初始化"]
 D --> E["输出归零 / 启动看门狗 / 记录时间"]
 E --> F{"主循环 App_Run"}
 F --> G["每10ms：故障 → 通信 → 面板 → 标定 → 整车 → 电机"]
 F --> H["每100ms：启动功率采样、构建 OLED 帧"]
 F --> I["每轮：无线服务 / 显示分块 / 功率分步 / 喂狗"]
 G --> F
 H --> F
 I --> F
 E --> J["独立1ms节拍：按键、编码器、失联、测试脉冲、超时"]
 J --> K["K4 / nFAULT / 有效控制过期时停止输出"]
```

| 时间 | 工作 |
| --- | --- |
| 硬件 PWM | 20 kHz；不靠主循环逐个翻转引脚 |
| SysTick 1 ms | 按键消抖、编码器计数更新、控制期限、校准脉冲、K4 独立检查 |
| 10 ms | 故障/无线 FIFO/面板/标定/混控/电机任务；前台允许输出时 >50ms 超时仍有 OVERRUN 机制 |
| 100 ms | 功率采样启动、OLED 帧构建、约100ms测速窗口 |
| 主循环每轮 | Communication_Poll、Ui_Service、PowerMonitor_Service、IWDG 服务 |
| 看门狗 | 标称约1s；车端需前台工作和独立节拍正常推进，真实 LSI 周期待测 |

显示 128×64，一帧 1024B，拆成页传输以避免长时间阻塞。功率任务将三路读取拆成有限步骤，完成后发布整组数据。调度值来自源码，非实物时间测量。

## 4. 手持端输入、标定与发送（图 S03）

```mermaid
flowchart TD
 A["ADC1 + DMA：PA3、PA5 两轴"] --> B{"完成且有效 / 样本年龄≤75ms?"}
 B -- 否 --> P["PAUSE / ADC ERROR / 需要真实回中"]
 B -- 是 --> N["按 min / center / max 归一化到 ±1000"]
 N --> D["映射油门/转向轴与符号"]
 D --> Z["死区 / 线性或柔和响应"]
 Z --> C{"设置、明确急停或等待回中?"}
 C -- 设置或未回中 --> P
 C -- 正常且满足中位条件 --> T["DRIVE：T、S、样本年龄"]
 C -- 明确急停 --> STOP["STOP 请求"]
 P --> R["每20ms 选择当前帧，非阻塞发射"]
 T --> R
 STOP --> R
 R --> RX["完成处理 / 恢复接收 / 遥测解析"]
 RX --> UI["显示分块：仅更新有效数据"]
 UI --> A
```

单轴先按中位两侧各自量程映射到 ±1000，再乘方向符号。死区外重新拉伸到满量程；SOFT 采用 (m + m³/1000000)/2（m为非负千分比），最后恢复符号。举例：死区处理后的 m=500，SOFT 约312‰，满杆仍1000‰。不是 PID 参数。标定使用实际稳定样本推导 min/center/max、轴序和方向，不写假标定。回传过期不阻止有效 DRIVE。

## 5. 车端控制、混控与状态恢复（图 S04）

```mermaid
flowchart TD
 A["接收 NRF 帧"] --> B{"帧类型及合法性"}
 B -- 明确 STOP --> X["归零并锁定：处理真实原因后本地解锁"]
 B -- PAUSE --> W["归零，等待中位"]
 B -- 设置请求 --> Q["检查停车/版本，独立配置处理"]
 B -- DRIVE --> C{"范围、ADC、序号、模式、故障、限幅有效?"}
 C -- 否 --> R["拒绝；不刷新有效控制期限"]
 C -- 是 --> D{"待机且非中位?"}
 D -- 是 --> R
 D -- 否 --> E["接受新帧，更新控制年龄"]
 E --> F["油门 T / 转向 S 混控"]
 F --> G["按比例归一化 / 限幅"]
 G --> H["左右电机映射 / 斜坡 / 换向死区"]
 H --> I["TIM2 PWM / PH"]
 R --> J{"有效控制已中断≥500ms?"}
 I --> J
 J -- 是 --> W
 J -- 否 --> A
 W --> A
 X --> K["排除原因，车端解锁后回中"]
 K --> W
```

令 Lr=T+S，Rr=T−S，peak=max(1000,|Lr|,|Rr|)。L/R=原始混控量×1000/peak，再乘限幅千分比/1000。车端先做40‰死区；目标与实际输出不同，实际还受斜坡、换向和故障限制。

| T,S | 30%上限下稳态逻辑目标 | 运动 |
| --- | --- | --- |
| 600,0 | 左18%，右18% | 前进 |
| 600,400 | 左30%，右6% | 向右 |
| 0,1000 | 左30%，右−30% | 原地右转 |
| −600,0 | 左−18%，右−18% | 后退 |

电机映射和极性最后决定物理接口及 PH。实际斜坡每10ms最多10‰；反向先把 PWM 降为0，保持原方向100ms零输出间隔，再切 DIR。普通失联回中即可恢复，明确急停和物理驱动故障仍需要处理。OVERRUN 不是遥测超时。外部硬件控制源不受本地 PWM 控制。

## 6. V3 无线协议与遥测（图 S05）

```mermaid
sequenceDiagram
 participant H as 手持
 participant C as 车端
 Note over H,C: 无 ARM 握手；正常驱动不依赖下行
 H->>C: 真实中位 DRIVE (boot,seq)
 C->>C: 接受中位 / 保持零
 C-->>H: STATE
 H->>C: 更新的 DRIVE T/S
 C->>C: 混控 / 输出 / 刷新控制期限
 C-->>H: WHEELS
 H->>C: 后续 DRIVE
 Note over H,C: 下行丢失时，控制仍继续
 H->>C: 后续 DRIVE
 C-->>H: POWER
 Note over C: 有效上行中断500ms则归零
 H->>C: 恢复后新的中位 DRIVE
 H->>C: 更新的 DRIVE
```

无线：NRF24L01，信道2、固定32字节、5字节地址、硬件2字节 CRC；上行 D7 52 43 33 A1，下行 D7 52 43 33 B2。启动标记和递增32位序号用于去重/重启，不是身份认证。每20ms手持取当前输入，车端10ms处理最多三帧 FIFO；STOP 优先，旧帧不能覆盖暂停或延长控制期限。回包队列保护间隔2个 HAL tick，10ms过期丢弃；统一恢复接收地址并用2ms SPI事务超时。真实 RF 时序还需实物证据。

| 帧类型 | 内容与用途 |
| --- | --- |
| 0x02 PAUSE / 0x10 DRIVE / 0x13 STOP | 普通暂停、有效油门转向、明确急停 |
| 0x14 LIMIT_SET / 0x15 LIMIT_SAVE | 远程改限幅及保存，按预期配置版本确认 |
| 0x81 STATE | 模式、停止原因、故障、限幅、配置版本、状态位、有效控制年龄 |
| 0x82 WHEELS | 左右实际 PWM、RPM 与有效位 |
| 0x83 POWER | 通道、电压、电流、源样本年龄与有效位 |
| 0x84 RESULT | 原请求类型、序号、结果、版本、限幅；仅配置及停止确认 |

正常回包 STATE/WHEELS/STATE/POWER，POWER 轮询 VMT/5V/VHV；理论间隔40/80/240ms（无丢包、满速输入）。显示分别250/350/1000ms时效，功率再计源样本年龄。硬件 ACK、应用回包、有效控制年龄各自记录。完整字段布局见 [PROTOCOL_V3](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Shared/PROTOCOL_V3.md)。

## 7. 反馈测量与显示（图 S06）

```mermaid
flowchart LR
 A["AB 编码器"] --> B["TIM3/TIM4 硬件计数"]
 B --> C["增量 / 轮向符号 / CPR / Δt"]
 C --> D["RPM + 有效位 / 时间戳"]
 E["三路分流与总线电压"] --> F["INA3221 I2C2 分步读取"]
 F --> G["I=ΔV/R；P=V×I"]
 G --> H["三路 V/A/W + 有效位 / 时间戳"]
 D --> J["独立数据快照"]
 H --> J
 K["实际 PWM / 故障 / 参数"] --> J
 J --> L["车端五页 OLED"]
 J --> M["V3 回传"]
 M --> N["手持三页 OLED"]
```

RPM = Δcount × sign × 60000/(CPR × Δms)，CPR=轮端每圈计数，100ms典型窗口；未标定、CPR=0、底层样本过期或窗口超250ms时显示无效。电流按10mΩ配置，未实物校准；功率以 mV×mA/1000 得 mW。六个寄存器完整成功后发布一组读数；超过500ms或采样错误使车端功率无效。UI 从快照构建帧，不直接写 PWM；无效与0严格区分。

## 8. 标定与参数生命周期（图 S07/S08）

```mermaid
flowchart TD
 A["停车 / 进入车轮标定"] --> B["架空 / 确认"]
 B --> C["左轮 10% 有界试转"]
 C --> D["确认归属与方向"]
 D --> E["右轮同样测试"]
 E --> F{"选择编码器标定?"}
 F -- 是 --> G["左轮手转N圈 / 识别通道符号CPR"]
 G --> H["右轮手转N圈 / 检查通道唯一"]
 F -- 跳过 --> I["核对候选映射"]
 H --> I
 I --> J["应用到 RAM"]
 J --> K{"保存?"}
 K -- 是 --> L["Flash 写入并读回"]
 K -- 稍后 --> M["保留 RAM / 旧 Flash"]
 L --> N["结束标定 / 回中驾驶"]
 M --> N
```

```mermaid
flowchart TD
 A["上电"] --> B["读 A/B 页记录，校验 magic / CRC / commit"]
 B --> C{"有有效记录?"}
 C -- 有 --> D["按序号选择最新"]
 C -- 无 --> E["有效旧格式迁移或默认值"]
 D --> F["当前 RAM 参数"]
 E --> F
 F --> G["菜单/标定候选 → 范围及结构校验"]
 G --> H["应用 RAM / DIRTY"]
 H --> I{"停车且用户请求 SAVE?"}
 I -- 否 --> F
 I -- 是 --> J["擦除非当前有效页"]
 J --> K["写记录体 / CRC / 读回"]
 K --> L["最后写提交标记 / 解码复核"]
 L -- 成功 --> M["新页成为有效页 / SAVED"]
 L -- 失败 --> N["保留旧有效页 / RAM dirty"]
 M --> F
 N --> F
```

两端各保留最后2KiB（0x0800F800/0x0800FC00），车端 DRV2，手持 HSP2。保存和应用有明确区别。车端与手持独立存储，不因按一端保存自动写另一端；远程车端保存需 RESULT 核对。车端保存的是轮向、编码器、限幅等；手持保存 ADC 端点、方向、死区、响应等。实际物理掉电耐久未单独确认。

## 9. 可见边界与演进理由

v1.8.x 将驾驶依附 ARM 和 STATE 时效，曾出现手持 251ms STATE 超时触发 STOP 的调试证据。V3 删除该耦合，并修复发送失败后接收地址恢复、回包调度、FIFO 启动标记混合、方向切换和 Flash 读回。详细历史见 [STATE_RETURN_FIX](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/STATE_RETURN_FIX.md)、[1.9.1迭代](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/ITERATION_1.9.1.md)。当前仍有真实故障、明确急停、输出限幅、500ms控制期限和看门狗等机制；不要把它描述为全无保护或工业安全认证。
