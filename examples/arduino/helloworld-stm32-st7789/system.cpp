/*
 * MCU renderer
 * Arduino system code
 *
 * (C) 2023-2025 Gissio
 *
 * License: MIT
 */

#include <Arduino.h>

#include "system.h"

void init_system(void)
{
}

void sleep(uint32_t value)
{
  delay(value);
}

uint32_t get_time(void)
{
  return millis();
}
