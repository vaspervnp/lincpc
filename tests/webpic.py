#!/usr/bin/env python3
"""webpic - the pictures of a page in Web over the network (plan item 169), on the PC.

    python3 tests/webpic.py             (make test-webpic)

The headless emulator has no network, and tests/desk.py shows a picture of a page that is a file.
This is the rest of the way, the part that fetches: sdk/desk/web.cpp built for the PC with the
sanitizers (tests/web/pc.h: the PC's sockets, gifpic as a program of the PC, and in the desktop's
place a desk_sys that writes down every message and gives the keys of a script), against a server
of this test. What is checked: an image is a link in the text; RETURN fetches it, has gifpic make
it the desktop's, and sends it line by line, the bytes worked out from the
pixels by tests/gif.py, into the page itself, under the line of its link (plan item 182: the rows
under it left empty, the page's lines after them; a second one, a third in the first's place;
RETURN again puts one away); a picture that has moved, one sent in chunks, one at an https address, one
inside a link, a link to a GIF (by its name, by what its server calls it); and what is said of
one that is not there, is no GIF, or is too large. FrogFind is this test's server too: nothing
is asked of the network outside this machine.
"""
import os, re, subprocess, sys, tempfile, threading, urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
import gif as giftest

bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok  :" if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


GXX = ["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g",
       "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined"]


def build(work, port):
    inc = os.path.join(ROOT, "sdk", "include")
    gp = os.path.join(work, "gifpic")
    r = subprocess.run(GXX + ["-idirafter", inc, "-o", gp, os.path.join(ROOT, "sdk", "desk", "gifpic.cpp")],
                       stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    ok = check("gifpic.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout)
    src = open(os.path.join(ROOT, "sdk", "desk", "web.cpp")).read()
    src = re.sub(r"#include <(stdio|string|stdlib|unistd|fcntl)\.h>", "", src).replace("socket(SOCK_STREAM)", "socket(1)")
    src = src.replace('"/tmp/web/"', '"web/"').replace('"/tmp/web"', '"web"')   # (its files: in the test's folder)
    frog = '"/frogfind.com/"'           # (and FrogFind is the test's server)
    if not check("web.cpp names FrogFind once, where the test puts its own server", src.count(frog) == 1):
        return None
    src = src.replace(frog, '"/127.0.0.1:%d/"' % port)
    open(os.path.join(work, "w.cpp"), "w").write(src)
    exe = os.path.join(work, "deskweb")
    r = subprocess.run(GXX + ["-include", os.path.join(ROOT, "tests", "web", "pc.h"), "-idirafter", inc, "-o", exe,
                              os.path.join(work, "w.cpp")], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    ok = check("web.cpp builds cleanly with g++", r.returncode == 0 and "warning" not in r.stdout, r.stdout[:3000]) and ok
    return (exe, gp) if ok else None


def pictures():
    grey = [(i, i, i) for i in range(256)]
    small = [min(255, (x // 24) * 85 + (y * 2 if x % 24 > 11 else 0)) for y in range(40) for x in range(96)]
    photo = [max(0, min(255, (x * 255) // 319 + ((x * 7 + y * 13) % 23) - 11 + (60 if (x // 40 + y // 40) & 1 else 0)))
             for y in range(200) for x in range(320)]
    out = {}
    for name, pix, w, h, kw in (("pic", small, 96, 40, {}), ("photo", photo, 320, 200, {"interlaced": True})):
        out[name] = (giftest.gif(pix, w, h, grey, **kw), giftest.expect(pix, w, h, grey, maxw=224, maxh=133, **kw))
    pix, w, h, pal = giftest.scene_picture()        # in colour, for Mode 0's sixteen pens (plan item 175)
    out["scene"] = (giftest.gif(pix, w, h, pal), giftest.expect16(pix, w, h, pal, maxh=133))
    out["scene2"] = (out["scene"][0], giftest.expect2(pix, w, h, pal, maxh=133))    # (Mode 2's two pens: plan item 171)
    return out


class Server:
    """What the page's server is asked, and how it answers: with a length, in chunks, moved."""

    def __init__(self, pics):
        self.asked = []
        outer = self

        class H(BaseHTTPRequestHandler):
            protocol_version = "HTTP/1.1"

            def log_message(self, *a):
                pass

            def send(self, code, body, ctype, chunked=False, extra=()):
                self.send_response(code)
                self.send_header("Content-Type", ctype)
                for k, v in extra:
                    self.send_header(k, v)
                self.send_header("Connection", "close")
                if chunked:
                    self.send_header("Transfer-Encoding", "chunked")
                    self.end_headers()
                    for i in range(0, len(body), 700):
                        piece = body[i:i + 700]
                        self.wfile.write(b"%x\r\n" % len(piece) + piece + b"\r\n")
                    self.wfile.write(b"0\r\n\r\n")
                else:
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)
                self.close_connection = True

            def do_GET(self):
                outer.asked.append((self.path, self.headers.get("Accept", "")))
                port = self.server.server_address[1]
                if self.path == "/a.html":
                    self.send(200, PAGE.replace("PORT", str(port)).encode(), "text/html")
                elif self.path in ("/pic.gif", "/image?id=7"):
                    self.send(200, pics["pic"][0], "image/gif")
                elif self.path.startswith("/?q=") or self.path.startswith("/read?a="):    # FrogFind, asked for
                    what = urllib.parse.unquote(self.path.split("=", 1)[1].split("&")[0])   # an https address:
                    ok = what == "https://127.0.0.1:%d/pic.gif" % port                      # it passes a file on
                    self.send(200 if ok else 404, pics["pic"][0] if ok else b"no", "image/gif" if ok else "text/html")
                elif self.path == "/pics/photo.GIF?size=2":     # (no word of what it is: its name says)
                    self.send(200, pics["photo"][0], "application/octet-stream")
                elif self.path == "/shot?id=1":
                    self.send(200, b"\x89PNG\r\n\x1a\n" + bytes(64), "image/png")
                elif self.path == "/b.html":
                    self.send(200, b"<html><body><p>Page B is here.</p></body></html>", "text/html")
                elif self.path == "/c.html":
                    self.send(200, b'<html><body><p><img src="scene.gif" alt="Scene"></p></body></html>', "text/html")
                elif self.path == "/scene.gif":
                    self.send(200, pics["scene"][0], "image/gif")
                elif self.path == "/moved.gif":         # (where to, as a path: against the address asked)
                    self.send(302, b"moved", "text/plain", extra=(("Location", "/real/photo.gif"),))
                elif self.path == "/real/photo.gif":
                    self.send(200, pics["photo"][0], "image/gif", chunked=True)
                elif self.path == "/x.png":
                    self.send(200, b"\x89PNG\r\n\x1a\n" + bytes(range(256)) * 4, "image/png")
                elif self.path == "/big.gif":
                    self.send(200, pics["pic"][0] + bytes(70000), "image/gif")
                else:
                    self.send(404, b"<html><body>Not here</body></html>", "text/html")

        self.httpd = ThreadingHTTPServer(("127.0.0.1", 0), H)
        self.port = self.httpd.server_address[1]
        threading.Thread(target=self.httpd.serve_forever, daemon=True).start()


# the links, in the page's order: [First] [image] [Secure] [Gone] [Png] [Big], Logo, [img], Photo, Script,
# Shot, Next; the dot has none
PAGE = """<html><head><title>Pictures</title></head><body><h1>Pictures</h1>
<p><img src="pic.gif" alt="First"> and <img src="/moved.gif"> and
<img src="https://127.0.0.1:PORT/pic.gif" alt="Secure"> <img src="none.gif" alt="Gone">
<img src="x.png" alt="Png"> <img src="big.gif" alt="Big"><img src="dot.gif" width="1" height="1" alt="Dot">
<a href="other.html"><img src="pic.gif" alt="Logo"></a> end.</p>
<p><a href="/pics/photo.GIF?size=2">Photo</a> <a href="/image?id=7">Script</a> <a href="/shot?id=1">Shot</a>
<a href="b.html">Next</a></p></body></html>
"""
KEYS = ("RET x DOWN RET x DOWN RET x DOWN RET DOWN RET DOWN RET DOWN DOWN RET x "      # the images
        "DOWN RET x DOWN RET x DOWN RET DOWN RET")                                     # the links


def main():
    work = tempfile.mkdtemp(prefix="webpic")
    pics = pictures()
    srv = Server(pics)
    built = build(work, srv.port)
    if not built:
        return 1
    exe, gp = built
    log = os.path.join(work, "log")
    # (gifpic takes the desktop's mode from ~/.deskrc: here it is told, Mode 1 first)
    env = dict(os.environ, WEB_LOG=log, WEB_KEYS=KEYS, WEB_GIFPIC=gp + " -m 1", BROWSE_FREE_K="500")
    r = subprocess.run([exe, "http://127.0.0.1:%d/a.html" % srv.port], cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, timeout=300)
    err = r.stderr.decode("utf-8", "replace")
    check("Web ran through its keys and ended, nothing for the sanitizers to say", r.returncode == 0 and not err,
          (r.returncode, err[:3000]))
    msgs = []                           # (letter, bytes) of every message, in order
    for l in open(log).read().splitlines():
        p = l.split(" ")
        msgs.append((p[0], bytes(int(x, 16) for x in p[1:])))
    text = lambda b: b.split(b"\0")[0].decode("latin1")
    rows = [text(b[4:]) for k, b in msgs if k == "R"]       # R: win, grid, row, col, text
    said = [text(b[2:]) for k, b in msgs if k == "T"]       # T: win, control, text
    check("the images are links in the text, [their alt] or [image]; the one in a link is its text, with [img]; the "
          "dot is not there", any(t.startswith("[First] and [image] and [Secure] [Gone] [Png] [Big] Log") for t in rows)
          and any(t.startswith("[img] end.") for t in rows) and not any("Dot" in t for t in rows), lambda: rows[:24])

    # The pictures are in the page (plan item 182): each is made in Web's own window, in one of two
    # controls (the desktop keeps two pictures), and a 'v' says where it stands and which lines show.
    shown = []                          # the pictures: [bytes a line, lines, {line: bytes}, control, its 'v's]
    web = [b[0] for k, b in msgs if k == "G"][0]        # (the window of the page's grid)
    wins = [b for k, b in msgs if k == "W"]
    at = {}                             # where each row's text stands now: {row: text}
    first_rows = None                   # the rows as they were when the first picture's lines came
    for k, b in msgs:
        if k == "C":                    # C: win, control, x, y, bytes a line, lines
            shown.append([b[4], b[5], {}, b[1], [], b[0]])
        elif k == "Q" and shown:        # Q: win, control, line, column, bytes
            shown[-1][2][b[2]] = b[4:]
            if len(shown) == 1 and first_rows is None:
                first_rows = dict(at)
        elif k == "v" and shown:        # v: win, control, x, y, first line, lines
            [s for s in shown if s[3] == b[1]][-1][4].append(tuple(b[2:6]))
        elif k == "R" and b[3] == 0:    # R: win, grid, row, column, text
            at[b[2]] = text(b[4:])

    def same(i, name):
        want = pics[name][1]
        wb, h = want[2], want[3]
        return (i < len(shown) and shown[i][0] == wb and shown[i][1] == h
                and [shown[i][2].get(y) for y in range(h)] == [want[4 + y * wb:4 + (y + 1) * wb] for y in range(h)])

    brief = lambda: [(s[0], s[1], len(s[2]), s[3], s[4]) for s in shown]
    # (the fifth, a link by its name, takes the older one's place; the sixth comes as a page would,
    # and a page that is left has its pictures put away: the first control again)
    check("six pictures were shown, in the page: Web's own window, no other, two controls in turn",
          len(shown) == 6 and all(s[5] == web for s in shown) and len(wins) == 1
          and [s[3] for s in shown] == [shown[0][3], shown[1][3]] * 2 + [shown[0][3]] * 2 and shown[0][3] != shown[1][3], brief)
    # the first one: under the line of its link, the lines after it six rows down (40 lines: 6 rows)
    r1 = [r for r, x in sorted((first_rows or {}).items()) if x.startswith("[First] and")]
    check("the first stands under its link's line: placed there, all its 40 lines, the rows under it empty and "
          "the page's next line after them",
          len(r1) == 1 and shown[0][4][:1] == [(1, 14 + 7 * (r1[0] + 1), 0, 40)]
          and all(not first_rows.get(r1[0] + 1 + k, "").strip() for k in range(6))
          and first_rows.get(r1[0] + 7, "").startswith("[img] end."),
          lambda: (r1, shown[0][4] if shown else None, sorted((first_rows or {}).items())[:14]))
    check("the second is under the same line: the page moves up a line for its 15 rows (100 lines), all of them in "
          "the window; the first, under it now and past the window's end, shows no line",
          len(shown) > 1 and shown[1][4][:1] == [(1, 14 + 7 * r1[0], 0, 100)] and shown[0][4][1:2] == [(1, 14, 0, 0)], brief)
    check("the third takes the place of the first, which is put away first: none of its lines show",
          len(shown) > 2 and shown[0][4][-1][3] == 0, brief)
    check("RETURN on [First]: fetched, and every line of it sent as tests/gif.py works it out", same(0, "pic"), brief)
    check("one that has moved, sent in chunks, interlaced, twice the window's size: the same, at half",
          same(1, "photo"), brief)
    check("one at an https address: FrogFind is asked for it", same(2, "pic"), brief)
    check("the image inside a link, by its [img]", same(3, "pic"), brief)
    check("a link to a GIF, by its name (.GIF, a ? after it): a picture, not a page", same(4, "photo"), brief)
    check("a link whose server says image/gif: a picture too", same(5, "pic"), brief)
    paths = [p for p, _ in srv.asked]
    check("what the server was asked: the page, then the pictures, the moved one where it moved to",
          paths == ["/a.html", "/pic.gif", "/moved.gif", "/real/photo.gif",
                    "/?q=" + urllib.parse.quote("https://127.0.0.1:%d/pic.gif" % srv.port, safe=""), "/none.gif",
                    "/x.png", "/big.gif", "/pic.gif", "/pics/photo.GIF?size=2", "/image?id=7", "/shot?id=1", "/b.html"],
          paths)
    check("it is asked for image/gif too", all("image/gif" in a for _, a in srv.asked), srv.asked)
    for what, t, n in (("one that is not there", "No picture there", 1),
                       ("one that is no GIF, and a link that the server calls image/png", "Only GIF pictures are shown", 2),
                       ("one of more than 60K", "Picture too large (60K at most)", 1)):
        check("%s: the status line says so" % what, said.count(t) == n, said)
    check("after them all the page is still the page: its last link goes on to the next",
          any(t.startswith("Page B is here.") for t in rows), lambda: rows[-12:])
    check("while it works the status line says what it does, and then how the picture goes away",
          "Loading the picture ..." in said and "Drawing the picture ..." in said
          and said.count("RETURN again closes the picture") == 6, said)
    ours = [t for t in said if "icture" in t]
    check("what it says of pictures fits the status line, 32 characters", ours and max(len(t) for t in ours) <= 32, ours)
    left = sorted(os.listdir(os.path.join(work, "web")))
    check("its files of the pictures are gone", not [f for f in left if f[-1] in "gp"], left)

    # ---- RETURN on its link again puts a picture away ----
    log = os.path.join(work, "logr")
    env = dict(os.environ, WEB_LOG=log, WEB_KEYS="RET RET", WEB_GIFPIC=gp + " -m 1", BROWSE_FREE_K="500")
    r = subprocess.run([exe, "http://127.0.0.1:%d/a.html" % srv.port], cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, timeout=300)
    err = r.stderr.decode("utf-8", "replace")
    at, views, said2, made = {}, [], [], 0
    for l in open(log).read().splitlines():
        p = l.split(" ")
        b = bytes(int(x, 16) for x in p[1:])
        if p[0] == "R" and b[3] == 0:
            at[b[2]] = text(b[4:])
        elif p[0] == "v":
            views.append(tuple(b[2:6]))
        elif p[0] == "T":
            said2.append(text(b[2:]))
        elif p[0] == "C":
            made += 1
    r1 = [r for r, x in sorted(at.items()) if x.startswith("[First] and")]
    check("RETURN on its link again: the picture is put away, the page's lines are where they were, and it says so",
          r.returncode == 0 and not err and made == 1 and len(views) == 2 and views[-1] == (1, 14, 0, 0) and len(r1) == 1
          and at.get(r1[0] + 1, "").startswith("[img] end.") and not at.get(r1[0] + 7, "").strip()
          and "The picture is put away" in said2, lambda: (r.returncode, err[:2000], made, views, sorted(at.items())[:12], said2[-4:]))

    # ---- the desktop in Mode 0: the picture in sixteen pens (plan item 175) ----
    log = os.path.join(work, "log0")
    env = dict(os.environ, WEB_LOG=log, WEB_KEYS="RET x", WEB_GIFPIC=gp + " -m 0", BROWSE_FREE_K="500")
    r = subprocess.run([exe, "http://127.0.0.1:%d/c.html" % srv.port], cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, timeout=300)
    err = r.stderr.decode("utf-8", "replace")
    made, lines = None, {}
    for l in open(log).read().splitlines():
        p = l.split(" ")
        b = bytes(int(x, 16) for x in p[1:])
        if p[0] == "C":                 # C: win, control, x, y, columns, lines, 1 for sixteen pens, pens 4-15
            made = b
        elif p[0] == "Q":               # Q: win, control, line, the byte of the line, bytes
            lines[b[2]] = lines.get(b[2], b"") + bytes(b[3] - len(lines.get(b[2], b""))) + b[4:]
    want = pics["scene"][1]
    wb, h = want[2], want[3]
    check("with the desktop in Mode 0 gifpic makes sixteen pens, and Web sends them: 30 columns of two bytes, "
          "the colours of pens 4 to 15", r.returncode == 0 and not err and made is not None and made[4:7] == bytes([wb // 2, h, 1])
          and made[7:19] == want[4:16], lambda: (r.returncode, err[:2000], made.hex() if made else None, want[:16].hex()))
    check("every line of it, 60 bytes in two messages", (wb, h) == (60, 120)
          and [lines.get(y) for y in range(h)] == [want[16 + y * wb:16 + (y + 1) * wb] for y in range(h)],
          lambda: (len(lines), [(y, len(lines.get(y, b""))) for y in range(h)
                                if lines.get(y) != want[16 + y * wb:16 + (y + 1) * wb]][:6]))
    # ---- the desktop in Mode 2: the picture in two pens (plan item 171) ----
    log = os.path.join(work, "log2")
    env = dict(os.environ, WEB_LOG=log, WEB_KEYS="RET x", WEB_GIFPIC=gp + " -m 2", BROWSE_FREE_K="500")
    r = subprocess.run([exe, "http://127.0.0.1:%d/c.html" % srv.port], cwd=work, env=env, stdout=subprocess.PIPE,
                       stderr=subprocess.PIPE, timeout=300)
    err = r.stderr.decode("utf-8", "replace")
    made, lines = None, {}
    for l in open(log).read().splitlines():
        p = l.split(" ")
        b = bytes(int(x, 16) for x in p[1:])
        if p[0] == "C":
            made = b
        elif p[0] == "Q":
            lines[b[2]] = lines.get(b[2], b"") + bytes(b[3] - len(lines.get(b[2], b""))) + b[4:]
    want = pics["scene2"][1]
    wb, h = want[2], want[3]
    check("with the desktop in Mode 2 gifpic makes two pens, and Web sends them: 30 columns of a byte, the kind 2",
          r.returncode == 0 and not err and made is not None and made[4:7] == bytes([wb, h, 2]) and len(made) == 7
          and (wb, h) == (30, 60) and [lines.get(y) for y in range(h)] == [want[4 + y * wb:4 + (y + 1) * wb] for y in range(h)],
          lambda: (r.returncode, err[:2000], made.hex() if made else None, len(lines)))
    print("webpic: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
