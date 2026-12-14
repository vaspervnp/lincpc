#!/usr/bin/env python3
"""mkfont - a language pack for LinCPC's console, from WOFF2 (or TTF/OTF) fonts.

    python3 tools/mkfont.py PACK -o OUT.lp [--font FILE ...] [--dump]
    python3 tools/mkfont.py ascii -o Font8.cs        the console's ASCII for LinCPC's C# on the PC

PACK is one of the packs below (greek, latin1, latin2). The console draws a character in a cell
of 8x8 pixels, so each glyph is rasterised to 8x8: the font's em square is cut into 8x8 squares
and a pixel is set where the outline covers the middle of its square. That is exact for a font
drawn on such a grid (Press Start 2P, the default: fonts/press-start-2p, SIL Open Font License);
another font gives what its outlines give at 8 pixels. --font may come several times (a font
split in subsets, as WOFF2 files for the web are): a character is taken from the first that has it.

The pack holds the glyphs of the language's characters and its keyboard layout:

    "LP" 1                      magic, version
    2 bytes                     the layout's tag for the status bar ("EL")
    u16 n, n x (u16 cp, 8 bytes)  the glyphs, by code point
    u8 n, n x (u8 key, u16 cp)    keys that type a character
    u8 n, n x dead key:           u8 key, u16 cp (typed alone), u8 m, m x (u8 key, u16 cp)

(little endian; a key is the ASCII character the CPC's key gives). `lang` on the CPC joins the
packs chosen into the kernel's language module. WOFF2 is Brotli inside: fontTools unpacks it,
with the system's libbrotlidec when the Python module brotli is not there.
"""
import argparse, ctypes, os, struct, sys, types

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PS2P = os.path.join(ROOT, "fonts", "press-start-2p")
DEFAULT_FONTS = [os.path.join(PS2P, "press-start-2p-%s-400-normal.woff2" % s) for s in ("latin", "latin-ext", "greek")]

# punctuation every pack has: dashes, quotes, ellipsis, bullet, euro, guillemets, degree, middle dot
COMMON = [0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026, 0x2022, 0x20AC, 0xAB, 0xBB, 0xB0, 0xB7]


def pairs(s):
    """'aá eé' -> [('a', 'á'), ('e', 'é')]"""
    return [(w[0], w[1]) for w in s.split()]


PACKS = {
    "greek": {
        "tag": "EL",
        "chars": list(range(0x0384, 0x038B)) + [0x038C] + list(range(0x038E, 0x03A2)) + list(range(0x03A3, 0x03CF)),
        # the Greek keyboard: the letters where the Latin ones are, ; the tonos, : the dialytika,
        # W both, q and Q the ; and : themselves
        "keys": pairs("aα bβ cψ dδ eε fφ gγ hη iι jξ kκ lλ mμ nν oο pπ q; rρ sσ tτ uθ vω wς xχ yυ zζ "
                      "AΑ BΒ CΨ DΔ EΕ FΦ GΓ HΗ IΙ JΞ KΚ LΛ MΜ NΝ OΟ PΠ Q: RΡ SΣ TΤ UΘ VΩ XΧ YΥ ZΖ"),
        "dead": [(";", "΄", pairs("aά eέ hή iί oό yύ vώ AΆ EΈ HΉ IΊ OΌ YΎ VΏ")),
                 (":", "¨", pairs("iϊ yϋ IΪ YΫ")),
                 ("W", "΅", pairs("iΐ yΰ"))],
    },
    "latin1": {
        "tag": "WE",
        "chars": list(range(0xA1, 0x100)),
        # dead keys as on the US International layout: ' ` ^ " ~, and @ for the rest
        "keys": [],
        "dead": [("'", "'", pairs("aá eé ií oó uú yý AÁ EÉ IÍ OÓ UÚ YÝ")),
                 ("`", "`", pairs("aà eè iì oò uù AÀ EÈ IÌ OÒ UÙ")),
                 ("^", "^", pairs("aâ eê iî oô uû AÂ EÊ IÎ OÔ UÛ")),
                 ('"', '"', pairs("aä eë iï oö uü yÿ AÄ EË IÏ OÖ UÜ")),
                 ("~", "~", pairs("aã oõ nñ AÃ OÕ NÑ")),
                 ("@", "@", pairs("cç CÇ sß aå AÅ eæ EÆ oø OØ dð DÐ tþ TÞ !¡ ?¿ <« >» $€ 0° .· -– =— 1¹ 2² 3³ y¥ l£"))],
    },
    "latin2": {
        "tag": "CE",
        "chars": [c for c in range(0x100, 0x180) if c not in (0x149, 0x162, 0x163)]
                 + [0x21A, 0x21B]
                 + [ord(c) for c in "ÁáÂâÄäÇçÉéËëÍíÎîÓóÔôÖöÚúÜüÝýß"],
        # ' acute, " umlaut, ^ circumflex, ~ caron, ` breve and ring, @ the rest
        "keys": [],
        "dead": [("'", "'", pairs("aá cć eé ií lĺ nń oó rŕ sś uú yý zź AÁ CĆ EÉ IÍ LĹ NŃ OÓ RŔ SŚ UÚ YÝ ZŹ")),
                 ('"', '"', pairs("aä eë oö uü AÄ EË OÖ UÜ")),
                 ("^", "^", pairs("aâ iî oô AÂ IÎ OÔ")),
                 ("~", "~", pairs("cč dď eě lľ nň rř sš tť zž CČ DĎ EĚ LĽ NŇ RŘ SŠ TŤ ZŽ")),
                 ("`", "`", pairs("aă gğ uů AĂ GĞ UŮ")),
                 ("@", "@", pairs("aą eę AĄ EĘ lł LŁ zż ZŻ oő uű OŐ UŰ sş SŞ tț TȚ dđ DĐ iı Iİ cç CÇ"))],
    },
}


def brotli_shim():
    try:
        import brotli  # noqa: F401
        return
    except ImportError:
        pass
    for name in ("libbrotlidec.so.1", "libbrotlidec.so", "libbrotlidec.dylib", "brotlidec.dll"):
        try:
            lib = ctypes.CDLL(name)
            break
        except OSError:
            lib = None
    if lib is None:
        return                                  # fontTools says what is missing, if a WOFF2 comes

    def decompress(data):
        n = len(data) * 16 + 65536
        while True:
            out = ctypes.create_string_buffer(n)
            size = ctypes.c_size_t(n)
            if lib.BrotliDecoderDecompress(ctypes.c_size_t(len(data)), data, ctypes.byref(size), out) == 1:
                return out.raw[:size.value]
            n *= 4
            if n > 1 << 28:
                raise ValueError("brotli: cannot unpack")
    sys.modules["brotli"] = types.SimpleNamespace(decompress=decompress)


class Font:
    def __init__(self, path):
        brotli_shim()
        from fontTools.ttLib import TTFont
        self.path = path
        self.f = TTFont(path)
        self.cmap = self.f.getBestCmap()
        self.gs = self.f.getGlyphSet()
        self.upm = self.f["head"].unitsPerEm
        self.asc = self.f["hhea"].ascent

    def glyph(self, cp):
        """8 bytes, the top row first, bit 7 the left pixel; None if the font lacks cp."""
        from fontTools.pens.pointInsidePen import PointInsidePen
        name = self.cmap.get(cp)
        if name is None:
            return None
        g = self.gs[name]
        px = self.upm / 8.0
        x0 = (g.width - self.upm) / 2.0         # a wider or narrower glyph: centred on the cell
        rows = []
        for r in range(8):
            y = self.asc - (r + 0.5) * px
            b = 0
            for c in range(8):
                pen = PointInsidePen(self.gs, (x0 + (c + 0.5) * px, y))
                g.draw(pen)
                if pen.getResult():
                    b |= 0x80 >> c
            rows.append(b)
        return bytes(rows)


def build(pack, fonts):
    p = PACKS[pack]
    cps = sorted(set(p["chars"]) | set(COMMON)
                 | {ord(c) for k, c in p["keys"]}
                 | {ord(d[1]) for d in p["dead"]}
                 | {ord(c) for d in p["dead"] for k, c in d[2]})
    cps = [c for c in cps if c >= 0x80]         # (ASCII is the console's own font)
    glyphs, missing = [], []
    for cp in cps:
        for f in fonts:
            g = f.glyph(cp)
            if g is not None:
                glyphs.append((cp, g))
                break
        else:
            missing.append(cp)
    for k, c in p["keys"] + [(d[0], d[1]) for d in p["dead"]] + [x for d in p["dead"] for x in d[2]]:
        if not 32 < ord(k) < 127:
            sys.exit("mkfont: %s: the key %r is not one the CPC types" % (pack, k))
    have = {cp for cp, g in glyphs} | set(range(0x20, 0x7F))
    for k, c in p["keys"] + [(d[0], d[1]) for d in p["dead"]] + [x for d in p["dead"] for x in d[2]]:
        if ord(c) not in have:
            sys.exit("mkfont: %s: %s (U+%04X) is on the keyboard but no font has it" % (pack, c, ord(c)))
    out = bytearray(b"LP\x01") + p["tag"].encode()
    out += struct.pack("<H", len(glyphs))
    for cp, g in glyphs:
        out += struct.pack("<H", cp) + g
    out += bytes([len(p["keys"])])
    for k, c in p["keys"]:
        out += struct.pack("<BH", ord(k), ord(c))
    out += bytes([len(p["dead"])])
    for k, own, combos in p["dead"]:
        out += struct.pack("<BHB", ord(k), ord(own), len(combos))
        for a, c in combos:
            out += struct.pack("<BH", ord(a), ord(c))
    return bytes(out), glyphs, missing


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("pack", choices=sorted(PACKS) + ["ascii"])
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--font", action="append", help="a .woff2, .ttf or .otf (default: Press Start 2P)")
    ap.add_argument("--dump", action="store_true", help="print the glyphs as text")
    a = ap.parse_args()
    fonts = [Font(f) for f in (a.font or DEFAULT_FONTS)]
    if a.pack == "ascii":
        rows = []
        for c in range(128):
            g = fonts[0].glyph(c) if 32 <= c < 127 else None
            rows.append(", ".join("0x%02X" % b for b in (g or bytes(8))))
        with open(a.output, "w") as f:
            f.write("// Font8.cs - made by tools/mkfont.py ascii: ASCII in 8x8, cut from Press Start 2P (SIL Open Font\n"
                    "// License, fonts/press-start-2p): Screen.Text's font on the PC, where the CPC's ROM is not.\n"
                    "namespace LinCPC.Pc\n{\n    static class Font8\n    {\n"
                    "        public static int Glyph(int c, int row) => Bits[(c & 127) * 8 + row];\n\n"
                    "        static readonly byte[] Bits =\n        {\n")
            for c, r in enumerate(rows):
                f.write("            %s,%s\n" % (r, "   // %r" % chr(c) if 32 <= c < 127 else ""))
            f.write("        };\n    }\n}\n")
        print("mkfont: ASCII for the PC in %s" % a.output)
        return
    data, glyphs, missing = build(a.pack, fonts)
    if missing:
        print("mkfont: %s: no glyph for %s (left out)" % (a.pack, " ".join("U+%04X" % c for c in missing)))
    with open(a.output, "wb") as f:
        f.write(data)
    if a.dump:
        for cp, g in glyphs:
            print("U+%04X %s" % (cp, chr(cp)))
            for b in g:
                print("  " + "".join("#" if b & (0x80 >> i) else "." for i in range(8)))
    print("mkfont: %s: %d glyphs, %d bytes" % (a.pack, len(glyphs), len(data)))


if __name__ == "__main__":
    main()
