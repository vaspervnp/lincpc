#!/usr/bin/env python3
"""desklogin - the desktop's login at boot (plan item 185: sdk/desk/desklogin.cpp).

    python3 tests/desklogin.py [shots]      (make test-desklogin; a 1MB emulator: build/cpcemu1m)

What /etc/rc does at boot is `desk -k`; with /etc/deskboot there it starts desklogin, which takes
the first console from the login that waits on it. Here the same is done by hand, from the
second console, with nobody logged in on the first: without /etc/deskboot nothing happens; with
it the first console shows the question (Mode 1, the desktop's colours, the system's letters). A
wrong password says so; guest's starts the desktop as guest (its processes are guest's, the
console is marked guest's, the home is made); when the desktop ends the question is there again;
a click on Cancel ends it, and the console has its own "login:" line again. With a session on
the first console, desklogin leaves it alone.
"""
import os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "desklogin")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def main():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    files = {"DESKMOD": "kmod.bin", "DESK": "DESK", "STARTX": "STARTX", "DESKLOG": "DESKLOGIN"}
    if os.path.exists(os.path.join(ROOT, "build", "desk", "DESK.1")):
        files["DESK.1"] = "DESK.1"
    for name, f in files.items():
        shutil.copy(os.path.join(ROOT, "build", "desk", f), os.path.join(BUILD, name))
    dsk = os.path.join(BUILD, "dl.dsk")
    dsk2 = os.path.join(BUILD, "dl2.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    if os.path.exists(dsk2):
        os.remove(dsk2)
    subprocess.run(["iDSK", "dl2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for disc, names in ((dsk, ("DESKMOD", "STARTX", "DESKLOG")), (dsk2, tuple(n for n in files if n.startswith("DESK") and n not in ("DESKMOD", "DESKLOG")))):
        for f in names:
            subprocess.run(["iDSK", os.path.basename(disc), "-i", f, "-t", "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(disc)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % disc)
    s = cctest.login(dsk)
    until = cctest.until
    sym = s.sym
    failed = []
    cmds = ["mkdir /usr/lib; mkdir /usr/lib/desk", "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
            "cp /media/fd0/startx /usr/bin/startx", "cp /media/fd0/desklog /usr/bin/desklogin", "disc2",
            "cp /media/fd0/desk /usr/bin/desk"] + (["cp /media/fd0/desk.1 /usr/bin/desk.1"] if "DESK.1" in files else []) + [
            "chmod 755 /usr/bin/desk* /usr/bin/startx"]
    for c in cmds:
        if c == "disc2":
            cctest.swap(s, dsk2)
        elif not until(s, c, "i", 6000):
            failed.append(c)
    check("installed: the desktop, startx, desklogin", not failed, lambda: (failed, s.text()))

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    def table():                        # the processes: (name, state, uid, terminal)
        out = []
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0]:
                out.append((e[52:60].split(b"\0")[0].decode("latin1"), e[0], e[26] | e[27] << 8, e[24]))
        return out

    def names(tty=None):
        return sorted(n for n, st, uid, t in table() if st != 5 and (tty is None or t == tty))

    def term1():                        # the first console: who is logged in on it (0: nobody), whose it is
        e = s.cpc.read_ram(sym["TERMS"], 32)
        return e[30], e[19] | e[20] << 8

    font = s.cpc.read_ram(sym["FONT_BASE"] if "FONT_BASE" in sym else 0x3C00, 1024)

    def text1(col, y, n, pen=1):        # n letters of the system's font in Mode 1, in that pen, from byte 2 * col of line y
        ram = s.screen_ram()
        out = ""
        for k in range(n):
            rows = []
            for r in range(8):
                at = ((y + r) // 8) * 80 + ((y + r) % 8) * 0x800 + 2 * (col + k)
                bits = 0
                for b in ram[at:at + 2]:
                    for i in range(4):
                        p = (b >> (7 - i) & 1) | (b >> (3 - i) & 1) << 1
                        bits = bits << 1 | (p == pen)
                rows.append(bits)
            ch = "?"
            for c in range(32, 127):
                if list(font[c * 8:c * 8 + 8]) == rows:
                    ch = chr(c)
                    break
            out += ch
        return out

    def mouse(dx, dy, btn=None):
        while dx or dy or btn is not None:
            old = s.cpc.read_ram(sym["MOUSE_DX"], 3)
            ox = old[0] - 256 if old[0] > 127 else old[0]
            oy = old[1] - 256 if old[1] > 127 else old[1]
            sx = max(-100 - ox, min(100 - ox, dx))
            sy = max(-100 - oy, min(100 - oy, dy))
            s.cpc.write_ram(sym["MOUSE_DX"], bytes([(ox + sx) & 255, (oy + sy) & 255, old[2] if btn is None else btn]))
            s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")
            s.frames(3)
            dx -= sx
            dy -= sy
            btn = None

    def wait(test, n=120):
        for _ in range(n):
            if test():
                return True
            s.frames(25)
        return test()

    def tty2(cmd, first=False):         # a line on the second console, as root; the first is shown again
        s.fkey(2)
        s.frames(150)
        if first:
            s.wait_for("login:")
            s.line("root")
            s.frames(40)
            s.line("lincpc")
            s.wait_for("root@lincpc")
        s.line("clear; " + cmd)
        s.frames(250)
        seen = s.text()
        s.fkey(1)
        s.frames(150)
        return seen

    # ---- with a session on the first console, and without the setting: nothing ----
    until(s, "desk -k", "k", 6000)
    check("desk -k without /etc/deskboot: the module, and no login of the desktop", "desklogi" not in names(), names)
    until(s, "echo 1 > /etc/deskboot", "b")
    until(s, "desk -k", "k", 6000)
    s.frames(200)
    check("with it, and a session on the first console: desklogin leaves the console alone",
          "desklogi" not in names() and s.cpc.mode == 2 and term1()[0] != 0, lambda: (names(), s.cpc.mode, term1()))

    # ---- nobody on the first console, as after a boot: the desktop's login takes it ----
    tty2("echo second", first=True)
    s.line("exit")
    ok = s.wait_for("login:")
    check("logged out of the first console: its login: line, nobody's", ok and term1()[0] == 0 and "login" in names(0),
          lambda: (s.text(), term1(), table()))
    tty2("desk -k")
    ok = wait(lambda: s.cpc.mode == 1 and text1(2, 190, 36, 0).rstrip() == "TAB next  RETURN log in  ESC console")
    shot("login")
    check("desk -k, as /etc/rc runs it at boot: the first console shows the desktop's login, in Mode 1: its title, its "
          "fields' names, its buttons, the keys at the bottom", ok and text1(7, 60, 9) == "User name" and text1(7, 90, 8) == "Password"
          and text1(10, 137, 6) == "Log in" and text1(24, 137, 6) == "Cancel" and text1(6, 42, 6) == "LinCPC",
          lambda: (s.cpc.mode, text1(6, 42, 20), text1(7, 60, 12), text1(7, 90, 12), text1(8, 137, 26), text1(2, 190, 36, 0)))
    check("the login that waited there is gone: the console is desklogin's", names(0) == ["desklogi"], lambda: table())
    s.type("guesx")
    s.frames(10)
    lag = text1(8, 72, 5)               # (ten frames after the last key: the letters are there)
    s.press(127)
    s.type("t")
    s.frames(10)
    shot("typed")
    typed = text1(8, 72, 6)
    s.type("\t")
    s.type("nope")
    s.frames(10)
    stars = text1(8, 102, 5)
    s.type("\n")
    took = 0
    while text1(7, 118, 22) != "Wrong name or password" and took < 3000:
        s.frames(5)
        took += 5
    ok = took < 3000
    print("      (a password is checked in %.1f s)" % (took / 50.0))
    shot("wrong")
    check("a name typed shows as it is typed, DEL takes a letter back, a password shows as stars; a wrong one: it "
          "says so, and asks again",
          lag == "guesx" and typed == "guest " and stars == "**** " and ok and s.cpc.mode == 1 and names(0) == ["desklogi"]
          and text1(8, 72, 5) == "guest" and text1(8, 102, 4).strip() == "",
          lambda: (lag, typed, stars, text1(7, 118, 26), text1(8, 72, 8), text1(8, 102, 8), names(0)))
    s.frames(150)
    s.type("guest\n")
    ok = wait(lambda: "desk" in names(0), 240)
    s.frames(600)
    shot("desktop")
    mine = [(n, uid) for n, st, uid, t in table() if t == 0 and st != 5]
    check("the right one: the desktop starts as that user: startx and desk are guest's (1001), desklogin waits as root, "
          "and the console is marked guest's",
          ok and ("desk", 1001) in mine and ("startx", 1001) in mine and ("desklogi", 0) in mine and term1() == (1001 % 256 + 1, 1001)
          or (ok and ("desk", 1001) in mine and ("startx", 1001) in mine and ("desklogi", 0) in mine and term1()[1] == 1001 and term1()[0] != 0),
          lambda: (mine, term1(), s.cpc.mode))
    seen = tty2("ls -ld /home/guest")
    check("the user's home was made, the user's own", "drwx------" in seen and "guest" in seen, seen)

    # ---- the desktop ends: the question again; Cancel: the console's own login ----
    desk = [e for e in range(24) if s.cpc.read_ram(sym["PROCTAB"] + 64 * e, 64)[52:56] == b"desk" and s.cpc.read_ram(sym["PROCTAB"] + 64 * e, 64)[56] == 0]
    pid = s.cpc.read_ram(sym["PROCTAB"] + 64 * desk[0], 2)[1] if desk else 0
    tty2("kill %d" % pid)
    ok = wait(lambda: s.cpc.mode == 1 and text1(6, 42, 6, 1) == "LinCPC" and names(0) == ["desklogi"], 240)
    check("the desktop ended: the login is on the screen again, its fields empty, the console nobody's",
          ok and text1(8, 72, 5).strip("? ") == "" and term1()[0] == 0, lambda: (s.cpc.mode, text1(6, 42, 20), text1(8, 72, 8), names(0), term1()))

    # ---- the accounts' rules, as login keeps them ----
    s.type("cpc\t")
    for k in range(5):                  # (LOGIN_RETRIES of /etc/login.defs: 5)
        s.type("wrong%d\n" % k)
        wait(lambda: text1(7, 118, 22) == "Wrong name or password")
        s.frames(130)                   # (two seconds before it listens again)
    seen = tty2("grep cpc: /etc/shadow; grep LOCKED /var/log/auth.log")
    check("five wrong passwords in a row for a user: the account is locked, and the log says so",
          "cpc:!$S$" in seen and "desklogin: too many failed logins, LOCKED cpc [uid 0]" in seen, seen)
    seen = tty2("passwd -e guest")
    s.type("\t")                        # the name's field: cpc goes, guest comes
    for _ in range(3):
        s.press(127)
    s.type("guest\tguest\n")
    ok = wait(lambda: text1(7, 118, 24) == "Expired: use the console")
    shot("expired")
    check("a password that must be changed first (passwd -e): the right one is not taken here, the login stays",
          ok and s.cpc.mode == 1 and names(0) == ["desklogi"] and term1()[0] == 0,
          lambda: (seen, text1(7, 118, 26), text1(8, 72, 8), names(0), term1()))
    s.frames(130)
    mouse(60, 26)                       # the pointer, from under the window to Cancel: 60 right, 26 up
    s.frames(20)
    shot("pointer")
    mouse(0, 0, 1)
    s.frames(10)
    mouse(0, 0, 0)
    ok = wait(lambda: s.cpc.mode == 2 and "login" in names(0)) and s.wait_for("login:")
    s.frames(100)
    check("a click on Cancel: the console's own login: line again, and no desklogin",
          ok and "desklogi" not in names() and "login" in names(0), lambda: (s.cpc.mode, s.text(), table()))
    s.line("root")
    s.frames(40)
    s.line("lincpc")
    check("and a login there as ever", s.wait_for("root@lincpc"), s.text)
    until(s, "clear; grep 'desklogin: s' /var/log/auth.log; grep -c 'desklogin: FAILED' /var/log/auth.log", "g")
    seen = s.text()
    check("the log has the session and the six wrong passwords, as login writes them",
          "desklogin: session opened for guest [uid 0]" in seen and "\n6\n" in seen, seen)
    print("desklogin: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
