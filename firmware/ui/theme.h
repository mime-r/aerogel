/*
 * theme.h — ReChord UI theme bridge (colors come from the theme module).
 *
 * Integration decision (2026-10-09): the palette is NOT defined here any
 * more — every color reads `theme_get()` from firmware/theme/, so switching
 * themes at runtime restyles the whole UI without touching UI code (the
 * Rockbox-style goal). Geometry constants stay here: they derive from the
 * display/font contract and are not user-tunable data.
 *
 * Include resolution is deliberate: `../theme/theme.h` is a path relative to
 * THIS file, so it cannot collide with this header even though both are
 * named theme.h (quote-includes resolve the includer's directory first).
 */
#ifndef RECHORD_UI_THEME_H
#define RECHORD_UI_THEME_H

#include <stdint.h>
#include "../theme/theme.h"
#include "../theme/theme_pkg.h"

/* ---- color helpers ---------------------------------------------------- */

/* Pack 8-bit RGB into RGB565 (used by theme data tables and UI effects). */
#define THEME_RGB565(r, g, b)                                   \
    ((uint16_t)(((((uint16_t)(r) & 0xF8u) << 8) |               \
                 (((uint16_t)(g) & 0xFCu) << 3) |               \
                 (((uint16_t)(b) & 0xF8u) >> 3))))

/* ---- palette: live values from the active theme ----------------------- */
#define THEME_COLOR_BG        (theme_get()->background)
#define THEME_COLOR_FG        (theme_get()->text)
#define THEME_COLOR_DIM       (theme_get()->text_dim)
#define THEME_COLOR_ACCENT    (theme_get()->accent)
#define THEME_COLOR_WARM      (theme_get()->success)  /* status emphasis */
#define THEME_COLOR_SELECT_BG (theme_get()->surface)  /* selected row    */
#define THEME_COLOR_TITLE_BG  (theme_get()->surface)  /* title bar       */
#define THEME_COLOR_BAR_BG    (theme_get()->surface)  /* bar trough      */
#define THEME_COLOR_BAR_FG    (theme_get()->accent)   /* bar fill        */
#define THEME_COLOR_WARN      (theme_get()->danger)   /* errors          */

/* ---- typography --------------------------------------------------------
 * Built-in 8x8 (8 px cell, 12 px pitch) until /.rechord/FONT12.BIN loads
 * (drivers/font12.c): then 6 px half-width cells, 12 px glyphs, 14 px pitch.
 * THEME_TEXT_W() takes font_cells() units. */
extern unsigned char g_font12;
int font_cells(const char *s);          /* drivers/font.c */
#define THEME_FONT_NAME        (g_font12 ? "fusion-pixel-12" : "builtin-8x8")
#define THEME_FONT_W           (g_font12 ? 6 : 8)    /* px per cell          */
#define THEME_FONT_H           (g_font12 ? 12 : 8)   /* glyph height, px     */
#define THEME_LINE_H           (g_font12 ? 14 : 12)  /* line pitch, px       */
#define THEME_TEXT_YOFF        1   /* glyph top offset inside its line      */

/* ---- layout geometry (theme package data; built-in defaults otherwise) - */
/* These are LIVE: a package's [layout] keys move every list and Now Playing
 * without recompiling (BRNOMT-69). theme_layout() always returns a valid
 * struct, so no screen ever falls back to hardcoded coordinates. */
#define THEME_PAD              (theme_layout()->pad)
#define THEME_TITLE_H          (theme_layout()->title_h)
#ifdef BOARD_AP30
/* AP30: taller title bar, text centred in it. */
#define THEME_TITLE_TEXT_Y     ((THEME_TITLE_H - THEME_FONT_H) / 2 - THEME_TEXT_YOFF)
#else
#define THEME_TITLE_TEXT_Y     2   /* title text baseline offset in bar     */
#endif
#define THEME_ITEM_H           (theme_layout()->item_h)
/* Lists start right under the title bar. The animated band belongs to the
 * declarative skin home (selected by the package's `home=` key), not to
 * ordinary lists, so library/browser/settings keep the full panel height. */
#define THEME_MENU_TOP         (theme_layout()->title_h)
#define THEME_SCROLLBAR_W      3   /* right-edge scrollbar width, px        */
#define THEME_TEXT_W(len)      ((int)(len) * THEME_FONT_W)

/* Title bar: the AP30's rounded glass hides its ends, so the title is
 * centred and right-hand status stays THEME_TITLE_INSET in. */
#ifdef BOARD_AP30
#define THEME_TITLE_INSET      30
#define THEME_TITLE_X(s)       theme_title_x(DISPLAY_W - THEME_TEXT_W(font_cells(s)))
static inline int theme_title_x(int room)   /* display width - text width */
{
    int x = room / 2;

    return x < THEME_TITLE_INSET ? THEME_TITLE_INSET : x;
}
#else
#define THEME_TITLE_INSET      THEME_PAD
#define THEME_TITLE_X(s)       THEME_PAD
#endif

#endif /* RECHORD_UI_THEME_H */
