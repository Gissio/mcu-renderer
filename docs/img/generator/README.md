# Documentation images

`generate-images.py` creates these images in [docs/img](..):

- `mcu-renderer-media.png`: the preview shown when sharing the repository. After changing it, upload it on GitHub in *Settings > General > Social preview*.
- `mcu-renderer-dashboard.png`
- `mcu-renderer-no-flicker.png`
- `mcu-renderer-bits-per-pixel.png`

The screens are drawn by `mcu-renderer` itself. `render.c` runs the ST7789 driver on a PC with an emulated display, which interprets the SPI data and counts pixel writes and bytes. The script then adds the titles, labels and measured values.

## Usage

You need Python and a C compiler with GCC-style options. From the root of the repository:

```bash
pip install -r tools/requirements.txt pillow
python docs/img/generator/generate-images.py
```

- `--cc` sets the C compiler (default: the `CC` environment variable, or `gcc`).
- `--output` sets the output folder.
- `--all` also creates `mcu-renderer-font-sizes.png` and `mcu-renderer-unicode.png`, which the documentation doesn't use.

The font size chart uses the values in the `FONT_SIZES` list. Update it when you change the [font size table](../../../README.md#font-sizes).

Intermediate files go to the `build` folder, which Git ignores.
