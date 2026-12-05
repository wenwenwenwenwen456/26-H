#ifndef OLED_H
#define OLED_H

#include <stdbool.h>
#include <stdint.h>

#define OLED_HEIGHT_32 32U
#define OLED_HEIGHT_64 64U
#define OLED_TEXT_COLUMNS 21U

/* After SYSCFG_DL_init(), probe 0x3C/0x3D and initialize a 128-pixel-wide panel. */
bool oled_init(uint8_t height);

/* Queue a blank screen. Row and column coordinates are zero-based. */
void oled_clear(void);

/* Queue text, padding to the last text column. Lowercase uses uppercase glyphs. */
void oled_write_string(uint8_t row, uint8_t column, const char *text);

/* Queue a right-aligned signed decimal field. Overflowing fields show '#'. */
void oled_write_number(uint8_t row, uint8_t column, int32_t value, uint8_t width);

/* Send at most one changed cell per call. Returns false on an I2C failure. */
bool oled_update(void);

#endif
