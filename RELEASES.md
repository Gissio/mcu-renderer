# Releases

## 1.0.21

- ST7789/ILI9341: fixed glyphs going missing when the text buffer holds only one font bounding box (the documented minimum). When the buffer filled up, the blank space before the next glyph stayed in the buffer and could leave too little room for the glyph, which was then skipped (e.g. "3" and "7" in "23.7" with 72 px Roboto digits). Blank space between glyphs is now drawn directly, so one bounding box always holds the next glyph. Larger buffers render the same as before.
- `mr_draw_text()`, `mr_draw_utf8_text()` and `mr_draw_utf16_text()` now return `false` when a glyph extends outside the font's bounding box and is clipped. Glyph pixels outside the text buffer are clipped instead of being written out of bounds.
- Documentation: the ST7789/ILI9341 text buffer must be zero-filled. Static buffers already are; clear a buffer from `malloc()` or the stack with `memset()`. Text drawing leaves it zero-filled, so it must not be used for anything else.
- Fixed `mr_send_sequence()` leaving chip select asserted. This affected `mr_st7789_set_display()`, `mr_st7789_set_sleep()`, their ILI9341 and ST7565 equivalents, and custom sequences. It also no longer reads one byte past `MR_END()`.
- Smaller code: the library code in an ST7789 firmware is 15% smaller on Cortex-M3 (2481 to 2105 bytes) and 11% smaller on Cortex-M0 (2773 to 2471 bytes) at `-Os`, and no longer needs `memcpy()`. Rendering output is unchanged.
- Documentation: the binary font format is described in [docs/font-format.md](docs/font-format.md).
- `fontconv`: much faster for large fonts (72 px Roboto takes about 2 seconds instead of several minutes) and simpler code. The generated fonts are identical. A malformed codepoint range such as `0x41-0x42-0x43` is now an error instead of being ignored.
- `fontconv`: fixed the descent of BDF fonts without a `FONT_DESCENT` property, which had the wrong sign.
- Added a host regression test for text buffer rendering (`tests/`).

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

- API change: old `mr_get_color` renamed to `mr_get_color_rounded` (best for color accuracy).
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
