#!/usr/bin/env python3
"""mailbridge - plain IMAP and SMTP for LinCPC's mail, TLS to the real mail service (plan item 81).

The M4 Board has no TLS, and mail services take nothing else. This runs on a PC (Windows, Linux,
macOS: Python 3 and nothing more) and forwards every connection that LinCPC's `mail` makes to it:

    python3 tools/mailbridge.py gmail                    the presets: gmail, outlook, yahoo, icloud
    python3 tools/mailbridge.py imap.example.com smtp.example.com:587

    IMAP: 127.0.0.1:1143 -> imap.gmail.com:993 (TLS)
    SMTP: 127.0.0.1:1025 -> smtp.gmail.com:465 (TLS)

A port of 993 or 465 is TLS from the start; 143 or 587 (and 25) is plain first, then STARTTLS,
which the bridge does itself before it lets the CPC's commands through (--imap-mode, --smtp-mode
say which for other ports). The server's certificate
is checked as a browser would (--insecure: not checked, --cafile FILE: against that file).

It listens on 127.0.0.1 (the 1984 emulator on the same PC reaches it there). A real CPC on the
network needs --listen 0.0.0.0, and then anyone on that network who can reach this PC can use the
bridge: the password itself travels in the clear between the CPC and this PC, as on any plain
connection, so keep that to a home network.

In LinCPC, the account (~/.mailrc, or the key a in mail):
    imap  <this PC's address> 1143
    smtp  <this PC's address> 1025
"""
import argparse, select, socket, ssl, sys, threading

PRESETS = {
    "gmail": ("imap.gmail.com:993", "smtp.gmail.com:465"),
    "outlook": ("outlook.office365.com:993", "smtp-mail.outlook.com:587"),
    "yahoo": ("imap.mail.yahoo.com:993", "smtp.mail.yahoo.com:465"),
    "icloud": ("imap.mail.me.com:993", "smtp.mail.me.com:587"),
}


def hostport(s, dflt):
    if ":" in s:
        h, p = s.rsplit(":", 1)
        return h, int(p)
    return s, dflt


def lines_until(f, done):
    """The server's lines until done(line) says the answer is over."""
    out = []
    while True:
        l = f.readline()
        if not l:
            raise ConnectionError("the server closed the connection")
        out.append(l)
        if done(l):
            return out


def upstream(kind, host, port, tls, ctx):
    """A connection to the service, TLS up, and the greeting the client is to see."""
    raw = socket.create_connection((host, port), timeout=30)
    if tls:
        s = ctx.wrap_socket(raw, server_hostname=host)
        return s, b""
    f = raw.makefile("rb")
    if kind == "smtp":                  # plain first: EHLO, STARTTLS, then TLS
        greet = lines_until(f, lambda l: l[3:4] != b"-")
        raw.sendall(b"EHLO mailbridge\r\n")
        lines_until(f, lambda l: l[3:4] != b"-")
        raw.sendall(b"STARTTLS\r\n")
        ans = lines_until(f, lambda l: l[3:4] != b"-")
        if not ans[-1].startswith(b"220"):
            raise ConnectionError("STARTTLS refused: %r" % ans[-1])
    else:
        greet = lines_until(f, lambda l: True)
        raw.sendall(b"b0 STARTTLS\r\n")
        ans = lines_until(f, lambda l: l.startswith(b"b0 "))
        if not ans[-1].startswith(b"b0 OK"):
            raise ConnectionError("STARTTLS refused: %r" % ans[-1])
    f.close()                           # (nothing waits in it: the server is silent until TLS)
    s = ctx.wrap_socket(raw, server_hostname=host)
    return s, b"".join(greet)


def relay(c, s):
    """Both ways, from one thread: a TLS socket must not be read in one thread while another
    writes to it (OpenSSL's state is shared, and with TLS 1.3 that hangs now and then)."""
    try:
        while True:
            ready = [s] if s.pending() else select.select([c, s], [], [], 600)[0]
            if not ready:
                break                   # ten minutes of nothing: gone
            for x in ready:
                if x is s:              # (a TLS record need not be data: a session ticket, say,
                    s.setblocking(False)        # and a blocking recv would then wait for more)
                try:
                    d = x.recv(4096)
                except ssl.SSLWantReadError:
                    continue
                finally:
                    s.setblocking(True)
                if not d:
                    return
                (s if x is c else c).sendall(d)
    except OSError:
        pass


def serve(kind, listen, lport, host, port, tls, ctx, quiet):
    ls = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind((listen, lport))
    ls.listen(4)
    print("%s: %s:%d -> %s:%d (%s)" % (kind.upper(), listen, lport, host, port,
                                       "TLS" if tls else "STARTTLS"), flush=True)

    def one(c, addr):
        try:
            s, greet = upstream(kind, host, port, tls, ctx)
        except Exception as e:
            if not quiet:
                print("%s: %s: %s" % (kind, addr[0], e), flush=True)
            try:
                c.sendall(b"* BYE mailbridge: %s\r\n" % str(e).encode() if kind == "imap"
                          else b"421 mailbridge: %s\r\n" % str(e).encode())
            except OSError:
                pass
            c.close()
            return
        if not quiet:
            print("%s: %s connected" % (kind, addr[0]), flush=True)
        s.settimeout(None)
        if greet:
            c.sendall(greet)
        relay(c, s)
        c.close()
        s.close()

    while True:
        c, addr = ls.accept()
        threading.Thread(target=one, args=(c, addr), daemon=True).start()


def main():
    ap = argparse.ArgumentParser(description="plain IMAP and SMTP for LinCPC's mail, TLS to the mail service")
    ap.add_argument("imap", help="IMAP server[:port] (993 if none), or a preset: " + ", ".join(PRESETS))
    ap.add_argument("smtp", nargs="?", help="SMTP server[:port] (465 if none)")
    ap.add_argument("--listen", default="127.0.0.1", help="the address to listen on (0.0.0.0: the network)")
    ap.add_argument("--imap-port", type=int, default=1143)
    ap.add_argument("--smtp-port", type=int, default=1025)
    ap.add_argument("--insecure", action="store_true", help="do not check the server's certificate")
    ap.add_argument("--cafile", help="check the certificate against this file")
    ap.add_argument("--imap-mode", choices=("tls", "starttls"), help="TLS from the start, or STARTTLS "
                    "(by default: TLS on 993, STARTTLS on any other port)")
    ap.add_argument("--smtp-mode", choices=("tls", "starttls"), help="(by default: TLS on 465, STARTTLS otherwise)")
    ap.add_argument("--quiet", action="store_true")
    a = ap.parse_args()
    if a.imap in PRESETS and not a.smtp:
        a.imap, a.smtp = PRESETS[a.imap]
    if not a.smtp:
        ap.error("the SMTP server is missing (or use a preset: %s)" % ", ".join(PRESETS))
    ih, ip = hostport(a.imap, 993)
    sh, sp = hostport(a.smtp, 465)
    ctx = ssl.create_default_context(cafile=a.cafile)
    if a.insecure:
        ctx.check_hostname = False
        ctx.verify_mode = ssl.CERT_NONE
    itls = a.imap_mode == "tls" if a.imap_mode else ip == 993
    stls = a.smtp_mode == "tls" if a.smtp_mode else sp == 465
    for kind, lport, h, p, tls in (("imap", a.imap_port, ih, ip, itls), ("smtp", a.smtp_port, sh, sp, stls)):
        threading.Thread(target=serve, args=(kind, a.listen, lport, h, p, tls, ctx, a.quiet), daemon=True).start()
    try:
        threading.Event().wait()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
