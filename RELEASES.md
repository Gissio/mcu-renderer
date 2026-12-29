# Releases

## 2.0.0

**Fonts must be converted again.** The font format has changed, and fonts converted with version 1 don't work with this version: they draw as garbage or can crash. Convert your fonts again with this version's `fontconv`, using the same options, and rebuild. The bundled fonts are already converted. Text looks exactly the same, and the drawing functions haven't changed.

- Smaller fonts: glyphs are now compressed with an arithmetic coder that uses the neighboring pixels to predict each pixel. The bundled Roboto fonts are 20% to 51% smaller: the 24 px font goes from 7643 to 5596 bytes at 4 bpp, and from 2975 to 1858 bytes at 1 bpp. Large fonts gain the most. Each font now includes its probability tables, so fonts with only a few small glyphs can grow slightly (the battery icons go from 499 to 514 bytes).
- Drawing text takes more processor time, as the new format needs more work per pixel: on a Cortex-M3, about 3 times the instructions for large numbers and 2 times for small text. In exchange, the code is only about 120 bytes larger.
- Added the `MCURENDERER_GLYPH_WIDTH_MAX` build option, which limits the width of glyphs to make the library smaller and faster (see [Limiting the glyph width](README.md#limiting-the-glyph-width)).
- `fontconv`: checks every glyph after encoding it, and reports an error when a glyph is larger than the format allows (255 pixels wide or high). Previously, such glyphs were converted incorrectly.
- The bundled fonts now have the `[FONTNAME]_SIZE` define that `fontconv` has written since 1.0.14.
- Removed the `mr_bitstream_t` type, and changed the fields of `mr_glyph_t` used for decoding. This only affects code that reads glyph data directly.
- Documentation: updated the [font format](docs/font-format.md), the font size table and the images.
- New Hello world examples: greetings in several languages that fade in and out, over a running stopwatch. They show Unicode text, a font with only the characters it needs, and updates without flicker.
- Rewrote the [gamma calibration tool](examples/gammacalibration-stm32-st7789). It now has patches to compare with gamma 2.2, shows the register values to copy to your firmware, and has instructions. This also fixes the previous version, whose settings didn't reach the display since 1.0.21, and which changed the wrong bits of V36, V63, JP0 and JP1.

## 1.0.21

- ST7789/ILI9341: fixed glyphs going missing when the text buffer holds only one font bounding box (the documented minimum). When the buffer filled up, the blank space before the next glyph stayed in the buffer and could leave too little room for the glyph, which was then skipped (e.g. "3" and "7" in "23.7" with 72 px Roboto digits). Blank space between glyphs is now drawn directly, so one bounding box always holds the next glyph. Larger buffers render the same as before.
- `mr_draw_text()`, `mr_draw_utf8_text()` and `mr_draw_utf16_text()` now return `false` when a glyph extends outside the font's bounding box and is clipped. Glyph pixels outside the text buffer are clipped instead of being written out of bounds.
- Documentation: the ST7789/ILI9341 text buffer must be zero-filled. Static buffers already are; clear a buffer from `malloc()` or the stack with `memset()`. Text drawing leaves it zero-filled, so it must not be used for anything else.
- Fixed `mr_send_sequence()` leaving chip select asserted. This affected `mr_st7789_set_display()`, `mr_st7789_set_sleep()`, their ILI9341 and ST7565 equivalents, and custom sequences. It also no longer reads one byte past `MR_END()`. If your code calls `mr_send_command()` or `mr_send_data()` directly, it must now assert chip select itself with `mr_set_chipselect()`, or use `mr_send_sequence()` instead. Otherwise, the display ignores the data.
- Smaller code: in a minimal program that draws rectangles and text, the library code at `-Os` for the ST7789 is 16% smaller on Cortex-M3 (2449 to 2065 bytes) and 12% smaller on Cortex-M0 (2449 to 2157 bytes). For the ST7565, it is 12% smaller on Cortex-M3 (1685 to 1475 bytes) and 14% smaller on Cortex-M0 (1747 to 1501 bytes), including the rotation fix below. The library no longer needs `memcpy()` or `memset()`. Rendering output is unchanged, except for the fixes in this list.
- Documentation: the binary font format is described in [docs/font-format.md](docs/font-format.md).
- `fontconv`: much faster for large fonts (72 px Roboto takes about 2 seconds instead of several minutes) and simpler code. The generated fonts are identical. A malformed codepoint range such as `0x41-0x42-0x43` is now an error instead of being ignored.
- `fontconv`: fixed the descent of BDF fonts without a `FONT_DESCENT` property, which had the wrong sign.
- Added a host regression test for text buffer rendering (`tests/`).
- ST7565: fixed display rotation. The `rotation` parameter was ignored unless the undocumented `MCURENDERER_DISPLAY_ROTATION` symbol was defined, so drawing at 90 or 270 degrees could write outside the framebuffer. With the symbol defined, rotated output was off by one pixel and could also write outside the framebuffer. Rotation now always works, in the same directions as on the ST7789, and the symbol is no longer used.
- Added a host regression test for ST7565 rotation (`tests/`).
- SDL: added `mr_sdl_init_textbuffer()`, which draws text through a text buffer with the same code as the ST7789 and ILI9341, to test text buffer sizes on a PC. `mr_sdl_init()` works as before.
- SDL example: added the `DISPLAY_TEXTBUFFER` option, and fixed the `DISPLAY_MONOCHROME` option, which passed the wrong pointer to `mr_sdl_init()`.

## 1.0.20

- Replaced the glyph drawing macro templates with plain functions: a glyph run decoder (`mr_get_glyph_run()`) and one glyph drawing function per backend. Rendering output is unchanged.
- Shared helpers for framebuffer pixel writes, bitmap pixel reads and glyph lookup. The pixel write helpers are always inlined, so drawing speed doesn't depend on LTO or compiler inlining heuristics.
- Smaller code: glyph header fields are read in a loop, and pixel values are scaled to alpha by bit replication.
- `mr_draw_text()`, `mr_draw_utf8_text()` and `mr_draw_utf16_text()` now return `false` when the text buffer is too small for the font. Custom backends must return `bool` from their string drawing callback.
- Monochrome framebuffers: glyphs now use the same rule as rectangles, bitmaps and images (a color is on when its most significant bit is set).
- Fixed undefined behavior when rendering 7 and 8 bpp fonts.
- Fixed operator precedence in `mr_get_color()` and `mr_get_color_rounding()`.
- Renamed `COLOR_BLEND_TABLE_SIZE` to `MR_COLOR_BLEND_TABLE_SIZE`; the old name remains as a deprecated alias.
- Removed the undefined `mr_rotate_rectangle()` declaration and the unused `draw_glyph_callback` field.
- Character decoding callbacks now take `const uint8_t **`.
- Documentation: corrected text buffer sizing, display rotation names and `mr_send_sequence()` examples.
- The font format is unchanged; existing fonts work without conversion.

## 1.0.19

- Fixed missing static on inline callback wrappers.

## 1.0.18

- `fontconv`: added `-e` to write C headers with defines and declarations only.

## 1.0.17

- ST7789: added support for RAMCTRL EPF flags (data translation for 65k/4k frame data) through compiler defines: `MCURENDERER_SDL_R0B0_ZERO`, `MCURENDERER_SDL_R0B0_ONE`, `MCURENDERER_SDL_R0B0_FROM_R5_B5`, `MCURENDERER_SDL_R0B0_FROM_G5`.

## 1.0.16

- API change: old `mr_get_color` renamed to `mr_get_color_rounding` (best for color accuracy).
- Added a new `mr_get_color` implementation that converts RGB888→RGB565 using truncation (best for UIs).
- Improved RGB565→RGB888 conversion in SDL backend.

Migration note: if you used `mr_get_color` previously, update callers or alias the renamed symbol.

## 1.0.15

- Minor `fontconv` bugfix.

## 1.0.14

- `fontconv`: added `[FONTNAME]_SIZE` define to generated headers.

## 1.0.13 / 1.0.10

- Fixed and improved UTF-8 / UTF-16 decoder logic.

## 1.0.9

- Added `MR_COLOR` sample colors.

## 1.0.8

- `fontconv` now warns when requested glyphs are not available in the source font.
- CLI change: renamed `--points` parameter to `--pixels`.

Compatibility note: update any scripts or tooling that used `--points` to use `--pixels`.

## 1.0.7

- Ported `fontconv` tool to Python.
- Added `textproc` helper for computing Unicode codepoint sets from text and C sources.
- Fixed build examples so they compile correctly.

## 1.0.6

- Fixed text buffer bug and removed unused `mr->buffer_pitch`.

## 1.0.5

- Fixed ST7565 buffer overflow and improved chipselect handling.

## 1.0.4

- Added chipselect callback support.

## 1.0.3

- Renamed `mr_set_text_color` to `mr_set_stroke_color`.
- Added `mr_draw_bitmap` to draw monochrome bitmaps.

## 1.0.2 / 1.0.1

- Miscellaneous minor fixes and stability improvements.

## 1.0

- Initial release.
