#ifndef TRACK_DRIVE_H
#define TRACK_DRIVE_H

#include "line_follow.h"

typedef enum {
    TRACK_WAIT_WHITE,
    TRACK_CAPTURE_WHITE,
    TRACK_SWEEP_BLACK,
    TRACK_LOW_CONTRAST,
    TRACK_READY,
    TRACK_RUNNING,
    TRACK_LINE_LOST,
    TRACK_ADC_ERROR
} track_drive_state_t;

typedef struct {
    track_drive_state_t state;
    line_follow_output_t command;
} track_drive_status_t;

/* After motor_init(), handle debounced KEY1/KEY2/KEY3 events in the main loop. */
void track_drive_handle_keys(uint8_t keys);

/* Call once per 10 ms scan. The frame is read only when valid is true and frame is non-NULL. */
void track_drive_on_frame(const gray_frame_t *frame, bool valid);

/* After motor_init(), load the measured gray references and arm automatic start. */
void track_drive_init_auto(void);

/* Call once per scan. Start when three consecutive fresh frames see the line. */
void track_drive_on_auto_frame(const gray_frame_t *frame, bool valid);

/* Read the current state and commanded forward duty for display or debugging. */
track_drive_status_t track_drive_get_status(void);

#endif
