# Promotional video

`generate-video.py` creates a one-minute video of `mcu-renderer` without sound, 1080×1080 at 30 fps, for posting on Reddit. The text of the post is in [reddit-post.md](reddit-post.md).

| Scene | Contents | Source |
|---|---|---|
| 1 | A room monitor application | The dashboard of the documentation images, with simulated sensors |
| 2 | What anti-aliasing does, pixel by pixel | The bundled 48 px Roboto fonts at 1 and 4 bpp |
| 3 | The same font in several colors | The bundled 48 px Roboto font at 4 bpp |
| 4 | RAM of the text buffer and of a framebuffer | The text buffer of the application |
| 5 | Font sizes from 1 to 4 bits per pixel | The bundled 48 px Roboto fonts |
| 6 | A text update in slow motion, clearing first and with `mcu-renderer` | Every pixel write sent by the ST7789 driver |
| 7 | Processor time of an update | [benchmark.py](benchmark.py) |
| 8 | Features, limits and link | |

The screens are drawn by the ST7789 driver on the emulated display of the [documentation images](../img/generator). The sizes and transfer times are measured or calculated when the video is generated. The processor times are in the `PROCESSOR_TIMES` list.

- **Transfer times** are the bytes sent divided by the SPI clock of the STM32 example (36 MHz). The slow-motion scene doesn't include processor time.
- **Uncompressed bitmaps** are the same glyphs, each cropped to its bounding box and padded to whole bytes, without glyph metrics.

## Usage

You need Python, a C compiler with GCC-style options, and [ffmpeg](https://ffmpeg.org) with libx264. From the root of the repository:

```bash
pip install -r tools/requirements.txt pillow
python docs/video/generate-video.py
```

- `--output` sets the output file (default: `docs/video/build/mcu-renderer.mp4`).
- `--cc` sets the C compiler (default: the `CC` environment variable, or `gcc`).
- `--ffmpeg` sets the ffmpeg program.

The `build` folder is ignored by Git.

## Benchmark

`benchmark.py` redraws two values of the application on an emulated Cortex-M3, with the library compiled with `-Os`, and counts the instructions. It leaves out the SPI send callbacks. Run it after changing the library, and update `PROCESSOR_TIMES` with the results. It needs an ARM toolchain, and the fonts that `generate-video.py` creates:

```bash
pip install unicorn capstone
python docs/video/benchmark.py
```

- `--prefix` sets the prefix of the toolchain programs, with their folder if they aren't in the path (default: `arm-none-eabi-`).

| Update | Instructions | Cycles (estimated) | Time at 72 MHz |
|---|---:|---:|---:|
| 64 px value, 184×84 | 940,478 | 1,552,140 | 21.6 ms |
| 12 px value, 96×32 | 125,422 | 204,575 | 2.8 ms |

The instruction counts are exact for this compiler (GCC 7.2.1). The cycles are estimated from the Cortex-M3 instruction timings and don't include flash wait states, so real hardware is slower.
