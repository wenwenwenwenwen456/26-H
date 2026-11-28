#ifndef ENCODER_H
#define ENCODER_H

#include <stdint.h>

typedef struct {
    int32_t e1;
    int32_t e2;
} encoder_counts_t;

/* Start both channels after SYSCFG_DL_init() and use their positions as zero. */
void encoder_init(void);

/*
 * Sample cumulative x4 counts from the main loop. Both channels count up
 * when A leads B. Call before E1 can move 32768 edges between reads.
 */
encoder_counts_t encoder_read(void);

/* Set the current positions as zero while keeping both decoders running. */
void encoder_zero(void);

#endif
