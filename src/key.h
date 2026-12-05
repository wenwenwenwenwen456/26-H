#ifndef KEY_H
#define KEY_H

#include <stdint.h>

#define KEY_1 (1U << 0)
#define KEY_2 (1U << 1)
#define KEY_3 (1U << 2)

/* Reset the scanner after SYSCFG_DL_init() and before starting SysTick. */
void key_init(void);

/* Sample all three inputs once. Call from the 1 ms tick handler. */
void key_tick_1ms(void);

/* From the main loop, read and clear pending debounced press bits. */
uint8_t key_take_press_events(void);

#endif
