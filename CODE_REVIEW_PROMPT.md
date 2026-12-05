# MSPM0「26-H」代码清理任务提示词

> 用途：把这份文件整段贴给 AI（或作为自己的自查清单），让代码在**不改硬件行为**的前提下变得更整洁、更高效。
> 快照：2026-12-01，对应 `empty.c` 232 行、`src/` 8 个模块。
> 行号会随改动漂移；对不上时按「附录 A：行号锚点」用函数名重新定位。
>
> **使用方式**：默认「只读审查 + 补丁建议」，不写文件；追加一句「按 P0/P1 直接改」才会真正落地。

---

## 0. 一句话目标

消除**重复校验**和**冗余代码**，修掉因冗余引入的行为 bug，但不改变引脚分配、控制逻辑、任何时序参数。

---

## 1. 工程快照

| 项 | 值 |
|---|---|
| 芯片 / 主频 | MSPM0G3507 / 32 MHz（`CPUCLK_FREQ`） |
| 语言 / 编译 | C99，TI Arm Clang，`-O2`，`-Wall` 已开 |
| 运行模型 | 裸机，无 RTOS，无动态内存，**栈仅 512 B** |
| 主循环节拍 | 编码器/按键/蜂鸣器每轮；灰度 10 ms；OLED 内容 200 ms、传输 2 ms/格 |
| 模块 | `empty.c`、`motor`、`encoder`、`key`、`buzzer`、`gray`、`oled`、`line_follow`、`track_drive` |
| 双模式 | `APP_KEYS_ENABLED`：1=循迹模式，0=灰度直驱电机测试模式 |

---

## 2. 硬约束（禁止修改）

- ❌ `Debug/ti_msp_dl_config.c/.h`（SysConfig 生成，改了会被覆盖）
- ❌ `empty.syscfg`（引脚唯一来源）、`pinmap.md`
- ❌ `Debug/device_linker.cmd`（栈大小/内存布局）
- ❌ 任何引脚号、外设实例、PWM 频率、采样时间
- ❌ 任何时序常数：10 ms 扫描、200 ms 显示、2 ms 传输、20 ms 去抖、100 µs 换向保护、20 µs 通道建立、OLED 上电 10 ms
- ✅ 允许改动：`empty.c`、`src/*.c`、`src/*.h`

---

## 3. 审查维度（按优先级，不要平均用力）

1. **正确性**：误动作、丢事件、竞态、未初始化读取
2. **重复校验**：同一条件在 2~3 层各判一次
3. **冗余代码**：重复实现、只写不读的变量、假开关、同一状态的多重编码
4. **效率**：主循环阻塞、每帧固定开销、可缓存的计算
5. **可读性**：超长函数、魔法数、注释与代码不符

---

## 4. 已知问题清单

### 4.1 P0（有功能风险，必须修）

**KEY3 电平混入事件位，吞掉其他按键**

```c
/* empty.c:194  现状 */
track_drive_handle_keys(keys | (key_get_pressed() & KEY_3));
```

`keys` 是「按下沿事件」，`key_get_pressed()` 是「当前电平」。按住 K3 时 `keys` 永远带 `KEY_3`，于是 `track_drive.c:40-47` 的 `if (keys & KEY_3) { …; return; }` 会吞掉同一次按下的 K1/K2 事件。

- **现象**：按住 K3 时按 K1/K2 无反应，但蜂鸣器仍响
- **修法**：二选一
  1. 去掉 OR，只传事件：`track_drive_handle_keys(keys);`
  2. 若确实要「K3 电平=急停」，单独传 `bool estop`，不要混进事件位

### 4.2 P1（重复校验）

| # | 位置 | 重复内容 | 建议 |
|---|---|---|---|
| A1 | `motor.c:48` → `motor.c:52` → `motor.c:82`；`motor.c:39` | `channel` 越界判 3 处，内部调用路径恒真 | 拆 `static void motor_brake_raw(unsigned ch)`（无校验），公开 API 保留校验后调 raw |
| A2 | `gray.c:63` + `gray.c:69` → `gray.c:31` | 一帧 9 次校验（1 次 frame + 8 次 channel/raw），8 次恒真 | 拆 `gray_read_channel_raw(uint8_t addr, uint16_t *raw)`，帧函数走 raw 版 |
| A3 | `oled.c:112-114` | 一包发完连判三样：`wait_idle` + 控制器 ERROR + NACK/ARBLST 中断 | 保留 `wait_idle` + 中断标志，删掉 `DL_I2C_CONTROLLER_STATUS_ERROR` 判断（**至少留一个**） |
| A4 | `empty.c:209` + `track_drive.c:79` | 调用方 `success ? &frame : NULL` 已保证非空，被调方再判 | 只留一层：函数内不判，或调用方直接传 `&gray_samples` |
| A5 | `empty.c:203-211` | 同一状态编码三遍：`success`、`gray_valid`、三元表达式 | 收敛成 `gray_valid` 一处 |

### 4.3 P1（真多余）

| # | 位置 | 问题 | 建议 |
|---|---|---|---|
| B1 | `empty.c:44-46` | `#ifndef APP_KEYS_ENABLED` 是假开关（`device.opt` 里没有该宏，只能改源码） | 要么加进编译选项，要么直接 `#define` 并注释 |
| B2 | `empty.c:172-212` | 主循环 4 个 `#if`，把同一段调度切两半 | 只留 1 个 `#if`，差异收进 `on_frame()` |
| B3 | `empty.c:77-94` | 测试模式重写 PWM 初始化（改 `IMMEDIATE`、写 CCR、启计数器），与 `motor.c:40-41` 的 `ZERO_EVT` 是两套策略 | 改成 `motor_init(); motor_set_speed(MOTOR_A, 500);` |
| B5 | `empty.c:140-141`、`:143`、`:148`、`:152` | 先写 21 空格再写文本；每个调用点手工补尾随空格 | 让 `oled_write_string` 写到列 21 自动补空格，调用点全部去掉垫空格 |
| B6 | `track_drive.c:32-33` 与 `:71-72` | `line_follow_reset()` + `lost_frames = 0` 写两遍 | 抽 `track_prepare()` |

### 4.4 P2（可选）

| # | 位置 | 问题 |
|---|---|---|
| B4 | `empty.c:121-122` | 每 10 ms 无条件清/置 GPIO，状态未变也写 → 缓存 `last_enabled` 比较后再写 |
| B7 | `empty.c:189` | `wheel_counts` 只写不读（仅调试器）→ 注释 `debug only` 或删除 |
| C1 | `oled.c:236` | `oled_update` 每次扫 176 格只发 1 格 → 可用脏位图把 O(176) 降到 O(1) |
| C2 | `gray.c:34-41` | 每通道都等一次 ADC 空闲，一帧 8 次里 7 次空转 → 帧开始时统一等一次 |
| C3 | `track_drive.c:11`、`:104` | `abs()` 是库调用 → 手写三元表达式（收益很小） |

---

## 5. 不可删清单（看着像冗余，其实是功能必需）

清理时**禁止**顺手带走以下任何一条：

| 位置 | 为什么不能删 |
|---|---|
| `motor.c:62` `(in1\|in2) & ~drive_pin` | 只清「另一只脚」，驱动脚由 `motor.c:59` 的 brake 顺手拉高；改成两脚全清 → 电机不转 |
| `key.c:61-70` 双读 `press_events` | 快路径：多数轮次无事件时不关中断；删了每轮都进一次临界区 |
| `oled.c:111` 的 4 µs 延时 | I2C_ERR_13 要求，删了会偶发误判 NACK |
| `encoder.c:48` 清 pending | 不清会带着上电前的挂起进中断 |
| `gray.c:34-41` 等 ADC 空闲 | EOC 置位 ≠ BUSY 清零，该等待必要 |
| `motor.c:40-41` CCACT 用 `ZERO_EVT` | 与 `motor.c:61` 的 100 µs 保护延时是配对的；改成 `IMMEDIATE` 会让保护失效 |

---

## 6. 输出格式

1. **问题表**（一行一个）：

| 级别 | 位置 | 问题 | 证据 | 最小改法 | 风险 | 验证方法 |
|---|---|---|---|---|---|---|

2. **补丁**：每处改动给「改前 / 改后」代码块，标注文件名与函数名
3. **行数账**：改动前后 `src/` 总行数、`#if` 数量
4. **分批**：每批可独立编译、独立回滚

---

## 7. 验收清单

- [ ] 编译 **0 warning**（`-Wall` 已开）
- [ ] `.map` 中 `.text` 体积不增加（理想情况下降）
- [ ] 按键：K1 开始标定 → 扫黑线 → K1 保存 → K2 运行 → K3 停止，全程蜂鸣器每次按键响一次
- [ ] **按住 K3 时按 K1/K2 仍然有效**（P0 修复的验收点）
- [ ] 显示：任何状态切换后**无旧字符残留**（B5 修复的验收点）
- [ ] 灰度 8 通道数值、OLED 刷新节拍与改动前一致
- [ ] 示波器：PB0/PB1 无毛刺，20 kHz 不变
- [ ] 电机：前进/后退/刹车行为不变，换向仍有 ~100 µs 间隔

---

## 8. 精简版（只想贴一句话时用）

```text
审查 D:\ti\26-H 的 empty.c 与 src/*.c/h，先给方案不改文件，目标是消除重复校验与冗余代码。
禁止改 Debug/ti_msp_dl_config.*、empty.syscfg、device_linker.cmd、pinmap.md 及任何引脚/时序常数。
优先修 empty.c:194 的 KEY3 电平混入事件位（会吞掉 K1/K2）；再处理 motor.c:48/82、
gray.c:31/63 的重复校验、oled.c:112-114 的三重确认、empty.c:172-212 的 4 个 #if。
注意 motor.c:62、key.c:61-70、oled.c:111 等 6 处"看着冗余但必需"的代码不得删除。
输出：问题表 + 改前/改后补丁 + 行数账 + 分批落地顺序。
```

---

## 附录 A：行号锚点（代码变动后按函数名重新定位）

| 函数 | 文件 | 快照行号 |
|---|---|---|
| `main` 主循环 | empty.c | 188-224 |
| `show_gray_on_oled` | empty.c | 126-167 |
| `init_gray_motor_test` | empty.c | 77-94 |
| `drive_motors_from_gray` | empty.c | 105-123 |
| `motor_set_speed` | motor.c | 46-78 |
| `motor_brake` | motor.c | 80-90 |
| `gray_read_channel` | gray.c | 29-59 |
| `gray_read_frame` | gray.c | 61-76 |
| `oled_send` | oled.c | 96-120 |
| `oled_update` | oled.c | 233-259 |
| `key_take_press_events` | key.c | 59-73 |
| `track_drive_handle_keys` | track_drive.c | 38-75 |
| `track_drive_on_frame` | track_drive.c | 77-134 |
| `track_stop` | track_drive.c | 28-36 |
| `line_follow_step` | line_follow.c | 52-96 |
