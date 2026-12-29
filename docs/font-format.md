# Font format

This document describes the binary font format of `mcu-renderer` 2.0 and later. It isn't compatible with the format of version 1. The `fontconv` tool in the [tools](../tools) folder writes it, and `mr_set_font()` takes a pointer to it. You only need this document to write your own font converter or font tools; to use fonts, see [Preparing fonts](../README.md#converting-fonts).

A font is a byte array: a 22-byte header, probability tables, blocks of glyphs, and a terminating zero byte.

```
+--------+---------------+---------+---------+-----+---------+------+
| Header | Probabilities | Block 1 | Block 2 | ... | Block n | 0x00 |
+--------+---------------+---------+---------+-----+---------+------+
```

More zero bytes can follow the terminating one, as the decoder can read a few bytes past the end of the last glyph (see [Decoding bits](#decoding-bits)).

## Conventions

- **Units**: All sizes and positions are in pixels.
- **Coordinates**: x grows to the right. In the font and glyph metrics, y grows upward from the baseline, so a glyph whose bottom edge is 3 pixels below the baseline has a bottom of −3. Glyph pixels are stored from the top row down, each row from left to right.
- **16-bit integers**: Two's complement, big-endian (most significant byte first).
- **Variable-length integers** (*varint*): Unsigned, in groups of 7 bits, most significant group first. Each byte holds one group in bits 0–6; bit 7 is set on every byte except the last. For example, 1224 is `0x89 0x48`, and any value below 128 is a single byte.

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
| 14 | uint8 | Left bits | Number of bits of the glyph left field. |
| 15 | uint8 | Bottom bits | Number of bits of the glyph bottom field. |
| 16 | uint8 | Width bits | Number of bits of the glyph width field. |
| 17 | uint8 | Height bits | Number of bits of the glyph height field. |
| 18 | uint8 | Advance bits | Number of bits of the glyph advance field. |
| 19 | uint8 | Pixel bits | Bits per pixel, 1–8. |
| 20 | int16 | Probabilities size | Number of bytes of the probability tables. |

The font bounding box is the union of all glyph bounding boxes. On color displays the text buffer must hold at least bounding box width × bounding box height bytes (see [Supported devices](supported-devices.md)).

A glyph field that is 0 in every glyph has 0 bits.

## Probabilities

Glyphs are stored as a sequence of bits, compressed with an arithmetic coder: the better the probability of each bit is known, the less space the bit takes. The probability tables hold the probability of each kind of bit being 1, in 1/256 units, as uint8 values from 1 to 255. `fontconv` measures them on the whole font.

There are up to four tables, one after the other:

| Table | Size | Used for |
|---|---|---|
| Fields | Sum of the bits of the five glyph fields | One probability for each bit of the [glyph fields](#fields), in the order they are stored. |
| Same level | 54 (16 at 1 bpp) | First bit of a [pixel](#pixels), by context. |
| Next level | 54 (none at 1 bpp) | Second bit of a pixel, by context. |
| Gray value | 2<sup>pixel bits</sup> (none at 1 bpp) | Bits of a gray value, by the bits before them. |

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
| Data | compressed bits | Glyph fields, then pixels. |

### Decoding bits

Each glyph is compressed on its own. The decoder has two 32-bit unsigned values, `range` and `code`, which start at 1 and 0. To decode a bit with probability `p`:

```c
while (range < (1 << 24))
{
    range <<= 8;
    code = (code << 8) | *data++;
}

uint32_t bound = (range >> 8) * p;

if (code < bound)
{
    range = bound;
    bit = 1;
}
else
{
    range -= bound;
    code -= bound;
    bit = 0;
}
```

The first bit loads the first three bytes of data.

The decoder can read past the end of the glyph's data, into the bytes of the next glyph or block. This is by design: the encoder drops the last bytes of a glyph when it decodes to the same bits whatever bytes follow. After the last glyphs, `fontconv` adds as many zero bytes as the decoder can read.

### Fields

The glyph data starts with five fields. The font header has the number of bits of each one, and the most significant bit comes first:

| Field | Description |
|---|---|
| Left | x of the glyph's left edge, relative to the pen, minus the font's bounding box left. |
| Bottom | y of the glyph's bottom edge, relative to the baseline, minus the font's bounding box bottom. |
| Width | Width of the glyph's bitmap. |
| Height | Height of the glyph's bitmap. |
| Advance | Distance the pen moves right after the glyph. |

All the fields are unsigned. The renderer keeps them in 8 bits, so left and bottom must be from −128 to 127 after adding the bounding box, and the rest up to 255.

On screen, where y grows downward, the glyph's top-left pixel is at (pen x + left, baseline y − (bottom + height)), with left and bottom after adding the bounding box.

A glyph with a width or height of 0, such as a space, has no pixels.

### Pixels

The width × height pixels follow, row by row from the top, each row from left to right.

A pixel value is coverage: 0 is the background color, *max* = 2<sup>pixel bits</sup> − 1 is the text color, and values in between blend them. The renderer maps a value *v* to alpha = round(32 × *v* / *max*), from 0 to 32. `fontconv` takes the pixel value from the top pixel bits bits of an 8-bit coverage value.

Each pixel has a **level**:

| Level | Pixel value | At 1 bpp |
|---|---|---|
| 0 | 0 (black) | 0 |
| 1 | 1 to *max* − 1 (gray) | 1 (white) |
| 2 | *max* (white) | – |

The number of levels *L* is 3, or 2 at 1 bpp.

The probabilities depend on the levels of the neighboring pixels that are already decoded. Pixels outside the glyph have level 0. The **context** of a pixel is:

*context* = ((*left* × *L* + *top*) × *L* + *top left*) × 2 + *t*

*Left*, *top* and *top left* are the levels of those neighbors, and *t* is 0 if the level of the top right one is 0, or 1 if not.

To decode a pixel:

1. Decode a bit with the probability *same level*[*context*]. If it is 1, the level is that of the left pixel.
2. If it is 0, the level is the next one: (*left* + 1) mod *L*. With 3 levels, decode another bit with the probability *next level*[*context*]. If that one is 1, the level is the one after: (*left* + 2) mod 3.
3. If the pixel is gray, decode its value, from the most significant bit. Start with *node* = 1. For each of the pixel bits, decode a bit with the probability *gray value*[*node*], and set *node* to 2 × *node* + *bit*. The value is the last *node* minus 2<sup>pixel bits</sup>.

The first entry of the *gray value* table isn't used.

## Example

The first bytes of `font_robotoM12_4bpp` from the [mcu-renderer-fonts](../src/mcu-renderer-fonts) folder:

```
00 0c 00 11 00 05 ff ff ff fc 00 10 00 12    cap height 12, ascent 17, descent 5,
                                             bounding box left -1, bottom -4,
                                             width 16, height 18
02 04 04 05 04 04 00 8f                      left 2 bits, bottom 4, width 4,
                                             height 5, advance 4, pixels 4 bits,
                                             143 bytes of probabilities
19 56 a7 10 c2 ...                           probabilities: 19 of fields, 54 of
                                             same level, 54 of next level, 16 of
                                             gray value
87 27 20                                     block: 935 bytes, first codepoint
                                             U+0020 (space)
03 ab b2 4c                                  glyph: 3 bytes of data
```

The space glyph's data, `ab b2 4c`, decodes to left = 1, bottom = 4, width = 0, height = 0 and advance = 4. After adding the bounding box, left and bottom are 0. Its width is 0, so it has no pixels. The next glyph, U+0021 (!), follows directly.

## C header files

`fontconv` writes the font as a C header with a `const uint8_t` array, named after the output file or the `--variable-name` option. Above it are `#define`s with the font's metrics, such as `FONT_ROBOTOM12_4BPP_ASCENT` and `FONT_ROBOTOM12_4BPP_BOUNDINGBOX_WIDTH`, and a comment with the font's name, copyright and codepoints. The `--extern-filename` option also writes a header with only the `#define`s and an `extern` declaration of the array.
