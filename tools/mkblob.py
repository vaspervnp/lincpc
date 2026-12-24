#!/usr/bin/env python3
"""mkblob - assemble position-independent-by-relocation machine code for a C++ program.

    python3 tools/mkblob.py sdk/desk/pic.asm build/desk/pic.h pic [gaps]

The source is assembled twice by rasm, with BLORG = 0 and BLORG = #100; the bytes that differ
by one are the high bytes of its own addresses. The header has the code as `NAME_code[]`, its
size `NAME_size`, and the offsets of those bytes as `NAME_rel[]` (`NAME_nrel` of them): a program
copies the code to a page-aligned buffer and adds the buffer's page (address >> 8) to each.
With `gaps` the header has `NAME_gap[]` instead, a byte each: how far each of those bytes is from
the one before (the first: from the start), half the table (desk's file has little room, plan item 169).
With `align` as well the code is one that has to begin at a whole page: 255 zeroes follow it, and the
program moves it up inside `NAME_code[]` (chess.h). `-DNAME=1` is a definition for rasm. A gap of 0 there is 255 bytes on and nothing to add.
"""
import os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def build(src, org, out):
    more = [a for a in sys.argv[4:] if a.startswith("-D")]
    r = subprocess.run(["rasm", src, "-DBLORG=%d" % org] + more + ["-ob", out], cwd=ROOT, capture_output=True, text=True)
    if r.returncode or not os.path.exists(out):
        sys.exit("mkblob: rasm failed:\n" + r.stdout + r.stderr)
    return open(out, "rb").read()


def main():
    src, hdr, name = sys.argv[1:4]
    gaps = len(sys.argv) > 4 and sys.argv[4] == "gaps"
    tmp = tempfile.mkdtemp()
    a = build(src, 0, os.path.join(tmp, "a.bin"))
    b = build(src, 0x100, os.path.join(tmp, "b.bin"))
    if len(a) != len(b):
        sys.exit("mkblob: the two builds differ in size")
    rel = []
    for i, (x, y) in enumerate(zip(a, b)):
        if x != y:
            if y != (x + 1) & 0xFF:
                sys.exit("mkblob: byte %d differs by more than a page" % i)
            rel.append(i)
    os.makedirs(os.path.dirname(hdr) or ".", exist_ok=True)
    with open(hdr, "w") as f:
        f.write("/* %s, made by tools/mkblob.py from %s: do not edit */\n" % (os.path.basename(hdr), src))
        n = len(rel)
        if "align" in sys.argv[4:]:
            n += sum((b - a - 1) // 255 for a, b in zip([0] + rel, rel))
        f.write("const int %s_size = %d;\nconst int %s_nrel = %d;\n" % (name, len(a), name, n))
        if "align" in sys.argv[4:]:
            a += bytes(255)
        f.write("const unsigned char %s_code[%d] = {\n" % (name, len(a)))
        for i in range(0, len(a), 16):
            f.write("    " + ", ".join("%d" % v for v in a[i:i + 16]) + ",\n")
        if gaps:
            gap = [b - a for a, b in zip([0] + rel, rel)]
            if "align" in sys.argv[4:]:
                gap = [g for n in gap for g in [0] * ((n - 1) // 255) + [(n - 1) % 255 + 1]]
            if max(gap + [0]) > 255:
                sys.exit("mkblob: two of its addresses are more than 255 bytes apart: no table of gaps")
            f.write("};\nconst unsigned char %s_gap[%d] = {\n" % (name, max(1, len(gap))))
            f.write("    " + ", ".join("%d" % v for v in (gap or [0])) + "\n};\n")
        else:
            f.write("};\nconst int %s_rel[%d] = {\n" % (name, max(1, len(rel))))
            f.write("    " + ", ".join("%d" % v for v in (rel or [0])) + "\n};\n")
    print("mkblob: %s, %d bytes, %d to relocate" % (name, len(a), len(rel)))


if __name__ == "__main__":
    main()
