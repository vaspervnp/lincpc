#!/usr/bin/env python3
"""mksprite.py - a PNG to sprites for LinCPC's game modes (gfx.h, LinCPC.Graphics; gamemodes.md).

    tools/mksprite.py ship.png --mode 0 --pens 0,24,20,6,26 -o ship.h
    tools/mksprite.py hero.png --mode 1 --frame 16x16 --cs -o Hero.cs
    tools/mksprite.py title.png --mode 0 --no-mask --raw -o TITLE.SCR

Every pixel takes the nearest of the pens (the firmware's colour numbers 0-26, pen 0 first, as
gfx_inks takes them; without --pens: the colours gfx_open sets). A pixel that is transparent
(alpha under 128, or the colour --key names) leaves the screen as it is: the sprite is pairs of
bytes, the mask (1: keep the screen's bit) and the picture, for gfx_blitm. --no-mask writes
the picture alone, for gfx_blit, and transparent pixels become pen 0.

A byte holds 2 pixels in Mode 0, 4 in Mode 1, 8 in Mode 2. A sprite that does not start on a
byte moves in steps of 2 or 4 pixels; --shifts writes it once for each pixel of a byte (each
one a byte wider), for smooth movement: frame f, shift s is frame f * shifts + s.

--frame WxH cuts a sheet into frames, left to right and then down; they follow each other in
one array, SIZE bytes each.

Output: a C++ header (the array, and NAME_W bytes, NAME_H lines, NAME_FRAMES, NAME_SIZE), with
--cs a C# class (Name.Data, Name.W, Name.H, Name.Frames, Name.Size), with --raw the bytes alone,
a file to read at run time (a title picture: 80 x 200 bytes in the screen's order with --screen).
"""
import argparse, os, re, sys

LEVEL = (0x00, 0x80, 0xFF)
DEFAULT = {0: [0, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 1, 16],
           1: [0, 24, 20, 6],
           2: [0, 26]}
PPB = {0: 2, 1: 4, 2: 8}


def rgb(colour):                        # firmware colour 0-26: 9 * green + 3 * red + blue
    return (LEVEL[colour // 3 % 3], LEVEL[colour // 9], LEVEL[colour % 3])


def bits(mode, n, pen):                 # the bits of pixel n of a byte in that pen (gfx_bit)
    b = 0
    if mode == 1:
        b |= (128 >> n) if pen & 1 else 0
        b |= (8 >> n) if pen & 2 else 0
    elif mode == 0:
        b |= (128 >> n) if pen & 1 else 0
        b |= (8 >> n) if pen & 2 else 0
        b |= (32 >> n) if pen & 4 else 0
        b |= (2 >> n) if pen & 8 else 0
    elif pen & 1:
        b = 128 >> n
    return b


def nearest(pal, c):
    best, bd = 0, None
    for i, p in enumerate(pal):
        d = (p[0] - c[0]) ** 2 * 3 + (p[1] - c[1]) ** 2 * 4 + (p[2] - c[2]) ** 2 * 2
        if bd is None or d < bd:
            best, bd = i, d
    return best


def encode(pix, w, h, mode, mask, shift=0):
    """pix[y][x] = pen or None (transparent): the sprite's bytes, a line after another"""
    n = PPB[mode]
    wb = (w + shift + n - 1) // n
    out = []
    for y in range(h):
        for xb in range(wb):
            m = p = 0
            for k in range(n):
                x = xb * n + k - shift
                pen = pix[y][x] if 0 <= x < w else None
                if pen is None:
                    m |= bits(mode, k, 15 if mode == 0 else 3 if mode == 1 else 1)
                else:
                    p |= bits(mode, k, pen)
            if mask:
                out += [m, p]
            else:
                out.append(p)
    return out, wb


def screen_order(data, wb, h):          # lines in the screen's order: gfx_at(x, y) = byte
    scr = bytearray(16384)
    for y in range(h):
        at = ((y & 7) << 11) + (y >> 3) * 80
        scr[at:at + wb] = bytes(data[y * wb:(y + 1) * wb])
    return bytes(scr)


def main():
    ap = argparse.ArgumentParser(description="a PNG to sprites for LinCPC's game modes")
    ap.add_argument("png")
    ap.add_argument("--mode", type=int, choices=(0, 1, 2), default=0)
    ap.add_argument("--pens", help="the colours of pens 0, 1, ...: firmware numbers 0-26, by commas")
    ap.add_argument("--key", help="this colour is transparent too: RRGGBB")
    ap.add_argument("--no-mask", action="store_true", help="the picture alone (gfx_blit)")
    ap.add_argument("--frame", help="WxH: a sheet of frames of that size, in pixels")
    ap.add_argument("--shifts", action="store_true", help="each frame once for each pixel of a byte")
    ap.add_argument("--name", help="the array's name (the file's name)")
    ap.add_argument("--cs", action="store_true", help="a C# class instead of a C++ header")
    ap.add_argument("--raw", action="store_true", help="the bytes alone")
    ap.add_argument("--screen", action="store_true", help="with --raw: a whole screen (16K) in its order")
    ap.add_argument("-o", "--output", help="the file (standard output)")
    a = ap.parse_args()

    try:
        from PIL import Image
    except ImportError:
        sys.exit("mksprite: Pillow is needed (pip install pillow)")
    im = Image.open(a.png).convert("RGBA")
    pens = [int(v) for v in a.pens.split(",")] if a.pens else DEFAULT[a.mode]
    most = {0: 16, 1: 4, 2: 2}[a.mode]
    if not 0 < len(pens) <= most or any(not 0 <= v <= 26 for v in pens):
        sys.exit("mksprite: Mode %d has %d pens, colours are 0-26" % (a.mode, most))
    pal = [rgb(v) for v in pens]
    key = tuple(int(a.key[i:i + 2], 16) for i in (0, 2, 4)) if a.key else None
    W, H = im.size
    px = im.load()
    full = [[None if px[x, y][3] < 128 or px[x, y][:3] == key else nearest(pal, px[x, y][:3])
             for x in range(W)] for y in range(H)]
    if a.no_mask:
        full = [[0 if p is None else p for p in row] for row in full]

    fw, fh = (int(v) for v in a.frame.lower().split("x")) if a.frame else (W, H)
    if fw <= 0 or fh <= 0 or fw > W or fh > H:
        sys.exit("mksprite: --frame %s does not fit a %dx%d picture" % (a.frame, W, H))
    shifts = range(PPB[a.mode]) if a.shifts else (0,)
    data, wb = [], 0
    frames = 0
    for fy in range(0, H - fh + 1, fh):
        for fx in range(0, W - fw + 1, fw):
            pix = [row[fx:fx + fw] for row in full[fy:fy + fh]]
            wide = max((fw + s + PPB[a.mode] - 1) // PPB[a.mode] for s in shifts)
            for s in shifts:
                b, w1 = encode(pix, fw, fh, a.mode, not a.no_mask, s)
                if w1 < wide:           # every shift as wide as the widest: one SIZE
                    b2 = []
                    step = w1 * (1 if a.no_mask else 2)
                    pad = ([0xFF, 0] if not a.no_mask else [0]) * (wide - w1)
                    for y in range(fh):
                        b2 += b[y * step:(y + 1) * step] + pad
                    b = b2
                data += b
                frames += 1
            wb = wide
    if wb > 80:
        sys.exit("mksprite: %d bytes wide: a line of the screen is 80" % wb)
    size = len(data) // frames

    name = a.name or re.sub(r"\W", "_", os.path.splitext(os.path.basename(a.png))[0])
    what = "%s, Mode %d: %d bytes x %d lines%s, %d frame%s" % (
        os.path.basename(a.png), a.mode, wb, fh, "" if a.no_mask else ", the mask and the picture in pairs",
        frames, "" if frames == 1 else "s")
    if a.raw:
        if a.screen and (frames != 1 or not a.no_mask or fh > 200):
            sys.exit("mksprite: --screen is for one picture, at most 200 lines, with --no-mask")
        out = screen_order(data, wb, fh) if a.screen else bytes(data)
        if not a.output:
            sys.exit("mksprite: --raw wants -o")
        open(a.output, "wb").write(out)
        print("%s: %s, %d bytes" % (a.output, what, len(out)))
        return
    rows = [", ".join("0x%02X" % v for v in data[i:i + 16]) for i in range(0, len(data), 16)]
    if a.cs:
        cls = name[:1].upper() + name[1:]
        text = ("// %s (tools/mksprite.py)\n"
                "public static class %s\n{\n"
                "    public const int W = %d, H = %d, Frames = %d, Size = %d;\n"
                "    public static readonly byte[] Data = new byte[] {\n        %s\n    };\n}\n"
                % (what, cls, wb, fh, frames, size, ",\n        ".join(rows)))
    else:
        up = name.upper()
        text = ("/* %s (tools/mksprite.py) */\n"
                "#define %s_W %d\n#define %s_H %d\n#define %s_FRAMES %d\n#define %s_SIZE %d\n"
                "char %s[%d] = {\n    %s\n};\n"
                % (what, up, wb, up, fh, up, frames, up, size, name, len(data), ",\n    ".join(rows)))
    if a.output:
        open(a.output, "w").write(text)
    else:
        sys.stdout.write(text)


if __name__ == "__main__":
    main()
