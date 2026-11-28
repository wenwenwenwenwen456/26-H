#ifndef MOTOR_H
#define MOTOR_H

#include <stdint.h>

typedef enum {
    MOTOR_A,
    MOTOR_B
} motor_channel_t;

/* Call once after SYSCFG_DL_init(). Both channels start stopped. */
void motor_init(void);

/*
 * Signed duty in parts per thousand. Positive is forward, negative is reverse,
 * and zero is short brake. Values outside [-1000, 1000] are clamped.
 * Call from the main loop. Direction changes include a 100 us brake interval.
 */
void motor_set_speed(motor_channel_t channel, int16_t duty_permille);

/* Short the selected motor's outputs through the driver to brake it. */
void motor_brake(motor_channel_t channel);

/* Put the selected motor's outputs in high impedance to let it coast. */
void motor_coast(motor_channel_t channel);

#endif
