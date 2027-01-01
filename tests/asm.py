#!/usr/bin/env python3
"""The assembler that runs on the CPC (plan item 251): sdk/asm/asm.cpp.

    python3 tests/asm.py [pc]           (make test-asm; the 1MB emulator; pc: the first half alone)
    EMU1984=/path/to/1984 ... asm.py    and a program for AMSDOS, made from a source on the M4 Board's card and run

RASM, which builds the system, is what it is held against: every instruction of the Z80, the sources in assembly of this
repository that go without the library, and programs made at random (tests/asm/gen.py), as bytes and as programs that the
system moves to where there is room. Then on the CPC: programs are built there, run, and debugged line by line.
"""
import os, random, re, struct, subprocess, sys, tempfile
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
for d in ("tests", "tools", "tests/asm"):
    sys.path.insert(0, os.path.join(ROOT, d))
from rig1984 import check, done
import gen
BUILD = os.path.join(ROOT, "build", "asm")
PC = os.path.join(BUILD, "pc")
ENV = dict(os.environ, ASMINC=os.path.join(ROOT, "sdk", "include") + "/", ASMLIB=os.path.join(ROOT, "build", "cc", "disc", "LIBC.LIB"))
SOURCES = ["sdk/story/zcore.asm", "sdk/asm/word.asm", "sdk/desk/pic.asm", "sdk/desk/paint.asm", "sdk/desk/hop.asm", "sdk/desk/crc.asm",
           "sdk/desk/inflate.asm", "sdk/desk/chess.asm", "sdk/sb/nrt.asm"]


def asm(*a, cwd=None):
    return subprocess.run([PC, *a], capture_output=True, text=True, errors="replace", cwd=cwd or BUILD, env=ENV, timeout=60)


def rasm(src, out, *a):
    r = subprocess.run(["rasm", src, "-ob", out, *a], capture_output=True, text=True, errors="replace", cwd=os.path.dirname(out))
    return open(out, "rb").read() if r.returncode == 0 and os.path.exists(out) else None


def moved(b, base):                     # a program in its file, as the system puts it at `base`
    assert b[:3] == b"LX\1", b[:8]
    size, entry, n, bss = struct.unpack("<4H", b[4:12])
    image = bytearray(b[16:16 + size])
    at = struct.unpack("<%dH" % n, b[16 + size:])
    for k in at:
        v = image[k] | image[k + 1] << 8
        image[k:k + 2] = ((v + base) & 0xFFFF).to_bytes(2, "little")
    return bytes(image) + bytes(bss), entry, at


def one(n):                             # a program at random: None, what differs, or 0: RASM itself gave up (some long sums)
    t = gen.Gen(n, True).text()
    with tempfile.TemporaryDirectory() as d:
        f = lambda x: os.path.join(d, x)
        open(f("a.asm"), "w").write("        org #5300\n" + t)
        open(f("b.asm"), "w").write(t)
        want = rasm(f("a.asm"), f("r"))
        if want is None:
            return 0
        r = asm("-b", "-o", f("m"), f("a.asm"))
        got = open(f("m"), "rb").read() if r.returncode == 0 else None
        if got != want or r.stderr:
            return n, "-b", r.stderr[:300], got and len(got), len(want)
        r = asm("-o", f("p"), f("b.asm"))
        got = moved(open(f("p"), "rb").read(), 0x5300)[0] if r.returncode == 0 else None
        if got != want or r.stderr:
            return n, "a program", r.stderr[:300], got and len(got), len(want)
    return None


WRONG = [("ld a,300", "does not fit in a byte"), ("ld hl", "no such instruction"), ("ld (hl),(hl)", "no such instruction"), ("ld ixh,h", "no such instruction"),
         ("push sp", "no such instruction"), ("jr po,$", "no such instruction"), ("jp (#4000)", "no such instruction"), ("bit 8,a", "no such instruction"),
         ("foo a,b", "no such instruction: foo"), ("ld hl,nowhere", "no such label: nowhere"), ("jr $+200", "too far"), ("db \"abc", "does not end"),
         ("dw (1+2", "bracket is not closed"), ("dw 1/0", "division by 0"), ("dw ", "a value is missing"), ("rend", "nothing that it could end"),
         ("endif", "there is no if"), ("nop nop", "more than there should be"), ("include \"none.asm\"", "cannot read none.asm"),
         ("assert 1==2", "assert"), ("if later\nendif\nlater equ 1", "has to be known"), ("here: nop\nhere: nop", "twice: here"),
         ("repeat 2\nnop", "has no end"), ("macro x\nnop", "has no end"), ("if 1\nnop", "an if has no endif"), ("org #100\nnop\norg #80", "goes back"),
         ("ld: nop", "no such instruction"), ("ex hl,de", "no such instruction"), ("ld a,(ix+200)", "-128 to 127"), ("out (c),1", "no such instruction"),
         ("im 3", "no such instruction"), ("rst 9", "no such instruction"), ("ld a,", "missing behind the comma")]
WRONG_LX = [("here: ld a,here>>8", "half an address"), ("here: db here", "half an address"), ("here: dw here+here", "can be relocated"),
            ("here: dw 3-here", "can be relocated"), ("here: dw here*2", "can be relocated"), ("org #4000\nnop", "org is for"), ("align 256", "align"),
            ("jr #4000", "no place of this program"), ("nop\ninclude \"crt0.asm\"", "comes first"), ("include \"crt0.asm\"\nnop", "no _main"),
            ("ds 16000", "fit in a bank"), ("lx_pages equ 100\nnop", "2 to 96 pages")]


def on_pc():
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-fpermissive", "-w", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-o", PC, os.path.join(ROOT, "sdk", "asm", "asm.cpp")], capture_output=True, text=True)
    if not check("it builds with g++ and its sanitizers", r.returncode == 0, r.stderr[:3000]):
        return
    f = lambda x: os.path.join(BUILD, x)
    L = gen.instructions()
    open(f("all.asm"), "w").write("        org #100\n" + "".join("        %s\n" % x for x in L))
    want = rasm(f("all.asm"), f("all.want"))
    r = asm("-b", "-o", f("all.got"), "all.asm")
    check("%d instructions, the undocumented ones too: the bytes of RASM" % len(L), r.returncode == 0 and len(want) > 2000 and open(f("all.got"), "rb").read() == want, r)
    open(f("up.asm"), "w").write(open(f("all.asm")).read().upper().replace("\n", "\r\n") + "\x1a")
    r = asm("-b", "-o", f("up.got"), "up.asm")
    check("in capitals and with the line ends of a PC too", r.returncode == 0 and open(f("up.got"), "rb").read() == want, r)
    for org in (0x4000, 0x6302):
        ok = []
        for s in SOURCES:
            w = rasm(os.path.join(ROOT, s), f("s.want"), "-DBLORG=%d" % org, "-DPIXONLY=1")
            r = asm("-b", "-D", "BLORG=%d" % org, "-DPIXONLY=1", "-o", f("s.got"), s, cwd=ROOT)
            if w is None or r.returncode or open(f("s.got"), "rb").read() != w:
                ok.append((s, r.stderr[:300]))
        check("%d sources of the system at #%04X: the bytes of RASM" % (len(SOURCES), org), not ok, ok)
    with ThreadPoolExecutor(8) as p:
        res = list(p.map(one, range(1000)))
    bad = [x for x in res if x]
    check("1000 programs made at random, as bytes and as programs to be moved: as RASM's at that place", not bad and res.count(0) < 20, lambda: bad[:5])
    # ---- what is wrong, and where
    for what, rows, flag in (("in bytes", WRONG, ["-b"]), ("in a program", WRONG_LX, [])):
        bad = []
        for t, say in rows:
            lines = t.split("\n")
            open(f("w.asm"), "w").write("; one\nnop1 equ 1\n" + "".join((x if re.match(r"\w+( equ|:)", x) else "        " + x) + "\n" for x in lines))
            for x in ("w", "w.bin"):
                if os.path.exists(f(x)):
                    os.unlink(f(x))
            r = asm(*flag, "-o", f("w"), "w.asm")
            m = re.match(r"(?:w\.asm:(\d+)|asm): .*\n", r.stderr)
            if r.returncode != 1 or say not in r.stderr or not m or m[1] and not 3 <= int(m[1]) <= 3 + len(lines) or os.path.exists(f("w")) or "anitizer" in r.stderr:
                bad.append((t, r.returncode, r.stderr[:300]))
        check("%d mistakes %s: said, with the line, and no file is left" % (len(rows), what), not bad, lambda: bad)
    open(f("w.asm"), "w").write("        foo\n" * 30)
    r = asm("-b", "w.asm")
    check("after twelve it stops", r.stderr.count("no such instruction") == 12 and "too many mistakes" in r.stderr, r)
    rnd, bad = random.Random(251), []
    base = (open(f("all.asm"), "rb").read()[:3000] + b"\n" + gen.Gen(7, True).text().encode() + open(os.path.join(ROOT, "sdk/asm/word.asm"), "rb").read())

    def junk(k):
        r, b = random.Random(k), bytearray(base[k * 37 % 4000:][:4000])
        for _ in range(r.randint(1, 60)):
            b[r.randrange(len(b))] = r.choice(b"\0\n:;,()\"'{}@.$#%&+-*/<>=!~[]\xff 09azAZ") if r.random() < 0.8 else r.randrange(256)
        n = f("j%d.asm" % k)
        open(n, "wb").write(b)
        x = asm("-l", "-s", "-g", *(["-b"] if k & 1 else []), "-o", f("j%d" % k), n)
        for e in ("", ".asm", ".lst", ".sym", ".map"):
            if os.path.exists(f("j%d" % k) + e):
                os.unlink(f("j%d" % k) + e)
        return None if x.returncode in (0, 1) and "anitizer" not in x.stderr and "runtime" not in x.stderr else (k, x.returncode, x.stderr[-600:])
    with ThreadPoolExecutor(8) as p:
        bad = [x for x in p.map(junk, range(400)) if x]
    check("400 files of nonsense: it neither falls nor goes round", not bad, lambda: bad[:2])
    # ---- its files
    d = tempfile.mkdtemp(prefix="asm")
    w = lambda n, t: (os.makedirs(os.path.dirname(os.path.join(d, n)), exist_ok=True), open(os.path.join(d, n), "w").write(t))
    w("game.asm", " org #8000\n nop\nstart: ld a,(size)\n include \"sub/b.asm\"\n ret\n")
    w("sub/b.asm", "size equ 3\n include \"c.asm\"\n include \"../lib.asm\"\n")
    w("sub/c.asm", " repeat 2\n include \"d.asm\"\n rend\n")
    w("sub/d.asm", " db \"d\"\n")
    w("lib.asm", "pic: incbin \"pic.bin\",1,3\n")
    open(d + "/pic.bin", "wb").write(b"0123456789")
    r = asm("-a", "-l", "-s", "game.asm", cwd=d)
    b = open(d + "/game.bin", "rb").read()
    check("files in files, each found beside the one that names it; incbin from a place on", r.returncode == 0 and b[128:] == b"\0\x3a\3\0dd123\xc9", r)
    check("-a: AMSDOS's header, its sum too", b[1:12] == b"GAME    BIN" and b[18] == 2 and struct.unpack("<HxHH", b[21:28]) == (0x8000, 10, 0x8001) and struct.unpack("<H", b[64:66]) == (10,)
          and struct.unpack("<H", b[67:69]) == (sum(b[:67]),), b[:70])
    t = open(d + "/game.lst").read()
    check("-l: a listing with the files that it includes", "8001 3A 03 00     start: ld a,(size)\n" in t and "8004 64            db \"d\"\n" in t and t.count("db \"d\"") == 2, t)
    check("-s: its labels", sorted(open(d + "/game.sym").read().split("\n")) == sorted(["0003 =size", "8001 =start", "8006 =pic", ""]), open(d + "/game.sym").read())
    w("m.asm", "        include \"crt0.asm\"\n        macro TWICE what\n        {what}\n        {what}\n        mend\n_main:  TWICE inc hl\n        ld hl,0\n        ret\n        include \"libc.asm\"\n")
    r = asm("-g", "-o", "m", "m.asm", cwd=d)
    image, entry, at = moved(open(d + "/m", "rb").read(), 0)
    lib = open(ENV["ASMLIB"], "rb").read()
    n = struct.unpack("<H", lib[4:6])[0]
    op = struct.unpack("<H", lib[10:12])[0]
    check("a program with the C library: the library, with the call of main filled in, then ours", r.returncode == 0 and entry == 0 and image[n:] == b"##!\0\0\xc9" and len(at) == len(set(at))
          and struct.unpack("<H", image[op:op + 2])[0] == n and op in at and image[:op] == lib[16 + 2 * lib[3]:][:op], r)
    t = open(d + "/m.map").read()
    check("-g: the map, where a macro is the line that uses it", t.startswith("LXMAP 1\nP 0\nF m.asm\nl %04X 0 6\nl %04X 0 7\nl %04X 0 8\n" % (n, n + 2, n + 5)) and "f %04X main\n" % n in t and " printf\n" in t
          and t.endswith("e %04X\n" % (n + 6)), t[:200])
    w("p.asm", "lx_pages equ 9\nmany: ds 700\nstart: ret\n")
    r = asm("p.asm", cwd=d)
    b = open(d + "/p", "rb").read()
    check("without it: it begins at the label start, and says its pages itself", r.returncode == 0 and b[3] == 9 and struct.unpack("<H", b[6:8])[0] == 700 and os.access(d + "/p", os.X_OK), (r, b[:16]))
    check("its own source is never written over", asm("-o", "p.asm", "p.asm", cwd=d).returncode == 1 and "many" in open(d + "/p.asm").read())
    subprocess.run(["rm", "-r", d])


TINY = """; a program without the C library
        include "lincpc.inc"
text:   db "Hello from the assembler",10
tend:
        ds 600
start:  ld hl,text
        ld bc,tend-text
        ld a,1                  ; the standard output
        SYS NR_WRITE
        xor a
        ret
"""


PENS = [(p & 1) * 0xC0 | (p >> 1 & 1) * 0x0C | (p >> 2 & 1) * 0x30 | (p >> 3) * 3 for p in range(16)]


def on_cpc():
    from deskrig import Desk
    f = lambda x: os.path.join(BUILD, x)
    open(f("tiny.txt"), "w").write(TINY)
    open(f("bad.txt"), "w").write("start:  ld a,b\n        foo\n        ld hl,gone\n        ret\n")
    open(f("deep.txt"), "w").write(" dw " + "(" * 100 + "1" + ")" * 100 + "\n")
    open(f("all.txt"), "w").write(open(f("all.asm")).read())
    rig = Desk("asm", [(f("ASM"), "/usr/bin/asm"), (f("CMP"), "/usr/bin/cmp"), ("build/cc/disc/LIBC.LIB", "/usr/lib/libc.lib"), ("sdk/include/lincpc.inc", "/usr/include/lincpc.inc"),
                       ("build/code/CDB", "/usr/bin/cdb"), ("build/code/CODE", "/usr/bin/code"), ("build/code/CODEMK", "/usr/bin/codemk"), ("sdk/examples/hello.asm", "/root/hello.asm"), ("sdk/examples/bars.asm", "/root/bars.asm"),
                       (f("tiny.txt"), "/root/tiny.asm"), (f("bad.txt"), "/root/bad.asm"), (f("deep.txt"), "/root/deep.asm"), (f("all.txt"), "/root/all.asm"), (f("all.want"), "/root/all.want")], dirs=["/usr/include"], shots=f("shot") if "shots" in sys.argv else None)
    check("the files are there", not rig.failed, rig.failed)
    s = rig.s
    shows = lambda: "\n".join(x.rstrip() for x in s.screen())
    spent, frames = [0], s.frames

    def counted(k):
        spent[0] += k
        return frames(k)
    s.frames = counted

    def timed(cmd):
        spent[0] = 0
        ok = rig.until(cmd, "z", 9000)
        return ok, spent[0] / 50
    ok, t = timed("asm -g tiny.asm")
    check("on the CPC, a program of 11 lines: %.1f s" % t, ok and "tiny: 637 bytes of program, 1 addresses in it" in shows(), shows)
    check("  and it runs", rig.until("./tiny", "z", 2000) and "Hello from the assembler" in shows(), shows)
    ok, t = timed("asm -g hello.asm")
    check("one with the C library: %.1f s" % t, ok and "hello: 2257 bytes" in shows(), shows)
    check("  and it runs", rig.until("./hello a b", "z", 2000) and "argc=3" in shows(), shows)
    check("the example that draws", rig.until("asm bars.asm", "z", 4000), shows)
    s.line("./bars", settle=150)
    rig.shot("bars")
    check("  has a screen of Mode 0 with its sixteen bars", s.cpc.mode == 0 and list(s.screen_ram()[:80:5]) == PENS, lambda: (s.cpc.mode, s.screen_ram()[:80].hex()))
    s.cpc.key_down("x")
    s.frames(10)
    s.cpc.key_up("x")
    s.frames(100)
    check("  and a key ends it", s.cpc.mode == 2, lambda: s.cpc.mode)
    ok, t = timed("asm -b all.asm")
    check("%d instructions: %.1f s, %.1f ms a line" % (len(gen.instructions()), t, t * 1000 / len(gen.instructions())), ok and t < 45, shows)
    check("  the bytes that the PC has", rig.until("cmp all.bin all.want", "z", 2000), shows)
    check("mistakes: said with their lines", not rig.until("asm bad.asm", "z", 2000) and "bad.asm:2: no such instruction: foo" in shows() and "bad.asm:3: no such label: gone" not in shows(), shows)
    s.line("clear", settle=20)
    s.line("cdb ./hello a b", settle=900)
    for c in ("start", "n", "n", "n"):
        s.line(c, settle=300)
    check("cdb goes through it line by line", "6       _main:  ld hl,msg" in shows() and re.search(r"Hello from a program in a file!\n9 +pop bc", shows()), shows)
    s.line("q", settle=200)
    s.line("clear", settle=20)
    s.line("cdb ./tiny", settle=900)
    for c in ("start", "n"):
        s.line(c, settle=300)
    check("  one that does not begin at its beginning too", re.search(r"start \(\) at tiny.asm:6\n6 +start:.*\n\(cdb\) n\n7 +ld bc,tend-text", shows()), shows)
    s.line("q", settle=200)
    n = rig.deep("asm -b -l -s -o q all.asm", "asm", f("ASM.map"), 96) - 15000       # (HEAP: its names, between its data and the stack)
    check("bytes of its stack that were never used: %d" % n, n > 300)
    check("a hundred brackets, one in the other: said, and it goes on", not rig.until("asm -b deep.asm", "z", 3000) and "deep.asm:1: the sum goes too deep" in shows()
          and rig.until("asm tiny.asm", "z", 3000), shows)
    s.line("clear", settle=20)
    s.line("code hello.asm", settle=700)
    s.ctrl("R")
    for _ in range(60):
        s.frames(50)
        if "argc=1" in shows():
            break
    check("the editor builds and runs it (CTRL+R)", "argc=1" in shows(), shows)


GAME = """; a program for the CPC itself: it writes a file with the firmware's calls
        org #4000
start:  ld de,#0040             ; KL ROM WALK: a program started with RUN has no discs before that
        ld hl,#ABFF
        call #BCCB
        ld b,10
        ld hl,name
        ld de,#8000             ; (2K for the file)
        call #BC8C              ; CAS OUT OPEN
        ld hl,text
.more   ld a,(hl)
        or a
        jr z,.end
        push hl
        call #BC95              ; CAS OUT CHAR
        pop hl
        inc hl
        jr .more
.end    call #BC8F              ; CAS OUT CLOSE
.here   jr .here
name:   db "PLAYED.TXT"
text:   db "made on the CPC, for the CPC",13,10,0
"""


def on_1984(emu):                       # a program for AMSDOS, assembled by LinCPC, started on the bare CPC
    from rig1984 import Rig
    with Rig(emu, "asm", "export PATH=/bin:/sbin:/usr/bin\nhostname lincpc\nmount /mnt\nsh /mnt/T.SH\n") as rig:
        rig.put("ASM", open(os.path.join(BUILD, "ASM"), "rb").read())
        rig.put("CPCRUN", open(os.path.join(ROOT, "build", "cpcrun", "CPCRUN"), "rb").read())
        rig.put("GAME.ASM", GAME)
        rig.put("T.SH", "cp /mnt/ASM /usr/bin/asm\nchmod 755 /usr/bin/asm\ncp /mnt/CPCRUN /tmp/cpcrun\nchmod 755 /tmp/cpcrun\n"
                "asm -a -o /mnt/GAME.BIN /mnt/GAME.ASM > /tmp/o\ncp /tmp/o /mnt/OUT.TXT\necho > /mnt/DONE.TXT\n/tmp/cpcrun -y /mnt/GAME.BIN\n")
        rig.boot()
        ok = rig.wait("DONE", 240)
        check("in 1984, a source on the SD card, a program for AMSDOS beside it", ok and "GAME.BIN: %d bytes at #4000" % (os.path.getsize(rig.path("GAME.BIN")) - 128) in rig.read("OUT"), rig.read("OUT"))
        check("  cpcrun leaves LinCPC for it, and it runs", rig.wait("PLAYED", 200) and "made on the CPC, for the CPC" in rig.read("PLAYED"), rig.read("PLAYED"))


def main():
    os.makedirs(BUILD, exist_ok=True)
    if "cpc" not in sys.argv:
        on_pc()
    if "pc" not in sys.argv:
        on_cpc()
        emu = os.environ.get("EMU1984")
        if emu and os.path.exists(os.path.join(emu, "1984.exe")):
            on_1984(emu)
        else:
            print("(1984: EMU1984 is not set)")
    return done("asm")


if __name__ == "__main__":
    sys.exit(main())
