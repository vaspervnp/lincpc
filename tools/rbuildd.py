#!/usr/bin/env python3
r"""The PC's side of building on the PC: it waits for LinCPC's `rbuild`.

    tools/rbuildd.py [--bind ADDRESS] [--port N] [--keep DIR] [-q]

`rbuild` (sdk/code/rbuild.cpp), which the editor `code` uses for C# projects
and for C++ projects that say <Compiler>pc</Compiler>, sends the sources of a
project; this program builds them with tools/lcs.py (a .csproj, a .proj or a
.cs file) or tools/lcc.py (a .cproj, a .c or a .cpp file) and sends back
what the compiler said, the program and its map (for `where`).

  --bind ADDRESS   where to listen: 127.0.0.1 if nothing is said, which an
                   emulator on this PC reaches. A real CPC with an M4 Board is
                   another machine: --bind 0.0.0.0 (or this PC's own address),
                   on a network you trust, since whoever reaches the port can
                   have his sources compiled here.
  --port N         6128 if nothing is said
  --keep DIR       keep what was received and built under DIR (to look at it)
  -q               say nothing about the builds

The sources are only read by the two compilers, nothing of them is run. They
are put in a directory of their own for the build; a file name that would
leave it is refused.

The talk (text lines, and bytes where a length says so):

    RBUILD 1 Stock.csproj       what to build              F name length + bytes, as often as needed
    E                           that was all
    M length + bytes            what the compiler said     P - length + bytes: the program
    S status                    the end                    (P .1 length: its second file, beyond 64K;
                                                            P .map length: its map, PROG.map)
"""
import argparse, os, re, shutil, socket, socketserver, subprocess, sys, tempfile, time

HERE = os.path.dirname(os.path.abspath(__file__))
MAX_FILES, MAX_BYTES, MAX_NAME = 200, 1 << 20, 100
NAME = re.compile(r"[A-Za-z0-9_.-]+(/[A-Za-z0-9_.-]+)*")


class Refused(Exception):
    pass


def safe(name):
    """A file name from the other side, or Refused: it stays below the build's directory."""
    name = name.replace("\\", "/")
    if len(name) > MAX_NAME or not NAME.fullmatch(name) or any(p in (".", "..") for p in name.split("/")):
        raise Refused("a file name this does not take: %r" % name[:MAX_NAME])
    return name


def prop(text, name, default):
    m = re.search(r"<%s>\s*([^<]*?)\s*</%s>" % (name, name), text)
    return m.group(1) if m and m.group(1) else default


def build(directory, target, timeout=120):
    """Build `target`, a file of `directory`: (what the compilers said, [the program's files], status)."""
    out = os.path.join(directory, "OUT.lx")
    low = target.lower()
    if low.endswith((".csproj", ".proj", ".cs")):
        cmd = [sys.executable, os.path.join(HERE, "lcs.py"), target, "-o", out]
    elif low.endswith(".cproj"):
        text = open(os.path.join(directory, target), encoding="utf-8", errors="replace").read()
        main = safe(prop(text, "Main", "main.cpp"))
        pages = prop(text, "LinCPCPages", "4")
        if not pages.isdigit() or not 1 <= int(pages) <= 48:
            return "%s: LinCPCPages is 1 to 48\n" % target, [], 1
        cmd = [sys.executable, os.path.join(HERE, "lcc.py"), main, "-o", out, "--pages", pages,
               "--map-base", directory]
    elif low.endswith((".c", ".cpp")):
        cmd = [sys.executable, os.path.join(HERE, "lcc.py"), target, "-o", out]
    else:
        return "%s: not a project file and not a source file\n" % target, [], 1
    try:
        done = subprocess.run(cmd, cwd=directory, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        said, status = done.stdout.decode("utf-8", "replace"), done.returncode
    except subprocess.TimeoutExpired:
        said, status = "the build took longer than %d seconds and was stopped\n" % timeout, 1
    # the compilers name the program by the file they wrote: the other side has its own name for it
    said = said.replace(directory + os.sep, "").replace("OUT.lx", os.path.splitext(os.path.basename(target))[0].lower())
    said = "".join(ch if ch == "\n" or " " <= ch < "\x7f" else "?" for ch in said.replace("\r", ""))
    files = []
    if status == 0:
        for suffix in ("", ".1"):
            if os.path.exists(out + suffix):
                files.append((suffix or "-", open(out + suffix, "rb").read()))
        if not files:
            said, status = said + "the compiler wrote no program\n", 1
        elif os.path.exists(out + ".map"):     # the map (where a failed program was): its names are of
            text = open(out + ".map", "rb").read()     # the project's files, never of this directory
            files.append((".map", text.replace(directory.encode() + os.sep.encode(), b"")))
    return said, files, status & 255


def answer(said, files, status):
    data = said.encode("ascii", "replace")
    out = b"M %d\n" % len(data) + data
    for suffix, body in files:
        out += b"P %s %d\n" % (suffix.encode(), len(body)) + body
    return out + b"S %d\n" % status


def serve(read_line, read_bytes, keep=None):
    """One request, read through the two functions: (the answer's bytes, a line for the log)."""
    work = tempfile.mkdtemp(prefix="rbuild")
    try:
        try:
            head = read_line().split()
            if len(head) != 3 or head[0] != "RBUILD" or head[1] != "1":
                raise Refused("this is not rbuild, or not a version this knows")
            target = safe(head[2])
            count = total = 0
            while True:
                line = read_line().split()
                if line == ["E"]:
                    break
                if len(line) != 3 or line[0] != "F" or not line[2].isdigit():
                    raise Refused("a line this does not know: %r" % " ".join(line)[:40])
                name, size = safe(line[1]), int(line[2])
                count, total = count + 1, total + size
                if count > MAX_FILES or total > MAX_BYTES:
                    raise Refused("too much: %d files and %dK are the most" % (MAX_FILES, MAX_BYTES >> 10))
                path = os.path.join(work, name)
                os.makedirs(os.path.dirname(path), exist_ok=True)
                with open(path, "wb") as f:
                    f.write(read_bytes(size))
            if not os.path.isfile(os.path.join(work, target)):
                raise Refused("%s was to be built and was not sent" % target)
            said, files, status = build(work, target)
            log = "%s: %d files, %d bytes; %s" % (target, count, total,
                                                  "built, %d bytes" % sum(len(b) for s, b in files if s != ".map") if status == 0
                                                  else "failed: " + (said.strip().split("\n") or [""])[0][:60])
        except Refused as e:
            said, files, status, log = "rbuildd: %s\n" % e, [], 1, "refused: %s" % e
        if keep:
            dest = os.path.join(keep, time.strftime("%Y%m%d-%H%M%S"))
            shutil.copytree(work, dest, dirs_exist_ok=True)
        return answer(said, files, status), log
    finally:
        shutil.rmtree(work, ignore_errors=True)


class Handler(socketserver.StreamRequestHandler):
    timeout = 60

    def handle(self):
        def read_line():
            line = self.rfile.readline(256)
            if not line.endswith(b"\n"):
                raise Refused("the talk ended early")
            return line.decode("ascii", "replace").strip()

        def read_bytes(n):
            data = self.rfile.read(n)
            if len(data) != n:
                raise Refused("the talk ended early")
            return data

        try:
            data, log = serve(read_line, read_bytes, self.server.keep)
            self.wfile.write(data)
        except (OSError, socket.timeout) as e:
            log = "the connection broke: %s" % e
        if not self.server.quiet:
            print("%s %s  %s" % (time.strftime("%H:%M:%S"), self.client_address[0], log), flush=True)


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True


def main():
    ap = argparse.ArgumentParser(description="build LinCPC programs for rbuild, the command on the CPC")
    ap.add_argument("--bind", default="127.0.0.1")
    ap.add_argument("--port", type=int, default=6128)
    ap.add_argument("--keep")
    ap.add_argument("-q", action="store_true")
    args = ap.parse_args()
    with Server((args.bind, args.port), Handler) as server:
        server.keep, server.quiet = args.keep, args.q
        if not args.q:
            print("rbuildd: waiting for rbuild on %s, port %d (CTRL+C ends it)" % (args.bind, args.port), flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
