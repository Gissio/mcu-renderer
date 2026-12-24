/*
 * MCU renderer
 * ST7565 rotation regression test
 *
 * Draws through the ST7565 driver into a simulated display at every rotation,
 * and checks that the display shows the rotated output of the color
 * framebuffer renderer, and that nothing is written outside the framebuffer.
 *
 * (C) 2023-2026 Gissio
 *
 * License: MIT
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "mcu-renderer-st7565.h"

#include "font_robotoM12_1bpp.h"

#define DISPLAY_WIDTH 128
#define DISPLAY_HEIGHT 64
#define FRAMEBUFFER_SIZE (DISPLAY_WIDTH * DISPLAY_HEIGHT / 8)

// Guard areas large enough to catch an unrotated 64x128 write
#define GUARD_SIZE (2 * FRAMEBUFFER_SIZE)
#define GUARD_VALUE 0xa5

static int failures;

#define CHECK(condition, ...)               \
    do                                      \
    {                                       \
        if (!(condition))                   \
        {                                   \
            failures++;                     \
            printf("FAIL: " __VA_ARGS__);   \
            printf("\n");                   \
        }                                   \
    } while (0)

// Simulated ST7565 display

static struct
{
    uint8_t ram[DISPLAY_HEIGHT / 8][DISPLAY_WIDTH];

    bool command;
    uint32_t page;
    uint32_t column;
    bool out_of_range;
} display;

static void display_sleep(uint32_t value)
{
    (void)value;
}

static void display_set_reset(bool value)
{
    (void)value;
}

static void display_set_chipselect(bool value)
{
    (void)value;
}

static void display_set_command(bool value)
{
    display.command = value;
}

static void display_send(uint16_t value)
{
    if (display.command)
    {
        if ((value & 0xf0) == MR_ST7565_PAGE_ADDRESS)
            display.page = value & 0xf;
        else if ((value & 0xf0) == MR_ST7565_COLUMN_MSB)
            display.column = (display.column & 0x0f) | ((value & 0xf) << 4);
        else if ((value & 0xf0) == MR_ST7565_COLUMN_LSB)
            display.column = (display.column & 0xf0) | (value & 0xf);
    }
    else if ((display.page < DISPLAY_HEIGHT / 8) &&
             (display.column < DISPLAY_WIDTH))
        display.ram[display.page][display.column++] = value;
    else
        display.out_of_range = true;
}

static bool display_get_pixel(int x, int y)
{
    return (display.ram[y / 8][x] >> (y % 8)) & 1;
}

// Test

typedef enum
{
    SHAPE_RECTANGLE,
    SHAPE_BITMAP,
    SHAPE_IMAGE,
    SHAPE_TEXT,
    SHAPE_NUM,
} shape_t;

static const char *const shape_names[] = {
    "rectangle", "bitmap", "image", "text"};

static uint8_t bitmap[DISPLAY_WIDTH * DISPLAY_WIDTH / 8];
static mr_color_t image[DISPLAY_WIDTH * DISPLAY_HEIGHT];

static void draw(mr_t *mr, shape_t shape, const mr_rectangle_t *rectangle)
{
    static const mr_point_t offset = {-2, 1};

    mr_set_font(mr, font_robotoM12_1bpp);
    mr_set_stroke_color(mr, MR_COLOR_WHITE);
    mr_set_fill_color(mr,
                      (shape == SHAPE_RECTANGLE)
                          ? MR_COLOR_WHITE
                          : MR_COLOR_BLACK);

    if (shape == SHAPE_RECTANGLE)
        mr_draw_rectangle(mr, rectangle);
    else if (shape == SHAPE_BITMAP)
        mr_draw_bitmap(mr, rectangle, bitmap);
    else if (shape == SHAPE_IMAGE)
        mr_draw_image(mr, rectangle, image);
    else
        mr_draw_text(mr, "Hello, World! 0123456789", rectangle, &offset);
}

static void test(mr_display_rotation_t rotation,
                 shape_t shape,
                 const mr_rectangle_t *rectangle)
{
    static uint8_t memory[GUARD_SIZE + FRAMEBUFFER_SIZE + GUARD_SIZE];
    static mr_color_t reference_pixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];

    bool is_swapped = (rotation == MR_DISPLAY_ROTATION_90) ||
                      (rotation == MR_DISPLAY_ROTATION_270);
    int width = is_swapped ? DISPLAY_HEIGHT : DISPLAY_WIDTH;
    int height = is_swapped ? DISPLAY_WIDTH : DISPLAY_HEIGHT;

    // Reference: unrotated, with the size of the drawing area
    mr_t reference;
    mr_init(&reference);
    reference.display_width = width;
    reference.display_height = height;
    reference.buffer = reference_pixels;
    reference.draw_rectangle_callback = mr_draw_rectangle_framebuffer_color;
    reference.draw_string_callback = mr_draw_string_framebuffer_color;
    reference.draw_bitmap_callback = mr_draw_bitmap_framebuffer_color;
    reference.draw_image_callback = mr_draw_image_framebuffer_color;
    memset(reference_pixels, 0, sizeof(reference_pixels));
    draw(&reference, shape, rectangle);

    // ST7565
    memset(memory, GUARD_VALUE, sizeof(memory));
    memset(memory + GUARD_SIZE, 0, FRAMEBUFFER_SIZE);
    memset(&display, 0, sizeof(display));

    mr_t mr;
    mr_st7565_init(&mr,
                   DISPLAY_WIDTH,
                   DISPLAY_HEIGHT,
                   rotation,
                   memory + GUARD_SIZE,
                   display_sleep,
                   display_set_reset,
                   display_set_chipselect,
                   display_set_command,
                   display_send);
    draw(&mr, shape, rectangle);
    mr_st7565_refresh_display(&mr);

    uint32_t outside = 0;
    for (uint32_t i = 0; i < GUARD_SIZE; i++)
        outside += (memory[i] != GUARD_VALUE) +
                   (memory[GUARD_SIZE + FRAMEBUFFER_SIZE + i] != GUARD_VALUE);

    uint32_t mismatches = 0;
    uint32_t ink = 0;
    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            // Same orientation as the ST7789's MADCTL rotations: at 90
            // degrees, the drawing origin is the panel's top right corner
            int panel_x = x;
            int panel_y = y;
            if (rotation == MR_DISPLAY_ROTATION_90)
            {
                panel_x = DISPLAY_WIDTH - 1 - y;
                panel_y = x;
            }
            else if (rotation == MR_DISPLAY_ROTATION_180)
            {
                panel_x = DISPLAY_WIDTH - 1 - x;
                panel_y = DISPLAY_HEIGHT - 1 - y;
            }
            else if (rotation == MR_DISPLAY_ROTATION_270)
            {
                panel_x = y;
                panel_y = DISPLAY_HEIGHT - 1 - x;
            }

            bool expected = reference_pixels[y * width + x] >> 15;
            ink += expected;
            mismatches += (display_get_pixel(panel_x, panel_y) != expected);
        }
    }

    CHECK(ink && !outside && !mismatches && !display.out_of_range,
          "rotation %d, %s (%d, %d, %d, %d): %u pixels differ, "
          "%u bytes written outside the framebuffer",
          90 * (int)rotation,
          shape_names[shape],
          rectangle->x,
          rectangle->y,
          rectangle->width,
          rectangle->height,
          (unsigned)mismatches,
          (unsigned)outside);
}

int main(void)
{
    for (uint32_t i = 0; i < sizeof(bitmap); i++)
        bitmap[i] = (uint8_t)(i * 37 + (i >> 3) + 1);
    for (uint32_t i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
        image[i] = (mr_color_t)((i + 1) * 2654435761u >> 7);

    for (int rotation = 0; rotation < 4; rotation++)
    {
        int16_t width = (rotation & 1) ? DISPLAY_HEIGHT : DISPLAY_WIDTH;
        int16_t height = (rotation & 1) ? DISPLAY_WIDTH : DISPLAY_HEIGHT;

        // The whole display, a part of it, and its bottom right corner
        const mr_rectangle_t rectangles[] = {
            {0, 0, width, height},
            {5, 11, 43, 21},
            {width - 17, height - 13, 17, 13},
        };

        for (int shape = 0; shape < SHAPE_NUM; shape++)
            for (uint32_t r = 0;
                 r < sizeof(rectangles) / sizeof(rectangles[0]);
                 r++)
                test((mr_display_rotation_t)rotation,
                     (shape_t)shape,
                     &rectangles[r]);
    }

    if (failures)
    {
        printf("%d failures\n", failures);

        return 1;
    }

    printf("All tests passed\n");

    return 0;
}
