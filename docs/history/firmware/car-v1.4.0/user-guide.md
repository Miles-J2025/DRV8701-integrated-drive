# DRV8701 双轮小车电驱板 v1.4.0

用 ST-Link 将“烧录/DRV8701_F103.hex”写入车载电驱板。Keil 工程入口为“工程/DRV8701_F103.uvprojx”，芯片为 STM32F103C8，使用 Arm Compiler 5.06 update 7。已装手持仪表盘固件的遥控器可直接配用。

## 校准左右轮

1. 架空车轮，摇杆回中。在车载首页长按 KEY3 约 0.8 秒，进入 WHEEL DIRECTION。进入时两路输出归零。
2. 按 KEY1 翻转左轮，按 KEY2 翻转右轮。+1 FWD 表示电机沿默认电气方向输出，-1 REV 表示反向。默认左轮接 M1，右轮接 M2。
3. 按下 EC11 旋钮保存并退出。KEY4 取消本次修改。保存失败时屏幕显示 SAVE ERROR，保留原设置，可重试。
4. 退出后将油门和转向都回中，再低档前进检查。两只轮胎顶部应同时向车头方向运动。

## 编译默认值

双击“工程/tools/轮向宏设置.html”，打开工程/Config/Inc/app_config.h。选好左右轮方向后导出头文件，替换回工程，再重新编译并烧录车端。

工程/Config/Inc/app_config.h 中的 APP_VEHICLE_LEFT_POLARITY 和 APP_VEHICLE_RIGHT_POLARITY 各取 1 或 -1。首次启动使用这两个宏。板上保存的自定义轮向优先；在设置页按 KEY3 再按 EC11，可恢复并跟随编译默认值。设定同时作用于本地、串口和遥控驱动。手持回传 PWM 的正数始终表示该轮向车头驱动。

设置保存在 0x0800F800 至 0x0800FFFF 两个 Flash 页。按固件占用页烧录可保留配置，整片擦除会清除配置。

HEX SHA-256 为 `3ebb0a4d16d9450e6181814e937a5ecb7f0eddddc822f813ca9baeaa4dc4aa45`。
