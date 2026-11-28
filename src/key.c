/*
 * Three active-low keys on PB6/PB7/PB8 with SysConfig pull-ups.
 * Interface: initialize, sample at 1 ms, read state, and take press events.
 */

#include "key.h"
#include "ti_msp_dl_config.h"

#define KEY_DEBOUNCE_MS 20U
#define KEY_INPUT_PINS (GPIO_KEYS_KEY1_PIN | GPIO_KEYS_KEY2_PIN | GPIO_KEYS_KEY3_PIN)

static const uint32_t key_pins[] = {
    GPIO_KEYS_KEY1_PIN,
    GPIO_KEYS_KEY2_PIN,
    GPIO_KEYS_KEY3_PIN,
};
#define KEY_COUNT (sizeof(key_pins) / sizeof(key_pins[0]))

static uint8_t differing_samples[KEY_COUNT];
static volatile uint8_t pressed_keys;
static volatile uint8_t press_events;

void key_init(void)
{
    pressed_keys = 0;
    press_events = 0;
    for (unsigned int index = 0; index < KEY_COUNT; ++index) {
        differing_samples[index] = 0;
    }
}

void key_tick_1ms(void)
{
    const uint32_t low_pins = ~DL_GPIO_readPins(GPIO_KEYS_PORT, KEY_INPUT_PINS);
    uint8_t stable = pressed_keys;

    for (unsigned int index = 0; index < KEY_COUNT; ++index) {
        const uint8_t bit = (uint8_t) (1U << index);
        const bool raw_pressed = (low_pins & key_pins[index]) != 0U;
        const bool stable_pressed = (stable & bit) != 0U;

        if (raw_pressed == stable_pressed) {
            differing_samples[index] = 0;
        } else if (++differing_samples[index] >= KEY_DEBOUNCE_MS) {
            differing_samples[index] = 0;
            stable ^= bit;
        }
    }

    press_events |= stable & (uint8_t) ~pressed_keys;
    pressed_keys = stable;
}

uint8_t key_get_pressed(void)
{
    return pressed_keys;
}

uint8_t key_take_press_events(void)
{
    if (press_events == 0U) {
        return 0;
    }

    // Protect the read and clear against a concurrent SysTick update.
    const uint32_t primask = __get_PRIMASK();
    __disable_irq();
    const uint8_t events = press_events;
    press_events = 0;
    __set_PRIMASK(primask);

    return events;
}
