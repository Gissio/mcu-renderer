/*
 * MCU renderer
 * Promotional video benchmark
 *
 * Redraws two values of the video's application. benchmark.py runs it on an
 * emulated Cortex-M3 and counts the instructions between the start_count() and
 * stop_count() calls.
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

#include "mcu-renderer-st7789.h"

// Fonts created by generate-video.py
#include "font_numbers64.h"
#include "font_text12.h"

#define NO_INLINE __attribute__((noinline))

static uint8_t textbuffer[FONT_NUMBERS64_BOUNDINGBOX_WIDTH *
                          FONT_NUMBERS64_BOUNDINGBOX_HEIGHT];

// The different contents keep the compiler from merging these functions
NO_INLINE void start_count(void) { __asm__ volatile("nop"); }
NO_INLINE void stop_count(void) { __asm__ volatile("nop; nop"); }
NO_INLINE void finish(void) { __asm__ volatile("nop; nop; nop"); }
NO_INLINE void on_send(uint16_t value) { __asm__ volatile("" : : "r"(value)); }
NO_INLINE void on_send16(uint16_t value) { __asm__ volatile("nop" : : "r"(value)); }
static void on_sleep(uint32_t value) { (void)value; }
static void on_set_line(bool value) { (void)value; }

static void draw(mr_t *mr, const uint8_t *font, const char *str,
                 mr_rectangle_t rectangle, mr_point_t offset)
{
    start_count();
    mr_set_font(mr, font);
    mr_set_stroke_color(mr, MR_COLOR_WHITE);
    mr_set_fill_color(mr, MR_COLOR_BLACK);
    mr_draw_text(mr, str, &rectangle, &offset);
    stop_count();
}

void start(void)
{
    static mr_t mr;
    mr_st7789_init(&mr, 320, 240, MR_DISPLAY_ROTATION_0,
                   textbuffer, sizeof(textbuffer),
                   on_sleep, on_set_line, on_set_line, on_set_line,
                   on_send, on_send16);

    // The rectangles of the application
    draw(&mr, font_numbers64, "24.1", (mr_rectangle_t){49, 50, 184, 84},
         (mr_point_t){0, 72 - FONT_NUMBERS64_ASCENT});
    draw(&mr, font_text12, "612 ppm", (mr_rectangle_t){224, 208, 96, 32},
         (mr_point_t){0, 22 - FONT_TEXT12_ASCENT});
    finish();
}
