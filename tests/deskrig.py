"""deskrig - a machine with the desktop on it, for the tests of its programs (1MB emulator, no display)

    rig = Desk("solitaire", [("build/desk/DESKSOL", "/usr/bin/desksol")], apps=[("sdk/desk/sol.app", "sol")])
    rig.startx("1 0 2 1")               the modes of its four desktops
    rig.start("Solitaire")              from the start menu, by its name
    rig.win("Solitaire")                its window: x, y, columns, lines, desktop
    rig.grid("Solitaire")               the rows of a grid of its, as the desktop holds them
    rig.click(x, y), rig.press(...)     the mouse in pixels of Mode 1, the keys as the scanner gives them

The files go on as many discs as they need (178K each) and are copied from there. What is read of the
desktop (its windows, its grids' text) comes from its memory, by DESK.map, so it is the same in
every mode of the screen.
"""
import os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

BASE = [("build/desk/kmod.bin", "/usr/lib/desk/kmod.bin"), ("build/desk/DESK", "/usr/bin/desk"),
        ("build/desk/DESK.1", "/usr/bin/desk.1"), ("build/desk/STARTX", "/usr/bin/startx")]
UP, DOWN, LEFT, RIGHT = 0x80, 0x81, 0x82, 0x83


def symbols(path):
    """the globals of a program in parts: where they are in its data"""
    out = {}
    for l in open(path):
        if l.startswith("g D:"):
            out[l.split()[2]] = int(l[4:8], 16)
    return out


def around(s):
    """a machine that another suite has started and logged in to: its programs' memory (brim, margin, running)"""
    d = Desk.__new__(Desk)
    d.s, d.sym, d.syms, d.failed, d.on2 = s, s.sym, {}, [], True
    d.dsyms = symbols(os.path.join(ROOT, "build", "desk", "DESK.map"))
    return d


class Desk:
    def __init__(self, name, files, apps=(), shots=None, dirs=()):
        import cpctest
        import cc as cctest
        self.shots, self.cctest = shots, cctest
        self.build = work = os.path.join(ROOT, "build", "rig-" + name)
        shutil.rmtree(work, ignore_errors=True)
        os.makedirs(work)
        todo = BASE + [f[:2] for f in files] + [(a, "/usr/share/desk/apps/" + n) for a, n in apps]
        self.apps = []
        discs, room = [], 0             # the discs: lists of (its name there, where it goes)
        for k, (src, dest) in enumerate(todo):
            src = src if os.path.isabs(src) else os.path.join(ROOT, src)
            b = open(src, "rb").read()
            if dest.startswith("/usr/share/desk/apps/"):    # (all of one category: the start menu has them itself)
                l = b.decode().rstrip("\n").split("\n")
                b = "\n".join(l[:3] + ["Test"]).encode() + b"\n"
                self.apps = sorted(self.apps + [l[0]])
            text = src.endswith((".app", ".txt", ".md", ".sb")) or "/apps/" in src
            n = "F%02d%s" % (k, ".TXT" if text else "")
            open(os.path.join(work, n), "wb").write(b + (b"\x1a" * (-len(b) % 128) if text else b""))
            need = -(-(len(b) + 128) // 1024) + 1
            if need > room:             # (the first disc has the system: 60K are left)
                discs.append([])
                room = 60 if len(discs) == 1 else 170
                if need > room and len(discs) == 1:
                    discs.append([])
                    room = 170
            discs[-1].append((n, dest, text))
            room -= need
        paths = []
        for k, names in enumerate(discs):
            d = "d%d.dsk" % k
            paths.append(os.path.join(work, d))
            if k == 0:
                shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), paths[0])
                cpctest.disc_remove(paths[0], "FM", "NEOFETCH", "SERVICE", "CPK", "MORE", "HELLO")
            else:
                subprocess.run(["iDSK", d, "-n"], cwd=work, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            for n, dest, text in names:
                subprocess.run(["iDSK", d, "-i", n, "-t", "0" if text else "2"], cwd=work, check=True,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            if cpctest.disc_free(paths[k])[0] < 0:
                sys.exit("FAIL: the test disc %s is full" % d)
        self.s = s = cctest.login(paths[0])
        self.sym = s.sym
        self.failed = []
        for d in ["/usr/lib", "/usr/lib/desk", "/usr/share", "/usr/share/desk", "/usr/share/desk/apps"] + list(dirs):
            self.until("mkdir " + d, "md")
        for k, names in enumerate(discs):
            if k:
                cctest.swap(s, paths[k])
            for n, dest, text in names:
                c = "cp /media/fd0/%s %s" % (n.lower(), dest)
                if not self.until(c, "i", 6000) or dest.startswith("/usr/bin/") and not self.until("chmod 755 " + dest, "c"):
                    self.failed.append((c, s.text()))
        if not self.until("desk -k", "k"):
            self.failed.append(("desk -k", s.text()))
        self.dsyms = symbols(os.path.join(ROOT, "build", "desk", "DESK.map"))
        self.syms = {}
        self.on2 = False

    def until(self, cmd, mark, frames=3000):
        return self.cctest.until(self.s, cmd, mark, frames)

    def startx(self, modes="1 0 2 1", more=""):        # more: another line of ~/.deskrc
        s = self.s
        self.until("echo mode %s > /root/.deskrc" % modes, "rc")
        if more:
            self.until("echo %s >> /root/.deskrc" % more, "rd")
        s.line("startx", settle=0)
        want = int(modes.split()[0])
        for _ in range(160):
            s.frames(25)
            if s.cpc.mode == want and self.data("desk"):
                break
        s.frames(300)
        self.brim("desk", "DESK")

    # ---- the programs and their memory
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

    def desk(self, name):               # a word of the desktop's
        return self.s.word(self.data("desk") + self.dsyms[name])

    def var(self, prog, mapfile, name, n=None):     # a global of a program in parts (its memory must be in its place)
        if mapfile not in self.syms:
            self.syms[mapfile] = symbols(os.path.join(ROOT, "build", "desk", mapfile + ".map"))
        at = self.data(prog) + self.syms[mapfile][name]
        if n:
            return bytes(self.s.cpc.read_ram(at, n))
        v = self.s.word(at)
        return v - 65536 if v > 32767 else v

    def end(self, prog, mapfile):       # where the data of a program ends, from its beginning
        f = open(os.path.join(ROOT, "build", "desk", mapfile), "rb").read()
        if f[4] > 1 or f[8] | f[9]:     # (in parts: the second word of its data, where the stack for far calls
            at = 16 + 8 + (f[8] | f[9] << 8) - 4 + 2    # ends, the last of it. From the file: in memory it can
            return f[at] | f[at + 1] << 8               # be under another process while this one sleeps)
        end = 0
        for l in open(os.path.join(ROOT, "build", "desk", mapfile + ".map")):
            if l.startswith("g D:"):
                w = l.split()
                size = {"char": 1, "int": 2, "unsigned": 2, "long": 4}.get(w[3], 2)
                for n in re.findall(r"\[(\d+)\]", l):
                    size *= int(n)
                end = max(end, int(l[4:8], 16) + size)
        return end

    def here(self, prog, mapfile):      # all of its memory is in its place: where a large program's lies over the
        base = self.data(prog)          # desktop's, the pages of both hold what the last of the two to run has there
        if not base or self.s.word(base + 2) != base + self.end(prog, mapfile):
            return False
        at = self.data("desk")
        if prog == "desk" or not at:
            return True
        pages = {}                      # (the pages of both: a small program's, under the desktop's, are its own)
        for k in range(24):
            e = self.s.cpc.read_ram(self.sym["PROCTAB"] + 64 * k, 64)
            if e[0] not in (0, 5):
                pages[0x8000 + e[12] * 256 + 56] = e[13] * 256
        if base + pages.get(base, 0) <= at or at + pages.get(at, 0) <= base:
            return True
        return at < base or self.s.word(at + 2) != at + self.end("desk", "DESK")

    def present(self):                  # the desktop's memory in its place, for who reads it: a nudge of the mouse
        for k in range(60):             # wakes it (it may sleep to the minute's end with a large program's there)
            if self.here("desk", "DESK"):
                return True
            self.mouse(1 if k & 1 else -1, 0)
            self.s.frames(1)
        return False

    def brim(self, prog, mapfile):      # its stack's room filled, for margin(): memory is given as the last program
        base, end = self.data(prog), self.end(prog, mapfile)    # left it, not with zeroes in it
        for _ in range(300):
            if self.here(prog, mapfile):
                break
            self.s.frames(1)
        else:
            return False
        for k in range(24):
            e = self.s.cpc.read_ram(self.sym["PROCTAB"] + 64 * k, 64)
            if e[0] not in (0, 1, 2, 5) and 0x8000 + e[12] * 256 + 56 == base and self.s.word(base + 2) == base + end:
                sp = e[8] | e[9] << 8
                if base + end < sp - 40:
                    self.s.cpc.write_ram(base + end, b"\xa5" * (sp - 40 - base - end))
                    return True
        return False

    def margin(self, prog, mapfile, pages):         # the bytes between its data and the deepest its stack was
        end = self.end(prog, mapfile)
        mem = bytes(self.s.cpc.read_ram(self.data(prog) + end, pages * 256 - 56 - end))
        return max(len(z) for z in re.findall(rb"\xa5+" if b"\xa5" * 40 in mem else rb"\0+", mem) + [b""])

    def deep(self, cmd, prog, mapfile, pages, n=20000):     # a command on the second console: the bytes that its stack
        import cpc, ctypes                                  # never came to (the emulator watches it), None: it did not run
        minsp = cpc._lib.cpcemu_minsp
        minsp.restype, minsp.argtypes = ctypes.c_uint32, [ctypes.c_void_p] + [ctypes.c_uint32] * 5
        s, name, low = self.s, prog.encode()[:8].ljust(8, b"\0"), None
        self.shell("clear", 50)
        s.fkey(2)
        s.frames(60)
        s.line(cmd, settle=0)
        for _ in range(n):
            p = [a for a in (self.sym["PROCTAB"] + 64 * k for k in range(24)) if bytes(s.cpc.read_ram(a + 52, 8)) == name and s.byte(a) not in (0, 5)]
            if not p:
                if low is not None:
                    break
                s.frames(1)
                continue
            base = 0x8000 + s.byte(p[0] + 12) * 256 + 56
            lo, hi = base + self.end(prog, mapfile), base - 56 + pages * 256
            self.took = 1 if low is None else self.took + 1     # (in frames)
            low = min(hi if low is None else low, minsp(s.cpc._h, 20000, self.sym["CUR_PROC"], p[0], lo, hi))
        s.fkey(1)
        s.frames(150)
        self.low = low                  # (its address: for a program whose own memory goes on behind its data)
        return None if low is None else low - lo

    # ---- the windows
    def windows(self):                  # (state, title, the bytes of it), all of them
        out = []
        for i in range(12):
            e = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)
            if e[0]:
                out.append((e[0], bytes(e[18:44]).split(b"\0")[0].decode("latin-1"), bytes(e)))
        return out

    def raw(self, title):
        for st, t, e in self.windows():
            if t.startswith(title) and st != 4:
                return e
        return None

    def win(self, title):               # x, y, columns, lines, the desktop it is on; None: there is none
        e = self.raw(title)
        if not e:
            return None
        v = [e[k] | e[k + 1] << 8 for k in (10, 12, 14, 16)]
        return tuple(x - 65536 if x > 32767 else x for x in v) + (e[498],)

    def controls(self, title):          # its controls: kind, number, x, y, w, h, slot, text
        e = self.raw(title)
        out = []
        for k in range(e[2]):
            c = e[44 + 45 * k:89 + 45 * k]
            out.append((c[0], c[1], c[2], c[3], c[4], c[5], c[7], c[11:].split(b"\0")[0].decode("latin-1")))
        return out

    def label(self, title, k=0):        # the text of its label k
        return [c for c in self.controls(title) if c[0] == 1][k][7]

    def grid(self, title, k=0):         # the text of its grid k, a row each (bit 7: inverse video)
        import keep
        c = [c for c in self.controls(title) if c[0] == 5][k]
        p = keep.bank_ptr(self.s, self.desk("g_tbank") & 255)
        at, w = 0xC00 + c[6] * 2048, c[4]
        return [bytes(p[at + r * w:at + r * w + w]) for r in range(c[5])]

    def rawlist(self, title, k=0):      # its list k: x, y, the first line shown, its block, lines
        e = self.raw(title)
        return [(c[2], c[3], c[6], c[7], c[8]) for c in (e[44 + 45 * n:89 + 45 * n] for n in range(e[2])) if c[0] == 4][k]

    def items(self, title, k=0):        # the lines of its list k
        x, y, top, block, n = self.rawlist(title, k)
        b = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_items"] + block * 24 * 22, 24 * 22)
        return [bytes(b[i * 22:i * 22 + 22]).split(b"\0")[0].decode("latin-1") for i in range(n)]

    def choose(self, title, line, k=0, settle=40):          # a click on a line of its list (one that is shown)
        x, y, top, block, n = self.rawlist(title, k)
        w = self.win(title)
        self.click((w[0] + x + 3) * self.col(), self.top(title) + y + 1 + (line - top) * 9 + 4, settle)

    def text(self, title, k=0):         # the same as text, inverse or not
        return ["".join(chr(v & 127) if v & 127 >= 32 else "~" for v in r) for r in self.grid(title, k)]

    GREEK = [chr(c) for c in range(0x391, 0x3AA)] + [chr(c) for c in range(0x3B1, 0x3CA)] + list("άέήίόύώ")

    def page(self, title, k=0):         # a styled grid of its (ctl_sgrid): its text, Greek too, and the styles of its cells
        import keep
        n, c = [(n, c) for n, c in enumerate(self.controls(title)) if c[0] == 5][k]
        p = keep.bank_ptr(self.s, self.desk("g_tbank") & 255)
        sat = 0xC00 + (self.raw(title)[44 + 45 * n + 11 + 3] - 1) * 2048
        rows = self.grid(title, k)
        st = [bytes(p[sat + r * c[4]:sat + r * c[4] + c[4]]) for r in range(c[5])]
        return ["".join(self.GREEK[(v & 127) - 32] if a & 16 else chr(v & 127) for v, a in zip(r, s)) for r, s in zip(rows, st)], [[a & 15 for a in s] for s in st]

    def top(self, title):               # where its controls begin, in lines of the screen
        e = self.raw(title)
        return self.win(title)[1] + 10 + (9 if e[3] else 0)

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

    def point(self, x, y):              # the pointer there (pixels of Mode 1, in every mode)
        for _ in range(20):
            p = self.desk("px"), self.desk("py")
            if p == (x, y):
                return
            self.mouse(x - p[0], p[1] - y)
            last = p
            for _ in range(60):
                self.s.frames(4)
                q = self.desk("px"), self.desk("py")
                if q != p and q == last:
                    break
                last = q

    def button(self, down, which=1):
        self.mouse(0, 0, which if down else 0)
        for _ in range(40):
            self.s.frames(2)
            if self.desk("g_mb") & 1 == (1 if down else 0):
                break
            self.s.cpc.write_ram(self.sym["MOUSE_EVT"], b"\x01")
        self.s.frames(4)

    def click(self, x, y, settle=40):
        self.point(x, y)
        self.button(1)
        self.button(0)
        self.s.frames(settle)

    def col(self):                      # a column of the desktop, in pixels of Mode 1
        return 8 if self.s.cpc.mode == 0 else 4

    def cell(self, title, row, col, k=0, settle=40):        # a click on a cell of its grid
        c = [c for c in self.controls(title) if c[0] == 5][k]
        w = self.win(title)
        self.click((w[0] + c[2] + col) * self.col() + self.col() // 2, self.top(title) + c[3] + row * 7 + 3, settle)

    def push(self, title, text, settle=60):                 # a click on its button with that text
        w = self.win(title)
        for c in self.controls(title):
            if c[0] == 2 and c[7] == text:
                self.click((w[0] + c[2] + 1) * self.col() + 2, self.top(title) + c[3] + 5, settle)
                return True
        return False

    def menu(self, title, k, item, settle=60):              # an item of a menu of the window's, both counted from 0
        import keep
        self.present()
        c, w = self.col(), self.win(title)
        p = keep.bank_ptr(self.s, self.desk("g_tbank") & 255)
        i = next(i for i in range(12) if (lambda e: e[0] and e[0] != 4 and bytes(e[18:44]).split(b"\0")[0].decode("latin-1").startswith(title))(
            self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)))
        names = [bytes(p[i * 256 + m * 64:i * 256 + m * 64 + 64]).split(b"\0")[0].split(b"|")[0].decode("latin-1") for m in range(4)]    # (what a window has not is as it was)
        self.click((w[0] + 2 + sum(len(t) + 2 for t in names[:k])) * c, w[1] + 14, 50)
        for st, t, e in self.windows():
            if st == 4:
                self.click((e[10] + 3) * c, e[12] + 2 + 10 * item + 4, settle)
                return True
        return False

    def shown(self, title):             # it is on the screen (a window is there before that, while its program fills it)
        e = self.raw(title)
        return bool(e) and e[0] == 3

    def close(self, title, settle=60):  # the box at the right of its title
        self.wait(lambda: self.shown(title), 60)
        x, y, w = self.win(title)[:3]
        self.click((x + w - 2) * self.col(), y + 4, settle)

    def start(self, name, settle=100):  # a program from the start menu, by the name it has there
        c = self.col()
        for _ in range(3):
            self.click(3 * c, 194, 60)
            i = self.desk("g_menu")
            if i < 12:
                break
        else:
            return False
        e = self.s.cpc.read_ram(self.data("desk") + self.dsyms["g_win"] + 512 * i, 512)
        self.click((e[10] + 6) * c, e[12] + 2 + 10 * self.apps.index(name) + 5, settle)
        return True

    def wait(self, test, n=80, step=25):
        for _ in range(n):
            try:
                ok = test()
            except (TypeError, IndexError):     # (another process lies over the desktop's memory just now)
                ok = False
            if ok:
                return True
            self.s.frames(step)
        return test()

    def idle(self, *names, n=1500):     # until these programs and the desktop sleep, and go on sleeping
        still, names = 0, [x.encode()[:8].ljust(8, b"\0") for x in names + ("desk",)]
        for _ in range(n):
            self.s.frames(2)
            busy = False
            for k in range(24):
                e = self.s.cpc.read_ram(self.sym["PROCTAB"] + 64 * k, 64)
                busy = busy or e[0] in (1, 2) and bytes(e[52:60]) in names
            still = 0 if busy else still + 1
            if still == 10:
                return True
        return False

    def shot(self, name):
        if self.shots:
            self.s.cpc.screenshot("%s.%s.png" % (self.shots, name), scale=2, aspect=True)

    def shell(self, cmd, n=400):        # a command on the second console: its screen's text
        s = self.s
        s.fkey(2)
        s.frames(100)
        if not self.on2:
            s.line("root")
            s.frames(40)
            s.line("lincpc")
            s.wait_for("root@lincpc")
            self.on2 = True
        s.line("clear")
        s.line(cmd)
        s.frames(n)
        t = s.screen()
        s.fkey(1)
        s.frames(150)
        return t

    def dialog(self, name):             # the desktop's file dialog: a name typed over the one it has, RETURN
        self.wait(lambda: self.data("deskopen") and (self.win("Save as") or self.win("Open")), 80)
        self.s.frames(100)
        self.s.type("\x7f" * 32, 5)
        self.s.frames(60)
        self.s.type(name + "\n", 5)
        self.wait(lambda: not self.data("deskopen"), 80)
        self.s.frames(100)
