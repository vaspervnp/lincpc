#!/usr/bin/env python3
"""Test other languages in the console (plan item 48) in the headless emulator.

    python3 tests/lang.py               (or: make test-lang)

The packages lang, lang-el, lang-we and lang-ce come from their disc (dist/lincpc-lang.dsk) with
linpk, as a user installs them; installing a pack runs lang, which loads the module. Then:

- UTF-8 from a file: Greek, Western and Central European letters and the euro sign, each cell
  checked against the glyph of its pack (build/lang/*.lp), byte for byte; again after the
  console was switched away and back (the repaint from the cells and their second bytes);
- the keyboard: CTRL+SPACE goes EL, WE, CE and back to English, the status bar says which; the
  Greek layout with its tonos, the dead keys of the other two; the shell's line editor takes a
  character of two bytes as one: DEL, the cursor keys and inserting in the middle;
- a line read in canonical mode (cat): DEL takes all the bytes of a character away;
- a window on a desktop (xterm): the characters there too; closed, it gives back all its pages
  (four with the second bytes: K2 frees what the module made it allocate);
- lang off: what comes then shows as ?.

It wants an emulator with a RAM expansion (CPCEMU_DIR=build/cpcemu576): the packages need one (Q ram;
on a plain 6128 a console's buffer with its second bytes is 16 pages in one piece, more than there is).
"""
import os, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

BUILD = os.path.join(ROOT, "build", "langtest")
DISC = os.path.join(ROOT, "dist", "lincpc-lang.dsk")
MOD_CTRL = cpctest.MOD_CTRL
K_LEFT = cpctest.K_LEFT
bad = 0


def check(what, ok, s=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if s is not None:
            s.show("the screen")
            s.screenshot(os.path.join(BUILD, "fail%d.png" % bad))
    return ok


def glyphs():
    """code point -> its 8 bytes, from the packs"""
    g = {}
    for name in ("greek", "latin1", "latin2"):
        d = open(os.path.join(ROOT, "build", "lang", name + ".lp"), "rb").read()
        n = struct.unpack_from("<H", d, 5)[0]
        for i in range(n):
            cp = struct.unpack_from("<H", d, 7 + 10 * i)[0]
            g[cp] = d[9 + 10 * i:17 + 10 * i]
    return g


def cell(s, row, col):
    ram = s.screen_ram()
    off = s.word(s.sym["SCR_OFF"])
    p = (off + row * 80 + col) & 0x7FF
    return bytes(ram[p + k * 0x800] for k in range(8))


def font(s, ch):
    f = s.cpc.read_ram(0x3C00, 1024)               # FONT_BASE
    return f[ch * 8:ch * 8 + 8]


def decode(s, row, col, n, g):
    """What the cells show, as text (a glyph of a pack, or of the console's font; ? else)"""
    rev = {v: chr(k) for k, v in g.items()}
    f = s.cpc.read_ram(0x3C00, 1024)
    for c in range(32, 127):
        rev.setdefault(f[c * 8:c * 8 + 8], chr(c))
    return "".join(rev.get(cell(s, row, col + i), "?") for i in range(n))


def shows(s, row, col, text, g):
    """The cells from (row, col) are the glyphs of text."""
    f = s.cpc.read_ram(0x3C00, 1024)
    same = all(cell(s, row, col + i) == (g[ord(ch)] if ord(ch) >= 128 else f[ord(ch) * 8:ord(ch) * 8 + 8])
               for i, ch in enumerate(text))
    if not same:
        print("      (the screen has %r there)" % decode(s, row, col, len(text) + 2, g))
    return same


def find_row(s, text, frm=1):
    for r in range(frm, 25):
        if text in s.screen()[r]:
            return r
    return -1


def until_text(s, cmd, mark):
    return cctest.until(s, cmd, mark)


def main():
    os.makedirs(BUILD, exist_ok=True)
    if not os.path.exists(DISC):
        sys.exit("FAIL: no %s: run make lang first" % DISC)
    g = glyphs()
    sample = "Καλημέρα éüñß őňłž €"
    # a disc with the sample, beside the packages
    tdisc = os.path.join(BUILD, "utf8.dsk")
    if os.path.exists(tdisc):
        os.remove(tdisc)
    subprocess.run(["iDSK", tdisc, "-n"], check=True, capture_output=True)
    txt = os.path.join(BUILD, "UTF8.TXT")
    data = (sample + "\n").encode()
    open(txt, "wb").write(data + b"\x1a" * (-len(data) % 128))
    subprocess.run(["iDSK", tdisc, "-i", txt, "-t", "2"], check=True, capture_output=True)

    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    free0 = s.word(s.sym["PAGES_FREE"])
    ok = cctest.linpk(s, "lang lang-el lang-we lang-ce", disc=DISC)
    check("linpk installs lang and the three packs from their disc", ok, s)
    ok = until_text(s, "lang -l", "ll")
    rows = s.screen()
    check("lang -l: greek latin1 latin2", ok and "greek" in rows and "latin1" in rows and "latin2" in rows, s)
    ok = until_text(s, "lang", "lg")
    row = [r for r in s.screen() if r.startswith("lang: greek latin1 latin2")]
    check("lang loads them: %s" % (row[0] if row else "?"), ok and row, s)
    check("the module is on, the terminals have second bytes", s.byte(s.sym["LG_BANK"]) != 0
          and s.byte(s.sym["LG_EXT"]) == 1, s)
    print("      (%d pages in use for the module and the bigger console)" % (free0 - s.word(s.sym["PAGES_FREE"])))

    # ---- output ----
    cctest.swap(s, tdisc)
    ok = until_text(s, "cat /media/fd0/utf8.txt", "ct")
    check("cat of UTF-8: every character its glyph", ok and shows(s, 1, 0, sample, g), s)
    s.fkey(2)
    s.frames(100)
    s.fkey(1)
    s.frames(150)
    check("tty2 and back: the repaint draws them again", shows(s, 1, 0, sample, g), s)

    # ---- the keyboard ----
    s.line("clear")
    s.frames(50)
    status = lambda: s.screen()[0][58:60]
    s.type("echo ")
    s.press(ord(" "), MOD_CTRL)
    s.frames(60)
    check("CTRL+SPACE: EL on the status bar", status() == "EL", s)
    s.type("kalhm;era")                        # the Greek keyboard, ; the tonos
    s.frames(30)
    check("the Greek layout types καλημέρα",
          shows(s, 1, len(s.screen()[1]) - 8, "καλημέρα", g), s)
    s.press(127)                                # DEL: one character, both its bytes
    s.press(127)
    s.type("a")
    s.press(K_LEFT)
    s.press(K_LEFT)
    s.type("p")                                 # in the middle: before the last two
    s.frames(30)
    for _ in range(3):
        s.press(ord(" "), MOD_CTRL)             # WE, CE, English
    s.frames(60)
    check("three times more: English again", status() == "  ", s)
    s.type("\n")
    s.frames(60)
    r = find_row(s, "# echo ")
    want = "\u03ba\u03b1\u03bb\u03b7\u03bc\u03c0\u03ad\u03b1"
    check("the shell's line editor: DEL, the cursor and an insert by characters (%s)" % want,
          r > 0 and shows(s, r + 1, 0, want, g), s)

    s.line("clear")
    s.frames(50)
    s.type("echo ")
    s.press(ord(" "), MOD_CTRL)
    s.press(ord(" "), MOD_CTRL)
    s.frames(40)
    check("WE on the status bar", status() == "WE", s)
    s.type("'e\"u~n@s ^^")                     # the dead keys; twice: the key itself
    s.press(ord(" "), MOD_CTRL)
    s.frames(40)
    check("CE on the status bar", status() == "CE", s)
    s.type("~c@l@o\"a")
    s.press(ord(" "), MOD_CTRL)
    s.frames(40)
    s.type("\n")
    s.frames(60)
    r = find_row(s, "# echo ")
    want = "\u00e9\u00fc\u00f1\u00df ^\u010d\u0142\u0151\u00e4"
    check("dead keys: %s" % want, r > 0 and shows(s, r + 1, 0, want, g), s)

    # ---- a line in canonical mode ----
    s.line("clear; cat > /tmp/l.txt", settle=40)
    s.press(ord(" "), MOD_CTRL)
    s.frames(30)
    s.type("vy")                                # ωυ
    s.press(127)
    s.type("c")                                 # ψ
    for _ in range(3):
        s.press(ord(" "), MOD_CTRL)
    s.type("\n")
    s.ctrl("d")
    s.frames(60)
    ok = until_text(s, "wc -c /tmp/l.txt", "wc")
    check("cat in canonical mode: DEL took both bytes (5 bytes: ωψ and the newline)",
          ok and any(r.strip().startswith("5 ") or r.strip() == "5" for r in s.screen()), s)

    # ---- a window ----
    s.line("clear")
    s.frames(30)
    free1 = s.word(s.sym["PAGES_FREE"])
    s.line("xterm")
    s.frames(100)
    s.fkey(7)                                   # desktop 1, where the window is (a shell as root)
    s.frames(150)
    s.line("cd /media/fd0; cat utf8.txt")
    s.frames(150)
    r = find_row(s, "# cd /media/fd0; cat")
    x = s.screen()[r].find("root@lincpc") if r > 0 else -1
    out = [k for k in range(r + 1, 25) if s.screen()[k][x:x + 4] == "????"] if r > 0 and x >= 0 else []
    check("in a window: the characters too", out and shows(s, out[0], x, sample[:20], g), s)
    s.line("exit")
    s.frames(200)
    s.fkey(1)
    s.frames(150)
    free2 = s.word(s.sym["PAGES_FREE"])
    check("the window closed: its pages back (%d free before, %d after)" % (free1, free2), free2 >= free1, s)

    # ---- off ----
    ok = until_text(s, "lang off", "lo")
    ok = until_text(s, "cat /media/fd0/utf8.txt", "co") and ok
    check("lang off: the characters show as ?", ok and s.screen()[1].startswith("????????"), s)

    print("%d failed" % bad if bad else "lang: all ok")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
