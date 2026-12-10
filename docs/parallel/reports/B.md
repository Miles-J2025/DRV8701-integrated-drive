# B — v1.7 参数、编码器与三路功率数据交付

- Issue #2；共同基线 `7237b98406807b086c062ca450d7bf75fdbc9290`；独占分支 `chat/v17-data`；PR 目标 `chat/integration-v1.7`。
- 经验证的生产源码/测试提交：`9bdf62c790e464ffcaee927802c5db2b5bdaad66`（本报告提交不改生产源码和测试）。
- 状态：B 模块宿主 C 实现测试通过；**未进行 Keil/ARM 链接、整车集成、真实 Flash 掉电或实物台架验证，不构成可烧录/上车的验收。**

## 实现

1. `Services/Src/parameters.c` 实现冻结公共接口：`V17_DataDefaults/GetConfig/DataApply/DataSave/DataTick10ms/GetEncoder/EncoderRawCounts/EncoderCandidate`。默认兼容 L/R 驱动宏，限幅 300‰，CPR/验证位为零。全候选校验限幅 0..500‰、驱动和编码器各自唯一、符号 ±1、验证位范围、已验证 CPR 非零。仅成功应用更新完整 active、generation 与 dirty，并使旧测速窗口失效。所有应用/保存均按契约由 A 在前台授权；旧 `Parameters_Set/Save/SaveWheelMask` 返回 HAL_ERROR，防止旧路径绕开新接口。旧 getter 暂保留以便阶段链接，不是 v1.7 数据源。
2. 双页记录使用明确的 14 个半字（28B），不依赖 C struct padding：magic 0xB170、version=1、payload_length=16、uint16 序号、两轮各 3 个半字、限幅、两个验证掩码、CRC16-CCITT（初始 FFFF，按半字高位先行）、最后提交标记 0xA517。先写非活动页，读回所有头/载荷/CRC 及未提交状态，最后提交，随后逐字读回并解码验证。HAL 返回失败但最后标记已经写入且完整读回一致时，视为已提交的成功事务。失败时不擦除旧活动页，保留 RAM active/dirty。用半范围序号比较（模 65536；差值 1..32767 较新）。旧格式 0xD170..0xD174 + 0x5744 + 原 CRC 迁移真实轮向；4 表示默认宏。迁移后 storage_valid=1、dirty=1，验证位仍为 0，显式保存才升级格式。
3. Keil 工程 `DRV8701_F103.uvprojx` 的 `useFile=1`、`ScatterFile=linker\\DRV8701_F103.sct`；scatter 的 LR/ER IROM1 长度 0xF800，GCC `linker/DRV8701_F103_FLASH.ld` FLASH LENGTH=62K，均保留 0x0800F800/0x0800FC00 两个 1KiB 页（目标 STM32F103C8）。运行时仅接受 64/128 KiB 的中密度容量值，其他读数禁读写这些页。未修改 linker/工程文件。烧录器全片擦除会清除参数；整车发布前需核对烧录算法、实物 Flash 几何及掉电行为。
4. `BSP/Src/bsp_encoder.c` 使用定义明确的 16/32 位模差；拒绝越界物理通道。双通道非消费快照用保存/恢复 PRIMASK 的短临界区；逻辑轮对应独立 encoder_id。候选仅写指定 wheel 的 encoder_id/sign/cpr，1..10 圈、四舍五入、拒绝零计数/双通道/重复通道/超范围 CPR；不改变 motor_id/drive_polarity。100ms 初始累计窗口、实际时间差、64 位整数、独立符号与有效位，间隔 >50ms 重启窗口、读数超过 200ms 或基础采样断续即无效。0 RPM 表示采样期间计数不变，不能凭此断言实物已静止或编码器连接完好。
5. `Devices/{Src,Inc}/ina3221.*` 与 `Services/{Src,Inc}/power_monitor.*`：按 EDA 对照文档 CH1 R14=5V、CH2 R17=VHV、CH3 R20=VMT；三路独立标称 10mΩ，负电流/功率保留，mW 使用 int64 乘积/1000。检查转换就绪、负总线/超26V/分流码饱和。每 100ms 请求一轮采集，`V17_DataTick10ms` 先取编码器快照，再推进一个采集步骤：初始化或转换就绪检查，随后每 tick 最多读一通道（2 次 I2C 寄存器事务）。不重试循环；HAL timeout 参数 2ms、预查 BUSY；通信错误清空有效位并下轮重试，单通道量程异常仅清对应位，300ms 单通道过期。public sample_ms 为最近成功通道时间，单通道年龄内部维护。calibrated 位全部为 0，未经实测不用于保护、不引入 SO 采样，不相加三路功率。各通道采样分散于三个 tick，不声称同一瞬时采样。

## 实际宿主验证

在 Linux 隔离临时目录中，通过连接器读取上述 Git 提交的源码，逐文件重建本地副本并以 Git blob SHA 对照（全部一致）；使用仓库实际 `tests/b/run.sh`、生产四个 C 文件以及冻结配置/接口头，HAL 与外设用 `tests/b/host/` 中的桩。执行：

```sh
sh tests/b/run.sh
CC=clang sh tests/b/run.sh
```

GCC 14.2.0 与 Clang 17.0.0 均实际退出 0。编译选项 `-std=c99 -Wall -Wextra -Werror -g -fsanitize=undefined -fno-sanitize-recover=all`。两次实际输出一致：

```text
S14/S24 configuration validation, generation, unsaved reboot, capacity guard: PASS
S24: 60 cut/failure injections, 224 single-bit corruptions, legacy migration and sequence rollover: PASS
S22/S23/S25 cross-map, candidate bounds, signed RPM, warmup, stale, irregular intervals, 16/32-bit counter and tick wrap: PASS
S26 signed rail power, per-rail range, readiness, stale, disconnect, recovery: PASS
B HOST TESTS PASS
```

60 组 = 15 个写操作边界（擦除+14 半字）× 写前/写后 × HAL 失败返回/模拟掉电（longjmp 后重新 init）。最后标记落盘前始终恢复上一有效记录，完整提交后恢复新记录。224 个单比特翻转覆盖 28B 新记录，逐次重新初始化回退到上一页。模拟 FLASH 仅允许 1->0 写入；不等同于真实半字内部电压异常、物理掉电或 MCU Flash 时序。宿主 I2C 桩验证参数、返回值和每步调用次数，不等同于真实 I2C 耗时。初次编译发现测试代码自身 misleading-indentation，修复后重新执行两套测试均通过。

核对关键测试输入 blob SHA：
- parameters.c `3eafe104ef8fa97cd4788a4e4298187cf9cb5fbe`
- bsp_encoder.c `acdb9ef01aca5d3f9f6268dc0d0ed4bb996c6c67`
- power_monitor.c `de758dea5596eb48f2bb79f97aafc486bac4f93b`
- ina3221.c `14d73ceb426c1826ef42631a3ff52a0b7b3b2c02`
- test_data.c `5133a0f3dbdf1d333ab889fa8c1d3d357f3bcee6`
- run.sh `58208608127970b527fdd75ead18a9e870d0dd1c`
- vehicle_v17_contract.h `2652b427d1fe6fef5e274ee85e557f8b106cd179`
- app_config.h `56045c712fd48f88fd3dd551f26790c22156ff46`

## 集成接口与剩余风险

- A：保留 `BspEncoder_Init/Service1ms`、`Parameters_Init`、`PowerMonitor_Init/Task100ms` 的既有调度位置；每控制周期前台调用一次 `V17_DataTick10ms(now_ms)`。不再调用旧 `BspEncoder_Read/TakeDelta` 进行测速，不重置累计计数，不直接使用旧轮向掩码/编译期 CPR；所有控制/遥测按 active 的 motor_id/polarity、encoder_id/sign/cpr 分别映射。A 是校准状态机唯一所有者，完成复验才设置 verified 位；改变接线或映射且未复核时清对应位。A 唯一执行 `V17_DataSave`，确认双路 PWM 已为零、无试转许可，撤权且保存后不恢复授权。S28 的实际输出行为属于 A/D 联合集成验证，B 仅验证保存数据边界。
- C：仅使用冻结 getter 和 V17_Request；`rpm_valid`、`valid`、`calibrated` 均为 bitmask，不能只判断整组非零；无效显示 --，未校准标记，VMT 只代表该支路。旧 PowerMonitor_GetStatus 只提供三路全部有效的兼容视图。
- 公共 ABI 未改，无新增生产 .c 文件，**无需添加 Keil 工程源文件或 include 路径**。新增测试文件仅 tests/b。已核对 A/B/C 职责文件不越界。
- 真实 HAL I2C Mem_Read/Write 内部还存在独立的 25ms BUSY 等待分支，预查 BUSY 可避免已占用总线直接进入该等待，但存在状态改变竞争；不能把传入 2ms 宣称为硬实时上界。需总控/A/D 实测最坏循环延迟，必要时将采样改为中断状态机并调整调度。Flash 擦写也可能阻塞真实 MCU 的 IRQ/取指，需验证停机态和独立看门狗。
- 实物编码器 CPR、A/B 电平、轮向、参考 RPM、计数率上限以及三路实际电流标定未验证。无脉冲无法区分静止与断线；冻结 ABI 暂无 SUSPECT 位。建议 A 利用输出和计数历史提供诊断（不作为无证据的断线/堵转保护），如需新增诊断/标定字段由总控统一修改 ABI。当前未持久化未验证的 INA 校准参数：V17Config 不含此字段，按冻结接口仅提供独立 nominal 电阻与 calibrated=0。
- Keil 双端 Rebuild、ROM/RAM、map/AXF/Unicorn、A/C 联合回归与真实台架测试均待总控；不要直接上车。
