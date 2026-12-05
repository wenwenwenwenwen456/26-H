## 项目代码说明

26-H 是基于 TI MSPM0G3507 的双电机循迹小车固件。

| 文件 | 作用 | 主要函数 |
|---|---|---|
| `empty.c` | 程序入口，选择运行模式，初始化外设，定时读取灰度数据并刷新 OLED。 | `main()`、`SysTick_Handler()` |
| `src/gray.c` / `gray.h` | 依次采样八路灰度信号，将 ADC 读数打包成一帧。 | `gray_read_channel()`、`gray_read_frame()` |
| `src/line_follow.c` / `line_follow.h` | 利用黑白标定结果估算黑线位置，计算两路电机输出。 | `line_follow_calibrate()`、`line_follow_step()` |
| `src/track_drive.c` / `track_drive.h` | 管理自动循迹启动、按键标定和停车。 | `track_drive_on_auto_frame()`、`track_drive_handle_keys()`、`track_drive_on_frame()` |
| `src/motor.c` / `motor.h` | 驱动 TB6612，设置两路电机的方向和 PWM 占空比。 | `motor_init()`、`motor_set_speed()` |
| `src/encoder.c` / `encoder.h` | 初始化并读取两路车轮编码器的计数，供调试时观察。 | `encoder_init()`、`encoder_read()` |
| `src/oled.c` / `oled.h` | 驱动 I²C OLED，显示灰度读数和运行状态。 | `oled_init()`、`oled_update()` |
| `src/key.c` / `key.h` | 按 1 毫秒节拍扫描和消抖，提供按键按下事件。 | `key_tick_1ms()`、`key_take_press_events()` |
| `src/buzzer.c` / `buzzer.h` | 发出定时蜂鸣提示，到时自动关闭。 | `buzzer_beep()`、`buzzer_update()` |

**程序流程**

- 默认自动循迹模式（`APP_AUTO_TRACK_ENABLED=1`）使用预设的黑白参考值。每 10 毫秒读取一帧灰度数据，连续 3 帧检测到黑线后启动电机。
- 设为 `APP_AUTO_TRACK_ENABLED=0`、`APP_KEYS_ENABLED=1` 可启用按键标定和循迹。两种循迹模式都根据黑线位置调整电机输出，运行时连续丢线或 ADC 采样失败会停车。
- 两个开关都设为 `0` 时进入联调模式，按灰度阈值控制两路电机启停，电机启动时使用 50% PWM 占空比。

# 引脚分配表 — MSPM0G3507（64 LQFP / PM）· 天猛星开发板

> 本表是**唯一权威**的引脚约定。代码中使用的引脚必须与此表一致；
> 实际配置以 SysConfig 工程文件为准，两边不一致时先停下核对。

## 1. TB6612 电机驱动（12 根）

| 信号 | MCU 引脚 | 脚号 | PINCM | PF | 外设功能 | 方向 |
|---|---|---|---|---|---|---|
| PWMA | PB0 | 47 | 12 | 4 | TIMA1_C0 | 输出 PWM |
| PWMB | PB1 | 48 | 13 | 4 | TIMA1_C1 | 输出 PWM |
| AIN1 | PB2 | 50 | 15 | 1 | GPIO | 推挽输出 |
| AIN2 | PB3 | 51 | 16 | 1 | GPIO | 推挽输出 |
| BIN1 | PB12 | 64 | 29 | 1 | GPIO | 推挽输出 |
| BIN2 | PB13 | 1 | 30 | 1 | GPIO | 推挽输出 |
| STBY | PB4 | 52 | 17 | 1 | GPIO | 推挽输出，上电置高 |
| E1A | PB10 | 62 | 27 | 3 | TIMG8_C0 | 硬件正交编码输入 |
| E1B | PB11 | 63 | 28 | 3 | TIMG8_C1 | 硬件正交编码输入 |
| E2A | PA29 | 36 | 4 | 1 | GPIO | 输入（软件计数） |
| E2B | PA30 | 37 | 5 | 1 | GPIO | 输入（软件计数） |
| 电压检测 ADC | PB17 | 14 | 43 | 0 | ADC1 通道 4 | 模拟输入（PF=0, PC=0） |

- PWM 频率建议 20 kHz（TIMA1，两路同频）
- 方向真值：`AIN1=1,AIN2=0` 正转；`0,1` 反转；`0,0` 滑行；`1,1` 刹车（B 通道同理）
- STBY 低电平整片待机，**上电第一件事拉高**

## 2. OLED（I2C0，2 根）

| 信号 | MCU 引脚 | 脚号 | PINCM | PF | 功能 |
|---|---|---|---|---|---|
| OLED SDA | PA0 | 33 | 1 | 3 | I2C0_SDA |
| OLED SCL | PA1 | 34 | 2 | 3 | I2C0_SCL |

- PA0/PA1 是**5V 容限开漏**脚，I2C 必须外接 4.7k 上拉到 3.3V（OLED 模块多半自带）
- 供电：3V3 + GND；地址常见 0x3C 或 0x3D

## 3. 八路灰度模块 YB-MVX05（4 根）

| 信号 | MCU 引脚 | 脚号 | PINCM | PF | 说明 |
|---|---|---|---|---|---|
| AD0 | PB23 | 22 | 51 | 1 | 通道选择位 0 |
| AD1 | PB26 | 28 | 57 | 1 | 通道选择位 1 |
| AD2 | PB27 | 29 | 58 | 1 | 通道选择位 2 |
| OUT | PB25 | 27 | 56 | 0 | ADC0 通道 4（PF=0, PC=0） |

- 模块是 **8 选 1 模拟开关**，不是 8 路模拟输出
- 通道公式：`CH = AD2*4 + AD1*2 + AD0 + 1`，即 **CHn 的地址 = n-1**
- 模块排针顺序：`GND / OUT / AD0 / AD1 / AD2 / 5V`（注意 OUT 夹在中间）
- 模块 5V 供电；**首次上电先量 OUT 最大值**，超过 3.3V 必须分压再接 PB25

## 4. 按键与蜂鸣器（4 根）

| 信号 | MCU 引脚 | 脚号 | PINCM | PF | 配置 |
|---|---|---|---|---|---|
| KEY1 | PB6 | 58 | 23 | 1 | 输入 + 内部上拉（按下=0） |
| KEY2 | PB7 | 59 | 24 | 1 | 输入 + 内部上拉 |
| KEY3 | PB8 | 60 | 25 | 1 | 输入 + 内部上拉 |
| BUZZER | PB9 | 61 | 26 | 1 | 推挽输出，**上电置高** |

- 按键为 4 脚轻触开关：`1 脚→GND`，`3 脚→KEYx`，2/4 可悬空（建议焊上增强机械强度）
- 三个按键掩码：`0x1C0`（bit6/7/8），一次读 `GPIOB` 端口即可
- 蜂鸣器经 **S8550 PNP** 驱动：GPIO 输出**低电平响**，高电平停
- 发射极必须接 3V3（接 5V 会关不断）

## 5. 电源与地

| 用途 | 连接 |
|---|---|
| TB6612 逻辑侧 | 5V / GND（共地） |
| 灰度模块 | 5V / GND |
| OLED | 3V3 / GND |
| 按键模块 | 3V3 / GND（**不可接 5V**，输出电平会打坏 IO） |
| 蜂鸣器 | PNP 发射极接 3V3 |

## 6. 空闲资源（后续扩展参考）

| 资源 | 剩余情况 |
|---|---|
| ADC0 | 8 个通道（A0_0/0_1/0_2/0_3/0_5/0_6/0_7/0_12） |
| ADC1 | 7 个通道 |
| UART0 | 4 种接法（PA10/PA11 已预留作 BSL 下载） |
| UART1 / UART2 | 6 / 12 种接法 |
| SPI0 / SPI1 | 48 / 18 种接法 |
| I2C1 | 16 种接法 |
| CAN | 4 种接法（未使用） |
| TIMA0 | 15 种接法（可留给舵机） |
| TIMA1 | 28 种接法（本表占用 C0/C1） |
| TIMG0 / TIMG6 / TIMG7 / TIMG8 / TIMG12 | 均有剩余（TIMG8 已用于 E1） |

## 7. 保留脚（禁止占用）

| 引脚 | 原因 |
|---|---|
| PA19 / PA20 | SWDIO / SWCLK 调试口 |
| PA10 / PA11 | UART0 + BSL 串口下载 |
| PA3 / PA4 / PA5 / PA6 | 外部晶振（LFX/HFX） |
| PA2 | ROSC 校准电阻 |
