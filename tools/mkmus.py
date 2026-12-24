#!/usr/bin/env python3
"""mkmus - a song for the AY (.mus, sdk/include/music.h) from a text (plan item 201)

    python3 tools/mkmus.py SONG.txt SONG.mus [SONG.h]      (the .h: its bytes for a program)

The text, a line each (# begins a comment):

    title Syrtos
    tempo 6                     frames to a row
    loop 1                      the position it goes on from after the last one (none: it ends)
    ins 1 Lead vol=13 attack=1 fade=6 noise=0 hit=0 tone=1 slide=0 arp=0,0 speed=2 vib=2
    order 0 1 1 2               the patterns, one after another
    pattern 0                   32 rows of three voices; then each voice's notes:
    A i1 C4:4 D#4:2 .:2 -:4     a note for so many rows; . goes on with what sounds, - silence;
    B v9 i2 C2:8 v0 G2:8        i: the instrument from here on, v: the volume (v0: the instrument's own)
"""
import sys

NAMES = {"C": 0, "D": 2, "E": 4, "F": 5, "G": 7, "A": 9, "B": 11}
ROWS = 32


def note(t):                            # C4, D#5, Eb3 -> 1 to 96 (C1 is 1)
    n = NAMES[t[0]]
    t = t[1:]
    while t[0] in "#b":
        n += 1 if t[0] == "#" else -1
        t = t[1:]
    n += (int(t) - 1) * 12 + 1
    if not 1 <= n <= 96:
        raise ValueError("no such note")
    return n


def instrument(name, **k):
    g = lambda w, d=0: int(k.get(w, d))
    arp = [int(v) for v in str(k.get("arp", "0,0")).split(",")]
    return (name[:8].encode().ljust(8, b"\0")
            + bytes([g("vol", 15), g("attack"), g("fade"), g("noise") | (0 if g("tone", 1) else 128), g("hit"),
                     g("slide") & 255, arp[0] << 4 | arp[1], g("speed", 2) | g("vib") << 4]))


def parse(text):
    title, tempo, loop, ins, order, pats, cur = "", 6, 255, {}, [], {}, None
    for no, line in enumerate(text.split("\n"), 1):
        w = (" " + line).split(" #")[0].split()
        if not w:
            continue
        try:
            if w[0] == "title":
                title = " ".join(w[1:])
            elif w[0] == "tempo":
                tempo = int(w[1])
            elif w[0] == "loop":
                loop = int(w[1])
            elif w[0] == "ins":
                ins[int(w[1])] = instrument(w[2], **dict(v.split("=") for v in w[3:]))
            elif w[0] == "order":
                order += [int(v) for v in w[1:]]
            elif w[0] == "pattern":
                cur = pats[int(w[1])] = [[(0, 0)] * 3 for _ in range(ROWS)]
            elif w[0] in "ABC":
                row, i, v, ch = 0, 0, 0, "ABC".index(w[0])
                for t in w[1:]:
                    if t[0] == "i" and t[1:].isdigit():
                        i = int(t[1:])
                    elif t[0] == "v" and t[1:].isdigit():
                        v = int(t[1:])
                    else:
                        n, l = t.split(":") if ":" in t else (t, "1")
                        if n != ".":
                            cur[row][ch] = (255, 0) if n == "-" else (note(n), v << 4 | i)
                        row += int(l)
                if row != ROWS:
                    raise ValueError("%d rows, not %d" % (row, ROWS))
            else:
                raise ValueError("what is this?")
        except Exception as e:
            sys.exit("mkmus: line %d: %s: %s" % (no, line.strip(), e))
    blank = instrument("", vol=12)
    out = b"LMU1" + bytes([tempo, len(order), loop, max(pats) + 1]) + title[:24].encode().ljust(24, b"\0")
    out += b"".join(ins.get(k, blank) for k in range(1, 16)) + bytes(order)
    empty = [[(0, 0)] * 3 for _ in range(ROWS)]
    for k in range(max(pats) + 1):
        out += b"".join(bytes(c) for r in pats.get(k, empty) for c in r)
    return out


def header(b, name="tune"):
    out = ["/* %s: a song for <music.h> */" % name, "const char %s[%d] = {" % (name, len(b))]
    for k in range(0, len(b), 20):
        out.append("    " + ", ".join(str(v) for v in b[k:k + 20]) + ("," if k + 20 < len(b) else ""))
    return "\n".join(out + ["};", ""])


if __name__ == "__main__":
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    data = parse(open(sys.argv[1], encoding="utf-8").read())
    open(sys.argv[2], "wb").write(data)
    if len(sys.argv) > 3:
        open(sys.argv[3], "w").write(header(data))
    print("mkmus: %s, %d bytes" % (sys.argv[2], len(data)))
