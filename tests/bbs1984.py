#!/usr/bin/env python3
"""The BBS in LinCPC (plan item 259), in 1984 with its M4 Board: two callers of the test's at once, files by XMODEM, a game; and telnet,
which calls a BBS on this PC (tests/bbs.py's).

    python3 tests/bbs1984.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)
"""
import os, random, shutil, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bbs, mcp
from deskcomm import Desk, by_hand
from rig1984 import ROOT, Rig, address, check, done, emulator

COMMANDS = r"""cp /mnt/mcp.cnf /etc/mcp.conf
cpk -y -s /mnt/repo/0.9.0 install mcp story bbs telnet
cp /mnt/mcp.cnf /etc/mcp.conf
cat /etc/svctab
cat /etc/bbs.conf
grep bbs /etc/passwd
ls -l /var/bbs
service mcp start
service bbs start
"""


class Cpc:
    """where a Caller goes: the Amstrad's port 6400"""
    first = b"\xff\xf1"                 # (the tunnel of mcp.py connects when the caller has said something: telnet's "nothing")

    def __init__(self, port):
        self.address = ("127.0.0.1", port)

    def read(self, name):
        return b""


def main():
    emu = emulator("bbs1984")
    bbs.build()
    bbs.Caller.patience = 60
    with Rig(emu, "bbs", "mount /mnt\nmount /usr\nchmod 755 /usr/bin/cpk\nsh /mnt/T.SH >/tmp/out 2>&1\ncp /tmp/out /mnt/OUT.TXT\n") as rig:
        shutil.copytree(os.path.join(ROOT, "dist", "repo", "0.9.0"), rig.path("repo/0.9.0"))
        rig.put("usr/bin/cpk", open(os.path.join(ROOT, "build", "cpk", "CPK"), "rb").read())
        rig.put("mcp.cnf", "# the test's\ntoken %s\nport 8000\n" % mcp.TOKEN)
        rig.put("T.SH", COMMANDS)
        rig.boot(frames=200000)
        tun, line = mcp.Tunnel(rig.work, 8000), None
        try:
            c = mcp.Client(tun.port, timeout=90)
            if not check("the packages are installed", rig.wait("OUT", 600), os.listdir(rig.sd)):
                return done("bbs1984")
            out = rig.read("OUT").replace("\r", "")
            print("  " + out[-1800:].strip().replace("\n", "\n  "))
            check("the service, its settings and its user", "bbs:/usr/bin/bbsd\n" in out and "door The last disc" in out and "\nbbs:x:" in out and "bbs: running" in out, out[-900:])
            line = mcp.Tunnel(rig.work, 6400)
            time.sleep(4)
            if os.environ.get("BY_HAND"):
                folder = os.path.join(ROOT, "build", "bbs1984")
                os.makedirs(folder, exist_ok=True)
                return by_hand(Desk(c, folder), rig=rig, mcp=mcp, bbs=bbs, cpc=Cpc(line.port), steps=steps, calls=calls)
            steps(rig, c, Cpc(line.port))
            calls(rig, c)
        finally:
            tun.close()
            if line:
                line.close()
    return done("bbs1984")


def steps(rig, c, cpc):
    see = lambda: mcp.text(c.tool("read_screen"))

    def key(s, what, secs=60):          # typed at the Amstrad, and then that is to be seen
        c.tool("type_text", text=s)
        end = time.time() + secs
        while time.time() < end:
            t = see()
            if what in t:
                return t
            time.sleep(1)
        raise AssertionError("no %r on the screen:\n%s" % (what, t))
    key("", "login:", 120)
    key("root\n", "assword")
    key("lincpc\n", "#")
    # ---- its keeper, at the Amstrad itself
    key("bbs\n", "none yet")
    key("new\n", "others shall see")
    key("Sysop\n", "or more:")
    key("a secret\n", "Once more")
    key("a secret\n", "(Y/n)", 90)
    t = key("y", "the keeper's")
    check("at the machine itself: the keeper", "You are" in t or "X  the keeper's" in t, t)
    # ---- two callers
    a = bbs.Caller(cpc)
    t0 = time.time()
    t = a.join("Maria")
    print("      somebody new is in after %.0f s" % (time.time() - t0))
    check("a caller: the welcome, a name, the menu", "runs on an Amstrad CPC" in a.text and "minutes left" in t, a.text[-800:])
    b = bbs.Caller(cpc, ansi=False)
    b.join("nikos")
    a.say("m"), a.until("\n? "), a.say("2"), a.until("\n? "), a.say("w"), a.until("About: ")
    a.line("Μια δοκιμή", "> "), a.line("Hello all,", "> "), a.line("δύο", "> "), a.line("", "go on: "), a.say("s"), a.until("It is there."), a.until("goes on."), a.say("\r\0"), a.until("\n? ")
    b.say("m")
    t = b.until("\n? ")
    b.say("2"), b.until("\n? "), b.say("r")
    t2 = b.until("enough: ")
    check("a message from one to the other", "2  Amstrad CPC, 1 new" in t and "Μια δοκιμή" in t2 and "From Maria, " in t2 and "Hello all,\nδύο\n" in t2, (t, t2))
    b.say("q"), b.until("goes on."), b.say("\r\0"), b.until("\n? "), b.say("q"), b.until("\n? "), b.say("q"), b.main()
    a.say("q"), a.until("\n? "), a.say("q"), a.main()
    # ---- files
    rnd = random.Random(7)
    data = bytes(rnd.randrange(256) for _ in range(9000)) + b"\xff" * 200 + b"\r\0\r\n" * 10 + b"end"
    for size in (128, 1024):
        a.say("f"), a.until("\n? "), a.say("u"), a.until("name: "), a.line("F%d.BIN" % size, "What is it? "), a.say("random\r\0"), a.until("send ...\n")
        t0 = time.time()
        ok = bbs.X(a, 1, .05).put(data, size)
        t = a.until("goes on.")
        n = time.time() - t0
        check("a file to the Amstrad by XMODEM, %d (%.0f bytes a second)" % (size, len(data) / n), ok and "%d bytes. Done." % len(data) in t, t)
        a.say("\r\0"), a.until("\n? "), a.say("d"), a.until("name: "), a.line("F%d.BIN" % size, "128? "), a.say("k" if size == 1024 else "\r\0"), a.until("receive ...\n")
        t0 = time.time()
        got, sizes = bbs.X(a, 2, .05).get()
        n = time.time() - t0
        a.until("goes on.")
        check("   and back (%.0f bytes a second)" % (len(data) / n), got[:len(data)] == data and max(sizes) == size, (len(got), sizes))
        a.say("\r\0"), a.until("\n? "), a.say("q"), a.main()
    # ---- a game, which wants a terminal of its own
    a.say("g")
    t = a.until("\n? ")
    a.say("1")
    t2 = a.until(">")
    a.say("look\r\0")
    t3 = a.until(">")
    a.say("quit\r\0")
    t4 = a.until("ends it]")
    a.say(" ")
    t5 = a.until("goes on.")
    check("a game", "The last disc, an adventure" in t and len(t2) > 100 and len(t3) > 30, (t, t2, t3, t4, t5))
    a.say("\r\0"), a.until("\n? "), a.say("q"), a.main()
    # ---- who is here, talk
    b.say("w")
    t = b.until("goes on.")
    check("who is here", "Maria           line 1" in t and "nikos           line 2: you" in t and "Sysop           at the Amstrad itself" in t, t)
    b.say("\r\0"), b.main()
    a.say("t"), a.until("goes back.\n"), b.say("t"), b.until("goes back.\n")
    time.sleep(2)
    a.say("Hello there\r\0")
    b.until("Maria: Hello there\n")
    b.say("γειά\r\0")
    check("talk", "nikos comes" in a.until("nikos: γειά\n"))
    a.say("/q\r\0"), a.main(), b.say("/q\r\0"), b.main()
    # ---- one hangs up, one goes as one should, and both lines are free again
    a.s.close()
    b.away()
    time.sleep(3)
    for k in range(3):
        a = bbs.Caller(cpc)
        a.login("maria")
        t = a.until("this is call %d" % (k + 2))
        a.main()
        a.away()
    check("who hangs up frees the line; three calls more", True)
    key("q", "Do you want")
    key("y", "Until next time")
    key("ls -l /var/bbs/files; ps | grep bbs\n", "F1024.BIN")
    t = see()
    check("what came belongs to the user bbs", all("bbs" in l for l in t.split("\n") if ".BIN" in l and l.startswith("-")), t)
    key("clear\n", "#")


def calls(rig, c):
    """telnet, to a BBS on this PC"""
    see = lambda: mcp.text(c.tool("read_screen"))
    h = bbs.House(host="0.0.0.0")
    h.put("welcome.txt", b"CP437: \xda\xc4\xc4\xbf \xb0\xb1\xb2 \x82, UTF-8: \xce\xb1\xce\xb2 \x1b[1;37;44mcolour\x1b[0m.\n")
    data = open(os.path.join(ROOT, "build", "TELNET"), "rb").read()
    h.put("files/TELNET", data)

    def key(s, what, secs=60):
        c.tool("type_text", text=s)
        end = time.time() + secs
        while time.time() < end:
            t = see()
            if what in t:
                return t
            time.sleep(1)
        raise AssertionError("no %r on the screen:\n%s" % (what, t))
    t = key("telnet %s %d\n" % (address(), h.s.getsockname()[1]), "none yet")
    check("telnet calls a BBS: old letters, colours left out", "CP437: +--+ :%# e, UTF-8: " in t and " colour." in t and "[1;" not in t, t)
    key("new\n", "others shall see"), key("Cpc\n", "or more:"), key("a secret\n", "Once more"), key("a secret\n", "(Y/n)")
    t = key("y", "minutes left")
    check("   its menu", "M  messages" in t, t)
    key("f", "XMODEM"), key("d", "name:"), key("TELNET\n", "128?"), key("k", "receive ..."), key("\x1d", "[Q end"), key("r", "name here"), key("/mnt/GOT.BIN\n", "It comes")
    t = key("", "Done.", 120)
    time.sleep(3)
    got = open(rig.path("GOT.BIN"), "rb").read()
    check("   a file by XMODEM", got == data, (len(got), len(data), t))
    t = key("\n", "minutes left" if False else "?")
    key("\x1d", "[Q end"), key("q", "Ended from here")
    t = key("clear; telnet\n", "Where to")
    check("   the call has a number the next time", "1  %s %d" % (address(), h.s.getsockname()[1]) in t, t)
    key("1\n", "Your name here")
    h.s.close()
    for p in h.lines.values():
        p.terminate()
    check("   it is said when the other side ends it", "The other side has ended it." in key("", "has ended it"))


if __name__ == "__main__":
    sys.exit(main())
