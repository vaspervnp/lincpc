#!/usr/bin/env python3
"""kstamp - LOW's stamp: a CRC-16 of the addresses of its labels, written into build/LCLOW.BIN at
kstamp (#0040, src/low/core.asm).

    python3 tools/kstamp.py [build/lincpc.sym build/LCLOW.BIN]     patch the image, print the stamp
    python3 tools/kstamp.py --get [build/LCLOW.BIN]                 print the stamp in the image
    python3 tools/kstamp.py --build [build/LCLOW.BIN]               print the system's build (kbuild, #0042)

The kernel modules (src/lang/kmod.asm, src/desk/kmod.asm) call LOW's routines and use its
variables at the addresses of one build. tools/mklgmod.py puts the stamp of the LOW they were
built against into them, and the kernel turns a module on only when the stamps agree, so a
module from an older package stops with an error instead of jumping into the wrong code.
"""
import os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
AT = 0x40
BUILD = 0x42
OTHERS = ("LCROOT.BIN", "LCK1.BIN", "LCK2.BIN", "LCU1.BIN", "LCU2.BIN")


def crc16(data):
    c = 0xFFFF
    for b in data:
        c ^= b << 8
        for _ in range(8):
            c = (c << 1) ^ 0x1021 if c & 0x8000 else c << 1
            c &= 0xFFFF
    return c


def stamp(sym):
    lines = []
    for line in open(sym):
        f = line.split()
        if len(f) >= 3 and f[2] == "B0" and "." not in f[0] and f[1].startswith("#"):
            lines.append("%s %s" % (f[0], f[1]))
    s = crc16("\n".join(sorted(lines)).encode())
    return s or 1


def main():
    a = sys.argv[1:]
    if a and a[0] == "--get":
        img = open(a[1] if len(a) > 1 else os.path.join(ROOT, "build", "LCLOW.BIN"), "rb").read()
        print(img[AT] | img[AT + 1] << 8)
        return
    if a and a[0] == "--build":
        img = open(a[1] if len(a) > 1 else os.path.join(ROOT, "build", "LCLOW.BIN"), "rb").read()
        print("%08X" % int.from_bytes(img[BUILD:BUILD + 4], "little"))
        return
    sym = a[0] if a else os.path.join(ROOT, "build", "lincpc.sym")
    path = a[1] if len(a) > 1 else os.path.join(ROOT, "build", "LCLOW.BIN")
    s = stamp(sym)
    img = bytearray(open(path, "rb").read())
    if img[AT:AT + 2] not in (b"\0\0", bytes([s & 255, s >> 8])):
        sys.exit("kstamp: #%04X of %s is not kstamp's place" % (AT, path))
    img[AT] = s & 255
    img[AT + 1] = s >> 8
    # which system this is (kbuild, #0042: kexec and package base): a CRC-32 of the six images,
    # LOW's with zeros in kbuild's place
    import zlib
    img[BUILD:BUILD + 4] = bytes(4)
    c = zlib.crc32(bytes(img))
    for name in OTHERS:
        c = zlib.crc32(open(os.path.join(os.path.dirname(path), name), "rb").read(), c)
    c = c or 1
    img[BUILD:BUILD + 4] = c.to_bytes(4, "little")
    open(path, "wb").write(img)
    print("kstamp: LOW's stamp is #%04X, the system's build %08X" % (s, c))


if __name__ == "__main__":
    main()
