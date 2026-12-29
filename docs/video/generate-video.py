# MCU renderer
# Promotional video generator
# (C) 2026 Gissio

import argparse
import importlib.util
import os
import shutil
import subprocess
import sys
from array import array
from pathlib import Path

from PIL import Image, ImageDraw

FOLDER = Path(__file__).resolve().parent
ROOT = FOLDER.parents[1]
SRC = ROOT / 'src'
IMAGE_GENERATOR = ROOT / 'docs' / 'img' / 'generator'

# Shares colors, fonts and helpers with the documentation images
sys.dont_write_bytecode = True
spec = importlib.util.spec_from_file_location(
    'generate_images', IMAGE_GENERATOR / 'generate-images.py')
images = importlib.util.module_from_spec(spec)
spec.loader.exec_module(images)

# Square, as it takes more of the screen than a landscape video on phones
SIZE = 1080
MARGIN = 60
FRAME_RATE = 30

# SPI clock of the STM32 example: 72 MHz / 2
SPI_CLOCK = 36_000_000
SLOWDOWN = 400

# Durations in seconds
APP_TIME = 7
COLORS_TIME = 5
RAM_TIME = 5.5
PROCESSOR_TIME = 7.5
UPDATE_LEAD_TIME = 1.2
UPDATE_HOLD_TIME = 2
BPP_TIME = 6.5
END_TIME = 5
FADE_TIME = 0.25

FRAMEBUFFER_SIZE = 2 * 320 * 240
# RAM of the STM32F103C8, the microcontroller of the STM32 example
MCU_RAM_SIZE = 20480

# Milliseconds on a 72 MHz Cortex-M3: processing and SPI transfer. From benchmark.py;
# run it again after changing the library
PROCESSOR_TIMES = [
    ('64 px temperature', 21.6, 6.9),
    ('12 px CO2 reading', 2.8, 1.4),
]


# Rendering

def render(build, compiler):
    compiler_path = shutil.which(compiler)
    if not compiler_path:
        sys.exit(f'error: C compiler "{compiler}" not found; set it with --cc')

    # Lets compilers on Windows find their own libraries first
    env = dict(os.environ)
    env['PATH'] = str(Path(compiler_path).parent) + os.pathsep + env['PATH']

    options = ['-std=c99', '-O2', '-Wall', f'-I{SRC}', f'-I{build}']
    program = build / ('render-video.exe' if os.name == 'nt' else 'render-video')
    subprocess.run([compiler_path, *options, '-o', str(program),
                    str(FOLDER / 'render-video.c'),
                    str(SRC / 'mcu-renderer.c'),
                    str(SRC / 'mcu-renderer-st7789.c')],
                   check=True, env=env)
    output = subprocess.run([str(program), str(build),
                             str(APP_TIME * FRAME_RATE), str(FRAME_RATE)],
                            check=True, env=env, stdout=subprocess.PIPE, text=True).stdout

    return {name: int(value) for name, value in
            (line.split('=') for line in output.splitlines())}


# Drawing

def draw_text(draw, y, text, size, fill, bold=False, x=MARGIN):
    font = images.get_font(size, bold)
    if x + draw.multiline_textbbox((0, 0), text, font=font)[2] > SIZE - MARGIN / 2:
        sys.exit(f'error: text too wide: "{text}"')
    draw.text((x, y), text, font=font, fill=fill)


def create_frame(title, subtitle):
    image = Image.new('RGB', (SIZE, SIZE), images.BACKGROUND)
    draw = ImageDraw.Draw(image)
    draw_text(draw, 44, title, 52, images.TEXT, True)
    draw_text(draw, 112, subtitle, 31, images.DIM)

    return image, draw


# Scenes: each one yields its frames

def create_app(load, values):
    base, draw = create_frame('Smooth text on microcontrollers',
                              'Room monitor application on an emulated 320×240 color LCD')
    x, y = (SIZE - 960) // 2, 196
    images.paste_screen(base, draw, Image.new('RGB', (960, 720)), x, y)
    draw_text(draw, 960, 'No framebuffer. No flicker. Plain C.', 42, images.ORANGE, True)

    for i in range(APP_TIME * FRAME_RATE):
        frame = base.copy()
        frame.paste(images.scale(load(f'app_{i:04}'), 3), (x, y))
        yield frame


def create_ram(load, values):
    size = values['textbuffer']
    base, draw = create_frame(f'{FRAMEBUFFER_SIZE / size:.0f} times less drawing memory',
                              'RAM for the 320×240 application, areas to scale')

    # Squares with the area of each memory
    bottom = 880
    side = 660
    scale = side / FRAMEBUFFER_SIZE ** 0.5
    small_side = round(scale * size ** 0.5)
    mcu_side = round(scale * MCU_RAM_SIZE ** 0.5)
    x = MARGIN + side + 40

    draw_text(draw, 930, 'An STM32F103C8 has 20 KB of RAM in total', 36, images.TEXT, True)
    draw_text(draw, 980, 'Text buffer: the largest character of the fonts, 1 byte per pixel',
              30, images.DIM)

    for i in range(round(RAM_TIME * FRAME_RATE)):
        t = i / FRAME_RATE
        frame = base.copy()
        draw = ImageDraw.Draw(frame)

        current = round(side * ease(t, 0.2, 1.2))
        draw.rectangle((MARGIN, bottom - current, MARGIN + current, bottom), fill=images.GRAY)
        if t > 1.2:
            draw_text(draw, bottom - side + 24, images.get_kilobytes(FRAMEBUFFER_SIZE), 72,
                      images.TEXT, True, MARGIN + 28)
            draw_text(draw, bottom - side + 112, 'RGB565 framebuffer', 34, images.TEXT,
                      x=MARGIN + 30)
        if t > 1.6:
            draw.rectangle((MARGIN + side - mcu_side, bottom - mcu_side,
                            MARGIN + side, bottom), outline=images.TEXT, width=3)
            draw_text(draw, bottom - mcu_side + 14, 'All RAM of an', 26, images.TEXT,
                      x=MARGIN + side - mcu_side + 14)
            draw_text(draw, bottom - mcu_side + 46, 'STM32F103C8', 26, images.TEXT,
                      x=MARGIN + side - mcu_side + 14)

        current = round(small_side * ease(t, 2.1, 2.6))
        if current:
            draw.rectangle((x, bottom - current, x + current, bottom), fill=images.ORANGE)
        if t > 2.6:
            draw_text(draw, bottom - small_side - 150, images.get_kilobytes(size), 72,
                      images.ORANGE, True, x)
            draw_text(draw, bottom - small_side - 60, 'text buffer', 34, images.TEXT, x=x)
        yield frame


def create_processor(load, values):
    base, draw = create_frame('Processor time only when values change',
                              'One second of a 72 MHz Cortex-M3, one update per second')

    blue = '#4fa3ff'
    width = SIZE - 2 * MARGIN
    rows = []
    for (label, processing, transfer), y in zip(PROCESSOR_TIMES, (210, 510)):
        total = processing + transfer
        draw_text(draw, y, f'{label}: about {int(total + 0.5)} ms', 40, images.TEXT, True)
        draw_text(draw, y + 54, f'{processing:.0f} ms processing + {transfer:.0f} ms SPI transfer',
                  30, images.DIM)
        draw.rectangle((MARGIN, y + 110, MARGIN + width, y + 190), fill=images.PANEL)
        rows.append((processing, transfer, y))

    draw.rectangle((MARGIN, 830, MARGIN + 26, 856), fill=images.ORANGE)
    draw_text(draw, 825, 'Processing', 30, images.DIM, x=MARGIN + 40)
    draw.rectangle((320, 830, 346, 856), fill=blue)
    draw_text(draw, 825, 'SPI transfer', 30, images.DIM, x=360)
    draw.rectangle((590, 830, 616, 856), fill=images.PANEL, outline=images.BORDER)
    draw_text(draw, 825, 'Free', 30, images.DIM, x=630)
    draw_text(draw, 900, 'No FPU, DMA or graphics hardware needed', 36, images.TEXT, True)
    draw_text(draw, 1000, 'Estimated from the instructions executed on an emulated '
              'Cortex-M3,\nwithout flash wait states, for the update in this video.', 26,
              images.DIM)

    for i in range(round(PROCESSOR_TIME * FRAME_RATE)):
        t = i / FRAME_RATE
        frame = base.copy()
        draw = ImageDraw.Draw(frame)
        now = 1000 * min(max(t - 0.5, 0) / 2.5, 1)
        for processing, transfer, y in rows:
            # Drawn one after the other; in the driver, both alternate
            for start, end, color in ((0, processing, images.ORANGE),
                                      (processing, processing + transfer, blue)):
                if now > start:
                    draw.rectangle((MARGIN + round(width * start / 1000), y + 110,
                                    MARGIN + round(width * min(now, end) / 1000), y + 190),
                                   fill=color)
            cursor = MARGIN + round(width * now / 1000)
            draw.rectangle((cursor - 1, y + 100, cursor + 1, y + 200), fill=images.TEXT)
            if now == 1000:
                busy = (processing + transfer) / 10
                draw_text(draw, y + 126, f'about {int(100 - busy)}% free', 42, images.TEXT, True,
                          MARGIN + 330)
        yield frame


class Update:
    """Replays the pixel writes of a text update"""

    def __init__(self, build, load, name):
        self.screen = load('before')
        self.pixels = self.screen.load()
        self.trace = array('I', (build / f'{name}.trace').read_bytes())
        self.position = 0

    def run(self, spi_bytes):
        trace = self.trace
        while self.position < len(trace) and trace[self.position] <= spi_bytes:
            _, x, y, color = trace[self.position:self.position + 4]
            r, g, b = color >> 11, (color >> 5) & 0x3f, color & 0x1f
            self.pixels[x, y] = (r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2)
            self.position += 4

    def get_image(self):
        return images.scale(self.screen.crop((45, 50, 237, 134)), 4)


def create_update(build, load, values):
    base, draw = create_frame('Updating a value, in slow motion',
                              f'SPI transfer at {SPI_CLOCK // 1_000_000} MHz, '
                              f'slowed down {SLOWDOWN} times')
    rows = [
        ('clear', 'Clear the area, then draw', images.RED, 184),
        ('direct', 'mcu-renderer: draw text and background together', images.GREEN, 600),
    ]
    updates = {}
    for name, label, color, y in rows:
        draw_text(draw, y, label, 36, color, True)
        updates[name] = Update(build, load, name)
    draw_text(draw, 1026, 'Data transfer only. Processor time is not included.', 26,
              images.DIM)

    bytes_per_second = SPI_CLOCK / 8 / SLOWDOWN
    transfer_time = max(values[f'{name}_bytes'] for name in updates) / bytes_per_second
    frame_num = round((UPDATE_LEAD_TIME + transfer_time + UPDATE_HOLD_TIME) * FRAME_RATE)
    for i in range(frame_num):
        spi_bytes = max(0, i / FRAME_RATE - UPDATE_LEAD_TIME) * bytes_per_second

        frame = base.copy()
        draw = ImageDraw.Draw(frame)
        for name, _, _, y in rows:
            update = updates[name]
            update.run(spi_bytes)
            view = update.get_image()
            view_y = y + 54
            draw.rectangle((MARGIN - 2, view_y - 2, MARGIN + view.width + 1,
                            view_y + view.height + 1), outline=images.BORDER, width=2)
            frame.paste(view, (MARGIN, view_y))

            total = values[f'{name}_bytes']
            sent = min(spi_bytes, total)
            x = MARGIN + view.width + 24
            draw_text(draw, view_y + 90, f'{8000 * sent / SPI_CLOCK:.1f} ms', 42,
                      images.TEXT, True, x)
            draw_text(draw, view_y + 146, f'{sent / 1000:.1f} KB', 32, images.DIM, x=x)
            if sent == total:
                draw_text(draw, view_y + 194, 'done', 32, images.DIM, x=x)
        yield frame


def ease(t, start, end):
    """Goes smoothly from 0 to 1 between two times"""
    t = min(max((t - start) / (end - start), 0), 1)
    return t * t * (3 - 2 * t)


def get_levels(screen, bits_per_pixel):
    """Returns the color of each gray level, from background to text"""
    # The text is lighter than the background, so brighter pixels have higher levels
    colors = sorted((color for _, color in screen.getcolors()), key=sum)
    if len(colors) != 1 << bits_per_pixel:
        sys.exit(f'error: the letters do not have every level of {bits_per_pixel} bpp')
    return colors


def draw_levels(draw, colors, x, y, width, height, count=None):
    """Draws a swatch with its number for each level"""
    font = images.get_font(26, True)
    for level, color in enumerate(colors[:count]):
        left = x + width * level // len(colors)
        right = x + width * (level + 1) // len(colors) - 3
        draw.rectangle((left, y, right, y + height), fill=color, outline=images.BORDER)
        draw.text(((left + right) / 2, y + height / 2), str(level), font=font,
                  fill='black' if sum(color) > 330 else 'white', anchor='mm')


class Magnifier:
    """Shows part of a screen at any zoom, with a pixel grid when it's large"""

    WIDTH = 960
    HEIGHT = 640
    DETAIL = 48  # The largest zoom

    def __init__(self, screen):
        self.screen = screen
        self.large = images.scale(screen, self.DETAIL)

    def get_view(self, zoom, center, levels=None, number_opacity=0):
        left = center[0] - self.WIDTH / zoom / 2
        top = center[1] - self.HEIGHT / zoom / 2
        right = left + self.WIDTH / zoom
        bottom = top + self.HEIGHT / zoom
        view = self.large.resize(
            (self.WIDTH, self.HEIGHT), Image.BOX,
            tuple(self.DETAIL * value for value in (left, top, right, bottom)))

        overlay = view.copy()
        draw = ImageDraw.Draw(overlay)
        for x in range(int(left), int(right) + 2):
            draw.line(((x - left) * zoom, 0, (x - left) * zoom, self.HEIGHT), fill='#3a4048')
        for y in range(int(top), int(bottom) + 2):
            draw.line((0, (y - top) * zoom, self.WIDTH, (y - top) * zoom), fill='#3a4048')
        view = Image.blend(view, overlay, ease(zoom, 14, 40))

        if number_opacity:
            overlay = view.copy()
            draw = ImageDraw.Draw(overlay)
            font = images.get_font(24, True)
            for y in range(int(top), int(bottom) + 1):
                for x in range(int(left), int(right) + 1):
                    color = self.screen.getpixel((x, y))
                    draw.text(((x + 0.5 - left) * zoom, (y + 0.5 - top) * zoom),
                              str(levels.index(color)), font=font, anchor='mm',
                              fill='black' if sum(color) > 330 else 'white')
            view = Image.blend(view, overlay, number_opacity)

        return view


def create_antialiasing(load, values):
    base, _ = create_frame('Anti-aliasing, pixel by pixel',
                           'The same letters, drawn with 1 bpp and 4 bpp fonts')
    screens = {bpp: load(f'bpp_{bpp}') for bpp in (1, 4)}
    levels = {bpp: get_levels(screen, bpp) for bpp, screen in screens.items()}
    magnifiers = {bpp: Magnifier(screen) for bpp, screen in screens.items()}

    # The whole letters, and the top left curve of the "g"
    far_zoom, far_center = 8, (60, 50)
    near_zoom, near_center = 48, (75, 38)
    view_y = 176

    zoom_in, wipe, numbers, zoom_out, compare, end = 1, 3.8, 6, 9.6, 11.2, 14

    captions = [
        (0, '1 bit per pixel: text or background', 'Curves and diagonals become stairs'),
        (wipe, '4 bits per pixel: 16 levels',
         'The level is how much of the pixel the letter covers'),
        (numbers, 'Each level is a mix of two colors',
         'background + (text − background) × level / 15'),
        (compare, 'Same letters, same size', ''),
    ]

    for i in range(round(end * FRAME_RATE)):
        t = i / FRAME_RATE
        frame = base.copy()
        draw = ImageDraw.Draw(frame)

        caption, note = [entry[1:] for entry in captions if t >= entry[0]][-1]
        if t < compare:
            progress = ease(t, zoom_in, zoom_in + 2) - ease(t, zoom_out, compare - 0.2)
            zoom = far_zoom * (near_zoom / far_zoom) ** progress
            # Moves in a straight line on the screen
            weight = (1 / zoom - 1 / near_zoom) / (1 / far_zoom - 1 / near_zoom)
            center = [near + (far - near) * weight
                      for near, far in zip(near_center, far_center)]

            split = round(Magnifier.WIDTH * ease(t, wipe, wipe + 1.8))
            if split < Magnifier.WIDTH:
                view = magnifiers[1].get_view(zoom, center)
            if split:
                number_opacity = ease(t, numbers, numbers + 0.6) - \
                    ease(t, zoom_out - 0.5, zoom_out)
                smooth = magnifiers[4].get_view(zoom, center, levels[4], number_opacity)
                if split == Magnifier.WIDTH:
                    view = smooth
                else:
                    view.paste(smooth.crop((0, 0, split, Magnifier.HEIGHT)), (0, 0))
                    ImageDraw.Draw(view).rectangle(
                        (split - 3, 0, split + 2, Magnifier.HEIGHT), fill=images.ORANGE)
            frame.paste(view, (MARGIN, view_y))
        else:
            for x, bpp in ((MARGIN, 1), (MARGIN + 490, 4)):
                draw.rectangle((x, view_y, x + 469, view_y + Magnifier.HEIGHT - 1),
                               fill=levels[bpp][0])
                letters = screens[bpp].crop((13, 18, 103, 84))
                for zoom, y in ((5, 24), (2, 390), (1, 550)):
                    view = images.scale(letters, zoom)
                    frame.paste(view, (x + (470 - view.width) // 2, view_y + y))
                draw_text(draw, view_y + 590, f'{bpp} bpp', 32, images.ORANGE, True, x + 20)

        draw_text(draw, 838, caption, 40, images.TEXT, True)
        draw_text(draw, 892, note, 32, images.DIM)
        if t < wipe:
            draw_levels(draw, levels[1], MARGIN, 960, 960, 60)
        elif t < compare:
            count = 1 + int(15 * min((t - wipe) / 1.8, 1))
            draw_levels(draw, levels[4], MARGIN, 960, 960, 60, count)
        else:
            draw_text(draw, 892, 'Shown at 5×, 2× and 1×', 32, images.DIM)
        yield frame


def create_colors(load, values):
    base, draw = create_frame('One font, any two colors',
                              'Fonts store levels. Colors are mixed when drawing.')

    tile = 470
    # The curve that the previous scene shows
    detail_crop = (65, 31, 81, 47)
    tiles = []
    for i in range(4):
        screen = load(f'colors_{i}')
        text, background = screen.getpixel((30, 53)), screen.getpixel((0, 0))
        image = Image.new('RGB', (tile, 410), background)
        image.paste(images.scale(screen.crop((13, 18, 103, 84)), 2), (16, 90))
        image.paste(images.scale(screen.crop(detail_crop), 15), (212, 36))
        image_draw = ImageDraw.Draw(image)
        image_draw.rectangle((210, 34, 453, 277), outline=text, width=2)
        x, y = 16 + 2 * (detail_crop[0] - 13), 90 + 2 * (detail_crop[1] - 18)
        image_draw.rectangle((x - 2, y - 2, x + 33, y + 33), outline=text, width=2)

        # The library's colors for the 16 levels, found in the same pixels
        reference = load('bpp_4')
        levels = get_levels(reference, 4)
        colors = [None] * len(levels)
        for color, level in zip(screen.get_flattened_data(),
                                reference.get_flattened_data()):
            colors[levels.index(level)] = color
        for level, color in enumerate(colors):
            left = 17 + 436 * level // 16
            image_draw.rectangle((left, 316, 17 + 436 * (level + 1) // 16 - 1, 380), fill=color)
        image_draw.rectangle((15, 314, 454, 382), outline=text, width=2)
        tiles.append(image)

    for i in range(round(COLORS_TIME * FRAME_RATE)):
        t = i / FRAME_RATE
        frame = base.copy()
        for j, image in enumerate(tiles):
            x, y = MARGIN + (j % 2) * 490, 180 + (j // 2) * 430
            opacity = ease(t, 0.35 * j, 0.35 * j + 0.4)
            under = frame.crop((x, y, x + image.width, y + image.height))
            frame.paste(Image.blend(under, image, opacity), (x, y))
        yield frame


def create_bits_per_pixel(load, values):
    savings = [values[f'bitmaps_{bpp}'] / values[f'bpp_{bpp}'] for bpp in range(1, 5)]
    base, draw = create_frame(f'Fonts {min(savings):.1f} to {max(savings):.1f} times smaller in flash',
                              'Than uncompressed. Roboto Medium 48 px, 95 ASCII characters')

    # The same curve as in the previous scenes
    detail_crop = (65, 31, 81, 47)
    bar_x = 440
    bar_scale = 440 / values['bitmaps_4']
    for bpp in range(1, 5):
        y = 180 + (bpp - 1) * 205
        screen = load(f'bpp_{bpp}')
        base.paste(images.scale(screen.crop((13, 18, 103, 84)), 2), (MARGIN - 8, y + 26))
        base.paste(images.scale(screen.crop(detail_crop), 11), (236, y + 4))
        draw.rectangle((234, y + 2, 413, y + 181), outline=images.BORDER, width=2)
        draw_text(draw, y, f'{bpp} bpp, {1 << bpp} levels', 32, images.TEXT, True, bar_x)

    draw.rectangle((MARGIN, 1019, MARGIN + 26, 1045), fill=images.GRAY)
    draw_text(draw, 1014, 'Uncompressed bitmaps', 30, images.DIM, x=MARGIN + 40)
    draw.rectangle((470, 1019, 496, 1045), fill=images.ORANGE)
    draw_text(draw, 1014, 'mcu-renderer font', 30, images.DIM, x=510)

    for i in range(round(BPP_TIME * FRAME_RATE)):
        t = i / FRAME_RATE
        frame = base.copy()
        draw = ImageDraw.Draw(frame)
        for bpp in range(1, 5):
            y = 180 + (bpp - 1) * 205
            start = 0.3 + 0.25 * bpp
            for name, offset, color in ((f'bitmaps_{bpp}', 54, images.GRAY),
                                        (f'bpp_{bpp}', 120, images.ORANGE)):
                progress = ease(t, start, start + 0.9)
                right = bar_x + round(values[name] * bar_scale * progress)
                draw.rectangle((bar_x, y + offset, right, y + offset + 50), fill=color)
                if progress == 1:
                    draw_text(draw, y + offset + 8, images.get_kilobytes(values[name]),
                              30, images.TEXT, x=right + 14)
        yield frame


def create_end(load, values):
    base = Image.new('RGB', (SIZE, SIZE), images.BACKGROUND)
    draw = ImageDraw.Draw(base)
    draw_text(draw, 130, 'mcu-renderer', 84, images.TEXT, True)
    draw_text(draw, 240, 'C graphics library for microcontrollers', 38, images.DIM)

    rows = [
        ('Displays', 'ST7789, ILI9341, ST7565'),
        ('Draws', 'Text, rectangles, bitmaps, images'),
        ('Doesn’t draw', 'Lines, circles, widgets'),
        ('Fonts', 'Converts TTF, OTF, WOFF, BDF, PCF'),
        ('License', 'MIT'),
    ]
    for i, (label, text) in enumerate(rows):
        y = 380 + 88 * i
        draw_text(draw, y, label, 36, images.DIM)
        draw_text(draw, y, text, 36, images.TEXT, True, 330)

    draw_text(draw, 870, 'github.com/Gissio/mcu-renderer', 46, images.ORANGE, True)
    draw_text(draw, 1010, 'Screens in this video: the library’s ST7789 driver on an '
              'emulated display.', 26, images.DIM)

    for _ in range(END_TIME * FRAME_RATE):
        yield base


# Video

def fade_scenes(scenes):
    """Joins the scenes, fading each one in from the last frame of the previous one"""
    fade_num = round(FADE_TIME * FRAME_RATE)
    last = None
    for scene in scenes:
        previous = last
        for i, frame in enumerate(scene):
            last = frame
            if previous and i < fade_num:
                frame = Image.blend(previous, frame, (i + 1) / (fade_num + 1))
            yield frame


def encode(ffmpeg, frames, path):
    # H.264 with 4:2:0 color and the index at the start plays everywhere
    process = subprocess.Popen(
        [ffmpeg, '-y', '-loglevel', 'error',
         '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', f'{SIZE}x{SIZE}',
         '-r', str(FRAME_RATE), '-i', '-',
         '-vf', 'scale=out_color_matrix=bt709:out_range=tv',
         '-c:v', 'libx264', '-preset', 'slow', '-crf', '16', '-pix_fmt', 'yuv420p',
         '-colorspace', 'bt709', '-color_primaries', 'bt709', '-color_trc', 'bt709',
         '-movflags', '+faststart', str(path)],
        stdin=subprocess.PIPE)
    frame_num = 0
    try:
        for frame in frames:
            process.stdin.write(frame.tobytes())
            frame_num += 1
        process.stdin.close()
    except OSError:
        pass  # ffmpeg stopped, and has printed why
    if process.wait():
        sys.exit('error: ffmpeg failed')

    return frame_num / FRAME_RATE


def main():
    build = FOLDER / 'build'

    parser = argparse.ArgumentParser(
        description='Generates the promotional video of mcu-renderer.')
    parser.add_argument('-o', '--output', type=Path, default=build / 'mcu-renderer.mp4',
                        help='output file (default: docs/video/build/mcu-renderer.mp4)')
    parser.add_argument('--cc', default=os.environ.get('CC', 'gcc'),
                        help='C compiler (default: the CC environment variable, or gcc)')
    parser.add_argument('--ffmpeg', default='ffmpeg', help='ffmpeg program')
    args = parser.parse_args()

    ffmpeg = shutil.which(args.ffmpeg)
    if not ffmpeg:
        sys.exit(f'error: "{args.ffmpeg}" not found; set it with --ffmpeg')

    build.mkdir(exist_ok=True)
    args.output.parent.mkdir(parents=True, exist_ok=True)

    images.build_fonts(build)
    values = render(build, args.cc)
    for name, value in values.items():
        print(f'{name}: {value}')

    def load(name):
        return Image.open(build / f'{name}.ppm').convert('RGB')

    duration = encode(ffmpeg, fade_scenes([
        create_app(load, values),
        create_antialiasing(load, values),
        create_colors(load, values),
        create_ram(load, values),
        create_bits_per_pixel(load, values),
        create_update(build, load, values),
        create_processor(load, values),
        create_end(load, values),
    ]), args.output)
    print(f'Saved {args.output} ({duration:.1f} s)')


if __name__ == '__main__':
    main()
