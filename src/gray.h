#ifndef GRAY_H
#define GRAY_H

#include <stdbool.h>
#include <stdint.h>

#define GRAY_CHANNEL_COUNT 8U

typedef struct {
    uint16_t raw[GRAY_CHANNEL_COUNT]; /* CH1 through CH8 in address order. */
} gray_frame_t;

/*
 * After SYSCFG_DL_init(), read a channel from 1 to 8 on the main loop.
 * A successful read returns one unsigned 12-bit ADC value through raw.
 * Invalid arguments or a conversion failure leave the output untouched.
 */
bool gray_read_channel(uint8_t channel, uint16_t *raw);

/* Read all eight channels and replace the frame only on success. */
bool gray_read_frame(gray_frame_t *frame);

#endif
