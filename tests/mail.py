#!/usr/bin/env python3
"""Test mail (sdk/examples/mail.cpp) and the bridge (tools/mailbridge.py): plan item 81.

    python3 tests/mail.py          (make test-mail)

1. On the PC: the same source built with g++ (tests/mail/pc.h stands in for LinCPC's calls), under
   AddressSanitizer, its mailboxes in a folder of the test:
   - local mail: mail -s to a user of the system lands in its mbox (">From " where a line would
     look like a separator); -H lists, -p shows: multipart/alternative with quoted-printable text,
     base64 text in ISO-8859-7 (Greek), HTML only (entities, lists, no style), an attachment named,
     encoded words in Subject and From;
   - the full screen, driven by keys: a message read is marked (Status: RO), one deleted goes when
     the program ends, a new one written in the editor and sent with CTRL+X arrives;
   - IMAP and SMTP through tools/mailbridge.py: a fake IMAP server with TLS and a fake SMTP server
     with STARTTLS (a certificate made for the test), the bridge in between: the INBOX listed (FLAGS
     before and after the literal), a message fetched and marked \\Seen, a mail sent with AUTH PLAIN
     to two addresses.
2. In the headless emulator: cpk installs mail from the net disc and makes /var/mail (mail
   --setup); root writes to cpc and to itself; cpc reads its mail; cpc cannot read root's mailbox.
"""
import base64, os, re, shutil, socket, ssl, subprocess, sys, tempfile, threading, time, urllib.request

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
HERE = os.path.join(ROOT, "tests", "mail")
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show if isinstance(show, str) else repr(show))
    return ok


# ---- the messages ----
M1 = (b"From: =?UTF-8?Q?Ren=C3=A9e?= <renee@example.com>\r\n"
      b"To: me@example.com\r\n"
      b"Subject: =?UTF-8?B?zprOsc67zrfOvM6tz4HOsQ==?= and more\r\n"
      b"Date: Mon, 14 Dec 2026 18:05:00 +0100\r\n"
      b"Message-ID: <m1@example.com>\r\n"
      b"MIME-Version: 1.0\r\n"
      b"Content-Type: multipart/alternative; boundary=\"XX\"\r\n\r\n"
      b"This is a message in MIME format.\r\n"
      b"--XX\r\n"
      b"Content-Type: text/plain; charset=utf-8\r\n"
      b"Content-Transfer-Encoding: quoted-printable\r\n\r\n"
      b"Caf=C3=A9 at five? This line is long enough that it was broken by the sen=\r\n"
      b"der in the middle of a word.\r\n"
      b"--XX\r\n"
      b"Content-Type: text/html; charset=utf-8\r\n\r\n"
      b"<p>NOT THIS ONE</p>\r\n"
      b"--XX--\r\n")
M2 = (b"From: Maria <maria@example.gr>\r\n"
      b"Subject: Greek in ISO-8859-7\r\n"
      b"Date: Tue, 15 Dec 2026 08:30:00 +0200\r\n"
      b"Content-Type: text/plain; charset=iso-8859-7\r\n"
      b"Content-Transfer-Encoding: base64\r\n\r\n"
      + base64.encodebytes("Γειά σου κόσμε!\nΔεύτερη γραμμή.\n".encode("iso-8859-7")).replace(b"\n", b"\r\n"))
M3 = (b"From: shop@example.com\r\n"
      b"Subject: Your order\r\n"
      b"Date: Tue, 15 Dec 2026 09:00:00 +0000\r\n"
      b"Content-Type: multipart/mixed; boundary=outer\r\n\r\n"
      b"--outer\r\n"
      b"Content-Type: text/html; charset=utf-8\r\n\r\n"
      b"<html><head><style>p { color: red }</style></head><body><p>Thanks &amp; welcome!</p>"
      b"<ul><li>Item one</li><li>Item &#946;</li></ul>Total: 5&nbsp;&euro;<br>Bye</body></html>\r\n"
      b"--outer\r\n"
      b"Content-Type: application/pdf; name=\"invoice.pdf\"\r\n"
      b"Content-Disposition: attachment; filename=\"invoice.pdf\"\r\n"
      b"Content-Transfer-Encoding: base64\r\n\r\n"
      b"JVBERi0xLjQK\r\n"
      b"--outer--\r\n")
MESSAGES = [M1, M2, M3]


def mbox(msgs):
    out = b""
    for m in msgs:
        out += b"From sender@example.com Tue Dec 15 09:00:00 2026\n" + m.replace(b"\r\n", b"\n") + b"\n"
    return out


def want_in(what, text, parts):
    missing = [p for p in parts if p not in text]
    return check(what, not missing, "missing %r in:\n%s" % (missing, text))


# ---- fake servers ----
class Fake:
    """An IMAP server (TLS, and the same plain on another port) and an SMTP server (STARTTLS, or
    plain), on ports of 127.0.0.1."""

    def __init__(self, cert, key):
        self.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.ctx.load_cert_chain(cert, key)
        self.log = []                   # IMAP commands
        self.smtp = []                  # SMTP commands, DATA as one item
        self.flags = {101: "", 102: "\\Seen", 103: ""}
        self.conns = []                 # "tls" / "plain": how each IMAP connection came
        self.imap_port = self.listen(self.imap_client)
        self.plain_port = self.listen(lambda c: self.imap_client(c, False))
        self.smtp_port = self.listen(self.smtp_client)

    def listen(self, fn):
        ls = socket.socket()
        ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        ls.bind(("127.0.0.1", 0))
        ls.listen(4)

        def loop():
            while True:
                c, _ = ls.accept()
                threading.Thread(target=fn, args=(c,), daemon=True).start()
        threading.Thread(target=loop, daemon=True).start()
        return ls.getsockname()[1]

    def imap_client(self, raw, tls=True):
        try:
            s = self.ctx.wrap_socket(raw, server_hostname=None, server_side=True) if tls else raw
        except OSError:
            return
        self.conns.append("tls" if tls else "plain")
        f = s.makefile("rb")
        s.sendall(b"* OK fake IMAP ready\r\n")
        while True:
            l = f.readline()
            if not l:
                break
            l = l.decode().rstrip("\r\n")
            self.log.append(l)
            tag, _, cmd = l.partition(" ")
            up = cmd.upper()
            if up.startswith("LOGIN"):
                ok = cmd == 'LOGIN "me@example.com" "se\\"cret"'
                s.sendall(("%s %s\r\n" % (tag, "OK LOGIN done" if ok else "NO wrong password")).encode())
            elif up.startswith("SELECT"):
                s.sendall(("* 3 EXISTS\r\n* 0 RECENT\r\n%s OK [READ-WRITE] SELECT done\r\n" % tag).encode())
            elif up.startswith("FETCH"):
                for i, uid in enumerate((101, 102, 103)):
                    m = MESSAGES[i]
                    h = b"".join(x + b"\r\n" for x in m.split(b"\r\n\r\n")[0].split(b"\r\n")
                                 if re.match(rb"(?i)(from|subject|date):", x)) + b"\r\n"
                    fl = "FLAGS (%s)" % self.flags[uid]
                    if i == 1:              # (FLAGS after the literal, as some servers do)
                        s.sendall(b"* %d FETCH (UID %d BODY[HEADER.FIELDS (FROM SUBJECT DATE)] {%d}\r\n%s %s)\r\n"
                                  % (i + 1, uid, len(h), h, fl.encode()))
                    else:
                        s.sendall(b"* %d FETCH (UID %d %s BODY[HEADER.FIELDS (FROM SUBJECT DATE)] {%d}\r\n%s)\r\n"
                                  % (i + 1, uid, fl.encode(), len(h), h))
                s.sendall(("%s OK FETCH done\r\n" % tag).encode())
            elif up.startswith("UID FETCH"):
                uid = int(cmd.split()[2])
                m = MESSAGES[uid - 101]
                s.sendall(b"* %d FETCH (UID %d BODY[]<0> {%d}\r\n%s)\r\n" % (uid - 100, uid, len(m), m))
                s.sendall(("%s OK FETCH done\r\n" % tag).encode())
            elif up.startswith("UID STORE"):
                uid = int(cmd.split()[2])
                if "\\Seen" in cmd:
                    self.flags[uid] = "\\Seen"
                s.sendall(("* %d FETCH (FLAGS (%s))\r\n%s OK STORE done\r\n" % (uid - 100, self.flags[uid], tag)).encode())
            elif up.startswith("LOGOUT"):
                s.sendall(("* BYE\r\n%s OK LOGOUT done\r\n" % tag).encode())
                break
            else:
                s.sendall(("%s OK done\r\n" % tag).encode())
        s.close()

    def smtp_client(self, s):
        f = s.makefile("rb")
        s.sendall(b"220 fake ESMTP\r\n")
        tls = False
        while True:
            l = f.readline()
            if not l:
                break
            l = l.decode().rstrip("\r\n")
            up = l.upper()
            if up.startswith("EHLO"):
                self.smtp.append(("tls " if tls else "") + l)
                s.sendall(b"250-fake\r\n250-STARTTLS\r\n250 AUTH PLAIN\r\n")
            elif up == "STARTTLS":
                s.sendall(b"220 go ahead\r\n")
                f.close()
                try:
                    s = self.ctx.wrap_socket(s, server_side=True)
                except Exception as e:
                    print("the fake SMTP server's TLS: %r" % e)
                    raise
                f = s.makefile("rb")
                tls = True
            elif up.startswith("AUTH PLAIN"):
                self.smtp.append("AUTH " + base64.b64decode(l.split()[2]).decode().replace("\0", "|"))
                s.sendall(b"235 ok\r\n")
            elif up == "DATA":
                s.sendall(b"354 go\r\n")
                data = b""
                while True:
                    x = f.readline()
                    if x in (b".\r\n", b""):
                        break
                    data += x
                self.smtp.append(data.decode("utf-8", "replace"))
                s.sendall(b"250 queued\r\n")
            elif up == "QUIT":
                s.sendall(b"221 bye\r\n")
                break
            else:
                self.smtp.append(l)
                s.sendall(b"250 ok\r\n")
        s.close()


def free_port():
    s = socket.socket()
    s.bind(("127.0.0.1", 0))
    p = s.getsockname()[1]
    s.close()
    return p


# ---- 1. on the PC ----
def on_pc():
    work = tempfile.mkdtemp(prefix="mail")
    maildir = os.path.join(work, "spool") + "/"
    os.makedirs(maildir)
    src = open(os.path.join(ROOT, "sdk", "examples", "mail.cpp")).read()
    src = re.sub(r"#include <(stdio|string|stdlib|unistd|fcntl)\.h>", "", src)
    src = src.replace('const char *MAILDIR = "/var/mail/";', 'const char *MAILDIR = "%s";' % maildir)
    src = src.replace('strcmp(home, "/") ? home : ""', '"%s/home"' % work)       # (whose contacts: the test's own)
    src = src.replace('"../desk/people.h"', '"%s/sdk/desk/people.h"' % ROOT)
    open(os.path.join(work, "m.cpp"), "w").write(src)
    exe = os.path.join(work, "m")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                        "-include", os.path.join(HERE, "pc.h"), "-o", exe, os.path.join(work, "m.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if not check("mail.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout):
        return
    rc = os.path.join(work, "rc")
    open(rc, "w").write("")
    me = subprocess.run(["id", "-un"], capture_output=True, text=True).stdout.strip()

    def run(args, inp=b"", what=""):
        r = subprocess.run([exe, "-c", rc] + args, input=inp, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                           timeout=120)
        if r.stderr and b"AddressSanitizer" in r.stderr or b"runtime error" in r.stderr:
            check("no memory error: " + what, False, r.stderr.decode("utf-8", "replace")[:3000])
        return r

    # local mail: sending
    mine = os.path.join(maildir, me)
    open(mine, "w").close()
    r = run(["-s", "Hello there", me], b"First line\nFrom the start: a separator lookalike\n.\nlast\n", "send")
    box = open(mine, "rb").read().decode()
    check("mail -s to a user of this system: in its mbox", r.returncode == 0 and box.startswith("From %s@" % me)
          and "Subject: Hello there\n" in box and "First line\n>From the start" in box and "\n.\nlast\n\n" in box,
          (r.stderr, box))
    r = run(["-s", "x", "nobody-here-at-all"], b"x\n", "unknown user")
    check("to a user who is not there: it says so", r.returncode == 1 and b"No such user" in r.stderr, r.stderr)

    # contacts (plan item 236): the beginning of a name for an address
    home = os.path.join(work, "home")
    os.makedirs(home)
    with open(os.path.join(home, ".contacts"), "w") as f:
        f.write("# mine\nMaria Papa\t%s@localhost\t\t05-17\nMario Rossi\tmario@example.org\nNikos\t\t210\n" % me)
    n0 = open(mine).read().count("\nTo: ")
    r = run(["-s", "x", "maria"], b"x\n", "a contact")
    check("a contact's name: to the address", r.returncode == 0 and open(mine).read().count("\nTo: ") == n0 + 1, r.stderr)
    r = run(["-s", "x", "mari"], b"x\n", "two contacts")
    check("two of that name: it says so", r.returncode == 1 and b"More than one contact: mari" in r.stderr, r.stderr)
    r = run(["-s", "x", "nikos"], b"x\n", "a contact without an address")
    check("a contact without an address", r.returncode == 1 and b"No such user" in r.stderr, r.stderr)

    # local mail: reading MIME
    open(mine, "wb").write(mbox(MESSAGES))
    r = run(["-f", mine, "-H"], what="list")
    lines = r.stdout.decode().splitlines()
    check("-H: three messages, the newest first, unread",
          len(lines) == 3 and lines[0].startswith("N 1  shop@example.com  Your order")
          and lines[1].startswith("N 2  Maria  Greek in ISO-8859-7  15 Dec 08:30")
          and lines[2].startswith("N 3  Renée  Καλημέρα and more  14 Dec 18:05"), r.stdout.decode())
    r = run(["-f", mine, "-p", "3"], what="message 1")
    t = r.stdout.decode()
    want_in("quoted-printable, the plain part of an alternative, encoded words", t,
            ["From:    Renée <renee@example.com>", "Subject: Καλημέρα and more",
             "Café at five? This line is long enough that it was broken by the sender in the",
             "middle of a word."])
    check("not the HTML part", "NOT THIS ONE" not in t, t)
    r = run(["-f", mine, "-p", "2"], what="message 2")
    want_in("base64 in ISO-8859-7: Greek in UTF-8", r.stdout.decode(), ["Γειά σου κόσμε!", "Δεύτερη γραμμή."])
    r = run(["-f", mine, "-p", "1"], what="message 3")
    t = r.stdout.decode()
    want_in("HTML only: text, entities, a list; the attachment named", t,
            ["Attached: invoice.pdf", "Thanks & welcome!", "* Item one", "* Item β", "Total: 5 €", "Bye"])
    check("no CSS in the text", "color" not in t, t)
    box = open(mine, "rb").read().decode()
    check("a message read gets Status: RO", box.count("Status: RO") == 3, box)

    # for Mail on the desktop (plan item 98): -T, -w, -r, -d
    open(mine, "wb").write(mbox(MESSAGES))
    r = run(["-f", mine, "-T"], what="-T")
    lines = r.stdout.decode().splitlines()
    check("-T: the list with TABs: flags, from, subject, date", len(lines) == 3
          and lines[0].startswith("N \tshop@example.com\tYour order") and
          lines[2].split("\t") == ["N ", "Renée", "Καλημέρα and more", "14 Dec 18:05"], lines)
    r = run(["-f", mine, "-p", "3", "-w", "40"], what="-w")
    t = r.stdout.decode().splitlines()
    check("-p with -w 40: no line wider", r.returncode == 0 and len(t) > 6 and max(map(len, t)) <= 40
          and any(l.startswith("Café at five?") for l in t), t)
    r = run(["-f", mine, "-r", "3"], what="-r")
    t = r.stdout.decode()
    check("-r: a reply: To, Subject with Re:, the text quoted",
          t.startswith("To: renee@example.com\nSubject: Re: Καλημέρα and more\n\nOn ") and " Renée wrote:\n" in t
          and "\n> Café at five?" in t and "> From:" not in t, t)
    r = run(["-f", mine, "-d", "2"], what="-d")
    box = open(mine, "rb").read().decode()
    check("-d 2: that message is gone, the others stay", r.returncode == 0 and "Greek in ISO-8859-7" not in box
          and "Your order" in box and "renee@" in box, (r.stderr, box))
    r = run(["-f", mine, "-d", "9"], what="-d 9")
    check("-d of a message that is not there: refused", r.returncode == 1 and b"no such message" in r.stderr, r.stderr)

    # the full screen: DOWN, RETURN reads message 2; q; d deletes message 2 (the cursor is on it); q
    open(mine, "wb").write(mbox(MESSAGES))
    r = run(["-f", mine], b"\x1b[B\rq" + b"d" + b"q", "screen")
    box = open(mine, "rb").read().decode()
    check("the screen: the message deleted is gone, the others stay",
          r.returncode == 0 and "Greek in ISO-8859-7" not in box and "Your order" in box and "renee@" in box, box)
    scr = r.stdout.decode("utf-8", "replace")
    check("the screen showed the list and the message", "Local mail" in scr and "Γειά σου κόσμε!" in scr, scr[-2000:])
    open(mine, "w").close()
    r = run(["-f", mine], b"c" + me.encode() + b"\rWritten on the screen\r" + b"Line one\rLine two\x1b[A\x1b[H>"
            + b"\x18q", "compose")
    box = open(mine, "rb").read().decode()
    check("c writes a message, CTRL+X sends it (the cursor keys move in it)",
          "Subject: Written on the screen\n" in box and "\n>Line one\nLine two\n" in box, (box, r.stdout[-1500:]))

    # IMAP and SMTP through the bridge
    cert, key = os.path.join(work, "c.pem"), os.path.join(work, "k.pem")
    subprocess.run(["openssl", "req", "-x509", "-newkey", "rsa:2048", "-nodes", "-keyout", key, "-out", cert,
                    "-days", "2", "-subj", "/CN=localhost"], capture_output=True, check=True)
    fake = Fake(cert, key)
    ip, sp = free_port(), free_port()
    br = subprocess.Popen([sys.executable, os.path.join(ROOT, "tools", "mailbridge.py"),
                           "127.0.0.1:%d" % fake.imap_port, "127.0.0.1:%d" % fake.smtp_port,
                           "--imap-port", str(ip), "--smtp-port", str(sp), "--imap-mode", "tls",
                           "--smtp-mode", "starttls", "--cafile", cert, "--insecure"],
                          stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    try:
        time.sleep(1)
        acct = ("from Me Myself <me@example.com>\nbridge %%s\nvia 127.0.0.1 %d %d\nimap 127.0.0.1 %d\n"
                "smtp 127.0.0.1 %d\nuser me@example.com\npass se\"cret\ntz +0200\n"
                % (ip, sp, fake.plain_port, fake.smtp_port))
        open(rc, "w").write(acct % "on")
        r = run(["-i", "-H"], what="imap list")
        lines = r.stdout.decode().splitlines()
        check("IMAP through the bridge: the INBOX listed, the newest first, FLAGS before and after the literal",
              len(lines) == 3 and lines[0].startswith("N 1  shop@example.com  Your order")
              and lines[1].startswith("  2  Maria") and lines[2].startswith("N 3  Renée  Καλημέρα"),
              (r.stdout.decode(), r.stderr.decode(), fake.log))
        r = run(["-i", "-p", "3"], what="imap fetch")
        want_in("a message fetched and shown", r.stdout.decode(), ["Café at five?", "Subject: Καλημέρα"])
        check("and marked \\Seen (UID STORE), and LOGOUT",
              any(l.endswith("UID STORE 101 +FLAGS (\\Seen)") for l in fake.log) and fake.log[-1].endswith("LOGOUT")
              and fake.flags[101] == "\\Seen", fake.log)
        r = run(["-s", "Γεια from the CPC", "friend@example.org, Other <other@example.net>"],
                b"Hello.\n.dot line\nBye\n", "smtp")
        data = [x for x in fake.smtp if "Subject:" in x]
        check("SMTP through the bridge (STARTTLS): AUTH PLAIN, MAIL FROM, two RCPT TO",
              r.returncode == 0 and "AUTH |me@example.com|se\"cret" in fake.smtp
              and "MAIL FROM:<me@example.com>" in fake.smtp and "RCPT TO:<friend@example.org>" in fake.smtp
              and "RCPT TO:<other@example.net>" in fake.smtp and any(x.startswith("tls EHLO") for x in fake.smtp),
              (r.stderr, fake.smtp))
        d = data[0] if data else ""
        want_in("the message: headers, a Subject in UTF-8 base64, a dot doubled, CR LF", d,
                ["From: Me Myself <me@example.com>\r\n", "Subject: =?UTF-8?B?", "Date: Mon, 15 Dec 2025 09:00:46 +0200",
                 "Content-Type: text/plain; charset=utf-8", "\r\n\r\nHello.\r\n..dot line\r\nBye\r\n"])
        if data:
            sub = re.search(r"=\?UTF-8\?B\?([^?]*)\?=", d)
            check("the subject decodes", sub and base64.b64decode(sub.group(1)).decode() == "Γεια from the CPC", d)
        # bridge off: plain IMAP and SMTP straight to the servers
        open(rc, "w").write(acct % "off")
        n, ns = len(fake.conns), len(fake.smtp)
        r = run(["-i", "-H"], what="imap direct")
        check("bridge off: the INBOX straight from a plain IMAP server",
              len(r.stdout.decode().splitlines()) == 3 and fake.conns[n:] == ["plain"],
              (r.stdout.decode(), r.stderr.decode(), fake.conns))
        r = run(["-s", "Direct", "friend@example.org"], b"Plain.\n", "smtp direct")
        check("bridge off: SMTP straight to the server, no TLS",
              r.returncode == 0 and any(x.startswith("EHLO") for x in fake.smtp[ns:])
              and not any(x.startswith("tls ") for x in fake.smtp[ns:]), (r.stderr, fake.smtp[ns:]))
        # b on the screen switches, and keeps the rest of the account
        r = run([], b"bq", "b on the screen")
        t = open(rc).read()
        check("b on the screen: the bridge on, saved; the servers and the bridge's PC kept",
              "bridge on\n" in t and "via 127.0.0.1 %d %d\n" % (ip, sp) in t
              and "imap 127.0.0.1 %d\n" % fake.plain_port in t and "pass se\"cret\n" in t, t)
        check("and the screen says so", "Through the bridge: 127.0.0.1" in r.stdout.decode("utf-8", "replace"),
              r.stdout[-1500:])
        # a: the account, without the bridge (the answers as they were, but n)
        r = run([], b"a\r\x7fn\r\r\r\r\r\r\rq", "a without the bridge")
        t = open(rc).read()
        check("a: the account set to go without the bridge", "bridge off\n" in t
              and "imap 127.0.0.1 %d\n" % fake.plain_port in t and "smtp 127.0.0.1 %d\n" % fake.smtp_port in t, t)
        # an account file of mail 1.0 (no bridge line: imap and smtp are the bridge's), a wrong password
        open(rc, "w").write("imap 127.0.0.1 %d\nuser me@example.com\npass wrong\n" % ip)
        r = run(["-i", "-H"], what="imap wrong password")
        check("a wrong password: what the server said", r.returncode == 1 and b"wrong password" in r.stderr, r.stderr)
    finally:
        br.kill()
        out = br.communicate()[0]
        if bad:
            print("the bridge said:\n" + out)
    csharp_bridge(run, rc, acct, fake, cert, work)
    shutil.rmtree(work, ignore_errors=True)


def csharp_bridge(run, rc, acct, fake, cert, work):
    """LinCPC Bridge (bridge/LinCPC.Bridge/Mail, plan items 103 and 253), set by the mailbridge.conf that its predecessor
    left beside it: the same IMAP and SMTP through it."""
    dotnet = os.environ.get("DOTNET") or shutil.which("dotnet") or os.path.expanduser("~/.dotnet/dotnet")
    if not os.path.exists(dotnet):
        print("skip: the C# bridge (no dotnet: DOTNET=...)")
        return
    out_dir = os.path.join(work, "csbridge")
    r = subprocess.run([dotnet, "build", os.path.join(ROOT, "bridge", "LinCPC.Bridge"), "-c", "Release", "-o", out_dir,
                        "-v", "q", "-nologo", "-nodeReuse:false", "-p:UseSharedCompilation=false"], capture_output=True, text=True)
    if not check("the C# bridge builds", r.returncode == 0 and "warning" not in r.stdout, r.stdout[-3000:]):
        return

    web = free_port()

    def start(conf):
        conf += "--port %d\n" % web        # (6128 may be somebody's here)
        open(os.path.join(out_dir, "mailbridge.conf"), "w").write(conf)
        p = subprocess.Popen([dotnet, os.path.join(out_dir, "lincpc-bridge.dll")], stdout=subprocess.PIPE,
                             stderr=subprocess.STDOUT, text=True)
        said = []
        for _ in range(40):             # (until it says it listens on all three)
            line = p.stdout.readline()
            said.append(line)
            if not line or all(any(k in l for l in said) for k in ("IMAP:", "SMTP:", "WEB:")):
                break
        return p, said

    ip, sp = free_port(), free_port()
    p, said = start("# as the installer writes it\n127.0.0.1:%d 127.0.0.1:%d\n--imap-port %d\n--smtp-port %d\n"
                    "--imap-mode tls --smtp-mode starttls\n--cafile %s --insecure\n"
                    % (fake.imap_port, fake.smtp_port, ip, sp, cert))
    try:
        check("the C# bridge: its settings from mailbridge.conf, IMAP and SMTP listening",
              any("IMAP: 127.0.0.1:%d -> 127.0.0.1:%d (TLS)" % (ip, fake.imap_port) in l for l in said)
              and any("SMTP: 127.0.0.1:%d -> 127.0.0.1:%d (STARTTLS)" % (sp, fake.smtp_port) in l for l in said), said)
        told = urllib.request.urlopen("http://127.0.0.1:%d/api/bridge" % web, timeout=10).read().decode()
        check("an Amstrad is told the two ports", "mail %d %d\n" % (ip, sp) in told, told)
        open(rc, "w").write(re.sub(r"via 127\.0\.0\.1 \d+ \d+", "via 127.0.0.1 %d %d" % (ip, sp), acct % "on"))
        fake.flags[101] = ""
        r = run(["-i", "-H"], what="imap list (C#)")
        lines = r.stdout.decode().splitlines()
        check("IMAP through the C# bridge: the INBOX listed",
              len(lines) == 3 and lines[0].startswith("N 1  shop@example.com  Your order")
              and lines[2].startswith("N 3  Renée  Καλημέρα"), (r.stdout.decode(), r.stderr.decode(), fake.log[-20:]))
        n = len(fake.log)
        r = run(["-i", "-p", "3"], what="imap fetch (C#)")
        want_in("a message fetched through it", r.stdout.decode(), ["Café at five?", "Subject: Καλημέρα"])
        check("and marked \\Seen, and LOGOUT", any(l.endswith("UID STORE 101 +FLAGS (\\Seen)") for l in fake.log[n:])
              and fake.log[-1].endswith("LOGOUT"), fake.log[n:])
        ns = len(fake.smtp)
        r = run(["-s", "Through C#", "friend@example.org"], b"Hello.\n.dot line\n", "smtp (C#)")
        new = fake.smtp[ns:]
        check("SMTP through the C# bridge (STARTTLS): EHLO in TLS, AUTH, the message with its dot doubled",
              r.returncode == 0 and any(x.startswith("tls EHLO") for x in new) and "AUTH |me@example.com|se\"cret" in new
              and any("Subject: Through C#" in x and "\r\n..dot line\r\n" in x for x in new), (r.stderr, new))
    finally:
        p.kill()
        out = "".join(said) + p.communicate()[0]
        if bad:
            print("the C# bridge said:\n" + out)
    # its certificate checked: the test's own is for "localhost", not 127.0.0.1, and not a known one
    ip, sp = free_port(), free_port()
    p, said = start("127.0.0.1:%d 127.0.0.1:%d --imap-port %d --smtp-port %d --imap-mode tls\n"
                    % (fake.imap_port, fake.smtp_port, ip, sp))
    try:
        open(rc, "w").write(re.sub(r"via 127\.0\.0\.1 \d+ \d+", "via 127.0.0.1 %d %d" % (ip, sp), acct % "on"))
        r = run(["-i", "-H"], what="imap unknown certificate (C#)")
        check("a certificate it cannot trust: refused, and the CPC told so",
              r.returncode == 1 and b"the bridge" in r.stderr, (r.stdout, r.stderr))
    finally:
        p.kill()
        p.communicate()
    os.remove(os.path.join(out_dir, "mailbridge.conf"))


# ---- 2. in the headless emulator ----
def headless():
    import cpctest
    import cc as cctest
    net = os.path.join(ROOT, "dist", "lincpc-net.dsk")
    if not os.path.exists(net):
        sys.exit("there is no dist/lincpc-net.dsk: make net")
    work = tempfile.mkdtemp(prefix="mail")
    dsk = os.path.join(work, "net.dsk")
    shutil.copy(net, dsk)
    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    check("cpk installs mail from the net disc (and makes /var/mail)", cctest.cpk(s, "mail", disc=dsk))
    ok = cctest.until(s, "ls -l /var/mail", "lsm", 2000)
    scr = "\n".join(s.screen())
    check("/var/mail: a mailbox each for root, cpc, guest, rw--w--w-",
          ok and all(re.search(r"-rw--w--w-\s+\d+\s+%s" % u, scr) for u in ("root", "cpc", "guest")), scr)
    cctest.until(s, "echo Hello cpc, from root > /tmp/b", "b1", 2000)
    ok = cctest.until(s, "mail -s Greetings cpc < /tmp/b", "snd", 6000)
    check("root writes to cpc (mail -s)", ok, "\n".join(s.screen()))
    ok = cctest.until(s, "mail -s Note root < /tmp/b", "snd2", 6000)
    check("and to itself", ok, "\n".join(s.screen()))
    cctest.until(s, "mail -H", "lst", 6000)
    scr = "\n".join(s.screen())
    check("mail -H: root's message", "N 1  root@lincpc  Note" in scr, scr)
    cctest.until(s, "mail -p 1", "pr", 6000)
    scr = "\n".join(s.screen())
    check("mail -p 1: it", "Subject: Note" in scr and "Hello cpc, from root" in scr, scr)
    # the full screen on the CPC: the list, a message read, one written to cpc
    s.line("clear; mail; echo mq=$?", settle=0)
    ok = s.wait_for("Local mail of root", 3000) and s.wait_for("Note", 3000)
    check("mail: the list on the screen", ok and "b: bridge off" in "\n".join(s.screen()), "\n".join(s.screen()))
    s.type("\r")
    ok = s.wait_for("Hello cpc, from root", 3000)
    check("RETURN: the message", ok, "\n".join(s.screen()))
    s.type("q")
    s.frames(100)
    s.type("c")
    s.frames(100)
    s.type("cpc\r")
    s.frames(50)
    s.type("Written on the CPC\r")
    s.wait_for("CTRL+X sends", 3000)
    s.type("Typed in the editor.\rSecond line.", pace=5)
    s.frames(150)
    scr = "\n".join(s.screen())
    check("c: the editor, the text typed", "Typed in the editor." in scr and "Second line." in scr, scr)
    s.ctrl("x")
    ok = s.wait_for("Sent.", 3000)
    check("CTRL+X: sent", ok, "\n".join(s.screen()))
    s.type("q")
    # the account: the PC and the ports that the command "bridge" has kept stand there already
    cctest.until(s, "echo http://10.0.0.9:6128 > /etc/bridge; echo mail 1144 1026 >> /etc/bridge", "br", 2000)
    s.line("clear; mail", settle=0)
    s.wait_for("Local mail of root", 3000)
    s.type("a")
    s.wait_for("Your address", 2000)
    s.type("root@example.com\r")
    s.wait_for("Through the bridge on a PC", 2000)
    seen = []
    for key in ("\r", "\r", "\r", "\r", "\r", "\r"):
        s.type(key)
        s.frames(60)
        seen.append("\n".join(s.screen()))
    s.wait_for("Saved in", 2000)
    s.type("q")
    cctest.until(s, "cat /root/.mailrc", "rc", 2000)
    scr = "\n".join(s.screen())
    check("a: the account, the bridge's PC and ports known from /etc/bridge", "via 10.0.0.9 1144 1026" in scr, scr + "\n".join(seen))
    ok = cctest.until(s, "true", "after", 2000)
    cctest.until(s, "echo mail -H > /tmp/u.sh", "u1", 2000)
    cctest.until(s, "echo cat /var/mail/root >> /tmp/u.sh", "u2", 2000)
    cctest.until(s, "chmod 644 /tmp/u.sh", "u3", 2000)
    cctest.until(s, "su - cpc < /tmp/u.sh > /tmp/c1", "su1", 8000)
    cctest.until(s, "cat /tmp/c1", "c1", 2000)
    scr = "\n".join(s.screen())
    check("cpc's mail -H: root's two messages, the one from the screen first",
          "N 1  root@lincpc  Written on the CPC" in scr and "N 2  root@lincpc  Greetings" in scr, scr)
    check("cpc cannot read root's mailbox (it has a message)", "Hello cpc, from root" not in scr, scr)
    shutil.rmtree(work, ignore_errors=True)


def main():
    on_pc()
    if "--pc" not in sys.argv:
        headless()
    print("all mail tests passed" if not bad else "%d mail test(s) failed" % bad)
    sys.exit(1 if bad else 0)


main()
