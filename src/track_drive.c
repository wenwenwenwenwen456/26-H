/*
 * Application control from CH1-CH8 gray sensors to motors A (left) and B (right).
 * Interface: handle calibration/start/stop keys, process one frame, read status.
 */

#include "track_drive.h"
#include "key.h"
#include "motor.h"

#include <stdlib.h>

#define WHITE_FRAME_COUNT 8U
#define TRACK_BASE_DUTY 1000U
#define TRACK_MAX_DUTY 1000U
#define LOST_FRAME_LIMIT 8U
/* Midpoints of the measured white (145–155) and black (3900–4000) ranges. */
#define AUTO_WHITE_REFERENCE 150U
#define AUTO_BLACK_REFERENCE 3950U
#define AUTO_START_FRAME_COUNT 3U
/* Physical forward wheel rotation uses negative driver duty on this chassis. */
#define MOTOR_A_FORWARD_SIGN (-1)
#define MOTOR_B_FORWARD_SIGN (-1)

static track_drive_status_t status = {.state = TRACK_WAIT_WHITE};
static uint32_t white_sum[GRAY_CHANNEL_COUNT];
static uint8_t white_frames;
static uint8_t lost_frames;
static uint8_t auto_start_frames;
static gray_frame_t white_reference;
static gray_frame_t black_reference;

static void track_begin_white_capture(void)
{
    for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
        white_sum[i] = 0;
    }
    white_frames = 0;
    status.state = TRACK_CAPTURE_WHITE;
}

static void track_finish_calibration(void)
{
    status.state = line_follow_calibrate(&white_reference, &black_reference)
        ? TRACK_READY : TRACK_LOW_CONTRAST;
}

static void track_begin_running(void)
{
    line_follow_reset();
    lost_frames = 0;
    status.state = TRACK_RUNNING;
}

static void track_stop(track_drive_state_t next_state)
{
    motor_brake(MOTOR_A);
    motor_brake(MOTOR_B);
    line_follow_reset();
    lost_frames = 0;
    status.command = (line_follow_output_t) {0};
    status.state = next_state;
}

void track_drive_handle_keys(uint8_t keys)
{
    if ((keys & KEY_1) != 0U) {
        switch (status.state) {
            case TRACK_RUNNING:
            case TRACK_CAPTURE_WHITE:
                break;
            case TRACK_SWEEP_BLACK:
            case TRACK_LOW_CONTRAST:
                track_finish_calibration();
                break;
            default:
                track_begin_white_capture();
                break;
        }
    }
    if ((keys & KEY_2) != 0U &&
        (status.state == TRACK_READY || status.state == TRACK_LINE_LOST ||
         status.state == TRACK_ADC_ERROR)) {
        track_begin_running();
    }

    // Apply stop last when several press events arrive in the same scan.
    if ((keys & KEY_3) != 0U) {
        if (status.state == TRACK_RUNNING) {
            track_stop(TRACK_READY);
        } else if (status.state == TRACK_CAPTURE_WHITE ||
                   status.state == TRACK_SWEEP_BLACK || status.state == TRACK_LOW_CONTRAST) {
            status.state = TRACK_WAIT_WHITE;
        }
    }
}

void track_drive_on_frame(const gray_frame_t *frame, bool valid)
{
    if (!valid || frame == NULL) {
        if (status.state == TRACK_RUNNING) {
            track_stop(TRACK_ADC_ERROR);
        }
        return;
    }

    switch (status.state) {
        case TRACK_CAPTURE_WHITE:
            for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
                white_sum[i] += frame->raw[i];
            }
            if (++white_frames == WHITE_FRAME_COUNT) {
                for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
                    white_reference.raw[i] = white_sum[i] / WHITE_FRAME_COUNT;
                }
                black_reference = white_reference;
                status.state = TRACK_SWEEP_BLACK;
            }
            break;
        case TRACK_SWEEP_BLACK:
        case TRACK_LOW_CONTRAST:
            for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
                /* Keep the furthest reading from white in either polarity. */
                const int white = white_reference.raw[i];
                if (abs((int) frame->raw[i] - white) > abs((int) black_reference.raw[i] - white)) {
                    black_reference.raw[i] = frame->raw[i];
                }
            }
            break;
        case TRACK_RUNNING: {
            line_follow_output_t command = line_follow_step(frame, TRACK_BASE_DUTY);
            if (!command.line_found) {
                /* Keep the last command across one or two missed detections. */
                if (++lost_frames >= LOST_FRAME_LIMIT) {
                    track_stop(TRACK_LINE_LOST);
                }
                break;
            }
            lost_frames = 0;

            /* Scale both wheels together so the speed cap preserves steering. */
            const uint16_t peak = command.left > command.right ? command.left : command.right;
            if (peak > TRACK_MAX_DUTY) {
                command.left = (uint32_t) command.left * TRACK_MAX_DUTY / peak;
                command.right = (uint32_t) command.right * TRACK_MAX_DUTY / peak;
            }
            status.command = command;
            motor_set_speed(MOTOR_A, MOTOR_A_FORWARD_SIGN * (int16_t) command.left);
            motor_set_speed(MOTOR_B, MOTOR_B_FORWARD_SIGN * (int16_t) command.right);
            break;
        }
        default:
            break;
    }
}

void track_drive_init_auto(void)
{
    track_stop(TRACK_WAIT_WHITE);
    auto_start_frames = 0;
    for (unsigned int channel = 0; channel < GRAY_CHANNEL_COUNT; ++channel) {
        white_reference.raw[channel] = AUTO_WHITE_REFERENCE;
        black_reference.raw[channel] = AUTO_BLACK_REFERENCE;
    }
    track_finish_calibration();
}

void track_drive_on_auto_frame(const gray_frame_t *frame, bool valid)
{
    if (status.state == TRACK_READY) {
        /* Use the same line detection as the controller, with zero test duty. */
        if (!valid || frame == NULL || !line_follow_step(frame, 0U).line_found) {
            auto_start_frames = 0;
            return;
        }
        if (++auto_start_frames < AUTO_START_FRAME_COUNT) {
            return;
        }
        track_begin_running();
    }

    track_drive_on_frame(frame, valid);
}

track_drive_status_t track_drive_get_status(void)
{
    return status;
}
