#!/usr/bin/env python3
"""Headless test driver for LinCPC.

Boots dist/lincpc.dsk in a headless CPC 6128 (floooh/chips based emulator in
~/cpcemu, overridable with CPCEMU_DIR), reads the Mode 2 screen back as text
by matching the 8x8 cells against the kernel's own font, and types by queueing
key events straight into the kernel's keyboard ring.

    tools/cpctest.py boot [frames]      boot and print the screen
    tools/cpctest.py run  script.txt    run a scripted session (see run_script)

It has no M4, SYMBiFACE II or RAM expansion: it exercises the base 128K
system. The add-on hardware is tested in Retro Virtual Machine (tools/rvm.sh).
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.environ.get("CPCEMU_DIR", os.path.expanduser("~/cpcemu")))

from cpc import CPC  # noqa: E402

MOD_SHIFT, MOD_CTRL, MOD_COPY = 1, 2, 4
K_UP, K_DOWN, K_LEFT, K_RIGHT, K_CLR, K_F0 = 0x80, 0x81, 0x82, 0x83, 0x84, 0x90


def load_symbols(path=None):
    path = path or os.path.join(ROOT, "build", "lincpc.sym")
    sym = {}
    for line in open(path):
        parts = line.split()
        if len(parts) >= 2 and parts[1].startswith("#"):
            sym[parts[0].upper()] = int(parts[1][1:], 16)
    return sym


class LinCPC:
    def __init__(self, dsk=None, boot=True, verbose=False):
        self.sym = load_symbols()
        self.cpc = CPC()
        self.verbose = verbose
        self.dsk = dsk or os.path.join(ROOT, "dist", "lincpc.dsk")
        self.keymap = None
        if boot:
            self.boot()

    # ---- booting ---------------------------------------------------------
    def boot(self, max_frames=6000):
        c = self.cpc
        c.run_frames(150)
        c.insert_disc(self.dsk)
        c.type_text('RUN"LINCPC\n')
        # the kernel is up once interrupts tick its jiffies counter
        j = self.sym["JIFFIES"]
        for n in range(0, max_frames, 50):
            c.run_frames(50)
            if c.pc < 0x8000 and self.word(j) > 5 and self.byte(self.sym["NPROCS"]) > 0:
                break
        else:
            raise RuntimeError("LinCPC did not come up; pc=%04X" % c.pc)
        self._load_keymap()
        return self

    # ---- memory ----------------------------------------------------------
    def byte(self, addr):
        return self.cpc.read_ram(addr, 1)[0]

    def word(self, addr):
        b = self.cpc.read_ram(addr, 2)
        return b[0] | b[1] << 8

    def frames(self, n=1):
        self.cpc.run_frames(n)

    def bank(self, desc):
        """The 16K of the RAM bank a window descriptor selects (128K only)."""
        import ctypes
        import cpc as cpcmod
        lib = cpcmod._lib
        lib.cpcemu_ram_ptr.restype = ctypes.POINTER(ctypes.c_uint8)
        lib.cpcemu_ram_ptr.argtypes = [ctypes.c_void_p, ctypes.c_int]
        idx = 1 if desc == 0xC0 else (desc & 7)
        return ctypes.string_at(lib.cpcemu_ram_ptr(self.cpc._h, idx), 0x4000)

    def klog(self):
        """The kernel log (what dmesg prints)."""
        s = self.sym
        page = self.word(s["KLOG_PAGE"])
        n = self.word(s["KLOG_LEN"])
        desc = self.byte(s["BANK_TAB"] + (page >> 8))
        data = self.bank(desc)[(page & 0xFF) * 256:(page & 0xFF) * 256 + n]
        return data.decode("latin1")

    # ---- screen ----------------------------------------------------------
    def screen_ram(self):
        """The 16K the CRTC shows: base RAM page 3 at #C000, or base RAM page 1 once
        the kernel moved the screen there (a RAM expansion: scr_hi is #40)."""
        s = self.sym
        if "SCR_HI" in s and self.byte(s["SCR_HI"]) == 0x40:
            return self.bank(0xC0)
        return self.cpc.read_ram(0xC000, 0x4000)

    def screen(self):
        """The 80x25 screen as a list of strings. Inverse cells decode to the
        same characters; unknown cells show as '?'."""
        s = self.sym
        font = self.cpc.read_ram(s["FONT_BASE"] if "FONT_BASE" in s else 0x3C00, 1024)
        glyphs = {}
        for ch in list(range(31, -1, -1)) + list(range(127, 31, -1)):
            glyphs[font[ch * 8:ch * 8 + 8]] = ch
        ram = self.screen_ram()
        off = self.word(s["SCR_OFF"])
        rows = []
        for r in range(25):
            line = []
            for col in range(80):
                p = (off + r * 80 + col) & 0x7FF
                cell = bytes(ram[p + k * 0x800] for k in range(8))
                ch = 32 if cell in (b"\0" * 8, b"\xff" * 8) else glyphs.get(cell)
                if ch is None:
                    ch = glyphs.get(bytes(b ^ 0xFF for b in cell))
                if ch is None:
                    line.append("?")
                elif ch < 32:
                    line.append("+" if 16 <= ch else "#")
                else:
                    line.append(chr(ch))
            rows.append("".join(line).rstrip())
        return rows

    def inverse(self):
        """Which cells of the 80x25 screen are in inverse video: a list of 25 strings, '#' for such a
        cell and ' ' for the others. (screen() gives the same characters for both; a blank in inverse,
        which programs draw walls and bars with, is a blank there.)"""
        s = self.sym
        font = self.cpc.read_ram(s["FONT_BASE"] if "FONT_BASE" in s else 0x3C00, 1024)
        glyphs = set(font[ch * 8:ch * 8 + 8] for ch in range(128))
        ram = self.screen_ram()
        off = self.word(s["SCR_OFF"])
        rows = []
        for r in range(25):
            line = []
            for col in range(80):
                p = (off + r * 80 + col) & 0x7FF
                cell = bytes(ram[p + k * 0x800] for k in range(8))
                inv = cell == b"\xff" * 8 or (cell != b"\0" * 8 and cell not in glyphs
                                               and bytes(b ^ 0xFF for b in cell) in glyphs)
                line.append("#" if inv else " ")
            rows.append("".join(line))
        return rows

    def show(self, title=None):
        if title:
            print("---- %s " % title + "-" * max(0, 72 - len(title)))
        for line in self.screen():
            print(line)
        print("-" * 78)

    def text(self):
        return "\n".join(self.screen())

    def settle(self, quiet=50, limit=1500):
        """Run until nothing below the status line has changed for `quiet` frames:
        the program on the screen is waiting for input (or thinking for long)."""
        last, same, n = self.screen()[1:], 0, 0
        while same < quiet and n < limit:
            self.frames(10)
            n += 10
            now = self.screen()[1:]
            same = same + 10 if now == last else 0
            last = now

    def wait_for(self, needle, frames=1500, step=10):
        """Run until the screen contains needle. Returns True if it appeared."""
        for _ in range(0, frames, step):
            if needle in self.text():
                return True
            self.frames(step)
        return needle in self.text()

    # ---- keyboard --------------------------------------------------------
    def _load_keymap(self):
        s = self.sym
        normal = self.cpc.read_ram(s["KEYMAP_N"], 80)
        shifted = self.cpc.read_ram(s["KEYMAP_S"], 80)
        km = {}
        for i in range(79, -1, -1):
            if shifted[i]:
                km.setdefault(shifted[i], (i, MOD_SHIFT))
        for i in range(79, -1, -1):
            if normal[i]:
                km[normal[i]] = (i, 0)
        self.keymap = km

    def key_event(self, key, mods=0):
        """Queue one (matrix key, modifiers) event, as the scanner would."""
        s = self.sym
        head = self.byte(s["KEV_HEAD"])
        nxt = (head + 2) & 31
        for _ in range(200):               # wait while the ring is full
            if nxt != self.byte(s["KEV_TAIL"]):
                break
            self.frames(1)
        self.cpc.write_ram(s["KEV_BUF"] + head, bytes([key, mods]))
        self.cpc.write_ram(s["KEV_HEAD"], bytes([nxt]))

    def press(self, code, mods=0):
        """Press a translated key code (ASCII or K_* special)."""
        key, m = self.keymap[code]
        self.key_event(key, m | mods)
        self.frames(2)

    def ctrl(self, ch):
        self.press(ord(ch.lower()), MOD_CTRL)

    def fkey(self, n, mods=MOD_CTRL):
        self.press(K_F0 + n, mods)

    def type(self, text, pace=2):
        for ch in text:
            code = 13 if ch == "\n" else ord(ch)
            key, m = self.keymap[code]
            self.key_event(key, m)
            self.frames(pace)

    def line(self, text, settle=40):
        self.type(text + "\n")
        self.frames(settle)

    def screenshot(self, path):
        self.cpc.screenshot(path, aspect=True)
        return path


def disc_free(path):
    """What is left on a DATA format disc image: (bytes, directory entries).
    iDSK does not complain when a file does not fit: it just loses the end."""
    d = open(path, "rb").read()
    ext = d[:8] == b"EXTENDED"
    size0 = d[0x34] * 256 if ext else d[0x32] | d[0x33] << 8
    t = d[0x100:0x100 + size0]              # track 0: the first four sectors are the catalogue
    pos, sectors = 0x100, {}
    for i in range(t[0x15]):
        info = t[0x18 + 8 * i:0x20 + 8 * i]
        length = (info[6] | info[7] << 8) if ext else 128 << info[3]
        sectors[info[2]] = t[pos:pos + length]
        pos += length
    cat = b"".join(sectors[n] for n in (0xC1, 0xC2, 0xC3, 0xC4))
    used = [cat[j:j + 32] for j in range(0, 2048, 32) if cat[j] != 0xE5]
    return (178 - sum(1 for e in used for b in e[16:32] if b)) * 1024, 64 - len(used)


def disc_remove(path, *names):
    """Take files off a disc image: a test's copy of the boot disc has room for
    its own files once what it does not use is gone."""
    import subprocess
    for n in names:
        subprocess.run(["iDSK", path, "-r", n], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def run_script(path, dsk=None):
    """A script is lines of:  > text to type (Enter appended)
                              ? text that must appear (waits up to 30 s)
                              ! text that must NOT be on the screen
                              < text     type it without Enter (single keys)
                              + KEY      press UP, DOWN, LEFT, RIGHT or CLR
                              ~ N        run N frames
                              ^X         Ctrl+X        @N  Ctrl+fN
                              = title    print the screen"""
    s = LinCPC(dsk=dsk)
    ok = True
    for raw in open(path):
        line = raw.rstrip("\n")
        if not line or line.startswith("#"):
            continue
        op, arg = line[0], line[2:] if len(line) > 2 else ""
        if op == ">":
            s.line(arg)
        elif op == "?":
            if not s.wait_for(arg):
                print("FAIL: expected %r" % arg)
                s.show("screen at failure")
                ok = False
                break
            print("ok:   %s" % arg)
        elif op == "!":
            if arg in s.text():
                print("FAIL: unexpected %r" % arg)
                s.show("screen at failure")
                ok = False
                break
            print("ok:   (absent) %s" % arg)
        elif op == "<":
            s.type(arg)
            s.frames(30)
        elif op == "+":
            s.press({"UP": K_UP, "DOWN": K_DOWN, "LEFT": K_LEFT,
                     "RIGHT": K_RIGHT, "CLR": K_CLR}[arg.strip()])
            s.frames(20)
        elif op == "~":
            s.frames(int(arg))
        elif op == "^":
            s.ctrl(line[1])
            s.frames(20)
        elif op == "@":
            s.fkey(int(line[1:].strip()))
            s.frames(40)
        elif op == "=":
            s.show(arg)
    return ok


if __name__ == "__main__":
    cmd = sys.argv[1] if len(sys.argv) > 1 else "boot"
    if cmd == "boot":
        s = LinCPC()
        s.frames(int(sys.argv[2]) if len(sys.argv) > 2 else 200)
        s.show("after boot")
    elif cmd == "run":
        # run SCRIPT [DISC]: the disc image defaults to dist/lincpc.dsk
        sys.exit(0 if run_script(sys.argv[2], sys.argv[3] if len(sys.argv) > 3 else None) else 1)
