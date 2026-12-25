/*
 * home_icons.h -- AP30 home icon set (a theme's icons.bin), header-only.
 *
 * Six 32x32 icons, 4 bits per pixel, one 16-colour RGB565 palette (index 0 is
 * transparent). Written by ap30/tools/gen_home_icons.py:
 *
 *    0  "AGI1"   4  count   5  width   6  height   7  0
 *    8  16 x RGB565, little endian
 *   40  count x (width * height / 2) bytes, high nibble = left pixel
 */
#ifndef RECHORD_UI_HOME_ICONS_H
#define RECHORD_UI_HOME_ICONS_H

#include <stdint.h>

#define HOME_ICONS_COUNT 6
#define HOME_ICONS_W     32
#define HOME_ICONS_H     32
#define HOME_ICONS_HDR   40
#define HOME_ICONS_EACH  (HOME_ICONS_W * HOME_ICONS_H / 2)
#define HOME_ICONS_BYTES (HOME_ICONS_HDR + HOME_ICONS_COUNT * HOME_ICONS_EACH)

/* 1 when <len> bytes at b are a complete set of the one shape we draw. */
static inline int home_icons_valid(const uint8_t *b, long len)
{
    return b && len >= HOME_ICONS_BYTES &&
           b[0] == 'A' && b[1] == 'G' && b[2] == 'I' && b[3] == '1' &&
           b[4] == HOME_ICONS_COUNT && b[5] == HOME_ICONS_W &&
           b[6] == HOME_ICONS_H;
}

/* Palette entry 0..15 as RGB565. */
static inline uint16_t home_icons_color(const uint8_t *b, int idx)
{
    const uint8_t *p = b + 8 + 2 * (idx & 15);

    return (uint16_t)(p[0] | (p[1] << 8));
}

/* Palette index of one pixel; 0 (transparent) outside the icon. */
static inline int home_icons_px(const uint8_t *b, int icon, int x, int y)
{
    uint8_t v;

    if (icon < 0 || icon >= HOME_ICONS_COUNT || x < 0 || x >= HOME_ICONS_W ||
        y < 0 || y >= HOME_ICONS_H)
        return 0;
    v = b[HOME_ICONS_HDR + icon * HOME_ICONS_EACH + y * (HOME_ICONS_W / 2) +
          x / 2];
    return (x & 1) ? (v & 15) : (v >> 4);
}

#endif
