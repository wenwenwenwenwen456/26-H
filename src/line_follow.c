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
#define MAX_DUTY 1000
#define KP 80
#define KD 35

static const int16_t sensor_position[GRAY_CHANNEL_COUNT] = {
    -3500, -2500, -1500, -500, 500, 1500, 2500, 3500
};

static gray_frame_t white_reference;
static int32_t black_span[GRAY_CHANNEL_COUNT];
static bool calibrated;
static bool have_previous_position;
static int16_t previous_position;

void line_follow_reset(void)
{
    have_previous_position = false;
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
    const int32_t change = have_previous_position ? position - previous_position : 0;
    previous_position = (int16_t) position;
    have_previous_position = true;

    const int32_t base = base_duty > MAX_DUTY ? MAX_DUTY : base_duty;
    int32_t turn_limit = (base < MAX_DUTY - base) ? base : MAX_DUTY - base;
    int32_t turn = (KP * position + KD * change) / POSITION_SCALE;
    if (turn > turn_limit) {
        turn = turn_limit;
    } else if (turn < -turn_limit) {
        turn = -turn_limit;
    }

    output.line_found = true;
    output.position = (int16_t) position;
    output.left = (uint16_t) (base + turn);
    output.right = (uint16_t) (base - turn);
    return output;
}
