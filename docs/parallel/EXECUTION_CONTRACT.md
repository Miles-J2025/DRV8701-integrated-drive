# v1.7 Rev.2 并行开发执行契约 v1
正式基线：5310bd8f60cfd6d8ac84d63c9d008ca4b14f92d4。唯一需求源：docs/plans/vehicle-logic-v1.7-rev2.md（MUST 优先）。本文件是总控对实施接口的冻结选择，不是已验证固件。公共 C 头：车载电驱_v1.6.0_Keil5/Config/Inc/vehicle_v17_contract.h。各子分支从包含本文件及头文件的同一提交出发；只向 chat/integration-v1.7 发 PR，不写 main，不自行合并。

## 1. 路径和独占写权限
C=车载电驱_v1.6.0_Keil5/；H=Handheld_F103/工程/。范围是相对于 C/H 的真实路径，禁止把原参考仓库路径当正式工程。
A 控制：C/Services/{Src,Inc}/{vehicle_control,motor_control,fault_manager,communication,新增 wheel_calibration 或 safety} 对应 .c/.h；C/App/{Src,Inc}/app.*；C/BSP/{Src,Inc}/bsp_{input,motor,fault}.*；C/Config/Inc/app_config.h, communication_config.h；必要安全 IRQ/看门狗修改限 C/Core 相关文件，记录理由。A 独占整个校准流程和运动授权。不得改 B/C 文件。
B 数据：C/Services/{Src,Inc}/{parameters,power_monitor,新增 encoder_calibration/encoder_estimator}.*；C/BSP/{Src,Inc}/bsp_encoder.*；C/Devices/{Src,Inc}/ina3221.*。B 独占配置及测速计算，不发运动请求，不写 PWM，不写 app_config.h；如需宏向 A/总控提交请求。
C UI+手持：C/App/{Src,Inc}/{panel,ui,新增 ui_*}.*；C/Devices/{Src,Inc}/ssd1306.*；H/Core/{Src,Inc}/{Menu,Dashboard,OLED,OLED_Data,Key}.*、H/Config/Inc/car_telemetry.h（兼容旧帧），必要 H/Core/Src/main.c 的应用调用；不修改 GPIO/ADC/无线底层，确有阻碍先报告。C 不拥有车端安全流程。
D 验证：C/tools/、仓库 tests/、docs/verification/；不改生产文件。不创建收费 CI/外部资源。
每组允许 docs/parallel/reports/{A,B,C,D}.md 与 tests/<对应小写组>/ 专属测试；不要修改他组目录。公共头、AGENTS.md、README.md、docs/DEVELOPMENT.md、两端 .uvprojx、linker/启动、车端 car_telemetry.h 由总控独占；新增 C 文件须列出相对路径、include 目录和工程组，供总控一次加入。若确需共享改动，在本组报告提出精确补丁而非越权。不得整树重格式化、重命名路径或删除历史资料。

## 2. 接口和时序
公共头的枚举、结构字段、函数、单位、逻辑索引固定；任何变更由总控统一提交再同步。可在各自私有头新增接口，不复制公共类型。无跨模块访问私有全局变量；各 getter 拷贝快照（前台），ISR 共享采用保存/恢复 PRIMASK 的短临界区，避免长关中断；不靠 volatile 解决多字段一致性。
A：V17_Request 是 UI/CLI 的统一前台请求入口；V17_GetControl 提供控制快照。context 是危险确认上下文代数，状态/步骤改变时失效，C 必须用对应页面进入确认时捕获的 context，清理旧队列/按键释放后再生成新确认；控制侧独立验证，不能只信 UI。UNLOCK 必须独立 EC 短按进入确认、释放后长按；KEY4 独立路径撤销许可、清目标、两路 PWM 零；V17_StopFromISR 不阻塞、不擦写、不绘制。BSP 输入去抖与高优先级 KEY4 路径须在 1ms tick 与 ISR 安全审查，不能被队列满吞掉。A 处理 nFAULT、校准硬截止、控制节拍超期。初始化安全输出先于应用初始化；保留 10ms 控制、1ms 安全节拍、100ms UI/电源；不让 OLED、INA、无线、CLI 超时破坏截止。需实测最坏延迟，不声称仅靠软件实现硬件急停。
A 按 Rev.2 状态迁移，唯一运动提交口；逻辑目标经过运行时映射、物理极性仅转换一次、全局限幅、斜坡/换向死区、最终检查后输出。任何故障锁存/许可失效优先。校准状态及候选只由 A 持有，单轮脉冲仅此流程；默认生产构建未经过台架确认时关闭试转使能（明确工程开关，台架版才开放建议 100‰/500ms 上限，不可续时）。ARM 200ms/5帧/75ms间隔与 3s 等待作为可验证初值；RC timeout 500ms；0限幅撤权；降限即时夹紧；升限仅停稳中位并撤权。首次旧配置未核实映射禁止 ARM，但允许安全校准流程；不得形成 CONFIG_INVALID 死锁。
B：V17_GetConfig 返回 active/generation/dirty/storage_valid；校验整个候选后一次替换；L/R motor、encoder 各唯一，符号 ±1，CPR 0=未标定，limit 0..500。轮向/编码器 verified 是 bitmask（L=1 R=2）。旧轮向 Flash 只迁移实际极性，不能伪造 verified；默认允许安全配置修复但不允驾驶。保存与应用分离，A 唯一授权 V17_DataSave，禁止运动/试转时写 Flash；核对实际 0x0800F800/FC00 页及 linker 保留，保留旧有效记录，提交标记最后写、CRC/序号回绕/读回校验。无法证明地址安全则不启用擦写，报告阻碍。V17_DataTick10ms 由 A 在前台每控制周期调用一次；B 是唯一消费 BspEncoder_Read/TakeDelta 的服务，A 删除 motor_control 中旧测速消费并通过 V17_GetEncoder 读逻辑轮 RPM；UI/校准读取 V17_EncoderRawCounts 非消耗物理计数。CPR 标定起止计数由 A 保存，B 的 V17_EncoderCandidate 计算候选并拒绝双通道/零增量/重复通道/非法范围；other_encoder=255 表示未分配。B 不修改候选其他字段。映射代数变化重置估计窗口；rpm_valid/valid/calibrated 为位掩码。未经核实的 INA3221 分流阻值只显示监测值，不作为保护。
C：只读上述快照并提交 V17_Request；不得调用 MotorControl_Run/CommandSigned、直接改参数/Flash、直接写 PWM。CAR/MOTOR/PWM/POWER/LINK 五页，五页和校准全部 128x64 单色（真实 1024B），无普通单轮调试；KEY1/2 翻页、KEY3 焦点/设置、EC11 编辑确认、KEY4 全局停止由 A 独立实现。实际双轮 PWM 为首页主视觉，紧凑 V/A/W；无效读数用 --，故障/未授权/锁存可见。所有菜单状态只属于界面，禁止第二套安全/校准 FSM；提示、焦点与候选来自服务快照。按键确认不得跨页/跨步骤，KEY4 不能被 UI 吞掉。真实帧缓冲预览须来自同一绘制逻辑或可验证等价实现，提供 PNG/PBM/HTML（任选有效格式）及压力数据。
无线：保留现有 4 字节帧 [steer,throttle,field,token] 和响应 [field,token,lo,hi]；车端 D0..D4，手持目前 D0..D3。A 保持 D0..D4 旧语义（运行时逻辑轮 PWM），控制合法性与遥测有效性分离；C 可兼容 D4，未知字段/无响应不阻塞发送、不将遥测当运动许可，发送周期维持基线目标，无法获取的 Rev.2 数据显示 --。不引入新协议版本、不新增远端 ARM/ESTOP。手持三页按 Rev.2 完成，不扩大范围。跨端改协议须总控批准。
D：按 Rev.2 S01..S32 建独立可执行测试，区分 host C 实现测试、静态、固件 AXF/Unicorn、台架。先基线测试并记录预期旧版不符合项；新接口可构造 fixtures/stubs 但不得以测试替代真实实现；待集成后再运行真实代码。禁止把静态扫描、数学模型、自写仿真宣称为真实固件/物理测试。无 ARM/Keil 时提供可重复命令及未运行状态。

## 3. 执行与合并
各组先读本契约、公共头、对应源码和项目书相关节，直接实际实现，不止写方案。不以无 Keil 为由停工；在可用环境运行宿主测试/编译/静态检查并记录具体输出。每组阶段提交只改授权文件，PR 指向 chat/integration-v1.7，正文写关联 Issue、基线 SHA、代码变化、验证命令/结果、未验证点、工程新文件、跨组需求。其他任务不等待本组 PR；用测试桩实现接口隔离，测试桩仅测试构建。不要自动合并或关闭 Issue；总控核查文件所有权、ABI、全路径安全及协议，再合并 A/B/C，最后 D 测试与回归；可在独立临时集成分支验证，正式 main 保持 v1.6，直到本机双端 Keil 干净重建与安全验收通过。所有软件成果不得直接上实车，先架空限流和独立断电手段。禁止伪造编译或台架证据。
