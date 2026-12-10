# 软件与菜单架构（v1.9.1-dev）

## 总体软件架构
![双端软件架构](figures/04-system.svg)

遥控端 ADC 采集双轴、标定/死区/响应映射后每20ms发控制帧；车端每10ms接收并验证指令，差速混合、限幅、斜坡、反转保护后输出 PWM/PH。回传 STATE、WHEELS、POWER 与控制独立；屏幕只显示有效快照。转速由编码器计算，当前不做闭环速度控制。

![车端调度](figures/08-scheduler.svg)

车端1ms安全节拍独立；10ms顺序：故障、通信、面板、校准、车辆控制、电机控制；100ms更新功率与 UI；主循环分块传输 OLED/INA 数据并检查健康后喂狗。源文件：[app.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/App/Src/app.c) · [ui.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/App/Src/ui.c) · [Menu.c](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/Core/Src/Menu.c) · [协议](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Shared/PROTOCOL_V3.md)。

## 车端：五个主页面与本地设置
![车端菜单架构](figures/05-car-menu.svg)

| 实际代码帧 | 页面 | 信息与操作 |
|---|---|---|
| ![car.png](assets/oled_rendered/car.png) | CAR | 左右实际有符号 PWM、VMT 电压/电流/功率、LIM |
| ![motor.png](assets/oled_rendered/motor.png) | MOTOR | 左右轮 RPM、编码器状态、WHEEL CAL / ENC INFO |
| ![pwm.png](assets/oled_rendered/pwm.png) | PWM | 实际输出时间曲线，1/2/5/10秒窗口 |
| ![power.png](assets/oled_rendered/power.png) | POWER | 5V、VHV、VMT 三路电压/电流/功率，星号未校准 |
| ![link.png](assets/oled_rendered/link.png) | LINK | RF/CTRL AGE、FAULT；SYSTEM/FLT CLEAR/UNLOCK |
| ![settings.png](assets/oled_rendered/settings.png) | SETTINGS | CONTROL LIMIT、WHEEL CAL、ENC INFO、SAVE、SYSTEM |

![标定流程](figures/07-car-calibration.svg)

## 手持端：三主页面 + RADIO 诊断 + 七个设置入口
![手持菜单架构](figures/06-hand-menu.svg)

**下列是上游设计参考图，不是最终手持端代码渲染图。** 页面实际功能按现版使用说明核对。

| 设计参考 | 页面 | 功能 |
|---|---|---|
| ![01_drive.png](assets/oled_reference/04_remote_main/01_drive.png) | DRIVE | 本地油门、转向、车端状态、限幅 |
| ![02_car.png](assets/oled_reference/04_remote_main/02_car.png) | CAR | 左右 PWM/RPM，三路功率 |
| ![03_link.png](assets/oled_reference/04_remote_main/03_link.png) | LINK | ACK 比例、发送频率、STATE/CTRL/ADC 年龄 |
| 无对应当前渲染 | RADIO V3 | MAX_RT、超时、寄存器异常、恢复、协议拒收、RST/WD |
| ![01_settings.png](assets/oled_reference/05_remote_settings/01_settings.png) | SETTINGS | STICK CAL、DEAD ZONE、RESPONSE、RC LIMIT、LINK INFO、SAVE HANDSET、DEFAULTS |

设计原则：日常驾驶和仪表可直接浏览；维护操作明确停车；校准是可选流程；参数先修改 RAM，明确确认后保存 Flash；仪表陈旧不能伪装为当前测量值。遥控器 K2 长按触发明确急停，车端解除须按实际故障与解锁流程。

完整操作细节：[车端面板说明](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/DRV8701_F103/%E9%9D%A2%E6%9D%BF%E4%B8%8E%E6%95%85%E9%9A%9C%E8%AF%B4%E6%98%8E.md) · [手持说明](https://github.com/zhaozhongyu094-afk/DRV8701/blob/c82570b2f10ff2e379c358ecafdb87e9adbb79da/Handheld_F103/%E4%BD%BF%E7%94%A8%E8%AF%B4%E6%98%8E.md) · [图库](02_UI_GALLERY.md) · [前期架构与流程图](../04_SOFTWARE.md)。
