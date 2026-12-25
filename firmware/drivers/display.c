/*
 * display.c -- ReChord clean-room RGB565 display driver.
 *
 * Implements the display.h contract against the panel_io.h transport.
 * Pure C99, no hardware headers: everything target-specific is behind
 * panel_io (panel_io_rknanoc.c on target, panel_io_sim.c on host).
 *
 * Framebuffer model (hardware contract): a single RGB565 buffer with a
 * fixed 640-byte row pitch (DISPLAY_ROW_BYTES = 320 px * 2 B). Row y
 * starts at byte offset y * DISPLAY_ROW_BYTES. Draw calls only touch the
 * buffer; display_flush_rows() pushes row ranges over DCS 0x2A/0x2B/0x2C.
 */

#include "display.h"
#include "font.h"
#include "panel_io.h"

/* DCS command bytes used by the flush path. */
#define DCS_CASET  0x2A  /* column address set */
#define DCS_RASET  0x2B  /* row address set    */
#define DCS_RAMWR  0x2C  /* memory write       */

/* The whole screen lives in RAM; the linker script owns placement.
 * (170 rows * 640 B = 108,800 B -- see docs/rewrite/drivers.md.) */
static uint16_t display_fb[DISPLAY_H][DISPLAY_W] __attribute__((aligned(4)));

#ifdef BOARD_AP30
/* The AP30 glass has rounded corners. Pixels of the viewport outside a
 * circle of AP30_CORNER_R (panel coordinates, just over the glass's own
 * radius) are sent black, so filled bars get rounded ends that
 * follow the glass instead of being cut by it. s_corner[d] = columns masked
 * at each end of the row d panel rows from the top or bottom edge. */
#define AP30_CORNER_R    56
static uint8_t s_corner[AP30_CORNER_R];

static int isqrt(int v)
{
    int r = 0;

    while ((r + 1) * (r + 1) <= v)
        r++;
    return r;
}

static void corner_init(void)
{
    int y;

    for (y = 0; y < AP30_CORNER_R; y++) {
        int dy = AP30_CORNER_R - y;
        int px = AP30_CORNER_R -
                 isqrt(AP30_CORNER_R * AP30_CORNER_R - dy * dy);
        int c = px - AP30_SAFE_X;

        s_corner[y] = (uint8_t)(c > 0 ? c : 0);
    }
}

static int corner_inset(int y)
{
    int top = y + AP30_SAFE_Y, bottom = AP30_PANEL_H - 1 - top;
    int d = top < bottom ? top : bottom;

    return d < AP30_CORNER_R ? s_corner[d] : 0;
}
#endif

/* Send a 16-bit parameter big-endian (high byte first), as DCS expects. */
static void send_u16(uint16_t v)
{
    panel_io_send_data((uint8_t)(v >> 8));
    panel_io_send_data((uint8_t)(v & 0xFFu));
}

/* ---------------------------------------------------------------------------
 * Panel power-on init -- see panel_init_rknanoc.c.
 *
 * The DCS init sequence extracted from the reference firmware lives in
 * panel_init_rknanoc.c (byte-exact tables for the two panel variants the
 * reference supports, emitted through panel_io). This file only calls
 * panel_init_sequence() from display_init() below.
 * ------------------------------------------------------------------------ */

/* ---------------------------------------------------------------------------
 * Public API
 * ------------------------------------------------------------------------ */

#ifdef BOARD_AP30
/* The strip of glass around the viewport and the masked corners take the
 * colour of the last display_clear(), so they read as background instead of
 * a black frame. Repainted only when that colour changes. */
static uint16_t s_border;

static void panel_rect(int x0, int y0, int x1, int y1, uint16_t c)
{
    int n = (x1 - x0 + 1) * (y1 - y0 + 1);

    panel_io_send_cmd(DCS_CASET);
    send_u16((uint16_t)(AP30_PANEL_X0 + x0));
    send_u16((uint16_t)(AP30_PANEL_X0 + x1));
    panel_io_send_cmd(DCS_RASET);
    send_u16((uint16_t)y0);
    send_u16((uint16_t)y1);
    panel_io_send_cmd(DCS_RAMWR);
    while (n-- > 0)
        panel_io_send_pixel(c);
}

static void border_fill(uint16_t c)
{
    int w = AP30_PANEL_W - 1, h = AP30_PANEL_H - 1;

    panel_rect(0, 0, w, AP30_SAFE_Y - 1, c);
    panel_rect(0, AP30_PANEL_H - AP30_SAFE_BOTTOM, w, h, c);
    panel_rect(0, AP30_SAFE_Y, AP30_SAFE_X - 1, h - AP30_SAFE_BOTTOM, c);
    panel_rect(AP30_PANEL_W - AP30_SAFE_X, AP30_SAFE_Y, w, h - AP30_SAFE_BOTTOM, c);
}
#endif

void display_init(void)
{
#ifndef BOARD_AP30
    backlight_on();
#endif
    panel_io_init();
    panel_init_sequence();
#ifdef BOARD_AP30
    corner_init();
    /* Whole visible glass black, including the border the framebuffer
     * never covers. */
    panel_rect(0, 0, AP30_PANEL_W - 1, AP30_PANEL_H - 1, 0x0000);
#endif
    /* Observed draw_init contract: panel_init + clear screen + flush. */
    display_clear(0x0000);
    display_flush_rows(0, DISPLAY_H - 1);
#ifdef BOARD_AP30
    /* Light only after the first black frame: lit earlier, the panel showed
     * its uninitialised memory for a refresh or two (noise at power-on). */
    backlight_on();
#endif
}

void display_set_brightness(int level)
{
    backlight_set_level(level);
}

void display_fill_rect(int x0, int y0, int x1, int y1, uint16_t rgb565)
{
    int x, y;

    /* Clip to the screen; coordinates are inclusive on all edges. */
    if (x0 < 0) { x0 = 0; }
    if (y0 < 0) { y0 = 0; }
    if (x1 > DISPLAY_W - 1) { x1 = DISPLAY_W - 1; }
    if (y1 > DISPLAY_H - 1) { y1 = DISPLAY_H - 1; }
    if (x0 > x1 || y0 > y1) {
        return;   /* empty after clipping (incl. reversed input) */
    }

    {
        /* Two pixels per 32-bit store (both halves hold the same colour, so
         * endianness does not matter); an odd leading/trailing pixel is a
         * halfword store. */
        typedef uint32_t __attribute__((may_alias)) px2_t;
        uint32_t pair = (uint32_t)rgb565 | ((uint32_t)rgb565 << 16);

        for (y = y0; y <= y1; y++) {
            uint16_t *row = &display_fb[y][x0];
            int n = x1 - x0 + 1;
            px2_t *w;

            if (((uintptr_t)row & 2u) != 0u) {
                *row++ = rgb565;
                n--;
            }
            w = (px2_t *)(void *)row;
            for (x = 0; x + 1 < n; x += 2)
                *w++ = pair;
            if (n & 1)
                *(uint16_t *)(void *)w = rgb565;
        }
    }
}

void display_draw_text(int x, int y, const char *s, uint16_t fg, uint16_t bg)
{
    font_surface_t dst;

#ifdef BOARD_AP30
    /* Rounded glass: text that would start or end under a corner is slid
     * sideways to clear it, on every screen. */
    if (s != 0 && y >= 0 && y < DISPLAY_H) {
        extern unsigned char g_font12;
        int yb = y + (g_font12 ? 12 : 8) - 1;
        int c = corner_inset(y), cb, w;

        cb = corner_inset(yb < DISPLAY_H ? yb : DISPLAY_H - 1);
        if (cb > c)
            c = cb;
        if (c > 0) {
            c += 2;
            w = font_cells(s) * (g_font12 ? 6 : 8);
            if (x < c)
                x = c;
            else if (x + w > DISPLAY_W - c && DISPLAY_W - c - w >= c)
                x = DISPLAY_W - c - w;
        }
    }
#endif
    dst.fb = &display_fb[0][0];
    dst.w = DISPLAY_W;
    dst.h = DISPLAY_H;
    dst.pitch_px = DISPLAY_W;
    font_draw_text(&dst, x, y, s, fg, bg);
}

void display_bitmap1(int x, int y, int w, int h, int stride,
                     const uint8_t *bits, uint16_t fg, uint16_t bg)
{
    int row, col;

    if (bits == 0 || w <= 0 || h <= 0 || stride <= 0)
        return;
    for (row = 0; row < h; row++) {
        int py = y + row;

        if (py < 0 || py >= DISPLAY_H)
            continue;
        for (col = 0; col < w; col++) {
            int px = x + col;
            uint8_t byte;

            if (px < 0 || px >= DISPLAY_W)
                continue;
            byte = bits[row * stride + (col >> 3)];
            display_fb[py][px] = (byte & (uint8_t)(0x80u >> (col & 7)))
                                     ? fg : bg;
        }
    }
}

void (*display_pump)(void);

void display_flush_rect(int x0, int y0, int x1, int y1)
{
    int x, y;

    if (x0 < 0) { x0 = 0; }
    if (y0 < 0) { y0 = 0; }
    if (x1 > DISPLAY_W - 1) { x1 = DISPLAY_W - 1; }
    if (y1 > DISPLAY_H - 1) { y1 = DISPLAY_H - 1; }
    if (x0 > x1 || y0 > y1) {
        return;   /* empty rect */
    }

    display_stream_begin(x0, y0, x1, y1);
    for (y = y0; y <= y1; y++) {
        const uint16_t *row = &display_fb[y][0];

        /* A full-screen flush is long enough to drain the audio rings:
         * refill them every 16 rows. The RAMWR stream just pauses (the
         * panel bus and the card are separate pins). */
        if (display_pump != 0 && y > y0 && ((y - y0) & 15) == 0)
            display_pump();
#ifdef BOARD_AP30
        int c = corner_inset(y);

        if (c > 0) {   /* rounded glass: border colour outside the arc */
            for (x = x0; x <= x1; x++)
                panel_io_send_pixel((x < c || x >= DISPLAY_W - c)
                                        ? s_border : row[x]);
            continue;
        }
#endif
        for (x = x0; x <= x1; x++) {
            panel_io_send_pixel(row[x]);
        }
    }
}

void display_stream_begin(int x0, int y0, int x1, int y1)
{
    /* CASET: the inclusive column range (full width for a row flush). */
    panel_io_send_cmd(DCS_CASET);
    send_u16((uint16_t)(x0 + PANEL_COL_OFFSET));
    send_u16((uint16_t)(x1 + PANEL_COL_OFFSET));

    /* RASET: the inclusive row range y0..y1, mapped to physical panel
     * rows by PANEL_ROW_OFFSET (extracted contract: the reference's
     * flush routine sends row + 35 -- see display.h). */
    panel_io_send_cmd(DCS_RASET);
    send_u16((uint16_t)(y0 + PANEL_ROW_OFFSET));
    send_u16((uint16_t)(y1 + PANEL_ROW_OFFSET));

    /* RAMWR: the pixels, row-major, high byte first (panel_io contract). */
    panel_io_send_cmd(DCS_RAMWR);
}

void display_flush_rows(int y0, int y1)
{
    display_flush_rect(0, y0, DISPLAY_W - 1, y1);
}

void display_clear(uint16_t rgb565)
{
#ifdef BOARD_AP30
    if (rgb565 != s_border) {
        s_border = rgb565;
        border_fill(rgb565);
    }
#endif
    display_fill_rect(0, 0, DISPLAY_W - 1, DISPLAY_H - 1, rgb565);
}

void display_blit_span(int x, int y, int w, const uint16_t *src)
{
    int x0, x1, skip, i;

    if (src == 0 || w <= 0 || y < 0 || y >= DISPLAY_H)
        return;
    x0 = x;
    x1 = x + w - 1;
    skip = 0;
    if (x0 < 0) {
        skip = -x0;
        x0 = 0;
    }
    if (x1 > DISPLAY_W - 1)
        x1 = DISPLAY_W - 1;
    if (x0 > x1)
        return;
    for (i = x0; i <= x1; i++)
        display_fb[y][i] = src[skip++];
}

void *display_fb_raw(uint32_t *bytes)
{
    if (bytes != 0)
        *bytes = (uint32_t)sizeof display_fb;
    return (void *)&display_fb[0][0];
}
