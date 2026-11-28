/*
 * Active-low buzzer on PB9 through a PNP transistor.
 * Interface: initialize, start or restart a timed beep, service, and stop.
 */

#include "buzzer.h"
#include "ti_msp_dl_config.h"

static uint32_t beep_start_ms;
static uint16_t beep_duration_ms;

void buzzer_init(void)
{
    buzzer_stop();
}

void buzzer_beep(uint32_t now_ms, uint16_t duration_ms)
{
    if (duration_ms == 0U) {
        buzzer_stop();
        return;
    }

    beep_start_ms = now_ms;
    beep_duration_ms = duration_ms;
    DL_GPIO_clearPins(GPIO_BUZZER_PORT, GPIO_BUZZER_OUTPUT_PIN);
}

void buzzer_update(uint32_t now_ms)
{
    if (beep_duration_ms != 0U && now_ms - beep_start_ms >= beep_duration_ms) {
        buzzer_stop();
    }
}

void buzzer_stop(void)
{
    DL_GPIO_setPins(GPIO_BUZZER_PORT, GPIO_BUZZER_OUTPUT_PIN);
    beep_duration_ms = 0;
}
