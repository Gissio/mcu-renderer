/*
 * MCU renderer example
 * Greetings
 *
 * (C) 2026 Gissio
 *
 * License: MIT
 */

// font_greetings24_4bpp.h only has the characters used in this file. After
// changing a greeting, create it again from the root of the repository:
//
//   python tools/textproc.py -c greetings.h
//   python tools/fontconv.py -s <output of textproc> -p 34 -b 4 -a 34 -c 24
//       fonts/Roboto-Medium.ttf font_greetings24_4bpp.h

#if !defined(GREETINGS_H)
#define GREETINGS_H

// UTF-8
static const char *const greetings[] = {
    "Hello, world!",
    "¡Hola, mundo!",
    "Γεια σου, κόσμε!",
    "Bonjour le monde !",
    "Привет, мир!",
    "Merhaba dünya!",
    "Chào thế giới!",
    "Witaj, świecie!",
};

#define GREETING_NUM (sizeof(greetings) / sizeof(greetings[0]))

#endif
