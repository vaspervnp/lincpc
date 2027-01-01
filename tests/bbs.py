#!/usr/bin/env python3
"""The BBS (sdk/bbs, plan item 259) on this PC: the same source made for Linux, each caller a telnet client of the test's.

    python3 tests/bbs.py        (make test-bbs)
"""
import atexit, os, pty, random, re, select, shutil, socket, subprocess, sys, tempfile, threading, time, tty

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from reader import check
from webrig import ROOT, empty

WORK = os.path.join(ROOT, "build", "bbs")
PROGRAM = os.path.join(WORK, "bbs")
IAC, DONT, DO, WONT, WILL = 255, 254, 253, 252, 251


def build():
    empty(WORK)
    r = subprocess.run(["g++", "-std=c++17", "-funsigned-char", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", "-w", "-o", PROGRAM, os.path.join(ROOT, "sdk", "bbs", "bbs.cpp")], capture_output=True, text=True)
    if r.returncode:
        raise SystemExit(r.stderr)


CONF = """# the test's
name The test's board
dir %s
board General
board Amstrad CPC
door A game|/usr/bin/story x
minutes %d
%s"""


class House:
    """a BBS: its folder, and a port behind which each connection gets a bbs -l N, as bbsd does it"""
    def __init__(self, more="", minutes=60, host="127.0.0.1"):
        self.dir = tempfile.mkdtemp(prefix="bbs")       # (a short path: it has 39 letters at most)
        atexit.register(shutil.rmtree, self.dir, True)
        os.makedirs(os.path.join(self.dir, "files"))
        self.conf = os.path.join(WORK, "bbs.conf")
        open(self.conf, "w").write(CONF % (self.dir, minutes, more))
        self.env = dict(os.environ, BBS_CONF=self.conf, ASAN_OPTIONS="detect_leaks=0", LC_ALL="C.UTF-8")
        self.s = socket.create_server((host, 0))
        self.lines, self.errors = {}, []
        threading.Thread(target=self.wait, daemon=True).start()

    def wait(self):
        while True:
            try:
                c, _ = self.s.accept()
            except OSError:
                return
            n = next(k for k in range(1, 9) if k not in self.lines or self.lines[k].poll() is not None)
            self.lines[n] = subprocess.Popen([PROGRAM, "-l", str(n)], stdin=c, stdout=c, stderr=open(os.path.join(WORK, "errors"), "a"), env=self.env)
            c.close()

    def put(self, name, data):
        with open(os.path.join(self.dir, name), "wb") as f:
            f.write(data if isinstance(data, bytes) else data.encode())

    def read(self, name):
        try:
            return open(os.path.join(self.dir, name), "rb").read()
        except OSError:
            return b""

    def said(self):
        return open(os.path.join(WORK, "errors")).read() if os.path.exists(os.path.join(WORK, "errors")) else ""


class Caller:
    patience = 10

    """a telnet client; ansi: a terminal that answers where its cursor is"""
    def __init__(self, house, ansi=True, utf8=True):
        self.h, self.ansi, self.utf8, self.raw, self.text, self.at, self.down, self.binary = house, ansi, utf8, b"", "", 0, False, False
        self.open()

    def open(self):
        self.s = socket.create_connection(self.h.address if hasattr(self.h, "address") else self.h.s.getsockname())
        self.s.sendall(getattr(self.h, "first", b""))

    def write(self, b):
        self.s.sendall(b)

    def read(self, secs):
        self.s.settimeout(secs)
        try:
            b = self.s.recv(4000)
        except TimeoutError:
            return None
        except ConnectionError:
            b = b""
        return b

    def some(self, secs=.1):
        """what has come, telnet's own taken out: False if nothing"""
        b = self.read(secs)
        if b is None:
            return False
        if not b:
            self.down = True
            return False
        self.raw += b
        out = b""
        while self.raw:
            if self.raw[0] != IAC:
                i = self.raw.find(IAC)
                i = len(self.raw) if i < 0 else i
                out += self.raw[:i]
                self.raw = self.raw[i:]
            elif len(self.raw) < 2 or self.raw[1] > 250 and self.raw[1] < 255 and len(self.raw) < 3:
                break
            elif self.raw[1] == IAC:
                out += b"\xff"
                self.raw = self.raw[2:]
            else:
                if self.raw[1] == DO and self.raw[2] == 0:
                    self.write(bytes([IAC, WILL, 0]))
                self.raw = self.raw[3:]
        self.bytes = getattr(self, "bytes", b"") + out
        t = out.decode("utf-8", "replace") if self.utf8 else out.decode("latin-1")
        if "\x1b[6n" in t and self.ansi:
            self.write(b"\x1b[1;1R")
        self.text += re.sub(r"\x1b\[[0-9;]*[A-Za-z]", "", t).replace("\r", "")
        return True

    def until(self, what, secs=0):
        """what has come since the last time, up to and with this text"""
        end = time.time() + (secs or self.patience)
        while time.time() < end:
            i = self.text.find(what, self.at)
            if i >= 0:
                got = self.text[self.at:i + len(what)]
                self.at = i + len(what)
                return got.replace("\r", "")
            if not self.some() and self.down:
                break
        got = self.text[self.at:]
        raise AssertionError("no %r in %r" % (what, got[-600:]))

    def say(self, s):
        self.write(s.encode() if isinstance(s, str) else s)

    def line(self, s, then="? "):
        self.say(s + "\r\0")
        return self.until(then)

    def join(self, name, password="a secret", greek="y"):
        self.until("none yet): ")
        self.line("new", "others shall see: ")
        self.line(name, "or more: ")
        self.line(password, "Once more: ")
        self.say(password + "\r\0")
        self.until("αβγ? (Y/n) " if self.utf8 else "? (Y/n) ")
        self.say(greek)
        return self.until("left. ? " if getattr(self, "timed", True) else "\n? ") if not self.h.read("news.txt") else self.news()

    def news(self):
        t = self.until("goes on.")
        self.say("\r\0")
        return t + self.until("? ")

    def login(self, name, password="a secret"):
        self.until("Your name here")
        self.until(": ")
        self.line(name, "Password: ")
        self.say(password + "\r\0")

    def main(self):
        return self.until("\n? " if not getattr(self, "timed", True) else "minutes left. ? ")

    def away(self):
        self.say("q")
        self.until("(Y/n) ")
        self.say("y")
        t = self.until("!\n") if False else self.until("Until next time")
        end = time.time() + 5
        while not self.down and time.time() < end:
            self.some()
        self.s.close()
        return t


class Keeper(Caller):
    """who sits at the machine itself: bbs on a terminal"""
    timed = False

    def open(self):
        self.pid, self.fd = pty.fork()
        if not self.pid:
            tty.setraw(0)
            os.execve(PROGRAM, [PROGRAM], self.h.env)

    def write(self, b):
        os.write(self.fd, b)

    def read(self, secs):
        if not select.select([self.fd], [], [], secs)[0]:
            return None
        try:
            return os.read(self.fd, 4000)
        except OSError:
            return b""

    def away(self):
        self.say("q")
        self.until("(Y/n) ")
        self.say("y")
        self.until("Until next time")
        while self.some(1):
            pass
        os.close(self.fd)
        os.waitpid(self.pid, 0)


def crc(b):
    c = 0
    for x in b:
        c ^= x << 8
        for _ in range(8):
            c = (c << 1 ^ 0x1021 if c & 0x8000 else c << 1) & 0xFFFF
    return c


class X:
    """XMODEM at the caller's end"""
    def __init__(self, c, seed=1, faults=0.0):
        self.c, self.buf, self.rnd, self.faults = c, b"", random.Random(seed), faults
        c.bytes = b""

    def byte(self, secs=5):
        end = time.time() + secs
        while not self.c.bytes:
            if not self.c.some(.05) and (time.time() > end or self.c.down):
                return None
        b, self.c.bytes = self.c.bytes[0], self.c.bytes[1:]
        return b

    def out(self, b):
        self.c.write(b.replace(b"\xff", b"\xff\xff"))

    def get(self, with_crc=True):
        """a file from there"""
        o, no, sizes = b"", 1, set()
        time.sleep(.3)
        self.c.bytes = b""
        self.out(b"C" if with_crc else b"\x15")
        while True:
            h = self.byte()
            if h == 4:
                self.out(b"\x06")
                return o, sizes
            if h not in (1, 2):
                if h is None:
                    raise AssertionError("nothing comes")
                continue
            size = 128 if h == 1 else 1024
            b = bytes(self.byte() for _ in range(2 + size + (2 if with_crc else 1)))
            body, check_ = b[2:2 + size], b[2 + size:]
            good = b[0] ^ b[1] == 255 and (crc(body) == check_[0] << 8 | check_[1] if with_crc else sum(body) & 255 == check_[0])
            assert good, (b[:3], size)
            if self.rnd.random() < self.faults:     # (as if it had been spoilt on the way)
                self.out(b"\x15")
                continue
            if b[0] == no & 255:
                o += body
                no += 1
                sizes.add(size)
            self.out(b"\x06")

    def put(self, data, size=128, with_crc=True):
        """a file to there: True it was taken"""
        end = time.time() + 30
        while (b := self.byte(10)) != (67 if with_crc else 21):
            assert b is not None and time.time() < end, b
        no = 1
        for i in range(0, len(data), size):
            body = data[i:i + size].ljust(size, b"\x1a")
            for _ in range(12):
                x = crc(body)
                block = bytes([1 if size == 128 else 2, no & 255, 255 - (no & 255)]) + body + (bytes([x >> 8, x & 255]) if with_crc else bytes([sum(body) & 255]))
                if self.rnd.random() < self.faults:
                    k = self.rnd.randrange(3, len(block))
                    block = block[:k] + bytes([block[k] ^ 1]) + block[k + 1:] if self.rnd.random() < .6 else block[:k]
                self.out(block)
                a = self.byte(12)
                while a == 67:
                    a = self.byte(12)
                if a == 6:
                    break
                if a == 24:
                    return False
            else:
                return False
            no += 1
        self.out(b"\x04")
        return self.byte() == 6


def main():
    build()
    h = House()
    h.put("welcome.txt", "Καλώς ήρθες! Welcome.\n")
    if os.path.exists(os.path.join(WORK, "errors")):
        os.unlink(os.path.join(WORK, "errors"))
    k = Keeper(h)
    t = k.until("none yet): ")
    check("at the machine itself: the welcome, in Greek too", "Καλώς ήρθες! Welcome.\n" in t and " The test's board " in t, t)
    k.at = 0
    t = k.join("Sysop")
    check("the first one is the keeper", "You are the keeper" in t and " X  the keeper's" in t, t)
    k.say("x")
    k.until("\n? ")
    k.say("n")
    k.until("> ")
    k.line("The board has opened.", "> ")
    k.line("Νέα: 1η Ιανουαρίου", "> ")
    k.line("", "go on: ")
    k.say("s")
    k.until("goes on.")
    k.say("\r")
    k.until("\n? ")
    check("the keeper writes the news", h.read("news.txt").decode() == "The board has opened.\nΝέα: 1η Ιανουαρίου\n", h.read("news.txt"))
    k.say("q")
    k.until("\n? ")
    # ---- two callers
    a = Caller(h)
    t = a.join("Maria")
    check("somebody new: a name, a password, the letters; the news", "The board has opened.\nΝέα: 1η Ιανουαρίου" in t and "minutes left" in t and " X " not in t, t)
    check("   the password is not there as it is", b"a secret" not in h.read("users") and len(h.read("users")) == 128, h.read("users"))
    b = Caller(h, ansi=False, utf8=False)
    t = b.until("none yet): ")
    check("a terminal that knows neither ANSI nor UTF-8 gets neither: Greek in Latin letters after it is asked", b"\x1b[7m" not in b.text.encode("latin-1") , t)
    b.at = 0
    b.join("nikos", greek="n")
    b.say("n")
    t = b.until("goes on.")
    check("   its news", "Nea: 1h Ianoyarioy" in t, t)
    b.say("\r\0")
    b.main()
    # ---- a message, and an answer
    a.say("m")
    t = a.until("\n? ")
    check("the boards", " 1  General\n" in t and " 2  Amstrad CPC\n" in t, t)
    a.say("2")
    a.until("\n? ")
    a.say("w")
    a.until("About: ")
    a.line("Μια δοκιμή", "> ")
    a.line("Hello all,", "> ")
    a.line("this is the secnod line", "> ")
    a.line("τρίτη", "> ")
    a.line("", "go on: ")
    a.say("c")
    t = a.until("Which one? ")
    check("the lines of it", "1: Hello all,\n2: this is the secnod line\n3: τρίτη\n" in t, t)
    a.line("2", "> ")
    a.until("line")
    a.line("\x15this is the second line", "> ")
    a.line("", "go on: ")
    a.say("s")
    a.until("It is there.")
    a.say("\r\0")
    a.until("\n? ")
    a.say("q"), a.until("\n? "), a.say("q"), a.main()
    b.say("m")
    t = b.until("\n? ")
    check("the other one sees that there is something new", " 2  Amstrad CPC, 1 new\n" in t and " 1  General\n" in t, t)
    b.say("2"), b.until("\n? "), b.say("r")
    t = b.until("enough: ")
    check("   and reads it, corrected, in Latin letters", "Mia dokimh" in t and "From Maria, " in t and "this is the second line\ntrith\n" in t and "D delete" not in t, t)
    b.say("a")
    b.until("(y/N) ")
    b.say("y")
    b.until("About: Re: Mia dokimh" if False else "About: ")
    b.say("\r\0")
    b.until("> ")
    b.line("I see it.", "> ")
    b.line("", "go on: ")
    b.say("s")
    b.until("goes on.")
    b.say("\r\0")
    t = b.until("enough: ")
    check("an answer", "Re: Mia dokim" in t and "> Hello all,\n" in t and "I see it.\n" in t, t)
    b.say("\r\0")
    t = b.until("goes on.")
    check("   and that was the last", "That was the last." in t, t)
    b.say("\r\0"), b.until("\n? "), b.say("q"), b.until("\n? "), b.say("q"), b.main()
    a.say("m"), a.until("\n? "), a.say("2"), a.until("\n? "), a.say("l")
    t = a.until("goes on.")
    check("the list of a board, what is new with a star", re.search(r"\n 1     Maria          Μια δοκιμή", t) and re.search(r"\n\*2     nikos          Re: Μια δοκιμ ", t), t)
    a.say("\r\0"), a.until("\n? "), a.say("r")
    t = a.until("enough: ")
    check("   with what it answers to", "> Hello all,\n> this is the second line\n> τρίτη\n" in t and "I see it.\n" in t, t)
    a.say("-")
    t = a.until("enough: ")
    check("   the one before, one's own: to be deleted", "D delete" in t, t)
    a.say("d"), a.until("(y/N) "), a.say("y"), a.until("It is gone."), a.until("enough: "), a.say("q"), a.until("goes on."), a.say("\r\0"), a.until("\n? "), a.say("l")
    t = a.until("goes on.")
    check("   it is not in the list any more", "Maria" not in t and "nikos" in t, t)
    a.say("\r\0"), a.until("\n? "), a.say("q"), a.until("\n? "), a.say("q"), a.main()
    # ---- private
    a.say("p"), a.until("\n? "), a.say("w"), a.until("To: ")
    t = a.line("nobody", "To: ")
    check("private mail: to somebody who is not here", "Nobody here has that name" in t)
    a.line("NIKOS", "About: ")
    a.line("Between us", "> "), a.line("a word", "> "), a.line("", "go on: "), a.say("s"), a.until("goes on."), a.say("\r\0"), a.until("\n? "), a.say("q"), a.main()
    k.say("p"), k.until("\n? "), k.say("l")
    t = k.until("goes on.")
    check("   a third one does not see it, the keeper not either", "Nothing yet." in t, t)
    k.say("\r"), k.until("\n? "), k.say("n"), k.until("Number: "), k.say("1\r")
    t = k.until("goes on.")
    check("   nor by its number", "There is none." in t and "a word" not in t, t)
    k.say("\r"), k.until("\n? "), k.say("q"), k.until("\n? ")
    b.say("p")
    t = b.until("\n? ")
    b.say("r")
    t2 = b.until("enough: ")
    check("   who it is for does", "the new ones, 1" in t and "From Maria to nikos" in t2 and "a word\n" in t2, (t, t2))
    b.say("q"), b.until("goes on."), b.say("\r\0"), b.until("\n? "), b.say("q"), b.main()
    # ---- files
    rnd = random.Random(5)
    data = bytes(rnd.randrange(256) for _ in range(5000)) + b"\xff" * 300 + b"\r\n\r\0\n" * 20 + b"end"
    h.put("files/GAME.DSK", data)
    h.put("files/readme.txt", "Line one\r\nγραμμή δύο\n" + "more\n" * 30)
    h.put("files.txt", "GAME.DSK\tSysop\tA game for all\n")
    a.say("f"), a.until("\n? "), a.say("l")
    t = a.until("goes on.")
    check("files: the list", re.search(r"GAME.DSK +5403 +Sysop +A game for all", t) and "readme.txt" in t, t)
    for block, with_crc, faults in (("\r\0", True, 0), ("k", True, 0), ("\r\0", False, 0), ("k", True, .3)):
        a.say("\r\0"), a.until("\n? "), a.say("d"), a.until("name: "), a.line("GAME.DSK", "128? "), a.say(block), a.until("receive ...\n")
        got, sizes = X(a, 3, faults).get(with_crc)
        t = a.until("goes on.")
        check("   got by XMODEM, %s, %s%s" % ("1024" if block == "k" else "128", "CRC" if with_crc else "a sum", ", three blocks in ten spoilt" if faults else ""), got[:len(data)] == data and set(got[len(data):]) <= {26} and max(sizes) == (1024 if block == "k" else 128) and "5403 bytes. Done." in t, (len(got), sizes, t))
    a.say("\r\0"), a.until("\n? "), a.say("r"), a.until("name: "), a.say("readme.txt\r\0")
    t = a.until("Q stops")
    a.say("q")
    t2 = a.until("goes on.")
    check("   a text read here, a page at a time", "Line one \nγραμμή δύο\n" in t and "more" not in t2, (t, t2))
    a.say("\r\0"), a.until("\n? "), a.say("r"), a.until("name: "), a.line("GAME.DSK", "goes on.")
    check("   what is no text is not shown", "It is no text" in a.text[-200:], a.text[-200:])
    for name in ("../users", "/etc/passwd", ".hidden", "a b", "x" * 14 + "y", "-x"):
        a.say("\r\0"), a.until("\n? "), a.say("r"), a.until("name: "), a.say(name + "\r\0")
        t = a.until("? ") if name[0] != "x" else a.until("goes on.")
        ok = "No file can have that name" in t or "There is none" in t
        if not ok:
            break
        if "goes on" not in t:
            a.say("l"), a.until("goes on.")
    check("   no way out of their directory", ok, (name, t))
    up = bytes(rnd.randrange(256) for _ in range(3001))
    for n, (size, with_crc, faults) in enumerate(((128, True, 0), (1024, True, 0), (128, False, 0), (128, True, .2), (1024, True, .2))):
        a.say("\r\0"), a.until("\n? "), a.say("u"), a.until("name: "), a.line("up%d.bin" % n, "What is it? "), a.say("mine %d\r\0" % n), a.until("send ...\n")
        ok = X(a, n + 9, faults).put(up, size, with_crc)
        t = a.until("goes on.", 30)
        check("   sent by XMODEM, %d, %s%s" % (size, "CRC" if with_crc else "a sum", ", two blocks in ten spoilt" if faults else ""), ok and h.read("files/up%d.bin" % n) == up and "3001 bytes. Done." in t, (ok, len(h.read("files/up%d.bin" % n)), t))
    a.say("\r\0"), a.until("\n? "), a.say("u"), a.until("name: "), a.line("GAME.DSK", "goes on.")
    check("   not over one that is there", "There is one of that name" in a.text[-120:] and h.read("files/GAME.DSK") == data)
    a.say("\r\0"), a.until("\n? "), a.say("k"), a.until("name: "), a.line("GAME.DSK", "goes on.")
    check("   nor deleted, if it is another's", "It is not yours" in a.text[-120:])
    a.say("\r\0"), a.until("\n? "), a.say("k"), a.until("name: "), a.line("up0.bin", "(y/N) "), a.say("y"), a.until("goes on.")
    check("   one's own is", not os.path.exists(os.path.join(h.dir, "files", "up0.bin")) and "mine 1" in h.read("files.txt").decode())
    a.say("\r\0"), a.until("\n? "), a.say("q"), a.main()
    # ---- who, talk
    a.say("w")
    t = a.until("goes on.")
    check("who is here", "Maria           line 1: you" in t and "nikos           line 2" in t and "Sysop           at the Amstrad itself" in t and re.search(r"\d\d\.\d\d\. \d\d:\d\d  Maria\n", t), t)
    a.say("\r\0"), a.main()
    a.say("t"), a.until("goes back.\n")
    b.say("t"), b.until("goes back.\n")
    time.sleep(.5)
    a.say("Hello Niko, γειά\r\0")
    t = b.until("Maria: Hello Niko, geia\n")
    b.say("I hear you\r\0")
    t = a.until("nikos: I hear you\n")
    check("talk: each sees what the other writes", "nikos comes" in t, t)
    b.say("/q\r\0"), b.main()
    a.until("* nikos goes\n")
    a.say("/q\r\0"), a.main()
    # ---- a second call, a wrong password
    t = a.away()
    a = Caller(h)
    a.login("maria", "wrong")
    a.until("That is not right.")
    a.at -= 1
    a.login("MARIA")
    t = a.until("goes on.")
    check("the next call: a wrong password, and then the right one", "Hello Maria, this is call 2. The last one: " in t, t)
    a.say("\r\0"), a.main()
    # ---- the keeper bars one, gives a password
    k.say("x"), k.until("\n? "), k.say("u")
    t = k.until("goes on.")
    check("the keeper sees the users", "Maria           2 calls, 2 messages" in t and "Sysop" in t and "keeper" in t, t)
    k.say("\r"), k.until("\n? "), k.say("b"), k.until("Who? "), k.say("nikos\r"), k.until("From now on."), k.until("goes on.")
    k.say("\r"), k.until("\n? "), k.say("p"), k.until("Who? "), k.say("maria\r"), k.until("more: "), k.say("another one\r"), k.until("more: "), k.say("another one\r"), k.until("goes on.")
    b.say("s"), b.until("\n? "), b.say("r"), b.until("60)? "), b.say("30\r\0")
    check("   who is barred has to go at the next thing that they do", "The keeper of this BBS ends the call" in b.until("ends the call."))
    b = Caller(h)
    b.login("nikos")
    check("   who is barred does not get in", b.until("does not let you in."))
    a.away()
    a = Caller(h)
    a.login("Maria", "another one")
    check("   the new password serves", "this is call 3" in a.until("goes on."))
    a.say("\r\0"), a.main()
    # ---- a board that is full
    a.say("m"), a.until("\n? "), a.say("1"), a.until("\n? ")
    for n in range(30):
        a.say("w"), a.until("About: "), a.line("Number %d" % n, "> ")
        for _ in range(34):
            a.line("%02d " % n + "x" * 72, "> ")
        a.line("", "go on: "), a.say("s"), a.until("goes on."), a.say("\r\0"), a.until("\n? ")
    ix, text = h.read("b1.ix"), h.read("b1")
    rec = [ix[i:i + 64] for i in range(0, len(ix), 64)]
    le = lambda r, i: r[i] | r[i + 1] << 8
    check("a board of 60,000 bytes loses its older half, the rest stays as it was", len(text) <= 60000 and [le(r, 0) for r in rec] == list(range(31 - len(rec), 31)) and len(rec) > 10 and
          all(text[le(r, 2):le(r, 2) + le(r, 4)] == (b"%02d " % (le(r, 0) - 1) + b"x" * 72 + b"\n") * 34 for r in rec), (len(text), [(le(r, 0), le(r, 2), le(r, 4)) for r in rec][:4]))
    a.say("n"), a.until("Number: "), a.say("20\r\0"), a.until("Q stops"), a.say("\r\0")
    t = a.until("enough: ")
    check("   and is read by its numbers", "19 xxx" in t, t[:300])
    a.say("q"), a.until("goes on."), a.say("\r\0"), a.until("\n? "), a.say("q"), a.until("\n? "), a.say("q"), a.main()
    # ---- nobody new; the time is over; nonsense
    k.say("\r"), k.until("\n? "), k.say("q"), k.until("\n? ")
    k.away()
    a.s.close()
    time.sleep(1)
    check("who hangs up is off the line", all(p.poll() is not None for p in h.lines.values()) or not [x for x in os.listdir(h.dir) if x.startswith("on")], os.listdir(h.dir))
    h.s.close()
    h = House("new no\nuploads no\n")
    c = Caller(h)
    c.until("Your name here: ")
    c.line("new", "Password: ")
    c.say("x\r\0")
    check("new no: nobody new gets in", c.until("That is not right."))
    c.s.close()
    h.s.close()
    h = House()
    alive = 0
    for seed in range(12):
        rnd = random.Random(seed)
        c = Caller(h, ansi=seed & 1)
        c.join("User%d" % seed)
        end = time.time() + 2.5
        while time.time() < end and not c.down:
            c.write(bytes(rnd.choice(b"mpfgnwtslrudkcae1290-\r\r\r\0\x08\x7f\x15\xce\xb1\xff\xfb\x00\xff\xf0 yqy") for _ in range(rnd.randrange(1, 12))))
            c.some(.01)
        alive += 1
        c.s.close()
    time.sleep(1.5)
    check("nonsense: twelve callers who press whatever", "Sanitizer" not in h.said() and "runtime error" not in h.said(), h.said()[:1500])
    print("bbs: " + ("all ok" if not reader.bad else "%d FAILED" % reader.bad))
    return 1 if reader.bad else 0


if __name__ == "__main__":
    sys.exit(main())
