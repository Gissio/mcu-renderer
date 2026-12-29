/*
 * MCU renderer
 * ST7789 gamma settings
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

#if !defined(GAMMA_H)
#define GAMMA_H

#include <stdint.h>

#include "mcu-renderer.h"

#define GAMMA_REGISTER_NUM 14
#define GAMMA_PARAMETER_NUM 18

typedef enum
{
    GAMMA_POSITIVE, // PVGAMCTRL
    GAMMA_NEGATIVE, // NVGAMCTRL
    GAMMA_POLARITY_NUM,
} gamma_polarity_t;

// Register values, in the order in which they are sent
extern uint8_t gamma_registers[GAMMA_POLARITY_NUM][GAMMA_REGISTER_NUM];

const char *get_gamma_name(uint32_t index);
uint8_t get_gamma(uint32_t index, gamma_polarity_t polarity);

// Adds delta to both polarities of a parameter, to keep them balanced. Does
// nothing if either would go out of range.
void change_gamma(uint32_t index, int32_t delta);

// Sends the registers to the display
void send_gamma(mr_t *mr);

#endif
