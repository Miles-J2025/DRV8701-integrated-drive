# DRV8701 v1.7 R1 首次 Keil 验证

2026-12-10（UTC+08:00），[Issue #17](https://github.com/Miles-J2025/DRV8701-integrated-drive/issues/17)。冻结候选 **8dcbdbbdbb6ce5f2b6204fa3444d3f51c93f0414**。独立工作树首次构建前没有旧产物，构建及回归前后无生产源码、工程配置、链接文件或测试脚本改动。

## 双端干净重建

使用与基线相同的 STM32F103C8、MDK-ARM 5.42.0.0、Arm Compiler / armlink 5.06 update 7 (build 960)、Keil STM32F1xx_DFP 2.2.0。用 UV4 的 -r、-t 和 -o 分别启动 Rebuild。

| 目标 | UV4 退出码 | 错误 / 警告 | Code / RO / RW / ZI（字节） | ROM / RAM（字节） | 链接产物 |
| --- | ---: | ---: | --- | --- | --- |
| DRV8701_F103 | 1 | 0 / 1 | 35568 / 932 / 324 / 4404 | 36540 / 4728 | map、AXF、HEX |
| Handheld_F103 | 0 | 0 / 0 | 12972 / 7628 / 68 / 2980 | 20668 / 3048 | map、AXF、HEX |

车端首条及唯一诊断为 `Services/Src/vehicle_control.c(397): warning: #111-D: statement is unreachable`。双端实际完成链接并生成 HEX。UV4 未单独公开编译器／链接器子进程退出码。ROM 取 map 的 Total ROM Size，车端含压缩后的 40 B RW 初值。RAM 为 RW+ZI。[车端完整日志](car-rebuild.log) · [手持端完整日志](handheld-rebuild.log) · [车端命令与退出码](car-process.json) · [手持端命令与退出码](handheld-process.json)

## 链接地址和镜像

地址为左闭右开。车端使用跟踪的 `linker/DRV8701_F103.sct`，手持端使用 µVision 生成的 scatter。

| 端 | RO 执行区 | RW/ZI 执行区（map） | AXF 物理载入区 = HEX 数据区 | 链接器 Flash 上限 |
| --- | --- | --- | --- | --- |
| 车端 | 0x08000000–0x08008E94 | 0x20000000–0x20001278 | 0x08000000–0x08008EBC | 0x0800F800 |
| 手持端 | 0x08000000–0x08005078 | 0x20000000–0x20000BE8 | 0x08000000–0x080050BC | 0x08010000 |

车端 `parameters.c` 的 `PAGE_A=0x0800F800`、`PAGE_B=0x0800FC00` 各保留 1 KiB。实际载入终点低于保留区起点 26,948 B。手持端 scatter 未专门保留这两页，实际镜像也未到达保留区地址。两端 RAM 上限均为 `0x20005000`。车端 map 的未压缩载入尺寸是 `0x8FD8`，实际载入尺寸是 `0x8EBC`。AXF 的 `RW_IRAM1` section 记录 ZI，完整 RW/ZI 运行区间见 map。

已校验 Intel HEX 记录校验和及 EOF，并逐字节比较 HEX 数据与 AXF 的 PT_LOAD 段。六份文件的 SHA-256、大小、相对路径和 section 边界见 [镜像清单](images.json)。完整 map、AXF、HEX 留在本机工作树。[车端 map 摘录](car-map-excerpt.txt) · [手持端 map 摘录](handheld-map-excerpt.txt)

## 车端 AXF 回归

Python 3.13.5、Unicorn 2.1.4、pyelftools 0.33。车端工程 `EnumInt=1`，本次链接 map 带 `ENUMINT`，对首次重建的 AXF 使用 `--enum-width 4`。

脚本退出 **1**，原始结果为 **17 FAIL、0 PASS_SUBCHECK**。只记录异常的探针重放时，`App_Init` 中出现 `UC_ERR_READ_UNMAPPED`，读地址 `0x00000008`，PC `0x08001CC8`，LR `0x08000691`。链接 map 将该 PC 定位到 `HAL_GPIO_ReadPin`。异常发生在板模型构造期间，17 个场景均未进入行为断言。[17 项原始结果](axf-regression.jsonl) · [初始化异常堆栈](axf-init-traceback.log)

`tests/d/axf.py` 依赖车端板模型及车端符号。冻结树无手持端 AXF 运行入口，手持端运行态回归未执行。D 的旧基线和静态检查未重复，`tests/d/data_contract.c` 未接入可执行入口。未烧录或做台架、带载测试。

## 宿主回归

使用本机 GCC 13.1.0（CLion MinGW）和 Git Bash，测试脚本保持原样。

| 入口 | 退出码 | 结果 |
| --- | ---: | --- |
| `tests/a/run.sh` | 0 | CAL_PULSE 开关各 14 项，共 28 PASS，[日志](host-a.log) |
| `tests/b/run.sh` | 1 | 缺 POSIX 头 `sys/mman.h`，未执行用例，[日志](host-b.log) |
| `tests/c/run_host.py` | 1 | 首个程序链接时缺 `-lubsan`，未执行用例，[日志](host-c.log) |

本机未安装 WSL 发行版。

## 复现命令

在冻结 SHA 的全新工作树运行。UV4 的确切命令见进程 JSON，使用 `Start-Process -Wait -PassThru` 取得退出码。以下 Python 指向独立 venv。

~~~powershell
python -m pip install unicorn==2.1.4 pyelftools==0.33
python -B tests/d/axf.py '车载电驱_v1.6.0_Keil5/Objects/DRV8701_F103.axf' --enum-width 4
python -B evidence/r1-keil/trace-axf-init.py '车载电驱_v1.6.0_Keil5/Objects/DRV8701_F103.axf'
python evidence/r1-keil/inspect-images.py
$env:PATH = 'D:\clion\CLion 2024.3.5\bin\mingw\bin;' + $env:PATH
& 'D:\git\Git\bin\bash.exe' -c 'function cc() { gcc "$@"; }; export -f cc; bash tests/a/run.sh'
& 'D:\git\Git\bin\bash.exe' tests/b/run.sh
python tests/c/run_host.py --out <独立的宿主输出目录>
~~~
