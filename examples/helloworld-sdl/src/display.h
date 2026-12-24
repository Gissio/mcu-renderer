/*
 * MCU renderer example
 * SDL display
 *
 * (C) 2023-2025 Gissio
 *
 * License: MIT
 */

#if !defined(DISPLAY_H)
#define DISPLAY_H

#include "mcu-renderer-sdl.h"

#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

// Enable for monochrome output:
// #define DISPLAY_MONOCHROME

// Enable to draw text through a text buffer, as on the ST7789 and ILI9341:
// #define DISPLAY_TEXTBUFFER

void init_display(mr_t *mr);
void set_display(mr_t *mr, bool value);
void update_display(mr_t *mr);

#endif
