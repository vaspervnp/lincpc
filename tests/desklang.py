#!/usr/bin/env python3
"""The desktop's words in Greek (plan item 248): the list, the desktop's look at it, and its windows.

    python3 tests/desklang.py           (make test-desklang; the 1MB emulator)
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
from deskrig import Desk
import mklang
BUILD = os.path.join(ROOT, "build", "desklang")
BACK = {128 + v: k for k, v in sorted(mklang.GREEK.items(), key=lambda x: x[0] in "ΆΈΉΊΌΎΏΪΫϊϋΐΰ", reverse=True)}
gr = lambda s: "".join(BACK.get(ord(c), c) for c in s)
bare = lambda s: s.translate(str.maketrans("ΆΈΉΊΌΎΏϊϋΐΰ", "ΑΕΗΙΟΥΩιυιυ"))

PC = r"""
#include <cstdio>
#include <cstring>
char dict[16384]; int g_dict = 1;
#define memsum msum
static int msum(const char *s, int n) { unsigned v = 0; while (n-- > 0) v = (v * 33 + (*s++ & 255)) & 0xFFFF; return (short)v; }
static void dget(int at, char *to, int n) { memset(to, 0, n); for (int i = 0; i < n && at - 0x4000 + i < 16384; i++) to[i] = dict[at - 0x4000 + i]; }
static void scpy(char *to, const char *s, int n) { int i = 0; while (s[i] && i < n - 1) { to[i] = s[i]; i++; } to[i] = 0; }
%s
int main(int c, char **v)
{
    FILE *f = fopen(v[1], "rb"); fread(dict, 1, sizeof dict, f);
    char b[300];
    while (fgets(b, 200, stdin)) {
        b[strcspn(b, "\n")] = 0;
        int size = b[0] == 'M' || strchr(b, '|') ? 61 : 34;
        if (b[0] == 'M') tr_menu(b + 1, size); else tr(b + 1, size);
        puts(b + 1);
    }
}
"""


def on_pc():
    src = open(os.path.join(ROOT, "sdk", "desk", "desk.cpp")).read()
    part = src[src.index("int word(char *s, int size)"):src.index("// text in the 4x8 font, in the pens of pens()")]
    part = part.replace("dget(0x4004 + (h & 255) * 2, (char *)&at, 2);", "{ char x[2]; dget(0x4004 + (h & 255) * 2, x, 2); at = (x[0] & 255) | (x[1] & 255) << 8; }")
    open(BUILD + "/pc.cpp", "w").write(PC % part)
    r = subprocess.run(["g++", "-funsigned-char", "-g", "-fsanitize=address,undefined", "-w", "-o", BUILD + "/pc", BUILD + "/pc.cpp"], capture_output=True, text=True)
    if not check("its look at the list builds on the PC", r.returncode == 0, r.stderr[:2000]):
        return
    have = mklang.words(os.path.join(ROOT, "sdk", "desk", "lang", "el.txt"))

    def ask(lines):
        r = subprocess.run([BUILD + "/pc", os.path.join(ROOT, "build", "desk", "el")], input="\n".join(lines).encode("latin-1") + b"\n", capture_output=True)
        check("no word from the sanitizers", False, r.stderr.decode()[:1500]) if r.stderr else None
        return [gr(l.decode("latin-1")) for l in r.stdout.split(b"\n")[:-1]]
    nums = iter(range(7, 10 ** 6))
    asked, want = [], []
    for en, el in have.items():
        n = [] if "C#" in en else [str(next(nums) % 1000) for _ in range(en.count("#"))]
        it, jt = iter(n), iter(n)
        asked.append("T" + re.sub("#", lambda m: next(it, "#"), en))
        want.append(bare(re.sub("#", lambda m: next(jt, "#"), el))[:33 if "|" not in en else 60])
    got = ask(asked)
    wrong = [(a, g, w) for a, g, w in zip(asked, got, want) if bare(g) != w]
    check("each of %d words, numbers in their places" % len(have), len(got) == len(asked) and not wrong, wrong[:5])
    same = ["T/root/letter.txt", "TSomething else", "TOpe", "TOpens", "Tx", "T12", "TReadme: of mine", "T" + "long " * 20, "T: ", "T - "]
    check("what is not in the list stays as it is", ask(same) == [x[1:] for x in same], ask(same))
    check("half a title; a menu, each of its words", ask(["TPaint - a.scr", "TWindows: Blue", "MFile|New|Open|Save|Save as|Print|Quit", "MFile|Mine|Open"]) ==
          ["Ζωγραφική - a.scr", "Παράθυρα: Μπλε", "Αρχείο|Νέο|Ανοιξε|Σώσε|Αποθήκευση ως|Τύπωσε|Εξοδος", "Αρχείο|Mine|Ανοιξε"], ask(["TPaint - a.scr", "TWindows: Blue", "MFile|New|Open|Save|Save as|Print|Quit"]))
    import random
    rnd, n = random.Random(8), 0
    junk = ["T" + "".join(rnd.choice("abcdefghijklmnopqrstuvwxyz .-") for _ in range(rnd.randrange(2, 30))) for _ in range(20000)]
    got = ask(junk)
    n = sum(a[1:] != b and a[1:].strip() not in have for a, b in zip(junk, got))
    check("20000 random texts: none is taken for another (%d)" % n, n == 0, [(a, b) for a, b in zip(junk, got) if a[1:] != b][:5])


def main():
    os.makedirs(BUILD, exist_ok=True)
    r = subprocess.run([sys.executable, "tools/mklang.py", "--check", "sdk/desk/lang/el.txt"], cwd=ROOT, capture_output=True, text=True)
    check("every word fits its place", "letters, " not in r.stdout and "is too long: " not in r.stdout, [l for l in r.stdout.splitlines() if "letters, " in l or "is too long: " in l])
    on_pc()
    D = "build/desk/"
    apps = [("sdk/desk/apps/files", "files"), ("sdk/desk/apps/settings", "settings"), ("sdk/desk/apps/notepad", "notepad"), ("sdk/desk/find.app", "find")]
    rig = Desk("lang", [(D + "DESKFILE", "/usr/bin/deskfiles"), (D + "DESKSET", "/usr/bin/desksettings"), (D + "DESKNOTE", "/usr/bin/desknote"), (D + "DESKFIND", "/usr/bin/deskfind"),
                        (D + "el", "/usr/share/desk/lang/el")], apps=apps, shots=BUILD + "/shot", dirs=["/usr/share/desk/lang"])
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    words = mklang.words(os.path.join(ROOT, "sdk", "desk", "lang", "el.txt"))
    coded = lambda t: "".join(chr(c) for c in mklang.coded(words.get(t, t)))
    rig.startx("1 0 2 1", "lang el")
    rig.apps = sorted(coded(a) for a in rig.apps)       # (in the order of their Greek names)
    check("the desktop in Greek starts", rig.desk("g_dict") & 255, lambda: rig.desk("g_dict"))

    def opened(name, prog):
        t = coded(name)
        rig.start(t)
        ok = rig.wait(lambda: rig.shown(t), 100)
        rig.idle(prog)
        rig.shot(prog)
        return ok and t
    texts = lambda t: [gr(c[7]) for c in rig.controls(t) if c[0] in (1, 2)]
    t = opened("Files", "deskfile")
    check("Files: its title, its buttons", t and texts(t)[1:7] == ["Πάνω", "Αρχή", "Ανοιξε", "Zip", "Σβήσε", "Κάδος"], lambda: (rig.windows(), texts(t)))
    check("  a path stays, a number has its word", texts(t)[0] == "/root" and re.fullmatch(r"\d+ στοιχεί[αο]", texts(t)[-1]), lambda: texts(t))
    rig.push(t, coded("Bin"))
    rig.idle("deskfile")
    check("  its bin", texts(t)[3] == "Φέρ' το" and texts(t)[0] == "Ό,τι σβήστηκε".replace("Ό", "Ο"), lambda: texts(t))
    rig.menu(t, 0, 0) if False else None
    rig.close(t)
    t = opened("Settings", "deskset")
    check("Settings: two halves of a text", t and "Παράθυρα: Παστέλ κίτρινο" in texts(t) and "Επιφάνεια 1: Mode 1, 80 στήλες" in texts(t), lambda: texts(t))
    rig.menu(t, 0, 0)
    rig.idle("deskset")
    check("  another language, from its menu", "Αγγλικά" in texts(t), lambda: texts(t))
    rig.push(t, coded("Save"))
    rig.idle("deskset")
    check("  saved: it says that it is for the next start", "Σώθηκε: ξανά startx" in texts(t), lambda: texts(t))
    check("  and is in the file", "lang" not in " ".join(rig.shell("cat /root/.deskrc", 100)))
    rig.close(t)
    t = opened("Notepad", "desknote")
    import keep
    p = keep.bank_ptr(s, rig.desk("g_tbank") & 255)
    k = [x for x, w in enumerate(bytes(s.cpc.read_ram(rig.data("desk") + rig.dsyms["g_win"] + 512 * i, 44)) for i in range(12)) if w[0] and w[18:44].split(b"\0")[0].decode("latin-1") == t]
    menu = gr(bytes(p[k[0] * 256:k[0] * 256 + 64]).split(b"\0")[0].decode("latin-1")) if k else ""
    check("Notepad: its menus", menu == "Αρχείο|Νέο|Ανοιξε|Σώσε|Αποθήκευση ως|Τύπωσε|Εξοδος", menu)
    menu = gr(bytes(p[k[0] * 256 + 64:k[0] * 256 + 128]).split(b"\0")[0].decode("latin-1")) if k else ""
    check("  one that is in the list as a whole", menu == "Αλλαγή|Αποκοπή|Αντιγραφή|Επικόλληση|Ολα|Η λέξη|Η γραμμή", menu)
    c, w = rig.col(), rig.win(t)
    rig.click((w[0] + 2) * c, w[1] + 14, 60)
    rig.shot("menu")
    return done("desklang")


if __name__ == "__main__":
    sys.exit(main())
