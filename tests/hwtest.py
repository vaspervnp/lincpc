#!/usr/bin/env python3
"""hwtest and its disc (plan item 227): does the test of a real CPC itself work?

    CPCEMU_DIR=build/cpcemu1m python3 tests/hwtest.py               in the headless emulator (make test-hwtest)
    EMU1984=/path/to/1984 ... python3 tests/hwtest.py [1984 FOLDER]     and in 1984, with the M4 Board and the clock

  1. on a 6128 without an expansion (a process of its own, with ~/cpcemu): the disc's script, a program at a time;
     memory, floppy, sound; the kernel's variables behind the floppy's buffer are as they were (until base 0.9.12 a
     file whose last sector was nearly full went over them); the system saved, and there again after a reset;
  2. with 1MB: the test starts by itself; the screen and the keys answered through the keyboard; the report on the
     disc is what the screen said;
  3. in 1984: clock, card, network, a browser's request to the CPC; the card's own LINCPC.SAV is not touched.
"""
import os, re, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
DSK = os.path.join(ROOT, "dist", "lincpc-test.dsk")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print(show, flush=True)


def report(s):
    """HWTEST.TXT off the disc in the emulator's drive"""
    img = s.cpc.disc_image()
    tmp = os.path.join(ROOT, "build", "hwtest", "after.dsk")
    open(tmp, "wb").write(img)
    out = os.path.join(ROOT, "build", "hwtest", "got")
    os.makedirs(out, exist_ok=True)
    subprocess.run(["iDSK", tmp, "-g", os.path.join(out, "HWTEST.TXT")], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, cwd=out)
    p = os.path.join(out, "HWTEST.TXT")
    t = open(p, "rb").read().decode("latin1") if os.path.exists(p) else ""
    return t.replace("\r", "").rstrip("\x1a")


def verdicts(t):
    return dict(re.findall(r"=> (\w+): (.+)", t))


def date(s):
    s.frames(100)
    s.line("30/12/2026", 60)
    s.line("12:00", 300)


def low(s):                             # the kernel's variables behind fd_buf
    a = s.sym["SV_WORK"]
    return s.cpc.read_ram(a, 2)


def small():
    from cpctest import LinCPC
    s = LinCPC(DSK)
    date(s)
    s.line("root", 50)
    s.line("lincpc", 100)
    asked = set()
    for i in range(1500):
        s.frames(20)
        t = s.text()
        last = t.rstrip().split("\n")[-1]
        if "[y/n]" in last and "yes" not in last and last not in asked:
            asked.add(last)
            s.type("y")
        if "log in again" in t:
            break
    s.frames(100)
    check("128K: the script came to its end", "log in again" in t, t)
    check("128K: the kernel's variables behind the floppy's buffer are untouched", low(s) == b"\0\0", low(s).hex())
    v = verdicts(report(s))
    want = dict(machine="ok", memory="ok", floppy="ok", sound="ok", save="ok", screen="nobody answered", keys="nobody answered")
    check("128K: the report has every test", v == want, v)
    s.type("reboot\n")
    s.frames(1200)
    check("128K: reboot goes back to the firmware", s.cpc.pc < 0x4000 or s.cpc.pc > 0xB000, hex(s.cpc.pc))
    s.cpc.type_text('RUN"LINCPC\n')
    s.frames(2500)
    date(s)
    s.line("root", 50)
    s.line("lincpc", 1200)
    t = s.text()
    check("128K: after the reset the file is there, whole", "is there, whole" in t and "save: ok" in t, t)
    return bad


def press(s, key, frames=3):
    s.cpc.key_down(key)
    s.frames(frames)
    s.cpc.key_up(key)
    s.frames(frames)


def big():
    from cpctest import LinCPC
    s = LinCPC(DSK)
    date(s)
    check("1MB: it starts by itself", s.wait_for("[machine]", 3000), s.text())
    check("1MB: the memory test ends", s.wait_for("=> memory", 30000, 100), s.text())
    m = re.search(r"(\d+)K of files, in (\d+) banks", s.text())
    check("1MB: more than 800K of files tested", m and int(m.group(1)) > 800, s.text())
    check("1MB: the screen's test begins", s.wait_for("[screen]", 6000), s.text())
    s.frames(150)
    modes = []
    for i in range(4):
        s.frames(300)                   # (the picture is drawn, and the question under it)
        modes.append(s.cpc.mode)
        press(s, "y")
    check("1MB: two pictures in Mode 0 and two in Mode 1", modes == [0, 0, 1, 1], modes)
    check("1MB: the sound's questions", s.wait_for("all three together? [y/n]", 3000), s.text())
    s.type("y")
    s.wait_for("a high one? [y/n]", 2000)
    s.type("n")
    check("1MB: a no is a fault", s.wait_for("sound: FAILED", 500), s.text())
    s.wait_for("[keys]", 500)
    s.frames(200)
    for k in "abcdefghijklmnopqrstuvwxyz":
        press(s, k)
    ok = s.wait_for("[save]", 4000)
    t = report(s)
    check("1MB: all to the end", ok, s.text())
    v = verdicts(t)
    want = dict(machine="ok", memory="ok", clock="not here", card="not here", floppy="ok", network="not here", screen="ok",
                sound="FAILED", keys="nobody answered", mouse="not here")
    check("1MB: the report's verdicts", {k: v.get(k) for k in want} == want, v)
    m = re.search(r"keys not seen:(.*)", t)
    left = m.group(1).split() if m else []
    check("1MB: the keys pressed are seen, the others named", "Esc" in left and "Copy" in left and
          not any(c in left for c in "ABCDEFGHIJKLMNOPQRSTUVWXYZ") and len(left) == 73 - 26, left)
    check("1MB: the kernel's log is in the report", "m4: no M4 Board" in t, t[:1500])
    check("1MB: the kernel's variables behind the floppy's buffer", low(s) == b"\1\2", low(s).hex())
    s.wait_for("[y/n]", 500)
    s.type("y")
    s.frames(1500)
    s.cpc.type_text('RUN"LINCPC\n')
    s.frames(3000)
    date(s)
    ok = s.wait_for("can be switched off", 4000)
    check("1MB: after the reset the saved system is looked at", ok and "The saved system: ok" in s.text(), s.text())


def windows(cmd):
    return subprocess.run(["powershell.exe", "-NoProfile", "-Command", cmd], capture_output=True, text=True).stdout


def m4(emu):
    import shutil
    from rig1984 import Rig, emulator
    r = Rig(emu, "hwt", "")             # (its boot disc is not used: the test disc in its place)
    with r:
        shutil.copy(DSK, os.path.join(r.work, "T.DSK"))
        mine = b"not an image: must stay as it is" * 9
        r.put("LINCPC.SAV", mine)
        r.boot(memory=1088)
        end = time.time() + 1500
        page, t = "", ""
        while time.time() < end and "[save]" not in t:
            time.sleep(3)
            t = r.read("HWTEST")
            if "[network]" in t and "=> network" not in t and "LinCPC" not in page:
                page = windows("try { (Invoke-WebRequest -UseBasicParsing -TimeoutSec 5 http://127.0.0.1:8080/).Content } catch { '' }")
        print(t)
        v = verdicts(t)
        check("1984: all to the end", "all together" in t)
        check("1984: the clock runs, and cannot be set (the emulator's shows the PC's time)",
              "ten of its seconds: 10.0" in t and "does not take the time" in t, t)
        check("1984: the card, but for a folder deleted (the emulator's board cannot on Windows); no other fault anywhere",
              "80K written" in t and "FAULT: the folder deleted" in t and t.count("FAULT") == 2, t)
        for n in ("machine", "memory", "floppy"):
            check("1984: %s ok" % n, v.get(n) == "ok", v)
        check("1984: a browser's request is answered", "LinCPC answers" in page, page)
        check("1984: the network's test has no fault", v.get("network") in ("ok", "nobody answered"), v)
        end = time.time() + 120
        while time.time() < end and not os.path.exists(r.path("LCTEST.SAV")):
            time.sleep(1)
        check("1984: the system is saved under its own name", os.path.exists(r.path("LCTEST.SAV")))
        check("1984: the card's LINCPC.SAV is untouched", open(r.path("LINCPC.SAV"), "rb").read() == mine)
        r.off()
        r.boot(memory=1088)
        end = time.time() + 200
        while time.time() < end and "saved system" not in t:
            time.sleep(2)
            t = r.read("HWTEST")
        check("1984: after the reset the saved system is ok", "The saved system: ok" in t, t[-600:])


if __name__ == "__main__":
    if sys.argv[1:2] == ["small"]:
        sys.exit(small())
    if sys.argv[1:2] == ["1984"]:
        m4(sys.argv[2])
    else:
        env = {k: v for k, v in os.environ.items() if k != "CPCEMU_DIR"}
        bad += subprocess.run([sys.executable, os.path.abspath(__file__), "small"], cwd=ROOT, env=env).returncode
        big()
        if os.environ.get("EMU1984"):
            m4(os.environ["EMU1984"])
    print("hwtest:", "all ok" if not bad else "%d FAILED" % bad)
    sys.exit(1 if bad else 0)
