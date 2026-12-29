/*
 * MCU renderer
 * Promotional video renderer
 *
 * Runs the ST7789 driver on the emulated display of the documentation images:
 *
 * - Records every pixel write of a text update, with its position in the SPI data.
 * - Draws the bundled 48 px font in several colors, and measures the bundled fonts.
 * - Runs a room monitor application with simulated sensors, saving the screen once
 *   per video frame.
 *
 * Run it with generate-video.py.
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

// The emulated display, and the dashboard screen
#define main render_images_main
#include "../img/generator/render.c"
#undef main

// Text update

static FILE *trace_file;

// Saves the SPI byte count, the position and the color of each pixel write
static void on_traced_send16(uint16_t value)
{
    uint32_t record[] = {spi_bytes + 2, x, y, value};
    fwrite(record, sizeof(record), 1, trace_file);

    on_send16(value);
}

static void trace_update(const char *name, bool clear_first)
{
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.trace", output_folder, name);
    trace_file = fopen(path, "wb");
    if (!trace_file)
    {
        fprintf(stderr, "Could not write %s\n", path);
        exit(1);
    }

    mr_t mr;
    init_display(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    draw_dashboard(&mr);
    save_screen("before");

    mr.send16_callback = on_traced_send16;
    reset_measurements();
    if (clear_first)
        draw_rectangle(&mr, value_rectangle, COLOR_BACKGROUND);
    draw_value(&mr, "24.1");
    fclose(trace_file);

    printf("%s_writes=%ld\n", name, pixel_writes);
    printf("%s_bytes=%ld\n", name, spi_bytes);
}

// Fonts

// Draws the same letters as render_bits_per_pixel(), in several colors
static void render_colors(void)
{
    // Text and background
    static const uint32_t colors[][2] = {{0xff9a2e, 0x101317},
                                         {0x101317, 0xf0f0f0},
                                         {0xffffff, 0x1c5fb8},
                                         {0x7a1030, 0xffd23f}};

    for (int i = 0; i < 4; i++)
    {
        mr_t mr;
        init_display(&mr, 120, 90);
        static uint8_t colors_textbuffer[FONT_ROBOTOM48_4BPP_BOUNDINGBOX_WIDTH *
                                         FONT_ROBOTOM48_4BPP_BOUNDINGBOX_HEIGHT];
        mr.buffer = colors_textbuffer;
        mr.buffer_size = sizeof(colors_textbuffer);

        draw_text(&mr, font_robotoM48_4bpp, "Ag", (mr_rectangle_t){0, 0, 120, 90},
                  ALIGN_CENTER, 0, 68, mr_get_color(colors[i][0]),
                  mr_get_color(colors[i][1]));

        char name[64];
        snprintf(name, sizeof(name), "colors_%d", i);
        save_screen(name);
    }
}

// Returns the size of the glyph bitmaps without compression, each one cropped to
// its bounding box and padded to whole bytes. Doesn't include glyph metrics.
static int get_bitmaps_size(const uint8_t *font, int bits_per_pixel)
{
    mr_t mr;
    init_display(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    mr_set_font(&mr, font);

    int size = 0;
    for (char c = 0x20; c < 0x7f; c++)
    {
        // Measuring a character loads its glyph
        char str[] = {c, '\0'};
        mr_get_text_width(&mr, str);
        size += (mr.glyph.boundingbox_width * mr.glyph.boundingbox_height *
                     bits_per_pixel + 7) / 8;
    }

    return size;
}

static void measure_fonts(void)
{
    printf("bitmaps_1=%d\n", get_bitmaps_size(font_robotoM48_1bpp, 1));
    printf("bitmaps_2=%d\n", get_bitmaps_size(font_robotoM48_2bpp, 2));
    printf("bitmaps_3=%d\n", get_bitmaps_size(font_robotoM48_3bpp, 3));
    printf("bitmaps_4=%d\n", get_bitmaps_size(font_robotoM48_4bpp, 4));
}

// Application: the dashboard of the documentation images, with changing values.
// Like in firmware, it redraws a value only when its text changes.

static void update_text(char *last, const char *text, bool *is_changed)
{
    *is_changed = strcmp(last, text) != 0;
    strcpy(last, text);
}

static void run_application(int frame_num, int frame_rate)
{
    // Simulated sensors, one reading for each half second
    static const int temperatures[] = {237, 238, 238, 240, 241, 243, 244, 244,
                                       246, 247, 249, 250, 250, 251, 252, 252};
    static const int co2[] = {612, 618, 625, 631, 640, 652, 660, 671,
                              683, 690, 702, 711, 719, 730, 738, 745};
    static const int humidities[] = {48, 48, 48, 47, 47, 47, 47, 46,
                                     46, 46, 46, 45, 45, 45, 45, 45};

    char last_temperature[16] = "", last_co2[16] = "", last_humidity[16] = "";

    mr_t mr;
    init_display(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT);
    draw_dashboard(&mr);

    for (int frame = 0; frame < frame_num; frame++)
    {
        int index = (frame * 2 / frame_rate) % 16;
        char text[16];
        bool is_changed;

        snprintf(text, sizeof(text), "%d.%d",
                 temperatures[index] / 10, temperatures[index] % 10);
        update_text(last_temperature, text, &is_changed);
        if (is_changed)
        {
            draw_value(&mr, text);

            // The last bar of the history
            int bar_height = 24 + (temperatures[index] - 237) / 8;
            draw_rectangle(&mr, (mr_rectangle_t){271, 142, 8, 26 - bar_height},
                           COLOR_BACKGROUND);
            draw_rectangle(&mr, (mr_rectangle_t){271, 168 - bar_height, 8, bar_height},
                           COLOR_ORANGE);
        }

        snprintf(text, sizeof(text), "%d %%", humidities[index]);
        update_text(last_humidity, text, &is_changed);
        if (is_changed)
            draw_reading(&mr, 0, font_icons, ICON_HUMIDITY, COLOR_BLUE, text);

        snprintf(text, sizeof(text), "%d ppm", co2[index]);
        update_text(last_co2, text, &is_changed);
        if (is_changed)
            draw_reading(&mr, 160, font_text12, "CO2", COLOR_GREEN, text);

        char name[64];
        snprintf(name, sizeof(name), "app_%04d", frame);
        save_screen(name);
    }
}

int main(int argc, char **argv)
{
    if (argc != 4)
    {
        fprintf(stderr, "usage: render-video output_folder frame_num frame_rate\n");
        return 1;
    }
    output_folder = argv[1];

    trace_update("clear", true);
    trace_update("direct", false);
    render_bits_per_pixel();
    render_colors();
    measure_fonts();
    printf("textbuffer=%d\n", (int)sizeof(textbuffer));
    run_application(atoi(argv[2]), atoi(argv[3]));

    return 0;
}
