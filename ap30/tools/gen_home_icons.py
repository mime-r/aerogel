#!/usr/bin/env python3
"""Generate the AP30 home icon set (icons.bin) for each theme in ap30/sd/themes.

Six 32x32 icons, 4 bits per pixel, one shared 16-colour palette taken from the
theme's own colours, so a set costs 3112 bytes. The art is drawn here from
plain shapes (our own designs); nothing is imported from other firmware.

  gen_home_icons.py                 write ap30/sd/themes/<id>/icons.bin
  gen_home_icons.py --preview X.png also render the home grid per theme (needs Pillow)

File layout (little endian), matched by firmware/ui/screens/home_icons.h:
  0  "AGI1"   4  count=6   5  width=32   6  height=32   7  0
  8  16 x RGB565 palette (index 0 = transparent)
  40 count x 512 bytes, high nibble = left pixel
"""
import math
import os
import re
import struct
import sys

W = H = 32
COUNT = 6
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
THEMES = os.path.join(ROOT, "ap30", "sd", "themes")
KEYS = ["background", "surface", "text", "text_dim", "accent", "danger", "success"]
# palette indices: theme colours, then shades mixed by build()
T, INK, DIM, ACC, OK, BAD, MID, DARK, ACCD, HI = range(10)
LOWER = {INK: MID, MID: DARK, DIM: DARK, ACC: ACCD, HI: ACC}
LABELS = ["Playing", "Library", "Files", "Settings", "Games", "Bluetooth"]


class Canvas:
    def __init__(self):
        self.p = [[T] * W for _ in range(H)]

    def px(self, x, y, c):
        if 0 <= x < W and 0 <= y < H:
            self.p[y][x] = c

    def rect(self, x0, y0, x1, y1, c):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.px(x, y, c)

    def disc(self, cx, cy, r, c, inner=0.0, top_only=False):
        for y in range(H):
            for x in range(W):
                d = math.hypot(x - cx, y - cy)
                if inner <= d <= r and (not top_only or y <= cy):
                    self.px(x, y, c)

    def line(self, x0, y0, x1, y1, c, t=2):
        n = int(max(abs(x1 - x0), abs(y1 - y0)) * 2) or 1
        for i in range(n + 1):
            x = x0 + (x1 - x0) * i / n
            y = y0 + (y1 - y0) * i / n
            self.rect(int(x), int(y), int(x) + t - 1, int(y) + t - 1, c)

    def bevel(self):
        """Darken the bottom and right edge of every shape: cheap depth."""
        src = [r[:] for r in self.p]
        for y in range(H):
            for x in range(W):
                c = src[y][x]
                below = src[y + 1][x] if y + 1 < H else T
                right = src[y][x + 1] if x + 1 < W else T
                if c in LOWER and (below == T or right == T):
                    self.p[y][x] = LOWER[c]
        return self


def icon_playing():        # headphones
    c = Canvas()
    c.disc(15.5, 16, 12.5, INK, inner=10.0, top_only=True)
    for x0 in (2, 22):
        c.rect(x0, 15, x0 + 7, 27, INK)
        c.rect(x0 + 1, 14, x0 + 6, 28, INK)
        c.rect(x0 + 2, 17, x0 + 5, 25, ACC)
        c.rect(x0 + 2, 17, x0 + 5, 18, HI)
    return c.bevel()


def icon_library():        # music note over a record
    c = Canvas()
    c.disc(13, 18, 11.5, INK)
    c.disc(13, 18, 8.5, MID, inner=7.5)
    c.disc(13, 18, 4.0, ACC)
    c.disc(13, 18, 1.2, T)
    c.rect(22, 4, 24, 22, HI)
    c.rect(24, 4, 29, 7, HI)
    c.disc(21.5, 23, 3.4, HI)
    return c.bevel()


def icon_files():          # folder
    c = Canvas()
    c.rect(3, 6, 12, 9, ACCD)
    c.rect(3, 9, 28, 25, ACCD)
    c.rect(3, 12, 28, 26, ACC)
    c.rect(3, 12, 28, 13, HI)
    c.rect(8, 18, 16, 19, ACCD)
    return c.bevel()


def icon_settings():       # gear: square teeth, open centre
    c = Canvas()
    for y in range(H):
        for x in range(W):
            dx, dy = x - 15.5, y - 15.5
            for k in range(8):
                a = k * math.pi / 4
                along = dx * math.cos(a) + dy * math.sin(a)
                across = -dx * math.sin(a) + dy * math.cos(a)
                if 7 <= along <= 14 and abs(across) <= 2.6:
                    c.px(x, y, INK)
    c.disc(15.5, 15.5, 10.5, INK)
    c.disc(15.5, 15.5, 7.0, MID, inner=5.5)
    c.disc(15.5, 15.5, 4.2, T)
    return c.bevel()


def icon_games():          # handheld console
    c = Canvas()
    c.rect(3, 8, 28, 24, INK)
    c.rect(4, 7, 27, 25, INK)
    c.rect(11, 10, 20, 19, DARK)
    c.rect(12, 11, 19, 18, ACC)
    c.rect(14, 13, 14, 14, DARK)
    c.rect(17, 13, 17, 14, DARK)
    c.rect(14, 16, 17, 16, DARK)
    c.rect(5, 14, 9, 15, DARK)
    c.rect(6, 12, 7, 17, DARK)
    c.disc(24, 13, 1.5, BAD)
    c.disc(25, 18, 1.5, OK)
    return c.bevel()


def icon_bluetooth():      # rune with a wave each side
    c = Canvas()
    for a, b in (((15, 4), (15, 27)), ((15, 4), (21, 10)), ((21, 10), (9, 21)),
                 ((9, 10), (21, 21)), ((21, 21), (15, 27))):
        c.line(a[0], a[1], b[0], b[1], INK)
    for x in (4, 26):
        c.rect(x, 13, x + 1, 18, ACC)
    for x in (1, 29):
        c.rect(x, 14, x + 1, 17, ACCD)
    return c.bevel()


ICONS = [icon_playing, icon_library, icon_files, icon_settings, icon_games,
         icon_bluetooth]


def read_theme(path):
    vals = {}
    with open(path, encoding="utf-8") as f:
        for ln in f:
            m = re.match(r"\s*(\w+)\s*=\s*(\S+)", ln)
            if m:
                vals[m.group(1)] = m.group(2)
    return [int(vals[k], 16) for k in KEYS]


def mix(a, b, k):
    """RGB565 blend: k of a, the rest b."""
    ra, rb = rgb(a), rgb(b)
    r, g, bl = (round(ra[i] * k + rb[i] * (1 - k)) for i in range(3))
    return ((r * 31 // 255) << 11) | ((g * 63 // 255) << 5) | (bl * 31 // 255)


def build(colors):
    bg, surface, text, dim, accent, danger, success = colors
    pal = [bg, text, dim, accent, success, danger,
           mix(text, surface, 0.6), mix(text, surface, 0.25),
           mix(accent, surface, 0.55), mix(accent, 0xFFFF, 0.55)] + [0] * 6
    out = bytearray(b"AGI1" + bytes([COUNT, W, H, 0]))
    out += struct.pack("<16H", *pal)
    for fn in ICONS:
        p = fn().p
        for y in range(H):
            for x in range(0, W, 2):
                out.append((p[y][x] << 4) | p[y][x + 1])
    assert len(out) == 40 + COUNT * W * H // 2
    return bytes(out), pal


def rgb(c):
    return (round((c >> 11) * 255 / 31), round(((c >> 5) & 63) * 255 / 63),
            round((c & 31) * 255 / 31))


def font8x8():
    src = open(os.path.join(ROOT, "firmware", "drivers", "font8x8.c")).read()
    rows = re.findall(r"\{\s*((?:0x[0-9A-Fa-f]{2}\s*,?\s*){8})\}", src)
    return [[int(v, 16) for v in re.findall(r"0x[0-9A-Fa-f]{2}", r)] for r in rows]


def preview(path, themes):
    """Mirror of home_grid_ap30.c: 284x216 viewport, 22 px strip, 3x2 tiles."""
    from PIL import Image

    font, dw, dh, sh, k = font8x8(), 284, 216, 22, 2
    sheet = Image.new("RGB", ((dw + 10) * len(themes) * k, dh * k), (40, 40, 40))
    for n, (name, colors) in enumerate(themes):
        bg, surface, text, dim, accent, _d, _s = colors
        blob, pal = build(colors)
        im = Image.new("RGB", (dw, dh), rgb(bg))
        px = im.load()

        def fill(x0, y0, x1, y1, c):
            for y in range(max(y0, 0), min(y1, dh - 1) + 1):
                for x in range(max(x0, 0), min(x1, dw - 1) + 1):
                    px[x, y] = rgb(c)

        def txt(x, y, s, fg):
            for ch in s:
                g = font[ord(ch) - 32]
                for r in range(8):
                    for c in range(8):
                        if g[r] & (0x80 >> c) and 0 <= x + c < dw:
                            px[x + c, y + r] = rgb(fg)
                x += 8

        txt(30, 5, "Aerogel", accent)
        txt(dw - 30 - 8 * 6, 5, "Vol 20", dim)
        fill(0, sh - 2, dw - 1, sh - 2, dim)
        tw, th = dw // 3, (dh - sh) // 2
        for i in range(COUNT):
            x0, y0, sel = (i % 3) * tw, sh + (i // 3) * th, i == 0
            tbg = surface if sel else bg
            fill(x0 + 1, y0 + 1, x0 + tw - 2, y0 + th - 2, tbg)
            ix, iy = x0 + (tw - 64) // 2, y0 + 8
            for y in range(H):
                for x in range(W):
                    b = blob[40 + i * 512 + y * 16 + x // 2]
                    v = (b >> 4) if x % 2 == 0 else (b & 15)
                    if v:
                        fill(ix + 2 * x, iy + 2 * y, ix + 2 * x + 1, iy + 2 * y + 1, pal[v])
            lab = LABELS[i]
            txt(x0 + (tw - 8 * len(lab)) // 2, y0 + 78, lab, accent if sel else text)
        sheet.paste(im.resize((dw * k, dh * k), Image.NEAREST), (n * (dw + 10) * k, 0))
    sheet.save(path)


def main():
    themes = []
    for tid in sorted(os.listdir(THEMES)):
        cfg = os.path.join(THEMES, tid, "theme.cfg")
        if not os.path.isfile(cfg):
            continue
        colors = read_theme(cfg)
        blob, _ = build(colors)
        with open(os.path.join(THEMES, tid, "icons.bin"), "wb") as f:
            f.write(blob)
        themes.append((tid, colors))
        print("%s: icons.bin %d bytes" % (tid, len(blob)))
    if "--preview" in sys.argv:
        preview(sys.argv[sys.argv.index("--preview") + 1], themes)


if __name__ == "__main__":
    main()
