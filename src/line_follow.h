#ifndef LINE_FOLLOW_H
#define LINE_FOLLOW_H

#include "gray.h"

typedef struct {
    bool line_found;
    int16_t position;   /* Sensor pitches x 1000, positive to the right. */
    uint16_t left;      /* Forward duty, in parts per thousand, for motor A. */
    uint16_t right;     /* Forward duty, in parts per thousand, for motor B. */
} line_follow_output_t;

/* References contain per-channel readings for white and black, CH1 on the left. */
bool line_follow_calibrate(const gray_frame_t *white, const gray_frame_t *black);

/* Clear PD history while keeping calibration, e.g. before restarting. */
void line_follow_reset(void);

/*
 * Call once per fresh frame at a fixed 10 ms interval.
 * Missing frames, invalid calibration and lost line produce zero duty.
 */
line_follow_output_t line_follow_step(const gray_frame_t *frame, uint16_t base_duty);

#endif
