/*
 * MCU renderer
 * ST7789 gamma settings
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

#include "gamma.h"

#include "mcu-renderer-st7789.h"

// Initial values. Replace them to continue from an earlier calibration
uint8_t gamma_registers[GAMMA_POLARITY_NUM][GAMMA_REGISTER_NUM] = {
    {0xd0, 0x00, 0x02, 0x07, 0x0b, 0x1a, 0x31,
     0x54, 0x40, 0x29, 0x12, 0x12, 0x12, 0x17},
    {0xd0, 0x00, 0x02, 0x07, 0x05, 0x25, 0x2d,
     0x44, 0x44, 0x1c, 0x18, 0x16, 0x1c, 0x1d},
};

// Some registers hold two parameters
static const struct
{
    const char *name;
    uint8_t register_index;
    uint8_t shift;
    uint8_t max;
} gamma_parameters[GAMMA_PARAMETER_NUM] = {
    {"V0", 0, 0, 15},
    {"V1", 1, 0, 63},
    {"V2", 2, 0, 63},
    {"V4", 3, 0, 31},
    {"V6", 4, 0, 31},
    {"V13", 5, 0, 15},
    {"V20", 6, 0, 127},
    {"V27", 7, 0, 7},
    {"V36", 7, 4, 7},
    {"V43", 8, 0, 127},
    {"V50", 9, 0, 15},
    {"V57", 10, 0, 31},
    {"V59", 11, 0, 31},
    {"V61", 12, 0, 63},
    {"V62", 13, 0, 63},
    {"V63", 0, 4, 15},
    {"JP0", 5, 4, 3},
    {"JP1", 9, 4, 3},
};

const char *get_gamma_name(uint32_t index)
{
    return gamma_parameters[index].name;
}

uint8_t get_gamma(uint32_t index, gamma_polarity_t polarity)
{
    uint8_t value = gamma_registers[polarity][gamma_parameters[index].register_index];

    return (value >> gamma_parameters[index].shift) & gamma_parameters[index].max;
}

void change_gamma(uint32_t index, int32_t delta)
{
    int32_t max = gamma_parameters[index].max;

    for (uint32_t i = 0; i < GAMMA_POLARITY_NUM; i++)
    {
        int32_t value = get_gamma(index, i) + delta;
        if ((value < 0) || (value > max))
            return;
    }

    // Neither value overflows, so this doesn't change the other bits
    for (uint32_t i = 0; i < GAMMA_POLARITY_NUM; i++)
        gamma_registers[i][gamma_parameters[index].register_index] +=
            delta * (1 << gamma_parameters[index].shift);
}

void send_gamma(mr_t *mr)
{
    static const uint8_t commands[GAMMA_POLARITY_NUM] = {
        MR_ST7789_PVGAMCTRL,
        MR_ST7789_NVGAMCTRL,
    };

    for (uint32_t i = 0; i < GAMMA_POLARITY_NUM; i++)
    {
        // Each entry has two bytes, except MR_END()
        uint8_t sequence[2 * (1 + GAMMA_REGISTER_NUM) + 1] = {
            MR_SEND_COMMAND(commands[i])};
        uint8_t *entry = sequence + 2;

        for (uint32_t j = 0; j < GAMMA_REGISTER_NUM; j++)
        {
            *entry++ = MR_SEQ_SEND_DATA;
            *entry++ = gamma_registers[i][j];
        }
        *entry = MR_END();

        mr_send_sequence(mr, sequence);
    }
}
