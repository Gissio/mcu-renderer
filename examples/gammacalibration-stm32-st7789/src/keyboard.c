/*
 * MCU renderer
 * STM32 keyboard
 *
 * (C) 2023-2026 Gissio
 *
 * License: MIT
 */

#include <libopencm3/stm32/gpio.h>

#include "keyboard.h"

// Connections: each key connects its pin to ground

#define KEY_PORT GPIOA

static const uint16_t key_pins[KEY_NUM] = {
    GPIO8,  // KEY_LEFT
    GPIO9,  // KEY_RIGHT
    GPIO10, // KEY_UP
    GPIO11, // KEY_DOWN
};

void init_keyboard(void)
{
    for (uint32_t i = 0; i < KEY_NUM; i++)
    {
        // Selects the pull-up resistor
        gpio_set(KEY_PORT, key_pins[i]);
        gpio_set_mode(KEY_PORT,
                      GPIO_MODE_INPUT,
                      GPIO_CNF_INPUT_PULL_UPDOWN,
                      key_pins[i]);
    }
}

bool get_key_down(key_t index)
{
    return !gpio_get(KEY_PORT, key_pins[index]);
}
