/*
 * MCU renderer example
 * SDL system
 *
 * (C) 2023-2025 Gissio
 *
 * License: MIT
 */

#include "SDL.h"

#include "system.h"

void init_system(void)
{
}

void sleep(uint32_t value)
{
    SDL_Delay(value);
}

uint32_t get_time(void)
{
    return SDL_GetTicks();
}
