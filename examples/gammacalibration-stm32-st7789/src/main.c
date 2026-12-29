/*
 * MCU renderer example
 * ST7789 gamma calibration
 *
 * Shows a test pattern while you change the gamma settings with four keys, and
 * then the register values to copy to your firmware. See README.md.
 *
 * (C) 2023-2026 Gissio
 *
 * License: MIT
 */

#include <stdbool.h>
#include <stdint.h>

#include "display.h"
#include "gamma.h"
#include "keyboard.h"
#include "system.h"

#include "mcu-renderer-fonts/font_robotoM12_4bpp.h"
#include "mcu-renderer-fonts/font_robotoM18_4bpp.h"

#define LEVEL_NUM 64

// Screen layout, from top to bottom
#define PATCH_NUM 8
#define PATCH_WIDTH (DISPLAY_WIDTH / PATCH_NUM)
#define PATCH_HEIGHT 80
#define STRIPES_WIDTH 24
#define STRIPES_HEIGHT 48

#define RAMP_Y PATCH_HEIGHT
#define RAMP_HEIGHT 22
#define RAMP_NUM 4

#define SAMPLE_Y (RAMP_Y + RAMP_NUM * RAMP_HEIGHT)
#define SAMPLE_HEIGHT 32

#define STATUS_Y (SAMPLE_Y + SAMPLE_HEIGHT)
#define STATUS_HEIGHT (DISPLAY_HEIGHT - STATUS_Y)

// Times in milliseconds
#define KEY_DEBOUNCE_TIME 20
#define KEY_REPEAT_DELAY 400
#define KEY_REPEAT_TIME 80

// The solid gray has the average light of the two stripe grays at gamma 2.2.
// Levels go from 0 to 63.
static const struct
{
    uint8_t light_stripe;
    uint8_t dark_stripe;
    uint8_t solid;
} patches[PATCH_NUM] = {
    {15, 2, 11},
    {24, 7, 18},
    {31, 7, 23},
    {41, 4, 30},
    {49, 7, 36},
    {60, 17, 45},
    {63, 34, 51},
    {63, 50, 57},
};

static mr_t mr;

static mr_color_t get_gray(uint32_t level)
{
    return ((level >> 1) << 11) | (level << 5) | (level >> 1);
}

static void draw_rectangle(int16_t x, int16_t y, int16_t width, int16_t height,
                           mr_color_t color)
{
    mr_rectangle_t rectangle = {x, y, width, height};

    mr_set_fill_color(&mr, color);
    mr_draw_rectangle(&mr, &rectangle);
}

// Draws text centered in a rectangle, in the current colors
static void draw_text(const char *text, const uint8_t *font,
                      int16_t x, int16_t y, int16_t width, int16_t height)
{
    mr_set_font(&mr, font);

    mr_rectangle_t rectangle = {x, y, width, height};
    mr_point_t offset = {(width - mr_get_text_width(&mr, text)) / 2,
                         (height - mr_get_line_height(&mr)) / 2};
    mr_draw_text(&mr, text, &rectangle, &offset);
}

// Stripes surrounded by a solid gray. Seen from a distance, the stripes blend and
// match the solid gray when the gamma is 2.2.
static void draw_patches(void)
{
    // The stripes are horizontal because the panel, which is mounted sideways,
    // then keeps the voltage of each column constant and shows exact levels
    static uint8_t stripes[STRIPES_HEIGHT][STRIPES_WIDTH / 8];
    for (uint32_t y = 0; y < STRIPES_HEIGHT; y += 2)
        for (uint32_t x = 0; x < STRIPES_WIDTH / 8; x++)
            stripes[y][x] = 0xff;

    const int16_t margin_x = (PATCH_WIDTH - STRIPES_WIDTH) / 2;
    const int16_t margin_y = (PATCH_HEIGHT - STRIPES_HEIGHT) / 2;

    for (uint32_t i = 0; i < PATCH_NUM; i++)
    {
        int16_t x = i * PATCH_WIDTH;
        mr_color_t solid = get_gray(patches[i].solid);

        draw_rectangle(x, 0, PATCH_WIDTH, margin_y, solid);
        draw_rectangle(x, margin_y, margin_x, STRIPES_HEIGHT, solid);
        draw_rectangle(x + PATCH_WIDTH - margin_x, margin_y,
                       margin_x, STRIPES_HEIGHT, solid);
        draw_rectangle(x, PATCH_HEIGHT - margin_y, PATCH_WIDTH, margin_y, solid);

        mr_rectangle_t rectangle = {x + margin_x, margin_y,
                                    STRIPES_WIDTH, STRIPES_HEIGHT};
        mr_set_stroke_color(&mr, get_gray(patches[i].light_stripe));
        mr_set_fill_color(&mr, get_gray(patches[i].dark_stripe));
        mr_draw_bitmap(&mr, &rectangle, stripes[0]);
    }
}

// Gray, red, green and blue, from dark to light
static void draw_ramps(void)
{
    static const mr_color_t masks[RAMP_NUM] = {0xffff, 0xf800, 0x07e0, 0x001f};
    const int16_t width = DISPLAY_WIDTH / LEVEL_NUM;

    for (uint32_t i = 0; i < RAMP_NUM; i++)
        for (uint32_t level = 0; level < LEVEL_NUM; level++)
            draw_rectangle(level * width, RAMP_Y + i * RAMP_HEIGHT,
                           width, RAMP_HEIGHT, get_gray(level) & masks[i]);
}

// Anti-aliased text, light on dark and dark on light
static void draw_samples(void)
{
    const int16_t width = DISPLAY_WIDTH / 2;

    mr_set_stroke_color(&mr, MR_COLOR_WHITE);
    mr_set_fill_color(&mr, MR_COLOR_BLACK);
    draw_text("Smooth text 123", font_robotoM12_4bpp,
              0, SAMPLE_Y, width, SAMPLE_HEIGHT);

    mr_set_stroke_color(&mr, MR_COLOR_BLACK);
    mr_set_fill_color(&mr, MR_COLOR_WHITE);
    draw_text("Smooth text 123", font_robotoM12_4bpp,
              width, SAMPLE_Y, width, SAMPLE_HEIGHT);
}

// Writes a number from 0 to 127 and returns the end of the text
static char *write_number(char *text, uint32_t value)
{
    if (value >= 100)
        *text++ = '0' + value / 100;
    if (value >= 10)
        *text++ = '0' + (value / 10) % 10;
    *text++ = '0' + value % 10;
    *text = '\0';

    return text;
}

// Name and positive and negative values of the selected parameter
static void draw_status(uint32_t index)
{
    char positive[8] = "P ";
    char negative[8] = "N ";
    write_number(positive + 2, get_gamma(index, GAMMA_POSITIVE));
    write_number(negative + 2, get_gamma(index, GAMMA_NEGATIVE));

    const char *texts[] = {get_gamma_name(index), positive, negative};
    const int16_t width = DISPLAY_WIDTH / 4;

    mr_set_stroke_color(&mr, MR_COLOR_YELLOW);
    mr_set_fill_color(&mr, MR_COLOR_BLACK);
    draw_text(texts[0], font_robotoM18_4bpp,
              0, STATUS_Y, 2 * width, STATUS_HEIGHT);
    mr_set_stroke_color(&mr, MR_COLOR_WHITE);
    for (uint32_t i = 1; i < 3; i++)
        draw_text(texts[i], font_robotoM18_4bpp,
                  (1 + i) * width, STATUS_Y, width, STATUS_HEIGHT);
}

// Register values, in hexadecimal and in the order in which they are sent
static void draw_registers(void)
{
    static const char *const names[] = {"PVGAMCTRL (0xE0)", "NVGAMCTRL (0xE1)"};
    static const char digits[] = "0123456789ABCDEF";
    const int16_t line_height = DISPLAY_HEIGHT / (3 * GAMMA_POLARITY_NUM);
    const uint32_t line_registers = GAMMA_REGISTER_NUM / 2;

    int16_t y = 0;

    mr_set_fill_color(&mr, MR_COLOR_BLACK);

    for (uint32_t i = 0; i < GAMMA_POLARITY_NUM; i++)
    {
        mr_set_stroke_color(&mr, MR_COLOR_YELLOW);
        draw_text(names[i], font_robotoM12_4bpp, 0, y, DISPLAY_WIDTH, line_height);
        y += line_height;

        mr_set_stroke_color(&mr, MR_COLOR_WHITE);
        for (uint32_t j = 0; j < GAMMA_REGISTER_NUM; j += line_registers)
        {
            char text[3 * GAMMA_REGISTER_NUM / 2];
            char *end = text;

            for (uint32_t k = 0; k < line_registers; k++)
            {
                uint8_t value = gamma_registers[i][j + k];

                *end++ = digits[value >> 4];
                *end++ = digits[value & 0xf];
                *end++ = ' ';
            }
            end[-1] = '\0'; // Replaces the last space

            draw_text(text, font_robotoM18_4bpp, 0, y, DISPLAY_WIDTH, line_height);
            y += line_height;
        }
    }
}

// Waits for a key press. A key that is held down repeats
static key_t wait_key(void)
{
    static key_t key;
    static uint32_t repeat_time; // 0: no key was pressed yet

    if (repeat_time)
    {
        for (uint32_t time = 0; get_key_down(key); time++)
        {
            if (time >= repeat_time)
            {
                repeat_time = KEY_REPEAT_TIME;
                return key;
            }
            sleep(1);
        }
        sleep(KEY_DEBOUNCE_TIME);
    }

    while (true)
    {
        for (key = 0; key < KEY_NUM; key++)
        {
            if (get_key_down(key))
            {
                sleep(KEY_DEBOUNCE_TIME);
                repeat_time = KEY_REPEAT_DELAY;
                return key;
            }
        }
        sleep(1);
    }
}

static void draw_pattern(void)
{
    draw_patches();
    draw_ramps();
    draw_samples();
}

int main(void)
{
    // The page after the last parameter shows the registers
    const uint32_t registers_page = GAMMA_PARAMETER_NUM;
    const uint32_t page_num = GAMMA_PARAMETER_NUM + 1;
    uint32_t page = 0;

    init_system();
    init_keyboard();
    init_display(&mr);

    send_gamma(&mr);
    draw_pattern();
    draw_status(page);
    set_display(&mr, true);

    while (true)
    {
        uint32_t last_page = page;

        switch (wait_key())
        {
        case KEY_LEFT:
            page = (page + page_num - 1) % page_num;
            break;

        case KEY_RIGHT:
            page = (page + 1) % page_num;
            break;

        case KEY_UP:
            if (page != registers_page)
                change_gamma(page, 1);
            break;

        case KEY_DOWN:
            if (page != registers_page)
                change_gamma(page, -1);
            break;

        default:
            break;
        }

        if (page == registers_page)
        {
            if (last_page != registers_page)
                draw_registers();
            continue;
        }

        send_gamma(&mr);
        if (last_page == registers_page)
            draw_pattern();
        draw_status(page);
    }
}
