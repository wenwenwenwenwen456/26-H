/*
 * Low-level line tracking from CH1 (left) through CH8 (right).
 * Interface: calibrate, reset PD history, and compute left/right forward duty.
 */

#include "line_follow.h"

#include <stddef.h>

#define MIN_CAL_SPAN 80
#define BLACK_LEVEL_MAX 1000
#define BLACK_LEVEL_THRESHOLD 350
#define POSITION_SCALE 1000
#define POSITION_MAX 3500
#define MAX_DUTY 1000
#define KP 110
#define KD 0 /* Tune proportional steering on the track before adding D. */
#define KI (KP / 40)
#define INTEGRAL_BAND 700
#define INTEGRAL_DEADBAND 100
#define I_FILTER_SHIFT 2 /* 0 disables filtering. */

static const int16_t sensor_position[GRAY_CHANNEL_COUNT] = {
    -POSITION_MAX, -2500, -1500, -500, 500, 1500, 2500, POSITION_MAX
};

static gray_frame_t white_reference;
static int32_t black_span[GRAY_CHANNEL_COUNT];
static bool calibrated;
static bool have_previous_position;
static int16_t previous_position;
static int32_t integral_term;
static int32_t integral_source;

void line_follow_reset(void)
{
    have_previous_position = false;
    integral_term = 0;
    integral_source = 0;
}

bool line_follow_calibrate(const gray_frame_t *white, const gray_frame_t *black)
{
    calibrated = false;
    line_follow_reset();
    if (white == NULL || black == NULL) {
        return false;
    }
    for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
        const int32_t span = (int32_t) black->raw[i] - white->raw[i];
        if (span > -MIN_CAL_SPAN && span < MIN_CAL_SPAN) {
            return false;
        }
        black_span[i] = span;
    }
    white_reference = *white;
    calibrated = true;
    return true;
}

line_follow_output_t line_follow_step(const gray_frame_t *frame, uint16_t base_duty)
{
    line_follow_output_t output = {0};
    int32_t total_weight = 0;
    int32_t weighted_position = 0;

    if (calibrated && frame != NULL) {
        for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
            const int32_t difference = (int32_t) frame->raw[i] - white_reference.raw[i];
            int32_t strength = difference * BLACK_LEVEL_MAX / black_span[i];
            if (strength > BLACK_LEVEL_MAX) {
                strength = BLACK_LEVEL_MAX;
            }
            if (strength > BLACK_LEVEL_THRESHOLD) {
                const int32_t weight = strength - BLACK_LEVEL_THRESHOLD;
                total_weight += weight;
                weighted_position += weight * sensor_position[i];
            }
        }
    }
    if (total_weight == 0) {
        line_follow_reset();
        return output;
    }

    const int32_t position = weighted_position / total_weight;
    integral_source += (position - integral_source) >> I_FILTER_SHIFT;
    const int32_t change = have_previous_position ? position - previous_position : 0;
    previous_position = (int16_t) position;
    have_previous_position = true;

    /* Outer wheel keeps the throttle; turn_limit = throttle / 2 puts the
       inner wheel at zero when steering saturates. */
    const int32_t throttle = base_duty > MAX_DUTY ? MAX_DUTY : base_duty;
    const int32_t turn_limit = throttle / 2;
    const int32_t i_limit = turn_limit / 5;
    if (integral_source <= INTEGRAL_BAND && integral_source >= -INTEGRAL_BAND &&
        (integral_source >= INTEGRAL_DEADBAND || integral_source <= -INTEGRAL_DEADBAND)) {
        integral_term += KI * integral_source / POSITION_SCALE;
        if (integral_term > i_limit) {
            integral_term = i_limit;
        } else if (integral_term < -i_limit) {
            integral_term = -i_limit;
        }
    }

    int32_t turn = (KP * position + KD * change) / POSITION_SCALE + integral_term;
    if (turn > turn_limit) {
        turn = turn_limit;
    } else if (turn < -turn_limit) {
        turn = -turn_limit;
    }

    output.line_found = true;
    output.position = (int16_t) position;
    if (turn >= 0) {
        output.left = (uint16_t) (throttle - 2 * turn);
        output.right = (uint16_t) throttle;
    } else {
        output.left = (uint16_t) throttle;
        output.right = (uint16_t) (throttle + 2 * turn);
    }
    return output;
}
