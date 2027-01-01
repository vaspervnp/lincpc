#!/usr/bin/env python3
"""Test the desktop's calculator (sdk/desk/calculator.asm, plan item 164).

    python3 tests/calculator.py [SHOTS]     (or: make test-calculator)

Its arithmetic first, on the console: `calculator -e KEYS` takes the keys as if typed and prints
what the display shows. Sums that have one right answer are compared as text; what a series
makes (roots, logarithms, sines) against Python's, to 11 digits. Then its window on the desktop
(the 1MB emulator: CPCEMU_DIR=build/cpcemu1m): the keys typed and clicked, the three calculators
of its menu, the history. SHOTS: a prefix for pictures of the screen.
"""
import math, os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
BUILD = os.path.join(ROOT, "build", "calctest")
bad = 0

# keys -> the display. The keys: digits . e (EE) _ (+/-) u (backspace) z (CE) Z (C); + - * / ^ m (mod)
# = ( ) %; x q r a ! I F (square, root, 1/x, abs, n!, int, frac); s c t n l (sin cos tan ln log) and
# S C T N L X Q their inverses; i inv, j hyp, d the unit of angles; p pi, k e; [ ] { } \ the memory
# (MS MR M+ M- MC); G J P the three calculators; in the programmer's h w o y the base, & | # ~ < >
EXACT = [
    ("2+3=", "5"), ("2+3*4=", "14"), ("G2+3*4=", "20"), ("0.1+0.2=", "0.3"), ("10/4=", "2.5"),
    ("1/3*3=", "1"), ("2/3=", "0.666666666667"), ("1_/3=", "-0.333333333333"), ("1/8=", "0.125"),
    ("99999999999.9+0.1=", "100000000000"), ("123456789012*10=", "1.23456789012e+12"),
    ("0.000001/10=", "0.0000001"), ("1e_10*1=", "1e-10"), ("1.5e3*1=", "1500"), ("1e_3*2=", "0.002"),
    ("2e99*10=", "Overflow"), ("1e_99/10=", "0"), ("1e20*1e20=", "1e+40"), ("1/0=", "Cannot divide by zero"),
    ("2^10=", "1024"), ("2^3_=", "0.125"), ("0^0=", "1"), ("2_^0.5=", "Invalid input"), ("i8^3=", "2"),
    ("10!", "3628800"), ("0!", "1"), ("69!", "1.71122452428e+98"), ("70!", "Overflow"), ("3.5!", "Invalid input"),
    ("9q", "3"), ("5_q", "Invalid input"), ("0.0004q", "0.02"), ("2x", "4"), ("3X", "27"), ("27Q", "3"),
    ("9_a", "9"), ("3.7I", "3"), ("3.7_F", "-0.7"), ("4r", "0.25"),
    ("17m5=", "2"), ("17_m5=", "-2"), ("200+10%=", "220"), ("50%", "0.5"),
    ("2*(3+4)=", "14"), ("((2+3)*(4+5))=", "45"), ("2*(3+4=", "14"), ("2+3===", "11"), ("2+*3=", "6"),
    ("2+3z4=", "6"), ("2+3Z", "0"), ("123u+1=", "13"), ("5[2+]=", "7"), ("5{3{]", "8"), ("9[4}]", "5"),
    ("30s", "0.5"), ("60c", "0.5"), ("45t", "1"), ("90t", "Invalid input"), ("180s", "0"), ("90c", "0"),
    ("0.5S", "30"), ("0.5C", "60"), ("1T", "45"), ("2S", "Invalid input"), ("dd100s", "1"), ("dd1T", "50"),
    ("1000l", "3"), ("3L", "1000"), ("0n", "Invalid input"), ("300N", "Overflow"), ("300_N", "0"),
    ("p", "3.14159265359"), ("k", "2.71828182846"),
    ("Phff+1=", "100"), ("Phffw", "255"), ("Pw255y", "11111111"), ("Pw10o", "12"), ("PhF0&3C=", "30"),
    ("Ph0F|F0=", "FF"), ("PhFF#0F=", "F0"), ("Pw1<4=", "16"), ("Pw256>4=", "16"), ("Pw5_", "-5"),
    ("Pw5_h", "FFFFFFFB"), ("Pw0~", "-1"), ("Pw17m5=", "2"), ("Pw7/2=", "3"), ("Pw7_/2=", "-3"),
    ("Pw1/0=", "Cannot divide by zero"), ("Pw100000*100000=", "1410065408"), ("Pw2+3*4=", "14"),
    ("Pw(2+3)*4=", "20"), ("255P", "FF"), ("PhffJ*2=", "510"), ("Pw12u3", "13"),
]
r = math.radians
NEAR = [
    ("2q", math.sqrt(2)), ("2^0.5=", 2 ** 0.5), ("7r", 1 / 7), ("2e40q", math.sqrt(2e40)), ("1e_7q", math.sqrt(1e-7)),
    ("2n", math.log(2)), ("12345n", math.log(12345)), ("0.003n", math.log(0.003)), ("7l", math.log10(7)),
    ("1N", math.e), ("10N", math.exp(10)), ("100N", math.exp(100)), ("5_N", math.exp(-5)), ("0.5L", 10 ** 0.5),
    ("1.5^2.5=", 1.5 ** 2.5), ("2Q", 2 ** (1 / 3)), ("i10^3=", 10 ** (1 / 3)),
    ("10s", math.sin(r(10))), ("100c", math.cos(r(100))), ("75t", math.tan(r(75))), ("1000s", math.sin(r(1000))),
    ("20_s", math.sin(r(-20))), ("d1s", math.sin(1)), ("d2c", math.cos(2)), ("d1t", math.tan(1)), ("d10s", math.sin(10)),
    ("dpc", -1.0), ("0.3S", math.degrees(math.asin(0.3))), ("0.9C", math.degrees(math.acos(0.9))),
    ("3T", math.degrees(math.atan(3))), ("0.1T", math.degrees(math.atan(0.1))), ("d0.7_S", math.asin(-0.7)),
    ("d100T", math.atan(100)), ("j1s", math.sinh(1)), ("j1c", math.cosh(1)), ("j1t", math.tanh(1)),
    ("j1S", math.asinh(1)), ("j2C", math.acosh(2)), ("j0.5T", math.atanh(0.5)), ("p*2=", 2 * math.pi),
    ("3*4+2^3-10/4=", 17.5), ("1.1*1.1*1.1=", 1.331), ("(1+2)*(3+4)/(5-2)=", 7.0),
]


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def console():
    import cpctest
    import cc as cctest
    dsk = os.path.join(BUILD, "calc.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    subprocess.run(["iDSK", "calc.dsk", "-i", "CALCULAT", "-t", "2"], cwd=BUILD, check=True,
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    s = cctest.login(dsk)
    check("installed", cctest.until(s, "cp /media/fd0/calculat /usr/bin/calculator; chmod 755 /usr/bin/calculator", "i"),
          s.text)

    def shows(keys):
        cctest.until(s, "calculator -e '%s'" % keys, "r", 9000)
        rows = [x.rstrip() for x in s.screen() if x.strip()]
        return rows[1] if len(rows) > 2 else "(nothing)"

    wrong = []
    for keys, want in EXACT:
        got = shows(keys)
        if got != want:
            wrong.append((keys, want, got))
    check("%d sums with one right answer: whole numbers, decimals, powers, the memory, mistakes, the "
          "programmer's bases and bits" % len(EXACT), not wrong, lambda: "\n".join("  %-22s %s, not %s" % w for w in wrong))
    wrong = []
    for keys, want in NEAR:
        got = shows(keys)
        try:
            ok = abs(float(got) - want) <= 2e-11 * max(abs(want), 1e-300)
        except ValueError:
            ok = False
        if not ok:
            wrong.append((keys, "%.12g" % want, got))
    check("%d roots, logarithms, powers, sines and their inverses: Python's value to 11 digits" % len(NEAR), not wrong,
          lambda: "\n".join("  %-22s %s, not %s" % w for w in wrong))


def desktop(shots):
    import cpctest
    import cc as cctest
    src = {"DESKMOD": "desk/kmod.bin", "DESK": "desk/DESK", "STARTX": "desk/STARTX"}
    if os.path.exists(os.path.join(ROOT, "build", "desk", "DESK.1")):   # (desk in two files: plan item 175)
        src["DESK.1"] = "desk/DESK.1"
    for name, path in src.items():
        shutil.copy(os.path.join(ROOT, "build", path), os.path.join(BUILD, name))
    app = open(os.path.join(ROOT, "sdk", "desk", "calculator.app"), "rb").read()
    open(os.path.join(BUILD, "CALC.APP"), "wb").write(app + b"\x1a" * (-len(app) % 128))
    dsk = os.path.join(BUILD, "calcd.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK", "MORE")
    dsk2 = os.path.join(BUILD, "calcd2.dsk")    # (the calculator on a disc of its own: desk, 80K in its
    if os.path.exists(dsk2):                    # two files, leaves it no room beside the system)
        os.remove(dsk2)
    subprocess.run(["iDSK", "calcd2.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    first = [f for f in src if f != "DESK.1"]
    for f in list(src) + ["CALCULAT", "CALC.APP"]:
        subprocess.run(["iDSK", "calcd.dsk" if f in first else "calcd2.dsk", "-i", f, "-t", "0" if f == "CALC.APP" else "2"],
                       cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    if cpctest.disc_free(dsk)[0] < 0 or cpctest.disc_free(dsk2)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cctest.login(dsk)
    until = cctest.until
    ok = True
    for i, c in enumerate(["mkdir /usr/lib; mkdir /usr/share", "mkdir /usr/share/desk",
                           "mkdir /usr/lib/desk; mkdir /usr/share/desk/apps",
                           "cp /media/fd0/deskmod /usr/lib/desk/kmod.bin",
                           "cp /media/fd0/desk /usr/bin/desk", "cp /media/fd0/startx /usr/bin/startx"]
                          + [None]      # (the second disc)
                          + ["cp /media/fd0/desk.1 /usr/bin/desk.1; chmod 755 /usr/bin/desk.1" for f in src if f == "DESK.1"] + [
                           "cp /media/fd0/calculat /usr/bin/calculator",
                           "chmod 755 /usr/bin/desk /usr/bin/startx /usr/bin/calculator",
                           "cp /media/fd0/calc.app /usr/share/desk/apps/calculator"]):
        if c is None:
            cctest.swap(s, dsk2)
            continue
        r = until(s, c, "i%d" % i)
        ok = ok and (r or i < 3)
    check("installed: the desktop and the calculator", ok, s.text)
    check("no desktop: it says so, and how it works on the console",
          not until(s, "calculator", "n") and "calculator -e KEYS" in s.text(), s.text)
    check("desk -k loads the module", until(s, "desk -k", "k2"), s.text)
    s.line("startx", settle=0)
    for _ in range(60):
        s.frames(25)
        if s.cpc.mode == 1:
            break
    s.frames(200)
    check("startx: Mode 1", s.cpc.mode == 1, s.text)

    def at(x, y):
        return (y >> 3) * 80 + (y & 7) * 0x800 + x

    nums = [int(v) for v in re.findall(r"\d+", open(os.path.join(ROOT, "build", "desk", "font4.h")).read().split("{", 1)[1])]
    font = {}
    for c in range(95):
        font.setdefault(tuple(nums[c * 8 + r] & 7 for r in range(1, 8)), chr(32 + c))

    def grid_text(xb, y, cols):         # a grid's row, glyph by glyph: plain cells (pen 1 on pen 0)
        ram = s.screen_ram()
        out = ""
        for c in range(cols):
            rows = []
            for r in range(7):
                b, v = ram[at(xb + c, y + r)], 0
                for p in (1, 2, 3):
                    if (b >> (7 - p)) & 1 and not (b >> (3 - p)) & 1:
                        v |= 1 << (3 - p)
                rows.append(v)
            out += font.get(tuple(rows), "?")
        return out

    def shot(name):
        if shots:
            s.cpc.screenshot("%s.%s.png" % (shots, name), scale=2, aspect=True)

    sym, syms = s.sym, {}
    for l in open(os.path.join(ROOT, "build", "desk", "DESK.map")):
        if l.startswith("g D:"):
            syms[l.split()[2]] = int(l[4:8], 16)
    data = []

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

    def where():                        # desk's pointer: its data is found by the text of its clock
        if not data:
            for k in range(24):
                e = s.cpc.read_ram(sym["PROCTAB"] + 64 * k, 64)
                if e[0] and e[52:56] == b"desk":
                    area = 0x8000 + e[12] * 256
                    found = s.cpc.read_ram(area, 0xFF00 - area).find(b"13:")
                    if found >= 0:
                        data.append(area + found - syms["g_clock"])
        return (s.word(data[0] + syms["px"]), s.word(data[0] + syms["py"])) if data else None

    def point(x, y):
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

    def click(x, y):
        point(x, y)
        mouse(0, 0, 1)
        s.frames(10)
        mouse(0, 0, 0)
        s.frames(40)

    # the window at (20, 6), a menu bar: its grid at column 21, line 6 + 19 + 2; a row is 7 lines
    GX, GY = 21, 27
    row = lambda r: grid_text(GX, GY + 7 * r, 36)
    disp = lambda: row(1).strip()

    def wait(test, n=60):
        for _ in range(n):
            if test():
                return True
            s.frames(25)
        return test()

    def key_at(r, k):                   # the key in row r, place k of the keys: its middle
        click((GX + 6 * k + 2) * 4 + 2, GY + 7 * (4 + 2 * r) + 3)

    def menu(k):                        # the Calculator menu: Standard, Scientific, Programmer, History, Quit
        click(23 * 4, 6 + 10 + 4)
        s.frames(60)
        click(24 * 4, 6 + 10 + 9 - 1 + 2 + 10 * k + 4)
        point(300, 184)                 # (off the window: the pointer hides what is under it)

    click(8, 195)                       # the start menu: Calculator, Leave
    click(12, 189 - 24 + 2 + 4)
    check("the start menu starts it: the standard calculator, 0 on its display",
          wait(lambda: disp() == "0" and row(2).strip() == "Standard"), lambda: [row(r) for r in range(3)])
    shot("standard")
    s.type("12+30=")
    check("typed: 12 + 30 = 42, with the calculation above it", wait(lambda: disp() == "42" and row(0).strip() == "12 + 30 ="),
          lambda: [row(r) for r in range(3)])
    key_at(3, 0)                        # 7
    key_at(2, 4)                        # x
    key_at(4, 2)                        # 6
    key_at(5, 3)                        # =
    check("clicked: 7 x 6 = 42", wait(lambda: disp() == "42" and row(0).strip() == "7 x 6 ="),
          lambda: [row(r) for r in range(3)])
    key_at(2, 2)                        # sqrt of the result
    check("a function's key: sqrt(42)", wait(lambda: disp() == "6.48074069841"), lambda: [row(r) for r in range(3)])
    menu(1)
    check("the menu: the scientific calculator, in degrees", wait(lambda: row(2).strip() == "Scientific  DEG"),
          lambda: row(2))
    shot("scientific")
    s.type("Z30")
    key_at(1, 0)                        # sin
    check("sin 30 = 0.5", wait(lambda: disp() == "0.5"), lambda: [row(r) for r in range(3)])
    key_at(0, 5)                        # angle: radians
    key_at(1, 5)                        # inv
    check("the keys angle and inv: the state says RAD and INV", wait(lambda: row(2).strip() == "Scientific  RAD  INV"),
          lambda: row(2))
    s.type("Z2+3*4=")
    check("with precedence: 2 + 3 x 4 = 14", wait(lambda: disp() == "14"), lambda: [row(r) for r in range(3)])
    menu(2)
    check("the programmer's: the number goes along, in HEX", wait(lambda: row(2).strip() == "Programmer  HEX" and disp() == "E"),
          lambda: [row(r) for r in range(3)])
    shot("programmer")
    key_at(0, 3)                        # BIN
    check("BIN: 1110", wait(lambda: disp() == "1110"), lambda: [row(r) for r in range(3)])
    menu(3)
    check("History: the calculations and their results, the last one first",
          wait(lambda: row(4).startswith("History") and row(5).strip() == "2 + 3 x 4 =" and row(6).strip() == "= 14"
               and row(7).strip() == "7 x 6 ="), lambda: [row(r) for r in range(4, 10)])
    shot("history")
    s.type(" ")
    check("a key: the keys again", wait(lambda: not row(5).strip() and not row(4).startswith("History")),
          lambda: [row(r) for r in range(4, 7)])
    menu(4)
    s.frames(100)
    ram = s.screen_ram()
    check("Quit closes the window", ram[at(40, 60)] == 0xF0, lambda: hex(ram[at(40, 60)]))


def main():
    os.makedirs(BUILD, exist_ok=True)
    shutil.copy(os.path.join(ROOT, "build", "desk", "CALCULAT"), os.path.join(BUILD, "CALCULAT"))
    shots = sys.argv[1] if len(sys.argv) > 1 else None
    if os.environ.get("CALC_PART") != "desk":       # (CALC_PART=desk: the window alone)
        console()
    desktop(shots)
    print("calculator: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
