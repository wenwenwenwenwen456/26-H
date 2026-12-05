/*
 * YB-MVX05 multiplexed reflectance sensor.
 * PB23/PB26/PB27 select the channel. PB25 feeds ADC0 channel 4.
 * Interface: read one channel or a complete frame of unsigned raw values.
 */

#include "gray.h"
#include "ti_msp_dl_config.h"

#include <stddef.h>

#define GRAY_ADDRESS_PINS (GPIO_GRAY_AD0_PIN | GPIO_GRAY_AD1_PIN | GPIO_GRAY_AD2_PIN)
#define GRAY_CYCLES_PER_US (CPUCLK_FREQ / 1000000U)
#define GRAY_SETTLE_US 20U
#define GRAY_ADC_MAX_POLLS 100U
#define GRAY_ADC_READY DL_ADC12_INTERRUPT_MEM0_RESULT_LOADED

static void gray_select_channel(uint8_t address)
{
    uint32_t high_pins = ((address & 1U) ? GPIO_GRAY_AD0_PIN : 0U) |
                         ((address & 2U) ? GPIO_GRAY_AD1_PIN : 0U) |
                         ((address & 4U) ? GPIO_GRAY_AD2_PIN : 0U);

    DL_GPIO_clearPins(GPIO_GRAY_PORT, GRAY_ADDRESS_PINS & ~high_pins);
    DL_GPIO_setPins(GPIO_GRAY_PORT, high_pins);
    delay_cycles(GRAY_SETTLE_US * GRAY_CYCLES_PER_US);
}

static bool gray_read_channel_raw(uint8_t address, uint16_t *raw)
{
    for (unsigned int poll = 0;
         (DL_ADC12_getStatus(ADC_GRAY_INST) & DL_ADC12_STATUS_CONVERSION_ACTIVE) != 0U;
         ++poll) {
        if (poll == GRAY_ADC_MAX_POLLS) {
            return false;
        }
        delay_cycles(GRAY_CYCLES_PER_US);
    }

    gray_select_channel(address);
    DL_ADC12_clearInterruptStatus(ADC_GRAY_INST, GRAY_ADC_READY);
    DL_ADC12_enableConversions(ADC_GRAY_INST);
    DL_ADC12_startConversion(ADC_GRAY_INST);

    for (unsigned int poll = 0; poll < GRAY_ADC_MAX_POLLS; ++poll) {
        if (DL_ADC12_getRawInterruptStatus(ADC_GRAY_INST, GRAY_ADC_READY) != 0U) {
            *raw = DL_ADC12_getMemResult(ADC_GRAY_INST, ADC_GRAY_ADCMEM_0);
            return true;
        }
        delay_cycles(GRAY_CYCLES_PER_US);
    }

    DL_ADC12_stopConversion(ADC_GRAY_INST);
    DL_ADC12_disableConversions(ADC_GRAY_INST);
    return false;
}

bool gray_read_channel(uint8_t channel, uint16_t *raw)
{
    if (channel == 0U || channel > GRAY_CHANNEL_COUNT || raw == NULL) {
        return false;
    }
    return gray_read_channel_raw(channel - 1U, raw);
}

bool gray_read_frame(gray_frame_t *frame)
{
    if (frame == NULL) {
        return false;
    }

    gray_frame_t samples;
    for (uint8_t index = 0; index < GRAY_CHANNEL_COUNT; ++index) {
        if (!gray_read_channel_raw(index, &samples.raw[index])) {
            return false;
        }
    }

    *frame = samples;
    return true;
}
