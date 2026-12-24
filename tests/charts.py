#!/usr/bin/env python3
"""Test the charts of Spreadsheet (sdk/desk/chart.h, xlsx.cpp; plan item 207).

    python3 tests/charts.py [SHOTS]     (or: make test-charts; the 1MB emulator)

On the desktop: a table typed, a chart of each kind made from the menu, and what is on the screen measured: the
columns' heights and the bars' lengths against the numbers, where the lines pass, the pens of the pie at places
in the middle of each slice. Then moved with the mouse and with the arrows, made larger by its corner, the sheet
scrolled under it, a cell changed, cells chosen with the button held and with SHIFT, other cells typed for it,
saved as .xlsx and opened again, in the three modes, and taken away. The workbook's parts are read with Python,
and by LibreOffice if there is one (tests/xlsx.py does the cells).
"""
import io, math, os, re, shutil, subprocess, sys, zipfile
from xml.dom import minidom

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deskrig
BUILD = os.path.join(ROOT, "build", "charts")
bad = 0
T, P, M = "Spreadsheet", "deskcalc", "DESKCALC"
ROWS = [["", "North", "South", "East"], ["Jan", 120, 80, 45], ["Feb", 150, 95, 60], ["Mar", 90, 130, 75], ["Apr", 180, 110, 20], ["May", 210, 60, 88]]
KIND = {"Columns": 1, "Bars": 2, "Lines": 3, "Pie": 4}


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def pens(s):                            # the screen as pens, a row of them a line
    mode, ram, out = s.cpc.mode, s.screen_ram(), []
    for y in range(200):
        row = ram[(y & 7) * 2048 + (y >> 3) * 80:][:80]
        if mode == 1:
            out.append([(b >> 7 - k & 1) | (b >> 3 - k & 1) << 1 for b in row for k in range(4)])
        elif mode == 2:
            out.append([b >> 7 - k & 1 for b in row for k in range(8)])
        else:
            out.append([(b >> 7 - k & 1) | (b >> 3 - k & 1) << 1 | (b >> 5 - k & 1) << 2 | (b >> 1 - k & 1) << 3 for b in row for k in range(2)])
    return out


def main():
    shutil.rmtree(BUILD, ignore_errors=True)
    os.makedirs(BUILD)
    rig = deskrig.Desk("charts", [("build/desk/DESKCALC", "/usr/bin/deskcalc"), ("build/desk/XLSX", "/usr/bin/xlsx"), ("build/desk/DESKOPEN", "/usr/bin/deskopen")],
                       apps=[("sdk/desk/calc.app", "calc")], shots=next(iter(sys.argv[1:]), None))
    s = rig.s
    check("installed: the desktop, Spreadsheet", not rig.failed, rig.failed)
    rig.startx("1 0 2 1")
    check("Spreadsheet from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle(P)
    rig.brim(P, M)

    def charts():                       # kind, cells, place, size of each that there is
        b, out = rig.var(P, M, "g_c", 23 * 3), []
        for k in range(3):
            c = b[k * 23:][:23]
            if c[0]:
                out.append((c[0], "%s%d:%s%d" % (chr(65 + c[2]), c[1] + 1, chr(65 + c[4]), c[3] + 1), c[5], c[6], c[7], c[8]))
        return out

    def glass(k=0):                     # what shows of chart k: its pens
        c = [c for c in rig.controls(T) if c[0] == 8][k]
        w, u = rig.win(T), {0: 4, 1: 4, 2: 8}[s.cpc.mode]
        x, y = (w[0] + c[2]) * u, rig.top(T) + c[3]
        rig.point(2, 190)
        s.frames(4)
        return [r[x:x + c[4] * u] for r in pens(s)[y:y + charts()[k][5] * 7]]

    def cell(r, c):
        rig.cell(T, 2 + r, 3 + 9 * c + 4)
        rig.idle(P)

    def put(r, c, v):
        cell(r, c)
        s.type("%s\t" % v)
        rig.idle(P)

    for r, row in enumerate(ROWS):
        cell(r, 0)
        for v in row:
            s.type("%s\t" % v)
            rig.idle(P)
    want = [ROWS[r][1 + k] for k in range(3) for r in range(1, 6)]

    def frame(g):                       # the plot's box: the axis' line down, the line across at 0
        w, h = len(g[0]), len(g)
        x = max(range(4, w - 4), key=lambda x: sum(g[y][x] == 1 for y in range(9, h - 8)) - x / 1000)
        y = max(range(9, h - 8), key=lambda y: sum(g[y][k] == 1 for k in range(x, w - 4)) + y / 1000)
        return x, y

    def heights(g):                     # of the columns with the pens 2, 3 and 1 inside: from the line at 0
        x0, y0 = frame(g)
        out = {2: [], 3: [], 1: []}
        x = x0 + 1
        while x < len(g[0]) - 4:
            p = g[y0 - 2][x + 1] if g[y0 - 2][x] == 1 else None
            if p is None:
                x += 1
                continue
            top = y0
            while g[top - 1][x + 1] == p or g[top - 1][x + 1] == 1:
                top -= 1
            out[p].append(y0 - top)
            while g[y0 - 2][x + 1] == p:
                x += 1
            x += 2
        return out

    def scale(got, vals):               # one scale fits them all, to a line
        k = sum(got) / sum(vals)
        return len(got) == len(vals) and all(abs(a - v * k) <= 1.6 for a, v in zip(got, vals))

    # ---- made from the menu
    cell(2, 1)
    rig.menu(T, 2, 0)
    rig.idle(P)
    check("Chart, Columns with a cell of the table chosen: all of the table", charts() == [(1, "A1:D6", 27, 6, 36, 10)] and rig.text(T)[0].split() == ["Ch", "A1:D6"],
          lambda: (charts(), rig.text(T)[0]))
    rig.shot("columns")
    g = glass()
    h = heights(g)
    check("the columns are as high as the numbers", scale(h[2] + h[3] + h[1], want), h)
    rig.menu(T, 2, 1)
    rig.idle(P)
    rig.shot("bars")
    g = glass()
    x0, _ = frame(g)
    long = {2: [], 3: [], 1: []}
    for y in range(11, len(g) - 13):
        p = g[y][x0 + 1]
        if p in long and (y == 11 or g[y - 1][x0 + 1] != p):
            x = x0 + 1
            while g[y][x] == p:
                x += 1
            long[p].append(x - x0)
    check("Bars: as long as the numbers", charts()[0][0] == 2 and scale(long[2] + long[3] + long[1], want), long)
    rig.menu(T, 2, 2)
    rig.idle(P)
    rig.shot("lines")
    g = glass()
    x0, y0 = frame(g)
    room, ok, seen = len(g[0]) - 5 - x0 - 2, 0, []
    k = (y0 - 11) / 250
    for r in range(5):
        x = x0 + 1 + int(room * (r + .5) / 5) + 1
        for c, p in ((1, 2), (2, 3), (3, 1)):
            y = y0 - ROWS[1 + r][c] * k
            near = any(g[int(y) + d][x + e] == p for d in (-1, 0, 1, 2) for e in (-1, 0, 1))
            ok += near
            seen.append((r, c, near))
    check("Lines: they pass where the numbers are", charts()[0][0] == 3 and ok == 15, seen)
    rig.menu(T, 2, 3)
    rig.idle(P)
    rig.shot("pie")

    def pie(g, vals, tiles, wide=1.0):  # the pens in the middle of each slice
        rows = [y for y in range(11, len(g) - 3) if any(v for v in g[y][6:len(g[0]) // 2])]
        cols = [x for x in range(4, len(g[0]) * 6 // 10) if sum(g[y][x] != 0 for y in rows) > 1]
        r, cy = (rows[-1] - rows[0] + 1) / 2, (rows[0] + rows[-1] + 1) / 2
        cx = cols[0] + r * wide
        at, out = 0, []
        for v, want in zip(vals, tiles):
            a = (at + v / 2) / sum(vals) * 2 * math.pi
            at += v
            x, y = cx + math.sin(a) * r * .6 * wide, cy - math.cos(a) * r * .6
            out.append(({g[int(y) + d][int(x) + e] for d in (-1, 0, 1) for e in (-1, 0, 1)}, want))
        return all(a == b for a, b in out), out
    ok, show = pie(glass(), [ROWS[r][1] for r in range(1, 6)], [{2}, {3}, {1}, {2, 0}, {3, 0}])
    check("Pie: a slice for each number of the first column", charts()[0][0] == 4 and ok, show)
    txt = [s for s in rig.text(T)]

    # ---- moved, another size
    rig.menu(T, 2, 0)
    rig.idle(P)
    first = glass()

    def drag(k, dx, dy, corner=False):  # chart k by dx letters and dy rows, by its middle or by its corner
        c, w, q = charts()[k], rig.win(T), rig.col()
        left, top = rig.var(P, M, "g_left"), rig.var(P, M, "g_top")
        col, row = (c[2] + c[4] - 1, c[3] + c[5] - 1) if corner else (c[2] + 8, c[3] + 4)
        x, y = (w[0] + 1 + 3 + col - left * 9) * q + 2, rig.top(T) + 14 + (2 + row - top) * 7 + 3
        rig.point(x, y)
        rig.button(1)
        rig.point(x + dx * q // 2, y + dy * 7 // 2)
        rig.point(x + dx * q, y + dy * 7)
        rig.button(0)
        s.frames(60)
        rig.idle(P)

    drag(0, -20, -3)
    check("the button held on it moves it", charts() == [(1, "A1:D6", 7, 3, 36, 10)], charts)
    rig.shot("moved")
    check("it is the same picture there", glass() == first)
    under = [r for r in rig.text(T)]
    check("the cells under it are as they were", under == txt or under[1:] == txt[1:], lambda: [a for a, b in zip(under, txt) if a != b])
    for k in (deskrig.RIGHT,) * 3 + (deskrig.DOWN,) * 2:
        s.press(k)
        rig.idle(P)
    check("the arrows move the one that is chosen", charts() == [(1, "A1:D6", 10, 5, 36, 10)], charts)
    drag(0, 6, 2, True)
    check("its corner: another size", charts() == [(1, "A1:D6", 10, 5, 42, 12)], charts)
    g = glass()
    h = heights(g)
    check("drawn for that size", len(g) == 84 and len(g[0]) == 168 and scale(h[2] + h[3] + h[1], want), h)
    rig.shot("larger")
    # ---- the sheet scrolls under it
    whole = glass()
    w, q = rig.win(T), rig.col()
    bar = [c for c in rig.controls(T) if c[0] == 6 or c[0] == 7][-1]
    for _ in range(7):
        rig.click((w[0] + bar[2]) * q + 3, rig.top(T) + bar[3] + bar[5] - 4)
        rig.idle(P)
    part = glass()
    c = [c for c in rig.controls(T) if c[0] == 8][0]
    top = rig.var(P, M, "g_top")
    check("the sheet scrolled by %d rows: the rest of it, at the top (its last row was under the window's edge)" % top, top == 7 and c[3] == 28 and part[:63] == whole[14:77],
          lambda: (top, c, ["".join(map(str, r)) for k in range(63) if part[k] != whole[14 + k] for r in (part[k], whole[14 + k])]))
    rig.shot("scrolled")
    for _ in range(7):
        rig.click((w[0] + bar[2]) * q + 3, rig.top(T) + bar[3] + 4)
        rig.idle(P)
    check("and back: all of it", rig.var(P, M, "g_top") == 0 and glass() == whole)
    # ---- a cell changed, other cells
    drag(0, 0, -1)                      # (its corner has to be seen)
    drag(0, -6, -2, True)
    drag(0, 17, 2)
    check("smaller again, beside the cells", charts() == [(1, "A1:D6", 27, 6, 36, 10)], charts)
    put(5, 1, 30)
    want[4] = 30
    h = heights(glass())
    check("a cell changed: the column too", scale(h[2] + h[3] + h[1], want), h)
    rig.shot("changed")
    put(0, 6, "=B2*2")
    for _ in range(8):                  # (the sheet went a column further)
        s.press(deskrig.LEFT)
    rig.idle(P)
    was = glass()
    put(9, 0, 7)
    check("a cell that is not one of its: the same", glass() == was)
    x, y = charts()[0][2], charts()[0][3]
    rig.cell(T, 2 + y + 3, 3 + x + 9)
    rig.idle(P)
    s.type("a1:b6\r")
    rig.idle(P)
    h = heights(glass())
    check("cells typed for it: A1:B6", charts()[0][1] == "A1:B6" and not h[3] and scale(h[2], want[:5]), lambda: (charts(), h))
    rig.shot("one")
    s.type("nonsense\r")
    rig.idle(P)
    check("what is no such text: said, and as before", charts()[0][1] == "A1:B6" and "A1:C6" in rig.label(T, 2), lambda: [rig.label(T, k) for k in range(3)])
    # ---- cells chosen by the button held: a second chart
    w, q = rig.win(T), rig.col()
    place = lambda r, c: ((w[0] + 1 + 3 + 9 * c + 4) * q, rig.top(T) + 14 + (2 + r) * 7 + 3)
    rig.point(*place(1, 0))
    rig.button(1)
    rig.point(*place(3, 2))
    rig.button(0)
    s.frames(40)
    rig.idle(P)
    check("the button held over cells chooses them", (rig.var(P, M, "g_row"), rig.var(P, M, "g_col"), rig.var(P, M, "g_r2"), rig.var(P, M, "g_c2")) == (1, 0, 3, 2) and rig.text(T)[0].split() == ["A2", "Jan"],
          lambda: ([rig.var(P, M, n) for n in ("g_row", "g_col", "g_r2", "g_c2")], rig.text(T)[0]))
    rig.shot("chosen")
    rig.cell(T, 3, 7)
    rig.idle(P)
    for code in (0x09, 0x09, 0x0A, 0x0A):   # (the keys themselves: right, down)
        s.cpc.key_down(0x0E)
        s.frames(6)
        s.cpc.key_down(code)
        s.frames(4)
        s.cpc.key_up(code)
        s.frames(6)
        s.cpc.key_up(0x0E)
        rig.idle(P)
    check("SHIFT and the arrows, too", (rig.var(P, M, "g_row"), rig.var(P, M, "g_col"), rig.var(P, M, "g_r2"), rig.var(P, M, "g_c2")) == (1, 0, 3, 2),
          lambda: [rig.var(P, M, n) for n in ("g_row", "g_col", "g_r2", "g_c2")])
    rig.menu(T, 2, 2)
    rig.idle(P)
    check("a chart of those", len(charts()) == 2 and charts()[1][:2] == (3, "A2:C4"), charts)
    rig.shot("two")
    # ---- saved, and opened again
    was = charts()
    rig.menu(T, 0, 2)
    rig.dialog("charts.xlsx")
    rig.wait(lambda: rig.label(T, 2).startswith("Saved"), 300)
    rig.idle(P)
    check("saved", rig.label(T, 2).startswith("Saved"), lambda: rig.label(T, 2))
    rig.menu(T, 0, 0)
    rig.idle(P)
    check("New: no charts, no cells", charts() == [] and not "".join(rig.text(T)[2:]).replace(" ", "").strip("0123456789"), lambda: (charts(), rig.text(T)[:6]))
    rig.menu(T, 0, 1)
    rig.dialog("charts.xlsx")
    rig.wait(lambda: rig.label(T, 2).startswith("Opened"), 300)
    rig.idle(P)
    check("opened: the charts are where they were", charts() == was, lambda: (charts(), was, rig.label(T, 2)))
    rig.shot("opened")
    # ---- the other modes
    x, y, ww = rig.win(T)[:3]
    rig.click((x + ww - 5) * rig.col(), y + 4, 200)
    k = rig.col()
    rig.click((320 // k - 15 + 2 + 1) * k, 194, 400)
    rig.idle(P)
    check("on a desktop in Mode 0", s.cpc.mode == 0 and charts() == was, lambda: (s.cpc.mode, charts()))
    rig.shot("mode0")
    x, y, ww = rig.win(T)[:3]
    rig.click((x + ww - 5) * rig.col(), y + 4, 200)
    k = rig.col()
    rig.click((320 // k - 15 + 4 + 1) * k, 194, 400)
    rig.idle(P)
    check("and in Mode 2", s.cpc.mode == 2 and charts() == was, lambda: (s.cpc.mode, charts()))
    rig.shot("mode2")
    # ---- away with it
    c = charts()[0]
    rig.cell(T, 2 + c[3] + 9, 3 + c[2] + 3)     # (its last row: the other one lies over the rest)
    rig.idle(P)
    s.type("\x7f")
    rig.idle(P)
    check("DEL: the one that was clicked on is gone", charts() == was[1:], charts)
    rig.menu(T, 2, 3)
    rig.idle(P)
    check("a new one in its place", len(charts()) == 2, charts)
    rig.shot("last")
    left = rig.margin(P, M, 41)
    check("its stack never came near its data: %d bytes untouched" % left, left > 100)
    # ---- the workbook, on the PC
    rig.shell("clear", 100)             # (logged in there: another disc is mounted from it)
    s.fkey(2)
    s.frames(100)
    subprocess.run(["iDSK", "out.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    rig.cctest.swap(s, os.path.join(BUILD, "out.dsk"))
    rig.shell("cp charts.xlsx /media/fd0/got.bin", 900)
    rig.shell("umount /media/fd0", 300)
    open(os.path.join(BUILD, "got.dsk"), "wb").write(s.cpc.disc_image())
    subprocess.run(["iDSK", "got.dsk", "-g", "GOT.BIN"], cwd=BUILD, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    try:
        b = open(os.path.join(BUILD, "GOT.BIN"), "rb").read()
        b = b[:b.rindex(b"PK\5\6") + 22]
        z = zipfile.ZipFile(io.BytesIO(b))
        parts = {n: z.read(n).decode() for n in z.namelist()}
        for p in parts.values():
            minidom.parseString(p)
        c1 = parts["xl/charts/chart1.xml"]
        check("the workbook: its parts are XML, two charts with the cells", "xl/charts/chart2.xml" in parts and "<c:f>Sheet1!$B$2:$B$6</c:f>" in c1
              and "barChart" in c1 and "lineChart" in parts["xl/charts/chart2.xml"], list(parts))
        open(os.path.join(BUILD, "charts.xlsx"), "wb").write(b)
    except Exception as e:
        check("the workbook can be read", False, repr(e))
    if shutil.which("soffice") and os.path.exists(os.path.join(BUILD, "charts.xlsx")):
        subprocess.run(["soffice", "--headless", "--convert-to", "ods", "charts.xlsx"], cwd=BUILD, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=120)
        try:
            z = zipfile.ZipFile(os.path.join(BUILD, "charts.ods"))
            n = [x for x in z.namelist() if re.match(r"Object \d+/content.xml", x)]
            check("LibreOffice opens it with both charts", len(n) == 2 and "chart:bar" in z.read(n[0]).decode() + z.read(n[1]).decode(), n)
        except Exception as e:
            check("LibreOffice opens it with both charts", False, repr(e))
    print("charts: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
