# D — Issue #4 第一阶段独立验证

基线 7237b98406807b086c062ca450d7bf75fdbc9290；正式导入基线 5310bd8f60cfd6d8ac84d63c9d008ca4b14f92d4。生产源码未改。只向 chat/integration-v1.7 提 PR；不自合并、不关闭 Issue。

## 已执行的证据
- GitHub 固定基线实际源码：vehicle_control.c blob 61189a99150917474fc675c01918aaf3db6fb463；Rocker.c blob 7a41443bcdd2793e09acdfa557edab4cde8c7f68。隔离宿主复制源码后用 git hash-object 与远端 blob 核对一致。
- 实际 C 编译及执行：cc -std=c99 -Wall -Wextra -Werror -I inc src/vehicle_control.c src/Rocker.c baseline.c -o baseline && ./baseline。隔离 inc 为根据正式头文件摘取的最小类型、常量和 HAL 声明；提交的 run.py 则使用正式头和最小 HAL/ADC stub，尚未在完整 checkout 重跑该包装器。
- stdout: KNOWN GAP S01/S02: v1.6 automatically acquires REMOTE on one neutral packet; KNOWN GAP S07: neutral then throttle resumes after timeout without ARM; KNOWN GAP S12: raising limit while driving accepted at target layer; BASELINE checks=66528 failures=0 (targets only, no physical PWM). 退出码 0。
- 负向控制：仅临时复制的 vehicle_control.c 把解码正向乘数 200 改成 201，重新编译运行同一个 harness，66528 checks / 195 failures / exit 1。未改变仓库生产源码。
- 通过 GitHub 读取固定源码执行静态匹配：D0–D3/地址/时效宏一致；车端 D4/5字段、手持4字段；手持 Rocker 字节顺序一致。发现旧面板直接电机调用、UART DRIVE/M1/M2 HELP、按通道故障停机、回中自动接管。此为源码检查，不是通信全链路或真实 PWM 验证。
- 现有 tools/test_panel.py 已核对：gestures/knob_and_ownership/sound_and_fault 含旧单轮/自动接管/单路故障断言；不能作为 Rev.2 通过条件。原脚本保留，不擅自改变其旧回归定义。

## 新增及未完成
- tests/d/baseline.c + run.py：车/手持真实源文件编译、65536 双轴字节对穷举、121 摇杆档位组合、121 混控组合、超时和 tick 回绕、静态所有权扫描与负向控制。包装器/扫描器自检尚未在完整 checkout 执行。
- tests/d/data_contract.c：数据实际接口测试函数（S14/S22/S23/S25 部分），需实际 B 生产对象、真实初始化及外设 stub 链接；目前未链接、未运行。Flash 断电/估计窗口/INA 故障注入尚未实现。
- tests/d/axf.py：17 个场景的可执行子检查，实际 ARM AXF + 原低层模拟方法；新代码尚未合入、仓库没有编译产物，未运行。需要核对新符号、ABI、真实 Keil 链接地址和外设 stub；缺失初始化/符号不能 PASS。未实现全部 32 项自动化子路径，矩阵逐项列出缺口。
- docs/verification/v17-matrix.md：32/32 场景追踪及台架记录要求。不是 32/32 已执行或通过。
- 无本机 Keil/实物；历史正式基线的双端重建为 docs/DEVELOPMENT.md 的既有证据，不算本次执行。没有声称 AXF、真实 PWM 波形、物理停机、Flash 电气掉电验证成功。

命令：python tests/d/run.py baseline（冻结源）；python tests/d/run.py audit（集成源，发现项返回 1）；python tests/d/run.py selftest；python tests/d/axf.py <vehicle.axf> --enum-width 4（或真实 ABI 的 1）；原版 python tools/test_panel.py Objects/DRV8701_F103.axf。均从对应 README 指定目录运行。需要实际硬件/编译器的测试按矩阵记录。

## 给总控的明确后续接口需求
冻结公共头不改。建议 A/B 提供只在 tests/d 或各自测试构建中可链接的外设注入 seam（不进入生产构建）：A 两路提交间的 fault injection / 独立 1ms 安全节拍入口；B Flash 读/擦/半字写 stub + 重启 init、真实编码器计数/采样时钟注入；C 可注入 UI 事件/队列及手持接收原始帧。不能用重写状态机的假实现替代。总控先合入实际实现，再逐个运行/复核 S01–S32，全部 MUST 有证据后才考虑发布。
