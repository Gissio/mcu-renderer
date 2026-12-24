/*
 * MCU renderer
 * Documentation image renderer
 *
 * Draws the documentation screens with the ST7789 driver on an emulated display,
 * which interprets the data sent through the driver's callbacks. Saves screens as
 * .ppm files and prints measurements as "name=value" lines.
 *
 * Run it with generate-images.py.
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "mcu-renderer-st7789.h"

// Bundled fonts
#include "mcu-renderer-fonts/font_robotoM48_1bpp.h"
#include "mcu-renderer-fonts/font_robotoM48_2bpp.h"
#include "mcu-renderer-fonts/font_robotoM48_3bpp.h"
#include "mcu-renderer-fonts/font_robotoM48_4bpp.h"

// Fonts created by generate-images.py
#include "font_icons.h"
#include "font_numbers64.h"
#include "font_text12.h"
#include "font_text22.h"
#include "font_unicode18.h"

// Emulated display

#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

static const char *output_folder;

static int width, height;
static uint16_t pixels[DISPLAY_WIDTH * DISPLAY_HEIGHT];

static bool is_command;
static uint8_t command;
static uint8_t arguments[4];
static int argument_num;
static int start_x, end_x, start_y, end_y;
static int x, y;

static long pixel_writes;
static long spi_bytes;

static const char *snapshot_name;
static long snapshot_interval;

static void save_screen(const char *name)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.ppm", output_folder, name);

    FILE *file = fopen(path, "wb");
    if (!file)
    {
        fprintf(stderr, "Could not write %s\n", path);
        exit(1);
    }

    fprintf(file, "P6\n%d %d\n255\n", width, height);
    for (int i = 0; i < width * height; i++)
    {
        uint8_t r = pixels[i] >> 11;
        uint8_t g = (pixels[i] >> 5) & 0x3f;
        uint8_t b = pixels[i] & 0x1f;
        uint8_t rgb[] = {(r << 3) | (r >> 2),
                         (g << 2) | (g >> 4),
                         (b << 3) | (b >> 2)};
        fwrite(rgb, 1, 3, file);
    }
    fclose(file);
}

static void on_sleep(uint32_t value)
{
    (void)value;
}

static void on_set_line(bool value)
{
    (void)value;
}

static void on_set_command(bool value)
{
    is_command = value;
}

static void on_send(uint16_t value)
{
    spi_bytes++;

    if (is_command)
    {
        command = value;
        argument_num = 0;

        if (command == MR_ST7789_RAMWR)
        {
            x = start_x;
            y = start_y;
        }
    }
    else if (((command == MR_ST7789_CASET) || (command == MR_ST7789_RASET)) &&
             (argument_num < 4))
    {
        arguments[argument_num++] = value;

        if (argument_num == 4)
        {
            int start = (arguments[0] << 8) | arguments[1];
            int end = (arguments[2] << 8) | arguments[3];

            if (command == MR_ST7789_CASET)
            {
                start_x = start;
                end_x = end;
            }
            else
            {
                start_y = start;
                end_y = end;
            }
        }
    }
}

static void on_send16(uint16_t value)
{
    spi_bytes += 2;

    if ((x >= width) || (y >= height) || (y > end_y))
    {
        fprintf(stderr, "Pixel outside the display: %d, %d\n", x, y);
        exit(1);
    }

    pixels[y * width + x] = value;
    pixel_writes++;

    if (++x > end_x)
    {
        x = start_x;
        y++;
    }

    if (snapshot_interval && !(pixel_writes % snapshot_interval))
    {
        char name[64];
        snprintf(name, sizeof(name), "%s_%ld",
                 snapshot_name, pixel_writes / snapshot_interval);
        save_screen(name);
    }
}

// The minimum size: the bounding box of the largest font
static uint8_t textbuffer[FONT_NUMBERS64_BOUNDINGBOX_WIDTH *
                          FONT_NUMBERS64_BOUNDINGBOX_HEIGHT];

static void init_display(mr_t *mr, int display_width, int display_height)
{
    width = display_width;
    height = display_height;

    mr_st7789_init(mr, width, height, MR_DISPLAY_ROTATION_0,
                   textbuffer, sizeof(textbuffer),
                   on_sleep, on_set_line, on_set_line, on_set_command,
                   on_send, on_send16);
}

static void reset_measurements(void)
{
    pixel_writes = 0;
    spi_bytes = 0;
}

// Drawing

#define COLOR_BACKGROUND mr_get_color(0x101317)
#define COLOR_STATUSBAR mr_get_color(0x1c2128)
#define COLOR_TEXT mr_get_color(0xe9edf2)
#define COLOR_DIM mr_get_color(0x8a94a3)
#define COLOR_BAR mr_get_color(0x3a4656)
#define COLOR_ORANGE mr_get_color(0xff9a2e)
#define COLOR_BLUE mr_get_color(0x4fa3ff)
#define COLOR_GREEN mr_get_color(0x46c37b)

#define ICON_WIFI "\xee\x98\xbe"
#define ICON_BATTERY "\xee\x86\xa4"
#define ICON_HUMIDITY "\xee\x9e\x98"

#define PADDING 10
#define STATUSBAR_HEIGHT 32

typedef enum
{
    ALIGN_LEFT,
    ALIGN_CENTER,
    ALIGN_RIGHT,
} align_t;

static void draw_rectangle(mr_t *mr, mr_rectangle_t rectangle, mr_color_t color)
{
    mr_set_fill_color(mr, color);
    mr_draw_rectangle(mr, &rectangle);
}

// Draws text with the baseline at a distance from the top of the rectangle
static void draw_text(mr_t *mr, const uint8_t *font, const char *str,
                      mr_rectangle_t rectangle, align_t align, int padding,
                      int baseline, mr_color_t color, mr_color_t background)
{
    mr_set_font(mr, font);
    mr_set_stroke_color(mr, color);
    mr_set_fill_color(mr, background);

    int space = rectangle.width -
                mr_get_utf8_text_width(mr, (const uint8_t *)str);
    mr_point_t offset = {
        (align == ALIGN_LEFT)     ? padding
        : (align == ALIGN_CENTER) ? space / 2
                                  : space - padding,
        baseline - mr_get_ascent(mr)};

    if (!mr_draw_utf8_text(mr, (const uint8_t *)str, &rectangle, &offset))
    {
        fprintf(stderr, "Could not draw \"%s\"\n", str);
        exit(1);
    }
}

// Returns the baseline that centers the visible part of an icon vertically
static int get_icon_baseline(mr_t *mr, const char *icon, int icon_height)
{
    // Measuring the text loads the icon's glyph
    mr_set_font(mr, font_icons);
    mr_get_utf8_text_width(mr, (const uint8_t *)icon);

    return (icon_height + mr->glyph.boundingbox_height) / 2 +
           mr->glyph.boundingbox_bottom;
}

// Draws a status bar icon whose visible part ends at "right", followed by a gap.
// Returns the left edge of its visible part.
static int draw_statusbar_icon(mr_t *mr, const char *icon, int right, int gap,
                               mr_color_t color)
{
    int baseline = get_icon_baseline(mr, icon, STATUSBAR_HEIGHT);
    int icon_width = mr->glyph.boundingbox_width;
    int left = right - icon_width;

    draw_text(mr, font_icons, icon,
              (mr_rectangle_t){left, 0, icon_width + gap, STATUSBAR_HEIGHT},
              ALIGN_LEFT, -mr->glyph.boundingbox_left, baseline,
              color, COLOR_STATUSBAR);

    return left;
}

// Draws the status bar. The icons and the clock are blocks aligned to the right,
// with the same gap between their visible parts.
static void draw_statusbar(mr_t *mr, const char *title, const char *clock)
{
    const int baseline = 22, gap = 8;

    mr_set_font(mr, font_text12);
    int clock_x = DISPLAY_WIDTH - PADDING -
                  mr_get_utf8_text_width(mr, (const uint8_t *)clock);
    // Measuring the first digit loads its glyph
    char first_digit[] = {clock[0], '\0'};
    mr_get_text_width(mr, first_digit);
    int clock_bearing = mr->glyph.boundingbox_left;

    draw_text(mr, font_text12, clock,
              (mr_rectangle_t){clock_x, 0, DISPLAY_WIDTH - clock_x, STATUSBAR_HEIGHT},
              ALIGN_LEFT, 0, baseline, COLOR_TEXT, COLOR_STATUSBAR);

    int right = clock_x + clock_bearing - gap;
    right = draw_statusbar_icon(mr, ICON_BATTERY, right, gap - clock_bearing,
                                COLOR_GREEN) - gap;
    int left = draw_statusbar_icon(mr, ICON_WIFI, right, gap, COLOR_DIM);

    draw_text(mr, font_text12, title,
              (mr_rectangle_t){0, 0, left, STATUSBAR_HEIGHT},
              ALIGN_LEFT, PADDING, baseline, COLOR_TEXT, COLOR_STATUSBAR);
}

// Draws a label and a value, centered in one half of the bottom bar
static void draw_reading(mr_t *mr, int left, const uint8_t *label_font,
                         const char *label, mr_color_t label_color,
                         const char *value)
{
    const int bar_y = 208, bar_height = 32, bar_width = 160;
    const int baseline = 22, gap = 8;

    mr_set_font(mr, font_text12);
    int value_width = mr_get_utf8_text_width(mr, (const uint8_t *)value);
    mr_set_font(mr, label_font);
    int label_width = mr_get_utf8_text_width(mr, (const uint8_t *)label);

    int margin = (bar_width - label_width - gap - value_width) / 2;
    int value_x = margin + label_width + gap;

    draw_text(mr, label_font, label,
              (mr_rectangle_t){left, bar_y, value_x, bar_height},
              ALIGN_LEFT, margin,
              (label_font == font_icons)
                  ? get_icon_baseline(mr, label, bar_height)
                  : baseline,
              label_color, COLOR_STATUSBAR);
    draw_text(mr, font_text12, value,
              (mr_rectangle_t){left + value_x, bar_y, bar_width - value_x, bar_height},
              ALIGN_LEFT, 0, baseline, COLOR_TEXT, COLOR_STATUSBAR);
}

// Screens

static const mr_rectangle_t value_rectangle = {49, 50, 184, 84};

static void draw_value(mr_t *mr, const char *value)
{
    draw_text(mr, font_numbers64, value, value_rectangle, ALIGN_LEFT, 0,
              72, COLOR_ORANGE, COLOR_BACKGROUND);
}

static void draw_dashboard(mr_t *mr)
{
    draw_statusbar(mr, "Living room", "14:32");
    draw_rectangle(mr, (mr_rectangle_t){0, 32, 320, 18}, COLOR_BACKGROUND);

    // Temperature, centered horizontally. The top of the unit lines up with the "7"
    draw_rectangle(mr, (mr_rectangle_t){0, 50, 49, 84}, COLOR_BACKGROUND);
    draw_value(mr, "23.7");
    draw_text(mr, font_text22, "\xc2\xb0" "C", (mr_rectangle_t){233, 50, 87, 84},
              ALIGN_LEFT, 4, 31, COLOR_ORANGE, COLOR_BACKGROUND);
    draw_rectangle(mr, (mr_rectangle_t){0, 134, 320, 8}, COLOR_BACKGROUND);

    // Temperature history: 24 hourly bars
    static const uint8_t history[] = {14, 15, 15, 17, 19, 22, 24, 25,
                                      26, 25, 24, 23, 22, 21, 21, 20,
                                      20, 21, 22, 23, 24, 24, 23, 24};
    const int history_num = sizeof(history);
    const int margin = 41;

    draw_rectangle(mr, (mr_rectangle_t){0, 142, margin, 26}, COLOR_BACKGROUND);
    for (int i = 0; i < history_num; i++)
    {
        int bar_x = margin + 10 * i;
        int bar_height = history[i];

        draw_rectangle(mr, (mr_rectangle_t){bar_x, 142, 8, 26 - bar_height},
                       COLOR_BACKGROUND);
        draw_rectangle(mr, (mr_rectangle_t){bar_x, 168 - bar_height, 8, bar_height},
                       (i == history_num - 1) ? COLOR_ORANGE : COLOR_BAR);
        // Gap between bars
        if (i < history_num - 1)
            draw_rectangle(mr, (mr_rectangle_t){bar_x + 8, 142, 2, 26},
                           COLOR_BACKGROUND);
    }
    draw_rectangle(mr, (mr_rectangle_t){320 - margin, 142, margin, 26}, COLOR_BACKGROUND);
    draw_text(mr, font_text12, "24 h", (mr_rectangle_t){0, 168, 160, 26},
              ALIGN_LEFT, margin, 20, COLOR_DIM, COLOR_BACKGROUND);
    draw_text(mr, font_text12, "now", (mr_rectangle_t){160, 168, 160, 26},
              ALIGN_RIGHT, margin, 20, COLOR_DIM, COLOR_BACKGROUND);
    draw_rectangle(mr, (mr_rectangle_t){0, 194, 320, 14}, COLOR_BACKGROUND);

    // Bottom bar
    draw_reading(mr, 0, font_icons, ICON_HUMIDITY, COLOR_BLUE, "48 %");
    draw_reading(mr, 160, font_text12, "CO2", COLOR_GREEN, "612 ppm");
}

static void render_dashboard(void)
{
    mr_t mr;
    init_display(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT);

    reset_measurements();
    draw_dashboard(&mr);
    save_screen("dashboard");

    printf("dashboard_textbuffer=%d\n", (int)sizeof(textbuffer));
    printf("dashboard_writes=%ld\n", pixel_writes);
    printf("dashboard_fonts=%d\n",
           (int)(sizeof(font_icons) + sizeof(font_numbers64) + sizeof(font_text12) +
                 sizeof(font_text22)));
}

// Saves the display contents at each sixth of an update from "23.7" to "24.1"
static void render_update(const char *name, bool clear_first)
{
    mr_t mr;
    init_display(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    draw_dashboard(&mr);

    reset_measurements();
    snapshot_name = name;
    snapshot_interval = (clear_first ? 2 : 1) *
                        (value_rectangle.width * value_rectangle.height) / 6;
    if (clear_first)
        draw_rectangle(&mr, value_rectangle, COLOR_BACKGROUND);
    draw_value(&mr, "24.1");
    snapshot_interval = 0;

    char done_name[64];
    snprintf(done_name, sizeof(done_name), "%s_done", name);
    save_screen(done_name);

    printf("%s_writes=%ld\n", name, pixel_writes);
    printf("%s_bytes=%ld\n", name, spi_bytes);
}

static void render_bits_per_pixel(void)
{
    const uint8_t *fonts[] = {font_robotoM48_1bpp, font_robotoM48_2bpp,
                              font_robotoM48_3bpp, font_robotoM48_4bpp};
    const int font_sizes[] = {sizeof(font_robotoM48_1bpp), sizeof(font_robotoM48_2bpp),
                              sizeof(font_robotoM48_3bpp), sizeof(font_robotoM48_4bpp)};

    for (int i = 0; i < 4; i++)
    {
        mr_t mr;
        init_display(&mr, 120, 90);
        // 48 px letters need a larger buffer than the numbers of the dashboard
        static uint8_t bpp_textbuffer[FONT_ROBOTOM48_4BPP_BOUNDINGBOX_WIDTH *
                                      FONT_ROBOTOM48_4BPP_BOUNDINGBOX_HEIGHT];
        mr.buffer = bpp_textbuffer;
        mr.buffer_size = sizeof(bpp_textbuffer);

        draw_text(&mr, fonts[i], "Ag", (mr_rectangle_t){0, 0, 120, 90},
                  ALIGN_CENTER, 0, 68, COLOR_TEXT, COLOR_BACKGROUND);

        char name[64];
        snprintf(name, sizeof(name), "bpp_%d", i + 1);
        save_screen(name);

        printf("%s=%d\n", name, font_sizes[i]);
    }
}

static void render_unicode(void)
{
    static const char *lines[] = {"Grüße, señor!", "Привет, мир!", "Γειά σου κόσμε"};

    mr_t mr;
    init_display(&mr, 320, 120);

    for (int i = 0; i < 3; i++)
        draw_text(&mr, font_unicode18, lines[i], (mr_rectangle_t){0, 40 * i, 320, 40},
                  ALIGN_CENTER, 0, 30, COLOR_TEXT, COLOR_BACKGROUND);

    save_screen("unicode");
}

int main(int argc, char **argv)
{
    if (argc != 2)
    {
        fprintf(stderr, "usage: render output_folder\n");
        return 1;
    }
    output_folder = argv[1];

    render_dashboard();
    render_update("clear", true);
    render_update("direct", false);
    render_bits_per_pixel();
    render_unicode();

    return 0;
}
