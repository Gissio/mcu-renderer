![A 320×240 user interface drawn with a 3.4 KB text buffer](docs/img/mcu-renderer-dashboard.png)

# mcu-renderer

mcu-renderer is a lightweight C graphics library for microcontrollers. It draws flicker-free, anti-aliased text on color and monochrome LCDs, and color displays don't need a framebuffer.

## Features

- **Low RAM use**: color displays need only a small text buffer. The 320×240 screen above uses 3.4 KB, compared with 153.6 KB for an RGB565 framebuffer.
- **No flicker**: text and background are drawn together, so updating a value never blanks it first.
- **Compact fonts**: compressed fonts at 1 to 8 bits per pixel, decoded directly from flash (see [Font sizes](#font-sizes)).
- **Unicode**: C strings, UTF-8 and UTF-16.
- **Font tools**: convert TrueType, OpenType, WOFF, BDF and PCF fonts, and include only the characters you use.
- **Portable**: plain C, with hardware access through a few callbacks.
- **PC testing**: an SDL backend runs your user interface on a computer, with a framebuffer or with the same text buffer code as color LCDs.

mcu-renderer draws text, filled rectangles, monochrome bitmaps and RGB565 images. It doesn't include lines, circles or widgets.

## Supported devices

| Device | Type | Drawing memory |
|---|---|---|
| [ST7789](docs/supported-devices.md#st7789-color-lcd) | Color LCD | Text buffer |
| [ILI9341](docs/supported-devices.md#ili9341-color-lcd) | Color LCD | Text buffer |
| [ST7565](docs/supported-devices.md#st7565-monochrome-lcd) | Monochrome LCD | Framebuffer |
| [SDL](docs/supported-devices.md#sdl-pc-testing) | PC testing | Framebuffer or text buffer |

## Installation

- **PlatformIO**: add the repository to `platformio.ini`:
  ```ini
  lib_deps = https://github.com/Gissio/mcu-renderer.git
  ```
- **Arduino IDE**: download the repository as a ZIP file and select *Sketch > Include Library > Add .ZIP Library*.
- **Other build systems**: compile the `.c` files in [src](src) and add `src` to the include path.

## Quick start

This example draws text on a 240×320 ST7789. For other displays, see [Supported devices](docs/supported-devices.md).

```c
#include "mcu-renderer-st7789.h"
#include "mcu-renderer-fonts/font_robotoM24_4bpp.h"

// One byte per pixel, at least the bounding box of the largest font
static uint8_t textbuffer[FONT_ROBOTOM24_4BPP_BOUNDINGBOX_WIDTH *
                          FONT_ROBOTOM24_4BPP_BOUNDINGBOX_HEIGHT];

// Implement these for your hardware
void sleep_ms(uint32_t value);     // Wait for a number of milliseconds
void set_reset(bool value);        // true: RESX low (in reset)
void set_chipselect(bool value);   // true: CSX low (selected)
void set_command(bool value);      // true: DCX low (command), false: DCX high (data)
void send(uint16_t value);         // Send 8 bits over SPI
void send16(uint16_t value);       // Send 16 bits over SPI, high byte first

static mr_t mr;

void draw_hello(void)
{
    mr_st7789_init(&mr, 240, 320, MR_DISPLAY_ROTATION_0,
                   textbuffer, sizeof(textbuffer),
                   sleep_ms, set_reset, set_chipselect,
                   set_command, send, send16);
    mr_st7789_set_sleep(&mr, false);

    // Clear the screen
    mr_rectangle_t screen = {0, 0, 240, 320};
    mr_set_fill_color(&mr, MR_COLOR_BLACK);
    mr_draw_rectangle(&mr, &screen);

    // Draw text
    mr_rectangle_t rectangle = {0, 0, 240, 48};
    mr_point_t offset = {8, 4};
    mr_set_font(&mr, font_robotoM24_4bpp);
    mr_set_stroke_color(&mr, MR_COLOR_WHITE);
    mr_draw_text(&mr, "Hello, MCU!", &rectangle, &offset);

    // Turn on the display once the first screen is ready
    mr_st7789_set_display(&mr, true);
}
```

If colors look inverted, which is common on IPS panels, send the `MR_ST7789_INVON` command with `mr_send_sequence()` after initialization. The [STM32 example](examples/helloworld-stm32-st7789) shows how.

## How it avoids flicker

A common way to update text is to clear its area and then draw the new text. The display shows the empty area for a moment, which is seen as flicker.

mcu-renderer blends each glyph with the background color in the text buffer, sends the result to the display, and fills the rest of the rectangle around the text. Each pixel in the rectangle is sent once, so the new text directly replaces the old.

![Display contents during a text update: clearing first, compared with mcu-renderer](docs/img/mcu-renderer-no-flicker.png)

To keep the whole screen free of flicker, divide it into rectangles that don't overlap, and redraw only those that change.

## Drawing

Every drawing function takes a rectangle in screen coordinates. Keep rectangles within the display.

### Text

```c
mr_set_font(&mr, font_robotoM24_4bpp);
mr_set_stroke_color(&mr, MR_COLOR_WHITE); // Text
mr_set_fill_color(&mr, MR_COLOR_BLACK);   // Background

mr_rectangle_t rectangle = {0, 0, 240, 48};
mr_point_t offset = {8, 4};
mr_draw_text(&mr, "Hello", &rectangle, &offset);

rectangle.y += rectangle.height;
mr_draw_utf8_text(&mr, (const uint8_t *)u8"Grüße", &rectangle, &offset);
```

- The text is drawn on one line and clipped to `rectangle`, and the rest of the rectangle is filled with the fill color.
- `offset` is the position of the top left corner of the text line within the rectangle.
- Characters missing from the font are skipped. The included Roboto fonts only have ASCII characters, so convert a font to draw others (see [Fonts](#fonts)).
- For UTF-16, use `mr_draw_utf16_text()`.
- The functions return `false` if text could not be drawn completely, for example because the text buffer is too small for the font.

To center text in a rectangle:

```c
offset.x = (rectangle.width - mr_get_text_width(&mr, "Hello")) / 2;
offset.y = (rectangle.height - mr_get_line_height(&mr)) / 2;
```

Use `mr_get_utf8_text_width()` and `mr_get_utf16_text_width()` for the other encodings. These functions return the metrics of the current font:

| Function | Metric |
|---|---|
| `mr_get_cap_height()` | Height of an uppercase "A" |
| `mr_get_ascent()` | Distance from the top of the line to the [baseline](https://en.wikipedia.org/wiki/Baseline_(typography)) |
| `mr_get_descent()` | Distance from the baseline to the bottom of the line |
| `mr_get_line_height()` | Ascent plus descent |

### Rectangles, bitmaps and images

```c
// Filled rectangle
mr_set_fill_color(&mr, mr_get_color(0xff2020));
mr_draw_rectangle(&mr, &rectangle);

// Monochrome bitmap: 1 is drawn in the stroke color, 0 in the fill color
mr_draw_bitmap(&mr, &rectangle, bitmap);

// RGB565 image
mr_draw_image(&mr, &rectangle, image);
```

- `mr_get_color()` converts a `0xRRGGBB` color to RGB565.
- Bitmaps are `uint8_t` arrays, stored row by row from the top. The leftmost pixel is the least significant bit, and each row starts on a new byte.
- Images are `mr_color_t` arrays, stored row by row from the top.

### Refreshing the display

On the ST7565 and SDL backends, drawing doesn't appear immediately. Call `mr_st7565_refresh_display()` or `mr_sdl_refresh_display()` to show the changes. Color LCDs are updated as you draw.

## Text buffer

The text buffer uses one byte per pixel and must hold at least the bounding box of the largest font you use. Each font header defines the size of its bounding box. For the included 4 bpp Roboto fonts:

| Font | Cap height | Minimum text buffer |
|---|---|---|
| `font_robotoM12_4bpp` | 12 px | 288 bytes |
| `font_robotoM18_4bpp` | 18 px | 621 bytes |
| `font_robotoM24_4bpp` | 24 px | 1152 bytes |
| `font_robotoM36_4bpp` | 36 px | 2438 bytes |
| `font_robotoM48_4bpp` | 48 px | 4331 bytes |
| `font_robotoM72_4bpp` | 72 px | 9646 bytes |

- Fonts with fewer characters can need less. A 72 px Roboto font with only the characters for numbers (digits, space, `-`, `.` and `/`) needs 4290 bytes.
- A larger buffer sends text in fewer transfers.
- The buffer must be zero-filled before initialization. Static buffers already are.
- To test a buffer size on a PC, use the [SDL text buffer mode](docs/supported-devices.md#text-buffer-mode).

## Fonts

The [mcu-renderer-fonts](src/mcu-renderer-fonts) folder includes Roboto Medium in several sizes at 1 to 4 bpp, small bitmap fonts and battery icons. In `font_robotoM24_4bpp`, 24 is the cap height in pixels.

Font headers contain the font data, so include each one in a single `.c` file. To use a font from several files, create a header with only its declarations with `fontconv -e`.

### Bits per pixel

More bits per pixel give smoother edges and larger fonts. On monochrome displays, use 1 bpp fonts.

![Roboto at 1, 2, 3 and 4 bits per pixel](docs/img/mcu-renderer-bits-per-pixel.png)

### Fonts from version 1

Version 2 uses a new font format, which makes fonts smaller. Fonts converted with version 1 don't work with it, and the library can't detect them: they draw as garbage or can crash. Convert them again with the `fontconv` of version 2. The text looks the same.

### Converting fonts

The font tools need [Python](https://www.python.org). Install their dependencies with:

```bash
pip install -r tools/requirements.txt
```

`fontconv` converts vector fonts (`.ttf`, `.ttc`, `.otf`, `.otc`, `.woff`) and bitmap fonts (`.bdf`, `.pcf`). For example, to create a 4 bpp font with ASCII characters and the degree sign:

```bash
python tools/fontconv.py -s 0x20-0x7e,0xb0 -p 34 -b 4 -n my_font fonts/Roboto-Medium.ttf my_font.h
```

- `-s` sets the Unicode codepoints to include.
- `-p` sets the size of the [em square](https://en.wikipedia.org/wiki/Em_(typography)) in pixels, for vector fonts. Adjust it to get the [cap height](https://en.wikipedia.org/wiki/Cap_height) you want.
- `-b` sets the bits per pixel.
- `-a`, `-d` and `-c` override the ascent, descent and cap height.

Run `python tools/fontconv.py --help` for all options. The binary format is described in [Font format](docs/font-format.md).

### Including only the characters you use

`textproc` lists the codepoints found in text files, in the format `fontconv -s` expects. With `-c`, it only reads the quoted strings in C files:

```bash
python tools/textproc.py -c src/strings.c
```

### Font sizes

Size in bytes of Roboto with ASCII characters (0x20–0x7E):

| Font                          |   12 px |   24 px |   48 px |   72 px |
|-------------------------------|--------:|--------:|--------:|--------:|
| **mcu-renderer (1 bpp)**      |    1060 |    1858 |    3319 |    4749 |
| u8g2 (1 bpp)                  |    1508 |    3039 |    6632 |     N/A |
| Adafruit_GFX/TFT_eSPI (1 bpp) |    3832 |   14589 |   56677 |  129389 |
| **mcu-renderer (2 bpp)**      |    1700 |    3114 |    5732 |    8194 |
| **mcu-renderer (3 bpp)**      |    2324 |    4308 |    8307 |   12013 |
| **mcu-renderer (4 bpp)**      |    2948 |    5596 |   10965 |   16063 |
| MCUFont (4 bpp)               |    3125 |    6296 |   12969 |   20045 |
| TFT_eSPI (vlw)                |    7642 |   19387 |   65833 |  143333 |

## Build options

The library works without any options. Define these symbols in your build system to change it:

| Symbol | Effect |
|---|---|
| `MCURENDERER_WITHOUT_BITMAP_SUPPORT` | Leaves out `mr_draw_bitmap()` |
| `MCURENDERER_WITHOUT_IMAGE_SUPPORT` | Leaves out `mr_draw_image()` |
| `MCURENDERER_SDL` | Compiles the SDL backend |
| `MCURENDERER_GLYPH_WIDTH_MAX` | Limits the width of glyphs, to make the library smaller and faster |

### Limiting the glyph width

To decode a glyph, the library keeps one row of its pixels on the stack. By default, it packs them into 64 bytes, which is enough for any glyph.

If you define `MCURENDERER_GLYPH_WIDTH_MAX` as the width in pixels of your widest glyph, it uses one byte per pixel instead. The code is 40 to 60 bytes smaller and needs 10 to 20% fewer instructions to draw text. The width of a font's bounding box is a safe value.

Drawing a wider glyph writes past the end of the row, and this isn't checked when drawing. Check your fonts when compiling, for example with C11:

```c
_Static_assert(FONT_ROBOTOM24_4BPP_BOUNDINGBOX_WIDTH <= MCURENDERER_GLYPH_WIDTH_MAX,
               "Font too wide for MCURENDERER_GLYPH_WIDTH_MAX");
```

## Examples

The Hello world examples greet you in several languages, over a running stopwatch. They show anti-aliased and Unicode text, icons, color fades and updates without flicker.

- [helloworld-sdl](examples/helloworld-sdl): runs on a PC with SDL2.
- [helloworld-stm32-st7789](examples/helloworld-stm32-st7789): STM32 and ST7789, with PlatformIO and libopencm3.
- [arduino/helloworld-stm32-st7789](examples/arduino/helloworld-stm32-st7789): STM32 and ST7789, with Arduino.

There is also a tool for new panels:

- [gammacalibration-stm32-st7789](examples/gammacalibration-stm32-st7789): finds the gamma settings of an ST7789 panel, with a test pattern and four keys.

## Tests

The tests run on a PC and need CMake and a C compiler:

```bash
cmake -S tests -B build/tests
cmake --build build/tests
ctest --test-dir build/tests --output-on-failure
```

The SDL test is only built when CMake finds SDL2.

## Additional resources

- [Release notes](RELEASES.md)
- [Roboto](https://fonts.google.com/specimen/Roboto): font that works well on embedded displays.
- [Material Symbols](https://fonts.google.com/icons): icon font.
- [FontForge](https://fontforge.org/): vector font editor.
- [Bits'N'Picas](https://github.com/kreativekorp/bitsnpicas): bitmap font editor.
- [FontDrop!](https://fontdrop.info/): online glyph viewer.
- [Oh my glyph](https://www.ohmyglyph.com/): online glyph copy-paste tool.
- [Pinetools color blender](https://pinetools.com/blend-colors): online color blending tool.
- [RGB565 color picker](https://rgbcolorpicker.com/565): online RGB565 color selector.

## License

mcu-renderer is released under the [MIT license](LICENSE).
