#!/usr/bin/env python3
"""deskprof - where the time goes on the desktop: a profiler for desk and its programs.

    make profile-desk SCEN="notepad greek"            (notepad greek term md files mail win sheet sbhelp
                                                       dialog calc rows size mode0 mode2
                                                       chart chess cards mines, or: all)
    make profile-desk SCEN=notepad SAVE=before        keeps the numbers in build/prof/before.json
    make profile-desk SCEN=notepad COMPARE=before     the same again, beside those numbers
    CPCEMU_DIR=build/cpcemu1m python3 tools/deskprof.py [--top N] [--lines] [--timeline] [--save NAME]
                                                        [--compare NAME] SCENARIO ...
    ... tools/deskprof.py --screens DIR [--build DIR2] [--against DIR3] SCENARIO ...
                                                        no profile: the screen after each phase of the
                                                        scenarios into DIR (name_NN.scr, the clock aside,
                                                        and a PNG), with the programs of DIR2 instead of
                                                        build/desk; then compared with those of DIR3

--screens is how a change to desk's drawing is shown to leave every pixel as it was (plan item 168):
keep a copy of build/desk from before the change, play the scenarios against it and against the new
one, and compare (cp -r build/desk /tmp/old; ... --screens /tmp/a --build /tmp/old all; ...
--screens /tmp/b --against /tmp/a all).

It boots LinCPC in the 1MB headless emulator, installs the desktop from build/desk, starts it and
plays a scenario, stopping the machine every 0.4 ms to note which process runs and where: a function
of C (from the program's .map), a routine of desk's pic.asm, the kernel (build/lincpc.sym), or a
routine of the library, which is charged to the line of C that called it (the word on the stack).
For each phase of a scenario it prints how many frames passed until the screen stopped changing,
each process's time, desk's time by kind and the places that took most.

What a night of wrong numbers taught (plan items 128 to 130), and this tool therefore does:
  - every scenario runs in a machine of its own, booted for it: a scenario played after another
    one in the same session measured half as slow again;
  - a phase ends when the screen has been still for some seconds, not at the first pause: a file
    of Greek was still being drawn when the first measure of it had ended;
  - the taskbar's clock is not looked at: a minute that turns is not the program's work;
  - a phase that waits for a program to end looks at the process table, not only at the screen
    (the `mail` scenario: a still screen was a program that got no turns, plan item 134), and
    the time the scheduler spends copying areas that lie over each other is printed apart.
And what it cannot do: two builds of the same source differ by up to a second in a phase of ten
(how messages and time slices fall): compare a phase's work only when the difference is large, and
the frames of a key, which repeat, rather than a long opening.

A scenario is a function below, listed in SCENARIOS with the programs it needs: add one there.
Needs the emulator copy to give the stack pointer (tools/cpcemu576.sh 1m adds cpcemu_get_sp);
without it the library's routines stay under their own names.
"""
import bisect, ctypes, json, os, re, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
import cpctest, cc as cctest

B = os.path.join(ROOT, "build", "desk")
PROF = os.path.join(ROOT, "build", "prof")
STEP = 400                              # microseconds between two looks
LIBF = set("memset memcpy memmove memcmp memchr memrun memcspn memdiff memsum memcount strlen strcpy strcmp "
           "strchr strncmp strncpy grpack grunpack atoi".split())
# a program: its file in build/desk, its name in /usr/bin (the process's name), its start-menu line
PROGRAMS = {
    "notepad": ("DESKNOTE", "desknote", "desknote"),
    "files": ("DESKFILE", "deskfiles", "deskfiles"),
    "markdown": ("DESKMD", "deskmd", "deskmd /root/t.md"),
    "terminal": ("DESKTERM", "deskterm", "deskterm"),
    "zgreek": ("DESKNOTE", "desknote", "desknote /root/g.txt"),    # (the menu is in the names' order)
    "zlong": ("DESKNOTE", "desknote", "desknote /root/long"),       # (Notepad on 60 lines: the `size` scenario)
    "sheet": ("DESKCALC", "deskcalc", "deskcalc"),
    "chess": ("DESKCHES", "deskchess", "deskchess 7"),    # (the programs that draw in pixels: sdk/desk/pix.h)
    "cards": ("DESKSOL", "desksol", "desksol 1"),
    "mines": ("DESKMINE", "deskmines", "deskmines"),
    "mail": ("DESKMAIL", "deskmail", "deskmail"),       # (with `mail` itself, and a message to read)
    "sbhelp": ("SBHELP", "sbhelp", "sbhelp"),           # (with its book, build/sb/HELP.HLP)
    "calculator": ("CALCULAT", "calculator", "calculator"),
    "rows": ("DESKROWS", "deskrows", "deskrows"),       # (tools/deskrows.cpp, built here: a styled grid's rows)
}
MD = "# A heading\n\nSome **strong** text and *em* text, with `code` in it.\n\n" + "".join(
    "- item %d of the list, with a [link](http://x.org) and **bold** words\n" % k for k in range(1, 15))
LONG = "".join("line %d of a long text for Terminal, to see it scroll by\n" % k for k in range(60))
GREEK = "".join("Γραμμή %d: η γρήγορη καφέ αλεπού πηδά πάνω από το σκυλί\n" % k for k in range(1, 19))


def quiet(cmd, **kw):
    subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **kw)


def load_map(path):
    """a program's .map: per part its functions and lines by offset, and where its part records are"""
    parts, lines, rec, part, data = {}, {}, 0, -1, {}
    if not os.path.exists(path):        # (a program in assembler, tools/mklx.py: no map; its time is its own)
        return {0: [(0, "(assembler)")]}, {0: []}, 0, {}
    for l in open(path, encoding="latin1"):
        if l.startswith("P "):
            part = int(l[2:]); parts[part] = []; lines[part] = []
        elif l.startswith("f ") and part >= 0:
            parts[part].append((int(l[2:6], 16), l.split()[2]))
        elif l.startswith("l ") and part >= 0:
            f = l.split(); lines[part].append((int(f[1], 16), "%s:%s" % (f[2], f[3])))
        elif l.startswith("R "):
            rec = int(l[2:6], 16)
        elif l.startswith("g "):        # (data: D: in a program of parts, else after the code, in
            f = l.split()               # the list of functions too)
            if f[1].startswith("D:") or f[2] not in data:
                data[f[2]] = int(f[1].split(":")[1], 16)
    for v in list(parts.values()) + list(lines.values()):
        v.sort()
    return parts, lines, rec, data


def name_of(t, a):
    i = bisect.bisect_right(t, (a, "\xff")) - 1
    return t[i][1] if i >= 0 else "?"


class Desk:
    """a machine with the desktop running and the programs of one scenario in its start menu"""

    def __init__(self, apps, work, rc=None):
        self.apps = sorted(apps)
        os.makedirs(work, exist_ok=True)
        dsk = os.path.join(work, "a.dsk"); shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "MORE", "HELLO")
        discs = []                      # (as many as the programs want: 170K on each)

        def disc():
            f = os.path.join(work, "b%d.dsk" % len(discs))
            if os.path.exists(f):
                os.remove(f)
            quiet(["iDSK", os.path.basename(f), "-n"], cwd=work)
            discs.append([f, 0])
        files = {"DESKMOD": os.path.join(B, "kmod.bin"), "DESK": os.path.join(B, "DESK"),
                 "STARTX": os.path.join(B, "STARTX")}
        two = os.path.exists(os.path.join(B, "DESK.1"))     # (desk in two files: plan item 175)
        if two:
            files["DESK.1"] = os.path.join(B, "DESK.1")
        if "rows" in self.apps:         # (the profiler's own program: not in a package, built now)
            quiet([sys.executable, "tools/lcc.py", "tools/deskrows.cpp", "-o", os.path.join(B, "DESKROWS"),
                   "--pages", "8"], cwd=ROOT)
        for a in self.apps:
            files[PROGRAMS[a][0]] = os.path.join(B, PROGRAMS[a][0])
        if "mail" in self.apps:
            files["MAIL"] = os.path.join(ROOT, "build", "MAIL")     # (the Makefile's; build/desk has the desk test's)
        if "sbhelp" in self.apps:
            files["HELP.HLP"] = os.path.join(ROOT, "build", "sb", "HELP.HLP")
        if "notepad" in self.apps:      # (its File, Open: the desktop's file dialog, a program of its own)
            files["DESKOPEN"] = os.path.join(B, "DESKOPEN")
        for name, text in (("T.MD", MD), ("G.TXT", GREEK), ("LONG.TXT", LONG)):
            b = text.encode(); files[name] = os.path.join(work, name)
            open(files[name], "wb").write(b + b"\x1a" * (-len(b) % 128))
        on_disc, where = {}, {}
        for n, p in files.items():
            if p != os.path.join(work, n):
                shutil.copy(p, os.path.join(work, n))
            size = os.path.getsize(p) // 1024 + 2
            if not discs or discs[-1][1] + size > 170:
                disc()
            discs[-1][1] += size
            where[n.split(".")[0] if n != "DESK.1" else n] = len(discs) + 1
            quiet(["iDSK", discs[-1][0], "-i", os.path.join(work, n), "-t", "2"])
        # (iDSK gives some files the type .A, by what their first bytes look like: the names as they are)
        listing = ""
        for f, _ in discs:
            listing += subprocess.run(["iDSK", f, "-l"], capture_output=True, text=True).stdout
        for l in listing.splitlines():
            m = re.match(r"^([A-Z0-9]+) *\.([A-Z0-9 ]{0,3}) +\d+ *$", l)
            if m:
                ext = m.group(2).strip()
                if ext != "1":          # (a program's second file: by its own name, below)
                    on_disc.setdefault(m.group(1), (m.group(1) + ("." + ext if ext else "")).lower())
        for n in files:
            if n.split(".")[0] not in on_disc:
                sys.exit("deskprof: %s did not get onto the disc:\n%s" % (n, listing))
        on_disc["DESK.1"] = "desk.1"
        self.s = s = cctest.login(dsk)
        self.sym = s.sym
        cmds = ["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk", "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps"]

        def cp(n, to):                  # (with the disc it is on in the drive)
            now = [c for c in cmds if isinstance(c, int)]
            if not now or now[-1] != where[n]:
                cmds.append(where[n])
            cmds.append("cp /media/fd0/%s %s" % (on_disc[n], to))
        cp("DESKMOD", "/usr/lib/desk/kmod.bin")
        cp("DESK", "/usr/bin/desk")
        if two:
            cp("DESK.1", "/usr/bin/desk.1; chmod 755 /usr/bin/desk.1")
        cp("STARTX", "/usr/bin/startx")
        cp("T", "/root/t.md")
        cp("G", "/root/g.txt")
        cp("LONG", "/root/long")
        done = set()
        for a in self.apps:
            f, binname, line = PROGRAMS[a]
            if f not in done:
                cp(f, "/usr/bin/%s" % binname); done.add(f)
        if "mail" in self.apps:
            cp("MAIL", "/usr/bin/mail")
        if "sbhelp" in self.apps:
            cmds.append("mkdir /usr/share/sb")
            cp("HELP", "/usr/share/sb/help.hlp")
        if "notepad" in self.apps:
            cp("DESKOPEN", "/usr/bin/deskopen")
        cmds += [1, "chmod 755 /usr/bin/*"]
        if "mail" in self.apps:
            cmds += ["mail --setup", "echo Meet at one. | mail -s Lunch root"]
        for a in self.apps:
            for k, l in enumerate((a.capitalize(), "'/usr/bin/" + PROGRAMS[a][2] + "'", "notepad", "A")):
                cmds.append("echo %s %s /usr/share/desk/apps/%s" % (l, ">>" if k else ">", a))
        for i, c in enumerate(cmds):
            if isinstance(c, int):
                cctest.swap(s, dsk if c == 1 else discs[c - 2][0]); continue
            if not cctest.until(s, c, "i%d" % i, 9000):
                sys.exit("deskprof: this failed in the machine: %s\n%s" % (c, s.text()[-400:]))
        if rc and not cctest.until(s, "echo %s > /root/.deskrc" % rc, "rc"):
            sys.exit("deskprof: ~/.deskrc could not be written\n" + s.text()[-400:])
        if not cctest.until(s, "desk -k", "k"):
            sys.exit("deskprof: desk -k failed\n" + s.text()[-400:])
        s.line("startx", settle=0)
        for _ in range(60):
            s.frames(25)
            if s.cpc.mode == 1:
                break
        else:
            sys.exit("deskprof: the desktop did not start\n" + s.text()[-400:])
        s.frames(300)
        self.maps = {"desk": load_map(os.path.join(B, "DESK.map"))}
        for a in self.apps:
            self.maps[PROGRAMS[a][1][:8]] = load_map(os.path.join(B, PROGRAMS[a][0] + ".map"))    # (a process's
                                        # name is 8 characters)
        if "mail" in self.apps:
            self.maps["mail"] = load_map(os.path.join(ROOT, "build", "MAIL.map"))
        self.ksym = {}
        for l in open(os.path.join(ROOT, "build", "lincpc.sym")):
            f = l.split()
            if len(f) >= 3 and f[1].startswith("#") and f[2][0] == "B":
                self.ksym.setdefault(int(f[2][1:]), []).append((int(f[1][1:], 16), f[0]))
        for v in self.ksym.values():
            v.sort()
        tmp = tempfile.mkdtemp()                  # pic.asm's routines, by offset
        src = os.path.join(B, "pic.asm")        # (a build of another source has it beside it)
        quiet(["rasm", src if os.path.exists(src) else os.path.join(ROOT, "sdk", "desk", "pic.asm"), "-DBLORG=0", "-ob",
               os.path.join(tmp, "p.bin"), "-s", "-os", os.path.join(tmp, "p.sym")], cwd=ROOT)
        self.pic = sorted((int(l.split()[1][1:], 16), l.split()[0]) for l in open(os.path.join(tmp, "p.sym"))
                          if l.startswith("P_"))
        self.picsize = os.path.getsize(os.path.join(tmp, "p.bin"))
        shutil.rmtree(tmp)
        self.cache = {}
        import cpc as cpcmod
        try:
            self.getsp = cpcmod._lib.cpcemu_get_sp
            self.getsp.restype = ctypes.c_uint16; self.getsp.argtypes = [ctypes.c_void_p]
        except AttributeError:
            self.getsp = None
            print("deskprof: no cpcemu_get_sp in this emulator copy (tools/cpcemu576.sh 1m): "
                  "the library's routines stay under their own names")
        self.n = len(self.apps)
        self.timeline = False

    # ---- who runs, and where ----
    def proc_name(self, p):
        return self.s.cpc.read_ram(p + 52, 8).split(b"\0")[0].decode(errors="replace") if p else "-"

    def banks_of(self, name, p):
        """a process's data, and which bank holds which of its parts"""
        if name in self.cache:
            return self.cache[name]
        s = self.s
        area = 0x8000 + s.cpc.read_ram(p + 12, 1)[0] * 256
        parts, lines, rec, data = self.maps[name]
        base, bk = area, None
        if len(parts) > 1:
            # Its private memory, where the part records are (4 bytes each: RST #20, where the
            # loader put the part, its bank): found by the records themselves, at their offset
            mem = s.cpc.read_ram(area, 0xFF00 - area)
            n = len(parts)

            def recs_at(d):             # (before them, from the fifth byte on: the records of the
                if any(mem[d + o] != 0xE7 for o in range(4, rec, 4)):      # calls between parts)
                    return None
                r = mem[d + rec:d + rec + 4 * n]
                ok = len(r) == 4 * n and all(r[4 * k] == 0xE7 and 0x40 <= r[4 * k + 2] < 0x80 for k in range(n)) \
                    and len({r[4 * k + 3] for k in range(n)}) == n
                return r if ok else None
            r = recs_at(56)             # (a program's data starts at U_USER; looked for anywhere, a
            if r:                       # process that was starting gave records that were not its own)
                base = area + 56
                bk = {r[4 * k + 3]: (k, r[4 * k + 1] | r[4 * k + 2] << 8) for k in range(n)}
        if bk is None and len(parts) > 1:       # (not there yet: a process that starts, or the child
            return base, {}             # a program made, before it is the program it runs)
        self.cache[name] = (base, bk)
        return self.cache[name]

    def is_lib(self, fn):
        return fn.startswith("__") or fn.startswith("(") or fn in LIBF

    def sample(self, h, with_lines):
        s = self.s
        pc = s.cpc.pc; bank = s.cpc.read_ram(self.sym["CUR_BANK"], 1)[0]
        p = s.word(self.sym["CUR_PROC"]); who = self.proc_name(p)
        if pc < 0x4000:
            k = "LOW " + name_of(self.ksym[0], pc).split(".")[0]
        elif pc < 0x8000 and bank in (0xC4, 0xC5, 0xC6, 0xC7):
            k = "%s %s" % (("K1", "K2", "U1", "U2")[bank - 0xC4], name_of(self.ksym[bank - 0xC0], pc).split(".")[0])
        elif who in self.maps:
            base, bk = self.banks_of(who, p)
            parts, lines, rec, data = self.maps[who]
            if pc < 0x8000:
                q, at = (0, 0x4000) if bk is None else bk.get(bank, (None, 0))
                if q is None or pc < at:
                    k = "bank %02X" % bank
                else:
                    fn = name_of(parts[q], pc - at)
                    k = "C %s" % fn
                    if fn in data and bk is None:   # past the program's code: another bank's (the desktop's
                        fn = ""         # module, which the process calls)
                        k = "bank %02X" % bank
                    if fn and self.is_lib(fn):
                        k = "lib %s" % fn
                        if self.getsp:
                            sp = self.getsp(s.cpc._h)
                            for d in (0, 2, 4, 6):
                                ret = s.cpc.peek(sp + d) | s.cpc.peek(sp + d + 1) << 8
                                if at <= ret < 0x8000 and not self.is_lib(name_of(parts[q], ret - at)):
                                    k += " <- %s %s" % (name_of(parts[q], ret - at), name_of(lines[q], ret - at))
                                    break
                    elif fn and with_lines:
                        k += " " + name_of(lines[q], pc - at)
            else:
                k = "HIGH"
                if who == "desk":
                    gp = s.word(base + data["g_pic"])
                    if gp <= pc < gp + self.picsize:
                        k = "pic " + name_of(self.pic, pc - gp).split(".")[0]
        else:
            k = "code"
        h[(who, k)] = h.get((who, k), 0) + 1
        return who

    def profile(self, title, fn, with_lines=False):
        """runs fn() with the machine stopped every STEP microseconds -> the phase's numbers"""
        h = {}
        s = self.s; real = s.frames
        per = 20000 // STEP

        line = []                       # (the timeline: who ran, every fifth of a second)

        def fr(n=1):
            for _ in range(n * per):
                s.cpc.run_us(STEP)
                who = self.sample(h, with_lines)
                if not line or line[-1]["n"] >= 200000 // STEP:
                    line.append({"n": 0})
                line[-1]["n"] += 1
                line[-1][who] = line[-1].get(who, 0) + 1
        s.frames = fr
        try:
            result = fn()
        finally:
            s.frames = real
        ms = {}
        for (w, k), v in h.items():
            ms.setdefault(w, {})[k] = round(v * STEP / 1000.0, 1)
        if self.timeline:               # a letter a process, by its share of each fifth of a second
            names = sorted({w for b in line for w in b if w != "n" and w.isprintable()}, key=lambda w: w == "-")
            print("   timeline, 0.2 s a column, tenths of it: " + ", ".join(names))
            for w in names:
                print("   %-9s %s" % (w, "".join(".123456789#"[min(10, round(10 * b.get(w, 0) / b["n"]))] for b in line)))
        return {"title": title, "result": result, "ms": ms}

    def alive(self, name, busy=False):
        """is there such a process (busy: one that runs or is ready to)"""
        s, sym = self.s, self.sym
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[52:60].split(b"\0")[0] == name.encode() and (not busy or e[0] in (1, 2)):
                return True
        return False

    def areas(self):
        """where each live process has its private memory: 127 pages for them all (src/k2/area.asm)"""
        s, sym, out = self.s, self.sym, []
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[0] != sym.get("ST_ZOMBIE", 255) and e[13]:
                out.append((e[12], "%s %d-%d" % (e[52:60].split(b"\0")[0].decode(errors="replace"), e[12],
                                                 e[12] + e[13] - 1)))
        return ", ".join(t for _, t in sorted(out))

    # ---- the pointer, the screen, the menu ----
    def mouse(self, dx, dy, btn=None):
        s, sym = self.s, self.sym
        while dx or dy or btn is not None:
            old = s.cpc.read_ram(sym["MOUSE_DX"], 3)
            ox = old[0] - 256 if old[0] > 127 else old[0]; oy = old[1] - 256 if old[1] > 127 else old[1]
            sx = max(-100 - ox, min(100 - ox, dx)); sy = max(-100 - oy, min(100 - oy, dy))
            s.cpc.write_ram(sym["MOUSE_DX"], bytes([(ox + sx) & 255, (oy + sy) & 255, old[2] if btn is None else btn]))
            s.cpc.write_ram(sym["MOUSE_EVT"], b"\x01"); s.frames(1)
            dx -= sx; dy -= sy; btn = None

    def var(self, name, n=2, at=0):
        """n bytes of desk's variable `name` (from its offset at)"""
        s, sym = self.s, self.sym
        p = None
        for k in range(24):
            e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
            if e[0] and e[52:56] == b"desk" and e[56] == 0:
                p = sym["PROCTAB"] + 64 * k
        if p is None:
            sys.exit("deskprof: desk is not running any more")
        base, bk = self.banks_of("desk", p)
        return s.cpc.read_ram(base + self.maps["desk"][3][name] + at, n)

    def where(self):
        return int.from_bytes(self.var("px"), "little"), int.from_bytes(self.var("py"), "little")

    def windows(self):
        """the windows shown, back to front: (number, x, y, w, h) in bytes across and lines"""
        out = []
        for i in self.var("g_z", self.var("g_nz", 1)[0]):
            b = self.var("g_win", 18, 512 * i)
            if b[0] == 3:
                out.append((i,) + tuple(int.from_bytes(b[10 + 2 * k:12 + 2 * k], "little") for k in range(4)))
        return out

    def click_at(self, x, y, still=60):
        """a click at byte x, line y -> frames until the screen's last change"""
        self.point(4 * x + 1, y); self.s.frames(5); self.click()
        return "last change after %d frames" % (self.settle(3000, still)[1])

    def point(self, x, y):
        s = self.s
        for _ in range(20):
            p = self.where()
            if p == (x, y):
                return
            self.mouse(x - p[0], p[1] - y)
            moved = False; last = p
            for _ in range(150):
                s.frames(4); q = self.where(); moved = moved or q != p
                if moved and q == last:
                    break
                last = q

    def click(self):
        self.mouse(0, 0, 1); self.s.frames(2); self.mouse(0, 0, 0)

    def press(self):
        """the button down, and desk knows (an event at the end of one of its turns wakes nothing: again)"""
        self.mouse(0, 0, 1)
        for _ in range(25):
            self.s.frames(2)
            if self.var("g_mb", 1)[0] & 1:
                return
            self.s.cpc.write_ram(self.sym["MOUSE_EVT"], b"\x01")

    def cols(self):
        """the bytes of the screen in a column of the desktop: 2 in Mode 0"""
        return 2 if self.s.cpc.mode == 0 else 1

    def screen(self):
        """the screen's bytes without the taskbar's clock (a minute that turns is not the program's)"""
        b = bytearray(self.s.screen_ram()[:0x4000])
        c0 = 67 if self.s.cpc.mode == 0 else 73         # (Mode 0: its six columns are twelve bytes)
        for y in range(189, 200):
            a = (y // 8) * 80 + (y % 8) * 0x800
            b[a + c0:a + 80] = bytes(80 - c0)
        return bytes(b)

    def settle(self, limit=6000, still=150):
        """frames until the screen first changes, and until its last change before `still` frames of rest"""
        first = None; last = 0; prev = self.screen()
        for f in range(1, limit):
            self.s.frames(1); now = self.screen()
            if now != prev:
                if first is None:
                    first = f
                last = f; prev = now
            elif first is not None and f - last >= still:
                break
            elif first is None and f >= still * 4:
                break
        return first, last

    def launch(self, app, still=150):
        """the program from the start menu -> frames from the click to the screen's last change"""
        k = self.apps.index(app)
        self.point(8, 195); self.s.frames(10); self.click(); self.s.frames(40)
        self.point(12, 189 - (10 * (self.n + 1) + 4) + 2 + 10 * k + 4); self.s.frames(10)
        self.click()
        return self.settle(6000, still)

    def keys(self, text, still=25):
        out = []
        for ch in text:
            self.s.press(ord(ch)); out.append(self.settle(900, still)[1])
        return out


# ---- the scenarios: (programs, function(desk, run)); run(title, fn) measures a phase ----
def sc_notepad(d, run):
    d.launch("notepad")
    run("20 keys in an empty Notepad", lambda: frames_of(d.keys("the quick brown fox ")))


def sc_greek(d, run):
    run("Notepad opened on 18 lines of Greek", lambda: "last change %d frames after the click" % d.launch("zgreek")[1])
    run("8 keys at the start of a Greek line", lambda: frames_of(d.keys("abcdefgh")))


def sc_term(d, run):
    d.launch("terminal")

    def cat():
        d.s.type("cat /root/long\n")
        r = "last change after %d frames" % d.settle(6000, 100)[1]
        d.s.cpc.screenshot(os.path.join(PROF, "work", "term.png"), scale=2, aspect=True)    # (to see that
        return r                                # it was the file, not "No such file": plan item 130)
    run("Terminal: cat of 60 lines", cat)


def sc_md(d, run):
    d.launch("markdown")

    def page():
        d.s.ctrl("p")
        return "last change after %d frames" % d.settle(3000, 100)[1]
    run("Markdown: the page of a file (CTRL+P)", page)


def sc_files(d, run):
    run("Files opened on /root", lambda: "last change %d frames after the click" % d.launch("files")[1])


def sc_win(d, run):
    """the windows themselves: what desk draws when one comes to the front, moves, closes"""
    d.launch("files"); d.launch("notepad")
    ws = d.windows()
    if len(ws) != 2:
        sys.exit("deskprof: two windows were to be open, there are %r" % (ws,))
    (bi, bx, by, bw, bh), (fi, fx, fy, fw, fh) = ws
    def bare(a, b):                             # a place of window a that b does not cover (not the
        return next(((x, y) for y in range(a[2] + 1, a[2] + a[4] - 2, 2)    # boxes of its title)
                     for x in range(a[1] + 1, a[1] + a[3] - 11)
                     if not (b[1] <= x < b[1] + b[3] and b[2] <= y < b[2] + b[4])), None)
    spot = bare(ws[0], ws[1])
    if not spot:
        sys.exit("deskprof: the window behind is all covered: %r" % (ws,))
    print("   windows, back to front: %r" % (ws,))
    run("the window behind brought to the front (a click in it)", lambda: d.click_at(*spot))
    run("and the other one again", lambda: d.click_at(*bare(ws[1], ws[0])))

    def drag():
        i, x, y, w, h = d.windows()[-1]
        d.point(4 * (x + 3) + 1, y + 4); d.s.frames(5)
        d.mouse(0, 0, 1); d.s.frames(5)
        for _ in range(8):                      # (8 bytes left or right, 16 lines up or down: where there is room)
            d.mouse(4 if x + w + 8 <= 80 else -4, -2 if y + h + 16 <= 189 else 2); d.s.frames(1)
        d.s.frames(5); d.mouse(0, 0, 0)
        r = "last change after %d frames" % d.settle(3000, 60)[1]
        if d.windows()[-1][1:3] == (x, y):
            sys.exit("deskprof: the window did not move")
        return r
    run("the window in front moved by 8 bytes and 16 lines", drag)
    run("the start menu opened", lambda: d.click_at(2, 195))
    run("the start menu closed", lambda: d.click_at(2, 195))
    run("desktop 2 on the screen (empty)", lambda: d.click_at(67, 195))
    run("desktop 1 again (two windows drawn)", lambda: d.click_at(65, 195))

    def close():
        i, x, y, w, h = d.windows()[-1]
        r = d.click_at(x + w - 2, y + 4)
        if len(d.windows()) != 1:
            sys.exit("deskprof: the window did not close")
        d.s.cpc.screenshot(os.path.join(PROF, "work", "win.png"), scale=2, aspect=True)
        return r
    run("the window in front closed (its box)", close)


def sc_sheet(d, run):
    """Spreadsheet: its grid, the cell chosen moved, numbers typed, a screen further down"""
    run("Spreadsheet opened, empty", lambda: "last change %d frames after the click" % d.launch("sheet")[1])

    def moves(code, n):
        out = []
        for _ in range(n):
            d.s.press(code); out.append(d.settle(900, 30)[1])
        return frames_of(out)
    run("the cell chosen moved down, 6 times", lambda: moves(cpctest.K_DOWN, 6))
    run("and to the right, 6 times", lambda: moves(cpctest.K_RIGHT, 6))

    def typed():
        out = []
        for k in range(6):
            for ch in "12%d" % k:
                d.s.press(ord(ch)); d.settle(900, 20)
            d.s.press(0x0D); out.append(d.settle(900, 30)[1])
        d.s.cpc.screenshot(os.path.join(PROF, "work", "sheet.png"), scale=2, aspect=True)
        return "frames a RETURN after a number: %.1f %s" % (sum(out) / len(out), out)
    run("6 numbers typed, RETURN after each", typed)
    run("12 rows down: the sheet scrolls", lambda: moves(cpctest.K_DOWN, 12))


def sc_mail(d, run):
    run("Mail opened on the local mailbox", lambda: "last change %d frames after the click" % d.launch("mail", 400)[1])
    print("   areas: " + d.areas())

    def read():                         # (until `mail` rests, not until the screen does: with its
        d.s.press(0x0D)                 # area over desk's it once made no progress for minutes, the
        prev = d.screen(); last = f = 0  # screen still all the while: plan item 134)
        while f < 15000:
            d.s.frames(1); f += 1; now = d.screen()
            if now != prev:
                last = f; prev = now
            elif f - last >= 400 and not d.alive("mail", True):
                break
        r = "last change after %d frames%s" % (last, " (and mail still at work)" if d.alive("mail", True) else "")
        d.s.cpc.screenshot(os.path.join(PROF, "work", "mail.png"), scale=2, aspect=True)
        return r
    run("Mail: a message read (RETURN)", read)
    print("   areas: " + d.areas())


def sc_sbhelp(d, run):
    """SuperBASIC's help: the contents, names looked for as they are typed, a page, the text of every page"""
    run("the help opened: its contents page", lambda: "last change %d frames after the click" % d.launch("sbhelp")[1])
    run("3 letters typed: the names that have them", lambda: frames_of(d.keys("spr", 60)))

    def enter():
        d.s.press(0x0D)
        return "last change after %d frames" % d.settle(3000, 100)[1]
    run("RETURN: the first of them, a page", enter)

    def text():                         # (no name has "wall": the list's only link is the text of every page)
        for ch in "wall":
            d.s.press(ord(ch)); d.settle(900, 60)
        d.s.press(0x0D)
        f = d.settle(6000, 150)[1]
        d.s.cpc.screenshot(os.path.join(PROF, "work", "sbhelp.png"), scale=2, aspect=True)
        return "last change after %d frames" % f
    run("a text looked for in every page (57K)", text)


def sc_dialog(d, run):
    """the file dialog (deskopen): Notepad's File, Open until its list of /root is drawn; ESC; again"""
    d.launch("notepad")
    ws = d.windows()
    if len(ws) != 1:
        sys.exit("deskprof: Notepad's window was to be open, there are %r" % (ws,))
    i, x, y, w, h = ws[0]

    def opened():
        d.point((x + 1) * 4, y + 10 + 4); d.s.frames(10); d.click(); d.s.frames(60)
        d.point((x + 2) * 4, y + 10 + 9 - 1 + 2 + 10 + 4); d.s.frames(10); d.click()
        f = d.settle(3000, 150)[1]
        if len(d.windows()) != 2:
            d.s.cpc.screenshot(os.path.join(PROF, "work", "dialog.png"), scale=2, aspect=True)
            sys.exit("deskprof: the dialog did not open: %r" % (d.windows(),))
        return "last change %d frames after the click" % f
    run("File, Open: the dialog with the files of /root", opened)

    def closed():
        d.s.press(27)
        return "last change after %d frames" % d.settle(3000, 100)[1]
    run("ESC: the dialog closed, Notepad again", closed)
    run("File, Open a second time", opened)
    d.s.cpc.screenshot(os.path.join(PROF, "work", "dialog.png"), scale=2, aspect=True)


def sc_calc(d, run):
    """Calculator: opened, a sum typed, a root"""
    run("Calculator opened", lambda: "last change %d frames after the click" % d.launch("calculator")[1])
    run("12 keys of a sum", lambda: frames_of(d.keys("123+456*789=", 40)))


def sc_rows(d, run):
    """a styled grid's rows (tools/deskrows.cpp): 24 rows of 56 cells in every style, all drawn again at a key;
    desk's time by 6 x 24 is what a row costs it (plan item 168)"""
    d.launch("rows")
    run("24 styled rows drawn again, 6 times", lambda: frames_of(d.keys("abcdef", 100)))
    d.s.cpc.screenshot(os.path.join(PROF, "work", "rows.png"), scale=2, aspect=True)


def sc_size(d, run):
    """a window's size (plan items 172, 178): Notepad on 60 lines made the whole desktop by the box in its
    title and back, let go at the left side of the screen, its right edge dragged"""
    d.launch("zlong")

    def box():
        i, x, y, w, h = d.windows()[-1]
        r = d.click_at(x + w - 11, y + 4, 100)
        if d.windows()[-1][1:] == (x, y, w, h):
            sys.exit("deskprof: the window kept its size: %r" % (d.windows(),))
        return r
    run("Notepad's window made the whole desktop (the box in its title)", box)
    run("and back to its own size", box)

    def held(px, py, to):               # the button down at a place, let go at another
        i, x, y, w, h = d.windows()[-1]
        d.point(px, py); d.s.frames(5)
        d.press(); d.s.frames(5)
        d.point(*to); d.s.frames(5)
        d.mouse(0, 0, 0)
        r = "last change after %d frames" % d.settle(3000, 100)[1]
        if d.windows()[-1][1:] == (x, y, w, h):
            sys.exit("deskprof: the window is as it was: %r" % (d.windows(),))
        return r

    def side():
        i, x, y, w, h = d.windows()[-1]
        return held(4 * (x + 3) + 1, y + 4, (0, 100))
    run("its title let go at the left side of the screen: that half of the desktop", side)

    def edge():
        i, x, y, w, h = d.windows()[-1]
        return held(4 * (x + w - 1) + 1, y + 60, (4 * (x + w + 15) + 1, y + 60))
    run("its right edge dragged 16 columns to the right", edge)
    d.s.cpc.screenshot(os.path.join(PROF, "work", "size.png"), scale=2, aspect=True)


def sc_mode(d, run, n, desktop):
    """the desktop in another mode (plan items 170, 171): desktop 2 is in Mode 0 and desktop 3 in Mode 2
    (~/.deskrc); there, Notepad and Files opened, keys typed, a window to the front, moved, and back"""
    def go(col, mode):                  # (a column of the desktop that is on the screen)
        r = d.click_at(col * d.cols(), 195, 100)
        if d.s.cpc.mode != mode:
            sys.exit("deskprof: the screen is in Mode %d, not %d" % (d.s.cpc.mode, mode))
        return r
    run("desktop %d on the screen: Mode %d (empty)" % (desktop, n), lambda: go(67 if desktop == 2 else 70, n))
    c = d.cols()
    run("Notepad opened there", lambda: "last change %d frames after the click" % d.launch("notepad")[1])
    run("20 keys in it", lambda: frames_of(d.keys("the quick brown fox ")))
    run("Files opened there", lambda: "last change %d frames after the click" % d.launch("files")[1])
    ws = d.windows()
    if len(ws) != 2:
        sys.exit("deskprof: two windows were to be open, there are %r" % (ws,))

    def bare(a, b):                             # a place of window a on the desktop that b does not cover
        return next(((x, y) for y in range(a[2] + 12, a[2] + a[4] - 2, 2)
                     for x in range(max(a[1] + 1, 0), min(a[1] + a[3] - 1, 80 // c))
                     if not (b[1] <= x < b[1] + b[3] and b[2] <= y < b[2] + b[4])), None)
    spot = bare(ws[0], ws[1])
    if not spot:
        sys.exit("deskprof: the window behind is all covered: %r" % (ws,))
    print("   windows, back to front: %r" % (ws,))
    run("the window behind brought to the front (a click in it)", lambda: d.click_at(spot[0] * c, spot[1]))

    def drag():
        i, x, y, w, h = d.windows()[-1]
        d.point(4 * c * (max(x, 0) + 3) + 1, y + 4); d.s.frames(5)
        d.press(); d.s.frames(5)
        d.mouse(-16 * c if x >= 4 else 16 * c, -16 if y + h + 16 <= 189 else 16); d.s.frames(10)    # (down, if
                                                # there is room: the top of the screen would make it a half)
        d.mouse(0, 0, 0)
        r = "last change after %d frames" % d.settle(3000, 60)[1]
        if d.windows()[-1][1:3] == (x, y):
            sys.exit("deskprof: the window did not move")
        return r
    run("the window in front moved by 4 columns and 16 lines", drag)
    d.s.cpc.screenshot(os.path.join(PROF, "work", "mode%d.png" % n), scale=2, aspect=True)
    run("desktop 1 again: Mode 1", lambda: go(26 if n == 0 else 66, 1))


def sc_mode0(d, run):
    sc_mode(d, run, 0, 2)


def sc_mode2(d, run):
    sc_mode(d, run, 2, 3)


# the programs that draw in pixels (plan item 208)
def last_win(d):                        # the window in front (a large program may lie over desk's memory just now)
    for _ in range(100):
        if d.windows():
            return d.windows()[-1]
        d.s.frames(5)
    sys.exit("deskprof: no window is there")


def menu(d, m, k):                      # item k of the menu whose title begins at column m of the bar, the last window's
    i, x, y, w, h = last_win(d)
    d.point(4 * (x + 1 + m + 1), y + 14); d.s.frames(5); d.click(); d.s.frames(60)
    d.point(4 * (x + 1 + m + 2), y + 20 + 10 * k + 4); d.s.frames(5); d.click()
    return "last change after %d frames" % d.settle(3000, 100)[1]


def sc_chart(d, run):
    """Spreadsheet's charts: made, a cell changed, moved, the sheet scrolled under it"""
    d.launch("sheet")
    i, x, y, w, h = last_win(d)
    cell = lambda r, c: d.click_at(x + 1 + 3 + 9 * c + 4, y + 19 + 14 + 7 * (2 + r) + 3, 30)
    for r, row in enumerate((" North South East", "Jan 120 80 45", "Feb 150 95 60", "Mar 90 130 75", "Apr 180 110 20", "May 210 60 88")):
        cell(r, 0)
        for v in row.split(" "):
            d.s.type(v + "\t"); d.settle(900, 30)
    cell(2, 1)
    run("a chart of 15 numbers made, columns", lambda: menu(d, 12, 0))

    def put(v):
        cell(2, 1); d.s.type(v); d.settle(900, 30)
        d.s.type("\t")
        return "last change after %d frames" % d.settle(2000, 60)[1]
    run("a cell of it changed", lambda: put("170"))
    d.click_at(x + 1 + 3 + 40, y + 19 + 14 + 7 * 10 + 3, 60)
    run("lines", lambda: menu(d, 12, 2))
    run("a pie", lambda: menu(d, 12, 3))

    def drag():
        d.point(4 * (x + 1 + 3 + 40), y + 19 + 14 + 7 * 10 + 3); d.s.frames(5)
        d.mouse(0, 0, 1); d.s.frames(5)
        for _ in range(8):
            d.mouse(-8, -2); d.s.frames(2)
        d.s.frames(5); d.mouse(0, 0, 0)
        return "last change after %d frames" % d.settle(3000, 60)[1]
    run("it is moved by 16 columns and 16 lines", drag)
    cell(15, 0)

    def down():
        out = []
        for _ in range(4):
            d.s.press(cpctest.K_DOWN); out.append(d.settle(900, 30)[1])
        return frames_of(out)
    run("the sheet scrolls under it, 4 rows", down)
    d.s.cpc.screenshot(os.path.join(PROF, "work", "chart.png"), scale=2, aspect=True)


def sc_chess(d, run):
    run("Chess opened", lambda: "last change %d frames after the click" % d.launch("chess")[1])
    run("two players: the board anew", lambda: menu(d, 0, 2))
    run("e2: the man chosen, where it may go", lambda: frames_of(d.keys("e2")))
    run("e4: it moves", lambda: frames_of(d.keys("e4")))
    run("g8, f6", lambda: frames_of(d.keys("g8f6")))


def sc_cards(d, run):
    run("Solitaire opened", lambda: "last change %d frames after the click" % d.launch("cards")[1])
    run("a new game", lambda: menu(d, 0, 0))
    i, x, y, w, h = last_win(d)
    run("three cards turned from the stock", lambda: [d.click_at(x + 4, y + 30, 40) for _ in range(3)][-1])


def sc_mines(d, run):
    run("Mines opened", lambda: "last change %d frames after the click" % d.launch("mines")[1])
    run("a field of 30 x 16", lambda: menu(d, 0, 3))
    i, x, y, w, h = last_win(d)
    run("a square opened, maybe many", lambda: d.click_at(x + w // 2, y + h // 2))


def frames_of(out):
    return "frames a key: %.1f %s" % (sum(out) / len(out), out)


SCENARIOS = {
    "notepad": (["notepad"], sc_notepad),
    "greek": (["zgreek"], sc_greek),
    "term": (["terminal"], sc_term),
    "md": (["markdown"], sc_md),
    "files": (["files"], sc_files),
    "mail": (["mail"], sc_mail),
    "sheet": (["sheet"], sc_sheet),
    "win": (["files", "notepad"], sc_win),
    "sbhelp": (["sbhelp"], sc_sbhelp),
    "dialog": (["notepad"], sc_dialog),
    "calc": (["calculator"], sc_calc),
    "rows": (["rows"], sc_rows),
    "size": (["zlong"], sc_size),
    "chart": (["sheet"], sc_chart),
    "chess": (["chess"], sc_chess),
    "cards": (["cards"], sc_cards),
    "mines": (["mines"], sc_mines),
    "mode0": (["files", "notepad"], sc_mode0, "mode 1 0 2 1"),
    "mode2": (["files", "notepad"], sc_mode2, "mode 1 0 2 1"),
}


def kinds(ms):
    out = {}
    for k, v in ms.items():
        kind = k.split()[0]
        kind = "kernel" if kind in ("LOW", "K1", "K2", "U1", "U2") else kind
        out[kind] = out.get(kind, 0) + v
    return out


def report(ph, top, old=None):
    print("== %s: %s" % (ph["title"], ph["result"]))
    if old:
        print("   (%s: %s)" % (old["title"] if old["title"] != ph["title"] else "before", old["result"]))
    tot = {w: sum(v.values()) for w, v in ph["ms"].items()}
    otot = {w: sum(v.values()) for w, v in old["ms"].items()} if old else {}
    print("   " + ", ".join("%s %s%.0f ms" % (w or "?", "%.0f -> " % otot[w] if w in otot else "", v)
                            for w, v in sorted(tot.items(), key=lambda x: -x[1]) if w.isprintable() and v >= 1))
    def copied(p):                      # areas that lie over each other (src/k2/area.asm): the scheduler's
        return sum(v for k, v in p["ms"].get("-", {}).items()      # copies, with no process running
                   if k in ("LOW FAR_WR", "LOW FAR_RD", "LOW PG_ENTER", "LOW PG_LEAVE") or k.startswith("U2 AS_"))
    if copied(ph) >= 20 or old and copied(old) >= 20:
        print("   areas copied in and out: %s%.0f ms" % ("%.0f -> " % copied(old) if old else "", copied(ph)))
    for w in sorted(tot, key=lambda w: -tot[w]):
        if w in ("-", "init") or not w.isprintable() or tot[w] < 20:
            continue
        kd = kinds(ph["ms"][w]); okd = kinds(old["ms"].get(w, {})) if old else {}
        print("   %s by kind: %s" % (w, ", ".join("%s %s%.0f" % (k, "%.0f -> " % okd[k] if k in okd else "", v)
                                                  for k, v in sorted(kd.items(), key=lambda x: -x[1]))))
    rows = [(v, w, k) for w, d in ph["ms"].items() for k, v in d.items() if w != "-" and w.isprintable()]
    if old:
        olds = {(w, k): v for w, d in old["ms"].items() for k, v in d.items()}
        news = {(w, k): v for v, w, k in rows}
        diff = sorted(((news.get(key, 0) - olds.get(key, 0), key) for key in set(olds) | set(news)
                       if key[0] != "-" and key[0].isprintable()), key=lambda x: -abs(x[0]))
        for dv, (w, k) in diff[:top]:
            print("   %7.1f -> %7.1f ms  %-10s %s" % (olds.get((w, k), 0), news.get((w, k), 0), w, k))
    else:
        for v, w, k in sorted(rows, reverse=True)[:top]:
            print("   %7.1f ms  %-10s %s" % (v, w, k))
    sys.stdout.flush()


def play(names, out, against):
    """the scenarios without a profile: the screen after each phase into `out`; compared with `against`"""
    os.makedirs(out, exist_ok=True)
    made = []
    for name in names:
        apps, fn = SCENARIOS[name][:2]
        d = Desk(apps, os.path.join(out, "work_" + name), SCENARIOS[name][2] if len(SCENARIOS[name]) > 2 else None)
        k = [0]

        def snap():
            f = "%s_%02d" % (name, k[0]); k[0] += 1
            open(os.path.join(out, f + ".scr"), "wb").write(d.screen())
            d.s.cpc.screenshot(os.path.join(out, f + ".png"), scale=2, aspect=True)
            made.append(f + ".scr")

        def run(title, f):
            r = f()
            d.settle(600, 100)
            snap()
            print("%s %d: %s: %s" % (name, k[0] - 1, title, r)); sys.stdout.flush()
        snap()
        fn(d, run)
        d.settle(600, 100)
        snap()
    if not against:
        return 0
    diff = [f for f in made if not os.path.exists(os.path.join(against, f))
            or open(os.path.join(against, f), "rb").read() != open(os.path.join(out, f), "rb").read()]
    print("deskprof: %d screens, %s" % (len(made), "all as in %s" % against if not diff
                                        else "DIFFERENT from %s: %s" % (against, " ".join(diff))))
    return 1 if diff else 0


def main():
    args = sys.argv[1:]
    top, with_lines, save, compare, names, timeline = 25, False, None, None, [], False
    screens, against = None, None
    while args:
        a = args.pop(0)
        if a == "--top": top = int(args.pop(0))
        elif a == "--screens": screens = args.pop(0)
        elif a == "--against": against = args.pop(0)
        elif a == "--build": globals()["B"] = os.path.abspath(args.pop(0))
        elif a == "--lines": with_lines = True
        elif a == "--timeline": timeline = True
        elif a == "--save": save = args.pop(0)
        elif a == "--compare": compare = args.pop(0)
        elif a == "all": names += list(SCENARIOS)
        elif a in SCENARIOS: names.append(a)
        else:
            sys.exit("deskprof: no scenario %r (there are: %s, all)" % (a, " ".join(SCENARIOS)))
    if not names:
        sys.exit(__doc__)
    for n in (save, compare):
        if n and not re.fullmatch(r"[A-Za-z0-9_.-]+", n):
            sys.exit("deskprof: a name of letters and digits, not %r" % n)
    before = json.load(open(os.path.join(PROF, compare + ".json"))) if compare else {}
    results = {}
    if save and os.path.exists(os.path.join(PROF, save + ".json")):
        results = json.load(open(os.path.join(PROF, save + ".json")))
    if screens:
        return play(names, screens, against)
    for name in names:
        apps, fn = SCENARIOS[name][:2]
        print("---- %s ----" % name); sys.stdout.flush()
        d = Desk(apps, os.path.join(PROF, "work", name), SCENARIOS[name][2] if len(SCENARIOS[name]) > 2 else None)
        d.timeline = timeline
        phases = []

        def run(title, f):
            ph = d.profile(title, f, with_lines)
            old = next((o for o in before.get(name, []) if o["title"] == title), None)
            report(ph, top, old)
            phases.append(ph)
        fn(d, run)
        results[name] = phases
        if save:
            os.makedirs(PROF, exist_ok=True)
            json.dump(results, open(os.path.join(PROF, save + ".json"), "w"), indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main())
