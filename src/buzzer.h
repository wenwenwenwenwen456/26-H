#ifndef BUZZER_H
#define BUZZER_H

#include <stdint.h>

/* After SYSCFG_DL_init(), leave the buzzer silent. */
void buzzer_init(void);

/* Start or restart a timed beep. Zero duration silences the buzzer. */
void buzzer_beep(uint32_t now_ms, uint16_t duration_ms);

/* Service the beep from the main loop using the same millisecond clock. */
void buzzer_update(uint32_t now_ms);

/* Silence the buzzer immediately and cancel its timer. */
void buzzer_stop(void);

#endif
