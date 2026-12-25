#!/usr/bin/env python3
"""Test the windows of C# programs (plan item 215): LinCPC.Desktop's pictures, styled grids, dialogs,
dragging and the right button, with sdk/desk/plotcs.cs.

    python3 tests/deskcs.py [SHOTS]     (or: make test-deskcs)

On the 1MB emulator, the program started from the start menu of the test:
  - its picture is on the screen, dot by dot as the same drawing worked out here;
  - Next: another drawing, and the window's title with it;
  - a click held and moved on the grid: the cells it passes have another style; the right button;
  - Name: a dialog with a line to type in, RETURN: the title is what was typed; Cancel: it stays;
  - Clear: a question; No, the box of its window and ESC leave the drawing, Yes clears it;
  - a key; the window closed, the program ends.
SHOTS: a prefix for pictures of the screen.
"""
import os, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
COLS, LINES = 40, 60
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


class Pic:
    """The drawing as plotcs.cs makes it, a pen for each pixel."""
    def __init__(self):
        self.px = [[0] * (COLS * 4) for _ in range(LINES)]

    def dot(self, x, y, pen):
        if 0 <= x < COLS * 4 and 0 <= y < LINES:
            self.px[y][x] = pen

    def line(self, x, y, x2, y2, pen):
        dx, dy = abs(x2 - x), abs(y2 - y)
        e = dx - dy
        while True:
            self.dot(x, y, pen)
            if (x, y) == (x2, y2):
                return
            e2 = 2 * e
            if e2 > -dy:
                e -= dy
                x += 1 if x2 > x else -1
            if e2 < dx:
                e += dx
                y += 1 if y2 > y else -1

    def box(self, x, y, w, h, pen):
        for j in range(y, y + h):
            for i in range(x, x + w):
                self.dot(i, j, pen)

    def frame(self, x, y, w, h, pen):
        for a in ((x, y, x + w - 1, y), (x, y + h - 1, x + w - 1, y + h - 1), (x, y, x, y + h - 1),
                  (x + w - 1, y, x + w - 1, y + h - 1)):
            self.line(*a, pen)


def drawing(which):
    p = Pic()
    w, h = COLS * 4, LINES
    p.frame(0, 0, w, h, 3)
    if which == 2:
        for i in range(5):
            p.box(8 + i * 30, 50 - i * 9, 22, 6 + i * 9, 1 + i % 3)
        return p.px
    p.line(4, 30, w - 5, 30, 1)
    p.line(80, 3, 80, h - 4, 1)
    was = 0
    for x in range(4, w - 4, 4):
        t = x % 40
        y = (x - 80) * (x - 80) // 120 + 5 if which == 0 else 10 + (t if t < 20 else 40 - t) * 2
        if x > 4:
            p.line(x - 4, was, x, y, 2)
        was = y
    return p.px


def main():
    import deskrig
    out = os.path.join(ROOT, "build", "deskcs")
    os.makedirs(out, exist_ok=True)
    subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), os.path.join(ROOT, "sdk", "desk", "plotcs.cs"),
                    "-o", os.path.join(out, "DESKPLCS"), "--pages", "36"], check=True, stdout=subprocess.DEVNULL)
    open(os.path.join(out, "plot.app"), "w").write("Plot\n/usr/bin/deskplotcs\nsheet\n")
    rig = deskrig.Desk("deskcs", [(os.path.join(out, "DESKPLCS"), "/usr/bin/deskplotcs")],
                       apps=[(os.path.join(out, "plot.app"), "plot")], shots=sys.argv[1] if len(sys.argv) > 1 else None)
    check("the files are on the machine", not rig.failed, rig.failed)
    rig.startx("1 1 1 1")
    s = rig.s

    def picture(title):                 # what is on the screen where the picture stands, a pen for each pixel
        x, y = rig.win(title)[0] + 2, rig.top(title) + 4
        ram = s.screen_ram()
        px = []
        for j in range(y, y + LINES):
            row = []
            for i in range(COLS):
                b = ram[(j >> 3) * 80 + (j & 7) * 2048 + x + i]
                row += [(b >> (7 - k) & 1) | (b >> (3 - k) & 1) << 1 for k in range(4)]
            px.append(row)
        return px

    def differ(a, b):
        return sum(p != q for r, t in zip(a, b) for p, q in zip(r, t))

    def drawn(title, px, n=60):         # the pointer out of the way
        rig.point(300, 190)
        return rig.wait(lambda: rig.shown(title) and differ(picture(title), px) == 0, n)

    rig.start("Plot")
    check("a window with a picture: every dot of it", rig.wait(lambda: rig.shown("Parabola"), 80) and drawn("Parabola", drawing(0)),
          lambda: (rig.windows(), rig.win("Parabola") and differ(picture("Parabola"), drawing(0))))
    rig.shot("parabola")
    rig.push("Parabola", "Next")
    check("Next: another drawing, another title", rig.wait(lambda: rig.shown("Waves"), 60) and drawn("Waves", drawing(1)),
          lambda: (rig.win("Waves"), rig.win("Parabola")))
    rig.shot("waves")
    rig.push("Waves", "Next")
    check("and one of boxes", rig.wait(lambda: rig.shown("Boxes"), 60) and drawn("Boxes", drawing(2)),
          lambda: rig.win("Boxes") and differ(picture("Boxes"), drawing(2)))
    rig.shot("boxes")

    # the styled grid: a drag, the right button
    def cell(row, col):                 # the middle of a cell of the grid, in pixels
        c = [c for c in rig.controls("Boxes") if c[0] == 5][0]
        return (rig.win("Boxes")[0] + c[2] + col) * 4 + 2, rig.top("Boxes") + c[3] + row * 7 + 3

    def look(row, col):                 # its seven lines on the screen
        x, y = cell(row, col)
        ram = s.screen_ram()
        return [ram[(j >> 3) * 80 + (j & 7) * 2048 + x // 4] for j in range(y - 3, y + 4)]

    before = [look(1, c) for c in range(12)]
    rig.point(*cell(1, 2))
    rig.button(1)
    rig.point(*cell(1, 8))
    s.frames(60)
    rig.button(0)
    rig.point(300, 190)
    s.frames(100)
    after = [look(1, c) for c in range(12)]
    check("a drag over the grid: the cells it passed look different, the others as before",
          [c for c in range(12) if before[c] != after[c]] == list(range(2, 9)), lambda: (before, after))
    rig.point(*cell(0, 5))
    rig.button(1, 2)
    rig.button(0)
    check("the right button on the grid", rig.wait(lambda: rig.text("Boxes")[2].startswith("right at 0,5"), 40),
          lambda: rig.text("Boxes"))
    s.press(ord("a"))
    check("a key", rig.wait(lambda: rig.text("Boxes")[2].startswith("key 97   "), 40), lambda: rig.text("Boxes"))
    rig.shot("grid")

    # the dialogs
    rig.push("Boxes", "Name")
    check("Dialog.Input: its window over the program's", rig.wait(lambda: rig.shown("Name"), 60), lambda: rig.windows())
    rig.shot("input")
    s.type("\x7f" * 8, 5)
    s.type("Five bars\n", 5)
    check("RETURN: the window is gone, the title is what was typed",
          rig.wait(lambda: rig.shown("Five bars") and not rig.win("Name"), 60), lambda: [w[:2] for w in rig.windows()])
    rig.push("Five bars", "Name")
    rig.wait(lambda: rig.shown("Name"), 60)
    rig.push("Name", "Cancel")
    check("Cancel: the title stays", rig.wait(lambda: rig.shown("Five bars") and not rig.win("Name"), 60),
          lambda: [w[:2] for w in rig.windows()])
    grid = lambda: rig.text("Five bars")[2]
    for how, want in (("No", 1), ("x", -1), ("ESC", -1), ("Yes", 0)):
        rig.push("Five bars", "Clear")
        rig.wait(lambda: rig.shown("Clear"), 60)
        if how == "No":
            rig.shot("question")
        if how == "x":
            rig.close("Clear")
        elif how == "ESC":
            s.press(0x1B)
        else:
            rig.push("Clear", how)
        check("Dialog.Show, %s: %d" % (how, want),
              rig.wait(lambda: not rig.win("Clear") and grid().startswith("answer %d " % want), 60),
              lambda: (grid(), [w[:2] for w in rig.windows()]))
        if how == "ESC":
            check("the drawing is still there", drawn("Five bars", drawing(2)))
    empty = Pic()
    empty.dot(80, 30, 3)
    check("Yes: it is cleared, but for one dot", drawn("Five bars", empty.px))
    rig.close("Five bars")
    check("closed: the program ends", rig.wait(lambda: not rig.data("deskplot"), 60) and not rig.win("Five bars"),
          lambda: rig.windows())
    print("deskcs: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
