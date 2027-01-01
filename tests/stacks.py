#!/usr/bin/env python3
"""stacks.py: how deep the stacks of the desktop and of Web go (make test-stacks, plan item 243)

A program's memory is its data and, above it, its stack: nothing stops one that grows into the other. In 1984
Web hung when a field of a page was chosen: its data had grown by 235 bytes, and what RETURN starts went 124
bytes deeper than there was room. Here the emulator watches the stack pointer while the two work
(cpcemu_minsp, tools/cpcemu576.sh), and what is left over is checked after each thing they do.
"""
import ctypes, os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(ROOT, "tools"), os.path.join(ROOT, "tests")]
PAGE = ("<html><head><title>T</title></head><body><h1>Form</h1><p>" + "words of the page " * 60
        + "<a href='w.html'>link</a> <a href='x.html'>another</a> <img src='a.gif' alt='A view'>"
        "<form action='http://127.0.0.1/find' method='get'><input name='q' value=''><input type='hidden' name='h' value='7'>"
        "<input type='submit' value='Go'></form></body></html>")


def main():
    import deskrig
    work = os.path.join(ROOT, "build", "stacks")
    os.makedirs(work, exist_ok=True)
    open(os.path.join(work, "W.HTM"), "w").write(PAGE)
    for n, text in (("HI.APP", "Hello\ndeskhi\ninfo\nTools\n"), ("NOTE.APP", "Notepad\ndesknotepad\nfile\nTools\n")):
        open(os.path.join(work, n), "w").write(text)
    d = deskrig.Desk("stacks", [("build/desk/DESKHI", "/usr/bin/deskhi"), ("build/desk/DESKNOTE", "/usr/bin/desknotepad"),
                                ("build/desk/DESKWEB", "/usr/bin/deskweb"), (work + "/W.HTM", "/root/w.html")],
                     [(work + "/HI.APP", "hi.app"), (work + "/NOTE.APP", "note.app")])
    s, bad = d.s, 0

    def check(what, ok, got):
        nonlocal bad
        print(("ok  : " if ok else "FAIL: ") + what)
        if not ok:
            bad += 1
            print(got)
        sys.stdout.flush()
    check("installed", not d.failed, d.failed)
    d.startx("1 0 2 1")
    import cpc
    minsp = cpc._lib.cpcemu_minsp
    minsp.restype, minsp.argtypes = ctypes.c_uint32, [ctypes.c_void_p] + [ctypes.c_uint32] * 5
    frames, seen = s.frames, {}

    def watch(prog, mapfile, pages):    # from here on s.frames looks at that program's stack
        base = d.data(prog)
        lo, hi = base + d.end(prog, mapfile), base - 56 + pages * 256
        name = prog.encode()[:8].ljust(8, b"\0")
        proc = next(a for a in (s.sym["PROCTAB"] + 64 * k for k in range(24))
                    if bytes(s.cpc.read_ram(a + 52, 8)) == name and s.byte(a) not in (0, 5))
        seen.update(low=hi, lo=lo, hi=hi)

        def run(n=1):
            seen["low"] = min(seen["low"], minsp(s.cpc._h, n * 20000, s.sym["CUR_PROC"], proc, lo, hi))
        s.frames = run

    def deep(what, least):
        used, left = seen["hi"] - seen["low"], seen["low"] - seen["lo"]
        check("%s: %d bytes of stack, %d left" % (what, used, left), used > 100 and left >= least, seen)
        seen["low"] = seen["hi"]

    watch("desk", "DESK", 86)
    d.start("Hello")
    s.frames(200)
    deep("desk: a program from the start menu", 300)
    d.start("Notepad")
    s.frames(300)
    s.type("abc\n")
    s.frames(100)
    deep("desk: another, and keys for it", 300)
    for n in (1, 2, 3, 0):
        c = d.col()
        d.click((320 // c - 15 + 2 * n + 1) * c, 194, 200)
    deep("desk: the four desktops, in Modes 0, 2 and 1", 300)
    check("no panic", not s.word(s.sym["PANIC_SP"]), s.screen)

    s.frames = frames
    d.shell("deskweb /root/w.html &")
    check("Web: the page of a file", d.wait(lambda: d.shown("Web"), 300), d.windows)
    s.frames(300)
    watch("deskweb", "DESKWEB", 32)
    for _ in range(3):
        s.type(" ")
        s.frames(150)
    s.type("-")
    s.frames(150)
    for _ in range(4):
        s.press(deskrig.DOWN)
        s.frames(100)
    deep("Web: the page up and down, its links", 200)
    def sel():                          # the link chosen (read while Web's memory is in its place, not the desktop's)
        now = None
        for _ in range(80):
            s.frames(1)
            if d.here("deskweb", "DESKWEB"):
                now = d.var("deskweb", "DESKWEB", "g_sel")
        return now

    for k, what in enumerate(("a link", "another", "a picture", "a field", "the button")):
        s.type("g")                     # (the page anew, then so many links down)
        s.frames(60)
        s.type("\x7f" * 7 + "/root/w.html\n")
        s.frames(300)
        deep("Web: an address typed", 200)
        at = None
        for _ in range(12):             # (its text first, by half a window)
            s.press(deskrig.DOWN)
            at = sel()
            if at is not None and at >= k:
                break
        s.type("\n")
        s.frames(300)
        s.type("a b\n" if k == 3 else "")
        s.frames(300)
        check("%s is chosen" % what, at == k, at)
        deep("Web: %s, RETURN" % what, 200)
    s.type("r")
    s.frames(400)
    deep("Web: the page again (r)", 200)
    check("no panic", not s.word(s.sym["PANIC_SP"]), s.screen)
    print("stacks: " + ("%d FAILED" % bad if bad else "all ok"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
