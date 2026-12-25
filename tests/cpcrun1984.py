#!/usr/bin/env python3
"""cpcrun with an M4 Board (plan item 224; sdk/cpcrun), in the 1984 emulator.

    python3 tests/cpcrun1984.py /path/to/1984          (or: make test-cpcrun1984 EMU1984=...)

The card has an /AUTOEXEC.BAS that starts LinCPC at power-on. LinCPC saves a file and leaves for a
BASIC program in a directory of the card. That must run (and not AUTOEXEC.BAS once more), with the
memory a CPC with an M4 has; it writes a file and resets the machine, which must then start LinCPC
again, with its files. (1984's board does not know disc images and snapshots: those are for Retro
Virtual Machine.)
"""
import os, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig1984 import Rig, bad, check, done, emulator, ROOT


def autoexec(*lines):
    """tokenised, with an AMSDOS header: what the board's ROM wants at power-on"""
    prog = b""
    for n, l in enumerate(lines):
        prog += (len(l) + 5).to_bytes(2, "little") + bytes([10 + 10 * n, 0]) + l + b"\0"
    prog += b"\0\0"
    h = bytearray(128)
    h[1:12] = b"AUTOEXECBAS"
    h[21:23] = (0x0170).to_bytes(2, "little")
    h[24:26] = len(prog).to_bytes(2, "little")
    h[64:67] = len(prog).to_bytes(3, "little")
    h[67:69] = (sum(h[:67]) & 0xFFFF).to_bytes(2, "little")
    return bytes(h) + prog


DISC = b"\x7c\0DIS\xc3"                    # |DISC
CD = b"\x7c\0C\xc4,"                        # |CD,
RUN = b"\x01\xca"                          # :RUN


def dsk(files, first=0xC1, track0=0):
    """a disc image (extended) whose directory has these names, the sectors in the order a CPC formats them"""
    names = b""
    for i, (n, e, ext) in enumerate(files):
        names += bytes([0]) + n.ljust(8).encode() + e.ljust(3).encode() + bytes([ext, 0, 0, 8]) + bytes([2 + i]) + bytes(15)
    names = names.ljust(2048, b"\xe5")
    order = [0, 5, 1, 6, 2, 7, 3, 8, 4]
    out = bytearray(256)
    out[0:34] = b"EXTENDED CPC DSK File\r\nDisk-Info\r\n"
    out[0x30], out[0x31] = 40, 1
    for t in range(40):
        out[0x34 + t] = 0x13
    for t in range(40):
        th = bytearray(256)
        th[0:12] = b"Track-Info\r\n"
        th[0x10], th[0x14], th[0x15], th[0x16], th[0x17] = t, 2, 9, 0x4E, 0xE5
        body = b""
        for i, s in enumerate(order):
            th[0x18 + i * 8:0x20 + i * 8] = bytes([t, 0, first + s, 2, 0, 0, 0, 2])
            body += names[s * 512:s * 512 + 512] if t == track0 and s < 4 else b"\xe5" * 512
        out += th + body
    return bytes(out)


def main():
    emu = emulator("cpcrun1984")
    with Rig(emu, "cpcrun", "mount /mnt\ncp /mnt/T.SH /tmp/t\nsh /tmp/t\n") as r:
        r.put("AUTOEXEC.BAS", autoexec(DISC + RUN + b'"LINCPC"'))
        r.put("A1.BAS", autoexec(b"\xbf", CD + b'"LINCPC.DSK"' + RUN + b'"LINCPC"'))    # (10 PRINT)
        r.put("A2.BAS", autoexec(b"\xbf", CD + b'"/LINCPC.DSK"' + RUN + b'"LINCPC"'))
        r.put("CPCRUN", open(os.path.join(ROOT, "build", "cpcrun", "CPCRUN"), "rb").read())
        r.put("GAMES/GAME.BAS", '10 OPENOUT "PLAYED.TXT":PRINT #9,"played";HIMEM:CLOSEOUT\r\n20 CALL 0\r\n')
        r.put("GAMES/ONE.DSK", dsk([("LOADER", "BIN", 0), ("ELITE", "BAS", 0), ("CODE", "BIN", 0), ("CODE", "BIN", 1)]))
        r.put("GAMES/TWO.DSK", dsk([("SCREEN", "BAS", 0), ("DISC", "BAS", 0)], 0x41, 2))
        r.put("GAMES/THREE.DSK", dsk([]))
        r.put("GAMES/FOUR.DSK", b"no disc at all" * 40)
        r.put("T.SH", """if [ -f /mnt/GAMES/PLAYED.TXT ]; then
cat /root/kept >/mnt/BACK.TXT
else
cp /mnt/cpcrun /tmp/cpcrun; chmod 755 /tmp/cpcrun
cd /mnt/GAMES
R=/tmp/cpcrun
$R -n ONE.DSK >/tmp/o
$R -n ../GAMES/ONE.DSK code >>/tmp/o
$R -n /mnt/GAMES/ONE.DSK code.bin >>/tmp/o
$R -n ONE.DSK nothing >>/tmp/o
$R -n TWO.DSK >>/tmp/o
$R -n THREE.DSK >>/tmp/o
$R -n FOUR.DSK >>/tmp/o
$R -l ONE.DSK >>/tmp/o
$R -n /mnt/GAMES/GAME.BAS >>/tmp/o
cd /mnt; $R -n AUTOEXEC.BAS >>/tmp/o
cp /tmp/o /mnt/O.TXT
cp /mnt/AUTOEXEC.BAS /tmp/x; $R -a >/tmp/a
cp /mnt/A1.BAS /mnt/AUTOEXEC.BAS; echo n >/tmp/n; $R </tmp/n >>/tmp/a
$R -a >>/tmp/a; $R -a >>/tmp/a
cp /mnt/AUTOEXEC.BAS /mnt/A3.BAS; cp /tmp/x /mnt/AUTOEXEC.BAS; cp /tmp/a /mnt/A.TXT
echo saved with LinCPC >/root/kept
$R -y /mnt/GAMES/GAME.BAS >/tmp/y; cp /tmp/y /mnt/Y.TXT
echo $? >/mnt/STAYED.TXT
fi
""")
        r.boot(start="")
        check("out to a program on the card, not to AUTOEXEC.BAS", r.wait("GAMES/PLAYED", 200), lambda: r.read("Y") + r.read("STAYED"))
        want = """|CD,"/GAMES/ONE.DSK":RUN"ELITE.BAS
|CD,"/GAMES/ONE.DSK":RUN"CODE.BIN
|CD,"/GAMES/ONE.DSK":RUN"CODE.BIN
cpcrun: nothing is not in it: cpcrun -l shows what is
|CD,"/GAMES/TWO.DSK":RUN"DISC.BAS
cpcrun: THREE.DSK has no files AMSDOS could read: only a drive can start it
cpcrun: FOUR.DSK is not a disc image
LOADER.BIN
ELITE.BAS
CODE.BIN
|CD,"/GAMES":RUN"GAME.BAS
|CD,"/":RUN"AUTOEXEC.BAS""".split("\n")
        got = r.read("O").split("\n")[:-1]
        check("the lines for BASIC", got == want, lambda: "\n".join("%s %s" % (" " if a == b else "*", a) for a, b in zip(got, want)))
        said = r.read("A").split("\n")
        check("an AUTOEXEC.BAS that would look for LinCPC in the game: said, and put right",
              said[0] == "AUTOEXEC.BAS: nothing to put right" and said[2].startswith("(But AUTOEXEC.BAS will")
              and said[3].endswith('AUTOEXEC.BAS: now |CD,"/...') and said[4] == said[0]
              and open(r.path("A3.BAS"), "rb").read() == open(r.path("A2.BAS"), "rb").read(), lambda: "\n".join(said))
        check("the program had the CPC's memory", r.read("GAMES/PLAYED").split()[:1] == ["played"], lambda: r.read("GAMES/PLAYED"))
        print("     HIMEM", r.read("GAMES/PLAYED").split()[1:])
        check("the reset it made: LinCPC again", r.wait("BACK", 240))
        check("with its files", r.read("BACK").strip() == "saved with LinCPC", lambda: r.read("BACK"))
    return done("cpcrun1984")


if __name__ == "__main__":
    sys.exit(main())
