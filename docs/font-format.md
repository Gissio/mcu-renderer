# Font format

This document describes the binary font format of `mcu-renderer`. The `fontconv` tool in the [tools](../tools) folder writes it, and `mr_set_font()` takes a pointer to it. You only need this document to write your own font converter or font tools; to use fonts, see [Preparing fonts](../README.md#converting-fonts).

A font is a byte array: a 22-byte header, then blocks of glyphs, then a terminating zero byte.

```
+--------+---------+---------+-----+---------+------+
| Header | Block 1 | Block 2 | ... | Block n | 0x00 |
+--------+---------+---------+-----+---------+------+
```

## Conventions

- **Units**: All sizes and positions are in pixels.
- **Coordinates**: x grows to the right. In the font and glyph metrics, y grows upward from the baseline, so a glyph whose bottom edge is 3 pixels below the baseline has a bottom of −3. Glyph pixels are stored from the top row down, each row from left to right.
- **16-bit integers**: Two's complement, big-endian (most significant byte first).
- **Variable-length integers** (*varint*): Unsigned, in groups of 7 bits, most significant group first. Each byte holds one group in bits 0–6; bit 7 is set on every byte except the last. For example, 1224 is `0x89 0x48`, and any value below 128 is a single byte.
- **Bitstreams**: Glyph data is read bit by bit, starting with bit 0 (the least significant bit) of the first byte, then bit 1, and so on, then bit 0 of the next byte. A field of *n* bits is stored least significant bit first. Every field is at most 8 bits.

## Header

| Offset | Size | Field | Description |
|---|---|---|---|
| 0 | int16 | Cap height | Height of the capital letters above the baseline (`mr_get_cap_height()`). |
| 2 | int16 | Ascent | Distance from the baseline up to the top of the line (`mr_get_ascent()`). |
| 4 | int16 | Descent | Distance from the baseline down to the bottom of the line, positive (`mr_get_descent()`). |
| 6 | int16 | Bounding box left | Smallest glyph left edge. |
| 8 | int16 | Bounding box bottom | Smallest glyph bottom edge. |
| 10 | int16 | Bounding box width | Largest glyph right edge minus bounding box left. |
| 12 | int16 | Bounding box height | Largest glyph top edge minus bounding box bottom. |
| 14 | uint8 | Left bits | Bits of the glyph left field. |
| 15 | uint8 | Bottom bits | Bits of the glyph bottom field. |
| 16 | uint8 | Width bits | Bits of the glyph width field. |
| 17 | uint8 | Height bits | Bits of the glyph height field. |
| 18 | uint8 | Advance bits | Bits of the glyph advance field. |
| 19 | uint8 | Pixel bits | Bits per pixel, 1–8. |
| 20 | uint8 | Black run parameter | Rice parameter *k* of black run lengths, 0–7. |
| 21 | uint8 | White run parameter | Rice parameter *k* of white run lengths, 0–7. |

The font bounding box is the union of all glyph bounding boxes. On color displays the text buffer must hold at least bounding box width × bounding box height bytes (see [Supported devices](supported-devices.md)).

`fontconv` writes the bytes at offsets 14–21 as varints, which are one byte for values below 128, as all of these are. A glyph field or a Rice remainder can be 0 bits wide; it then reads as 0.

## Blocks

A block holds the glyphs of consecutive codepoints:

| Field | Encoding | Description |
|---|---|---|
| Size | varint | Number of bytes of the glyphs that follow. Never 0. |
| First codepoint | varint | Unicode codepoint of the first glyph. |
| Glyphs | | One glyph for each codepoint from the first codepoint on. |

Blocks are sorted by first codepoint, and their codepoints don't overlap. A zero byte where the next block's size would be ends the font.

To find the glyph of a codepoint, the renderer walks the blocks in order and takes the last block whose first codepoint is at most the codepoint. It then skips glyphs, one per codepoint, until it reaches the codepoint or the end of the block. A codepoint without a glyph is skipped: it draws nothing and doesn't advance the pen.

`fontconv` starts a new block at each gap between codepoints, and also at U+0041 (A), U+0061 (a), U+0410 (А) and U+0430 (а), so that looking up a letter skips fewer glyphs.

## Glyphs

| Field | Encoding | Description |
|---|---|---|
| Size | varint | Number of bytes of the glyph data that follows. |
| Data | bitstream | Glyph header, then pixel data, padded with 0 bits to a whole byte. |

The glyph data starts on a byte boundary. Its header has five fields, with the bit counts from the font header:

| Field | Encoding | Description |
|---|---|---|
| Left | signed, left bits | x of the glyph's left edge, relative to the pen. |
| Bottom | signed, bottom bits | y of the glyph's bottom edge, relative to the baseline. |
| Width | unsigned, width bits | Width of the glyph's bitmap. |
| Height | unsigned, height bits | Height of the glyph's bitmap. |
| Advance | unsigned, advance bits | Distance the pen moves right after the glyph. |

Signed fields are two's complement: if the field's top bit is set, subtract 2<sup>bits</sup>.

On screen, where y grows downward, the glyph's top-left pixel is at (pen x + left, baseline y − (bottom + height)).

A glyph with a width or height of 0, such as a space, has no pixel data.

### Pixel data

The pixel data codes the glyph's width × height pixels, row by row from the top, as a sequence of symbols. A run of pixels can continue from the end of one row onto the next. Each symbol starts with a pixel value *v* of pixel bits bits. With *max* = 2<sup>pixel bits</sup> − 1:

| Pixel value | Followed by | Meaning |
|---|---|---|
| 0 < *v* < *max* | nothing | One pixel of value *v*. |
| *v* = *max* | Rice code *r* (white parameter) | *r* + 1 pixels of value *max*. |
| *v* = 0 | Rice code *r* > 0 (black parameter) | *r* pixels of value 0. |
| *v* = 0 | Rice code 0 (black parameter), unary *L*, unary *N* | Repeat marker: see below. |

A pixel value is coverage: 0 is the background color, *max* is the text color, and values in between blend them. The renderer maps *v* to alpha = round(32 × *v* / *max*), from 0 to 32. `fontconv` takes the pixel value from the top pixel bits bits of an 8-bit coverage value.

A **Rice code** with parameter *k* is *k* bits of remainder *r*<sub>0</sub>, then a unary quotient *q*; its value is *q* × 2<sup>*k*</sup> + *r*<sub>0</sub>.

A **unary** number *q* is *q* 1 bits followed by one 0 bit.

A **repeat marker** says that the *L* + 2 symbols after it occur *N* + 2 times in a row, but are stored once. Read the *L* + 2 symbols, then read them again from the same position *N* + 1 more times. After the last time, decoding continues after the stored symbols. The repeated symbols don't contain repeat markers.

## Example

The first bytes of `font_robotoM12_4bpp` from the [mcu-renderer-fonts](../src/mcu-renderer-fonts) folder:

```
00 0c 00 11 00 05 ff ff ff fc 00 10 00 12    cap height 12, ascent 17, descent 5,
                                             bounding box left -1, bottom -4,
                                             width 16, height 18
02 05 04 05 04 04 01 00                      left 2 bits, bottom 5, width 4,
                                             height 5, advance 4, pixels 4 bits,
                                             black k = 1, white k = 0
89 48 20                                     block: 1224 bytes, first codepoint
                                             U+0020 (space)
03 00 00 04                                  glyph: 3 bytes of data
```

The space glyph's data, `00 00 04`, holds left = 0 (2 bits), bottom = 0 (5 bits), width = 0 (4 bits), height = 0 (5 bits) and advance = 4 (4 bits, bits 0–3 of the third byte), then 4 padding bits. Its width is 0, so it has no pixel data. The next glyph, U+0021 (!), follows directly.

## C header files

`fontconv` writes the font as a C header with a `const uint8_t` array, named after the output file or the `--variable-name` option. Above it are `#define`s with the font's metrics, such as `FONT_ROBOTOM12_4BPP_ASCENT` and `FONT_ROBOTOM12_4BPP_BOUNDINGBOX_WIDTH`, and a comment with the font's name, copyright and codepoints. The `--extern-filename` option also writes a header with only the `#define`s and an `extern` declaration of the array.
