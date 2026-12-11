#!/usr/bin/env python3
"""List or unpack a LinCPC saved root file system (LINCPC.SAV on the SD card).

    tools/lcsav.py LINCPC.SAV              list the records, check the checksum
    tools/lcsav.py LINCPC.SAV -x DIR       also write the files below DIR

File layout (src/k1/vfs.asm):  "LCSV", version 1, seed checksum (2), 0
    records: type 'D'/'F', mode, uid, gid, length (2 each), time, date (2 each,
             FAT style), path length, path with its NUL, data
    end record (type 0), Fletcher checksum of the records (2)
"""
import os
import struct
import sys


def fletcher(data):
    lo = hi = 0
    for b in data:
        lo = (lo + b) & 255
        hi = (hi + lo) & 255
    return hi << 8 | lo


def records(img):
    if img[:5] != b"LCSV\x01":
        raise ValueError("not a LinCPC save file (bad magic or version)")
    pos = 8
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
        yield kind.decode(), mode, uid, gid, tm, dt, path, data
    end = pos + 1
    if len(img) < end + 2:
        raise ValueError("no checksum")
    want, = struct.unpack_from("<H", img, end)
    have = fletcher(img[8:end])
    if want != have:
        raise ValueError("checksum is %04X, the records give %04X" % (want, have))


def when(tm, dt):
    if not (tm or dt):
        return "-"
    return "%02d/%02d/%04d %02d:%02d:%02d" % (
        dt & 31, dt >> 5 & 15, (dt >> 9) + 1980, tm >> 11, tm >> 5 & 63, (tm & 31) * 2)


def main(argv):
    if len(argv) not in (2, 4) or (len(argv) == 4 and argv[2] != "-x"):
        sys.exit(__doc__)
    img = open(argv[1], "rb").read()
    out = argv[3] if len(argv) == 4 else None
    try:
        print("seed checksum %04X" % struct.unpack_from("<H", img, 5)[0])
        n = 0
        for kind, mode, uid, gid, tm, dt, path, data in records(img):
            n += 1
            print("%s %04o %5d %5d %6d  %s  %s" % (kind, mode & 0o7777, uid, gid, len(data), when(tm, dt), path))
            if out:
                target = os.path.join(out, path.lstrip("/"))
                if kind == "D":
                    os.makedirs(target, exist_ok=True)
                else:
                    os.makedirs(os.path.dirname(target), exist_ok=True)
                    with open(target, "wb") as f:
                        f.write(data)
        print("%d records, %d bytes, checksum good" % (n, len(img)))
    except ValueError as e:
        sys.exit("%s: %s" % (argv[1], e))


if __name__ == "__main__":
    main(sys.argv)
