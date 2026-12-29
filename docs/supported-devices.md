# Supported devices

This document describes how to set up each display supported by `mcu-renderer`. For drawing, see the [README](../README.md#drawing).

| Device | Header | Drawing memory | Show changes with |
|---|---|---|---|
| [ST7789](#st7789-color-lcd) | `mcu-renderer-st7789.h` | Text buffer | Updated as you draw |
| [ILI9341](#ili9341-color-lcd) | `mcu-renderer-ili9341.h` | Text buffer | Updated as you draw |
| [ST7565](#st7565-monochrome-lcd) | `mcu-renderer-st7565.h` | Framebuffer | `mr_st7565_refresh_display()` |
| [SDL](#sdl-pc-testing) | `mcu-renderer-sdl.h` | Framebuffer, allocated by the library, and optional text buffer | `mr_sdl_refresh_display()` |

## Hardware callbacks

The ST7789, ILI9341 and ST7565 drivers access the hardware through callbacks that you implement:

| Callback | Signature | Description |
|---|---|---|
| `sleep_callback` | `void (uint32_t value)` | Waits for `value` milliseconds. |
| `set_reset_callback` | `void (bool value)` | `true`: reset line (RESX, RES) low, in reset. `false`: high. |
| `set_chipselect_callback` | `void (bool value)` | `true`: chip select line (CSX, CS) low, selected. `false`: high. |
| `set_command_callback` | `void (bool value)` | `true`: command/data line (DCX, DC, A0) low, command. `false`: high, data. |
| `send_callback` | `void (uint16_t value)` | Sends the lower 8 bits of `value`. |
| `send16_callback` | `void (uint16_t value)` | Sends 16 bits, high byte first. ST7789 and ILI9341 only. |

Configure the pins and the SPI peripheral before calling the initialization function. If a send callback returns before the data is sent, for example when using a transmit buffer or DMA, the chip select and command callbacks must wait until the transfer ends before changing their lines.

## Initialization sequences

The initialization functions reset the display and send only the basic settings. Send any other settings your panel needs, such as inversion, gamma or voltages, with `mr_send_sequence()`:

```c
static const uint8_t init_sequence[] = {
    MR_SEND_COMMAND(MR_ST7789_INVON), // Color inversion, for IPS panels
    MR_END(),
};

mr_send_sequence(&mr, init_sequence);
```

A sequence is a `uint8_t` array with these entries, and must end with `MR_END()`:

| Entry | Description |
|---|---|
| `MR_SEND_COMMAND(value)` | Sends a command byte. |
| `MR_SEND_DATA(value)` | Sends a data byte. |
| `MR_SLEEP(value)` | Waits for 0 to 255 milliseconds. |
| `MR_SET_RESET(value)` | Sets the reset line. |
| `MR_END()` | Ends the sequence. |

The device headers define the commands of each display controller. See your panel's datasheet for the settings it needs.

## ST7789 (Color LCD)

```c
void mr_st7789_init(mr_t *mr,
                    int16_t width,
                    int16_t height,
                    mr_display_rotation_t rotation,
                    uint8_t *textbuffer,
                    uint32_t textbuffer_size,
                    mr_sleep_callback_t sleep_callback,
                    mr_set_reset_callback_t set_reset_callback,
                    mr_set_chipselect_callback_t set_chipselect_callback,
                    mr_set_command_callback_t set_command_callback,
                    mr_send_callback_t send_callback,
                    mr_send_callback_t send16_callback);
```

- `mr`: The `mcu-renderer` instance.
- `width`, `height`: Physical display size in pixels, before rotation.
- `rotation`: `MR_DISPLAY_ROTATION_0`, `MR_DISPLAY_ROTATION_90`, `MR_DISPLAY_ROTATION_180` or `MR_DISPLAY_ROTATION_270`. At 90 and 270 degrees, a 240×320 display has 320×240 drawing coordinates.
- `textbuffer`: Buffer for drawing text, one byte per pixel.
  - It must hold at least the bounding box of the largest font used (`width * height` bytes). With a smaller buffer, text is not drawn.
  - A larger buffer sends text in fewer transfers.
  - It must be zero-filled. Static buffers already are; clear a buffer from `malloc()` or the stack with `memset()`, or use `calloc()`. Text drawing leaves it zero-filled, so don't use it for anything else.
- `textbuffer_size`: Size of `textbuffer` in bytes.
- For the callbacks, see [Hardware callbacks](#hardware-callbacks).

The display starts in sleep mode and turned off. To avoid showing random pixels, draw the first screen before turning it on:

```c
#include "mcu-renderer-st7789.h"

static mr_t mr;
static uint8_t textbuffer[2048]; // At least the largest font's bounding box

mr_st7789_init(&mr, 240, 320, MR_DISPLAY_ROTATION_0,
               textbuffer, sizeof(textbuffer),
               sleep_ms, set_reset, set_chipselect, set_command,
               send, send16);
mr_send_sequence(&mr, init_sequence);
mr_st7789_set_sleep(&mr, false);

// Draw the first screen here

mr_st7789_set_display(&mr, true);
```

`mr_st7789_set_sleep()` takes 120 ms to finish. To save power, turn off the display with `mr_st7789_set_display(&mr, false)` and then enter sleep mode with `mr_st7789_set_sleep(&mr, true)`.

## ILI9341 (Color LCD)

The ILI9341 uses the ST7789 driver, so everything in the [ST7789](#st7789-color-lcd) section applies. Include `mcu-renderer-ili9341.h` and use these functions, which take the same parameters:

- `mr_ili9341_init()`
- `mr_ili9341_set_sleep()`
- `mr_ili9341_set_display()`

Commands for initialization sequences start with `MR_ILI9341_`.

## ST7565 (Monochrome LCD)

```c
void mr_st7565_init(mr_t *mr,
                    int16_t width,
                    int16_t height,
                    mr_display_rotation_t rotation,
                    uint8_t *framebuffer,
                    mr_sleep_callback_t sleep_callback,
                    mr_set_reset_callback_t set_reset_callback,
                    mr_set_chipselect_callback_t set_chipselect_callback,
                    mr_set_command_callback_t set_command_callback,
                    mr_send_callback_t send_callback);
```

- `mr`: The `mcu-renderer` instance.
- `width`, `height`: Physical display size in pixels. The height must be a multiple of 8.
- `rotation`: `MR_DISPLAY_ROTATION_0`, `MR_DISPLAY_ROTATION_90`, `MR_DISPLAY_ROTATION_180` or `MR_DISPLAY_ROTATION_270`. At 90 and 270 degrees, a 128×64 display has 64×128 drawing coordinates.
- `framebuffer`: Buffer of `width * height / 8` bytes.
- For the callbacks, see [Hardware callbacks](#hardware-callbacks).

Drawing changes only the framebuffer. Call `mr_st7565_refresh_display()` to send it to the display:

```c
#include "mcu-renderer-st7565.h"

static mr_t mr;
static uint8_t framebuffer[128 * 64 / 8];

// Example values: the right ones depend on your panel
static const uint8_t init_sequence[] = {
    MR_SEND_COMMAND(MR_ST7565_BIAS_1_9),
    MR_SEND_COMMAND(MR_ST7565_REGULATIONRATIO_5_0),
    MR_SEND_COMMAND(MR_ST7565_ELECTRONIC_VOLUME), // Contrast, 0 to 63
    MR_SEND_COMMAND(32),
    MR_END(),
};

mr_st7565_init(&mr, 128, 64, MR_DISPLAY_ROTATION_0, framebuffer,
               sleep_ms, set_reset, set_chipselect, set_command, send);
mr_send_sequence(&mr, init_sequence);

// Draw the first screen here

mr_st7565_refresh_display(&mr);
mr_st7565_set_display(&mr, true);
```

A pixel is on when the most significant bit of its RGB565 color is set, so `MR_COLOR_WHITE` turns pixels on and `MR_COLOR_BLACK` turns them off. Use 1 bpp fonts: the extra levels of anti-aliased fonts can't be shown.

## SDL (PC testing)

The SDL backend shows the display in a window on a PC. It needs SDL2. Define `MCURENDERER_SDL` in your build system to compile `mcu-renderer-sdl.c`.

```c
void mr_sdl_init(mr_t *mr,
                 uint32_t width,
                 uint32_t height,
                 enum mr_sdl_display_type_t display_type,
                 uint32_t upscale,
                 const char *title);
```

- `mr`: The `mcu-renderer` instance.
- `width`, `height`: Display size in pixels.
- `display_type`: `MR_SDL_DISPLAY_TYPE_COLOR` or `MR_SDL_DISPLAY_TYPE_MONOCHROME`.
- `upscale`: Window scale (for example, `2` doubles the window size).
- `title`: Window title.

The window stays dark until you turn on both the display and the backlight:

```c
#include "mcu-renderer-sdl.h"

static mr_t mr;

mr_sdl_init(&mr, 320, 240, MR_SDL_DISPLAY_TYPE_COLOR, 2, "mcu-renderer");
mr_sdl_set_display(&mr, true);
mr_sdl_set_backlight(&mr, 255); // 0 to 255

// Draw here

mr_sdl_refresh_display(&mr);
```

Your program must also handle SDL events, such as closing the window. The [SDL example](../examples/helloworld-sdl) shows how. `mr_sdl_free()` closes the window and frees its memory.

### Text buffer mode

`mr_sdl_init()` draws text directly to a framebuffer. To draw text as on the ST7789 and ILI9341, use `mr_sdl_init_textbuffer()`, which takes a text buffer after the other parameters:

```c
static uint8_t textbuffer[5000];

mr_sdl_init_textbuffer(&mr, 320, 240, MR_SDL_DISPLAY_TYPE_COLOR, 2, "mcu-renderer",
                       textbuffer, sizeof(textbuffer));
```

Text then goes through the same code as on those displays. Use the same [text buffer](../README.md#text-buffer) size as in your firmware to check on the PC that it is large enough for your fonts: if it isn't, the text drawing functions return `false` and the text is missing.

The rest works as in the default mode, including `mr_sdl_refresh_display()`. This mode doesn't run the ST7789 or ILI9341 driver, so it doesn't test their commands, the display rotation or the SPI speed.

### Color conversion

LCD controllers convert RGB565 colors to the panel's 18-bit colors, which needs an extra bit for red and blue. The ST7789 can do this in several ways, set by the EPF bits of its RAMCTRL command. To match them on the PC, define one of these symbols:

| Symbol | Lowest bit of red and blue |
|---|---|
| `MCURENDERER_SDL_R0B0_ZERO` | 0 |
| `MCURENDERER_SDL_R0B0_ONE` | 1 |
| `MCURENDERER_SDL_R0B0_FROM_R5_B5` | Highest bit of the same color |
| `MCURENDERER_SDL_R0B0_FROM_G5` (default) | Lowest bit of green |

## Troubleshooting

- **Text is missing (ST7789, ILI9341, SDL text buffer mode)**: Check what the text drawing function returns. `false` means that the text buffer is smaller than the font's bounding box, or that a glyph was clipped because it extends outside the bounding box in the font.
- **Some characters are missing**: The font doesn't include them. See [Converting fonts](../README.md#converting-fonts).
- **Text draws as garbage or the program crashes**: The font was converted with version 1. [Convert it again](../README.md#fonts-from-version-1). If you defined `MCURENDERER_GLYPH_WIDTH_MAX`, check that no glyph is wider.
- **Random pixels around text (ST7789, ILI9341, SDL text buffer mode)**: The text buffer was not zero-filled, or something else wrote to it.
- **Colors look inverted**: Send the display's color inversion command, such as `MR_ST7789_INVON`.
- **The display stays blank**: Check that the callbacks use the levels in [Hardware callbacks](#hardware-callbacks), that sleep mode is off and that the display is on. Displays with a backlight also need it turned on.
- **Changes don't appear (ST7565, SDL)**: Call the refresh function after drawing.
- **The SDL window is dark**: Call `mr_sdl_set_display()` and `mr_sdl_set_backlight()`.
- **SDL functions are undefined when linking**: Define `MCURENDERER_SDL` for the whole build and link SDL2.
