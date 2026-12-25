#!/usr/bin/env python3
"""cpcrun: out of LinCPC and into a CPC program (plan item 224; sdk/cpcrun).

    python3 tests/cpcrun.py             (or: make test-cpcrun)

In the headless emulator, which has the CPC's own firmware, BASIC and AMSDOS in its ROMs: a BASIC
program is on the boot disc; `cpcrun -d` leaves LinCPC and starts it, a reset and RUN"LINCPC" bring
LinCPC back, with what was saved. The screen of the firmware is read by its font. The SD card's side
(.dsk, .sna) needs an M4 Board: tests/cpcrun1984.py and Retro Virtual Machine.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "cpcrun")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)


def rom_font():
    """The 256 characters of the firmware's ROM, 8 bytes each."""
    import cpc
    for f in sorted(os.listdir(cpc._ROMS)):
        data = open(os.path.join(cpc._ROMS, f), "rb").read()
        i = data.find(bytes.fromhex("ffc3c3c3c3c3c3ff"))        # character 0
        if i >= 0 and (i & 0x7FF) == 0:
            return data[i:i + 2048]
    sys.exit("no firmware ROM found")


def basic_screen(cpc, font):
    """The firmware's screen in mode 1, 25 lines of 40."""
    ram = cpc.read_ram(0xC000, 0x4000)
    chars = {font[i * 8:i * 8 + 8]: chr(i) for i in range(126, 31, -1)}
    rows = []
    for y in range(25):
        row = ""
        for x in range(40):
            cell = bytearray()
            for l in range(8):
                a, b = ram[l * 0x800 + y * 80 + x * 2], ram[l * 0x800 + y * 80 + x * 2 + 1]
                a, b = (a | a << 4) & 0xF0, (b | b << 4) & 0xF0       # pen 1, 2 or 3: a pixel
                cell.append(a | b >> 4)
            row += chars.get(bytes(cell), "?")
        rows.append(row.rstrip())
    return rows


def wait(cpc, font, text, frames=3000):
    for _ in range(0, frames, 25):
        cpc.run_frames(25)
        s = basic_screen(cpc, font)
        if any(text in r for r in s):
            return s
    return basic_screen(cpc, font)


def main():
    if not os.environ.get("CPCEMU_DIR"):
        sys.exit("a plain 6128 has no room for the program and its file: CPCEMU_DIR=build/cpcemu576")
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    dsk = os.path.join(BUILD, "cpcrun.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "CPK", "SERVICE", "NEOFETCH")
    font = rom_font()
    with tempfile.TemporaryDirectory() as work:
        with open(os.path.join(work, "GAME.BAS"), "w", newline="") as f:
            f.write('10 MODE 1:PRINT "the game":PRINT HIMEM;PEEK(&BB5A);PEEK(&BC6E)\r\n'
                    '20 INPUT "name";a$:PRINT "hello ";a$\r\n30 SOUND 1,100,5:PRINT "end"\r\n')
        shutil.copy(os.path.join(BUILD, "CPCRUN"), work)
        subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "GAME.BAS"), "-t", "0"], check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
        subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "CPCRUN"), "-t", "2"], check=True, stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    s = cctest.login(dsk)
    P = "root@lincpc:/root#"
    cctest.until(s, "cp /media/fd0/cpcrun /usr/bin/cpcrun; chmod 755 /usr/bin/cpcrun", "cp")

    def said(cmd):
        s.line("clear", settle=60)
        s.line(cmd, settle=0)
        s.frames(200)
        return [r.rstrip() for r in s.screen()[1:] if r.strip()][1:]
    r = said("cpcrun -nd game; cpcrun -nd; cpcrun -nt 'PRINT 1+1'; cpcrun")
    check("-n shows the line and stays", r[:3] == ['|DISC:RUN"game', '|DISC:RUN"DISC', "PRINT 1+1"] and r[3].startswith("The files are"), r)
    s.line("n")
    r = said("cpcrun -x")
    check("how it is used", r[0].startswith("usage: cpcrun"), r)
    r = said("cpcrun /etc/passwd; cpcrun /nofile.dsk; cpcrun -l /etc/passwd")
    check("files it cannot start", r[:3] == ["cpcrun: /etc/passwd is not on the SD card (/mnt): BASIC does not see it",
                                             "cpcrun: /nofile.dsk: No such file or directory", "cpcrun: /etc/passwd is not a disc image"], r)
    s.line("echo kept > /root/kept", settle=100)
    s.line("clear; cpcrun -d game", settle=0)
    s.wait_for("[y/N]")
    s.line("n")
    check("anything but y: LinCPC goes on", s.wait_for(P), s.text)
    s.line("clear; cpcrun -d game", settle=0)
    s.wait_for("[y/N]")
    s.line("y", settle=0)
    check("it saves, then asks for the disc", s.wait_for("press RETURN", frames=6000), s.text)
    s.line("", settle=0)
    r = wait(s.cpc, font, "name?")
    print("\n".join("   |" + l for l in r if l))
    check("the game runs under the firmware", any("the game" in l for l in r) and any("name?" in l for l in r), r)
    check("and has the memory a CPC has: HIMEM", any(l.split() == ["42619", "207", "207"] for l in r), r)
    s.cpc.type_text("Bob\n")
    r = wait(s.cpc, font, "end")
    check("its keyboard, and the end of it", "hello Bob" in r and "end" in r and "Ready" in r, r)
    s.cpc.reset()
    s.cpc.run_frames(200)
    s.cpc.type_text('run"lincpc\n')
    s.wait_for("Enter the current date", frames=9000)
    s.line("11/12/2026"); s.wait_for("current time"); s.line("13:37:05")
    s.wait_for("lincpc login:", frames=3000); s.line("root"); s.frames(30); s.line("lincpc")
    s.wait_for("root@lincpc")
    r = said("cat /root/kept")
    check("a reset, RUN\"LINCPC\": LinCPC is back with its files", r[:1] == ["kept"], r)
    print("cpcrun: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
