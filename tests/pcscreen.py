#!/usr/bin/env python3
"""The PC's screen by the bridge (bridge/LinCPC.Bridge/Desk, plan item 258) on this PC: a screen that the test paints, and one of X11's
of its own (Xvfb), never that of who sits here.

    python3 tests/pcscreen.py       (make test-pcscreen; it needs the .NET 10 SDK, and for the second part Xvfb, xev and xprop)
"""
import io, os, random, shutil, socket, subprocess, sys, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from PIL import Image, ImageDraw, ImageFont
from reader import check
from webrig import ROOT, Bridge, empty

CODE = "TEST-CODE-2345"
W, H = 1920, 1080
RETURN, BACK, TAB, ESC, LEFT, UP, RIGHT, DOWN, PGUP, PGDN, HOME, END, DEL = range(1, 14)
WIN, F1 = 16, 17


def colour(n):                          # the firmware's number as red, green, blue
    return tuple((0, 128, 255)[v] for v in (n // 3 % 3, n // 9, n % 3))


class Amstrad:
    """what pcscreen does, and its screen"""
    def __init__(self, bridge, code=CODE):
        self.s = socket.create_connection(("127.0.0.1", bridge.port), timeout=20)
        self.s.sendall(("GET /api/screen HTTP/1.1\r\nHost: 127.0.0.1\r\nConnection: Upgrade\r\nUpgrade: lincpc-screen\r\n%s\r\n" % ("Key: %s\r\n" % code if code else "")).encode())
        self.f = self.s.makefile("rb")
        self.status = int(self.f.readline().split()[1])
        self.head = {}
        while (l := self.f.readline().strip()):
            k, _, v = l.decode().partition(":")
            self.head[k.lower()] = v.strip()
        self.mem, self.mode, self.inks, self.bytes, self.frames, self.end, self.kinds = bytearray(0x4000), 2, bytes(16), 0, 0, None, []
        if self.status != 101:
            self.end = self.f.read(int(self.head["content-length"])).decode().strip()       # (LinCPC takes it for plain lines: no chunks)

    def blit(self, at, b, w, h):
        assert len(b) == w * h, (len(b), w, h)
        for y in range(h):
            for x in range(w):
                assert at + x < 0x4000 and (at & 0x7FF) + x < 2000
                self.mem[at + x] = b[y * w + x]
            at += 0x800
            if at >= 0x4000:
                at += 80 - 0x4000

    def frame(self, timeout=20.0):
        """the next one drawn: True, or False: none has come"""
        self.s.settimeout(timeout)
        try:
            n = self.f.read(2)
        except TimeoutError:
            self.f = self.s.makefile("rb")
            return False
        self.s.settimeout(20)
        if len(n) < 2 or n == b"\0\0":
            self.end = self.f.readline().decode().strip() if n else ""
            return False
        p = self.f.read(int.from_bytes(n, "little"))
        assert len(p) <= 1300, len(p)
        self.bytes += len(p)
        self.frames += 1
        i = 0
        while i < len(p):
            k = int.from_bytes(p[i:i + 2], "little")
            q = p[i + 2:i + 2 + k]
            assert len(q) == k
            i += 2 + k
            at = int.from_bytes(q[1:3], "little")
            self.kinds.append(chr(q[0]))
            if q[:1] == b"M":
                self.mode, self.inks, self.mem = q[1], q[2:18], bytearray(0x4000)
            elif q[:1] == b"I":
                self.inks = q[1:17]
            elif q[:1] == b"F":
                self.blit(at, bytes([q[3]]) * (q[4] * q[5]), q[4], q[5])
            elif q[:1] == b"R":
                self.blit(at, q[5:], q[3], q[4])
            elif q[:1] == b"P":
                o, j = bytearray(), 5
                while j < len(q):
                    if q[j] > 127:
                        o += bytes([q[j + 1]]) * (q[j] - 128)
                        j += 2
                    else:
                        o += q[j + 1:j + 1 + q[j]]
                        j += 1 + q[j]
                self.blit(at, bytes(o), q[3], q[4])
            else:
                raise AssertionError(q[:5])
        self.s.sendall(b"\0")
        return True

    def still(self, quiet=.6):
        """until nothing comes any more: how many bytes that was"""
        was = self.bytes
        while self.frame(quiet):
            pass
        return self.bytes - was

    def say(self, *b):
        self.s.sendall(bytes(ord(x) if isinstance(x, str) else x & 255 for x in b))

    def picture(self):
        each = {0: 2, 1: 4, 2: 8}[self.mode]
        im = Image.new("RGB", (80 * each, 200))
        px = im.load()
        for y in range(200):
            for x in range(80):
                b = self.mem[((y & 7) << 11) + (y >> 3) * 80 + x]
                for k in range(each):
                    c = b << k
                    pen = c >> 7 & 1 if self.mode == 2 else (c >> 7 & 1) | (c >> 3 & 1) << 1 if self.mode == 1 else (c >> 7 & 1) | (c >> 3 & 1) << 1 | (c >> 5 & 1) << 2 | (c >> 1 & 1) << 3
                    px[x * each + k, y] = colour(self.inks[pen])
        return im.resize((640, 200), Image.NEAREST)

    def close(self):
        self.f.close()
        self.s.close()


def desktop():                          # something like a desktop, with a photograph on it
    im = Image.new("RGB", (W, H), (0, 90, 158))
    d = ImageDraw.Draw(im)
    big = ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf", 26) if os.path.exists("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf") else ImageFont.load_default(26)
    d.rectangle((120, 80, 1100, 800), fill="white")
    d.rectangle((120, 80, 1100, 120), fill=(40, 40, 60))
    d.text((140, 84), "Letter to the bank", fill="white", font=big)
    for k in range(18):
        d.text((150, 150 + 34 * k), "Line %d of a letter that says what letters say" % k, fill="black", font=big)
    for y in range(600):
        d.line((1200, 200 + y, 1800, 200 + y), fill=(255 - y // 3, 120, y // 3))
    d.ellipse((1350, 350, 1650, 650), fill=(255, 255, 0))
    d.rectangle((0, 1040, W, H), fill=(30, 30, 30))
    return im


def put(path, im):
    b = im.convert("RGBX").tobytes()
    m = bytearray(b)
    m[0::4], m[2::4] = b[2::4], b[0::4]
    with open(path + ".new", "wb") as f:
        f.write(m)
    with open(path, "r+b" if os.path.exists(path) else "wb") as f:      # (in its place: the bridge may be reading it)
        f.write(m)


def near(a, b, box=(16, 8)):
    """how far fields of two pictures of 640 x 200 are from each other, in the middle"""
    a, b = (x.resize((640 // box[0], 200 // box[1]), Image.BOX) for x in (a, b))
    p, q = a.tobytes(), b.tobytes()
    return sum(abs(x - y) for x, y in zip(p, q)) / len(p)


def fitted(im):                         # all of it as the bridge shows it
    w, h = im.size
    k = Image.new("RGB", (w, int(w * .625)))
    k.paste(im, (0, (int(w * .625) - h) // 2))
    return k.resize((640, 200), Image.BOX)


def main():
    work = os.path.join(ROOT, "build", "pcscreen")
    empty(work)
    screen = os.path.join(work, "screen.raw")
    im = desktop()
    put(screen, im)
    did = lambda: open(screen + ".did").read().split("\n")[:-1] if os.path.exists(screen + ".did") else []
    env = {"LINCPC_SCREEN": "%dx%d %s" % (W, H, screen)}

    def done(what, secs=5):
        end = time.time() + secs
        while time.time() < end and did()[-len(what):] != what:
            time.sleep(.05)
        return did()[-len(what):] == what
    with Bridge(os.path.join(work, "bridge"), "--code", CODE, env=env) as b:
        check("not without --screen", Amstrad(b).status == 404)
    with Bridge(os.path.join(work, "bridge"), "--screen", "--code", CODE, env=env) as b:
        check("only with the code", Amstrad(b, None).status == 401 and Amstrad(b, "WRONG").status == 401)
        check("the bridge says that it has it", "screen" in b.ask("/api/bridge")[1].decode().split("\n"))
        check("a plain request is told so", b.ask("/api/screen", headers={"Key": CODE})[0] == 400)
        a = Amstrad(b)
        t = time.time()
        n = a.still()
        print("      the whole desktop in Mode 2: %d bytes in %d frames" % (n, a.frames))
        a.picture().save(os.path.join(work, "mode2.png"))
        grey = lambda i: i.convert("L").convert("RGB")
        check("the whole desktop, in Mode 2", a.status == 101 and a.mode == 2 and near(grey(a.picture()), grey(fitted(im))) < 27, near(grey(a.picture()), grey(fitted(im))))
        for mode, most in ((1, 45), (0, 30)):
            a.say("v", mode)
            n = a.still()
            p = a.picture()
            p.save(os.path.join(work, "mode%d.png" % mode))
            print("      in Mode %d: %d bytes" % (mode, n))
            check("in Mode %d, in colours chosen for it" % mode, a.mode == mode and near(p, fitted(im)) < most, near(p, fitted(im)))
        check("nothing changes: nothing comes", a.still(1.5) == 0)
        ImageDraw.Draw(im).rectangle((1300, 900, 1360, 930), fill="white")
        put(screen, im)
        n = a.still()
        check("a little changes: a little comes", 0 < n < 300, n)
        check("   and it is in the picture", near(a.picture(), fitted(im)) < 30)
        # ---- nearer
        a.say("v", 2)
        a.still()
        for _ in range(6):
            a.say("m", -100, -100, 0)
        a.say("m", 64, 21, 0)           # (at 384, 126 of the PC's, about: where the letter begins)
        a.still()
        check("the mouse goes as far there as it goes here", done(["move 384 126"]) or done(["move 384 127"]) or done(["move 384 125"]), did()[-2:])
        for _ in range(4):
            a.say("z", "+")
        a.still()
        a.picture().resize((1280, 800), Image.NEAREST).save(os.path.join(work, "near.png"))
        x = y = 0
        part = im.crop((384 - 320, max(0, 126 - 200), 384 + 320, 400)).resize((640, 200), Image.BOX)
        check("nearer, four times: 640 of its dots across, round the pointer", near(grey(a.picture()), grey(part)) < 25, near(grey(a.picture()), grey(part)))
        was = a.picture()
        for _ in range(3):
            a.say("m", 100, 0, 0)
        a.still()
        a.picture().resize((1280, 800), Image.NEAREST).save(os.path.join(work, "moved.png"))
        check("the part goes along with the pointer", near(grey(a.picture()), grey(was)) > 15)
        for _ in range(6):
            a.say("z", "-")
        a.still()
        check("and all of it again", near(grey(a.picture()), grey(fitted(im))) < 27)
        # ---- what is done there
        open(screen + ".did", "w").close()
        a.say("m", 0, 0, 1)
        a.say("m", 10, 0, 1)
        a.say("m", 0, 0, 0)
        a.say("m", 0, 0, 2)
        a.say("m", 0, 0, 0)
        d = lambda: [x for x in did() if not x.startswith("move")]
        time.sleep(.5)
        check("buttons, and something is drawn along", d() == ["down 1", "up 1", "down 2", "up 2"], did())
        for what in (("c", 1, "a"), ("c", 2, 0xCE, 0xB1), ("k", RETURN, 0), ("k", TAB, 2), ("^", "C"), ("w", -1), ("k", F1 + 4, 0), ("k", 99, 0)):
            a.say(*what)
        check("letters, Greek too, keys, CTRL C, the wheel; a key that there is not is nothing", done(["letter a", "letter \u03b1", "key Return", "key alt Tab", "control C", "wheel -1", "key F5"]), did()[-8:])
        a.say("r")
        a.kinds = []
        n = a.still()
        check("all of it again, for a screen that was lost", n > 3000 and "M" in a.kinds and near(grey(a.picture()), grey(fitted(im))) < 27, n)
        # ---- an Amstrad that takes its time
        a.bytes = 0
        for k in range(12):
            ImageDraw.Draw(im).rectangle((200, 200, 1000, 700), fill=(k * 20, 255 - k * 20, k % 2 * 255))
            put(screen, im)
            time.sleep(.15)
        n = a.still()
        check("who does not answer gets two frames and no more; then how it is at last", a.frames and n < 9000 and near(grey(a.picture()), grey(fitted(im))) < 27, n)
        # ---- something that moves all the time: how many a second would there be
        rnd, t, n, k = random.Random(1), time.time(), a.bytes, a.frames
        while time.time() < t + 4:
            ImageDraw.Draw(im).rectangle((150, 150, 1050, 760), fill="white")
            for i in range(17):
                ImageDraw.Draw(im).text((150, 150 + 34 * i), "Line %d %x" % (i, rnd.getrandbits(150)), fill="black", font_size=26)
            put(screen, im)
            while a.frame(.2):
                pass
        print("      a page that scrolls: %d bytes a second" % ((a.bytes - n) / 4))
        two = Amstrad(b)
        check("two may look", two.status == 101)
        check("   and a third one not", Amstrad(b).status == 503)
        two.close()
        a.close()
        end = time.time() + 10
        while time.time() < end and (c := Amstrad(b)).status != 101:
            time.sleep(.3)
        check("who leaves makes room", c.status == 101)
        c.say("x")
        check("who talks nonsense is put down", not c.still() or c.end is not None or not c.frame(3))
        check("nothing went wrong in the bridge", "fail:" not in b.said() and "Exception" not in b.said(), b.said()[-1500:])
    with Bridge(os.path.join(work, "bridge"), "--look", "--code", CODE, env=env) as b:
        open(screen + ".did", "w").close()
        a = Amstrad(b)
        a.still()
        a.say("m", 5, 5, 1)
        a.say("c", 1, "a")
        a.say("z", "+")
        check("--look: it is seen, nearer too, and nothing is done there", a.status == 101 and a.still() > 1000 and did() == [], did())
    # ---- a real one, of X11's
    if not all(shutil.which(p) for p in ("Xvfb", "xev", "xprop")):
        print("      (no Xvfb, xev: X11 is left out)")
    else:
        # (WSL's folder of X11's sockets is not to be written in: an abstract one)
        n = next(str(k) for k in range(90, 120) if "X11-unix/X%d" % k not in open("/proc/net/unix").read())
        x = subprocess.Popen(["Xvfb", ":" + n, "-screen", "0", "1280x800x24", "-nolisten", "tcp", "-nolisten", "unix", "-listen", "local"], stderr=subprocess.DEVNULL)
        time.sleep(1)
        xenv = dict(DISPLAY=":" + n, WAYLAND_DISPLAY="", XDG_SESSION_TYPE="x11", LC_ALL="C.UTF-8")
        ev = subprocess.Popen(["xev", "-geometry", "640x400+100+100"], env=dict(os.environ, **xenv), stdout=open(os.path.join(work, "xev.txt"), "w"), stderr=subprocess.DEVNULL)
        try:
            time.sleep(1)
            with Bridge(os.path.join(work, "bridge"), "--screen", "--code", CODE, env=xenv) as b:
                a = Amstrad(b)
                a.still()
                p = a.picture()
                p.save(os.path.join(work, "x11.png"))
                white = lambda x, y: p.getpixel((x, y)) == (255, 255, 255)
                check("X11: a white window on black", a.status == 101 and white(200, 90) and white(330, 110) and not white(500, 100) and not white(20, 20), (a.status, a.end))
                for _ in range(5):
                    a.say("m", -100, -100, 0)
                a.say("m", 50, 40, 0)   # (200, 160 of its dots: in the window)
                for what in ((1, 0), (0, 0), (2, 0), (0, 0)):
                    a.say("m", 0, 0, what[0])
                for s in ("a", "A", "@", "\u03b1", "\u03a9", "\u20ac"):
                    a.say("c", len(s.encode()), *s.encode())
                a.say("k", RETURN, 0)
                a.say("^", "C")
                a.say("k", F1 + 11, 0)
                a.say("w", 1)
                time.sleep(2)
                t = open(os.path.join(work, "xev.txt")).read()
                press = [l for l in t.split("\n\n") if "KeyPress" in l]
                syms = [l.split("keysym ")[1].split(", ")[1].split(")")[0] for l in press]
                check("the keys arrive, letters too that its keyboard has not", [s for s in syms if s not in ("Shift_L", "Control_L")] == ["a", "A", "at", "U03B1", "U03A9", "U20AC", "Return", "c", "F12"], syms)
                buttons = [l.split("button ")[1].split(",")[0] for l in t.split("\n\n") if "ButtonPress" in l]
                check("the buttons and the wheel", buttons == ["1", "3", "4"], buttons)
                check("where the pointer is", "root:(200,160)" in t, [l for l in t.split("\n") if "root:" in l][-2:])
        finally:
            ev.terminate()
            x.terminate()
            ev.wait()
            x.wait()
        with Bridge(os.path.join(work, "bridge"), "--screen", "--code", CODE, env=dict(xenv, DISPLAY=":" + n)) as b:
            a = Amstrad(b)
            check("no screen: it is said", a.status == 503 and "does not see" in (a.end or ""), (a.status, a.end))
    print("pcscreen: " + ("all ok" if not reader.bad else "%d FAILED" % reader.bad))
    return 1 if reader.bad else 0


if __name__ == "__main__":
    sys.exit(main())
