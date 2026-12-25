/*
 * home_grid_ap30.c -- AP30 home as a 3x2 grid of icon tiles.
 *
 * Used instead of the big rows when the active theme ships an icons.bin
 * (home_icons.h). Runs from aerogel.apx: home_ap30.c only gets an icon set
 * when apx_ok(), so nothing here is reached without it.
 */
#include "home_ap30.h"
#include "home_icons.h"
#include "../theme.h"
#include "../internal/hal.h"
#include "drivers/font.h"

#define ICON_PX (HOME_ICONS_W * 2)      /* drawn at 2x */

/* In .apx_bss: the main .bss has no room to spare. +1: fs_load_file's NUL. */
uint8_t g_home_icons[HOME_ICONS_BYTES + 1];

static void icon2x(const uint8_t *set, int icon, int x, int y, uint16_t bg)
{
    uint16_t row[ICON_PX];
    int r, c;

    for (r = 0; r < HOME_ICONS_H; r++) {
        for (c = 0; c < HOME_ICONS_W; c++) {
            int v = home_icons_px(set, icon, c, r);

            row[2 * c] = row[2 * c + 1] = v ? home_icons_color(set, v) : bg;
        }
        display_blit_span(x, y + 2 * r, ICON_PX, row);
        display_blit_span(x, y + 2 * r + 1, ICON_PX, row);
    }
}

void home_grid_draw(const uint8_t *set, int cursor, const char *const *label,
                    int top)
{
    int tw = DISPLAY_W / 3, th = (DISPLAY_H - top) / 2;
    int i;

    for (i = 0; i < HOME_ICONS_COUNT; i++) {
        int x = (i % 3) * tw, y = top + (i / 3) * th;
        int sel = (i == cursor);
        /* The selected tile is a filled card, not an outline: the rounded
         * glass cuts a corner tile, and a cut fill reads better than a cut
         * line. */
        uint16_t bg = sel ? THEME_COLOR_SELECT_BG : THEME_COLOR_BG;

        display_fill_rect(x + 1, y + 1, x + tw - 2, y + th - 2, bg);
        icon2x(set, i, x + (tw - ICON_PX) / 2, y + 8, bg);
        display_draw_text(x + (tw - THEME_TEXT_W(font_cells(label[i]))) / 2,
                          y + 78, label[i],
                          sel ? THEME_COLOR_ACCENT : THEME_COLOR_FG, bg);
    }
}
