# 全部常用功能、界面和参数字典

本手册对应 v1.9.1-dev 默认启用标定向导的配置；所有百分数除明确注明外都是占空比或归一化量。有效保存参数优先于编译默认值。

## 车端五页

| 页面 | 字段及作用 | 如何操作 |
| --- | --- | --- |
| CAR 1/5 | L:M1/R:M2 为逻辑轮和实际接口；有符号 PWM 为实际输出；LIM 为最大 PWM；底部 VMT 的 V/A/W 为供电电压、支路电流及估算电功率 | K3 选 LIM，EC11 旋转/短按编辑，短按应用 |
| MOTOR 2/5 | 两轮实际 PWM、RPM、ENC 状态；WHEEL CAL 为可选标定；ENC INFO 为只读编码器详情 | K3 切换焦点，EC11 进入 |
| PWM 3/5 | 左右实际输出的时间历史；显示窗口 1/2/5/10 s，默认 2 s；纵轴 ±50% | K3 选窗口，旋转修改，短按确认 |
| POWER 4/5 | 5V、VHV、VMT 三路 V/A/W；星号表示电流及功率未经实物标定；-- 是无效/过期 | 只读，翻页退出 |
| LINK 5/5 | RF READY 为模块就绪；RF AGE 是合法上行包年龄；CTRL AGE 是接受控制帧年龄；CTRL 为模式；FAULT 为物理驱动故障 | K3 切 SYSTEM / FLT CLEAR / UNLOCK，EC11 进入 |

`ENC INFO`：编码器通道、累计计数、符号、CPR、RPM。ENC N/A 无有效标定，ENC WAIT 等样本，ENC STALE 过期，ENC OK 有效；--RPM 不代表 0。静止且采样有效时才显示 0RPM。

`SYSTEM`：版本、RST 复位来源、WD 看门狗状态、CFG 配置版本、DIRTY/SAVED、LOCK 十六进制锁定掩码。它用于诊断，不是驾驶授权。

## 车端设置

停车并回中，长按 K3，看到 PAUSE RC FOR SETUP?，短按 EC11 确认。菜单按 K1/K2 选择，短按 EC11 进入，长按返回。手持端可离线。

| 项 | 用途 | 范围/行为 |
| --- | --- | --- |
| CONTROL LIMIT | 最大遥控 PWM | 0～50%，默认30%，步长2.5个百分点；0 停车，提高需停车回中 |
| WHEEL CAL | 识别左右轮接口与前进方向，后续可选编码器标定 | 不标定也能按默认或保存映射驾驶 |
| ENC INFO | 只读检查实际计数与测速配置 | 不写参数 |
| SAVE | 将当前整组车端 RAM 参数写入 Flash | 停车后确认；失败保留旧有效记录 |
| SYSTEM | 查看版本、复位和锁定状态 | 只读诊断 |

ACTIVE 是当前生效值，DRAFT 是编辑草稿，DIRTY/UNSAVED 是 RAM 已改变未保存。CHANGED / RELOAD 表示配置版本变化，需重新进入。普通退出编辑不应用未确认的草稿。

## 车轮和编码器标定

1. 停稳并架空两轮，留出转动空间，选择 MOTOR → WHEEL CAL 或设置同名项。
2. LIFT BOTH WHEELS 确认后，EXPECTED LEFT FWD：EC11 启动一次最多 500ms、目标 10% PWM 的单轮测试。等待停稳再确认。
3. ACTUAL WHEEL? 选择 LEFT / RIGHT / NONE / BOTH / UNSURE；ACTUAL DIRECTION? 选择 FORWARD / REVERSE / UNSURE。前进方向指车轮使整车朝车头运动。左右接反或反向时向导修正候选配置并要求复测。
4. 同样验证右轮。WHEEL MAP 选择 ENCODER CAL（SKIP ENCODERS 不生成新测速参数）。
5. 选择手转圈数 N=1～10（默认5）。开始后只沿前进方向手转指定轮准确 N 圈，停稳，确认；依次左右轮。通道必须唯一且不同，两路同时变动、无计数或超范围会被拒绝。
6. CAL REVIEW 核对结果，APPLY COMPLETE MAP 应用，SAVE TO FLASH 保存或 LATER 暂留 RAM；CAL DONE 后可正常回中驾驶。

CPR = round(|计数增量| / 圈数)。CPR 是轮端每圈计数，包含编码器倍率和机械传动影响，不应直接填电机轴标称线数。转速 RPM = 有符号计数差 × 60000 / (CPR × 时间毫秒)。测速仅观测，无速度 PI/PID 闭环。

## 手持端三个常驻页面与诊断

| 页 | 字段 |
| --- | --- |
| DRIVE 1/3 | THR 油门、STR 转向、LIM 车端上限、车端回报状态及本地输入/发送状态；正油门前进，转向 R 右/L 左 |
| CAR 2/3 | 两轮实际 PWM、有效 RPM，5V/VHV/VMT 三路 V/A/W；过期显示 --，超范围 OVR |
| LINK 3/3 | 最近最多100次发送的 ACK 比例与样本数、发送频率、模块状态、STATE AGE、车端 CTRL AGE、本机 ADC AGE |
| RADIO V3 | LINK 页长按 K1；MAX_RT 重试耗尽、发送超时、寄存器异常、恢复次数、协议拒收、RST、WD 及喂狗计数 |

ACK 是 NRF 硬件传输确认，不是已经执行油门的证明；STATE 是应用回传；CTRL AGE 才表示车端接受驾驶指令的时间。任何仪表过期不自动发 STOP。

## 手持设置七项

两键同时长按约1.2s进入/退出，开始组合操作即暂停；短按 K1/K2 选择或减/加，长按 K1 确认。

| 菜单项 | 含义 | 操作与参数 |
| --- | --- | --- |
| STICK CAL | 识别两个 ADC 轴、正负、中位、端点 | 8步；真实回中及四方向极限，每步稳定约0.5s；应用后长按保存 |
| DEAD ZONE | 中位附近忽略微小变化，减轻漂移 | 两轴各自保留数值，但菜单同步增减，每次1个百分点；0～15%，默认 PA3 7.5%、PA5 5% |
| RESPONSE | 摇杆响应曲线 | LINEAR 线性，SOFT 柔和；SOFT 减少小杆量输出，不改变满杆极限 |
| RC LIMIT | 远程修改车端 PWM 上限 | 0～50%，每次2.5个百分点；要求车端回报待机且无锁等条件；应用后按提示保存到车端 |
| LINK INFO | 返回 LINK 监看 | 不修改配置，回中后驾驶 |
| SAVE HANDSET | 保存遥控器自身参数 | 本机 Flash，不等于保存车端 |
| DEFAULTS | 恢复遥控器默认值 | 先确认应用到 RAM，再保存才替换旧记录 |

摇杆默认 ADC 范围 0～4095；PA3 中位2000，PA5 中位2050；默认转向 PA3，油门 PA5，方向均+1。实际标定覆盖默认。关车端也能做 STICK CAL。出现 HANDSET SAVED 为手持保存成功；SAVED ON CAR 为车端保存成功。NEED CAR STANDBY 表示远程改限幅条件不满足。设置期间正常驾驶暂停，退出需回中。

## 工程参数（不是普通用户菜单）

| 参数 | 当前值/意义 |
| --- | --- |
| PWM 时基 | 20 kHz |
| 斜坡 | 每10 ms 最多10‰ |
| 换向死区 | 100 ms，先归零后换方向 |
| 车端死区 | 40‰ |
| 有效控制期限 | 500 ms，普通失联不锁定 |
| ADC 样本年龄 | ≤75 ms |
| 车端前台超时 | >50 ms 且允许输出时 OVERRUN |
| UI/PWR | 100 ms 周期，分块处理 |
| STATE/WHEELS/POWER 时效 | 250/350/1000 ms；POWER 另计源样本年龄 |
| 电流采样 | 三路各10 mΩ 假设，未经实物校准 |
| APP_ENABLE_CALIBRATION_WIZARD | 默认1，0隐藏两端标定入口，不阻断普通驾驶 |
| Flash 参数页 | 两端各 0x0800F800 / 0x0800FC00，各1KiB；保留参数时不整片擦除 |

## 状态与恢复

CENTER / RC LOST：回中再驾驶；LIMIT 0：恢复正限幅并回中；SETUP/CAL：结束操作再回中；STALE/NO STATE：仅说明监看回包缺失；ADC ERROR：检查本机采样；FAULT：处理实际故障后 FLT CLEAR 再 UNLOCK；STOP LOCK：释放急停后 K3 长按、EC11 长按确认解锁；OVERRUN：排查阻塞再重启。LOCK 0001=K4、0002=远程/串口急停、0004=驱动故障、0010=调度超时、0020=配置错误，可叠加。WD FAIL 独立报告。STOP CONFIRMED 是有效停车确认，LAST STATE LOCKED 是旧回报。

## 调试串口

USART1 115200，回车/换行。VER? 查询版本/PROTO3；STATUS? / CAR? / ENC? 查车况与计数；PARAM? 查映射和 CPR；PWR? 查三路读数及原始分流电压；NRF? 查无线/控制年龄、频率、接收拒绝、SPI_ERR/MAX_RT/REINIT；DIAG? 查 MAX_MS/OVERRUNS/WATCHDOG/RESET_CSR；FAULT? 查活动/锁存；LIMIT n（千分比0～500，例如300=30%）；SAVE 保存；STOP/ESTOP 明确急停；HELP/? 查看命令。RESULT 0 成功，其余结果见原说明。

依据：[车端面板](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/面板与故障说明.md) · [手持菜单源码](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Src/Menu.c) · [车端参数](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Config/Inc/app_config.h) · [摇杆算法](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Src/stick_math.c) · [遥控映射](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/遥控映射.md)。
