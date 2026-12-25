/*
 * home_ap30.c — Hidizs AP30 home: a short list of big rows.
 *
 * Status strip on top (title left, volume/battery right), then one row per
 * destination with a 2x label and a 1x caption. Up/Down move (wrapping),
 * Select opens. Same inversion focus as every other list. Drawn with the
 * plain display calls only, so it costs no more than the classic menu.
 *
 * Stack: [classic root list, home]. The classic list is not reachable from
 * here any more: USB storage comes up when the cable is plugged in, and
 * System (index, diagnostics) is in Settings.
 */
#include <string.h>

#include "screens.h"
#include "theme_ui.h"
#include "home_ap30.h"
#include "../theme.h"
#include "../internal/hal.h"
#include "drivers/font.h"
#include "player.h"
#include "rechord_version.h"

#define HOME_STATUS_H 22
#define HOME_ROWS     5
#define HOME_TILES    6   /* grid: the rows plus Bluetooth */

static home_ap30_actions_t s_act;
static int s_cursor;
static const uint8_t *s_icons;   /* non-NULL: draw the grid */

static const char *const k_label[HOME_ROWS] = {
    "Now Playing", "Library", "Files", "Settings", "Games",
};
static const char *const k_caption[HOME_ROWS] = {
    0, "Artists, albums, songs", "Browse folders",
    "Sound, display, system", "Game Boy / Color (Games)",
};

static const char *const k_tile[HOME_TILES] = {
    "Playing", "Library", "Files", "Settings", "Games", "Bluetooth",
};

void home_ap30_set_actions(const home_ap30_actions_t *a)
{
    s_act = *a;
}

void home_ap30_set_icons(const uint8_t *set)
{
    s_icons = set;
    if (!set && s_cursor >= HOME_ROWS)
        s_cursor = 0;
}

int home_ap30_is_grid(void)
{
    return s_icons != 0;
}

/* 8x8 glyphs at 2x: a 16x16 cell per character, opaque. */
static void text2x(int x, int y, const char *s, uint16_t fg, uint16_t bg)
{
    for (; *s; s++, x += 16) {
        const uint8_t *g = font_glyph((uint8_t)*s);
        int r, c;

        if (x + 15 >= DISPLAY_W)
            break;
        display_fill_rect(x, y, x + 15, y + 15, bg);
        for (r = 0; r < 8; r++)
            for (c = 0; c < 8; c++)
                if (g[r] & (0x80u >> c))
                    display_fill_rect(x + 2 * c, y + 2 * r,
                                      x + 2 * c + 1, y + 2 * r + 1, fg);
    }
}

static const char *now_caption(void)
{
    switch (player_get_state()) {
    case PLAYER_PLAYING: return "Playing";
    case PLAYER_PAUSED:  return "Paused";
    default:             return "Nothing playing";
    }
}

static void home_draw(void)
{
    int row_h = (DISPLAY_H - HOME_STATUS_H) / HOME_ROWS;
    int i;

    display_clear(THEME_COLOR_BG);

    display_draw_text(THEME_TITLE_INSET, 5, PRODUCT_NAME, THEME_COLOR_ACCENT, THEME_COLOR_BG);
    if (s_act.status) {
        const char *st = s_act.status();

        if (st && st[0]) {
            int tx = DISPLAY_W - THEME_TITLE_INSET - THEME_TEXT_W(font_cells(st));

            display_draw_text(tx, 5, st, THEME_COLOR_DIM, THEME_COLOR_BG);
        }
    }
    display_fill_rect(0, HOME_STATUS_H - 2, DISPLAY_W - 1, HOME_STATUS_H - 2,
                      THEME_COLOR_DIM);

    if (s_icons) {
        home_grid_draw(s_icons, s_cursor, k_tile, HOME_STATUS_H);
        return;
    }
    for (i = 0; i < HOME_ROWS; i++) {
        int y = HOME_STATUS_H + i * row_h;
        int sel = (i == s_cursor);
        uint16_t bg = sel ? THEME_COLOR_FG : THEME_COLOR_BG;
        uint16_t fg = sel ? THEME_COLOR_BG : THEME_COLOR_FG;
        uint16_t dim = sel ? THEME_COLOR_BG : THEME_COLOR_DIM;
        const char *cap = (i == 0) ? now_caption() : k_caption[i];

        if (sel)
            display_fill_rect(0, y + 1, DISPLAY_W - 1, y + row_h - 2, bg);
        text2x(10, y + 3, k_label[i], fg, bg);
        if (cap)
            display_draw_text(10, y + 21, cap, dim, bg);   /* 12 px: clear of the edge */
    }
}

static void run(int i)
{
    void (*fn)(void) = 0;

    switch (i) {
    case 0: fn = s_act.now_playing; break;
    case 1: fn = s_act.library;     break;
    case 2: fn = s_act.files;       break;
    case 3: fn = s_act.settings;    break;
    case 4: fn = s_act.games;       break;
    case 5: fn = s_act.bluetooth;   break;
    }
    if (fn)
        fn();
}

static void home_event(const input_event_t *ev)
{
    int n = s_icons ? HOME_TILES : HOME_ROWS;
    int step = s_icons ? 3 : 1;   /* grid: Up/Down change row */

    if (ev->kind == INPUT_LONG || ev->kind == INPUT_RELEASE)
        return;
    switch (ev->type) {
    case KEY_UP:
        s_cursor = (s_cursor + n - step) % n;
        break;
    case KEY_DOWN:
        s_cursor = (s_cursor + step) % n;
        break;
    case KEY_LEFT:                /* delivered only while the grid is up */
        s_cursor = (s_cursor + n - 1) % n;
        break;
    case KEY_RIGHT:
        s_cursor = (s_cursor + 1) % n;
        break;
    case KEY_SELECT:
        if (ev->kind == INPUT_PRESS)
            run(s_cursor);
        break;
    default:
        return;   /* BACK: home is the top level; POWER/MENU are global */
    }
    ui_invalidate_all();
}

static void home_enter(void)
{
    theme_ui_disarm();
}

const ui_screen_t home_ap30_screen = {
    "home",
    home_enter,
    NULL,
    home_draw,
    home_event,
    0,
};
