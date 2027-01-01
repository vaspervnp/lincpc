#!/usr/bin/env python3
"""The PC's folder in LinCPC (plan item 254): the command pc and the window PC, in 1984 with its M4 Board, and the bridge on
this PC with a folder made for it. LinCPC's own MCP server (sdk/mcp) moves the mouse, types and takes the pictures.

    python3 tests/deskpc.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)

The pictures of its steps: build/deskpc/desk-*.png.
"""
import glob, hashlib, os, random, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mcp, pcfolder
from deskcomm import Desk, by_hand
from rig1984 import ROOT, Rig, address, check, done, emulator
from webrig import Bridge

# What the command does, a line of its own for each; its output goes back on the card
COMMANDS = r"""cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp desk deskpaint deskpc man utils
cp /mnt/mcp.cnf /etc/mcp.conf
bridge %s:%d
pc ls
echo = a wrong code
bridge -k ABCD-EFGH
echo = the right one
bridge -k test-code-2345
echo = ls
pc ls
echo = get
mkdir /tmp/g
pc get notes.txt /tmp/g
pc get big.bin /mnt/BIG.BIN
pc get "%s" /tmp/g
pc get deep /tmp/g
pc get nothing.txt
pc cat notes.txt
pc get -s 1 "Photos/Summer 2026/Sunset over the sea.jpg" /tmp/g
cp /tmp/g/Suns*.scr /mnt/SUNSET.SCR
find /tmp/g
echo = put
mkdir /tmp/p
mkdir /tmp/p/sub
echo one two three >/tmp/p/words
cp /usr/bin/find /tmp/p/sub/ls
pc put /tmp/p/words
pc put /tmp/p /deep
pc put /mnt/BIG.BIN deep/again.bin
pc -q put /mnt/BIG.BIN deep
pc mkdir "deep/a new one"
pc mv words "deep/a new one/more words.txt"
pc rm empty
pc rm /
pc ls deep
echo = end
service mcp start
"""


def main():
    emu = emulator("deskpc")
    folder = os.path.join(ROOT, "build", "deskpc")
    top = os.path.join(folder, "folder")
    os.makedirs(folder, exist_ok=True)
    for f in glob.glob(os.path.join(folder, "desk-*.png")):
        os.unlink(f)
    pcfolder.fill(top)
    for k in range(40):
        open(os.path.join(top, "Photos", "Picture number %02d.txt" % k), "w").write("number %d\n" % k)
    with Bridge(os.path.join(folder, "bridge"), "--lan", "--files", top, "--code", pcfolder.CODE) as b, \
            Rig(emu, "deskpc", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nsh /mnt/T.SH >/tmp/out 2>&1\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("T.SH", COMMANDS % (address(), b.port, pcfolder.LETTER))
        rig.boot(more="symbiface_mouse=true\n", frames=200000)
        tun = mcp.Tunnel(rig.work, 8000)
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("the packages are installed, the commands done", rig.wait("OUT", 900), os.listdir(rig.sd)):
                return done("deskpc")
            commands(rig, top, rig.read("OUT").replace("\r", ""))
            for _ in range(60):
                try:
                    if "login:" in mcp.text(c.tool("read_screen")):
                        break
                except Exception:
                    pass
                time.sleep(3)
            for s, wait in (("root\n", 2), ("lincpc\n", 4), ("startx\n", 15)):
                c.tool("type_text", text=s)
                time.sleep(wait)
            d = Desk(c, folder)
            d.still()
            if os.environ.get("BY_HAND"):
                by_hand(d, rig=rig, mcp=mcp, top=top, b=b)
            else:
                steps(d, top, rig, b)
        finally:
            tun.close()
        log = b.said()
        check("nothing went wrong in the bridge", "fail:" not in log and "Exception" not in log, log[-1500:])
    return done("deskpc")


def commands(rig, top, out):
    print("  " + out[-4200:].strip().replace("\n", "\n  "))
    part = {}
    for p in out.split("\n= ")[1:]:
        name, _, text = p.partition("\n")
        part[name] = text
    read = lambda n: open(os.path.join(top, n), "rb").read()
    check("without a code: it is said", "The PC's code is wanted" in out.split("\n= ")[0])
    check("bridge -k: a wrong one, and the right one", "is not that PC's" in part["a wrong code"] and "The code is right." in part["the right one"], part)
    check("bridge says that there is a folder", "its folder: pc" in part["the right one"])
    l = part["ls"].split("\n")
    check("pc ls: each thing with its size, and its own name where it is another", len([x for x in l if x.strip()]) == 9 and any(x.split()[:1] == ["300000"] and x.endswith("big.bin") for x in l)
          and any("Letter~" in x and x.endswith(pcfolder.LETTER) for x in l), part["ls"])
    g = part["get"]
    check("pc get: a file of 300,000 bytes to the card", open(rig.path("BIG.BIN"), "rb").read() == read("big.bin"))
    check("a file, one with a long name, a directory with all in it", all(w in g for w in ("/tmp/g/notes.txt\n", "/tmp/g/Letter~", "/tmp/g/deep/er/and/deeper/still/file.c\n")), g)
    check("one that is not there: said", "pc: nothing.txt: There is no such thing in the PC's folder" in g, g)
    check("pc cat", "\none\ntwo\n" in g, g)
    s = open(rig.path("SUNSET.SCR"), "rb").read() if os.path.exists(rig.path("SUNSET.SCR")) else b""
    check("a photograph as a screen", len(s) == 16512 and s[2145:2148] == b"LCP" and s[2128] == 1, len(s))
    check("pc put: a directory", read("deep/p/words") == b"one two three\n" and len(read("deep/p/sub/ls")) > 1000)
    check("a file again, from the card", read("deep/BIG.BIN") == read("big.bin"), os.listdir(os.path.join(top, "deep")))
    check("no such directory: said", "deep/again.bin" in part["put"] or "no such thing" in part["put"], part["put"])
    check("mkdir and mv with blanks in the names", read("deep/a new one/more words.txt") == b"one two three\n")
    check("rm, and not the folder itself", not os.path.exists(os.path.join(top, "empty")) and "The folder itself stays" in part["put"])
    check("its list afterwards", "a new one" in part["put"] and "a-new-one" in part["put"], part["put"])


def steps(d, top, rig, b):
    c = d.c
    at = lambda x, y, **more: c.tool("click", x=x, y=y, **more)
    press = lambda x, y: lambda: at(x, y)
    path = lambda n: os.path.join(top, n)
    read = lambda n: open(path(n), "rb").read()
    row = lambda k: 2 * (6 + 19 + 27 + 7 * k + 3)           # the lines of the picture that a row of the list has
    X = lambda col: (8 + col) * 8
    button = lambda col: press(X(col + 3), 2 * (6 + 19 + 12 + 5))

    def until(test, secs=60):
        end = time.time() + secs
        while time.time() < end:
            try:
                if test():
                    return True
            except OSError:
                pass
            time.sleep(1)
        return False

    def menu(y, y2):                    # LinCPC, a group, a program
        d.other(press(30, 390))
        d.other(press(60, y), 10)
        d.other(press(280, y2), 60)

    def item(col, k):                   # a menu of the window's, by its title's column, and a line of it
        d.other(press(X(col), 2 * 21), 10)
        d.other(press(X(col + 2), 2 * (26 + 10 * k + 6)), 4)

    def names(where="/"):
        return [v[3] for v in pcfolder.Folder(b).list(where).values()]

    def open_(k):                       # a click, and a second one
        d.other(press(X(6), row(k)), 4)
        d.other(press(X(6), row(k)), 20)

    for f in (b.ask,):                  # (this test asks from another address: its requests are not the Amstrad's)
        b.ask = lambda path, body=None, headers=(), **more: f(path, body, headers, **more)
    menu(323, 323)
    d.shot("window")
    l = names()
    open_(l.index("notes.txt"))
    time.sleep(3)
    d.still()
    d.type("zero\n")
    d.type("\x13")
    check("a file opened, changed and saved in Notepad goes back to the PC", until(lambda: read("notes.txt") == b"zero\none\ntwo\n"), lambda: read("notes.txt"))
    d.shot("saved")
    time.sleep(6)
    check("once, and what it was is kept", [read(".lincpc-old/" + n) for n in os.listdir(path(".lincpc-old")) if n.endswith("notes.txt")] == [b"one\ntwo\n"])
    d.other(press(130, 390), 4)         # (the PC's window in front again)
    d.shot("back")
    item(3, 1)                          # PC: New directory
    d.type("From the Amstrad\n")
    check("New directory", until(lambda: os.path.isdir(path("From the Amstrad"))), lambda: os.listdir(top))
    d.still()
    d.shot("new-directory")
    l = names()
    d.other(press(X(6), row(l.index("big.bin"))), 4)
    item(3, 2)                          # Rename: its name stands there
    d.type("\x7f" * 20 + "large.bin\n")
    check("Rename", until(lambda: os.path.exists(path("large.bin")) and not os.path.exists(path("big.bin"))), lambda: os.listdir(top))
    d.still()
    l = names()
    d.other(press(X(6), row(l.index("a~b"))), 4)
    item(3, 3)                          # Delete
    d.shot("delete")
    at((14 + 6 + 4) * 8, 2 * (50 + 10 + 26 + 5))
    check("Delete", until(lambda: not os.path.exists(path("a~b"))), lambda: os.listdir(top))
    check("   and it lies in .lincpc-old", any(n.endswith(" a~b") for n in os.listdir(path(".lincpc-old"))))
    d.still()
    item(7, 1)                          # Get into: The SD card
    d.shot("into-the-card")
    l = names()
    d.other(press(X(6), row(l.index("Photos"))), 4)
    got = lambda n: os.path.join(rig.sd, n)
    os.makedirs(got("PHOTOS"))          # (LinCPC asks the card for names in capitals, and a folder of WSL's sees the difference)
    button(18)()                        # Get: a directory
    there = lambda: sum(len(f) for _, _, f in os.walk(got("PHOTOS"))) if os.path.exists(got("PHOTOS")) else 0
    check("Get: a directory with all in it, to the card", until(lambda: there() == 42, 240), there)
    d.still()
    d.shot("photos-got")
    open_(l.index("Photos"))
    l = names("Photos")
    d.shot("photos")
    for _ in range(2):                  # the arrow under the bar
        d.other(press(456, 306), 20)
    d.shot("scrolled")
    for _ in range(4):
        d.other(press(456, 112), 20)
    open_(l.index("Summer 2026"))
    d.shot("summer")
    at(X(6), row(0))
    time.sleep(1)
    at(X(6), row(0))
    time.sleep(12)
    c.tool("move_mouse", x=630, y=2)
    time.sleep(2)
    p = d.shot("the-photograph")
    want = pcfolder.view().resize((int(400 * 200 / 260 + .5) * 2, 400))
    err = n = 0
    for y in range(20, 380, 20):        # fields of 16 by 8 dots, their middle colour
        for x in range(40, 560, 32):
            f = [p[y + j][x + i] for j in range(0, 16, 2) for i in range(0, 32, 2)]
            g = [sum(v[k] for v in f) / len(f) for k in range(3)]
            w = want.resize((want.width // 32, 20), 2).getpixel((min((x - 12) // 32, want.width // 32 - 1), min(y // 20, 19)))
            err += sum(abs(a - b) for a, b in zip(g, w)) / 3
            n += 1
    check("a photograph on the whole screen, in its own colours", err / n < 45, err / n)
    d.other(lambda: d.type(" "), 50)
    time.sleep(4)
    d.still()
    d.shot("the-desktop-again")
    button(0)()                         # Parent, twice
    time.sleep(3)
    d.still()
    d.other(button(0), 20)
    d.shot("top")
    d.other(press(456, 20), 20)         # closed: the file that was opened may still be
    d.shot("close")
    at((14 + 6 + 4) * 8, 2 * (50 + 10 + 26 + 5))
    time.sleep(4)
    d.still()


if __name__ == "__main__":
    sys.exit(main())
