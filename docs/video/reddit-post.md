# Reddit post

Attach the video created by `generate-video.py`. Check the rules of each subreddit on self-promotion before posting.

## Title

> mcu-renderer: a small C library for anti-aliased text on SPI color LCDs without a framebuffer (MIT)

## Text

I wrote mcu-renderer, a C library that draws anti-aliased text on small LCDs. Version 2.0 is out, with a new compressed font format.

**How it works**

- On color LCDs, it blends each glyph with its background in a small text buffer, sends it, and then fills the rest of the rectangle around the text. Each pixel is sent once, so the old value is never blanked first.
- The text buffer must hold the largest character box of your fonts, at one byte per pixel. That is 3.4 KB for the application in the video. An RGB565 framebuffer for 320×240 takes 153.6 KB.
- Fonts have 1 to 8 bits per pixel. At 4 bpp, each pixel has one of 16 levels, which the library mixes with the text and background colors while drawing, so one font works with any two colors.
- Fonts are compressed and decoded directly from flash. Roboto with 48 px capitals and the 95 ASCII characters takes 3.3 KB at 1 bpp and 11.0 KB at 4 bpp. The bitmaps alone would take 15.9 KB and 63.6 KB uncompressed.
- The processor only works when a value changes. On a 72 MHz Cortex-M3, I estimate about 29 ms to redraw the 64 px temperature and 4 ms for a 12 px reading, including SPI transfer at 36 MHz. With one update per second, that is about 3% and 0.4% of the time. No FPU or DMA needed.
- It supports UTF-8 and UTF-16, and includes a Python tool that converts TTF, OTF, WOFF, BDF and PCF fonts.

**Limitations**

- It only draws text, filled rectangles, monochrome bitmaps and RGB565 images. It has no lines, circles, widgets or touch input. If you need a full GUI, look at LVGL.
- The drivers are ST7789, ILI9341 and ST7565. The ST7565 one does use a framebuffer (1 KB for 128×64).
- It isn't meant for full-screen animation. At 10 updates per second, that 64 px value would take almost 30% of the processor.
- The smaller fonts of 2.0 cost processor time: drawing text takes about 2 to 3 times the instructions of version 1.
- It doesn't synchronize with the display refresh, so an update can still be visible halfway, with some digits new and some old.
- Avoiding the blank frame isn't unique to this library. Other libraries can do it with sprites, partial buffers or opaque text.

**About the video**

The screens come from the real ST7789 driver running on a PC with an emulated display, not from a camera, and the sensor values are simulated. The slow-motion part shows only SPI transfer time. The processor times are estimated from the instructions executed on an emulated Cortex-M3, without flash wait states, so expect real hardware to be somewhat slower. The scripts for the video and the benchmark are in the repository.

Code and documentation: https://github.com/Gissio/mcu-renderer

Feedback is welcome, especially on the API and on which display controllers to support next.
