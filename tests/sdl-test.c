/*
 * MCU renderer
 * SDL text buffer mode test
 *
 * Draws the same screen with mr_sdl_init() and mr_sdl_init_textbuffer(), and
 * checks that the pixels match, that the text buffer is left zero-filled, and
 * that text is not drawn when the text buffer is too small.
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

#define SDL_MAIN_HANDLED

// Included for access to the framebuffer
#include "../src/mcu-renderer-sdl.c"

#include <string.h>

#include "font_robotoM12_4bpp.h"
#include "font_robotoM48_4bpp.h"

#define DISPLAY_WIDTH 320
#define DISPLAY_HEIGHT 240

#define TEXTBUFFER_SIZE (FONT_ROBOTOM48_4BPP_BOUNDINGBOX_WIDTH * \
                         FONT_ROBOTOM48_4BPP_BOUNDINGBOX_HEIGHT)

static int failures;

#define CHECK(condition, message)              \
    do                                         \
    {                                          \
        if (!(condition))                      \
        {                                      \
            printf("Failed: %s\n", (message)); \
            failures++;                        \
        }                                      \
    } while (0)

static uint8_t textbuffer[TEXTBUFFER_SIZE];
static mr_color_t reference[DISPLAY_WIDTH * DISPLAY_HEIGHT];

static bool draw(mr_t *mr)
{
    static const uint8_t bitmap[] = {0x3c, 0x42, 0x81, 0xa5, 0x81, 0x99, 0x42, 0x3c};
    static const mr_color_t image[] = {0xf800, 0x07e0, 0x001f, 0xffff};
    bool is_complete = true;

    mr_set_fill_color(mr, mr_get_color(0x101317));
    mr_draw_rectangle(mr, &(mr_rectangle_t){0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT});

    mr_set_stroke_color(mr, mr_get_color(0xff9a2e));
    mr_set_font(mr, font_robotoM48_4bpp);
    is_complete &= mr_draw_text(mr, "23.7 AVg",
                                &(mr_rectangle_t){10, 20, 300, 90},
                                &(mr_point_t){8, 10});

    mr_set_fill_color(mr, mr_get_color(0x1c2128));
    mr_set_font(mr, font_robotoM12_4bpp);
    // Clipped on the right
    is_complete &= mr_draw_text(mr, "The quick brown fox jumps",
                                &(mr_rectangle_t){7, 130, 101, 30},
                                &(mr_point_t){3, 5});

    mr_draw_bitmap(mr, &(mr_rectangle_t){200, 150, 8, 8}, bitmap);
    mr_draw_image(mr, &(mr_rectangle_t){220, 150, 2, 2}, image);

    return is_complete;
}

static const mr_color_t *get_framebuffer(mr_t *mr)
{
    return ((mr_sdl_display_t *)mr->display)->framebuffer;
}

int main(void)
{
    SDL_SetMainReady();
    SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);

    mr_t mr;

    mr_sdl_init(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                MR_SDL_DISPLAY_TYPE_COLOR, 1, "test");
    CHECK(draw(&mr), "framebuffer: text not drawn");
    mr_sdl_refresh_display(&mr);
    memcpy(reference, get_framebuffer(&mr), sizeof(reference));
    mr_sdl_free(&mr);

    mr_sdl_init_textbuffer(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                           MR_SDL_DISPLAY_TYPE_COLOR, 1, "test",
                           textbuffer, sizeof(textbuffer));
    CHECK(draw(&mr), "text buffer: text not drawn");
    mr_sdl_refresh_display(&mr);
    CHECK(!memcmp(reference, get_framebuffer(&mr), sizeof(reference)),
          "text buffer: pixels differ from the framebuffer");

    bool is_clear = true;
    for (size_t i = 0; i < sizeof(textbuffer); i++)
        is_clear &= !textbuffer[i];
    CHECK(is_clear, "text buffer: not left zero-filled");
    mr_sdl_free(&mr);

    mr_sdl_init_textbuffer(&mr, DISPLAY_WIDTH, DISPLAY_HEIGHT,
                           MR_SDL_DISPLAY_TYPE_COLOR, 1, "test",
                           textbuffer, sizeof(textbuffer) - 1);
    CHECK(!draw(&mr), "text buffer: too small, but text was drawn");
    mr_sdl_free(&mr);

    if (failures)
        return 1;

    printf("All tests passed\n");

    return 0;
}
