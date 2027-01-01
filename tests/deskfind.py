#!/usr/bin/env python3
"""Find on the desktop (plan item 245): files by a part of their name or by a word in them, from Files and by itself.

    python3 tests/deskfind.py           (make test-deskfind; the 1MB emulator)

First the program's own letters and its search in a text on the PC, against the same written in Python.
"""
import os, random, subprocess, sys, unicodedata

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
from deskrig import Desk, UP, DOWN
BUILD = os.path.join(ROOT, "build", "deskfind")
P, T = "deskfind", "Find"

PC = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define TEXT 1024
char *g_text, *g_tab, g_what[42];
int g_stop;
const unsigned char hop_code[1] = {0};
char *g_from;
#define desk_call(code, p, tab, a, b, c) hop(p)
static long hop(long p) { extern char *real(long); char *q = real(p); while (!g_tab[*q & 255]) q++; return q - g_text + 1000; }
#define int int
%s
char *real(long p) { return g_text + (p - 1000); }
int main()
{
    static char buf[70000], tab[256], word[200], text[60000], line[140000];
    g_text = buf + 1; g_tab = tab;
    while (fgets(line, sizeof line, stdin)) {           // two lines of hex: the word, the text
        int n = 0, c; char *w = g_what; const char *s = word;
        for (char *p = line; p[0] > ' '; p += 2) { unsigned v; sscanf(p, "%%2x", &v); word[n++] = v; }
        word[n] = 0;
        while (*s && w < g_what + 40) { s = fold(s, &c); *w++ = c; }
        *w = 0;
        fgets(line, sizeof line, stdin);
        for (n = 0; line[2 * n] > ' '; n++) { unsigned v; sscanf(line + 2 * n, "%%2x", &v); g_text[n] = v; }
        table();
        printf("%%d\n", look(n));
    }
}
"""


def plain(s):                           # as the program sees letters
    return "".join(c for c in unicodedata.normalize("NFD", s) if not unicodedata.combining(c)).lower().replace("ς", "σ")


def on_pc():
    src = open(os.path.join(ROOT, "sdk", "desk", "finder.cpp")).read()
    part = src[src.index("// ---- letters"):src.index("int within(")]
    # (an address is 16 bits there: here the places are numbers from 1000 on)
    part = part.replace("(char *)desk_call((int)hop_code, (int)p,", "real(desk_call(0, p - g_text + 1000,").replace(", 0, 0, 0);", ", 0, 0, 0));", 1)
    part = "char *real(long p);\n" + part
    cpp = os.path.join(BUILD, "pc.cpp")
    open(cpp, "w").write(PC % part)
    r = subprocess.run(["g++", "-funsigned-char", "-g", "-fsanitize=address,undefined", "-Wno-unknown-pragmas", "-w", "-o", BUILD + "/pc", cpp], capture_output=True, text=True)
    if not check("its search builds on the PC", r.returncode == 0, r.stderr[:2000]):
        return
    rnd, cases = random.Random(245), []
    words = ["coffee", "Καφές", "ΚΑΦΕΣ", "ώρα", "Ό", "a", "x1", "über", "Żółw", "naïve", "ϊ", "milk and", "€", "λέξη word", "ss", "aab"]
    bits = ["coffee", "COFFEE", "κΑΦΈΣ", "καφές", "Ώρα", "ώ", "ο", "όλα", " ", "\n", "milk", " and ", "über", "ÜBER", "żółw", "Żółw", "€5", "aaab", "X1", "s", "sS", "λεξη", "WORD", "ά", "ϋ", "«", "η"]
    for k in range(3000):
        w = rnd.choice(words)
        t = "".join(rnd.choice(bits) for _ in range(rnd.randrange(14)))
        cases.append((w, t))
    give = "".join("%s\n%s\n" % (w.encode().hex(), t.encode().hex()) for w, t in cases)
    r = subprocess.run([BUILD + "/pc"], input=give, capture_output=True, text=True)
    got = [x == "1" for x in r.stdout.split()]

    def want(w, t):                     # (letters that it does not fold, as Ü, are themselves)
        f = lambda s: "".join(plain(c) if c < "\x80" or "\u0380" <= c <= "\u03ff" else c for c in s)
        return f(w) in f(t)
    wrong = [(c, g) for c, g in zip(cases, got) if g != want(*c)]
    check("3000 texts: a word is found where Python finds it, %d times" % sum(got), len(got) == 3000 and not wrong and 300 < sum(got) < 2700, r.stderr[:1500] or wrong[:5])


def main():
    os.makedirs(BUILD, exist_ok=True)
    on_pc()
    put = lambda n, b: open(os.path.join(BUILD, n), "wb").write(b)
    put("note.txt", b"Buy milk and COFFEE\n")
    put("LETTER", "Ένας Καφές, παρακαλώ\n".encode())
    put("BIG", b"." * 2040 + b"threshold of 2048" + b"." * 9000)
    put("PROG", b"LX\2" + b"coffee" * 20)
    D = "build/desk/"
    f = lambda n, d: (BUILD + "/" + n, d)
    rig = Desk("find", [(D + "DESKFIND", "/usr/bin/deskfind"), (D + "DESKFILE", "/usr/bin/deskfiles"), (D + "DESKNOTE", "/usr/bin/desknote"),
                        f("note.txt", "/root/note.txt"), f("LETTER", "/root/doc/letter.md"), f("BIG", "/root/doc/old/big"), f("PROG", "/root/doc/old/notes.bin")],
               apps=[("sdk/desk/find.app", "find"), ("sdk/desk/apps/files", "files")], shots=BUILD + "/shot", dirs=["/root/doc", "/root/doc/old"])
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    say = lambda: rig.label(T)
    rows = lambda: [" ".join("".join(c if c >= " " else " " for c in r).split()) for r in rig.page(T)[0]]
    hits = lambda: [r for r in rows()[3:] if r]
    found = lambda n: rig.wait(lambda: say().endswith("looked at") and len(hits()) == n, 120)

    def ask(name, word, begun=True):                # both lines anew, RETURN
        rig.cell(T, 0, 10)
        rig.idle(P)
        s.type("\x7f" * 20, 4)
        s.type(name + "\t", 4)
        rig.idle(P)
        s.type("\x7f" * 20, 4)
        was = say()
        s.type(word + "\n", 4)
        s.frames(50)
        rig.wait(lambda: say() != was or not begun, 40)     # (it has begun: what stood there is the last search's)
    rig.until("umount /media/fd0", "um")    # (the files of this test are on the last disc too, and would be found there)
    rig.startx("1 0 2 1")
    rig.start("Files")
    check("Files, with a menu", rig.wait(lambda: rig.shown("Files"), 80), rig.windows)
    rig.idle("deskfile")
    rig.shot("files")
    rig.menu("Files", 0, 0)
    check("Find from it", rig.wait(lambda: rig.shown(T), 120), rig.windows)
    rig.idle(P)
    check("for its directory", rows()[2] == "In /root", rows)
    rig.brim(P, "DESKFIND")
    s.type("note\n")
    check("a part of the name, in all the directories", found(2) and sorted(hits()) == ["note.txt /root", "notes.bin /root/doc/old"], lambda: (say(), rows()))
    check("how many", say() == "2 found, 7 looked at", say)
    rig.shot("names")
    ask("", "coffee")
    check("a word in a file, large or small; not in programs", found(1) and hits() == ["note.txt /root"], lambda: (say(), rows()))
    ask("", "threshold of")
    check("one that lies across two pieces of a file", found(1) and hits() == ["big /root/doc/old"], lambda: (say(), rows()))
    ask("*.?d", "")
    check("a pattern", found(1) and hits() == ["letter.md /root/doc"], lambda: (say(), rows()))
    ask("note", "milk")
    check("a name and a word", found(1) and hits() == ["note.txt /root"], lambda: (say(), rows()))
    ask("doc", "")
    check("a directory's name", found(1) and hits() == ["doc/ /root"], lambda: (say(), rows()))
    ask("nothing like it", "")
    check("nothing: said, and the line is there to be written again", rig.wait(lambda: say().startswith("0 found"), 60), lambda: (say(), rows()))
    ask("note.", "")
    found(1)
    s.type("\n")
    check("RETURN opens it", rig.wait(lambda: rig.shown("note.txt") or rig.shown("Notepad"), 120), rig.windows)
    rig.shot("opens")
    rig.close(next(t for _, t, _ in rig.windows() if "ote" in t))
    rig.wait(lambda: not rig.data("desknote"), 60)
    rig.menu(T, 0, 2)
    rig.idle(P)
    check("the menu: everywhere", rows()[2] == "In /", rows)
    ask("", "no such words", False)     # (inside the files: that takes its time)
    rig.wait(lambda: say().startswith("In /"), 100)
    busy = say()
    rig.push(T, "Stop")
    check("where it is while it looks; Stop", busy.startswith("In /") and rig.wait(lambda: say().endswith("stopped"), 60), lambda: (busy, say()))
    n = len(hits())
    ask("e", "")
    check("more than the list holds: it says so, and the list scrolls", rig.wait(lambda: say().endswith(("too many", "looked at")), 400), lambda: (say(), rows()))
    print("      ", say())
    first = hits()[0]
    for _ in range(14):
        rig.press(DOWN) if hasattr(rig, "press") else s.type("\x1b[B") if False else None
    c = [c for c in rig.controls(T) if c[0] == 7] or [c for c in rig.controls(T) if c[0] == 6]
    w = rig.win(T)
    rig.click((w[0] + c[0][2]) * rig.col() + 4, rig.top(T) + c[0][3] + c[0][5] - 3, 100)
    check("the scroll bar", hits()[0] != first, lambda: (first, rows(), rig.controls(T)))
    ask("passwd", "root:")
    check("the system's files too, not /proc", rig.wait(lambda: say().endswith("looked at"), 600) and "passwd /etc" in hits() and not any("/proc" in h for h in hits()), lambda: (say(), rows()))
    left = rig.margin(P, "DESKFIND", 41)
    check("its stack never came near its data: %d bytes untouched" % left, left > 150)
    ask("", "threshold of")
    rig.wait(lambda: hits() == ["big /root/doc/old"] and say().endswith("looked at"), 1200)
    rig.push(T, "Folder")
    check("Folder: where it is, in Files", rig.wait(lambda: any(b"/root/doc/old\0" in e for _, t, e in rig.windows() if t == "Files"), 120), lambda: (say(), rows()))
    rig.shot("folder")
    rig.shell("kill %d" % rig.running(P)[0][0], 100)
    check("ended", rig.wait(lambda: not rig.data(P), 60))
    return done("deskfind")


if __name__ == "__main__":
    sys.exit(main())
