/*
 * Copyright (c) 2021, Texas Instruments Incorporated
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 *
 * *  Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 * *  Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * *  Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO,
 * THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR
 * PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT OWNER OR
 * CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL,
 * EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT LIMITED TO,
 * PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS;
 * OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY THEORY OF LIABILITY,
 * WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT (INCLUDING NEGLIGENCE OR
 * OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS SOFTWARE,
 * EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include "ti_msp_dl_config.h"
#include "src/buzzer.h"
#include "src/encoder.h"
#include "src/gray.h"
#include "src/key.h"
#include "src/motor.h"
#include "src/oled.h"
#include "src/track_drive.h"

#ifndef APP_KEYS_ENABLED
#define APP_KEYS_ENABLED 1
#endif

#ifndef APP_AUTO_TRACK_ENABLED
#define APP_AUTO_TRACK_ENABLED 1
#endif

#define APP_MANUAL_TRACK_ENABLED (APP_KEYS_ENABLED && !APP_AUTO_TRACK_ENABLED)
#define APP_TRACK_ENABLED (APP_MANUAL_TRACK_ENABLED || APP_AUTO_TRACK_ENABLED)

/* 按键触发蜂鸣器后持续60ms 主循环每10ms读取一次灰度传感器数值 每隔200ms更新OLED显示 每2ms传输一次OLED数据 */

#define KEY_BEEP_MS 60U
#define GRAY_SCAN_INTERVAL_MS 10U
#define OLED_CONTENT_INTERVAL_MS 200U
#define OLED_TRANSFER_INTERVAL_MS 2U

/* 测试功能启动时的配置。测试功能下传感器黑色阈值为2048。若读取值低于此阈值则认为是白色，高于此阈值则认为是黑色 */

#if !APP_TRACK_ENABLED
#define GRAY_BLACK_THRESHOLD 2048U
#define GRAY_BLACK_IS_HIGH 1
#endif

/* 保持编码器读取到的左右轮计数 */
static volatile encoder_counts_t wheel_counts;
/*保持最近一次灰度传感器数据，raw[0..7]对应8个灰度传感器通道，若gray_valid为true则表示数据有效。若oled_ready为true则表示OLED数据已准备就绪 */
static volatile gray_frame_t gray_samples;
static volatile bool gray_valid;
static volatile bool oled_ready;
static volatile uint32_t app_ms;

/* 测试功能下的灰度传感器数据驱动电机的开关状态 */
#if !APP_TRACK_ENABLED
static bool motor_a_on;
static bool motor_b_on;

/* 初始化灰度传感器驱动电机的测试功能。该函数配置PWM输出以50%占空比驱动电机，并将电机保持在停止状态。 */

static void init_gray_motor_test(void)
{
    /* Keep both motors stopped while starting the fixed PWM. */
    DL_GPIO_clearPins(GPIO_MOTOR_PORT, GPIO_MOTOR_STBY_PIN |
        GPIO_MOTOR_AIN1_PIN | GPIO_MOTOR_AIN2_PIN |
        GPIO_MOTOR_BIN1_PIN | GPIO_MOTOR_BIN2_PIN);

    /* 输出50%占空比PWM波 */
    const uint32_t compare = DL_TimerA_getLoadValue(PWM_MOTOR_INST) / 2U;
    DL_TimerA_setCaptCompUpdateMethod(PWM_MOTOR_INST,
        DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, GPIO_PWM_MOTOR_C0_IDX);
    DL_TimerA_setCaptCompUpdateMethod(PWM_MOTOR_INST,
        DL_TIMER_CC_UPDATE_METHOD_IMMEDIATE, GPIO_PWM_MOTOR_C1_IDX);
    DL_TimerA_setCaptureCompareValue(PWM_MOTOR_INST, compare, GPIO_PWM_MOTOR_C0_IDX);
    DL_TimerA_setCaptureCompareValue(PWM_MOTOR_INST, compare, GPIO_PWM_MOTOR_C1_IDX);
    DL_TimerA_startCounter(PWM_MOTOR_INST);
    DL_GPIO_setPins(GPIO_MOTOR_PORT, GPIO_MOTOR_STBY_PIN);
}

static bool gray_is_black(uint16_t sample)
{
#if GRAY_BLACK_IS_HIGH
    return sample >= GRAY_BLACK_THRESHOLD;
#else
    return sample < GRAY_BLACK_THRESHOLD;
#endif
}

static void drive_motors_from_gray(const gray_frame_t *frame)
{
    const unsigned int channels_per_side = GRAY_CHANNEL_COUNT / 2U;

    motor_a_on = false;
    motor_b_on = false;
    if (frame != NULL) {
        for (unsigned int i = 0; i < channels_per_side; ++i) {
            motor_a_on |= gray_is_black(frame->raw[i]);
            motor_b_on |= gray_is_black(frame->raw[i + channels_per_side]);
        }
    }

    /* IN2 stays low. IN1 selects forward drive or stop for each motor. */
    const uint32_t enabled = (motor_a_on ? GPIO_MOTOR_AIN1_PIN : 0U) |
        (motor_b_on ? GPIO_MOTOR_BIN1_PIN : 0U);
    DL_GPIO_clearPins(GPIO_MOTOR_PORT, (GPIO_MOTOR_AIN1_PIN | GPIO_MOTOR_BIN1_PIN) & ~enabled);
    DL_GPIO_setPins(GPIO_MOTOR_PORT, enabled);
}
#endif

static void show_gray_on_oled(void)
{
#if APP_TRACK_ENABLED
    static const char *const state_text[] = {
#if APP_AUTO_TRACK_ENABLED
        [TRACK_LOW_CONTRAST] = "GRAY REF ERROR",
        [TRACK_READY] = "WAIT BLACK LINE",
        [TRACK_RUNNING] = "RUNNING",
        [TRACK_LINE_LOST] = "LINE LOST RESET",
        [TRACK_ADC_ERROR] = "ADC ERROR RESET",
#else
        [TRACK_WAIT_WHITE] = "WHITE THEN K1",
        [TRACK_CAPTURE_WHITE] = "SAMPLING WHITE",
        [TRACK_SWEEP_BLACK] = "SWEEP BLACK K1 SAVE",
        [TRACK_LOW_CONTRAST] = "LOW SPAN SWEEP AGAIN",
        [TRACK_READY] = "READY K2 START",
        [TRACK_RUNNING] = "RUNNING K3 STOP",
        [TRACK_LINE_LOST] = "LINE LOST K2 RETRY",
        [TRACK_ADC_ERROR] = "ADC ERROR K2 RETRY",
#endif
    };
    const track_drive_status_t drive = track_drive_get_status();
    oled_write_string(0, 0, state_text[drive.state]);
    if (gray_valid) {
        oled_write_string(1, 0, "E:      A:    B:");
        oled_write_number(1, 2, drive.command.position, 5);
        oled_write_number(1, 10, drive.command.left, 4);
        oled_write_number(1, 16, drive.command.right, 4);
    } else {
        oled_write_string(1, 0, "ADC WAIT");
    }
#else
    static const char *const motor_text[2][2] = {
        {"A:OFF B:OFF", "A:OFF B:ON"},
        {"A:ON  B:OFF", "A:ON  B:ON"},
    };
    oled_write_string(0, 0, "GRAY MOTOR PWM50");
    oled_write_string(1, 0, gray_valid ? motor_text[motor_a_on][motor_b_on] : "ADC WAIT");
#endif
    if (!gray_valid) {
        oled_write_string(2, 0, "---- ---- ---- ----");
        oled_write_string(3, 0, "---- ---- ---- ----");
        return;
    }
    for (uint8_t index = 0; index < GRAY_CHANNEL_COUNT; ++index) {
        const uint8_t row = 2U + index / 4U;
        const uint8_t column = (index % 4U) * 5U;
        oled_write_number(row, column, gray_samples.raw[index], 4);
    }
}

int main(void)
{
    SYSCFG_DL_init();
#if APP_TRACK_ENABLED
    motor_init();
#if APP_AUTO_TRACK_ENABLED
    track_drive_init_auto();
#endif
#else
    init_gray_motor_test();
#endif
    encoder_init();
#if APP_MANUAL_TRACK_ENABLED
    key_init();
#endif
    buzzer_init();
    DL_SYSTICK_config(CPUCLK_FREQ / 1000U);
    oled_ready = oled_init(OLED_HEIGHT_64);
    uint32_t last_gray_ms = app_ms - GRAY_SCAN_INTERVAL_MS;
    uint32_t last_oled_content_ms = app_ms - OLED_CONTENT_INTERVAL_MS;
    uint32_t last_oled_transfer_ms = app_ms - OLED_TRANSFER_INTERVAL_MS;

    while (1) {
        wheel_counts = encoder_read();
        const uint32_t now_ms = app_ms;
#if APP_MANUAL_TRACK_ENABLED
        const uint8_t keys = key_take_press_events();
        if (keys != 0U) {
            track_drive_handle_keys(keys);
            buzzer_beep(now_ms, KEY_BEEP_MS);
        }
        buzzer_update(now_ms);
#endif

        if (now_ms - last_gray_ms >= GRAY_SCAN_INTERVAL_MS) {
            gray_frame_t frame = {0};
            last_gray_ms = now_ms;
            gray_valid = gray_read_frame(&frame);
            if (gray_valid) {
                gray_samples = frame;
            }
#if APP_AUTO_TRACK_ENABLED
            track_drive_on_auto_frame(&frame, gray_valid);
#elif APP_MANUAL_TRACK_ENABLED
            track_drive_on_frame(&frame, gray_valid);
#else
            drive_motors_from_gray(gray_valid ? &frame : NULL);
#endif
        }

        if (oled_ready && now_ms - last_oled_content_ms >= OLED_CONTENT_INTERVAL_MS) {
            last_oled_content_ms = now_ms;
            show_gray_on_oled();
        }
        if (oled_ready && now_ms - last_oled_transfer_ms >= OLED_TRANSFER_INTERVAL_MS) {
            last_oled_transfer_ms = now_ms;
            oled_ready = oled_update();
        }
    }
}

void SysTick_Handler(void)
{
    ++app_ms;
#if APP_MANUAL_TRACK_ENABLED
    key_tick_1ms();
#endif
}
