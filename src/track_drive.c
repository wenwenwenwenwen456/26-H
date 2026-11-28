/*
 * Application control from CH1-CH8 gray sensors to motors A (left) and B (right).
 * Interface: handle calibration/start/stop keys, process one frame, read status.
 */

#include "track_drive.h"
#include "key.h"
#include "motor.h"

#include <stddef.h>
#include <stdlib.h>

#define WHITE_FRAME_COUNT 8U
#define TRACK_BASE_DUTY 200U
/* Set either sign to -1 if positive driver duty turns that wheel backwards. */
#define MOTOR_A_FORWARD_SIGN 1
#define MOTOR_B_FORWARD_SIGN 1

static track_drive_status_t status = {.state = TRACK_WAIT_WHITE};
static uint32_t white_sum[GRAY_CHANNEL_COUNT];
static uint8_t white_frames;
static gray_frame_t white_reference;
static gray_frame_t black_reference;

static void track_stop(track_drive_state_t next_state)
{
    motor_brake(MOTOR_A);
    motor_brake(MOTOR_B);
    line_follow_reset();
    status.command = (line_follow_output_t) {0};
    status.state = next_state;
}

void track_drive_handle_keys(uint8_t keys)
{
    if ((keys & KEY_3) != 0U) {
        if (status.state == TRACK_RUNNING) {
            track_stop(TRACK_READY);
        } else if (status.state == TRACK_CAPTURE_WHITE ||
                   status.state == TRACK_SWEEP_BLACK || status.state == TRACK_LOW_CONTRAST) {
            status.state = TRACK_WAIT_WHITE;
        }
        return;
    }

    if ((keys & KEY_1) != 0U) {
        switch (status.state) {
            case TRACK_RUNNING:
            case TRACK_CAPTURE_WHITE:
                break;
            case TRACK_SWEEP_BLACK:
            case TRACK_LOW_CONTRAST:
                status.state = line_follow_calibrate(&white_reference, &black_reference)
                    ? TRACK_READY : TRACK_LOW_CONTRAST;
                break;
            default:
                for (unsigned int i = 0; i < GRAY_CHANNEL_COUNT; ++i) {
                    white_sum[i] = 0;
                }
                white_frames = 0;
                status.state = TRACK_CAPTURE_WHITE;
                break;
        }
    } else if ((keys & KEY_2) != 0U &&
               (status.state == TRACK_READY || status.state == TRACK_LINE_LOST ||
                status.state == TRACK_ADC_ERROR)) {
        line_follow_reset();
        status.state = TRACK_RUNNING;
    }
}

void track_drive_on_frame(const gray_frame_t *frame)
{
    if (frame == NULL) {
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
        case TRACK_RUNNING:
            status.command = line_follow_step(frame, TRACK_BASE_DUTY);
            if (!status.command.line_found) {
                track_stop(TRACK_LINE_LOST);
                break;
            }
            motor_set_speed(MOTOR_A, MOTOR_A_FORWARD_SIGN * (int16_t) status.command.left);
            motor_set_speed(MOTOR_B, MOTOR_B_FORWARD_SIGN * (int16_t) status.command.right);
            break;
        default:
            break;
    }
}

track_drive_status_t track_drive_get_status(void)
{
    return status;
}
