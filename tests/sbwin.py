#!/usr/bin/env python3
"""sbwin - SuperBASIC's words for the desktop (plan item 186: sdk/sb/sbdesk.h).

    python3 tests/sbwin.py [shots]      (make test-sbwin; a 1MB emulator: build/cpcemu1m)

On the PC: sb -c takes a program with the desktop's words, and running it there says that there
is no desktop. In LinCPC, with the desktop running: a program started from the second console
opens a window with a button, a list, a field, a grid and a label; the window is on the screen
when the program first asks for an event; a click on the button, on a line of the list, in the
grid, a text typed in the field with RETURN and the close box each reach the program as the event
it prints (kind, window, control, key, column, text); wtext changes the button; the program ends
and its window goes with it. Without the desktop the program says so and ends.
"""
import os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "sbwin")
bad = 0

PROG = """rem the desktop's words, each once
w = window("SB window", 10, 30, 30, 72)
b = wbutton(w, 2, 4, 10, "Press")
f = wfield(w, 14, 4, 12, "")
l = wlist(w, 2, 20, 18, 3)
wadd w, l, "one" : wadd w, l, "two" : wadd w, l, "three"
g = wgrid(w, 2, 50, 10, 2)
wput w, g, 0, 0, "abcdefghij"
m = wlabel(w, 14, 52, "none yet")
print "made "; w; " "; b; " "; f; " "; l; " "; g; " "; m
n = 0
repeat
  e = event(50)
  if e = 0 then n = n + 1
  if e <> 0 then
    print "ev "; e; " "; evwin; " "; evctl; " "; evkey; " "; evcol; " ["; evtext$; "]"
    wtext w, m, "event " + str$(e)
  endif
  if e = EV_CLICK then wtext w, b, "Again" : wtext w, 0, "Clicked"
  if e = EV_SELECT and evkey = 2 then wclear w, l : wadd w, l, "empty"
until e = EV_CLOSE
print "closed after waits: "; n > 0
"""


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
    src = os.path.join(BUILD, "W.SB")
    open(src, "w").write(PROG)

    # ---- on the PC ----
    pc = os.path.join(BUILD, "sbpc")
    subprocess.run(["g++", "-DPC", "-funsigned-char", "-fpermissive", "-w", "-o", pc, os.path.join(ROOT, "sdk", "sb", "sb.cpp")], check=True)
    r = subprocess.run([pc, "-c", src], capture_output=True, text=True)
    check("PC: sb -c takes the program with the desktop's words", r.returncode == 0 and "in order" in r.stdout, r.stdout + r.stderr)
    r = subprocess.run([pc, src], capture_output=True, text=True)
    check("PC: run where there is no desktop, it says so, with the line", "No desktop here (startx) in line 2" in r.stdout, r.stdout)
    for f in ("guess.sb",):
        r = subprocess.run([pc, "-c", os.path.join(ROOT, "sdk", "sb", "examples", f)], capture_output=True, text=True)
        check("PC: the example %s is in order" % f, r.returncode == 0, r.stdout)
    open(os.path.join(BUILD, "OLD.SB"), "w").write('dim grid(3), list(3)\nlabel = 1 : menu = 2 : button = 3 : field = 4\n'
                                                   'grid(1) = label + menu : list(2) = button + field\nprint grid(1); list(2)\n')
    r = subprocess.run([pc, os.path.join(BUILD, "OLD.SB")], capture_output=True, text=True)
    check("PC: label, list, grid, menu, button and field are still names a program may give its own things",
          r.stdout.strip() == "37", r.stdout)

    # ---- in LinCPC ----
    b = open(src, "rb").read().replace(b"\n", b"\r\n")
    open(src, "wb").write(b + b"\x1a" * (-len(b) % 128))
    files = {"DESKMOD": ("desk", "kmod.bin"), "DESK": ("desk", "DESK"), "STARTX": ("desk", "STARTX"), "SB": ("sb", "SB")}
    if os.path.exists(os.path.join(ROOT, "build", "desk", "DESK.1")):
        files["DESK.1"] = ("desk", "DESK.1")
    for name, (d, f) in files.items():
        shutil.copy(os.path.join(ROOT, "build", d, f), os.path.join(BUILD, name))
    if os.environ.get("COMPILED"):          # (plan item 240: what stands as sb is the program itself, compiled)
        from sbc import compiler
        subprocess.run([compiler()[0], src, os.path.join(BUILD, "SB")], check=True, env=dict(os.environ, SBRT=os.path.join(ROOT, "build", "sb", "sbrt")))
    dsk = os.path.join(BUILD, "sw.dsk")
    dsk2 = os.path.join(BUILD, "sw2.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    if os.path.exists(dsk2):
        os.remove(dsk2)
    subprocess.run(["iDSK", "sw2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    for disc, names in ((dsk, ("DESKMOD", "STARTX", "W.SB")), (dsk2, tuple(n for n in files if n not in ("DESKMOD", "STARTX")))):
        for f in names:
            subprocess.run(["iDSK", os.path.basename(disc), "-i", f, "-t", "0" if f.endswith(".SB") else "2"], cwd=BUILD, check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if cpctest.disc_free(disc)[0] < 0:
            sys.exit("FAIL: the test disc %s is full" % disc)
    s = cctest.login(dsk)
    until = cctest.until
    sym = s.sym
    failed = []
    cmds = ["mkdir /usr/lib; mkdir /usr/lib/desk", "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
            "cp /media/fd0/startx /usr/bin/startx", "cp /media/fd0/w.sb /root/w.sb", "disc2",
            "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/sb /usr/bin/sb"] + (
            ["cp /media/fd0/desk.1 /usr/bin/desk.1"] if "DESK.1" in files else []) + ["chmod 755 /usr/bin/desk* /usr/bin/startx /usr/bin/sb"]
    for c in cmds:
        if c == "disc2":
            cctest.swap(s, dsk2)
        elif not until(s, c, "i", 6000):
            failed.append(c)
    check("installed: the desktop, startx, sb and the program", not failed, lambda: (failed, s.text()))

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    def names():
        out = []
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[0] != 5:
                out.append(e[52:60].split(b"\0")[0].decode("latin1"))
        return sorted(out)

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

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

    import deskprof                     # (the profiler knows where a program's variables are)
    dmap = deskprof.load_map(os.path.join(ROOT, "build", "desk", "DESK.map"))[3]

    def where():                        # desk's pointer, from its memory
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[52:56] == b"desk" and e[56] == 0:
                base = 0x8000 + e[12] * 256 + 56
                for _ in range(200):    # (its memory in its place, not sb's, which lies over it: then its clock is there)
                    t = s.cpc.read_ram(base + dmap["g_clock"], 5)
                    if t[2:3] == b":" and t[:2].isdigit():
                        break
                    s.frames(5)
                return s.word(base + dmap["px"]), s.word(base + dmap["py"])
        return None

    def click(col, y):                  # the pointer to the middle of that column, on that line: a click
        x = col * 4 + 2
        for _ in range(20):
            p = where()
            if p is None or p == (x, y):
                break
            mouse(x - p[0], p[1] - y)
            moved, last = False, p
            for _ in range(150):
                s.frames(8)
                q = where()
                moved = moved or q != p
                if moved and q == last:
                    break
                last = q
        s.frames(10)
        for btn in (1, 0):              # (an event at the end of one of desk's turns wakes nothing: said again)
            mouse(0, 0, btn)
            for _ in range(4):
                s.frames(3)
                s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01")
        s.frames(80)

    def wait(test, n=120):
        for _ in range(n):
            if test():
                return True
            s.frames(25)
        return test()

    def tty2(cmd, first=False, back=True):      # a line on the second console, as root -> its screen
        s.fkey(2)
        s.frames(150)
        if first:
            s.wait_for("login:")
            s.line("root")
            s.frames(40)
            s.line("lincpc")
            s.wait_for("root@lincpc")
        if cmd:
            s.line(cmd)
            s.frames(250)
        seen = s.text()
        if back:
            s.fkey(1)
            s.frames(150)
        return seen

    # ---- without the desktop ----
    until(s, "sb /root/w.sb", "n", 3000)
    check("no desktop: the program says so and ends", "No desktop here (startx) in line 2" in s.text(), s.text)

    # ---- with it ----
    until(s, "desk -k", "k", 6000)
    s.line("startx", settle=0)
    check("startx: the desktop", wait(lambda: s.cpc.mode == 1) and wait(lambda: "desk" in names()), lambda: (s.cpc.mode, names()))
    s.frames(500)
    ram = s.screen_ram()
    before = bytes(ram[at(x, y)] for y in (60, 92) for x in (14, 30, 60))
    seen = tty2("clear; sb /root/w.sb &", first=True)
    ok = wait(lambda: s.screen_ram()[at(30, 68)] != before[1] or s.screen_ram()[at(14, 92)] != before[3], 60)
    s.frames(200)
    shot("window")
    ram = s.screen_ram()
    # the desktop is ink (0xF0); a window's inside is paper (0): between the list and the grid (line 86),
    # and beside it the desktop as it was
    check("the program's window is on the screen at the first event: paper inside it, the desktop beside it",
          ok and ram[at(36, 86)] == 0 and ram[at(60, 86)] == 0xF0 and ram[at(5, 86)] == 0xF0 and "sb" in names(),
          lambda: ([hex(ram[at(x, 86)]) for x in (5, 12, 36, 39, 41, 60)], names(), seen))
    title = bytes(ram[at(x, y)] for y in range(31, 39) for x in range(11, 38))
    click(14, 48)                       # the button
    ram = s.screen_ram()
    check("a click on its button: wtext gives the window another title", bytes(ram[at(x, y)] for y in range(31, 39) for x in range(11, 38)) != title)
    shot("clicked")
    click(14, 72)                       # the list's second line
    click(15, 99)                       # the grid: row 1, column 3
    click(26, 48)                       # the field: what is typed goes to it
    s.type("hi\n")
    s.frames(100)
    click(14, 79)                       # the list's third line: the program empties the list
    shot("events")
    click(10 + 30 - 3, 34)              # the close box
    ok = wait(lambda: "sb" not in names(), 60)
    s.frames(200)
    ram = s.screen_ram()
    check("its close box: the program ends, and its window goes with it",
          ok and ram[at(36, 86)] == 0xF0 and ram[at(14, 48)] == 0xF0, lambda: (names(), [hex(ram[at(x, 86)]) for x in (5, 12, 36, 60)]))
    seen = tty2("", back=False)
    rows = [r.rstrip() for r in s.screen()]
    evs = [r for r in rows if r.startswith("ev ")]
    check("the controls' numbers are 1 to 5 in the order they were made, in window 1",
          any(r.endswith("made 1 1 2 3 4 5") for r in rows), seen)
    check("the click on the button: EV_CLICK (1), the window, the button", "ev 1 1 1 0 0 []" in evs, evs)
    check("the list's second line: EV_SELECT (6), the list, line 1", any(r.startswith("ev 6 1 3 1 ") for r in evs), evs)
    check("the grid: EV_GRID (8), the grid, row 1 and column 3", any(r.startswith("ev 8 1 4 1 3 ") for r in evs), evs)
    check("RETURN in the field: EV_ENTER (5), the field, and evtext$ is what was typed",
          any(r.startswith("ev 5 1 2 ") and r.endswith("[hi]") for r in evs), evs)
    check("the list's third line: EV_SELECT, line 2", any(r.startswith("ev 6 1 3 2 ") for r in evs), evs)
    check("the close box: EV_CLOSE (2) for the window; event(50) came back with nothing in between, too",
          any(r.startswith("ev 2 1 ") for r in evs) and "closed after waits: -1" in rows, seen)
    print("sbwin: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
