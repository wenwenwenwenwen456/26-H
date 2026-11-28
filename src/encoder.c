/*
 * Dual quadrature encoder counts.
 * E1 uses TIMG8 QEI on PB10/PB11. E2 uses GPIO edge interrupts on PA29/PA30.
 * Interface: start both decoders, read cumulative counts, and set zero.
 */

#include "encoder.h"
#include "ti_msp_dl_config.h"

#define ENCODER_E2_PINS (GPIO_ENCODER_E2A_PIN | GPIO_ENCODER_E2B_PIN)

static uint16_t e1_previous;
static uint32_t e1_total;
static uint8_t e2_previous;
static volatile uint32_t e2_total;
static uint32_t e2_origin;

/* State is (A << 1) | B. Match TIMG8's positive sequence, 00-10-11-01-00. */
static const int8_t e2_transition[4][4] = {
    { 0, -1,  1,  0},
    { 1,  0,  0, -1},
    {-1,  0,  0,  1},
    { 0,  1, -1,  0},
};

static uint8_t encoder_e2_state(void)
{
    const uint32_t pins = DL_GPIO_readPins(GPIO_ENCODER_PORT, ENCODER_E2_PINS);
    const uint8_t a = (pins & GPIO_ENCODER_E2A_PIN) != 0U;
    const uint8_t b = (pins & GPIO_ENCODER_E2B_PIN) != 0U;
    return (uint8_t) ((a << 1U) | b);
}

static int32_t encoder_signed_count(uint32_t count)
{
    if (count <= INT32_MAX) {
        return (int32_t) count;
    }
    return -1 - (int32_t) (UINT32_MAX - count);
}

void encoder_init(void)
{
    DL_TimerG_startCounter(QEI_ENCODER_INST);
    encoder_zero();

    DL_GPIO_clearInterruptStatus(GPIO_ENCODER_PORT, ENCODER_E2_PINS);
    NVIC_ClearPendingIRQ(GPIO_ENCODER_INT_IRQN);
    e2_previous = encoder_e2_state();
    NVIC_EnableIRQ(GPIO_ENCODER_INT_IRQN);
}

encoder_counts_t encoder_read(void)
{
    const uint16_t current = (uint16_t) DL_TimerG_getTimerCount(QEI_ENCODER_INST);
    const uint16_t wrapped_delta = (uint16_t) (current - e1_previous);
    const int32_t delta = (wrapped_delta <= INT16_MAX) ?
        (int32_t) wrapped_delta : (int32_t) wrapped_delta - 65536L;

    e1_previous = current;
    e1_total += (uint32_t) delta;

    return (encoder_counts_t) {
        .e1 = encoder_signed_count(e1_total),
        .e2 = encoder_signed_count(e2_total - e2_origin),
    };
}

void encoder_zero(void)
{
    e1_previous = (uint16_t) DL_TimerG_getTimerCount(QEI_ENCODER_INST);
    e1_total = 0;
    // Snapshot the ISR-owned counter, leaving edges after this read intact.
    e2_origin = e2_total;
}

void GROUP1_IRQHandler(void)
{
    const uint32_t pending = DL_GPIO_getEnabledInterruptStatus(
        GPIO_ENCODER_PORT, ENCODER_E2_PINS);
    if (pending == 0U) {
        return;
    }

    DL_GPIO_clearInterruptStatus(GPIO_ENCODER_PORT, pending);
    const uint8_t current = encoder_e2_state();
    // Duplicate or two-bit transitions add zero. Resync to the latest state.
    e2_total += (uint32_t) e2_transition[e2_previous][current];
    e2_previous = current;
}
