/*
 * TB6612 dual-motor driver.
 * Dependencies: TIMA1 CCP0/1 on PB0/PB1, direction on PB2/PB3 and PB12/PB13,
 * and shared STBY on PB4. SysConfig initializes STBY high.
 * Interface: initialize, set signed duty, short brake, and coast.
 */

#include "motor.h"
#include "ti_msp_dl_config.h"

#define MOTOR_DUTY_MAX 1000
#define MOTOR_DIRECTION_GUARD_CYCLES (CPUCLK_FREQ / 10000U)

typedef struct {
    DL_TIMER_CC_INDEX pwm_index;
    uint32_t in1;
    uint32_t in2;
} motor_pins_t;

static const motor_pins_t motor_pins[] = {
    [MOTOR_A] = {GPIO_PWM_MOTOR_C0_IDX, GPIO_MOTOR_AIN1_PIN, GPIO_MOTOR_AIN2_PIN},
    [MOTOR_B] = {GPIO_PWM_MOTOR_C1_IDX, GPIO_MOTOR_BIN1_PIN, GPIO_MOTOR_BIN2_PIN},
};

#define MOTOR_CHANNEL_COUNT (sizeof(motor_pins) / sizeof(motor_pins[0]))

/* The high direction pin while driving, or zero while stopped. */
static uint32_t motor_drive_pin[MOTOR_CHANNEL_COUNT];

static void motor_force_pwm(DL_TIMER_CC_INDEX index, DL_TIMER_FORCE_OUT level)
{
    DL_Timer_overrideCCPOut(
        PWM_MOTOR_INST, level, DL_TIMER_FORCE_CMPL_OUT_DISABLED, index);
}

static void motor_brake_raw(unsigned int channel)
{
    const motor_pins_t *pins = &motor_pins[channel];
    DL_GPIO_setPins(GPIO_MOTOR_PORT, pins->in1 | pins->in2);
    motor_force_pwm(pins->pwm_index, DL_TIMER_FORCE_OUT_LOW);
    motor_drive_pin[channel] = 0;
}

void motor_init(void)
{
    for (unsigned int channel = 0; channel < MOTOR_CHANNEL_COUNT; ++channel) {
        motor_brake_raw(channel);
        DL_TimerA_setCaptCompActUpdateMethod(PWM_MOTOR_INST,
            DL_TIMER_CCACT_UPDATE_METHOD_ZERO_EVT, motor_pins[channel].pwm_index);
    }
    DL_TimerA_startCounter(PWM_MOTOR_INST);
}

void motor_set_speed(motor_channel_t channel, int16_t duty_permille)
{
    if ((unsigned int) channel >= MOTOR_CHANNEL_COUNT) {
        return;
    }
    if (duty_permille == 0) {
        motor_brake_raw(channel);
        return;
    }

    const motor_pins_t *pins = &motor_pins[channel];
    const uint32_t drive_pin = duty_permille > 0 ? pins->in1 : pins->in2;
    if (motor_drive_pin[channel] != drive_pin) {
        motor_brake_raw(channel);
        // Two PWM periods allow the low override to latch before changing direction.
        delay_cycles(MOTOR_DIRECTION_GUARD_CYCLES);
        DL_GPIO_clearPins(GPIO_MOTOR_PORT, (pins->in1 | pins->in2) & ~drive_pin);
        motor_drive_pin[channel] = drive_pin;
    }

    const uint32_t duty = duty_permille > 0 ? duty_permille : -(int32_t) duty_permille;
    if (duty >= MOTOR_DUTY_MAX) {
        motor_force_pwm(pins->pwm_index, DL_TIMER_FORCE_OUT_HIGH);
        return;
    }

    // Edge-aligned down-count mode drives high from LOAD to the compare match.
    const uint32_t load = DL_TimerA_getLoadValue(PWM_MOTOR_INST);
    const uint32_t high_ticks = ((load + 1U) * duty + MOTOR_DUTY_MAX / 2U) /
        MOTOR_DUTY_MAX;
    DL_TimerA_setCaptureCompareValue(PWM_MOTOR_INST, load - high_ticks, pins->pwm_index);
    motor_force_pwm(pins->pwm_index, DL_TIMER_FORCE_OUT_DISABLED);
}

void motor_brake(motor_channel_t channel)
{
    if ((unsigned int) channel >= MOTOR_CHANNEL_COUNT) {
        return;
    }

    motor_brake_raw(channel);
}

void motor_coast(motor_channel_t channel)
{
    if ((unsigned int) channel >= MOTOR_CHANNEL_COUNT) {
        return;
    }

    const motor_pins_t *pins = &motor_pins[channel];
    // IN1 = IN2 = 0 with PWM held high selects high-impedance stop.
    DL_GPIO_clearPins(GPIO_MOTOR_PORT, pins->in1 | pins->in2);
    motor_force_pwm(pins->pwm_index, DL_TIMER_FORCE_OUT_HIGH);
    motor_drive_pin[channel] = 0;
}
