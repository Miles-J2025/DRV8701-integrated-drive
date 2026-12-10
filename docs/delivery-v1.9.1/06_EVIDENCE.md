# 交付版本、验证与复现索引

## 1. 固件版本明确区分

| 版本 | 位置 | 用途 |
| --- | --- | --- |
| 实物测试对应 v1.9.1-dev | [c82570b](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c82570b2f10ff2e379c358ecafdb87e9adbb79da) / fix/direct-drive-v3 | 当前操作说明基线；双端 V3 必须配套 |
| v1.8.2-dev | [c88b81e](https://github.com/zhaozhongyu094-afk/DRV8701/tree/c88b81ef74b714d707ca20f589f0ac357ffa8e90) | 历史 ARM 方案 |
| 昨晚可用 v1.6.0 | [ad4dce3](https://github.com/zhaozhongyu094-afk/DRV8701/tree/ad4dce3fc60ffbb5356fcaf8b7c430161fb4e1c1) | 历史行为对照；旧四字节 |
| 私有仓库 main | [5310bd8](https://github.com/Miles-J2025/DRV8701-integrated-drive/tree/5310bd8f60cfd6d8ac84d63c9d008ca4b14f92d4) | 旧工程及 EDA、课程设计归档 |
| 私有 Chat R2 | [9efeb88](https://github.com/Miles-J2025/DRV8701-integrated-drive/tree/9efeb8819881dc38edb52a78fb3a807a15355258) / PR #20 | 独立候选，非当前验收固件 |

用户报告 2026-12-10 整机测试已经测完，并曾明确表示遥控正常。当前未拿到其本地最终 Keil 日志、烧录校验值、Flash 导出的标定参数或逐项原始测试记录，不能独立确认是否实际烧录了与 c82570b 完全一致的二进制，也不补造测试数据。保留本次用户报告与上游软件验证的区别。

## 2. 上游软件验证（开发者报告）

[完整验证报告](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/validation/README.md)记录默认向导版与隐藏向导版各13阶段通过，GNU ARM 零警告，真实 C 宿主测试与 Unicorn ARM ELF 仿真；上游 GitHub Actions push 构建与回归已核实成功。300秒虚拟持续通信、15000帧 DRIVE、0次意外 STOP，另有固定种子乱序、丢包与下行中断。具体证据：[双端联调](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/validation/paired_elf.log)、[持续通信](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/validation/link_soak.log)、[驱动时序](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/validation/motor_timing_elf.log)、[无线](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/validation/radio_elf.log)、[手持 Flash](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/docs/validation/handheld_flash_elf.log)。

| 项目 | 车端 | 手持端 |
| --- | ---: | ---: |
| 默认 GNU Flash 占用 | 46808 B | 30760 B |
| 含堆栈预留 RAM | 9740 B | 6648 B |
| 参数区 | 2048 B | 2048 B |

这些是上游链接结果，不是实物栈峰值或本地 Keil 编译结果。上游明确未进行实物烧录、真实 RF 测量或 Keil Rebuild。用户后来完成实物测试，原始数据待从本地归档。

## 3. 可复现工程入口

锁定上游版本：
```bash
git clone --branch fix/direct-drive-v3 https://github.com/zhaozhongyu094-afk/DRV8701.git DRV8701-v191
cd DRV8701-v191
git checkout --detach c82570b2f10ff2e379c358ecafdb87e9adbb79da
git rev-parse HEAD
```

Keil：[车端工程](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/DRV8701_F103.uvprojx)、[手持端工程](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Handheld_F103.uvprojx)。仓库预编译 [车端 HEX](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/Objects/DRV8701_F103.hex)、[手持 HEX](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Objects/Handheld_F103.hex) 是上游 GNU 产物，SHA-256 见上游报告，不当作用户本地 Keil 产物。GNU：python3 tools/build.py --target all；完整 python3 tools/validate.py。烧录保留两端最后2KiB参数区，默认版开启标定向导，不混用协议版本。

## 4. 建议补归档的真实证据（模板，不是测试结果）

| 检查项 | 用户已有记录 / 待归档 |
| --- | --- |
| 双端固件及实际 SHA、Keil Rebuild 日志 | 待补 |
| 上电、前后、转向、连续遥控与普通失联恢复 | 用户确认遥控正常；逐项时序待补 |
| 左右轮实际方向与编码器 CPR / rpm | 待补最终参数及参考转速 |
| 两端摇杆方向、死区、限幅、掉电后保持 | 待补参数记录 |
| 5V/VHV/VMT 实测 V/A/W、参考表校准 | 待补 |
| PCB、接线、整机和实际 OLED 照片 | 待补当前实物图 |
| 真实 nFAULT 编号、外部/板载切换、供电负载范围 | 待核对，不做破坏性测试 |

记录模板：日期、固件 SHA、板卡版本、供电、配置、试验动作、预期、实际结果、测量值及附件。没有记录不填“通过”。

## 5. 本次仓库整理范围

保留现有 main、所有开发分支、历史 EDA ZIP 和原始课程设计，不改源码、不删除记录、不将未经验证的 Chat R2 合并为验收固件。当前上游仓库仅有读取权限，因此资料直接提交到用户自有私有仓库 docs/v191-tested-delivery；如需将资料同步到上游，需该仓库的写权限。没有执行本地 Keil、实物测试或 SVG 导出。
