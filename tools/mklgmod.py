#!/usr/bin/env python3
"""mklgmod - build the kernel's language module (src/lang/kmod.asm) as build/lang/kmod.bin.

    python3 tools/mklgmod.py [build/lincpc.sym]
    python3 tools/mklgmod.py [build/lincpc.sym] desk     the desktop's module: src/desk/kmod.asm,
                                                         build/desk/kmod.bin (desktop.md section 4)

The module runs from whatever run of pool pages `lang` gets for it, so it is assembled twice,
at #4000 and at #4100: the bytes that differ by one are the high bytes of its own addresses,
which `lang` adds the page to. LOW's labels (the routines and variables it uses) come from the
system's symbol file, as equates in build/lang/lowsyms.asm.

Each carries LOW's stamp (tools/kstamp.py) at a fixed place after its entries (the desktop's at
+9, the language module's at +15): "KS" and the stamp, which the kernel checks before it turns
the module on (km_check, src/low/lang.asm).

kmod.bin:   "LM" 1, u16 size of the code, u16 n, n x u16 offset of a high byte to relocate, the code
"""
import os, struct, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    args = sys.argv[1:]
    name = "lang"
    if args and args[-1] in ("lang", "desk"):
        name = args.pop()
    OUT = os.path.join(ROOT, "build", name)
    sym = args[0] if args else os.path.join(ROOT, "build", "lincpc.sym")
    os.makedirs(OUT, exist_ok=True)
    eq = []
    for line in open(sym):
        f = line.split()
        if len(f) >= 3 and f[2] == "B0" and "." not in f[0] and f[1].startswith("#"):
            eq.append("%s equ %s" % (f[0], f[1]))
    img = open(os.path.join(os.path.dirname(sym), "LCLOW.BIN"), "rb").read()
    stamp = img[0x40] | img[0x41] << 8          # (tools/kstamp.py): checked when the module goes on
    if not stamp:
        sys.exit("mklgmod: LCLOW.BIN has no stamp (tools/kstamp.py)")
    eq.append("KSTAMP_LOW equ #%04X" % stamp)
    with open(os.path.join(OUT, "lowsyms.asm"), "w") as fo:
        fo.write("; LOW's labels, from %s (tools/mklgmod.py)\n" % os.path.basename(sym) + "\n".join(eq) + "\n")
    bins = []
    for org in (0x4000, 0x4100):
        out = os.path.join(OUT, "kmod%04X.bin" % org)
        r = subprocess.run(["rasm", "src/%s/kmod.asm" % name, "-DLGORG=%d" % org, "-ob", out, "-I", "src"],
                           cwd=ROOT, capture_output=True, text=True)
        if r.returncode or not os.path.exists(out):
            sys.exit("mklgmod: rasm failed:\n" + r.stdout + r.stderr)
        bins.append(open(out, "rb").read())
    a, b = bins
    if len(a) != len(b):
        sys.exit("mklgmod: the two builds differ in size")
    rel = []
    for i, (x, y) in enumerate(zip(a, b)):
        if x == y:
            continue
        if y != (x + 1) & 0xFF or i == 0:
            sys.exit("mklgmod: byte %d differs by more than a page" % i)
        rel.append(i)
    data = b"LM\x01" + struct.pack("<HH", len(a), len(rel)) + b"".join(struct.pack("<H", r) for r in rel) + a
    with open(os.path.join(OUT, "kmod.bin"), "wb") as fo:
        fo.write(data)
    print("mklgmod: the %s module, %d bytes of code, %d to relocate"
          % ("language" if name == "lang" else "desktop's", len(a), len(rel)))


if __name__ == "__main__":
    main()
