#!/usr/bin/env python3
"""Test Paint, the desktop's program that draws (plan item 199).

    python3 tests/paint.py [SHOTS]       (or: make test-paint; the 1MB emulator)

First its routines alone (sdk/desk/paint.asm): tests/paint/blob.cpp runs them on a console, in the
three modes, against the same thing done a pixel at a time in C. Then the program, on desktops in
Mode 1, 0 and 2: the mouse draws with every tool, and after each the picture's own bytes (the store
in the desktop's bank) are read and compared with what this file works out for them, a pixel at a
time, and the part of the picture that the window shows with the bytes on the screen. The bars and
the hand move the part that shows; a file saved is an AMSDOS screen, byte for byte the picture, and
comes back when it is opened. When the mode of its desktop is changed in Settings, or the window
is sent to a desktop of another mode, Paint asks first: Cancel leaves the desktop and the
picture as they were, Clear changes the mode and empties it; with nothing drawn it does not ask.
The colours (plan item 200): scrview's screen in Mode 0 for the 2, 4 or 16 pens of the picture, by the
keys and the mouse, the picture in them on the whole screen, and that the desktop keeps its own.
SHOTS: a prefix for pictures of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "paint")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def symbols(prog):
    """the globals of a program in parts: where they are in its data"""
    out = {}
    for l in open(os.path.join(ROOT, "build", "desk", prog + ".map")):
        if l.startswith("g D:"):
            out[l.split()[2]] = int(l[4:8], 16)
    return out


def source_table(name):
    """a table of bytes of paint.cpp, a list of rows"""
    src = open(os.path.join(ROOT, "sdk", "desk", "paint.cpp"), encoding="utf-8").read()
    body = re.sub(r"//[^\n]*", "", src[src.index(name):].split("= {", 1)[1].split("};", 1)[0])
    return [[int(v, 0) for v in r.split(",") if v.strip()] for r in re.findall(r"\{([^{}]*)\}", body)]


def source_first(name):
    """a table of the colours' names in scr.h, as numbers (gfx.h's)"""
    src = open(os.path.join(ROOT, "sdk", "desk", "scr.h"), encoding="utf-8").read()
    gfx = open(os.path.join(ROOT, "sdk", "include", "gfx.h"), encoding="utf-8").read()
    names = re.findall(r"GFX_\w+", gfx[gfx.index("GFX_BLACK, GFX_BLUE"):gfx.index("GFX_BRIGHT_WHITE\n")]) + ["GFX_BRIGHT_WHITE"]
    return [names.index(n) for n in re.findall(r"GFX_\w+", src[src.index(name):].split("};", 1)[0])]


class Rig:
    """a machine with the desktop and Paint on it"""
    CX, CY, TOP = 10, 1, 19             # the picture's place in the window, under the title and the menus

    def __init__(self, shots=None):
        import cpctest
        import cc as cctest
        self.shots, self.cctest = shots, cctest
        os.makedirs(BUILD, exist_ok=True)
        for prog in ("blob", "sums"):
            subprocess.run([sys.executable, "tools/lcc.py", "tests/paint/%s.cpp" % prog, "-o", os.path.join(BUILD, prog.upper()),
                            "-I", "build/desk", "--pages", "24" if prog == "blob" else "8", "--no-map"], cwd=ROOT, check=True,
                           stdout=subprocess.DEVNULL)
        src = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX", "DESKPNT": "desk/DESKPNT", "SCRVIEW": "desk/SCRVIEW",
               "DESKSET": "desk/DESKSET", "DESKOPEN": "desk/DESKOPEN", "DESKHI": "desk/DESKHI", "DESKFILE": "desk/DESKFILE",
               "DESK.1": "desk/DESK.1"}
        for name, path in src.items():
            shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
        for name, app in (("PAINT.APP", "paint.app"), ("SET.APP", "apps/settings")):
            b = open(os.path.join(ROOT, "sdk", "desk", app), "rb").read()
            open(os.path.join(BUILD, name), "wb").write(b + b"\x1a" * (-len(b) % 128))
        dsk, dsk2 = os.path.join(BUILD, "pt.dsk"), os.path.join(BUILD, "pt2.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
        if os.path.exists(dsk2):
            os.remove(dsk2)
        subprocess.run(["iDSK", "pt2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        for disc, files in (("pt.dsk", ("DESKMOD", "DESK", "STARTX")),
                            ("pt2.dsk", ("DESK.1", "DESKPNT", "SCRVIEW", "DESKSET", "DESKOPEN", "DESKHI", "DESKFILE", "BLOB",
                                         "SUMS", "PAINT.APP", "SET.APP"))):
            for f in files:
                subprocess.run(["iDSK", disc, "-i", f, "-t", "0" if f.endswith(".APP") else "2"], cwd=BUILD, check=True,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        if min(cpctest.disc_free(d)[0] for d in (dsk, dsk2)) < 0:
            sys.exit("FAIL: a test disc is full")
        self.s = s = cctest.login(dsk)
        self.sym = s.sym
        failed = []
        for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                               "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                               "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                               "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx", "disc2",
                               "cp /media/fd0/desk.1 /usr/bin/desk.1", "cp /media/fd0/deskpnt /usr/bin/deskpaint",
                               "cp /media/fd0/deskset /usr/bin/desksettings", "cp /media/fd0/deskopen /usr/bin/deskopen",
                               "cp /media/fd0/deskhi /usr/bin/deskhello", "cp /media/fd0/deskfile /usr/bin/deskfiles",
                               "cp /media/fd0/blob /tmp/blob; cp /media/fd0/sums /tmp/sums", "chmod 755 /tmp/blob /tmp/sums",
                               "cp /media/fd0/paint.app /usr/share/desk/apps/paint",
                               "cp /media/fd0/set.app /usr/share/desk/apps/settings",
                               "chmod 755 /usr/bin/desk /usr/bin/desk.1 /usr/bin/startx", "cp /media/fd0/scrview /usr/bin/scrview", "chmod 755 /usr/bin/deskpaint /usr/bin/scrview",
                               "chmod 755 /usr/bin/desksettings /usr/bin/deskopen", "chmod 755 /usr/bin/deskhello /usr/bin/deskfiles"]):
            if c == "disc2":
                cctest.swap(s, dsk2)
            elif not cctest.until(s, c, "i%d" % i) and i >= 3:
                failed.append(c)
        self.failed = failed
        self.dsyms, self.psyms, self.vsyms = symbols("DESK"), symbols("DESKPNT"), symbols("SCRVIEW")

    def until(self, cmd, mark, frames=3000):
        return self.cctest.until(self.s, cmd, mark, frames)

    def startx(self, modes):
        s = self.s
        self.until("echo mode %s > /root/.deskrc" % modes, "rc")
        s.line("startx", settle=0)
        want = int(modes.split()[0])
        for _ in range(160):
            s.frames(25)
            if s.cpc.mode == want and self.data("desk"):
                break
        s.frames(300)

    # ---- the programs' memory
    def running(self, name):            # its processes, the oldest first: pid, where its data is
        out = []
        for k in range(24):
            e = self.s.cpc.read_ram(self.sym["PROCTAB"] + 64 * k, 64)
            if e[0] not in (0, 5) and e[52:60].split(b"\0")[0] == name.encode()[:8]:
                out.append((e[1], 0x8000 + e[12] * 256 + 56))
        return sorted(out)

    def data(self, name):               # where a program's data is, None: it does not run
        p = self.running(name)
        return p[0][1] if p else None

    def desk(self, name):
        return self.s.word(self.data("desk") + self.dsyms[name])

    def var(self, name, n=None):        # Paint's
        at = self.data("deskpaint") + self.psyms[name]
        if n:
            return self.s.cpc.read_ram(at, n)
        v = self.s.word(at)
        return v - 65536 if v > 32767 else v

    def win(self, title="Paint"):       # x, y, w, h of the desktop's window of that title, and its desktop
        for i in range(12):
            e = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)
            if e[0] and bytes(e[18:44]).split(b"\0")[0].decode("latin-1").startswith(title):
                v = [e[k] | e[k + 1] << 8 for k in (10, 12, 14, 16)]
                return tuple(x - 65536 if x > 32767 else x for x in v) + (e[498],)
        return None

    def store(self, name="s_cv", lines=200):    # a picture's bytes, from the desktop's bank
        import keep
        st = self.var(name, 4)
        p = keep.bank_ptr(self.s, st[0])
        at = (st[1] | st[2] << 8) - 0x4000
        return bytes(p[at:at + st[3] * lines])

    # ---- the mouse and the keys
    def mouse(self, dx, dy, btn=None):
        s, sym = self.s, self.sym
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

    def where(self):
        return self.desk("px"), self.desk("py")

    def point(self, x, y):              # (pixels of Mode 1, in every mode)
        for _ in range(20):
            p = self.where()
            if p == (x, y):
                return
            self.mouse(x - p[0], p[1] - y)
            last = p
            for _ in range(60):
                self.s.frames(4)
                q = self.where()
                if q != p and q == last:
                    break
                last = q

    def button(self, down):
        self.mouse(0, 0, 1 if down else 0)
        for _ in range(40):
            self.s.frames(2)
            if self.desk("g_mb") & 1 == (1 if down else 0):
                break
            self.s.cpc.write_ram(self.sym["MOUSE_EVT"], b"\x01")
        for _ in range(0 if down else 100):     # let go: until the program it was held over knows
            if self.desk("g_gw") == 65535:
                break
            self.s.frames(1)
        self.s.frames(4)

    def click(self, x, y, settle=60):
        self.point(x, y)
        self.button(1)
        self.button(0)
        self.s.frames(settle)

    def wait(self, test, n=80, step=25):
        for _ in range(n):
            if test():
                return True
            self.s.frames(step)
        return test()

    def idle(self, n=1500):             # until Paint has nothing to do: it sleeps, and goes on sleeping
        still = 0
        for _ in range(n):
            self.s.frames(2)
            busy = False
            for k in range(24):
                e = self.s.cpc.read_ram(self.sym["PROCTAB"] + 64 * k, 64)
                busy = busy or e[0] in (1, 2) and e[52:60] in (b"deskpain", b"desk\0\0\0\0")
            still = 0 if busy else still + 1
            if still == 12:
                return

    def seen(self, *places):            # the colours (0-26) at some of Mode 1's pixels, as the emulator draws them
        self.s.frames(3)
        img = self.s.cpc.image(full_framebuffer=True).convert("RGB")
        level = lambda v: 0 if v < 64 else 1 if v < 192 else 2
        at = lambda x, y: (lambda c: 9 * level(c[1]) + 3 * level(c[0]) + level(c[2]))(img.getpixel((x, y)))
        w, h = img.size                 # (the start button, orange, at the lower left, says where the screen is)
        y1 = max(y for y in range(h) if sum(1 for x in range(0, w, 2) if at(x, y) == 15) > 30)
        xs = [x for x in range(w) if at(x, y1) == 15]
        wide = (xs[-1] + 1 - xs[0]) / (72.0 if self.s.cpc.mode == 0 else 36.0)
        self.corner = xs[0], y1 - 199, wide
        return [at(int(xs[0] + (x + 0.5) * wide), y1 - 199 + y) for x, y in places]

    def glass(self, *places):           # the same without the desktop (seen has found the screen's corner)
        self.s.frames(3)
        img = self.s.cpc.image(full_framebuffer=True).convert("RGB")
        level = lambda v: 0 if v < 64 else 1 if v < 192 else 2
        x0, y0, wide = self.corner
        rgb = [img.getpixel((int(x0 + (x + 0.5) * wide), y0 + y)) for x, y in places]
        return [9 * level(g) + 3 * level(r) + level(b) for r, g, b in rgb]

    def still(self, n=50):              # until nothing on the screen changes for a second
        a, k = None, 0
        while k < n:
            self.s.frames(5)
            b = bytes(self.s.screen_ram())
            k = k + 5 if a == b else 0
            a = b

    def shot(self, name):
        if self.shots:
            self.s.cpc.screenshot("%s.%s.png" % (self.shots, name), scale=2, aspect=True)

    # ---- Paint
    def mode(self):
        return self.var("g_mode")

    def px(self, x):                    # the pointer's x over the picture's pixel x
        m, wx = self.mode(), self.win()[0] + self.CX
        fx = self.var("g_fx") * (8 if m == 2 else 4)
        return wx * 8 + (x - fx) * 2 if m == 0 else wx * 4 + (x - fx if m == 1 else (x - fx) // 2)

    def py(self, y):
        return self.win()[1] + self.TOP + self.CY + y - self.var("g_fy")

    def draw(self, *places):            # the button down at the first, let go at the last
        self.point(self.px(places[0][0]), self.py(places[0][1]))
        self.button(1)
        for x, y in places[1:]:
            self.point(self.px(x), self.py(y))
            self.s.frames(10)
        self.button(0)
        self.idle()

    def panel(self, x, y, settle=40):   # a click on the panel, x in its 32 pixels
        wx, wy = self.win()[:2]
        self.click((wx + 1) * 8 + 2 * x if self.mode() == 0 else (wx + 1) * 4 + x, wy + self.TOP + self.CY + y, settle)

    def tool(self, k):
        self.panel(1 + k % 3 * 10 + 5, k // 3 * 10 + 5)

    def colour(self, p):
        m = self.mode()
        w, h = (16 if m == 2 else 8), (8 if m else 6)
        self.panel(p % 4 * w + 4, 74 + p // 4 * h + 3, 100)

    def pattern(self, k):
        y = 74 + (8 if self.mode() else 24) + 3
        self.panel(k % 4 * 8 + 4, y + k // 4 * 9 + 4, 60)

    def size(self, k):
        self.panel(k * 8 + 4, 56)

    def menu(self, title, item):        # a menu of Paint's, an item of it (counted from 0)
        k = 8 if self.s.cpc.mode == 0 else 4
        wx, wy = self.win()[:2]
        self.click((wx + 2 + sum(len(t) + 2 for t in ("File", "Edit", "Image")[:title])) * k, wy + 14, 50)
        for i in range(12):
            e = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)
            if e[0] == 4:
                self.click((e[10] + 3) * k, e[12] + 2 + 10 * item + 4, 60)
                return True
        return False

    def says(self):                     # the status line
        for i in range(12):
            e = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)
            if e[0] and bytes(e[18:23]) == b"Paint" and e[2] > 5:
                return bytes(e[44 + 11:44 + 11 + 34]).split(b"\0")[0].decode("latin-1")

    def asked(self):                    # a question of Paint's: its window's place and what it says, None: none is
        for i in range(12):             # asked. (Its first two controls are labels, then its buttons)
            e = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)
            if e[0] == 3 and bytes(e[18:24]) == b"Paint\0" and e[2] < 6 and e[14] == 36:
                ctl = [e[44 + 45 * k:44 + 45 * k + 45] for k in range(e[2])]
                return e[10], e[12], [(bytes(c[11:]).split(b"\0")[0].decode("latin-1"), c[2], c[3]) for c in ctl]
        return None

    def answer(self, text):             # a click on the button of that text
        x, y, ctl = self.asked()
        k = 8 if self.s.cpc.mode == 0 else 4
        for t, cx, cy in ctl[2:]:
            if t == text:
                self.click((x + cx + 2) * k, y + 10 + cy + 5, 100)
                return True
        return False


PATS = source_table("const char g_pats[NPAT][8]")
DOTS = source_table("const char g_dot[4][9]")
RAD = (0, 1, 2, 4)
SELECT, HAND, PICK, PENCIL, BRUSH, SPRAY, ERASER, FILL, TEXT, LINE, BOX, ELL, UNDO, FBOX, FELL = range(15)


class Pic:
    """what the picture must be, worked out here: a pen for each pixel"""
    def __init__(self, mode):
        self.mode, self.w = mode, (160, 320, 640)[mode]
        self.p = [[0] * self.w for _ in range(200)]
        self.fg, self.bg, self.pat, self.size = 1, 0, 0, 0
        self.solid = None               # what set() draws with: None the pattern, or a pen

    @staticmethod
    def pens(mode, data, bpl=80):       # screen bytes -> rows of pens
        ppb = 2 << mode
        def pen(b, k):
            if mode == 2:
                return b >> (7 - k) & 1
            if mode == 1:
                return (b >> (7 - k) & 1) | (b >> (3 - k) & 1) << 1
            return (b >> (7 - k) & 1) | (b >> (3 - k) & 1) << 1 | (b >> (5 - k) & 1) << 2 | (b >> (1 - k) & 1) << 3
        table = [[pen(b, k) for k in range(ppb)] for b in range(256)]
        return [[v for b in data[y * bpl:(y + 1) * bpl] for v in table[b]] for y in range(len(data) // bpl)]

    def copy(self):
        q = Pic(self.mode)
        q.__dict__.update(self.__dict__)
        q.p = [r[:] for r in self.p]
        return q

    def set(self, x, y):
        if 0 <= x < self.w and 0 <= y < 200:
            self.p[y][x] = self.solid if self.solid is not None else \
                (self.fg if PATS[self.pat][y & 7] >> (7 - (x & 7)) & 1 else self.bg)

    def span(self, y, x0, x1):
        for x in range(x0, x1 + 1):
            self.set(x, y)

    def line(self, x0, y0, x1, y1):     # a pixel thick, in the front pen
        self.solid = self.fg
        dx, dy = abs(x1 - x0), abs(y1 - y0)
        sx, sy = 1 if x1 >= x0 else -1, 1 if y1 >= y0 else -1
        n, m = max(dx, dy), min(dx, dy)
        e, x, y = n >> 1, x0, y0
        for _ in range(n + 1):
            self.set(x, y)
            e -= m
            step = e < 0
            if step:
                e += n
            if dx >= dy:
                x += sx
                y += sy if step else 0
            else:
                y += sy
                x += sx if step else 0

    def dot(self, x, y):
        r = RAD[self.size]
        for k in range(-r, r + 1):
            h = DOTS[self.size][k + r]
            a, b = ((h + 1) >> 1, h >> 1) if self.mode == 0 else (h, h) if self.mode == 1 else (2 * h, 2 * h + 1)
            self.span(y + k, x - a, x + b)

    def stroke(self, *places):          # dots from place to place, as many as their size asks for
        self.dot(*places[0])
        for (x0, y0), (x1, y1) in zip(places, places[1:]):
            ax, ay = abs(x1 - x0), abs(y1 - y0)
            w = 2 * ax if self.mode == 0 else ax >> 1 if self.mode == 2 else ax
            n = max(w, ay) // (1, 1, 2, 3)[self.size] + 1
            for k in range(1, n + 1):
                fx, fy = (ax * k + (n >> 1)) // n, (ay * k + (n >> 1)) // n
                self.dot(x0 + (fx if x1 > x0 else -fx), y0 + (fy if y1 > y0 else -fy))

    def thick(self):
        ty = 2 * RAD[self.size] + 1
        return ((ty + 1) // 2 if self.mode == 0 else 2 * ty if self.mode == 2 and self.size else ty), ty

    def box(self, x0, y0, x1, y1, full):
        tx, ty = self.thick()
        self.solid = None if full else self.fg
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if full or y < y0 + ty or y > y1 - ty or x < x0 + tx or x > x1 - tx:
                    self.set(x, y)

    def ellipse(self, x0, y0, x1, y1, full):
        a, b, (tx, ty) = (x1 - x0) // 2, (y1 - y0) // 2, self.thick()
        cl, cr, ct, cb = (x0 + x1) // 2, (x0 + x1 + 1) // 2, (y0 + y1) // 2, (y0 + y1 + 1) // 2
        def half(a, b):                 # the widest x on each line that is in it, half a pixel over counts
            return [max(x for x in range(a + 1) if b * b * x * x + a * a * y * y <= a * a * b * b + b * b * a or x == 0)
                    for y in range(b + 1)]
        out, inn = half(a, b), half(a - tx, b - ty) if a >= tx and b >= ty else []
        self.solid = None if full else self.fg
        for k in range(b + 1):
            for y in (ct - k, cb + k):
                if full or k >= len(inn):
                    self.span(y, cl - out[k], cr + out[k])
                else:
                    i = min(inn[k], out[k] - 1, out[k + 1])     # (no way out between two lines)
                    self.span(y, cl - out[k], cl - i - 1)
                    self.span(y, cr + i + 1, cr + out[k])

    def fill(self, x, y):
        pen, todo, seen = self.p[y][x], [(x, y)], {(x, y)}
        while todo:
            x, y = todo.pop()
            for q in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
                if 0 <= q[0] < self.w and 0 <= q[1] < 200 and q not in seen and self.p[q[1]][q[0]] == pen:
                    seen.add(q)
                    todo.append(q)
        self.solid = None
        for x, y in seen:
            self.set(x, y)
        return len(seen)

    def text(self, font, x, y, t):
        self.solid, k = self.fg, self.size + 1
        for ch in t:
            for r in range(8):
                for c in range(8):
                    if font[ord(ch) * 8 + r] >> (7 - c) & 1:
                        for j in range(k):
                            self.span(y + r * k + j, x + c * k, x + c * k + k - 1)
            x += 8 * k


def differ(rig, pic):                   # the picture's bytes against what they must be
    got = Pic.pens(pic.mode, rig.store())
    d = [(x, y, got[y][x], pic.p[y][x]) for y in range(200) if got[y] != pic.p[y] for x in range(pic.w) if got[y][x] != pic.p[y][x]]
    return d


def shown(rig):                         # the part the window shows: the screen's bytes are the picture's
    rig.point(230, 197)
    rig.s.frames(60)
    ram, data, m = rig.s.screen_ram(), rig.store(), rig.mode()
    wx, wy = rig.win()[:2]
    k = 1 if m else 2
    fx, fy, vw, vh = (rig.var(n) for n in ("g_fx", "g_fy", "g_vw", "g_vh"))
    out = []
    for y in range(vh):
        sy = wy + rig.TOP + rig.CY + y
        at = (sy >> 3) * 80 + (sy & 7) * 0x800 + (wx + rig.CX) * k
        a, b = bytes(ram[at:at + vw * k]), data[(fy + y) * 80 + fx * k:(fy + y) * 80 + (fx + vw) * k]
        if a != b:
            out.append((y, a.hex(), b.hex()))
    return out


def tools(rig, pic, font):
    """every tool on the desktop the window is on, each checked"""
    m = pic.mode
    X = lambda x: x // 2 if m == 0 else x if m == 1 else 2 * x      # places as Mode 1 counts them
    P = lambda *places: [(X(x), y) for x, y in places]
    name = "Mode %d: " % m

    def is_as(what, extra=True):
        d = differ(rig, pic)
        check(name + what, not d and extra, lambda: (len(d), d[:6], extra))

    def pick(tool=None, colour=None, pat=None, size=None):
        if colour is not None:
            rig.colour(colour)
            pic.fg = colour
        if pat is not None:
            rig.pattern(pat)
            pic.pat = pat
        if size is not None:
            rig.size(size)
            pic.size = size
        if tool is not None:
            rig.tool(tool)

    c1, c2 = (2, 3) if m == 1 else (9, 6) if m == 0 else (1, 1)
    check(name + "a new picture: paper, 200 lines of %d pixels, pens %d" % (pic.w, rig.var("g_pens")),
          not differ(rig, pic) and rig.var("g_w") == pic.w and rig.var("g_pens") == (16, 4, 2)[m])
    way = P((10, 8), (40, 30), (12, 28), (60, 10))
    pick(PENCIL)
    rig.draw(*way)
    for a, b in zip(way, way[1:]):
        pic.line(*a, *b)
    is_as("the pencil, from place to place, a pixel thick")
    pick(BRUSH, c1, 0, 2)
    way = P((70, 10), (100, 30), (130, 12))
    rig.draw(*way)
    pic.solid = None
    pic.stroke(*way)
    is_as("the brush, a dot of five")
    pick(None, None, 4, 3)
    way = P((140, 12), (165, 30))
    rig.draw(*way)
    pic.stroke(*way)
    is_as("the brush of nine with a dither: half the front pen, half the back one")
    pick(LINE, None, None, 0)
    a, b = P((10, 60), (60, 38))
    rig.draw(a, (a[0] + X(20), a[1] - 20), b)
    pic.line(*a, *b)
    is_as("a line; what it showed while it was held is gone")
    pick(None, None, None, 1)
    a, b = P((60, 60), (10, 40))
    rig.draw(a, b)
    pic.solid = pic.fg
    pic.stroke(a, b)
    is_as("a thick line")
    pick(BOX)
    a, b = P((110, 60), (72, 38))
    rig.draw(a, b)
    pic.box(b[0], b[1], a[0], a[1], 0)
    is_as("a box, from its lower right corner")
    pick(FBOX, None, 6)
    a, b = P((116, 38), (150, 60))
    rig.draw(a, b)
    pic.box(*a, *b, 1)
    is_as("a filled box, a quarter dither")
    pick(ELL, None, None, 0)
    a, b = P((10, 66), (62, 100))
    rig.draw(a, P((90, 90))[0], b)
    pic.ellipse(*a, *b, 0)
    is_as("an ellipse")
    pick(None, None, None, 1)
    a, b = P((70, 66), (111, 101))
    rig.draw(a, b)
    pic.ellipse(*a, *b, 0)
    is_as("a thick ellipse, of an even width")
    pick(FELL, c2, 15)
    a, b = P((118, 66), (180, 101))
    rig.draw(a, b)
    pic.ellipse(*a, *b, 1)
    is_as("a filled ellipse, bricks")
    pick(FILL, None, 3)
    a = P((36, 84))[0]
    rig.draw(a)
    n = pic.fill(*a)
    is_as("the fill, a dither inside the ellipse: %d pixels" % n, n > 200)
    before = pic.copy()
    pick(None, c1, 7)
    a = P((190, 130))[0]
    rig.draw(a)
    rig.wait(lambda: not differ(rig, pic) or rig.var("g_down") == 0, 40)
    n = pic.fill(*a)
    rig.wait(lambda: not differ(rig, pic), 20)
    is_as("the fill around everything: %d pixels, the rest of the picture past the window too" % n, n > pic.w * 60)
    d = shown(rig)
    check(name + "the window shows that part of it, byte for byte", not d, lambda: (len(d), d[:3]))
    rig.shot("fill%d" % m)
    rig.tool(UNDO)
    rig.idle()
    after, pic.p = pic.p, before.p
    is_as("Undo: as it was before the fill")
    rig.tool(UNDO)
    rig.idle()
    pic.p, before.p = after, pic.p
    is_as("and once more: the fill again")
    rig.tool(UNDO)
    rig.idle()
    pic.p = before.p
    pick(ERASER, None, None, 3)
    way = P((20, 110), (60, 108))
    rig.draw(*P((30, 84), (80, 80)))
    pic.solid = pic.bg
    pic.stroke(*P((30, 84), (80, 80)))
    is_as("the eraser: the back pen")
    pick(TEXT, None, None, 0)
    a = P((12, 110))[0]
    rig.draw(a)
    rig.s.type("Pain?")
    rig.s.type("\x7f")
    rig.s.type("t 0")
    rig.s.frames(100)
    rig.s.type("\x1b")
    rig.idle()
    pic.text(font, *a, "Paint 0")
    is_as("text, a letter rubbed out and another in its place; no caret left behind")
    pick(None, None, None, 1)
    a = P((100, 108))[0]
    rig.draw(a)
    rig.s.type("Ab")
    rig.s.frames(100)
    rig.tool(PICK)
    rig.idle()
    pic.text(font, *a, "Ab")
    is_as("letters twice as large")
    a = next((x, y) for y in range(70, 98) for x in range(X(120), X(176), 2) if pic.p[y][x] == c2)
    rig.draw(a)
    check(name + "the picker takes the pen under it, and the tool before it is back",
          rig.wait(lambda: rig.var("g_fg") == c2 and rig.var("g_tool") == TEXT, 10), lambda: (rig.var("g_fg"), rig.var("g_tool")))
    pic.fg = c2
    pick(SPRAY, None, None, 1)
    a = P((160, 125))[0]
    rig.point(rig.px(a[0]), rig.py(a[1]))
    rig.button(1)
    rig.s.frames(150)
    rig.button(0)
    rig.idle()
    got = Pic.pens(m, rig.store())
    new = [(x, y) for y in range(200) for x in range(pic.w) if got[y][x] != pic.p[y][x]]
    r = 7 if m == 1 else 3.5 if m == 0 else 14
    check(name + "the spray, held for three seconds: %d pixels of the front pen, all around the pointer" % len(new),
          len(new) > 40 // (1 + (m == 0)) and all(got[y][x] == c2 and abs(x - a[0]) <= r + 1 and abs(y - a[1]) <= 8 for x, y in new),
          lambda: (len(new), [q for q in new if abs(q[0] - a[0]) > r + 1 or abs(q[1] - a[1]) > 8][:5]))
    pic.p = got
    return pic


def main():
    rig = Rig(sys.argv[1] if len(sys.argv) > 1 else None)
    s = rig.s
    check("installed: the desktop, Paint, Settings", not rig.failed, rig.failed)
    ok = rig.until("/tmp/blob", "bl", 20000)
    line = [r for r in s.screen() if r.startswith("blob:")]
    check("paint.asm against C, a pixel at a time: %s" % (line[0].strip() if line else "nothing"), ok and "0 bad" in line[0], s.text)
    check("desk -k loads the module", rig.until("desk -k", "k2"), s.text)
    rig.startx("1 0 2 1")
    font = bytes(s.cpc.read_ram(0x3C00, 1024))
    check("startx: Mode 1", s.cpc.mode == 1)

    def menu(entry):                    # the start menu: Accessories (0: Paint) or System (1: Settings)
        c = 8 if s.cpc.mode == 0 else 4
        rig.click(3 * c, 194, 100)
        rig.click(6 * c, 189 - 34 + 6 + 10 * entry, 100)
        rig.click(24 * c, 189 - 34 + 9 + 10 * entry, 100)

    menu(0)
    check("Paint from the start menu", rig.wait(lambda: rig.data("deskpaint") and rig.win()), s.text)
    rig.wait(lambda: rig.var("g_vw") > 0)
    s.frames(300)
    pic = tools(rig, Pic(1), font)

    def is_as(what, extra=True, p=None):
        d = differ(rig, p or pic)
        check(what, not d and extra, lambda: (len(d), d[:6], extra))

    # ---- the part that shows
    def at():
        return rig.var("g_fx"), rig.var("g_fy")

    def bar(x, y, settle=60):           # a click in the window, in its columns and the lines under its menus
        rig.click((rig.win()[0] + x) * (8 if s.cpc.mode == 0 else 4) + 2, rig.win()[1] + rig.TOP + y, settle)

    vw, vh = rig.var("g_vw"), rig.var("g_vh")
    bar(10 + vw, 1 + vh - 4)
    a = at()
    bar(10 + vw, 1 + vh - 14)
    b = at()
    check("the bar beside it: its arrow eight lines down, its track a page, to the last line", a == (0, 8) and b == (0, 200 - vh),
          lambda: (a, b, vh))
    d = shown(rig)
    check("the lines from there on are on the screen", not d, lambda: (len(d), d[:2]))
    bar(10 + vw - 1, 1 + vh + 4)
    a = at()
    bar(10 + vw - 4, 1 + vh + 4)
    b = at()
    check("the bar under it: two columns to the right, then a page, to the last column", a == (2, 200 - vh) and b == (80 - vw, 200 - vh),
          lambda: (a, b))
    d = shown(rig)
    check("the columns from there on are on the screen", not d, lambda: (len(d), d[:2]))
    k, wx, wy = 4, rig.win()[0], rig.win()[1]
    rig.point((wx + 10 + vw - 8) * k, wy + rig.TOP + 1 + vh + 4)       # the thumb, held and taken to the left
    rig.button(1)
    rig.point((wx + 10 + vw - 20) * k, wy + rig.TOP + 1 + vh + 4)
    s.frames(20)
    a = at()
    rig.point((wx + 2) * k, wy + rig.TOP + 1 + vh + 4)
    rig.button(0)
    s.frames(40)
    check("its thumb, held, takes the picture along, to the first column", 0 < a[0] < 80 - vw and at()[0] == 0, lambda: (a, at()))
    rig.tool(HAND)
    rig.point((wx + 40) * k, wy + 60)
    rig.button(1)
    rig.point((wx + 40) * k - 30, wy + 60 + 25)
    s.frames(20)
    a = at()
    rig.button(0)
    check("the hand: the picture goes with the pointer", a == (8, 200 - vh - 25), lambda: (a, vh))
    d = shown(rig)
    check("and that part is on the screen; the picture is as it was", not d and not differ(rig, pic),
          lambda: (len(d), d[:2], differ(rig, pic)[:5]))

    # ---- Edit
    def edit(k):
        rig.menu(1, k)
        rig.idle()

    rig.tool(SELECT)
    fx, fy = at()
    x0, y0, x1, y1 = 60, 62, 131, 97    # (some of the ellipses)
    rig.draw((x0, y0), (x1, y1))
    check("a rectangle selected: the line says where", (rig.says() or "") == "60,62 to 131,97: 72 x 36", rig.says)
    edit(2)
    check("Copy", rig.says() == "Copied", rig.says)
    clip = [row[x0:x1 + 1] for row in pic.p[y0:y1 + 1]]
    edit(3)
    rig.draw((101, 120), (103, 121))
    for j, row in enumerate(clip):
        pic.p[121 + j][103:103 + len(row)] = row
    is_as("Paste where the pointer lets go, a pixel's place and not a byte's")
    rig.draw((170, 171))
    for j, row in enumerate(clip[:29]):
        pic.p[171 + j][170:170 + len(row)] = row
    is_as("and again: what goes past the last line is cut")
    rig.tool(SELECT)
    rig.draw((131, 97), (60, 62))
    edit(5)
    for y in range(y0, y1 + 1):
        pic.p[y][x0:x1 + 1] = pic.p[y][x0:x1 + 1][::-1]
    frame = pic.copy()                  # (the selection's frame is on it, in XOR)
    def framed(p, x0, y0, x1, y1):
        q = p.copy()
        n = (16, 4, 2)[p.mode] - 1
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                if y in (y0, y1) or x in (x0, x1):
                    q.p[y][x] ^= n
        return q
    is_as("Flip across: what is selected; its frame stays", p=framed(pic, x0, y0, x1, y1))
    edit(6)
    pic.p[y0:y1 + 1] = [pic.p[y][:x0] + pic.p[y0 + y1 - y][x0:x1 + 1] + pic.p[y][x1 + 1:] for y in range(y0, y1 + 1)]
    is_as("Flip down", p=framed(pic, x0, y0, x1, y1))
    edit(7)
    for y in range(y0, y1 + 1):
        pic.p[y][x0:x1 + 1] = [v ^ 3 for v in pic.p[y][x0:x1 + 1]]
    is_as("Invert", p=framed(pic, x0, y0, x1, y1))
    edit(0)
    for y in range(y0, y1 + 1):
        pic.p[y][x0:x1 + 1] = [v ^ 3 for v in pic.p[y][x0:x1 + 1]]
    is_as("Undo of it", p=framed(pic, x0, y0, x1, y1))
    edit(1)
    for y in range(y0, y1 + 1):
        pic.p[y][x0:x1 + 1] = [0] * (x1 + 1 - x0)
    is_as("Cut: paper there", p=framed(pic, x0, y0, x1, y1))
    rig.tool(PENCIL)
    rig.idle()
    is_as("another tool: the frame is gone")
    edit(4)
    edit(5)
    pic.p = [row[::-1] for row in pic.p]
    is_as("All, flipped across: every line of the whole picture", p=framed(pic, 0, 0, 319, 199))
    rig.tool(PENCIL)
    rig.idle()
    rig.shot("edit")

    # ---- files
    def fletcher(b):
        a = c = 0
        for v in b:
            a = a + v & 0xFFFF
            c = c + a & 0xFFFF
        return a, c

    def screen_file(name, mode, inks, data):    # the file that must be: AMSDOS's header, the screen's memory
        mem = bytearray(16384)
        for y in range(200):
            o = (y >> 3) * 80 + (y & 7) * 0x800
            mem[o:o + 80] = data[y * 80:y * 80 + 80]
        mem[2000] = mode
        mem[2001:2017] = bytes(inks)
        mem[2017:2020] = b"LCP"
        h = bytearray(128)
        h[1:12] = name.encode()
        h[18], h[22], h[25], h[65] = 2, 0xC0, 0x40, 0x40
        h[67:69] = sum(h[:67]).to_bytes(2, "little")
        return bytes(h) + bytes(mem)

    on2 = [False]

    def shell(cmd, n=400):              # a command on the second console: its screen's text
        s.fkey(2)
        s.frames(100)
        if not on2[0]:
            s.line("root")
            s.frames(40)
            s.line("lincpc")
            s.wait_for("root@lincpc")
            on2[0] = True
        s.line("clear")
        s.line(cmd)
        s.frames(n)
        t = s.screen()
        s.fkey(1)
        s.frames(150)
        return t

    def sums(path):                     # what tests/paint/sums.cpp says of it
        t = [r.strip() for r in shell("/tmp/sums " + path, 600)]
        k = [i for i, r in enumerate(t) if r.startswith("sums ")]
        return [int(v) for v in t[k[0]].split()[1:]] if k else t

    def want(b):
        return [len(b)] + list(fletcher(b))

    def dialog(name):                   # the desktop's: a name typed over the one it has, and RETURN
        rig.wait(lambda: rig.data("deskopen") and (rig.win("Save as") or rig.win("Open")), 60)
        s.frames(100)
        s.type("\x7f" * 24)
        s.type(name + "\n")
        rig.wait(lambda: not rig.data("deskopen"), 60)
        s.frames(100)

    ink = [25, 0, 15, 2] + source_first("const char scr_ink0[12]")
    rig.menu(0, 3)                      # Save as
    dialog("one")
    rig.wait(lambda: rig.says() == "Saved", 40)
    data = rig.store()
    got = sums("/root/one.scr")
    check("Save as: /root/one.scr is an AMSDOS file of the screen, byte for byte; its name in the title",
          got == want(screen_file("ONE     SCR", 1, ink, data)) and rig.win("Paint - one.scr") is not None,
          lambda: (got, want(screen_file("ONE     SCR", 1, ink, data)), rig.says()))
    saved = pic.copy()
    rig.menu(0, 0)                      # New: nothing to lose, no question
    pic = Pic(1)
    rig.wait(lambda: not differ(rig, pic), 20)
    is_as("New, just after it was saved: an empty picture, without a question", rig.asked() is None and rig.win("Paint - ") is None)
    rig.tool(PENCIL)
    rig.draw((20, 60), (90, 90))
    pic.fg = rig.var("g_fg")
    pic.line(20, 60, 90, 90)
    rig.menu(0, 1)                      # Open, with something drawn since
    rig.wait(rig.asked, 40)
    q = rig.asked()
    check("Open, with something drawn that is not saved: it asks", q and q[2][0][0] == "The picture is not saved."
          and [t for t, _, _ in q[2][2:]] == ["Save", "Don't save", "Cancel"],
          lambda: (q, rig.says(), rig.data("deskopen"), rig.var("g_changed"), differ(rig, pic)[:3], rig.shot("noask")))
    if not q:
        return bad
    rig.answer("Cancel")
    is_as("Cancel: the picture is there as it was", rig.asked() is None and not rig.data("deskopen"))
    rig.menu(0, 1)
    rig.wait(rig.asked, 40)
    rig.answer("Don't save")
    dialog("one.scr")
    rig.wait(lambda: rig.says() == "Opened", 40)
    pic = saved.copy()
    is_as("Don't save, and the file named: its picture is back", rig.win("Paint - one.scr") is not None)
    d = shown(rig)
    check("and shown", not d, lambda: d[:2])

    # ---- the whole screen
    data = rig.store()

    def back():                         # (another program's memory lay over Paint's: Paint's is back in
        x, y = rig.win()[:2]            # its place when it runs: a click on the pencil)
        k = 8 if s.cpc.mode == 0 else 4
        rig.click((x + 1) * k + k + k // 2, y + rig.TOP + 1 + 15, 100)

    def alone(data):                    # the lines of the screen that are not the picture's
        ram = bytes(s.screen_ram())
        return [y for y in range(200) if ram[(y >> 3) * 80 + (y & 7) * 0x800:][:80] != data[y * 80:y * 80 + 80]]

    def lent(item):                     # Image, Whole screen (0) or Colours (1): scrview has the screen
        rig.menu(2, item)
        rig.wait(lambda: rig.running("scrview"), 80)
        rig.still()

    def desktop_again():
        rig.wait(lambda: not rig.running("scrview") and rig.desk("g_shown") == 1, 80)
        s.frames(200)

    rig.seen((1, 1))                    # (where the screen begins in the emulator's picture)
    lent(0)
    miss = alone(data)
    check("Whole screen: the picture, all 200 lines of 80 bytes, and nothing else", not miss, lambda: miss[:10])
    rig.shot("whole")
    s.type(" ")
    desktop_again()

    back()
    d = shown(rig)
    check("a key: the desktop is back, with the picture in its window", not d and not differ(rig, pic), lambda: d[:2])

    # ---- its colours, on a whole screen in Mode 0 (scrview -c)
    def pen_spots(n):                   # the middle of the box of each pen, in Mode 1's pixels
        a = {16: 4, 4: 2, 2: 1}[n]
        w, h = 36 // a, 25 if a == 4 else 50
        return [((1 + p % a * w) * 4 + (w - 1) * 2, 12 + p // a * h + 9 + (h - 12) // 2) for p in range(n)]

    def quarter(p):                     # the small picture: what of each pixel of p it takes
        k, bad = 2 << p.mode, []
        img = Pic.pens(0, b"".join(bytes(s.screen_ram())[(y >> 3) * 80 + (y & 7) * 0x800:][39:79] for y in range(12, 112)), 40)
        for y in range(100):
            for x in range(80):
                want = p.p[y * 2 + (y >> 1 & 1)][x * k + (y + 3 * (x & 3)) % k]
                if img[y][x] != want:
                    bad.append((x, y, img[y][x], want))
        return bad

    def spots(p):                       # a pixel of each pen that is on the picture: Mode 1's x, y, the pen
        out = {}
        for y in range(0, 200, 3):
            for x in range(p.w):
                if p.p[y][x] not in out:
                    out[p.p[y][x]] = (x * 320 // p.w, y)
        return sorted((v[0], v[1], k) for k, v in out.items())

    def letters():                      # the pens of the line at the top
        return sorted({v for row in Pic.pens(0, b"".join(bytes(s.screen_ram())[(y & 7) * 0x800:][:80] for y in range(1, 8)), 80)
                       for v in row})

    ptr = [140, 112]                    # (scrview's pointer: where it starts, then where it was taken)

    def touch(x, y):                    # a click there
        rig.mouse(x - ptr[0], ptr[1] - y)
        ptr[:] = [x, y]
        s.frames(10)
        rig.mouse(0, 0, 1)
        s.frames(10)
        rig.mouse(0, 0, 0)
        rig.still()

    def name(k):                        # the place of a colour's name
        return (1 + k % 3 * 26 + 8) * 4, 116 + k // 3 * 8 + 4

    desk4 = ink[:4]
    pens = pen_spots(4)
    lent(1)
    d = quarter(pic)
    check("Colours: a screen in Mode 0 with the picture's 4 pens in the desktop's colours, and the picture small",
          s.cpc.mode == 0 and rig.glass(*pens) == desk4 and not d, lambda: (s.cpc.mode, rig.glass(*pens), len(d), d[:4]))
    rig.shot("inks1")
    s.type("2")
    rig.still()
    touch(*name(18))
    d = quarter(pic)
    check("pen 2 by its key, a click on Bright green: it is that, and nothing else changed",
          rig.glass(*pens) == desk4[:2] + [18] + desk4[3:] and not d, lambda: (rig.glass(*pens), d[:4]))
    s.press(0x82)                       # LEFT: the colour before it
    rig.still()
    a = rig.glass(*pens)
    s.press(0x80)                       # UP: three before
    rig.still()
    check("the cursor keys: the colour before it, and the one above", a[2] == 17 and rig.glass(*pens)[2] == 14,
          lambda: (a, rig.glass(*pens)))
    at = spots(pic)
    s.type(" ")
    rig.wait(lambda: s.cpc.mode == 1, 40)
    rig.still()
    seen = rig.glass(*[p[:2] for p in at])
    check("SPACE: the picture on the whole screen in Mode 1, in these colours", s.cpc.mode == 1 and not alone(data)
          and len(at) > 2 and seen == [(desk4[:2] + [14] + desk4[3:])[p[2]] for p in at], lambda: (s.cpc.mode, alone(data)[:5], at, seen))
    rig.shot("preview1")
    rig.mouse(0, 0, 1)
    s.frames(5)
    rig.mouse(0, 0, 0)
    rig.wait(lambda: s.cpc.mode == 0, 40)
    rig.still()
    check("a click: the colours again, as they were chosen", s.cpc.mode == 0 and rig.glass(*pens) == desk4[:2] + [14] + desk4[3:],
          lambda: rig.glass(*pens))
    s.type("\x1b")
    desktop_again()
    back()
    check("ESC: nothing is changed", list(rig.var("g_ink", 16)) == ink and rig.var("g_own") == 0 and rig.var("g_changed") == 0
          and not differ(rig, pic), lambda: (rig.var("g_ink", 16).hex(), rig.says()))
    lent(1)
    ptr[:] = [140, 112]
    x, y = next((x, y) for y in range(0, 100) for x in range(80)        # a pixel of pen 3 in the small picture
                if pic.p[y * 2 + (y >> 1 & 1)][x * 4 + (y + 3 * (x & 3)) % 4] == 3)
    touch(39 * 4 + x * 2, 12 + y)
    touch(*name(24))
    s.type("\t")                        # TAB: after the last pen the first
    rig.still()
    touch(*name(1))
    own = [1, 0, 15, 24]
    check("a click in the small picture takes the pen that is there, TAB the next one", rig.glass(*pens) == own,
          lambda: rig.glass(*pens))
    s.type("r")
    rig.still()
    ok = rig.glass(*pens) == desk4
    touch(*name(1))
    s.type("3")
    rig.still()
    touch(*name(24))
    check("R: the desktop's colours; and chosen once more", ok and rig.glass(*pens) == own, lambda: rig.glass(*pens))
    s.type("\n")
    desktop_again()
    back()
    own = own + ink[4:]
    check("RETURN: they are the picture's, which is not saved now", list(rig.var("g_ink", 16)) == own and rig.var("g_own") == 1
          and rig.var("g_changed") == 1 and not differ(rig, pic), lambda: (rig.var("g_ink", 16).hex(), rig.says()))
    x, y = rig.win()[:2]
    c = rig.seen((x * 4 + 2, y + 25), (x * 4 + 200, y + 12), ((x + 1) * 4 + 12, y + rig.TOP + 1 + 74 + 4))
    check("the desktop has its own still", c == [25, 25, 0], c)
    rig.menu(0, 3)
    dialog("own")
    rig.wait(lambda: rig.says() == "Saved", 40)
    got = sums("/root/own.scr")
    check("saved: the file has them", got == want(screen_file("OWN     SCR", 1, own, data)), lambda: got)
    rig.menu(0, 1)
    dialog("one.scr")
    rig.wait(lambda: rig.says() == "Opened", 40)
    ok = list(rig.var("g_ink", 16)) == ink and rig.var("g_own") == 0
    rig.menu(0, 1)
    dialog("own.scr")
    rig.wait(lambda: rig.says() == "Opened" and rig.win("Paint - own"), 40)
    check("another file has the desktop's; and this one, opened, its own", ok and list(rig.var("g_ink", 16)) == own
          and rig.var("g_own") == 1, lambda: (ok, rig.var("g_ink", 16).hex()))
    lent(0)
    seen = rig.glass(*[p[:2] for p in at])
    check("Whole screen: in its own colours", not alone(data) and seen == [own[p[2]] for p in at], lambda: seen)
    s.type(" ")
    desktop_again()
    back()
    rig.menu(0, 1)
    dialog("one.scr")
    rig.wait(lambda: rig.says() == "Opened" and rig.win("Paint - one"), 40)

    # ---- another mode, by Settings
    def settings_mode(n):               # Settings on this desktop: the mode's button n times, Save, and it is closed
        menu(1)
        rig.wait(lambda: rig.win("Settings"), 60)
        s.frames(200)
        x, y = rig.win("Settings")[:2]
        k = 8 if s.cpc.mode == 0 else 4
        for _ in range(n):
            rig.click((x + 8) * k, y + 10 + 80, 60)
        rig.click((x + 30) * k, y + 10 + 108, 200)

    def settings_away():
        x, y, w = rig.win("Settings")[:3]
        rig.click((x + w - 2) * (8 if s.cpc.mode == 0 else 4), y + 4, 150)

    settings_mode(1)                    # Mode 0
    rig.wait(rig.asked, 60)
    q = rig.asked()
    check("Settings gives the desktop Mode 0: Paint asks first, and nothing has changed",
          q and [t for t, _, _ in q[2]] == ["This desktop goes to Mode 0.", "The picture will be cleared.", "Save it", "Clear it", "Cancel"]
          and s.cpc.mode == 1 and not differ(rig, pic), lambda: (q, s.cpc.mode))
    rig.shot("ask")
    rig.answer("Cancel")
    s.frames(200)
    check("Cancel: the desktop stays in Mode 1, and so does the picture",
          s.cpc.mode == 1 and not differ(rig, pic) and rig.says() == "The picture stays, in Mode 1", lambda: (s.cpc.mode, rig.says()))
    x, y = rig.win("Settings")[:2]
    rig.click((x + 30) * 4, y + 10 + 108, 200)      # Save once more
    rig.wait(rig.asked, 60)
    rig.answer("Clear it")
    ok = rig.wait(lambda: s.cpc.mode == 0 and rig.mode() == 0, 60)
    s.frames(300)
    pic = Pic(0)
    is_as("Clear: the desktop is in Mode 0, and the picture is a new one of 160 pixels in sixteen pens",
          ok and rig.var("g_w") == 160 and rig.win("Paint - ") is None and rig.win()[2] == 40)
    settings_away()
    rig.shot("mode0")
    s.frames(100)
    pic = tools(rig, pic, font)
    rig.shot("tools0")

    # ---- a colour of Mode 0, and a file that has it
    rig.menu(2, 2)
    rig.wait(lambda: rig.win("Colour of pen"), 40)
    s.frames(150)
    rig.shot("colours")
    w = rig.win("Colour of pen 6")
    check("Colour of the pen: a window with the 27", w is not None, lambda: rig.says())
    rig.click((w[0] + 1 + 16) * 8, w[1] + 10 + 2 + 7 * 4 + 3, 100)     # (the second column's fifth: 18, bright green)
    # (the colours of the panel, under that window: pen 6 in the second row, the third; 7 beside it)
    x, y = rig.win("Paint")[0] * 8 + 8, rig.win("Paint")[1] + rig.TOP + 1 + 74 + 6 + 2
    c = rig.seen((x + 2 * 18, y), (x + 2 * 26, y))
    check("a click on Bright green: pen 6 is that, on the screen at once", rig.var("g_ink", 16)[6] == 18 and c == [18, 3],
          lambda: (c, rig.var("g_ink", 16).hex()))
    rig.click((w[0] + 15) * 8, w[1] + 10 + 102 + 5, 100)
    is_as("its OK: the window is gone, the picture as it was", rig.win("Colour of pen") is None)
    rig.menu(0, 3)
    dialog("two")
    rig.wait(lambda: rig.says() == "Saved", 40)
    ink0 = ink[:6] + [18] + ink[7:]
    data = rig.store()
    got = sums("/root/two.scr")
    check("saved: a screen of Mode 0 with its sixteen colours", got == want(screen_file("TWO     SCR", 0, ink0, data)), lambda: got)

    lent(1)                             # the sixteen on the whole screen
    ptr[:] = [140, 112]
    pens = pen_spots(16)
    d = quarter(pic)
    a = letters()
    check("Colours in Mode 0: all sixteen pens; the letters in the darkest and the brightest",
          rig.glass(*pens) == ink0 and not d and sorted(ink0[p] for p in a) == [0, 26],
          lambda: (rig.glass(*pens), len(d), d[:4], a))
    rig.shot("inks0")
    s.type("b")                         # pen 11
    rig.still()
    touch(*name(20))
    s.type("4")
    rig.still()
    touch(*name(0))                     # the letters' pen itself, black as the paper
    own = ink0[:4] + [0] + ink0[5:11] + [20] + ink0[12:]
    b = letters()
    check("pen 11 by B; the pen of the letters made black: they are in another, and can be read",
          rig.glass(*pens) == own and len(b) == 2 and abs(own[b[0]] - own[b[1]]) >= 9 and 4 not in b[1:],
          lambda: (rig.glass(*pens), b))
    rig.shot("inks0b")
    s.type(" ")
    rig.still()
    at = spots(pic)
    seen = rig.glass(*[p[:2] for p in at])
    check("SPACE: the picture in them", s.cpc.mode == 0 and not alone(data) and len(at) > 3 and seen == [own[p[2]] for p in at],
          lambda: (alone(data)[:5], at, seen))
    rig.shot("preview0")
    s.type(" ")
    rig.still()
    s.type("\n")
    desktop_again()
    back()
    x, y = rig.win("Paint")[0] * 8 + 8, rig.win("Paint")[1] + rig.TOP + 1 + 74 + 2      # the panel's colours
    c = rig.seen((x + 6, y + 6), (x + 3 * 16 + 6, y + 12))
    check("RETURN: pens 4 to 15 are in the window too, at once", c == [0, 20] and list(rig.var("g_ink", 16)) == own
          and not differ(rig, pic), lambda: (c, rig.var("g_ink", 16).hex()))

    # ---- to another desktop, by the box in its title
    def next_box():
        x, y, w = rig.win()[:3]
        rig.click((x + w - 5) * (8 if s.cpc.mode == 0 else 4), y + 4, 150)

    def desktop(n):                     # its number on the taskbar
        k = 8 if s.cpc.mode == 0 else 4
        rig.click((320 // k - 15 + 2 * n + 1) * k, 194, 300)

    next_box()
    ok = rig.asked() is None and rig.win("Paint - two.scr")[4] == 1
    desktop(1)
    d = shown(rig)
    is_as("the box in its title: to the next desktop, of the same mode, without a question; the picture is there",
          ok and not d and s.cpc.mode == 0)
    next_box()
    rig.wait(rig.asked, 40)
    q = rig.asked()
    check("the desktop after that is in Mode 2: Paint asks first",
          q and [t for t, _, _ in q[2]][:2] == ["The next desktop is in Mode 2.", "The picture will be cleared."]
          and rig.win("Paint - two.scr")[4] == 1, lambda: q)
    rig.answer("Cancel")
    is_as("Cancel: the window stays on its desktop, and the picture in it", rig.win("Paint - two.scr")[4] == 1 and s.cpc.mode == 0)
    next_box()
    rig.wait(rig.asked, 40)
    rig.answer("Clear it")
    rig.wait(lambda: rig.mode() == 2, 40)
    s.frames(100)
    desktop(2)
    pic = Pic(2)
    is_as("Clear: it is there, with a new picture of 640 pixels in two pens", s.cpc.mode == 2 and rig.win()[4] == 2
          and rig.var("g_w") == 640 and rig.win("Paint - ") is None)
    rig.shot("mode2")
    pic = tools(rig, pic, font)
    rig.shot("tools2")
    data2 = rig.store()
    lent(1)
    ptr[:] = [140, 112]
    pens = pen_spots(2)
    d = quarter(pic)
    ok = rig.glass(*pens) == desk4[:2] and not d
    s.type("1")
    rig.still()
    touch(*name(6))
    s.type("0")
    rig.still()
    touch(*name(0))
    rig.shot("inks2")
    ok = ok and rig.glass(*pens) == [0, 6]
    s.type(" ")
    rig.wait(lambda: s.cpc.mode == 2, 40)
    rig.still()
    at = [(v[0], v[1], k) for k in (0, 1) for v in [next((x // 2, y) for y in range(200) for x in range(0, 640, 2)
                                                         if pic.p[y][x] == pic.p[y][x + 1] == k)]]
    seen = rig.glass(*[p[:2] for p in at])
    check("Colours in Mode 2: its two pens, and the picture in them on the whole screen",
          ok and s.cpc.mode == 2 and not alone(data2) and seen == [0, 6], lambda: (ok, len(d), d[:3], s.cpc.mode, seen))
    s.type(" ")
    rig.still()
    s.type("\n")
    desktop_again()
    back()
    ink2 = [0, 6] + ink[2:]
    next_box()                          # to desktop 4, in Mode 1: Save it, but no name is given
    rig.wait(rig.asked, 40)
    rig.answer("Save it")
    rig.wait(lambda: rig.win("Save as"), 60)
    s.frames(200)
    x, y, w = rig.win("Save as")[:3]
    rig.click((x + w - 2) * 4, y + 4, 100)
    rig.wait(lambda: not rig.data("deskopen"), 60)
    s.frames(200)
    is_as("Save it, and its file dialog closed: nothing is cleared, the window stays", rig.win()[4] == 2 and rig.mode() == 2)
    data2 = rig.store()
    next_box()
    rig.wait(rig.asked, 40)
    rig.answer("Save it")
    dialog("three")
    rig.wait(lambda: rig.mode() == 1, 60)
    s.frames(200)
    desktop(3)
    pic = Pic(1)
    is_as("Save it, with a name: the window is on the other desktop with an empty picture in Mode 1",
          s.cpc.mode == 1 and rig.win()[4] == 3 and rig.win("Paint - ") is None)
    got = sums("/root/three.scr")
    check("and the file has the whole of the one that was cleared, a screen of Mode 2",
          got == want(screen_file("THREE   SCR", 2, ink2, data2)), lambda: (got, want(screen_file("THREE   SCR", 2, ink2, data2))))
    rig.menu(0, 1)                      # and back: desktop 3 has Mode 2 still
    dialog("one.scr")
    rig.wait(lambda: rig.says() == "Opened", 40)
    rig.menu(0, 0)                      # New, nothing changed: no question
    s.frames(100)
    next_box()                          # desktop 1 (Mode 0), 2, 3: an empty picture is not asked about
    for k in (0, 0, 2):
        rig.wait(lambda: rig.mode() == k, 40)
        s.frames(150)
        desktop((0, 1, 2)[rig.win()[4]] if rig.win()[4] < 3 else 3)
        if rig.win()[4] == 2:
            break
        next_box()
    pic = Pic(2)
    is_as("round the desktops with nothing drawn: in Mode 0, in Mode 0, in Mode 2, no question",
          rig.win()[4] == 2 and rig.mode() == 2 and not rig.asked())
    next_box()
    rig.wait(lambda: rig.mode() == 1, 40)
    s.frames(100)
    ok = rig.asked() is None and rig.win()[4] == 3
    desktop(3)
    pic = Pic(1)
    is_as("with nothing drawn, to a desktop of Mode 1: no question", ok and s.cpc.mode == 1)

    # ---- a file of another mode; the whole desktop; a window over it
    rig.menu(0, 1)
    dialog("two.scr")
    rig.wait(rig.asked, 40)
    q = rig.asked()
    check("Open a screen of Mode 0 on a desktop in Mode 1: it says so", q and [t for t, _, _ in q[2]] ==
          ["It is a screen of Mode 0;", "this desktop is in Mode 1.", "OK"], lambda: q)
    rig.answer("OK")
    is_as("and the picture stays as it was")
    rig.menu(0, 1)
    dialog("one.scr")
    rig.wait(lambda: rig.says() == "Opened", 40)
    pic = saved.copy()
    x, y, w = rig.win()[:3]
    rig.click((x + w - 11) * 4, y + 4, 300)
    rig.idle()
    d = shown(rig)
    is_as("the box in its title for the whole desktop: more of the picture, 67 columns of 150 lines",
          not d and (rig.var("g_vw"), rig.var("g_vh")) == (67, 150) and rig.win()[:4] == (0, 0, 80, 189),)
    rig.shot("full")
    rig.tool(PENCIL)
    rig.draw((250, 100), (262, 120))
    pic.fg = rig.var("g_fg")
    pic.line(250, 100, 262, 120)
    is_as("drawn where a smaller window had no picture")
    menu(1)                             # Settings over it, and gone again
    rig.wait(lambda: rig.win("Settings"), 60)
    s.frames(300)
    settings_away()
    s.frames(200)
    d = shown(rig)
    check("a window over it and gone: the picture under it is drawn again", not d, lambda: (len(d), d[:2]))

    # ---- a second Paint; a screen opened from Files
    shell("mkdir /root/pics; cp /root/one.scr /root/pics; deskfiles /root/pics &", 200)
    rig.wait(lambda: rig.win("Files"), 60)
    s.frames(300)
    s.press(0x81)                       # DOWN: the one file there; RETURN
    s.frames(60)
    s.type("\n")
    rig.wait(lambda: len(rig.running("deskpaint")) == 2, 60)
    rig.wait(rig.asked, 60)
    q = rig.asked()
    check("one.scr opened from Files while a Paint is open: a second one starts, and says that there is no memory for it",
          q and [t for t, _, _ in q[2]] == ["No memory for the picture:", "is another Paint or Web open?", "OK"], lambda: q)
    rig.answer("OK")
    rig.wait(lambda: len(rig.running("deskpaint")) == 1, 40)
    x, y, w = rig.win()[:3]
    rig.click((x + w - 2) * 4, y + 4, 100)              # the first one closed, with a line that is not saved
    rig.wait(rig.asked, 40)
    ok = rig.asked() is not None
    rig.answer("Don't save")
    ok = rig.wait(lambda: not rig.running("deskpaint"), 40) and ok
    check("the first Paint closed: it asked about its picture", ok)
    s.type("\n")                        # RETURN in Files, which is in front now
    rig.wait(lambda: rig.running("deskpaint") and rig.win("Paint - one.scr"), 80)
    rig.wait(lambda: rig.says() == "Opened", 40)
    s.frames(100)
    pic = saved.copy()
    back()
    d = shown(rig)
    is_as("and one.scr opened from Files again: Paint with it", not d)

    # ---- the end
    def margin(name, prog, pages):      # the bytes between a program's data and the deepest its stack was
        base = rig.data(name)
        end = 0
        for l in open(os.path.join(ROOT, "build", "desk", prog + ".map")):
            if l.startswith("g D:"):
                w = l.split()
                size = {"char": 1, "int": 2, "unsigned": 2, "long": 4}.get(w[3], 2)
                for n in re.findall(r"\[(\d+)\]", l):
                    size *= int(n)
                end = max(end, int(l[4:8], 16) + size)
        mem = s.cpc.read_ram(base + end, pages * 256 - 56 - end)
        k = 0
        while k < len(mem) and mem[k] == 0:
            k += 1
        return k

    left = margin("deskpaint", "DESKPNT", 38)
    check("Paint's stack never came near its data: %d bytes untouched between them" % left, left >= 250)
    rig.tool(FILL)                      # the desktop left in the middle of a fill: Paint ends before the
    rig.point(rig.px(300), rig.py(140)) # memory it draws in goes
    rig.button(1)
    rig.button(0)
    rig.click(12, 194, 60)
    rig.point(6 * 4, 189 - 34 + 6 + 20)
    rig.mouse(0, 0, 1)
    s.frames(10)
    rig.mouse(0, 0, 0)
    ok = rig.wait(lambda: not rig.running("desk") and not rig.running("deskpaint"), 80)
    s.frames(200)
    check("Leave the desktop, in the middle of a fill: Paint is gone too, and the console is back",
          ok and s.cpc.mode == 2 and rig.until("echo back", "bk"), lambda: (rig.running("desk"), rig.running("deskpaint"), s.text()))
    s.line("scrview /root/two.scr")
    rig.wait(lambda: s.cpc.mode == 0, 60)
    rig.still()
    check("scrview on the console: the file on the whole screen, in its mode", s.cpc.mode == 0 and not alone(data),
          lambda: (alone(data)[:5], s.cpc.mode))
    rig.shot("viewer")
    s.type(" ")
    rig.wait(lambda: s.cpc.mode == 2, 40)
    check("a key: the console again", rig.until("echo back", "b2"), s.text)
    rig.until("/tmp/sums /root/two.scr /tmp/raw.scr", "rw")     # (the same without a header, without colours)
    s.line("scrview -c -0 /tmp/raw.scr")
    rig.wait(lambda: s.cpc.mode == 0, 60)
    rig.still()
    ptr[:] = [140, 112]
    pens = pen_spots(16)
    ok = rig.glass(*pens) == ink
    room = rig.data("scrview") + 30 * 256 - 56 - 1650   # (behind its data, 5967 bytes: filled up to its stack while it
    for k in range(24):                                 # sleeps; memory comes as the last program left it)
        e = s.cpc.read_ram(rig.sym["PROCTAB"] + 64 * k, 64)
        if e[0] not in (0, 5) and e[52:60].split(b"\0")[0] == b"scrview":
            sp = e[8] | e[9] << 8
    s.cpc.write_ram(room, b"\xa5" * (sp - 40 - room))
    s.type("1")
    rig.still()
    touch(*name(3))
    mem = bytes(s.cpc.read_ram(room, 1650))
    left = max(len(r) for r in re.findall(rb"\xa5+", mem) + [b""])
    check("scrview's stack never came near its data: %d bytes untouched between them" % left, left >= 250)
    s.type("\n")
    rig.wait(lambda: s.cpc.mode == 2, 40)
    ok2 = rig.until("/tmp/sums /tmp/raw.scr", "sm")
    t = [r.strip() for r in s.screen()]
    got = [[int(v) for v in r.split()[1:]] for r in t if r.startswith("sums ")]
    raw = bytearray(screen_file("TWO     SCR", 0, ink[:1] + [3] + ink[2:], data)[128:])
    check("-c with a mode for a screen that says none: the colours chosen are in it afterwards, and nothing else changed",
          ok and ok2 and got == [want(bytes(raw))], lambda: (ok, got, want(bytes(raw))))
    s.line("scrview /etc/passwd")
    s.frames(200)
    check("a file that is no screen: it says so", "scrview: /etc/passwd is no CPC screen (16K)" in s.text(), s.text)
    print("paint: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
