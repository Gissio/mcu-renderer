/*
 * MCU renderer example
 * Hello world
 *
 * Says hello in several languages, over a running stopwatch. Shows:
 *
 * - Anti-aliased text in several sizes, and icons
 * - Unicode text, with a font that has only the characters it needs
 * - Updates without flicker: each pixel is drawn once, and only when its part of
 *   the screen changes
 *
 * (C) 2023-2026 Gissio
 *
 * License: MIT
 */

#include <stdbool.h>
#include <stdint.h>

#include "display.h"
#include "system.h"

#include "font_greetings24_4bpp.h"
#include "greetings.h"

#include "mcu-renderer-fonts/font_material_symbolsR12_4bpp.h"
#include "mcu-renderer-fonts/font_robotoM12_4bpp.h"
#include "mcu-renderer-fonts/font_robotoM48_4bpp.h"

// Colors (0xRRGGBB)
#define COLOR_BACKGROUND 0x101010
#define COLOR_STATUSBAR 0x18202a
#define COLOR_TEXT 0xf0f4f8
#define COLOR_DIM 0x8a94a3
#define COLOR_GREEN 0x40c47c
#define COLOR_ORANGE 0xff9a26

#define ICON_BATTERY "\xee\x86\xa4" // U+E1A4

// Times in milliseconds
#define GREETING_TIME 3000
#define FADE_TIME 400
#define FADE_STEPS 16

// Screen layout: rectangles that don't overlap
static const mr_rectangle_t margin_rectangle = {0, 0, 40, 36};
static const mr_rectangle_t title_rectangle = {40, 0, DISPLAY_WIDTH - 80, 36};
static const mr_rectangle_t battery_rectangle = {DISPLAY_WIDTH - 40, 0, 40, 36};
static const mr_rectangle_t greeting_rectangle = {0, 36, DISPLAY_WIDTH, 70};
static const mr_rectangle_t language_rectangle = {0, 106, DISPLAY_WIDTH, 26};
static const mr_rectangle_t stopwatch_rectangle = {0, 132, DISPLAY_WIDTH, 100};
static const mr_rectangle_t progress_rectangle = {0, 232, DISPLAY_WIDTH, 8};

// In the order of the greetings
static const char *const languages[GREETING_NUM] = {
    "English", "Spanish", "Greek", "French",
    "Russian", "Turkish", "Vietnamese", "Polish"};

static mr_t mr;

// Draws UTF-8 text, centered in a rectangle. Also fills the rest of the rectangle
static void draw_centered_text(const char *str,
                               const mr_rectangle_t *rectangle,
                               const uint8_t *font,
                               mr_color_t color,
                               mr_color_t background)
{
    const uint8_t *text = (const uint8_t *)str;

    mr_set_font(&mr, font);
    mr_set_stroke_color(&mr, color);
    mr_set_fill_color(&mr, background);

    mr_point_t offset;
    offset.x = (rectangle->width - mr_get_utf8_text_width(&mr, text)) / 2;
    offset.y = (rectangle->height - mr_get_line_height(&mr)) / 2;

    mr_draw_utf8_text(&mr, text, rectangle, &offset);
}

// Returns a color between the background (step 0) and color (step FADE_STEPS)
static mr_color_t get_fade_color(uint32_t color, uint32_t step)
{
    uint32_t faded_color = 0;

    for (uint32_t shift = 0; shift < 24; shift += 8)
    {
        uint32_t from = (COLOR_BACKGROUND >> shift) & 0xff;
        uint32_t to = (color >> shift) & 0xff;

        faded_color |= ((from * (FADE_STEPS - step) + to * step) / FADE_STEPS)
                       << shift;
    }

    return mr_get_color(faded_color);
}

static void draw_statusbar(void)
{
    mr_set_fill_color(&mr, mr_get_color(COLOR_STATUSBAR));
    mr_draw_rectangle(&mr, &margin_rectangle);
    draw_centered_text("mcu-renderer", &title_rectangle, font_robotoM12_4bpp,
                       mr_get_color(COLOR_TEXT), mr_get_color(COLOR_STATUSBAR));
    draw_centered_text(ICON_BATTERY, &battery_rectangle, font_material_symbolsR12_4bpp,
                       mr_get_color(COLOR_GREEN), mr_get_color(COLOR_STATUSBAR));
}

// Fades each greeting in and out by changing the text color
static void update_greeting(uint32_t time)
{
    static uint32_t last_index = UINT32_MAX;
    static uint32_t last_step = UINT32_MAX;

    uint32_t index = (time / GREETING_TIME) % GREETING_NUM;
    uint32_t start = time % GREETING_TIME;
    uint32_t end = GREETING_TIME - start;
    uint32_t nearest = (start < end) ? start : end;
    uint32_t step = (nearest < FADE_TIME) ? nearest * FADE_STEPS / FADE_TIME
                                          : FADE_STEPS;

    if ((index == last_index) && (step == last_step))
        return;
    last_index = index;
    last_step = step;

    draw_centered_text(greetings[index], &greeting_rectangle, font_greetings24_4bpp,
                       get_fade_color(COLOR_TEXT, step),
                       mr_get_color(COLOR_BACKGROUND));
    draw_centered_text(languages[index], &language_rectangle, font_robotoM12_4bpp,
                       get_fade_color(COLOR_DIM, step),
                       mr_get_color(COLOR_BACKGROUND));
}

// Draws the new time directly over the old one
static void update_stopwatch(uint32_t time)
{
    static uint32_t last_tenths = UINT32_MAX;

    uint32_t tenths = time / 100;
    if (tenths == last_tenths)
        return;
    last_tenths = tenths;

    uint32_t seconds = tenths / 10;
    uint32_t minutes = seconds / 60;

    char str[] = "00:00.0";
    str[0] += (minutes / 10) % 10;
    str[1] += minutes % 10;
    str[3] += (seconds % 60) / 10;
    str[4] += seconds % 10;
    str[6] += tenths % 10;

    draw_centered_text(str, &stopwatch_rectangle, font_robotoM48_4bpp,
                       mr_get_color(COLOR_ORANGE), mr_get_color(COLOR_BACKGROUND));
}

// Shows the progress towards the next greeting
static void update_progress(uint32_t time)
{
    static int16_t last_width = -1;

    int16_t width = (time % GREETING_TIME) * DISPLAY_WIDTH / GREETING_TIME;
    if (width == last_width)
        return;
    last_width = width;

    mr_rectangle_t rectangle = progress_rectangle;
    rectangle.width = width;
    mr_set_fill_color(&mr, mr_get_color(COLOR_GREEN));
    mr_draw_rectangle(&mr, &rectangle);

    rectangle.x = width;
    rectangle.width = progress_rectangle.width - width;
    mr_set_fill_color(&mr, mr_get_color(COLOR_STATUSBAR));
    mr_draw_rectangle(&mr, &rectangle);
}

static void update_screen(void)
{
    uint32_t time = get_time();

    update_greeting(time);
    update_stopwatch(time);
    update_progress(time);
}

int main(void)
{
    init_system();
    init_display(&mr);

    // Draw the first screen before turning on the display
    draw_statusbar();
    update_screen();
    set_display(&mr, true);

    while (true)
    {
        update_screen();
        update_display(&mr);
    }
}
