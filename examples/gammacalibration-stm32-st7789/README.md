# ST7789 gamma calibration

A tool for finding the gamma settings of an ST7789 panel. With the wrong settings, anti-aliased text looks too thin or too heavy, and dark colors merge or stand out.

It shows a test pattern, lets you change the settings with four keys, and displays the register values to copy to your firmware. It runs on an STM32F103C8 (Blue Pill) with a 240×320 display.

## Connections

| Display | STM32 | | Key (to ground) | STM32 |
|---|---|---|---|---|
| RESX | PB0 | | Left | PA8 |
| CSX | PB1 | | Right | PA9 |
| DCX | PB10 | | Up | PA10 |
| SCL | PA5 | | Down | PA11 |
| SDA | PA7 | | | |

The keys use the internal pull-up resistors. To use other pins, change `src/display.c` and `src/keyboard.c`. If the colors look inverted, remove `MR_ST7789_INVON` from `src/display.c`.

## Test pattern

From top to bottom:

- **Patches**: stripes of two grays, surrounded by the solid gray that has the same average light at gamma 2.2.
- **Ramps**: 64 levels of gray and green, and 32 of red and blue.
- **Text**: anti-aliased text, light on dark and dark on light.
- **Settings**: the selected parameter, with its values for positive (P) and negative (N) polarity.

## Calibration

1. Look at the display straight on, from far enough that the stripes blend.
2. Select a parameter with *left* and *right*, and change it with *up* and *down*. Hold a key to repeat.
3. Change the parameters until the stripes in each patch match the gray around them:
   - If the stripes look lighter than the solid gray, that gray is too dark. If they look darker, it is too light.
   - Start with V20 and V43, which affect the middle grays the most, and then adjust the parameters between them and each end. The number is the gray level that the parameter sets, from 0 to 63. On panels with inverted colors, the order can be reversed.
4. Check that the gray ramp is even and has no tint, and that both text samples look equally heavy.
5. Press *left* on V0, or *right* on JP1, to show the register values, and write them down. They are lost when you turn off the power.

The display inverts the polarity of the pixels continuously, so the eye sees the average of both. For this reason, the tool changes P and N together. If the display flickers or keeps faint images, the two may be unbalanced: change the initial values of only one in `src/gamma.c`.

## Using the values

Send the values after initializing the display, in the order shown:

```c
static const uint8_t gamma_sequence[] = {
    MR_SEND_COMMAND(MR_ST7789_PVGAMCTRL),
    MR_SEND_DATA(0xd0), MR_SEND_DATA(0x00), // ... 14 values
    MR_SEND_COMMAND(MR_ST7789_NVGAMCTRL),
    MR_SEND_DATA(0xd0), MR_SEND_DATA(0x00), // ... 14 values
    MR_END(),
};

mr_send_sequence(&mr, gamma_sequence);
```

To continue a calibration later, put the values in `gamma_registers` in `src/gamma.c`.
