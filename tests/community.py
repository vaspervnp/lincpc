#!/usr/bin/env python3
"""Community on the console (plan item 209): LinCPC in 1984 with its M4 Board, and the web site on this PC. The
login with a code, works sent and fetched, the scores of the games, logging out.

    python3 tests/community.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)
"""
import os, re, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig1984 import ROOT, Rig, address, check, done, emulator
from webrig import Amstrad, Browser, Site
import web

SCRIPT = """echo http://%(host)s:%(port)d >/etc/community
echo cellar >/etc/hostname
cp /mnt/COMMUNIT /tmp/c; chmod 755 /tmp/c
cd /tmp
echo == nobody
./c
./c send hello.c
echo == login
./c login ABCD-EFGH-JKLM
./c login 12345
echo %(code)s >code
./c login <code
ls -l /root/.community
./c
echo == send
cp /mnt/SUN.SCR sun.scr
cp /mnt/HELLO.C hello.c
cp /mnt/DAWN.MUS dawn.mus
echo "Sunset at Matala" >say
echo "The sea is on fire" >>say
echo y >>say
./c send sun.scr <say
./c -y send hello.c "Hello, world" "The first program"
./c -y send dawn.mus Dawn
echo n >no
./c send hello.c "Not this" <no
echo words >"bad name"
./c -y send "bad name" x
./c -y send /nowhere x
./c -y send hello.c "Hello again"
echo == list
./c list
./c list pictures
./c list a big
./c list source hello world
./c list music nothing
./c show %(big)s
echo == get
./c get %(big)s
cp big.dsk /mnt/BIG.BIN
./c get 1 sun2.scr
cp sun2.scr /mnt/SUN2.BIN
./c get 1 sun2.scr <no
./c get 999
ls -l big.dsk
echo == count
cp /root/.community keep
./c -y remove %(hello)s
cp keep /root/.community
./c -y remove 3
echo == rooms
cp /mnt/MY.BOX my.box
./c -y send my.box "My rooms"
./c list rooms
echo == scores
./c scores
echo 420 >/root/.snake
echo "38 0 512" >/root/.mines
echo 6 >/root/.boxes
./c -y scores
./c table
./c table mines-9x9
./c table poker
echo == out
./c logout
ls /root/.community
./c -y scores
echo == gone
echo http://%(host)s:%(shut)d >/etc/community
./c list
"""


def main():
    emu = emulator("community")
    folder = os.path.join(ROOT, "build", "web1984")
    with Site(folder, host="0.0.0.0") as site, Rig(emu, "comm", "mount /mnt\ncp /mnt/T.SH /tmp/t\nsh /tmp/t >/tmp/out\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        b = Browser(site)
        b.join("maria", "a long password")
        other = Browser(site)
        other.join("nikos", "nikos password")
        k = Amstrad(site)
        k.login(other.code())
        inks = [1, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 3, 11]
        sun = web.screen(0, inks, lambda x, y: (x // 5 + y // 9) % 16)
        hello = b'#include <stdio.h>\nint main() { printf("hello\\n"); return 0; }\n'
        dawn = open(os.path.join(ROOT, "build", "dawn.mus"), "rb").read()
        big = os.urandom(30000)
        first = 1                               # (the works of this Amstrad begin with 1: the other's come after)
        for name, data in (("SUN.SCR", sun), ("HELLO.C", hello), ("DAWN.MUS", dawn), ("MY.BOX", b"; One\n######\n#@$ .#\n######\n")):
            rig.put(name, data)
        for f in ("COMMUNIT",):
            rig.put(f, open(os.path.join(ROOT, "build", "community", f), "rb").read())
        k.signed("/api/scores", b"snake 510\nmines-9x9 55\n")
        # (the picture has to be work 1: the other's file is sent when it is there)
        rig.put("T.SH", SCRIPT % dict(host=address(), port=site.port, code=b.code().lower(), big=4, hello=2, shut=9))
        rig.boot()
        t = time.time()
        while time.time() - t < 500 and k.ask("/api/works")[1].decode().count("\tmaria\t") < 3:
            time.sleep(.3)
        status, answer = k.send("program", "big.dsk", "A big one", "30000 bytes\nof nothing".replace("\n", " "), big)
        check("the other's work is number 4", answer == "new 4\n", answer)
        check("the script ends", rig.wait("OUT", 900), os.listdir(rig.sd))
        print("  %.0f s" % (time.time() - t))
        text = open(rig.path("OUT.TXT"), "rb").read().rstrip(b"\x1a").decode("latin1") if os.path.exists(rig.path("OUT.TXT")) else ""
        open(os.path.join(folder, "out.txt"), "w").write(text)
        part = dict((p.split("\n", 1) + [""])[:2] for p in text.split("== ")[1:])
        got = lambda name, *want: all(w in part.get(name, "") for w in want)
        show = lambda name: part.get(name, text[-800:])
        check("nobody is logged in: said, and nothing is sent", got("nobody", "not logged in", "community: log in first"), show("nobody"))
        check("a wrong code, and one that is none", got("login", "that code is wrong, too old or was used", "a code has twelve letters and digits"), show("login"))
        check("the login with the site's code, the key for its owner's eyes only", got("login", "Logged in as maria.", "-rw-------", "logged in as maria"), show("login"))
        check("a picture: its title asked for, what is public said", got("send", "Title: Description", "PUBLIC", "It is there: ", "/works/1\n"), show("send"))
        page = b.go("/works/1").plain()
        check("the site has it", "Sunset at Matala" in page and "The sea is on fire" in page, page)
        check("byte for byte", k.ask("/api/works/1/file") == (200, sun))
        check("a text and a song", got("send", "a source text", "/works/2\n", "a song", "/works/3\n"), show("send"))
        check("a no is a no", part.get("send", "").count("It is there") == 3, show("send"))
        check("what cannot be sent", got("send", "takes names of 1 to 14", "there is no such file"), show("send"))
        check("sent again it is changed", got("send", "Changed: "), show("send"))
        lines = part.get("list", "").split("\n")
        check("the list, the newest first", len(lines) > 5 and re.match(r"    2 source  hello.c +maria +Hello again$", lines[1])
              and re.match(r"    4 program big.dsk +nikos +A big one$", lines[2]), show("list"))
        check("of one kind, by words, and nothing", got("list", "nothing was found") and part["list"].count("Sunset") == 2 and part["list"].count("Hello again") == 1, show("list"))
        check("one work and its text", got("list", "A big one\nbig.dsk, program of 30000 bytes, by nikos, 20", "30000 bytes of nothing"), show("list"))
        rig_big = open(rig.path("BIG.BIN"), "rb").read() if os.path.exists(rig.path("BIG.BIN")) else b""
        check("fetched, byte for byte", rig_big[:30000] == big and got("get", "big.dsk is here. Nobody has looked"), (len(rig_big), show("get")))
        check("a program may be run", got("get", "-rwxr-xr-x"), show("get"))
        check("the picture comes back as it was", open(rig.path("SUN2.BIN"), "rb").read()[:16384] == sun, show("get"))
        check("nothing is written over without a yes; a work that is none", got("get", "sun2.scr is there already.", "there is no such work"), show("get"))
        check("rooms for boxes", got("rooms", "a file of rooms for boxes", "/works/5\n", "    5 room    my.box") and
              b.go("/works/5/room/1.svg").status == 200, show("rooms"))
        check("a count that went back is put right by the site", part.get("count", "").count("It is gone from the site.") == 2 and k.ask("/api/works/3")[0] == 404, show("count"))
        check("no scores yet; then the games' best", got("scores", "kept no score", "snake: place 2 of 2, with 420", "mines-9x9: place 1 of 2, with 38",
                                                       "mines-30x16: place 1 of 1, with 512", "boxes: place 1 of 1, with 5"), show("scores"))
        check("the tables", got("scores", "snake        510 points, nikos", "blocks       -", "1. maria            38", "2. nikos            55", "keeps no scores of that game"), show("scores"))
        check("logged out, here and there", got("out", "Logged out.", "log in first") and "cellar" not in b.go("/mine").plain() and ".community\n" not in part.get("out", "").replace("/root/.community:", ""), show("out"))
        check("a site that is not there", got("gone", "the connection was refused"), show("gone"))
        log = open(os.path.join(folder, "site.log")).read()
        check("nothing went wrong on the site", "fail:" not in log and "Exception" not in log, log[-1500:])
    return done("community")


if __name__ == "__main__":
    sys.exit(main())
