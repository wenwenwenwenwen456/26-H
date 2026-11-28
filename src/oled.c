/*
 * SSD1306 I2C text display. I2C0 uses PA0 (SDA) and PA1 (SCL).
 * Interface: initialize, clear, queue text and numbers, and service updates.
 */

#include "oled.h"
#include "ti_msp_dl_config.h"

#include <stddef.h>
#include <string.h>

#define OLED_ROWS_MAX 8U
#define OLED_ROW_CELLS (OLED_TEXT_COLUMNS + 1U)
#define OLED_GLYPH_COLUMNS 5U
#define OLED_CELL_PIXELS 6U
#define OLED_I2C_POLL_LIMIT 200U
#define OLED_CYCLES_PER_US (CPUCLK_FREQ / 1000000U)
#define OLED_I2C_ERRORS (DL_I2C_CONTROLLER_STATUS_ERROR | DL_I2C_CONTROLLER_STATUS_ARBITRATION_LOST)
#define OLED_I2C_ERROR_FLAGS (DL_I2C_INTERRUPT_CONTROLLER_NACK | \
                             DL_I2C_INTERRUPT_CONTROLLER_ARBITRATION_LOST)

/* Columns are vertical bitmaps, with the top pixel in bit 0. */
static const uint8_t font['Z' - ' ' + 1][OLED_GLYPH_COLUMNS] = {
    ['!' - ' '] = {0, 0, 0x5f, 0, 0},
    ['#' - ' '] = {0x14, 0x7f, 0x14, 0x7f, 0x14},
    ['%' - ' '] = {0x63, 0x13, 0x08, 0x64, 0x63},
    ['(' - ' '] = {0, 0x1c, 0x22, 0x41, 0},
    [')' - ' '] = {0, 0x41, 0x22, 0x1c, 0},
    ['+' - ' '] = {0x08, 0x08, 0x3e, 0x08, 0x08},
    [',' - ' '] = {0, 0x40, 0x60, 0, 0},
    ['-' - ' '] = {0x08, 0x08, 0x08, 0x08, 0x08},
    ['.' - ' '] = {0, 0, 0x60, 0, 0},
    ['/' - ' '] = {0x40, 0x30, 0x08, 0x06, 0x01},
    ['0' - ' '] = {0x3e, 0x41, 0x41, 0x41, 0x3e},
    ['1' - ' '] = {0, 0x42, 0x7f, 0x40, 0},
    ['2' - ' '] = {0x62, 0x51, 0x49, 0x49, 0x46},
    ['3' - ' '] = {0x22, 0x41, 0x49, 0x49, 0x36},
    ['4' - ' '] = {0x18, 0x14, 0x12, 0x7f, 0x10},
    ['5' - ' '] = {0x27, 0x45, 0x45, 0x45, 0x39},
    ['6' - ' '] = {0x3e, 0x49, 0x49, 0x49, 0x30},
    ['7' - ' '] = {0x01, 0x01, 0x71, 0x09, 0x07},
    ['8' - ' '] = {0x36, 0x49, 0x49, 0x49, 0x36},
    ['9' - ' '] = {0x06, 0x49, 0x49, 0x49, 0x3e},
    [':' - ' '] = {0, 0, 0x24, 0, 0},
    ['=' - ' '] = {0x14, 0x14, 0x14, 0x14, 0x14},
    ['?' - ' '] = {0x02, 0x01, 0x59, 0x09, 0x06},
    ['A' - ' '] = {0x7e, 0x11, 0x11, 0x11, 0x7e},
    ['B' - ' '] = {0x7f, 0x49, 0x49, 0x49, 0x36},
    ['C' - ' '] = {0x3e, 0x41, 0x41, 0x41, 0x22},
    ['D' - ' '] = {0x7f, 0x41, 0x41, 0x22, 0x1c},
    ['E' - ' '] = {0x7f, 0x49, 0x49, 0x49, 0x41},
    ['F' - ' '] = {0x7f, 0x09, 0x09, 0x09, 0x01},
    ['G' - ' '] = {0x3e, 0x41, 0x49, 0x49, 0x3a},
    ['H' - ' '] = {0x7f, 0x08, 0x08, 0x08, 0x7f},
    ['I' - ' '] = {0, 0x41, 0x7f, 0x41, 0},
    ['J' - ' '] = {0x20, 0x41, 0x41, 0x3f, 0x01},
    ['K' - ' '] = {0x7f, 0x08, 0x14, 0x22, 0x41},
    ['L' - ' '] = {0x7f, 0x40, 0x40, 0x40, 0x40},
    ['M' - ' '] = {0x7f, 0x02, 0x0c, 0x02, 0x7f},
    ['N' - ' '] = {0x7f, 0x06, 0x08, 0x30, 0x7f},
    ['O' - ' '] = {0x3e, 0x41, 0x41, 0x41, 0x3e},
    ['P' - ' '] = {0x7f, 0x09, 0x09, 0x09, 0x06},
    ['Q' - ' '] = {0x3e, 0x41, 0x51, 0x21, 0x5e},
    ['R' - ' '] = {0x7f, 0x09, 0x19, 0x29, 0x46},
    ['S' - ' '] = {0x26, 0x49, 0x49, 0x49, 0x32},
    ['T' - ' '] = {0x01, 0x01, 0x7f, 0x01, 0x01},
    ['U' - ' '] = {0x3f, 0x40, 0x40, 0x40, 0x3f},
    ['V' - ' '] = {0x0f, 0x30, 0x40, 0x30, 0x0f},
    ['W' - ' '] = {0x3f, 0x40, 0x30, 0x40, 0x3f},
    ['X' - ' '] = {0x63, 0x14, 0x08, 0x14, 0x63},
    ['Y' - ' '] = {0x03, 0x04, 0x78, 0x04, 0x03},
    ['Z' - ' '] = {0x61, 0x51, 0x49, 0x45, 0x43},
};

static uint8_t oled_address;
static uint8_t oled_rows;
static uint16_t oled_cursor;
static uint16_t oled_initial_cells;
static uint8_t oled_text[OLED_ROWS_MAX * OLED_ROW_CELLS];
static uint8_t oled_sent[OLED_ROWS_MAX * OLED_ROW_CELLS];

static bool oled_wait_idle(void)
{
    for (unsigned int poll = 0; poll < OLED_I2C_POLL_LIMIT; ++poll) {
        const uint32_t status = DL_I2C_getControllerStatus(I2C_OLED_INST);
        if ((status & DL_I2C_CONTROLLER_STATUS_IDLE) != 0U &&
            (status & DL_I2C_CONTROLLER_STATUS_BUSY_BUS) == 0U) {
            return true;
        }
        delay_cycles(10U * OLED_CYCLES_PER_US);
    }
    return false;
}

/* Packets include an SSD1306 control byte and fit in the eight-byte TX FIFO. */
static bool oled_send(const uint8_t *packet, uint8_t length)
{
    if (!oled_wait_idle()) {
        return false;
    }

    DL_I2C_flushControllerTXFIFO(I2C_OLED_INST);
    if (DL_I2C_fillControllerTXFIFO(I2C_OLED_INST, packet, length) != length) {
        return false;
    }

    DL_I2C_clearInterruptStatus(I2C_OLED_INST, OLED_I2C_ERROR_FLAGS);
    DL_I2C_startControllerTransfer(
        I2C_OLED_INST, oled_address, DL_I2C_CONTROLLER_DIRECTION_TX, length);
    // I2C_ERR_13 requires waiting three functional clock cycles before status reads.
    delay_cycles(4U * OLED_CYCLES_PER_US);
    if (oled_wait_idle() &&
        (DL_I2C_getControllerStatus(I2C_OLED_INST) & OLED_I2C_ERRORS) == 0U &&
        DL_I2C_getRawInterruptStatus(I2C_OLED_INST, OLED_I2C_ERROR_FLAGS) == 0U) {
        return true;
    }
    DL_I2C_resetControllerTransfer(I2C_OLED_INST);
    DL_I2C_flushControllerTXFIFO(I2C_OLED_INST);
    return false;
}

bool oled_init(uint8_t height)
{
    oled_rows = 0;
    if (height != OLED_HEIGHT_32 && height != OLED_HEIGHT_64) {
        return false;
    }

    delay_cycles(10000U * OLED_CYCLES_PER_US);
    const uint8_t display_off[] = {0x00, 0xae};
    oled_address = 0x3c;
    if (!oled_send(display_off, sizeof(display_off))) {
        oled_address = 0x3d;
        if (!oled_send(display_off, sizeof(display_off))) {
            return false;
        }
    }

    // Set the clock, multiplex ratio, display offset and start line.
    const uint8_t panel[] = {0x00, 0xd5, 0x80, 0xa8, height - 1U, 0xd3, 0x00, 0x40};
    // Enable the charge pump and select page addressing and panel orientation.
    const uint8_t addressing[] = {0x00, 0x8d, 0x14, 0x20, 0x02, 0xa1, 0xc8};
    const uint8_t drive[] = {
        0x00, 0xda, (height == OLED_HEIGHT_64) ? 0x12 : 0x02,
        0x81, 0x7f, 0xd9, 0xf1
    };
    const uint8_t normal[] = {0x00, 0xdb, 0x20, 0xa4, 0xa6, 0x2e};

    if (!oled_send(panel, sizeof(panel)) || !oled_send(addressing, sizeof(addressing)) ||
        !oled_send(drive, sizeof(drive)) || !oled_send(normal, sizeof(normal))) {
        return false;
    }

    oled_rows = height / 8U;
    oled_cursor = 0;
    oled_initial_cells = oled_rows * OLED_ROW_CELLS;
    memset(oled_sent, 0xff, sizeof(oled_sent));
    oled_clear();
    return true;
}

void oled_clear(void)
{
    memset(oled_text, ' ', sizeof(oled_text));
}

void oled_write_string(uint8_t row, uint8_t column, const char *text)
{
    if (row >= oled_rows || text == NULL) {
        return;
    }

    while (column < OLED_TEXT_COLUMNS && *text != '\0') {
        uint8_t character = (uint8_t) *text++;
        if (character >= 'a' && character <= 'z') {
            character -= 'a' - 'A';
        }
        if (character < ' ' || character > 'Z') {
            character = '?';
        }
        oled_text[row * OLED_ROW_CELLS + column++] = character;
    }
}

void oled_write_number(uint8_t row, uint8_t column, int32_t value, uint8_t width)
{
    if (row >= oled_rows || column >= OLED_TEXT_COLUMNS || width == 0U) {
        return;
    }
    if (width > OLED_TEXT_COLUMNS - column) {
        width = OLED_TEXT_COLUMNS - column;
    }

    uint8_t *field = &oled_text[row * OLED_ROW_CELLS + column];
    memset(field, ' ', width);
    uint32_t magnitude = (value < 0) ? 0U - (uint32_t) value : (uint32_t) value;
    uint8_t remaining = width;
    do {
        field[--remaining] = '0' + magnitude % 10U;
        magnitude /= 10U;
    } while (magnitude != 0U && remaining != 0U);

    if (magnitude != 0U || (value < 0 && remaining == 0U)) {
        memset(field, '#', width);
    } else if (value < 0) {
        field[remaining - 1U] = '-';
    }
}

static bool oled_send_cell(uint16_t index)
{
    const uint8_t row = index / OLED_ROW_CELLS;
    const uint8_t column = index % OLED_ROW_CELLS;
    const uint8_t pixel = column * OLED_CELL_PIXELS;
    const uint8_t position[] = {0x00, 0xb0U | row, pixel & 0x0fU, 0x10U | (pixel >> 4U)};
    uint8_t data[OLED_CELL_PIXELS + 1U] = {0x40};

    if (column == OLED_TEXT_COLUMNS) {
        // The last two pixels of a 128-pixel line sit past the last text cell.
        return oled_send(position, sizeof(position)) && oled_send(data, 3U);
    }

    const uint8_t character = oled_text[index];
    const uint8_t *glyph = font['?' - ' '];
    const uint8_t *candidate = font[character - ' '];
    if (character == ' ' || memcmp(candidate, font[0], OLED_GLYPH_COLUMNS) != 0) {
        glyph = candidate;
    }
    memcpy(&data[1], glyph, OLED_GLYPH_COLUMNS);
    return oled_send(position, sizeof(position)) && oled_send(data, sizeof(data));
}

bool oled_update(void)
{
    const uint16_t cells = oled_rows * OLED_ROW_CELLS;
    for (uint16_t searched = 0; searched < cells; ++searched) {
        const uint16_t index = oled_cursor;
        oled_cursor = (index + 1U == cells) ? 0U : index + 1U;
        if (oled_sent[index] == oled_text[index]) {
            continue;
        }
        if (!oled_send_cell(index)) {
            oled_cursor = index;
            return false;
        }
        if (oled_initial_cells == 1U) {
            const uint8_t display_on[] = {0x00, 0xaf};
            if (!oled_send(display_on, sizeof(display_on))) {
                oled_cursor = index;
                return false;
            }
        }
        oled_sent[index] = oled_text[index];
        if (oled_initial_cells > 0U) {
            --oled_initial_cells;
        }
        break;
    }
    return oled_rows != 0U;
}
