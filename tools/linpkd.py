#!/usr/bin/env python3
r"""Serve the packages of LinCPC from this PC, for linpk (pkmanager.md).

    tools/linpkd.py [--bind ADDRESS] [--port N] [--dir DIR] [-q]

What `make repo` built (dist/repo: 0.9.0/INDEX, INDEX.sum, pkgs/...) is served
over HTTP/1.0, as linpk asks for it. In LinCPC, as root:

    linpk source add http://ADDRESS:8080/0.9.0/        (or: linpk -s http://... update)
    linpk update
    linpk install code

  --bind ADDRESS   where to listen: 127.0.0.1 if nothing is said, which an
                   emulator on this PC reaches (Retro Virtual Machine's M4 Board
                   maps the CPC's connections to this PC). A real CPC is another
                   machine: --bind 0.0.0.0 (or this PC's own address), on a
                   network you trust.
  --port N         8080 if nothing is said
  --dir DIR        what to serve: dist/repo if nothing is said
  -q               no line for each request

Only files below DIR are served, and only GET and HEAD; everything else is
refused. `python3 -m http.server -d dist/repo 8080` serves the same.
"""
import argparse, os, socketserver, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def answer(base, line):
    """The request line -> (status, reason, body or None, what to log)."""
    parts = line.split()
    if len(parts) != 3 or parts[0] not in ("GET", "HEAD") or not parts[2].startswith("HTTP/"):
        return 400, "Bad Request", None, "a request this does not take"
    path = parts[1].split("?", 1)[0]
    rel = os.path.normpath(path.lstrip("/"))
    full = os.path.realpath(os.path.join(base, rel))
    if not (full == base or full.startswith(base + os.sep)) or not os.path.isfile(full):
        return 404, "Not Found", None, path
    data = open(full, "rb").read()
    return 200, "OK", data if parts[0] == "GET" else b"", path


class Handler(socketserver.StreamRequestHandler):
    def handle(self):
        self.connection.settimeout(30)
        try:
            line = self.rfile.readline(512).decode("latin1").strip()
            while True:                             # the headers: not needed
                h = self.rfile.readline(512)
                if not h or h in (b"\r\n", b"\n"):
                    break
        except OSError:
            return
        status, reason, body, what = answer(self.server.base, line)
        head = "HTTP/1.0 %d %s\r\nServer: linpkd\r\nConnection: close\r\n" % (status, reason)
        if body is not None:
            head += "Content-Type: application/octet-stream\r\nContent-Length: %d\r\n" % len(body)
        else:
            body = ("%d %s\n" % (status, reason)).encode()
            head += "Content-Type: text/plain\r\nContent-Length: %d\r\n" % len(body)
        try:
            self.wfile.write((head + "\r\n").encode() + body)
        except OSError:
            return
        if not self.server.quiet:
            print("%s %s %s %d bytes to %s" % (time.strftime("%H:%M:%S"), what, status, len(body),
                                               self.client_address[0]), flush=True)


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def main():
    ap = argparse.ArgumentParser(description="serve dist/repo to linpk")
    ap.add_argument("--bind", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--dir", default=os.path.join(ROOT, "dist", "repo"))
    ap.add_argument("-q", action="store_true")
    a = ap.parse_args()
    base = os.path.realpath(a.dir)
    if not os.path.isdir(base):
        sys.exit("linpkd: %s is not there: make repo builds it" % base)
    srv = Server((a.bind, a.port), Handler)
    srv.base, srv.quiet = base, a.q
    print("linpkd: %s on %s:%d" % (base, a.bind, a.port), flush=True)
    try:
        srv.serve_forever()
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
