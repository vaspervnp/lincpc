#!/usr/bin/env python3
"""LinCPC from its ROMs, and cpk out of the ROMs LCP1 to LCP3 (plan items 77, 124).

    CPCEMU_DIR=build/cpcemu576 python3 tests/romboot.py      (or: make test-romboot)

Our emulator copies (tools/cpcemu576.sh) have a ROM board: dist/rom's eight ROMs go
into slots 1-5 and 8 to 10, as ROMINST.BAS puts them, and |LINCPC boots. /etc/rc runs
/etc/cpkrom -b, which writes /usr/bin/cpk from LCP1 to LCP3 (system call 62); it must
be the very program of the boot disc, and it must run. Then the same without the
cpk ROMs (cpkrom quiet, and gone; /usr/bin/cpk not there), and a boot from the disc,
where cpkrom deletes itself so a 128K machine keeps its memory.
"""
import ctypes, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

ROMS = [(1, "LINCPC"), (2, "LCK1"), (3, "LCK2"), (4, "LCU1"), (5, "LCU2"), (8, "LCP1"), (9, "LCP2"), (10, "LCP3")]
bad = 0


def check(what, ok, s=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if s:
            s.show("screen")
    return ok


def rom_boot(cpk_roms=True):
    import cpc as cpcmod
    lib = cpcmod._lib
    lib.cpcemu_set_rom.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_char_p]
    s = cpctest.LinCPC(boot=False)
    for slot, name in ROMS:
        if name.startswith("LCP") and not cpk_roms:
            continue
        data = open(os.path.join(ROOT, "dist", "rom", name + ".ROM"), "rb").read()
        lib.cpcemu_set_rom(s.cpc._h, slot, data)
    c = s.cpc
    c.reset()
    c.run_frames(200)
    c.type_text("|LINCPC\n")
    j = s.sym["JIFFIES"]
    for n in range(0, 6000, 50):
        c.run_frames(50)
        if c.pc < 0x8000 and s.word(j) > 5 and s.byte(s.sym["NPROCS"]) > 0:
            break
    else:
        check("|LINCPC starts the kernel", False)
        return None
    s._load_keymap()
    s.wait_for("Enter the current date"); s.line("11/12/2026")
    s.wait_for("current time"); s.line("13:37:05")
    s.wait_for("lincpc login:"); s.line("root"); s.frames(30); s.line("lincpc")
    if not check("|LINCPC boots to a login" + ("" if cpk_roms else " (no cpk ROMs)"), s.wait_for("root@lincpc", 3000), s):
        return None
    return s


def rows(s, cmd, mark="rc", frames=6000):
    cctest.until(s, cmd, mark, frames)
    return [l.rstrip() for l in s.screen()]


def main():
    cpk = open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read()
    s = rom_boot()
    if s:
        r = rows(s, "ls -l /usr/bin/cpk /etc/cpkrom")
        line = [l for l in r if l.endswith("/usr/bin/cpk") or l.endswith(" cpk")]
        check("/etc/rc wrote /usr/bin/cpk from the ROMs, %d bytes, rwxr-xr-x" % len(cpk),
              any(str(len(cpk)) in l and l.startswith("-rwxr-xr-x") for l in line), s)
        check("/etc/cpkrom stays on a machine with the ROMs", any(l.endswith("cpkrom") for l in r), s)
        r = rows(s, "cpk -h")          # (alone it is a menu)
        check("cpk runs", any("usage" in l.lower() or "cpk" in l and "install" in l for l in r), s)
        r = rows(s, "rm /usr/bin/cpk; /etc/cpkrom")
        check("cpkrom by hand says where it wrote", any("cpkrom: /usr/bin/cpk from the ROMs" in l for l in r), s)
        r = rows(s, "ls -l /usr/bin/cpk")
        check("... and the file is whole again", any(str(len(cpk)) in l for l in r), s)
    s = rom_boot(cpk_roms=False)
    if s:
        r = rows(s, "ls /usr/bin/cpk /etc")
        check("without LCP1 to LCP3: no /usr/bin/cpk, and cpkrom deleted itself",
              any("No such file" in l for l in r) and not any("cpkrom" in l for l in r[1:]), s)
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    r = rows(s, "ls /etc /usr/bin")
    check("a disc boot without the ROMs: cpkrom deleted itself, no cpk", not any("cpk" in l for l in r[1:]), s)
    print("%d failed" % bad if bad else "all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
