#!/usr/bin/env python3
"""Test irc (sdk/examples/irc.cpp, plan item 181).

    python3 tests/irc.py                (make test-irc)
    python3 tests/irc.py /path/to/1984  and over the M4 Board's network, in 1984
                                        (or EMU1984=...; the folder with 1984.exe and roms/)

1. On the PC: the same source built with g++ and the sanitizers (tests/irc/pc.h stands in for
   LinCPC's calls), against an IRC server of this test on this machine: nothing is asked of the
   network outside it. The keys go in through a pipe and what it writes is read back as a
   terminal would show it (CR, LF and ESC [ K, the only sequence it uses). Checked: who it says
   it is, the channel of the command line, the lines of others around the line being typed, what
   is typed (to a channel, to a person, /me, the commands), PING, a nick that is taken, a line
   that comes in two pieces, the server's colours and ESC sequences dropped, Greek, lines folded
   by their words at 40 columns, a line longer than the protocol has, the server going away,
   /quit, no server.
2. In the headless emulator: the program lcc made runs in LinCPC: its usage, its three
   questions when started with nothing, and what it says with no network (there is no M4 Board
   there).
3. In 1984, whose M4 Board's sockets are the PC's: the boot disc's /etc/rc runs a script from
   the SD card that starts irc with its keys in a file, against a server of this test on the
   PC. What it wrote is on the card afterwards: it connected, said who it is, sent a line,
   showed the lines that came (a long one among them), answered PING, and ended when the server
   closed the connection.
"""
import os, re, shutil, socket, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HERE = os.path.join(ROOT, "tests", "irc")
BUILD = os.path.join(ROOT, "build", "irc")
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok  :" if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def wait(cond, secs=5.0):
    end = time.time() + secs
    while time.time() < end:
        if cond():
            return True
        time.sleep(0.02)
    return bool(cond())


def render(data):
    """What a terminal shows of the program's output: its rows, and the sequences it should not
    have written (any ESC but ESC [ K)."""
    rows, col, other = [[]], 0, []
    t = data.decode("utf-8", "replace")
    i = 0
    while i < len(t):
        c = t[i]
        if c == "\r":
            col = 0
        elif c == "\n":
            rows.append([])
        elif c == "\x1b" and t[i + 1:i + 3] == "[K":
            del rows[-1][col:]
            i += 2
        elif c == "\x1b" or ord(c) < 32:
            other.append(t[i:i + 4])
        else:
            row = rows[-1]
            while len(row) < col:
                row.append(" ")
            row[col:col + 1] = [c]
            col += 1
        i += 1
    return ["".join(r).rstrip() for r in rows], other


class Server:
    """An IRC server for one client: it answers as a real one does to what irc sends, keeps the
    lines it got, and sends what the test tells it to."""

    def __init__(self, taken=()):
        self.ls = socket.socket()
        self.ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        self.ls.bind(("127.0.0.1", 0))
        self.ls.listen(1)
        self.port = self.ls.getsockname()[1]
        self.got, self.raw, self.c = [], [], None
        self.nick, self.user, self.reg, self.closed = None, False, False, False
        self.taken = set(taken)
        threading.Thread(target=self.run, daemon=True).start()

    def run(self):
        try:
            self.c, _ = self.ls.accept()
        except OSError:
            return
        buf = b""
        while True:
            try:
                d = self.c.recv(4096)
            except OSError:
                break
            if not d:
                break
            buf += d
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                self.raw.append(line + b"\n")
                self.handle(line.rstrip(b"\r").decode("utf-8", "replace"))
        self.closed = True

    def send(self, line):
        try:
            self.c.sendall((line if isinstance(line, bytes) else line.encode()) + b"\r\n")
        except OSError:                 # (the client has gone: the checks that follow say so)
            pass

    def me(self):
        return "%s!u@cpc" % self.nick

    def handle(self, l):
        self.got.append(l)
        w = l.split(" ")
        cmd = w[0].upper()
        if cmd == "NICK":
            n = w[1].lstrip(":")
            if n in self.taken:
                self.send(":srv 433 * %s :Nickname is already in use" % n)
                return
            if self.reg:
                self.send(":%s NICK :%s" % (self.me(), n))
            self.nick = n
        elif cmd == "USER":
            self.user = True
        elif cmd == "JOIN":
            ch = w[1]
            if ch == "#locked" and len(w) < 3:
                self.send(":srv 475 %s #locked :Cannot join channel (+k)" % self.nick)
                return
            self.send(":%s JOIN %s" % (self.me(), ch))
            self.send(":srv 332 %s %s :The topic of %s" % (self.nick, ch, ch[1:]))
            self.send(":srv 353 %s = %s :%s @ann bob" % (self.nick, ch, self.nick))
            self.send(":srv 366 %s %s :End of /NAMES list." % (self.nick, ch))
        elif cmd == "PART":
            self.send(":%s PART %s" % (self.me(), " ".join(w[1:])))
        elif cmd == "NAMES":
            self.send(":srv 353 %s = %s :%s @ann bob carol" % (self.nick, w[1], self.nick))
        elif cmd == "TOPIC":
            if len(w) > 2:
                self.send(":%s TOPIC %s %s" % (self.me(), w[1], " ".join(w[2:])))
            else:
                self.send(":srv 332 %s %s :The topic of %s" % (self.nick, w[1], w[1][1:]))
        elif cmd == "WHOIS":
            self.send(":srv 311 %s %s ann host.example * :Ann of the test" % (self.nick, w[1]))
            self.send(":srv 318 %s %s :End of /WHOIS list." % (self.nick, w[1]))
        elif cmd == "QUIT":
            self.c.close()
        if not self.reg and self.nick and self.user:
            self.reg = True
            self.send(":srv 001 %s :Welcome to the test network" % self.nick)
            self.send(":srv 375 %s :- srv Message of the day" % self.nick)
            self.send(":srv 372 %s :- Be kind to the CPC" % self.nick)
            self.send(":srv 376 %s :End of /MOTD command." % self.nick)

    def close(self):
        try:
            self.c.shutdown(socket.SHUT_RDWR)
            self.c.close()
        except (OSError, AttributeError):
            pass


class Client:
    def __init__(self, exe, args, cols=None):
        env = dict(os.environ)
        env.pop("IRC_COLS", None)
        if cols:
            env["IRC_COLS"] = str(cols)
        self.p = subprocess.Popen([exe] + args, stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                  stderr=subprocess.PIPE, env=env)
        self.out = b""
        threading.Thread(target=self.reader, daemon=True).start()

    def reader(self):
        while True:
            b = self.p.stdout.read1(4096)
            if not b:
                break
            self.out += b

    def rows(self):
        return render(self.out)[0]

    def has(self, row):
        return row in self.rows()

    def last(self):
        return self.rows()[-1]

    def type(self, t):
        self.p.stdin.write(t if isinstance(t, bytes) else t.encode())
        self.p.stdin.flush()

    def end(self, secs=10):
        try:
            self.p.wait(secs)
        except subprocess.TimeoutExpired:
            self.p.kill()
            self.p.wait()
            return None
        time.sleep(0.05)
        err = self.p.stderr.read()
        if b"AddressSanitizer" in err or b"runtime error" in err:
            check("no memory error", False, err.decode("utf-8", "replace")[:3000])
        return self.p.returncode


def pc():
    work = tempfile.mkdtemp(prefix="irc")
    src = open(os.path.join(ROOT, "sdk", "examples", "irc.cpp")).read()
    src = re.sub(r"#include <(stdio|string|stdlib|unistd|fcntl|lincpc)\.h>", "", src)
    open(os.path.join(work, "i.cpp"), "w").write(src)
    exe = os.path.join(work, "i")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                        "-include", os.path.join(HERE, "pc.h"), "-o", exe, os.path.join(work, "i.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("irc.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout):
        return
    T = "09:05 "                        # (pc.h's clock)

    # ---- the command line ----
    r = subprocess.run([exe, "-h"], capture_output=True, text=True)
    check("irc -h: its usage, status 0", r.returncode == 0 and r.stdout.startswith("usage: irc [-n nick]"), r.stdout)
    r = subprocess.run([exe, "-x"], capture_output=True, text=True)
    check("an option it does not know: its usage, status 2", r.returncode == 2 and "usage: irc" in r.stdout, r.stdout)
    dead = socket.socket()
    dead.bind(("127.0.0.1", 0))
    port = dead.getsockname()[1]
    dead.close()
    c = Client(exe, ["-p", str(port), "127.0.0.1"])
    st = c.end()
    check("no server on the port: it says so, status 1", st == 1 and c.rows()[:2] == [
        "Connecting to 127.0.0.1 ...", "irc: the server does not answer on that port"], lambda: (st, c.rows()))

    c = Client(exe, ["-w", "-p", str(port), "127.0.0.1"])
    ok = wait(lambda: c.last() == "-- Press a key")
    time.sleep(0.3)
    alive = c.p.poll() is None
    c.type("x")
    st = c.end()
    check("-w (the start menu's entry says it): what it said stays until a key", ok and alive and st == 1
          and c.rows()[1] == "irc: the server does not answer on that port", lambda: (ok, alive, st, c.rows()))

    # ---- a server, a nick and a channel on the command line ----
    sv = Server()
    c = Client(exe, ["-n", "cpc", "-p", str(sv.port), "127.0.0.1", "#cpc"])
    ok = wait(lambda: c.last() == "[#cpc]" and c.has(T + "-- In #cpc: cpc @ann bob"))
    check("it says who it is, joins the channel after the welcome, and shows it: the topic, who is there",
          ok and sv.got[:3] == ["NICK cpc", "USER cpc 0 * :LinCPC on an Amstrad CPC", "JOIN #cpc"]
          and c.rows() == ["Connecting to 127.0.0.1 ...", T + "-- Connected to 127.0.0.1", T + "-- You are in #cpc",
                           T + "-- Topic of #cpc: The topic of cpc", T + "-- In #cpc: cpc @ann bob", "[#cpc]"],
          lambda: (sv.got, c.rows()))
    check("its lines end with CR LF", all(l.endswith(b"\r\n") for l in sv.raw), lambda: sv.raw)
    sv.send(":ann!a@host PRIVMSG #cpc :hello there")
    check("a line said in the channel: who and what, the prompt under it",
          wait(lambda: c.rows()[-2:] == [T + "<ann> hello there", "[#cpc]"]), c.rows)
    c.type("hi all\r")
    check("a line typed goes to the channel, and is shown as said",
          wait(lambda: sv.got[-1] == "PRIVMSG #cpc :hi all" and c.rows()[-2:] == [T + "<cpc> hi all", "[#cpc]"]),
          lambda: (sv.got[-1], c.rows()[-3:]))
    c.type("half")
    wait(lambda: c.last() == "[#cpc] half")
    sv.send(":bob!b@host PRIVMSG #cpc :in between")
    check("a line that comes while one is typed: shown above it, the typed one whole under it",
          wait(lambda: c.rows()[-2:] == [T + "<bob> in between", "[#cpc] half"]), lambda: c.rows()[-3:])
    c.type(" done\r")
    check("and the rest of it typed: sent as one", wait(lambda: sv.got[-1] == "PRIVMSG #cpc :half done"), lambda: sv.got[-1])
    sv.send("PING :token42")
    check("PING: PONG with its token, nothing shown", wait(lambda: sv.got[-1] == "PONG :token42")
          and c.rows()[-2:] == [T + "<cpc> half done", "[#cpc]"], lambda: (sv.got[-1], c.rows()[-2:]))

    # ---- what a server sends is not trusted ----
    sv.send(b":ann!a@host PRIVMSG #cpc :\x034,12red\x03 and \x02bold\x02 \x1b[2Jand \x0fplain\x07")
    check("colours, bold, ESC and BEL in a line: dropped, its text shown",
          wait(lambda: c.rows()[-2] == T + "<ann> red and bold [2Jand plain") and not render(c.out)[1],
          lambda: (c.rows()[-2], render(c.out)[1]))
    sv.send(b":a\x1b[5mnn!a@host PRIVMSG #cpc :who")
    check("and in a name", wait(lambda: c.rows()[-2] == T + "<a[5mnn> who") and not render(c.out)[1],
          lambda: (c.rows()[-2], render(c.out)[1]))
    sv.c.sendall(b":ann!a@host PRIVMSG #cpc :spl")
    time.sleep(0.3)
    sv.c.sendall(b"it in two\r\n:bob!b@host PRIVMSG #cpc :and one more\r\n")
    check("a line that comes in two pieces is one line; the next with it",
          wait(lambda: c.rows()[-3:] == [T + "<ann> split in two", T + "<bob> and one more", "[#cpc]"]), lambda: c.rows()[-4:])
    sv.send(":ann!a@host PRIVMSG #cpc :" + "x" * 1500)
    sv.send(":ann!a@host PRIVMSG #cpc :after it")
    check("a line longer than any the protocol has: passed over, the next shown",
          wait(lambda: c.rows()[-2] == T + "<ann> after it"), lambda: c.rows()[-3:])
    sv.send(":srv 005 cpc " + " ".join("K%d=V" % k for k in range(40)) + " :are supported")
    sv.send(":ann!a@host PRIVMSG #cpc :still here")
    check("a line with more parameters than it keeps", wait(lambda: c.rows()[-2] == T + "<ann> still here"), lambda: c.rows()[-3:])

    # ---- /me, questions to the program, people ----
    c.type("/me waves\r")
    check("/me: an action, as the protocol marks it", wait(lambda: sv.got[-1] == "PRIVMSG #cpc :\x01ACTION waves\x01"
          and c.rows()[-2] == T + "* cpc waves"), lambda: (sv.got[-1], c.rows()[-2:]))
    sv.send(":ann!a@host PRIVMSG #cpc :\x01ACTION nods\x01")
    check("another's action", wait(lambda: c.rows()[-2] == T + "* ann nods"), lambda: c.rows()[-2:])
    sv.send(":ann!a@host PRIVMSG #cpc :ACTION is a word")
    check("a line that only starts with that word is a line", wait(lambda: c.rows()[-2] == T + "<ann> ACTION is a word"),
          lambda: c.rows()[-2:])
    n = len(c.rows())
    sv.send(":ann!a@host PRIVMSG cpc :\x01VERSION\x01")
    check("asked for its version: it answers with a notice, and shows nothing",
          wait(lambda: sv.got[-1] == "NOTICE ann :\x01VERSION LinCPC irc 1.1, on an Amstrad CPC\x01") and len(c.rows()) == n,
          lambda: (sv.got[-1], c.rows()[-2:]))
    sv.send(":ann!a@host PRIVMSG cpc :\x01PING 12345\x01")
    sv.send(":bob!b@host PRIVMSG cpc :psst")
    check("another question: not answered, not shown; a line said to it alone is marked so",
          wait(lambda: c.rows()[-2] == T + "*bob* psst") and len(c.rows()) == n + 1 and sv.got[-1].startswith("NOTICE ann :\x01VERSION"),
          lambda: (sv.got[-1], c.rows()[-3:]))
    c.type("/msg bob hello bob\r")
    check("/msg: to a person, the channel stays the one typed to",
          wait(lambda: sv.got[-1] == "PRIVMSG bob :hello bob" and c.rows()[-2:] == [T + "*to bob* hello bob", "[#cpc]"]),
          lambda: (sv.got[-1], c.rows()[-2:]))
    sv.send(":srv NOTICE cpc :a notice")
    check("a notice", wait(lambda: c.rows()[-2] == T + "-srv- a notice"), lambda: c.rows()[-2:])
    c.type("/query bob\r")
    wait(lambda: c.last() == "[bob]")
    c.type("just us\r")
    check("/query: what is typed goes to that person from then on",
          wait(lambda: sv.got[-1] == "PRIVMSG bob :just us" and c.rows()[-2:] == [T + "<cpc> just us", "[bob]"]),
          lambda: (sv.got[-1], c.rows()[-3:]))

    # ---- more channels, names ----
    c.type("/join #two\r")
    check("/join: the new channel is the one typed to", wait(lambda: sv.got[-1] == "JOIN #two" and c.last() == "[#two]"
          and c.has(T + "-- You are in #two")), lambda: (sv.got[-1], c.rows()[-5:]))
    sv.send(":ann!a@host PRIVMSG #cpc :over here")
    check("a line of the other channel names it", wait(lambda: c.rows()[-2] == T + "<ann:#cpc> over here"), lambda: c.rows()[-2:])
    sv.send(":carol!c@host JOIN #two")
    sv.send(":carol!c@host PART #two :bye")
    sv.send(":bob!b@host QUIT :gone fishing")
    sv.send(":ann!a@host NICK :anna")
    sv.send(":anna!a@host TOPIC #two :a new topic")
    sv.send(":anna!a@host MODE #two +o cpc")
    sv.send(":anna!a@host KICK #cpc dave :enough")
    check("others who come, leave, go, change their name, the topic, a mode, put someone out",
          wait(lambda: c.rows()[-8:] == [T + "-- carol is in #two", T + "-- carol left #two", T + "-- bob has gone: gone fishing",
                                         T + "-- ann is anna", T + "-- anna set the topic of #two: a new topic",
                                         T + "-- anna set +o cpc in #two", T + "-- anna put dave out of #cpc: enough", "[#two]"]),
          lambda: c.rows()[-8:])
    c.type("/names\r")
    check("/names: of the channel typed to", wait(lambda: "NAMES #two" in sv.got and c.rows()[-2] == T + "-- In #two: cpc @ann bob carol"),
          lambda: (sv.got[-1], c.rows()[-2:]))
    c.type("/topic\r")
    check("/topic: asks for it", wait(lambda: "TOPIC #two" in sv.got and c.rows()[-2] == T + "-- Topic of #two: The topic of two"),
          lambda: (sv.got[-1], c.rows()[-2:]))
    c.type("/topic CPC talk\r")
    check("/topic with a text: sets it", wait(lambda: sv.got[-1] == "TOPIC #two :CPC talk"
          and c.rows()[-2] == T + "-- cpc set the topic of #two: CPC talk"), lambda: (sv.got[-1], c.rows()[-2:]))
    c.type("/whois ann\r")
    check("/whois: the server's answer as it is", wait(lambda: c.rows()[-3:-1] == [
        T + "-- ann ann host.example * Ann of the test", T + "-- ann End of /WHOIS list."]), lambda: c.rows()[-3:])
    c.type("/join #locked\r")
    check("a refusal of the server's is shown", wait(lambda: c.rows()[-2:] == [T + "-- #locked Cannot join channel (+k)", "[#two]"]),
          lambda: c.rows()[-2:])
    c.type("/join #locked sesame\r")
    check("/join with a key", wait(lambda: sv.got[-1] == "JOIN #locked sesame" and c.last() == "[#locked]"), lambda: (sv.got[-1], c.last()))
    c.type("/nick amstrad\r")
    wait(lambda: c.has(T + "-- You are amstrad now"))
    c.type("as amstrad\r")
    check("/nick: another name, its own lines under it", wait(lambda: "NICK amstrad" in sv.got
          and c.rows()[-3:] == [T + "-- You are amstrad now", T + "<amstrad> as amstrad", "[#locked]"]), lambda: (sv.got[-2:], c.rows()[-3:]))
    c.type("/part see you\r")
    check("/part: out of the channel typed to, which is none then",
          wait(lambda: sv.got[-1] == "PART #locked :see you" and c.rows()[-2:] == [T + "-- amstrad left #locked", "[]"]),
          lambda: (sv.got[-1], c.rows()[-2:]))
    n = len(sv.got)
    c.type("to nobody\r")
    check("a line with nowhere to go: it says so, nothing is sent",
          wait(lambda: c.rows()[-2] == T + "-- Nowhere to say it: /join #channel, or /msg nick text") and len(sv.got) == n,
          lambda: (sv.got[n:], c.rows()[-2:]))
    c.type("/dance\r")
    check("a command it does not have", wait(lambda: c.rows()[-2] == T + "-- No such command: /dance (/help)"), lambda: c.rows()[-2:])
    c.type("/help\r")
    check("/help: its commands", wait(lambda: len(c.rows()) > 4 and c.rows()[-4].startswith(T + "-- /join #channel   /part   /msg nick text")
          and c.rows()[-2] == T + "-- A line without / goes to the channel or the person in the prompt"), lambda: c.rows()[-4:])
    c.type("/raw WHOIS carol\r")
    check("/raw: a line as it is", wait(lambda: sv.got[-1] == "WHOIS carol"), lambda: sv.got[-1])

    # ---- the line being typed ----
    c.type("/query bob\r")
    wait(lambda: c.last() == "[bob]")
    c.type("abcd\x7f\x7fxy")
    ok = wait(lambda: c.last() == "[bob] abxy")
    c.type("\x15")
    ok2 = wait(lambda: c.last() == "[bob]")
    c.type("//slash and \x1b[A\x1bOParrows\r")
    check("DEL takes a character back, CTRL+U the line; the cursor keys type nothing; // is a line that starts with /",
          ok and ok2 and wait(lambda: sv.got[-1] == "PRIVMSG bob :/slash and arrows"), lambda: (ok, ok2, sv.got[-1], c.last()))
    c.type("γειά σου\x7f\x7fας\r")
    check("Greek typed: DEL takes a whole character", wait(lambda: sv.got[-1] == "PRIVMSG bob :γειά σας"
          and c.rows()[-2] == T + "<amstrad> γειά σας"), lambda: (sv.got[-1], c.rows()[-2:]))
    sv.send(":bob!b@host PRIVMSG amstrad :καλημέρα Amstrad")
    check("and Greek that comes", wait(lambda: c.rows()[-2] == T + "*bob* καλημέρα Amstrad"), lambda: c.rows()[-2:])
    c.type("y" * 450 + "\r")
    check("a line longer than it holds: 400 characters of it are sent, the screen shows its end while it is typed",
          wait(lambda: sv.got[-1] == "PRIVMSG bob :" + "y" * 400), lambda: (len(sv.got[-1]), c.last()))

    # ---- the server goes away ----
    sv.send(":srv 401 amstrad nobody :No such nick/channel")
    wait(lambda: c.rows()[-2] == T + "-- nobody No such nick/channel")
    sv.close()
    st = c.end()
    check("the server closes the connection: it says so and ends, status 0",
          st == 0 and T + "-- The server closed the connection" in c.rows(), lambda: (st, c.rows()[-3:]))

    # ---- 40 columns: a console in Mode 0, a narrow Terminal window ----
    sv = Server()
    c = Client(exe, ["-n", "cpc", "-p", str(sv.port), "127.0.0.1", "#cpc"], cols=40)
    wait(lambda: c.last() == "[#cpc]")
    text = "the quick brown fox jumps over the lazy dog and keeps on running until the line has to fold twice"
    sv.send(":ann!a@host PRIVMSG #cpc :" + text)
    wait(lambda: c.last() == "[#cpc]" and len(c.rows()) > 3 and "twice" in c.rows()[-2])
    got = c.rows()
    at = [i for i, r in enumerate(got) if r.startswith(T + "<ann> the quick")][0]
    part = got[at:-1]
    check("at 40 columns a long line folds by its words: no row past 39, the rest six columns in, the same words",
          len(part) >= 3 and all(len(r) <= 39 for r in got) and all(r.startswith("      ") and r[6] != " " for r in part[1:])
          and " ".join(r[6:] for r in part) == "<ann> " + text, lambda: part)
    sv.send(":ann!a@host PRIVMSG #cpc :http://example.com/" + "a" * 60 + " end")
    wait(lambda: len(c.rows()) > 3 and c.rows()[-2].endswith(" end"))
    part = c.rows()[len(got) - 1:-1]
    check("a word longer than a row is cut where the row ends",
          all(len(r) <= 39 for r in part) and "".join(r[6:] for r in part) == "<ann> http://example.com/" + "a" * 60 + " end",
          lambda: part)
    sv.send(":ann!a@host PRIVMSG #cpc :" + "λέξη " * 14)
    wait(lambda: len(c.rows()) > 3 and c.rows()[-2].endswith("λέξη") and c.last() == "[#cpc]")
    part = c.rows()[-4:-1]
    check("Greek folds by its characters, not its bytes", all(len(r) <= 39 for r in part) and len(part[1]) > 30
          and " ".join(r[6:] for r in part).split() == ["<ann>"] + ["λέξη"] * 14, lambda: part)
    c.type("abcdefghij " * 5)
    check("a typed line longer than the row: its end is on the screen, in one row",
          wait(lambda: c.last().startswith("[#cpc] ") and c.last().endswith("abcdefghij") and len(c.last()) <= 39), c.last)
    c.type("\r")
    wait(lambda: sv.got[-1].startswith("PRIVMSG #cpc :abcdefghij abc"))
    c.type("/quit so long\r")
    st = c.end()
    check("/quit: the server is told why, status 0", st == 0 and wait(lambda: sv.got[-1] == "QUIT :so long")
          and sv.got[-2] == "PRIVMSG #cpc :" + ("abcdefghij " * 5), lambda: (st, sv.got[-2:]))

    # ---- a nick that is taken; all the server says, with -v ----
    sv = Server(taken=("cpc", "cpc_"))
    c = Client(exe, ["-v", "-n", "cpc", "-p", str(sv.port), "127.0.0.1"])
    ok = wait(lambda: c.last() == "[]" and c.has(T + "-- /join #channel takes you to one; /help for the rest"))
    c.type("/msg ann hi\r")
    wait(lambda: c.has(T + "*to ann* hi"))
    check("a nick that is taken: the same with a _ more, twice here; no channel named: it says how to join one",
          ok and sv.got[:5] == ["NICK cpc", "USER cpc 0 * :LinCPC on an Amstrad CPC", "NICK cpc_", "NICK cpc__", "PRIVMSG ann :hi"],
          lambda: (sv.got, c.rows()))
    check("-v: the server's numbered lines too, its message of the day among them",
          c.has(T + "-- - Be kind to the CPC") and c.has(T + "-- End of /MOTD command."), c.rows)
    c.type("/quit\r")
    st = c.end()
    check("/quit without a text", st == 0 and wait(lambda: sv.got[-1] == "QUIT :LinCPC irc"), lambda: (st, sv.got[-1]))

    # ---- started with nothing: it asks ----
    sv = Server()
    c = Client(exe, ["-p", str(sv.port)])
    ok = wait(lambda: c.last() == "Server (irc.libera.chat):")
    c.type("127.0.0.1\n")
    ok = ok and wait(lambda: c.last().startswith("Server (irc.libera.chat): Nick (cpc") and c.last().endswith("):"))
    c.type("asker\n")
    ok = ok and wait(lambda: c.last().endswith("Channel, with its # (none: just RETURN):"))
    c.type("#asked\n")
    check("without a server it asks for one, for a nick and for a channel, and goes there",
          ok and wait(lambda: c.last() == "[#asked]") and sv.got[:3] == ["NICK asker", "USER asker 0 * :LinCPC on an Amstrad CPC", "JOIN #asked"],
          lambda: (ok, sv.got, c.rows()))
    c.type("/quit\r")
    c.end()
    shutil.rmtree(work, ignore_errors=True)


def emulator():
    import cpctest
    import cc as cctest
    os.makedirs(BUILD, exist_ok=True)
    shutil.copy(os.path.join(ROOT, "build", "IRC"), os.path.join(BUILD, "IRC"))
    dsk = os.path.join(BUILD, "irc.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM")
    subprocess.run(["iDSK", "irc.dsk", "-i", "IRC", "-t", "2"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
    if cpctest.disc_free(dsk)[0] < 0:
        sys.exit("FAIL: the test disc %s is full" % dsk)
    s = cctest.login(dsk)
    until = cctest.until
    check("in LinCPC: installed", until(s, "cp /media/fd0/irc /usr/bin/irc; chmod 755 /usr/bin/irc", "cp"), s.text)
    until(s, "irc -h", "h")
    check("irc -h: its usage, status 0", any(r.startswith("usage: irc [-n nick] [-p port] [-v] [-w] [server [#channel]]") for r in s.screen())
          and any(r.startswith("h=0") for r in s.screen()), s.text)
    until(s, "irc 10.1.2.3", "n")
    check("a server by its address, with no network: it says so, status 1",
          any(r.startswith("Connecting to 10.1.2.3 ...") for r in s.screen()) and any(r.startswith("irc: no network") for r in s.screen())
          and any(r.startswith("n=1") for r in s.screen()), s.text)
    until(s, "irc irc.example.org", "r")
    check("and by its name", any(r.startswith("irc: no such host (or no network") for r in s.screen())
          and any(r.startswith("r=1") for r in s.screen()), s.text)
    s.line("clear; irc; echo a=$?", settle=0)
    ok = s.wait_for("Server (irc.libera.chat):")
    s.line("10.9.8.7")
    ok = ok and s.wait_for("Nick (cpc")
    s.line("")
    ok = ok and s.wait_for("Channel, with its # (none: just RETURN):")
    s.line("#cpc")
    ok = ok and s.wait_for("a=1")
    check("started with nothing: it asks for the server, the nick and the channel, a line each, and tries that server",
          ok and any(r.startswith("Connecting to 10.9.8.7 ...") for r in s.screen()), s.text)
    s.line("clear; irc -w 10.1.2.3; echo w=$?", settle=0)
    ok = s.wait_for("-- Press a key")
    s.frames(150)
    still = not any(r.startswith("w=") for r in s.screen())
    s.type("x")
    check("-w: it waits for a key at its end", ok and still and s.wait_for("w=1"), s.text)
    s.line("clear; echo typed")
    check("the shell's line is as it was after it", s.wait_for("typed") and any(r.startswith("typed") for r in s.screen()), s.text)


class Scripted(Server):
    """The server of the run in 1984: when the line typed in the CPC arrives it says a few lines,
    asks PING, and closes the connection after the PONG."""

    def handle(self, l):
        Server.handle(self, l)
        if l.startswith("PRIVMSG ann :"):
            self.send(":ann!a@host PRIVMSG %s :hello CPC, from the PC" % self.nick)
            self.send(":ann!a@host PRIVMSG %s :%s" % (self.nick, " ".join("word%02d" % k for k in range(60))))
            self.send("PING :m4board")
        elif l.startswith("PONG"):
            time.sleep(1)
            self.close()


def in1984(emu):
    host = subprocess.run(["hostname", "-I"], capture_output=True, text=True).stdout.split()[0]
    sv = Scripted()
    sv.ls.close()                       # (it listened on this machine alone: the CPC comes from Windows)
    sv.ls = socket.socket()
    sv.ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    sv.ls.bind(("0.0.0.0", 0))
    sv.ls.listen(1)
    sv.port = sv.ls.getsockname()[1]
    threading.Thread(target=sv.run, daemon=True).start()
    print("a server on %s:%d" % (host, sv.port))
    work = tempfile.mkdtemp(prefix="irc", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /mnt\nsh /mnt/T.SH > /mnt/OUT.TXT\n")
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "IT.DSK"))
    finally:
        open(rc, "wb").write(saved)
        subprocess.run(["make", "dsk"], cwd=ROOT, stdout=subprocess.DEVNULL)
    for f in os.listdir(emu):
        p = os.path.join(emu, f)
        (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
    exe = os.path.join(work, "1984.exe")
    os.chmod(exe, 0o755)
    sd = os.path.join(work, "sd")
    os.makedirs(sd)
    shutil.copy(os.path.join(ROOT, "build", "IRC"), os.path.join(sd, "irc"))
    open(os.path.join(sd, "IN.TXT"), "wb").write(b"/msg ann hello from the CPC\r")
    # (the program and its keys into memory first: with the script and its output open on the
    # card, the board has no file left for a program to start from it with a third as its input)
    open(os.path.join(sd, "T.SH"), "w").write(
        "cp /mnt/irc /tmp/irc\nchmod 755 /tmp/irc\ncp /mnt/IN.TXT /tmp/in\n/tmp/irc -h\necho h=$?\n"
        "/tmp/irc -n cpc -p %d %s < /tmp/in\necho st=$?\necho == done\n" % (sv.port, host))
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=576\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\n"
        "rtc=true\nsymbiface_mouse=true\n" % win)
    print("booting in 1984 (some minutes)...")
    subprocess.run([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\IT.DSK" % win,
                    "--paste=|disc\\nrun\"lincpc\\n", "--exit-after=9000"],
                   cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)
    p = os.path.join(sd, "OUT.TXT")
    out = open(p, "rb").read() if os.path.exists(p) else b""
    rows = render(out.replace(b"\n", b"\r\n").replace(b"\r\r\n", b"\r\n"))[0]
    body = [r[6:] if re.match(r"\d\d:\d\d ", r) else r for r in rows]   # (without the clock's time)
    check("in 1984: the script ran, irc ended with status 0", "== done" in rows and "st=0" in rows and "h=0" in rows, rows)
    check("it connected over the M4 Board and said who it is; the line typed arrived",
          sv.got[:3] == ["NICK cpc", "USER cpc 0 * :LinCPC on an Amstrad CPC", "PRIVMSG ann :hello from the CPC"], sv.got)
    check("it showed that line, the welcome and what came for it", "*to ann* hello from the CPC" in body
          and "-- Connected to %s" % host in body and "*ann* hello CPC, from the PC" in body, rows)
    long = [i for i, r in enumerate(body) if r.startswith("*ann* word00 word01")]
    part = body[long[0]:long[0] + 1] if long else []    # its rows: the first, and those six columns in
    while long and body[long[0] + len(part)].startswith("      "):
        part.append(body[long[0] + len(part)])
    words = " ".join(part).split()
    check("a long line: all its 60 words, folded by them", words[:61] == ["*ann*"] + ["word%02d" % k for k in range(60)]
          and all(len(r) <= 79 for r in rows), rows)
    check("PING answered; the server's close seen: it says so and ends",
          "PONG :m4board" in sv.got and "-- The server closed the connection" in body, (sv.got, rows))
    shutil.rmtree(work, ignore_errors=True)


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    pc()
    emulator()
    if emu:
        if not os.path.isfile(os.path.join(emu, "1984.exe")):
            sys.exit("no 1984.exe in %s" % emu)
        in1984(emu)
    else:
        print("(no 1984: the M4 Board's network is not tried; tests/irc.py /path/to/1984)")
    print("irc: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
