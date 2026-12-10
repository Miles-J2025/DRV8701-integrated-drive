# D 独立验证（Issue #4）

共同起点 7237b98406807b086c062ca450d7bf75fdbc9290。仅测试文件。先在冻结源码工作树运行 `python tests/d/run.py baseline`（若已合并，另建基线工作树并复制 tests/d），需要 Python 3、C99 cc/GCC/Clang。源码 Git blob 校验失败即阻止运行。基线断言的 KNOWN GAP 表示复现旧版缺陷，不是 Rev.2 PASS。

`python tests/d/run.py audit` 静态检查，发现问题返回 1；匹配只作审查线索，可能有误报（例如条件编译），不能证明安全。 `python tests/d/run.py selftest` 为扫描器正负控制。

`data_contract.c` 是真实接口链接测试入口 `D_DataCases()`，需 B 的真实初始化/实际对象和 HAL/Flash/encoder stub，不定义任何 V17 实现；可由集成宿主 harness main 初始化后调用，返回非零即失败。目前未集成链接，不能宣称已运行。禁止用 V17 假函数代替被测实现。

AXF：保留原 `车载电驱_v1.6.0_Keil5/tools/test_panel.py` 用于冻结基线，原用例有旧语义，不能作为 v1.7 通过证明。新增 `tests/d/axf.py` 使用同一板模型的低层方法，针对真实集成 AXF。依赖 `python -m pip install unicorn pyelftools`。执行 `python tests/d/axf.py <vehicle.axf> --enum-width 4`（枚举短 ABI 用 1，需与实际编译配置一致）。无 AXF、缺符号或不能初始化不得报告通过。测试夹具注入经验证映射仅用于仿真，不得移植生产代码。台架参见矩阵。

具体证据和未覆盖子路径见 docs/parallel/reports/D.md 与 docs/verification/v17-matrix.md。
