#!/usr/bin/env python3
"""The folder of the PC that LinCPC sees through the bridge (bridge/LinCPC.Bridge/Files, plan item 254), on this PC.

    python3 tests/pcfolder.py       (make test-pcfolder; it needs the .NET 10 SDK and Pillow)
"""
import io, os, random, shutil, sys

from PIL import Image

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import reader
from reader import check, rgb, view
from webrig import ROOT, Bridge, empty

CODE = "TEST-CODE-2345"
LETTER = "Letter to the bank (final).docx"
GREEK = "\u0388\u03b3\u03b3\u03c1\u03b1\u03c6\u03b1 \u03c0\u03b5\u03c1\u03c3\u03b9\u03bd\u03ac"


def quote(s):
    return "".join(chr(b) if chr(b).isalnum() and b < 128 or b in b"-._~/" else "%%%02X" % b for b in s.encode())


class Folder:
    """what the programs of LinCPC ask, in Python"""
    def __init__(self, bridge, code=CODE):
        self.b, self.head = bridge, {"Key": code} if code else {}

    def ask(self, what, body=None, **q):
        s, d = self.b.ask("/api/files/" + what + "?" + "&".join(k + "=" + quote(str(v)) for k, v in q.items()), body, self.head)
        return s, d

    def say(self, what, body=None, **q):
        s, d = self.ask(what, body, **q)
        return s, d.decode().strip()

    def list(self, path="/"):
        """short name: (kind, size, date, own name)"""
        s, t = self.say("list", p=path)
        if s != 200:
            return t
        lines = t.split("\n")
        assert lines.pop() == "end"
        out = {}
        for l in lines:
            f = l.split("\t")
            out[f[3]] = (f[0], int(f[1]), f[2], f[4] if len(f) > 4 else f[3])
        return out


def fill(top):
    """a folder as people have them"""
    empty(top)
    def put(name, data=b"x"):
        os.makedirs(os.path.dirname(os.path.join(top, name)), exist_ok=True)
        open(os.path.join(top, name), "wb").write(data)
    put("notes.txt", b"one\ntwo\n")
    put(LETTER, b"the letter")
    put("Letter to the bank (final 2).docx", b"the other")
    put(GREEK + "/\u039b\u03cc\u03b3\u03bf\u03c2.md", "# \u039b\u03cc\u03b3\u03bf\u03c2\n".encode())
    put("big.bin", random.Random(5).randbytes(300000))
    put("empty")
    open(os.path.join(top, "empty"), "w").close()
    put(".hidden/secret", b"no")
    put("Photos/Summer 2026/Sunset over the sea.jpg", reader.file(view(), "JPEG", quality=92))
    put("Photos/broken.png", b"\x89PNG\r\n\x1a\nnothing")
    put("a~b", b"odd")
    put("deep/er/and/deeper/still/file.c", b"int main;")
    return put


def main():
    work = os.path.join(ROOT, "build", "pcfolder")
    top, out = os.path.join(work, "folder"), os.path.join(work, "outside")
    os.makedirs(work, exist_ok=True)
    fill(top)
    empty(out)
    open(os.path.join(out, "private.txt"), "w").write("private")
    if os.name != "nt":
        os.symlink(out, os.path.join(top, "way out"))
        os.symlink(os.path.join(out, "private.txt"), os.path.join(top, "link.txt"))
    with Bridge(os.path.join(work, "bridge"), "--files", top, "--code", CODE) as b:
        f = Folder(b)
        # ---- who
        for what, head in (("without a code", {}), ("with a wrong one", {"Key": "ABCD-EFGH"})):
            s, t = b.ask("/api/files/list", headers=head)
            check("the folder %s: no" % what, s == 401 and b"bridge -k CODE" in t, (s, t))
        check("the code in small letters and without its dashes", b.ask("/api/files/list", headers={"Key": "testcode2345"})[0] == 200)
        t = b.ask("/api/bridge", headers={"Key": CODE})[1].decode().split("\n")
        check("what the bridge says of itself", "files" in t and "code good" in t and "code wanted" in b.ask("/api/bridge")[1].decode(), t)
        check("its page shows the code at this PC", CODE.encode() in b.ask("/")[1] and top.encode() in b.ask("/")[1])
        for _ in range(9):
            b.ask("/api/files/list", headers={"Key": "WRONGWRONG"})
        check("ten wrong codes in a minute: no more from there", b.ask("/api/files/list", headers={"Key": CODE})[0] == 429)
        check("another Amstrad is not kept out by it", b.ask("/api/files/list", headers={"Key": CODE}, source="127.0.0.2")[0] == 200)
        ask = b.ask
        b.ask = lambda path, body=None, headers=(), **more: ask(path, body, headers, source="127.0.0.3", **more)
        # ---- what is there
        l = f.list()
        names = {v[3]: k for k, v in l.items()}
        check("what is in it: no hidden one, no link", sorted(names) == sorted(["notes.txt", LETTER, "Letter to the bank (final 2).docx", GREEK, "big.bin", "empty", "Photos", "a~b", "deep"]), sorted(names))
        check("directories first", [v[0] for v in l.values()] == ["d"] * 3 + ["f"] * 6, l)
        check("a name that LinCPC can have stays", names["notes.txt"] == "notes.txt" and l["notes.txt"][1] == 8)
        check("others are made shorter, each another: 14 letters of ASCII at most", all(len(k) <= 14 and k.isascii() and " " not in k for k in l) and len(l) == 9
              and names[LETTER].startswith("Letter~") and names[LETTER].endswith(".docx") and names[GREEK].startswith("Eggrafa"), list(l))
        check("the same each time", f.list() == l)
        s, d = f.ask("list", p="/", r=1)
        rec = [d[i:i + 64] for i in range(0, len(d), 64)]
        text = lambda b: b.split(b"\0")[0].decode()
        check("as records, for the window", s == 200 and rec[0][0:1] == b"D" and rec[0][1] + 256 * rec[0][2] == 9 and text(rec[0][3:]) == "/" and len(rec) == 10
              and [text(r[7:22]) for r in rec[1:]] == list(l) and all(r[63] == 0 for r in rec), [text(r[7:22]) for r in rec])
        big = next(r for r in rec if text(r[7:22]) == "big.bin")
        check("its size in few letters", text(big[1:7]) == "292K", big)
        s, d = f.ask("list", p="/", r=1, **{"from": 7, "n": 2})
        check("a part of the list", len(d) == 192 and d[1] == 9)
        # ---- to the Amstrad
        check("a file", f.ask("get", p="notes.txt") == (200, b"one\ntwo\n") and f.ask("get", p="/big.bin")[1] == open(os.path.join(top, "big.bin"), "rb").read())
        check("one by its short name, and by its own", f.ask("get", p=names[LETTER])[1] == f.ask("get", p="/" + LETTER)[1] == b"the letter")
        g = f.list(names[GREEK])
        check("into a directory with a Greek name", list(g)[0].startswith("Logos") and f.ask("get", p=names[GREEK] + "/" + list(g)[0])[1].startswith(b"# \xce\x9b"), g)
        check("an empty file", f.ask("get", p="empty") == (200, b""))
        check("one that is not there", f.ask("get", p="nothing.txt")[0] == 404 and f.ask("get", p="deep")[0] == 400)
        for p in ("../outside/private.txt", "/../../outside/private.txt", "deep/../../outside/private.txt", "way out/private.txt", "link.txt", ".hidden/secret", "..\\outside\\private.txt",
                  "/etc/passwd", "....//outside/private.txt", "%2e%2e/outside/private.txt", out + "/private.txt"):
            s, d = f.ask("get", p=p)
            check("not outside it: " + p[-30:], s in (400, 404) and b"private" not in d, (s, d))
        check("up and down inside it", f.ask("get", p="deep/er/../../notes.txt")[0] == 200)
        # ---- pictures
        ph = "Photos/Summer 2026/Sunset over the sea.jpg"
        r = f.ask("list", p="Photos/Summer 2026", r=1)[1][64:]
        check("a picture is one in the list", r[:1] == b"p")
        im = view().resize((int(400 * 200 / 260 + .5), 200))
        for mode, wide, many in ((0, 160, 16), (1, 320, 4), (2, 640, 2)):
            s, d = f.ask("get", p=ph, scr=mode)
            ink = d[2129:2145]
            check("as a screen of Mode %d: a file of Paint's" % mode, s == 200 and len(d) == 16512 and d[128 + 2000] == mode and d[2145:2148] == b"LCP" and sum(d[:67]) == d[67] + 256 * d[68] and len(set(ink[:many])) == many)
            err = n = 0
            for y in range(4, 196, 4):
                for x in range(12, 296, 4):             # four dots of Mode 1 by four lines together: near to the photograph
                    s0 = [0, 0, 0]
                    for yy in range(y, y + 4):
                        for xx in range(x * wide // 320, (x + 4) * wide // 320):
                            v, k = d[128 + (yy & 7) * 2048 + (yy >> 3) * 80 + xx * 80 // wide], xx % (wide // 80)
                            pen = v >> 7 - k & 1 if mode == 2 else (v >> 7 - k & 1) | (v >> 3 - k & 1) << 1 if mode else [(q >> 7 & 1) | (q >> 3 & 1) << 1 | (q >> 5 & 1) << 2 | (q >> 1 & 1) << 3 for q in [v << k]][0]
                            s0 = [a + c for a, c in zip(s0, rgb(ink[pen]))]
                    dots = 16 * wide // 320
                    got = [a / dots for a in s0]
                    want = im.getpixel((min(x - 6 + 2, im.width - 1), y + 2))
                    err += abs(sum(got) - sum(want)) / 3
                    n += 1
            check("   and it looks like the photograph", err / n < (34, 48, 75)[mode], err / n)
        check("a broken picture is said", f.ask("get", p="Photos/broken.png", scr=1)[0] == 400)
        # ---- to the PC
        s, t = f.say("put", b"from the Amstrad\n", p="/", n="cpc.txt")
        check("a file comes", (s, t) == (200, "cpc.txt") and open(os.path.join(top, "cpc.txt")).read() == "from the Amstrad\n", (s, t))
        s, t = f.say("put", b"the letter, changed", p="/", n=names[LETTER])
        old = os.path.join(top, ".lincpc-old")
        check("one changed goes back under its own name", t == names[LETTER] and open(os.path.join(top, LETTER)).read() == "the letter, changed", t)
        check("and what it was lies in .lincpc-old", [open(os.path.join(old, n)).read() for n in os.listdir(old)] == ["the letter"] and os.listdir(old)[0].endswith(LETTER), os.listdir(old))
        data = random.Random(7).randbytes(3 << 20)
        check("one of three megabytes", f.say("put", data, p="deep", n="large")[0] == 200 and open(os.path.join(top, "deep/large"), "rb").read() == data)
        check("an empty one", f.say("put", b"", p="deep", n="none")[0] == 200 and os.path.getsize(os.path.join(top, "deep/none")) == 0)
        for n in ("../x", "a/b", "con", "COM1.txt", "a:b", ".x", "", "x" * 130, "a\nb"):
            check("no such name: " + repr(n)[:20], f.say("put", b"x", p="/", n=n)[0] == 400)
        check("not over a directory", f.say("put", b"x", p="/", n="deep")[0] == 400)
        import http.client
        c = http.client.HTTPConnection("127.0.0.1", b.port, source_address=("127.0.0.3", 0))
        c.putrequest("POST", "/api/files/put?p=/&n=cpc.txt")
        c.putheader("Key", CODE)
        c.putheader("Content-Length", "1000")
        c.endheaders()
        c.send(b"only a part")
        c.close()
        import time
        time.sleep(1)
        check("one that breaks off changes nothing", open(os.path.join(top, "cpc.txt")).read() == "from the Amstrad\n" and not [n for n in os.listdir(top) if n.endswith(".part")], os.listdir(top))
        # ---- and the rest
        check("a directory is made", f.say("do", b"", w="mkdir", p="deep", n="new")[1] == "new" and os.path.isdir(os.path.join(top, "deep/new")) and f.say("do", b"", w="mkdir", p="deep", n="new")[0] == 409)
        check("another name", f.say("do", b"", w="mv", p="cpc.txt", t="amstrad.txt")[0] == 200 and os.path.exists(os.path.join(top, "amstrad.txt")))
        check("into a directory", f.say("do", b"", w="mv", p="amstrad.txt", t="deep/new")[0] == 200 and os.path.exists(os.path.join(top, "deep/new/amstrad.txt")))
        check("both, and deeper: by its path", f.say("do", b"", w="mv", p="deep/new/amstrad.txt", t="/deep/er/a.txt")[0] == 200 and os.path.exists(os.path.join(top, "deep/er/a.txt")))
        check("another name where it is", f.say("do", b"", w="mv", p="deep/er/a.txt", t="b.txt")[0] == 200 and os.path.exists(os.path.join(top, "deep/er/b.txt")))
        check("not over another", f.say("do", b"", w="mv", p="deep/er/b.txt", t="/notes.txt")[0] == 409)
        check("not into itself", f.say("do", b"", w="mv", p="deep", t="deep/er")[0] == 400)
        check("the folder itself stays", f.say("do", b"", w="rm", p="/")[0] == 400 and f.say("do", b"", w="mv", p="/", t="x")[0] == 400)
        check("deleted: a directory with all in it is in .lincpc-old", f.say("do", b"", w="rm", p="deep")[0] == 200 and not os.path.exists(os.path.join(top, "deep"))
              and any(n.endswith(" deep") and os.path.exists(os.path.join(old, n, "er/and/deeper/still/file.c")) for n in os.listdir(old)), os.listdir(old))
        check("what is in .lincpc-old is not seen", ".lincpc-old" not in f.list() and f.say("list", p=".lincpc-old")[0] == 404)
        check("nothing outside was touched", os.listdir(out) == ["private.txt"] and open(os.path.join(out, "private.txt")).read() == "private")
        for k in range(300):
            open(os.path.join(top, "Photos", "A long name of a photograph %d.jpg" % k), "w").close()
        l = f.list("Photos")
        check("three hundred long names, each its short one", len(l) == 302 and all(len(k) <= 14 for k in l) and len({k.lower() for k in l}) == 302, len(l))
        log = b.said()
        check("nothing went wrong in the bridge", "fail:" not in log and "Exception" not in log, log[-1500:])
    with Bridge(os.path.join(work, "bridge"), "--files", top, "--read-only") as b:
        code = open(os.path.join(work, "bridge", "data", "code")).read().strip()
        f = Folder(b, code)
        check("without --code it makes one up, and says it", len(code) == 9 and "bridge -k " + code in b.said(), code)
        check("only for reading", f.ask("get", p="notes.txt")[0] == 200 and f.say("put", b"x", p="/", n="x")[0] == 403 and f.say("do", b"", w="rm", p="notes.txt")[0] == 403
              and os.path.exists(os.path.join(top, "notes.txt")) and "files read" in b.ask("/api/bridge")[1].decode())
    with Bridge(os.path.join(work, "bridge")) as b:
        check("without --files there is none, and no code", b.ask("/api/files/list")[0] == 404 and "code" not in b.ask("/api/bridge")[1].decode())
    print("pcfolder: " + ("all ok" if not reader.bad else "%d FAILED" % reader.bad))
    return 1 if reader.bad else 0


if __name__ == "__main__":
    sys.exit(main())
