#!/usr/bin/env python3
"""mklang - the words of the desktop's programs in another language (plan item 248)

    python3 tools/mklang.py sdk/desk/lang/el.txt build/desk/el      the words for the desktop (/usr/share/desk/lang/el)
    python3 tools/mklang.py --check sdk/desk/lang/el.txt            what the programs say and the list has not; what is too long
    python3 tools/mklang.py --words                                 all that they say, with where

The list has lines "English = the other language"; a ; begins a comment; a # stands for any number. The
desktop looks up what programs give it as titles, menus, buttons and labels, so the programs know nothing of it.

The file: "LG", 1, 0; 256 words: where the entries of each bucket begin (the low byte of the sum of the English); the entries:
their length, the sum's high byte, the sum without the first letter (low, high), the English's length, the words with a 0
behind them, Greek letters as bytes from 128 on (pic.asm's order); a 0 behind the last of a bucket.
"""
import collections, glob, os, re, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = ["sdk/desk/*.cpp", "sdk/desk/*.h", "sdk/hellendb/workbench.cpp", "sdk/community/deskcomm.cpp"]
CALLS = ("ctl_label", "ctl_button", "win_new", "win_menu", "win_title", "ctl_text", "say", "ask", "sure", "u_ask", "tell_user", "status", "note")
ORDER = [chr(c) for c in range(0x391, 0x3AA) if c != 0x3A2] + [chr(c) for c in range(0x3B1, 0x3CA)] + list("άέήίόύώ")


def order():
    """the desktop's Greek letters in the order of pic.asm's p_grkt"""
    t = {}
    cap = [c for c in range(0x391, 0x3AA)]
    for i, c in enumerate(cap):
        t[chr(c)] = i
    for i, c in enumerate(range(0x3B1, 0x3CA)):
        t[chr(c)] = 25 + i
    for c, v in zip("άέήί", (50, 51, 52, 53)):
        t[c] = v
    for c, v in zip("όύώ", (54, 55, 56)):
        t[c] = v
    for a, b in zip("ΆΈΉΊΌΎΏΪΫϊϋΐΰ", "ΑΕΗΙΟΥΩΙΥιυιυ"):
        t[a] = t[b]
    return t


GREEK = order()


def coded(s):
    out = bytearray()
    for c in s:
        if c in GREEK:
            out.append(128 + GREEK[c])
        elif " " <= c < "\x7f":
            out.append(ord(c))
        else:
            sys.exit("mklang: %r has a letter that the desktop has not: %r" % (s, c))
    return bytes(out)


def memsum(b):                          # (libx.asm's: times 33, the next byte added)
    v = 0
    for c in b:
        v = (v * 33 + c) & 0xFFFF
    return v


def words(path):
    out = collections.OrderedDict()
    for n, l in enumerate(open(path, encoding="utf-8"), 1):
        l = l.rstrip("\n")
        if not l.strip() or l.startswith(";"):
            continue
        if " = " not in l:
            sys.exit("%s:%d: no \" = \"" % (path, n))
        a, b = l.split(" = ", 1)
        if a in out and out[a] != b:
            sys.exit("%s:%d: %r is there twice" % (path, n, a))
        out[a] = b
    return out


def strings(text):
    """C's strings in a piece of source, neighbours joined"""
    out, last = [], None
    for m in re.finditer(r'"((?:[^"\\]|\\.)*)"|[^\s"]', text):
        if m.group(1) is not None or m.group(0) == '""':
            s = re.sub(r"\\(.)", lambda q: {"n": "\n", "t": "\t"}.get(q[1], q[1]), m.group(1) or "")
            if last == "s":
                out[-1] += s
            else:
                out.append(s)
            last = "s"
        else:
            last = m.group(0)
    return out


def plain_source(path):                 # without its comments
    s = open(os.path.join(ROOT, path), encoding="utf-8").read()
    return re.sub(r'"(?:[^"\\\n]|\\.)*"|\'(?:[^\'\\\n]|\\.)*\'|//[^\n]*|/\*.*?\*/', lambda m: m[0] if m[0][0] in "\"'" else " ", s, flags=re.S)


return_menus = []                       # the menus that said() met, whole


def said():
    """what the programs say: {words: (where, the room of a button or 0, the kind)}"""
    out, menus = collections.OrderedDict(), []

    def add(t, where, room, kind):
        t = re.sub(r"\d+", "#", t)
        if re.search("[A-Za-z]{2}", t) and "\n" not in t and not t.startswith(("/", "http", "~")) and (t not in out or room and room < (out[t][1] or 99)):
            out[t] = (where, room, kind)
    for g in SRC:
        for f in sorted(glob.glob(os.path.join(ROOT, g))):
            f = os.path.relpath(f, ROOT)
            s = plain_source(f)
            for m in re.finditer(r"\b(%s)\s*\(" % "|".join(CALLS), s):
                d, i = 0, m.end() - 1
                q = re.compile(r'"(?:[^"\\]|\\.)*"|[()]')
                end = i
                for t in q.finditer(s, i):
                    d += {"(": 1, ")": -1}.get(t[0], 0)
                    end = t.end()
                    if not d:
                        break
                a = s[i:end]
                room = 0
                if m[1] == "ctl_button":
                    w = re.match(r'\((?:[^,"]*,){3}\s*(\d+)\s*,', a)
                    room = int(w[1]) - 2 if w else 0
                for t in strings(a):
                    if m[1] == "win_menu":
                        menus.append((re.sub(r"\d+", "#", t), f))
                        for p in t.split("|"):
                            add(p, f, 0, "menu")
                    else:
                        add(t, f, room, m[1])
    return_menus.extend(menus)
    for f in sorted(glob.glob(os.path.join(ROOT, "sdk", "**", "*.app"), recursive=True) + glob.glob(os.path.join(ROOT, "sdk", "desk", "apps", "*"))):
        l = open(f).read().split("\n")
        add(l[0], os.path.relpath(f, ROOT), 21, "app")
        if len(l) > 3 and l[3]:
            add(l[3], os.path.relpath(f, ROOT), 11, "category")
    return out


def main():
    if sys.argv[1] == "--words":
        for t, (f, room, kind) in said().items():
            print("%-44s %s %s %s" % (t, kind, room or "", os.path.basename(f)))
        return
    if sys.argv[1] == "--check":
        have, bad = words(sys.argv[2]), 0
        for t, (f, room, kind) in said().items():
            if t not in have:
                print("not in the list: %r (%s, %s)" % (t, kind, f))
                bad += 1
            elif room and len(have[t]) > room + (kind == "ctl_button"):      # (a letter may touch the frame)
                print("%r is %d letters, %d fit (%s, %s)" % (have[t], len(have[t]), room, kind, f))
                bad += 1
            elif len(have[t]) > (25 if kind in ("win_new", "win_title") else 31):
                print("%r is too long: %d" % (have[t], len(have[t])))
                bad += 1
        for m, f in return_menus:
            if len(m) > 59:             # (desk.h's win_menu cuts it)
                print("%r is too long: %d for a menu (%s)" % (m, len(m), f))
                bad += 1
            el = have.get(m) or "|".join(have.get(x, x) for x in m.split("|"))
            if len(el) > 60 or len(el.split("|")[0]) > 12 or el.count("|") != m.count("|"):
                print("%r is too long: %d for a menu (%s)" % (el, len(el), f))
                bad += 1
        print("%d of what the programs say, %d words in the list, %d to look at" % (len(said()), len(have), bad))
        return bad and 1
    have = words(sys.argv[1])
    buckets = [[] for _ in range(256)]
    for en, el in have.items():
        k = coded(en)
        h, h2 = memsum(k), memsum(k[1:])
        t = coded(el) + b"\0"
        if len(k) > 75 or len(t) > (61 if "|" in en else 34):
            sys.exit("mklang: too long: %r" % en)
        buckets[h & 255].append(bytes([5 + len(t), h >> 8, h2 & 255, h2 >> 8, len(k)]) + t)
    at, head, body = 4 + 512, b"", b""
    for b in buckets:
        if b:
            head += (0x4000 + at + len(body)).to_bytes(2, "little")
            body += b"".join(b) + b"\0"
        else:
            head += b"\0\0"
    out = b"LG\1\0" + head + body
    if len(out) > 16000:
        sys.exit("mklang: %d bytes, and a bank holds 16000" % len(out))
    os.makedirs(os.path.dirname(sys.argv[2]) or ".", exist_ok=True)
    open(sys.argv[2], "wb").write(out)
    print("mklang: %s, %d words, %d bytes" % (sys.argv[2], len(have), len(out)))


if __name__ == "__main__":
    sys.exit(main())
