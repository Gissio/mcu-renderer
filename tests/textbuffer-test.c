/*
 * MCU renderer
 * Text buffer regression test
 *
 * Renders strings through the ST7789 driver into a simulated display, with
 * text buffers from the documented minimum (one font bounding box) up to
 * 8 bounding boxes, and checks that every size produces the same pixels as
 * the color framebuffer renderer, and that each draw leaves the text buffer
 * zero-filled, as the next draw requires.
 *
 * (C) 2023-2025 Gissio
 *
 * License: MIT
 */

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mcu-renderer-st7789.h"

#include "font_robotoM72_digits_4bpp.h"

#include "font_robotoM12_4bpp.h"
#include "font_robotoM36_2bpp.h"
#include "font_robotoM72_1bpp.h"

#define DISPLAY_WIDTH 240
#define DISPLAY_HEIGHT 320

#define SENTINEL_COLOR 0x1234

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

// Simulated ST7789 display

static struct
{
    mr_color_t pixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];

    bool chipselect;
    bool command;
    bool send_without_chipselect;

    uint8_t current_command;
    uint8_t argument_index;
    uint16_t arguments[4];

    uint16_t x_start, x_end;
    uint16_t y_start, y_end;
    uint16_t x, y;
    bool out_of_window;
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
    display.chipselect = value;
}

static void display_set_command(bool value)
{
    display.command = value;
}

static void display_send(uint16_t value)
{
    if (!display.chipselect)
        display.send_without_chipselect = true;

    if (display.command)
    {
        display.current_command = value;
        display.argument_index = 0;

        if (value == MR_ST7789_RAMWR)
        {
            display.x = display.x_start;
            display.y = display.y_start;
        }

        return;
    }

    if ((display.current_command != MR_ST7789_CASET) &&
        (display.current_command != MR_ST7789_RASET))
        return;

    if (display.argument_index >= 4)
        return;

    display.arguments[display.argument_index++] = value;

    if (display.argument_index == 4)
    {
        uint16_t start = (display.arguments[0] << 8) | display.arguments[1];
        uint16_t end = (display.arguments[2] << 8) | display.arguments[3];

        if (display.current_command == MR_ST7789_CASET)
        {
            display.x_start = start;
            display.x_end = end;
        }
        else
        {
            display.y_start = start;
            display.y_end = end;
        }
    }
}

static void display_send16(uint16_t value)
{
    if (!display.chipselect)
        display.send_without_chipselect = true;

    if ((display.current_command != MR_ST7789_RAMWR) ||
        (display.x >= DISPLAY_WIDTH) ||
        (display.y >= DISPLAY_HEIGHT) ||
        (display.y > display.y_end))
    {
        display.out_of_window = true;

        return;
    }

    display.pixels[display.y * DISPLAY_WIDTH + display.x] = value;

    if (++display.x > display.x_end)
    {
        display.x = display.x_start;
        display.y++;
    }
}

static void display_clear(void)
{
    for (uint32_t i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
        display.pixels[i] = SENTINEL_COLOR;

    display.out_of_window = false;
    display.send_without_chipselect = false;
}

// Reference framebuffer renderer

static mr_color_t reference_pixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];

static void reference_init(mr_t *mr)
{
    mr_init(mr);

    mr->display_width = DISPLAY_WIDTH;
    mr->display_height = DISPLAY_HEIGHT;
    mr->buffer = reference_pixels;

    mr->draw_rectangle_callback = mr_draw_rectangle_framebuffer_color;
    mr->draw_string_callback = mr_draw_string_framebuffer_color;
    mr->draw_bitmap_callback = mr_draw_bitmap_framebuffer_color;
    mr->draw_image_callback = mr_draw_image_framebuffer_color;

    for (uint32_t i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
        reference_pixels[i] = SENTINEL_COLOR;
}

// Test cases

typedef struct
{
    const char *name;
    const uint8_t *font;
    int16_t boundingbox_width;
    int16_t boundingbox_height;
    const char *const *strings;
} font_case_t;

static const char *const digit_strings[] = {
    "23.7",
    "0123456789",
    "-0.5",
    "7 7  1",
    "1",
    " ",
    "",
    NULL,
};

static const char *const text_strings[] = {
    "23.7",
    "Hello, World!",
    "jfj_W yjy",
    "AVAWAY Tj",
    "fff",
    NULL,
};

// Glyphs up to 91 pixels wide
static const char *const wide_strings[] = {
    "@W",
    "%Mm",
    NULL,
};

static const font_case_t font_cases[] = {
    {"robotoM72 digits 4bpp",
     font_robotoM72_digits_4bpp,
     FONT_ROBOTOM72_DIGITS_4BPP_BOUNDINGBOX_WIDTH,
     FONT_ROBOTOM72_DIGITS_4BPP_BOUNDINGBOX_HEIGHT,
     digit_strings},
    {"robotoM36 2bpp",
     font_robotoM36_2bpp,
     FONT_ROBOTOM36_2BPP_BOUNDINGBOX_WIDTH,
     FONT_ROBOTOM36_2BPP_BOUNDINGBOX_HEIGHT,
     text_strings},
    {"robotoM12 4bpp",
     font_robotoM12_4bpp,
     FONT_ROBOTOM12_4BPP_BOUNDINGBOX_WIDTH,
     FONT_ROBOTOM12_4BPP_BOUNDINGBOX_HEIGHT,
     text_strings},
    {"robotoM72 1bpp",
     font_robotoM72_1bpp,
     FONT_ROBOTOM72_1BPP_BOUNDINGBOX_WIDTH,
     FONT_ROBOTOM72_1BPP_BOUNDINGBOX_HEIGHT,
     wide_strings},
};

typedef struct
{
    mr_rectangle_t rectangle;
    mr_point_t offset;
} placement_t;

static const placement_t placements[] = {
    {{0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT}, {0, 0}},
    {{10, 20, 220, 140}, {3, 5}},
    {{0, 100, 120, 90}, {-30, -4}},
    {{50, 200, 90, 50}, {5, -10}},
    {{7, 7, 13, 13}, {-2, 0}},
};

static uint8_t textbuffer[8 * 128 * 128 + 256];

static void compare(const char *what,
                    const font_case_t *font_case,
                    const char *str,
                    const placement_t *placement,
                    const mr_color_t *expected)
{
    uint32_t mismatches = 0;
    int first_x = -1, first_y = -1;

    for (int y = 0; y < DISPLAY_HEIGHT; y++)
    {
        for (int x = 0; x < DISPLAY_WIDTH; x++)
        {
            if (display.pixels[y * DISPLAY_WIDTH + x] !=
                expected[y * DISPLAY_WIDTH + x])
            {
                if (!mismatches)
                {
                    first_x = x;
                    first_y = y;
                }
                mismatches++;
            }
        }
    }

    CHECK(!mismatches,
          "%s: font %s, string \"%s\", rectangle (%d, %d, %d, %d): "
          "%u pixels differ, first at (%d, %d)",
          what,
          font_case->name,
          str,
          placement->rectangle.x,
          placement->rectangle.y,
          placement->rectangle.width,
          placement->rectangle.height,
          (unsigned)mismatches,
          first_x,
          first_y);
}

static bool render(const font_case_t *font_case,
                   const char *str,
                   const placement_t *placement,
                   uint32_t textbuffer_size,
                   const char *what,
                   const mr_color_t *expected)
{
    mr_t mr;

    // The text buffer must be zero-filled; past the used size, check for
    // writes beyond it
    memset(textbuffer, 0, textbuffer_size);
    memset(textbuffer + textbuffer_size,
           0xa5,
           sizeof(textbuffer) - textbuffer_size);

    display_clear();
    mr_st7789_init(&mr,
                   DISPLAY_WIDTH,
                   DISPLAY_HEIGHT,
                   MR_DISPLAY_ROTATION_0,
                   textbuffer,
                   textbuffer_size,
                   display_sleep,
                   display_set_reset,
                   display_set_chipselect,
                   display_set_command,
                   display_send,
                   display_send16);

    CHECK(!display.chipselect,
          "chipselect still asserted after mr_st7789_init()");

    mr_set_font(&mr, font_case->font);
    mr_set_fill_color(&mr, mr_get_color(0x102030));
    mr_set_stroke_color(&mr, mr_get_color(0xf0e0d0));

    // Draw twice: the second draw checks that the buffer was left clean
    bool result = true;
    for (int i = 0; i < 2; i++)
    {
        result &= mr_draw_text(&mr,
                               str,
                               &placement->rectangle,
                               &placement->offset);

        CHECK(!display.chipselect,
              "chipselect still asserted after mr_draw_text()");

        uint32_t dirty = 0;
        for (uint32_t j = 0; j < textbuffer_size; j++)
            dirty += (textbuffer[j] != 0);
        for (uint32_t j = textbuffer_size; j < sizeof(textbuffer); j++)
            dirty += (textbuffer[j] != 0xa5);
        CHECK(!dirty,
              "%s, draw %d: font %s, string \"%s\": %u text buffer bytes "
              "not restored",
              what,
              i + 1,
              font_case->name,
              str,
              (unsigned)dirty);

        if (expected)
        {
            char draw_what[96];
            snprintf(draw_what,
                     sizeof(draw_what),
                     "%s, draw %d",
                     what,
                     i + 1);

            compare(draw_what,
                    font_case,
                    str,
                    placement,
                    expected);
        }
    }

    CHECK(!display.send_without_chipselect,
          "data sent without chipselect");
    CHECK(!display.out_of_window,
          "data sent outside the address window");

    // Command sequences must release chipselect
    mr_st7789_set_display(&mr, true);
    CHECK(!display.chipselect,
          "chipselect still asserted after mr_st7789_set_display()");
    mr_st7789_set_sleep(&mr, false);
    CHECK(!display.chipselect,
          "chipselect still asserted after mr_st7789_set_sleep()");

    return result;
}

static void test_font(const font_case_t *font_case)
{
    const int16_t w = font_case->boundingbox_width;
    const int16_t h = font_case->boundingbox_height;

    // Text buffer pitches, in pixels
    const int32_t pitches[] = {
        w,
        w + 1,
        w + 7,
        (3 * w) / 2,
        2 * w,
        8 * w,
    };

    for (const char *const *str = font_case->strings; *str; str++)
    {
        for (uint32_t p = 0;
             p < sizeof(placements) / sizeof(placements[0]);
             p++)
        {
            const placement_t *placement = &placements[p];

            // Reference
            mr_t reference;
            reference_init(&reference);
            mr_set_font(&reference, font_case->font);
            mr_set_fill_color(&reference, mr_get_color(0x102030));
            mr_set_stroke_color(&reference, mr_get_color(0xf0e0d0));
            mr_draw_text(&reference,
                         *str,
                         &placement->rectangle,
                         &placement->offset);

            // Guard against vacuous passes: visible text must produce ink
            if ((p == 0) && strpbrk(*str, "0123456789.-AHWfjy@%Mm"))
            {
                uint32_t ink = 0;
                for (uint32_t i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
                    ink += (reference_pixels[i] != SENTINEL_COLOR) &&
                           (reference_pixels[i] != mr_get_color(0x102030));

                CHECK(ink,
                      "font %s, string \"%s\": reference has no ink",
                      font_case->name,
                      *str);
            }

            // 8x bounding box
            static mr_color_t large_pixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];
            bool result = render(font_case,
                                 *str,
                                 placement,
                                 8 * w * h,
                                 "8x buffer vs. framebuffer",
                                 reference_pixels);
            CHECK(result,
                  "8x buffer: font %s, string \"%s\": mr_draw_text() returned false",
                  font_case->name,
                  *str);
            memcpy(large_pixels, display.pixels, sizeof(large_pixels));

            for (uint32_t i = 0;
                 i < sizeof(pitches) / sizeof(pitches[0]);
                 i++)
            {
                // Exact multiple of the font height, and one byte short of
                // the next line
                uint32_t sizes[] = {
                    pitches[i] * h,
                    pitches[i] * h + h - 1,
                };

                for (int s = 0; s < 2; s++)
                {
                    char what[64];
                    snprintf(what,
                             sizeof(what),
                             "%u-byte buffer (pitch %d)",
                             (unsigned)sizes[s],
                             (int)pitches[i]);

                    result = render(font_case,
                                    *str,
                                    placement,
                                    sizes[s],
                                    what,
                                    large_pixels);
                    CHECK(result,
                          "%s: font %s, string \"%s\": mr_draw_text() returned false",
                          what,
                          font_case->name,
                          *str);
                }
            }
        }
    }

    // A buffer smaller than the bounding box must be reported
    placement_t placement = placements[1];
    CHECK(!render(font_case,
                  "1",
                  &placement,
                  (w - 1) * h + h - 1,
                  "undersized buffer",
                  NULL),
          "font %s: undersized buffer not reported",
          font_case->name);
}

// Rectangles, bitmaps and images must match the framebuffer renderer
static void test_shapes(void)
{
    static const mr_rectangle_t rectangles[] = {
        {0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT},
        {13, 17, 1, 1},
        {5, 300, 19, 7},
        {200, 3, 40, 33},
    };

    static uint8_t bitmap[DISPLAY_HEIGHT * ((DISPLAY_WIDTH + 7) / 8)];
    static mr_color_t image[DISPLAY_WIDTH * DISPLAY_HEIGHT];
    for (uint32_t i = 0; i < sizeof(bitmap); i++)
        bitmap[i] = (uint8_t)(i * 37 + (i >> 3));
    for (uint32_t i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
        image[i] = (mr_color_t)(i * 2654435761u >> 7);

    for (uint32_t r = 0;
         r < sizeof(rectangles) / sizeof(rectangles[0]);
         r++)
    {
        const mr_rectangle_t *rectangle = &rectangles[r];

        for (int shape = 0; shape < 3; shape++)
        {
            mr_t reference;
            reference_init(&reference);

            mr_t mr;
            display_clear();
            mr_st7789_init(&mr,
                           DISPLAY_WIDTH,
                           DISPLAY_HEIGHT,
                           MR_DISPLAY_ROTATION_0,
                           textbuffer,
                           0,
                           display_sleep,
                           display_set_reset,
                           display_set_chipselect,
                           display_set_command,
                           display_send,
                           display_send16);

            mr_t *targets[] = {&reference, &mr};
            for (int t = 0; t < 2; t++)
            {
                mr_set_fill_color(targets[t], mr_get_color(0x102030));
                mr_set_stroke_color(targets[t], mr_get_color(0xf0e0d0));

                if (shape == 0)
                    mr_draw_rectangle(targets[t], rectangle);
                else if (shape == 1)
                    mr_draw_bitmap(targets[t], rectangle, bitmap);
                else
                    mr_draw_image(targets[t], rectangle, image);
            }

            static const char *const names[] = {"rectangle", "bitmap", "image"};
            uint32_t mismatches = 0;
            for (uint32_t i = 0; i < DISPLAY_WIDTH * DISPLAY_HEIGHT; i++)
                mismatches += (display.pixels[i] != reference_pixels[i]);

            CHECK(!mismatches,
                  "%s (%d, %d, %d, %d): %u pixels differ",
                  names[shape],
                  rectangle->x,
                  rectangle->y,
                  rectangle->width,
                  rectangle->height,
                  (unsigned)mismatches);
            CHECK(!display.chipselect && !display.send_without_chipselect &&
                      !display.out_of_window,
                  "%s: bus protocol error",
                  names[shape]);
        }
    }
}

int main(void)
{
    test_shapes();

    for (uint32_t i = 0;
         i < sizeof(font_cases) / sizeof(font_cases[0]);
         i++)
        test_font(&font_cases[i]);

    if (failures)
    {
        printf("%d failures\n", failures);

        return 1;
    }

    printf("All tests passed\n");

    return 0;
}
