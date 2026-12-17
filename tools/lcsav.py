#!/usr/bin/env python3
"""List or unpack a LinCPC saved root file system (LINCPC.SAV on the SD card, and the batches of
LINCPC.LOG that follow it).

    tools/lcsav.py LINCPC.SAV [LINCPC.LOG] [-x DIR]
        list the records, check the checksums; with -x also write the files below DIR (the
        batches of LINCPC.LOG after the image, as the CPC replays them at boot)

File layout (src/k1/vfs.asm): one image, or a batch after another (LINCPC.LOG), each
    "LCSV", version 1, seed checksum (2), 0
    records: type 'D'/'F'/'X' (a path gone: in a batch), mode, uid, gid, length (2 each),
             time, date (2 each, FAT style), path length, path with its NUL, data
    end record (type 0), Fletcher checksum of the records (2)
A batch cut short at the end of LINCPC.LOG (a save the power cut) is left out, as the CPC does.
"""
import os
import shutil
import struct
import sys


def fletcher(data):
    lo = hi = 0
    for b in data:
        lo = (lo + b) & 255
        hi = (hi + lo) & 255
    return hi << 8 | lo


def batch(img, start):
    """The records of the image or batch at start, and where the next one begins."""
    if img[start:start + 5] != b"LCSV\x01":
        raise ValueError("not a LinCPC save file (bad magic or version) at %d" % start)
    pos, out = start + 8, []
    while True:
        if pos >= len(img):
            raise ValueError("no end record")
        if img[pos] == 0:
            break
        kind, mode, uid, gid, length, tm, dt, plen = struct.unpack_from("<cHHHHHHB", img, pos)
        pos += 14
        path = img[pos:pos + plen - 1].decode("ascii", "replace")
        pos += plen
        data = img[pos:pos + length]
        if len(data) != length:
            raise ValueError("record of %s is cut short" % path)
        pos += length
        out.append((kind.decode(), mode, uid, gid, tm, dt, path, data))
    end = pos + 1
    if len(img) < end + 2:
        raise ValueError("no checksum")
    want, = struct.unpack_from("<H", img, end)
    have = fletcher(img[start + 8:end])
    if want != have:
        raise ValueError("checksum is %04X, the records give %04X" % (want, have))
    return out, end + 2


def when(tm, dt):
    if not (tm or dt):
        return "-"
    return "%02d/%02d/%04d %02d:%02d:%02d" % (
        dt & 31, dt >> 5 & 15, (dt >> 9) + 1980, tm >> 11, tm >> 5 & 63, (tm & 31) * 2)


def main(argv):
    out = None
    if "-x" in argv:
        i = argv.index("-x")
        if i + 1 >= len(argv):
            sys.exit(__doc__)
        out = argv[i + 1]
        argv = argv[:i] + argv[i + 2:]
    if len(argv) not in (2, 3):
        sys.exit(__doc__)
    for k, name in enumerate(argv[1:]):
        img = open(name, "rb").read()
        pos = n = nb = 0
        try:
            while pos < len(img):
                try:
                    recs, nxt = batch(img, pos)
                except ValueError as e:
                    if k == 0 or nb == 0 and pos == 0:
                        raise
                    print("%s: a batch cut short at %d (%s): left out" % (name, pos, e))
                    break
                if nb == 0:
                    print("%s: seed checksum %04X" % (name, struct.unpack_from("<H", img, pos + 5)[0]))
                nb += 1
                for kind, mode, uid, gid, tm, dt, path, data in recs:
                    n += 1
                    print("%s %04o %5d %5d %6d  %s  %s" % (kind, mode & 0o7777, uid, gid, len(data),
                                                          when(tm, dt), path))
                    if not out:
                        continue
                    target = os.path.join(out, path.lstrip("/"))
                    if kind == "X":
                        if os.path.isdir(target):
                            shutil.rmtree(target)
                        elif os.path.exists(target):
                            os.remove(target)
                    elif kind == "D":
                        os.makedirs(target, exist_ok=True)
                    else:
                        os.makedirs(os.path.dirname(target), exist_ok=True)
                        with open(target, "wb") as f:
                            f.write(data)
                pos = nxt
                if k == 0:              # (the image is one; batches follow in the second file)
                    break
            print("%s: %d record%s in %d %s, %d bytes, checksums good" % (
                name, n, "" if n == 1 else "s", nb, "image" if k == 0 else "batch" if nb == 1 else "batches",
                len(img)))
        except ValueError as e:
            sys.exit("%s: %s" % (name, e))


if __name__ == "__main__":
    main(sys.argv)
