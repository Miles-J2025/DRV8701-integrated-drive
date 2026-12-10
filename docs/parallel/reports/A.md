# A 组控制核心交付报告

关联 Issue #1；共同基线 7237b98406807b086c062ca450d7bf75fdbc9290；PR #10，目标 chat/integration-v1.7。本报告不宣告完整验收通过。

## 实现
- 统一控制模式、permit、stop_reasons、epoch/context；显式 ARM、连续中位合法帧、失联和超期锁存、解锁回待机；旧独立运动命令不授权。
- 双路统一输出路径，逻辑混控后按运行时映射转换，限幅下降立即夹紧，换向停零等待，写入间重查故障；1ms 安全服务与 KEY4 独立于普通输入队列。启动输入服务提前到阻塞外设初始化之前。
- 校准由 A 管理，默认禁用试转，台架宏开启时 100 permille/500ms、单轮、次数与会话受限；候选与应用、保存、退出锁分离。编码器候选调用 B 接口。
- 旧四字节无线解码保留，严格 CLI 解析，遥测逻辑轮实际输出；A 调用 DataTick10ms；旧 MotorControl 运动接口关闭。
- 配置动作完成前再次检查 epoch，避免安全抢占后返回成功。

## 实际验证
远端 vehicle_control.c blob 7c95118a24c96b34ed8f152eab5f688d80d1972c 与宿主 git hash-object 一致；test_core_isolated.c blob 8953db761293b7f52da8a9b08f72002c22f83ef1 与实际宿主测试一致。环境 GCC 14.2.0，C99，-Wall -Wextra -Werror -pedantic。由于容器无法直接克隆私有仓库，控制核心从连接器原样转录，以手工重建的契约类型/配置头和模拟外设、B 接口隔离编译。HAL stub 与仓库测试桩一致。实际执行：
```sh
for mode in 0 1; do
  cc -std=c99 -Wall -Wextra -Werror -pedantic \
    -DAPP_V17_ENABLE_CAL_PULSE=$mode vehicle_control.c test_core.c -o test$mode
  for t in boot neutral mix reverse link fault key overrun stale save pulse; do
    ./test$mode $t
  done
done
```
两种配置各 11 项，22/22 PASS：boot、neutral、mix、reverse、link、fault（两次 PWM 写之间注入故障）、key、overrun、stale、save（保存时抢占）、pulse（关闭/开启和截止）。此结果仅证明隔离控制核心，不能代替正式头文件全量构建；app.c 后续提前启动安全服务的修改未纳入该宿主编译。

另提交 tests/a/run.sh 和 test_control.c（每种配置 14 项，包括真实 BSP 输入/故障、通信等组合逻辑）；未在本环境执行，不能宣称通过。建议集成环境先运行 sh tests/a/run.sh，再使用两份 Keil 工程独立重建。隔离测试在完整仓库可用正式头文件与 tests/a/stubs 编译 test_core_isolated.c + Services/Src/vehicle_control.c；该正式头文件编译组合尚未实际执行。

## 集成与风险
- B: V17_DataApply 必须是有界 RAM 原子事务，不得写 Flash 或访问阻塞外设；控制核心在 PRIMASK 临界区调用。B 的 DataTick10ms、保存与编码器算法需联调；保存期间 A 先撤权、置零，返回检查 epoch，Flash 本身的掉电一致性由 B 验证。
- C: 使用状态快照的 context，短按确认在释放后发起；UNLOCK/RESTORE_DEFAULTS 需要 EC 短击再长按，长按仍持有时调用。KEY4 不通过 UI 队列。试转前安全确认、复验、候选应用均由 A 控制。
- 40ms 超期、500ms 失联、500ms 台架试转和 100ms 换向为软件配置/模拟验证，不是实测制动时间。真实 SysTick、EXTI、PWM 寄存器、电机反向、实际负载、看门狗独立性和最坏中断屏蔽均未验证。SPI/OLED/INA/Flash 阻塞时序尤其需实测；旧无线帧无序号，不能提供强防重放保证。禁止以此草稿直接烧录进行带载运动。
- 完整 Rev.2 条款逐条与 S01–S32 验收未闭环；部分长文读取受返回长度限制。需要集成 Agent 按执行契约复核。
- 无新增正式生产 C 文件，不需要 A 的 Keil 注册改动；新增 tests/a 仅宿主。没有修改公共接口头、Keil 工程、B/C 独占源文件、main；不自合并、不关闭 Issue。
