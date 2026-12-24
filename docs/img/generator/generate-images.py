# MCU renderer
# Documentation image generator
# (C) 2026 Gissio

import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

GENERATOR = Path(__file__).resolve().parent
ROOT = GENERATOR.parents[2]
SRC = ROOT / 'src'
FONTS = ROOT / 'fonts'

ASCII = '0x20-0x7e'
ROBOTO = 'Roboto-Medium.ttf'

# Name, source font, codepoints, pixels per em square, ascent, cap height
FONT_LIST = [
    ('font_numbers64', ROBOTO, '0x20,0x2d-0x39', 89, 85, 64),
    ('font_text22', ROBOTO, ASCII + ',0xb0,0xb1,0xb5', 31, 31, 22),
    ('font_text12', ROBOTO, ASCII + ',0xb0,0xb1,0xb5', 17, 17, 12),
    ('font_unicode18', 'Roboto-Regular.ttf',
     ASCII + ',0xa0-0xff,0x386,0x388-0x38a,0x38c,0x38e-0x3a1,0x3a3-0x3ce,0x410-0x44f',
     25, 25, 18),
    ('font_icons', 'MaterialSymbolsOutlined-Regular.ttf',
     '0xe1a4,0xe63e,0xe798', 24, None, 20),
]

# Bytes, for Roboto 48 px with ASCII characters. Keep in sync with README.md
FONT_SIZES = [
    ('mcu-renderer (1 bpp)', 6208),
    ('u8g2 (1 bpp)', 6632),
    ('mcu-renderer (2 bpp)', 9191),
    ('MCUFont (4 bpp)', 12969),
    ('mcu-renderer (4 bpp)', 15937),
    ('Adafruit_GFX/TFT_eSPI (1 bpp)', 56677),
    ('TFT_eSPI (vlw)', 65833),
]

WIDTH = 1600
HEIGHT = 1000
MARGIN = 70

BACKGROUND = '#0d1014'
PANEL = '#181c22'
BORDER = '#30363e'
TEXT = '#e9edf2'
DIM = '#8a94a3'
GRAY = '#5b6573'
ORANGE = '#d9761a'
GREEN = '#46c37b'
RED = '#eb5757'


# Rendering

def build_fonts(build):
    for name, source, codepoints, pixels, ascent, cap_height in FONT_LIST:
        command = [sys.executable, str(ROOT / 'tools' / 'fontconv.py'),
                   '-s', codepoints, '-p', str(pixels), '-b', '4',
                   '-c', str(cap_height), '-n', name]
        if ascent:
            command += ['-a', str(ascent)]
        subprocess.run(command + [str(FONTS / source), str(build / f'{name}.h')],
                       check=True)


def render(build, compiler):
    compiler_path = shutil.which(compiler)
    if not compiler_path:
        sys.exit(f'error: C compiler "{compiler}" not found; set it with --cc')

    # Lets compilers on Windows find their own libraries first
    env = dict(os.environ)
    env['PATH'] = str(Path(compiler_path).parent) + os.pathsep + env['PATH']

    program = build / ('render.exe' if os.name == 'nt' else 'render')
    subprocess.run([compiler_path, '-std=c99', '-O2', '-Wall',
                    f'-I{SRC}', f'-I{build}', '-o', str(program),
                    str(GENERATOR / 'render.c'),
                    str(SRC / 'mcu-renderer.c'),
                    str(SRC / 'mcu-renderer-st7789.c')],
                   check=True, env=env)
    output = subprocess.run([str(program), str(build)],
                            check=True, env=env, stdout=subprocess.PIPE, text=True).stdout

    return {name: int(value) for name, value in
            (line.split('=') for line in output.splitlines())}


# Drawing

def get_font(size, bold=False):
    name = 'Roboto-Medium.ttf' if bold else 'Roboto-Regular.ttf'
    return ImageFont.truetype(str(FONTS / name), size)


def get_kilobytes(value):
    return f'{value / 1000:.1f} KB'


def scale(image, factor):
    return image.resize((round(image.width * factor), round(image.height * factor)),
                        Image.NEAREST)


def draw_right_text(draw, right, y, text, font, fill):
    draw.text((right - draw.textlength(text, font=font), y), text, font=font, fill=fill)


def create_image(title, subtitle):
    image = Image.new('RGB', (WIDTH, HEIGHT), BACKGROUND)
    draw = ImageDraw.Draw(image)

    draw.text((MARGIN, 40), title, font=get_font(50, True), fill=TEXT)
    draw.text((MARGIN, 106), subtitle, font=get_font(27), fill=DIM)

    font = get_font(24, True)
    draw.text((MARGIN, 948), 'mcu-renderer', font=font, fill=ORANGE)
    draw.text((MARGIN + draw.textlength('mcu-renderer  ', font=font), 948),
              'github.com/Gissio/mcu-renderer  ·  MIT license',
              font=get_font(24), fill=DIM)

    return image, draw


def paste_screen(image, draw, screen, x, y):
    draw.rounded_rectangle((x - 18, y - 18, x + screen.width + 18, y + screen.height + 18),
                           radius=22, fill='#050608', outline=BORDER, width=2)
    image.paste(screen, (x, y))


def create_dashboard(load, values):
    pixel_num = 320 * 240
    if values['dashboard_writes'] != pixel_num:
        sys.exit('error: the dashboard does not write every pixel exactly once')

    margin = 120
    image = Image.new('RGB', (1800, 1110), BACKGROUND)
    draw = ImageDraw.Draw(image)

    draw.text((margin - 18, 92), 'Smooth text on color LCDs, without a framebuffer',
              font=get_font(54, True), fill=TEXT)

    screen = scale(load('dashboard'), 3)
    top = 252
    paste_screen(image, draw, screen, margin, top)

    stats = [
        (get_kilobytes(values['dashboard_textbuffer']), 'text buffer',
         f'instead of a {get_kilobytes(2 * pixel_num)} framebuffer'),
        ('1 write', 'per pixel', 'so updates never flicker'),
        (get_kilobytes(values['dashboard_fonts']), 'of fonts in flash',
         'anti-aliased, 12 to 64 px'),
    ]
    x = margin + screen.width + 130
    for i, (value, label, note) in enumerate(stats):
        y = top + 24 + i * 250
        draw.text((x, y), value, font=get_font(66, True), fill=ORANGE)
        draw.text((x, y + 88), label, font=get_font(32, True), fill=TEXT)
        draw.text((x, y + 136), note, font=get_font(26), fill=DIM)

    return image


def create_no_flicker(load, values):
    image, draw = create_image(
        "Why there's no flicker",
        'What the display shows while “23.7” is updated to “24.1”, captured from the SPI data.')

    rows = [
        ('clear', 'Clear, then draw', 'blank frames = flicker', RED, 210),
        ('direct', 'mcu-renderer', 'old text is replaced in place', GREEN, 540),
    ]
    for name, label, note, color, y in rows:
        font = get_font(32, True)
        draw.text((MARGIN, y), label, font=font, fill=TEXT)
        draw.text((MARGIN + draw.textlength(label + '   ', font=font), y + 6), note,
                  font=get_font(24, True), fill=color)
        draw_right_text(draw, WIDTH - MARGIN, y + 6,
                        f'{values[name + "_writes"]:,} pixel writes · '
                        f'{values[name + "_bytes"] / 1000:.0f} KB over SPI',
                        get_font(24), DIM)

        frames = [('dashboard', 'before'), (f'{name}_1', '17%'), (f'{name}_3', '50%'),
                  (f'{name}_4', '67%'), (f'{name}_done', 'done')]
        x = MARGIN
        for frame_name, caption in frames:
            frame = scale(load(frame_name).crop((49, 50, 233, 134)), 8)
            frame = frame.resize((278, 127), Image.LANCZOS)
            draw.rectangle((x - 2, y + 58, x + frame.width + 1, y + 61 + frame.height),
                           outline=BORDER, width=2)
            image.paste(frame, (x, y + 60))
            draw.text((x, y + 72 + frame.height), caption, font=get_font(22), fill=DIM)
            x += (WIDTH - 2 * MARGIN - frame.width) // (len(frames) - 1)

    draw.text((MARGIN, 850),
              'Glyphs are blended with the background in a small text buffer and then sent. '
              'The rest of the rectangle is filled around them.\n'
              'Both rows use the same driver; the first one fills the rectangle before drawing the text.',
              font=get_font(22), fill=DIM, spacing=8)

    return image


def create_bits_per_pixel(load, values):
    image, draw = create_image(
        '1 to 4 bits per pixel',
        'Roboto Medium, 48 px cap height. Flash size is for all ASCII characters.')

    gap = 30
    zoom = 14
    crop = (14, 15, 101, 86)
    zoom_crop = (64, 42, 84, 64)
    panel_width = (WIDTH - 2 * MARGIN - 3 * gap) // 4
    for bpp in range(1, 5):
        x = MARGIN + (bpp - 1) * (panel_width + gap)
        draw.rounded_rectangle((x, 180, x + panel_width, 900), radius=16, fill=PANEL)

        source = load(f'bpp_{bpp}')
        glyphs = scale(source.crop(crop), 3)
        glyphs_x = x + (panel_width - glyphs.width) // 2
        image.paste(glyphs, (glyphs_x, 204))
        draw.rectangle((glyphs_x + 3 * (zoom_crop[0] - crop[0]), 204 + 3 * (zoom_crop[1] - crop[1]),
                        glyphs_x + 3 * (zoom_crop[2] - crop[0]), 204 + 3 * (zoom_crop[3] - crop[1])),
                       outline=ORANGE, width=3)

        detail = scale(source.crop(zoom_crop), zoom)
        detail_draw = ImageDraw.Draw(detail)
        for i in range(zoom, detail.width, zoom):
            detail_draw.line((i, 0, i, detail.height), fill='black')
        for i in range(zoom, detail.height, zoom):
            detail_draw.line((0, i, detail.width, i), fill='black')
        detail_x = x + (panel_width - detail.width) // 2
        draw.rectangle((detail_x - 3, 447, detail_x + detail.width + 2, 452 + detail.height),
                       outline=ORANGE, width=3)
        image.paste(detail, (detail_x, 450))

        font = get_font(34, True)
        draw.text((x + 24, 822), f'{bpp} bpp', font=font, fill=TEXT)
        draw_right_text(draw, x + panel_width - 24, 822,
                        get_kilobytes(values[f'bpp_{bpp}']), font, ORANGE)

    return image


def create_font_sizes(load, values):
    image, draw = create_image(
        'Font size in flash',
        'Roboto, 48 px, ASCII characters (0x20–0x7E), in bytes. Shorter is better.')

    bar_x = 500
    bar_scale = 900 / max(size for _, size in FONT_SIZES)
    for i, (label, size) in enumerate(FONT_SIZES):
        y = 210 + 100 * i
        is_ours = label.startswith('mcu-renderer')
        draw_right_text(draw, bar_x - 20, y + 14, label, get_font(26, is_ours),
                        TEXT if is_ours else DIM)
        bar_right = bar_x + round(size * bar_scale)
        draw.rounded_rectangle((bar_x, y, bar_right, y + 60), radius=4,
                               fill=ORANGE if is_ours else GRAY,
                               corners=(False, True, True, False))
        draw.text((bar_right + 14, y + 15), f'{size:,}', font=get_font(25), fill=TEXT)

    return image


def create_unicode(load, values):
    image, draw = create_image(
        'UTF-8 and UTF-16 text',
        'fontconv converts TTF, OTF, WOFF, BDF and PCF fonts; textproc finds the characters you use.')

    screen = scale(load('unicode'), 4)
    paste_screen(image, draw, screen, (WIDTH - screen.width) // 2, 290)

    return image


# Social media preview: 1280×640 is the size GitHub recommends
def create_media(load, values):
    image = Image.new('RGB', (1280, 640), BACKGROUND)
    draw = ImageDraw.Draw(image)

    screen = scale(load('dashboard'), 2)
    paste_screen(image, draw, screen, 1280 - 60 - screen.width, 80)

    draw.text((60, 146), 'mcu-renderer', font=get_font(70, True), fill=TEXT)
    draw.text((60, 250), 'Flicker-free, anti-aliased\ntext for microcontrollers',
              font=get_font(37), fill=TEXT, spacing=12)
    draw.text((60, 390), 'No framebuffer on color LCDs\nCompact fonts\nC library, MIT license',
              font=get_font(27), fill=ORANGE, spacing=12)

    return image


IMAGES = {
    'mcu-renderer-media': create_media,
    'mcu-renderer-dashboard': create_dashboard,
    'mcu-renderer-no-flicker': create_no_flicker,
    'mcu-renderer-bits-per-pixel': create_bits_per_pixel,
}
EXTRA_IMAGES = {
    'mcu-renderer-font-sizes': create_font_sizes,
    'mcu-renderer-unicode': create_unicode,
}


def main():
    parser = argparse.ArgumentParser(
        description='Generates the images of the mcu-renderer documentation.')
    parser.add_argument('-o', '--output', type=Path, default=GENERATOR.parent,
                        help='output folder (default: docs/img)')
    parser.add_argument('-a', '--all', action='store_true',
                        help='also generate the images not used in the documentation')
    parser.add_argument('--cc', default=os.environ.get('CC', 'gcc'),
                        help='C compiler (default: the CC environment variable, or gcc)')
    args = parser.parse_args()

    build = GENERATOR / 'build'
    build.mkdir(exist_ok=True)
    args.output.mkdir(parents=True, exist_ok=True)

    build_fonts(build)
    values = render(build, args.cc)

    def load(name):
        return Image.open(build / f'{name}.ppm').convert('RGB')

    images = {**IMAGES, **EXTRA_IMAGES} if args.all else IMAGES
    for name, create in images.items():
        path = args.output / f'{name}.png'
        create(load, values).save(path, optimize=True)
        print(f'Saved {path}')


if __name__ == '__main__':
    main()
