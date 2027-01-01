#!/usr/bin/env python3
"""The designer of windows for SuperBASIC (plan item 249): sdk/desk/sbform.cpp, and the editor's Run, Window.

    python3 tests/sbform.py             (make test-sbform; the 1MB emulator)

On the PC, with the sanitizers: windows made at random by its own functions, the lines it writes looked at by sb -c and
read back; lines of every kind that it must not understand. On the emulator: a window drawn with the mouse from the editor,
its lines in the program, the window again from them, and the program run.
"""
import os, random, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tools"))
from rig1984 import check, done
BUILD = os.path.join(ROOT, "build", "sbform")

STUB = r"""
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unistd.h>
#include <fcntl.h>
struct DeskEvent { int kind, win, ctl, key, col; char text[60]; };
enum { EV_NONE, EV_CLICK, EV_CLOSE, EV_KEY, EV_QUIT, EV_ENTER, EV_SELECT, EV_MENU, EV_GRID, EV_SCROLL, EV_SIZE, EV_DRAG, EV_UP, EV_MODE, EV_STORE, EV_RIGHT };
static char said[200];
static void ctl_text(int, int c, const char *s) { if (strlen(s) > (c == 99 ? 31 : 32)) { fprintf(stderr, "too long: %s\n", s); abort(); } if (c == 99) strcpy(said, s); }
static int nop(...) { return 1; }
#define ctl_place nop
#define canvas_view nop
#define grid_put nop
#define grid_mark nop
#define win_keys nop
static char desk_msg[64];
#define desk_sys nop
#define desk_join nop
#define desk_close nop
#define win_new nop
#define win_adapt nop
#define win_menu nop
#define win_show nop
#define win_close nop
#define ctl_grid nop
#define ctl_label nop
#define ctl_field nop
#define ctl_button nop
static void itoa(int v, char *t) { sprintf(t, "%d", v); }
static int px_cs = 2, px_mode = 1, px_w = 256, px_h = 138, px_ctl, px_quit, px_new = -1;
static const char px_quarter[8] = {0};
#define pix_mix nop
#define pix_ink nop
#define pix_open nop
#define pix_mode nop
#define pix_event nop
#define pix_x(e) 0
static void pix_show() {}
static void pix_rect(int x0, int y0, int x1, int y1, int t) {}
static void pix_frame(int x0, int y0, int x1, int y1, int t) {}
static void pix_bits(int x, int y, const char *p, int n, int step, int sx, int sy, int t) { volatile char c; for (int i = 0; i < n; i++) c = p[i * step]; }
"""
MAIN = r"""
int main(int argc, char **argv)
{
    char l[400];
    strcpy(g_keep, KEEP);
    g_say = 99;
    blank();
    while (fgets(l, 400, stdin)) {
        l[strcspn(l, "\n")] = 0;
        int a = 0, b = 0, c = 0;
        sscanf(l + 1, "%d %d %d", &a, &b, &c);
        said[0] = 0;
        if (*l == 'P') put_in(a, b, c);
        else if (*l == 'S') choose(a <= g_n ? a : 0, 0);
        else if (*l == 'M') choose(a && a <= g_m ? NC + a : 0, 0);
        else if (*l == 'N') named(l + 1);
        else if (*l == 'T') texted(l + 1);
        else if (*l == 'K') nudge(a, b, c);
        else if (*l == 'D') take_away();
        else if (*l == 'B') { g_tool = a; below(); }
        else if (*l == 'C') down(a, b);
        else if (*l == 'G') { if (g_hold) drag(a, b); }
        else if (*l == 'U') up();
        else if (*l == 'L') g_loop = a;
        else if (*l == 'W') printf("%d\n", write_out());
        else if (*l == 'R') { int r = read_in(); printf("%d %d %d\n", r, g_n, g_m); }
        else if (*l == 'Q') { Thing *t = g_t + g_sel; printf("%d|%d|%d|%d|%d|%d|%s|%s|%s\n", g_sel, t->kind, t->x, t->y, t->w, t->h, t->name, t->text, said); }
        fflush(stdout);
    }
}
"""


def on_pc():
    os.makedirs(BUILD + "/inc", exist_ok=True)
    for n in ("desk.h", "deskdraw.h", "pix.h"):
        open(BUILD + "/inc/" + n, "w").write(STUB if n == "desk.h" else "")
    src = open(os.path.join(ROOT, "sdk", "desk", "sbform.cpp")).read()
    clip = BUILD + "/clip"
    src = src.replace('#include "clip.h"', 'static int clip_open(int wr) { return wr ? open("%s", O_WRONLY | O_CREAT | O_TRUNC, 0600) : open("%s", O_RDONLY, 0); }' % (clip, clip))
    src = src.replace('"/usr/share/sb/help.txt"', '"%s/build/sb/help.txt"' % ROOT).replace("int main(int argc", "int form_main(int argc")
    src = src.replace('#include "pix.h"', "").replace('#include "util.h"', "char u_buf[257]; static char *u_num(char *s, int v) { sprintf(s + strlen(s), \"%d\", v); return s; }")
    src = src.replace("char g_keep[20]", "char g_keep[200]")
    open(BUILD + "/pc.cpp", "w").write('#define KEEP "%s/keep"\n' % BUILD + src + MAIN)
    r = subprocess.run(["g++", "-funsigned-char", "-g", "-fpermissive", "-fsanitize=address,undefined", "-w", "-I", BUILD + "/inc", "-I", ROOT + "/build/desk",
                        "-o", BUILD + "/pc", BUILD + "/pc.cpp"], capture_output=True, text=True)
    sb = BUILD + "/sbpc"
    r2 = subprocess.run(["g++", "-DPC", "-funsigned-char", "-fpermissive", "-w", "-o", sb, os.path.join(ROOT, "sdk", "sb", "sb.cpp")], capture_output=True, text=True)
    if not check("the designer and sb build on the PC", r.returncode == 0 and r2.returncode == 0, (r.stderr + r2.stderr)[:2500]):
        return

    def run(cmds):
        r = subprocess.run([BUILD + "/pc"], input="\n".join(cmds) + "\n", capture_output=True, text=True)
        if r.returncode or r.stderr:
            check("no word from the sanitizers", False, (r.returncode, r.stderr[:1500], cmds[-12:]))
        return r.stdout.splitlines()
    got = lambda: open(clip).read()

    def good(text):                     # sb -c finds no mistake in it
        open(BUILD + "/t.sb", "w").write(text)
        r = subprocess.run([sb, "-c", BUILD + "/t.sb"], capture_output=True, text=True)
        return " in line " not in r.stdout + r.stderr, r.stdout + r.stderr
    run(["TGreeting", "P1 2 4", "TYour name:", "P3 13 2", "T", "P2 2 18", "TGreet", "Nok", "P6 0 0", "TFile|Open|Quit", "P4 20 30", "P5 2 50", "W"])
    want = '''w = window("Greeting", 22, 45, 36, 80)
wmenu w, "File|Open|Quit"
wlabel(w, 2, 4, "Your name:")
f1 = wfield(w, 13, 2, 16, "")
ok = wbutton(w, 2, 18, 10, "Greet")
l1 = wlist(w, 19, 30, 16, 4)
g1 = wgrid(w, 2, 37, 20, 6)
repeat
  e = event(-1)
  if e = EV_CLICK and evctl = ok then print "Greet"
  if e = EV_ENTER and evctl = f1 then print evtext$
  if e = EV_SELECT and evctl = l1 then print evkey
  if e = EV_GRID and evctl = g1 then print evkey; evcol
  if e = EV_MENU then print evctl; evkey
until e = EV_CLOSE
wclose w
'''
    key = lambda t: sorted(t.splitlines())
    check("its lines", key(got()) == key(want), got())
    check("  sb reads them", good(got())[0], good(got()))
    first = got()
    # the same read back; what is not understood stays, in its place
    lines = ["' my program", "n = 3", '    w = window("Hi", 20, 40, 30, 46)', '    wlabel(w, 2, 4, "A")', "    ' a remark", "    b = wbutton(w, n + 1, 18, 8, \"Sum\")",
             '    c = wbutton(W,2,30,8,"Plain")', '    d = wbutton(w, 2, 30, 8, "More") : e = 2', '    wlabel(v, 2, 4, "Another\'s")', '    wtext w, c, "x"', "    print n"]
    open(clip, "w").write("\n".join(lines))
    out = run(["R", "S1", "K3 0 0", "W"])
    new = ["' my program", "n = 3", '    w = window("Hi", 20, 40, 30, 46)', '    wlabel(w, 5, 4, "A")', '    c = wbutton(w, 2, 30, 8, "Plain")', "    ' a remark",
           "    b = wbutton(w, n + 1, 18, 8, \"Sum\")"] + lines[7:]
    check("lines read back: what it does not understand is kept", out == ["1 2 0", "0"] and got() == "\n".join(new) + "\n", (out, got()))
    bad = ["w = window(t$, 1, 2, 30, 40)", 'w = window("a", 1, 2, 30)', 'w = window("a", 1, 2, 30, 400)', 'window("a", 1, 2, 30, 40)', "print 3", "", 'w = window("a, 1, 2, 30, 40)',
           'w = window("a", 1, 2, 30, 40', "x" * 1000, 'wlabel(w, 1, 2, "x")', "w=window(" + '"' + "q" * 90 + '", 1, 2, 30, 40)']
    wrong = []
    for b in bad:
        open(clip, "w").write(b)
        if run(["R"]) != ["0 0 0"]:
            wrong.append(b)
    check("lines with no window in them", not wrong, wrong)
    # names
    says = [(n, run(["P2 2 2", "P2 2 20", "N" + n, "Q"])[0].split("|")) for n in ("ok", "b1", "B1", "print", "wbutton", "2x", "a b", "", "x" * 12, "x" * 11, "window")]
    check("names: another's, words of the language, what is no name", [n for n, q in says if q[6] == n] == ["ok", "x" * 11], says)
    # the mouse
    q = run(["P2 2 2", "Q", "C%d %d" % (1 + 4, 12 + 4), "G20 50", "U", "Q", "C%d %d" % (1 + 17 + 9, 12 + 36 + 9), "G40 90", "U", "Q", "C36 88", "G50 130", "U", "S0", "Q"])
    q = [x.split("|") for x in q]
    check("the mouse: moved, and sized by its corner; the window too", q[0][2:6] == ["2", "2", "10", "1"] and q[1][2:5] == ["17", "36", "10"] and int(q[2][4]) > 10 and q[2][3] == "36", q)
    rnd = random.Random(249)
    trouble, longest = [], 0
    for n in range(400):
        c = []
        for _ in range(rnd.randrange(5, 60)):
            c.append(rnd.choice([
                lambda: "P%d %d %d" % (rnd.randrange(1, 7), rnd.randrange(-3, 80), rnd.randrange(0, 200)), lambda: "P%d %d %d" % (rnd.randrange(1, 7), rnd.randrange(30), rnd.randrange(80)),
                lambda: "S%d" % rnd.randrange(12), lambda: "M%d" % rnd.randrange(6), lambda: "N" + "".join(rnd.choice("abcXYZ_019 $") for _ in range(rnd.randrange(14))),
                lambda: "T" + "".join(rnd.choice('abc DEF|"\'12,()') for _ in range(rnd.randrange(33))), lambda: "K%d %d %d" % (rnd.randrange(-2, 3), rnd.randrange(-2, 3), rnd.randrange(2)),
                lambda: "D", lambda: "B%d" % rnd.randrange(1, 7), lambda: "C%d %d" % (rnd.randrange(64), rnd.randrange(138)), lambda: "G%d %d" % (rnd.randrange(70), rnd.randrange(150)),
                lambda: "U"])())
        out = run(c + ["U", "W"])
        a = got()
        ok, why = good(a)
        run(["R", "L0", "W"])
        b = got()
        top = a.split("\nrepeat\n")[0] + "\n"
        rest = a[len(top):]
        longest = max(longest, max(len(l) for l in a.splitlines()))
        if not ok or b != a:
            trouble.append((n, why, a, b))
    check("400 windows made at random: sb finds no mistake, and they come back the same (the longest line: %d)" % longest, not trouble, trouble[:1])


def main():
    os.makedirs(BUILD, exist_ok=True)
    on_pc()
    if "pc" in sys.argv[1:]:
        return done("sbform")
    from deskrig import Desk
    from cpctest import K_UP, K_DOWN, K_RIGHT
    D = "build/desk/"
    open(BUILD + "/t.sb", "w").write("' a program\nx = 1\n")
    app = BUILD + "/sb.app"
    open(app, "w").write(open(ROOT + "/sdk/desk/sbedit.app").read().replace("/usr/bin/desksb\n", "/usr/bin/desksb /root/t.sb\n"))
    rig = Desk("sbform", [(D + "DESKSB", "/usr/bin/desksb"), (D + "DESKFORM", "/usr/bin/deskform"), (D + "DESKTERM", "/usr/bin/deskterm"), ("build/sb/SB", "/usr/bin/sb"),
                          ("build/sb/help.txt", "/usr/share/sb/help.txt"), (BUILD + "/t.sb", "/root/t.sb")],
               apps=[(app, "superbasic"), ("sdk/desk/sbform.app", "sbform")], shots=BUILD + "/shot", dirs=["/usr/share/sb"])
    check("everything is in its place", not rig.failed, rig.failed)
    s = rig.s
    E, F = "SuperBASIC", "Window designer"
    rig.startx()
    rig.start(E)
    rig.wait(lambda: rig.shown(E), 100)
    rig.idle("desksb")
    rig.brim("desksb", "DESKSB")

    def there(prog, f):                 # its memory is in its place (the editor's, the designer's and the desktop's lie over each other)
        for k in range(400):
            if rig.here(prog, f):
                return True
            if k % 100 == 0:
                s.ctrl('w') if prog == 'desksb' else s.press(27)     # (a key that changes nothing: help, no tool)
            s.frames(1)
        return False
    text = lambda: there("desksb", "DESKSB") and bytes(rig.var("desksb", "DESKSB", "g_text", rig.var("desksb", "DESKSB", "g_len"))).decode()
    say = lambda: rig.controls(F)[6][7]
    things = lambda: there("deskform", "DESKFORM") and [(t[0], t[1], t[2], t[3], t[4], t[5:17].split(b"\0")[0].decode(), t[17:].split(b"\0")[0].decode())
                      for t in (rig.var("deskform", "DESKFORM", "g_t", 79 * 15)[79 * k:79 * k + 79] for k in range(15)) if t[0]]
    check("the editor has the program", text() == "' a program\nx = 1\n", text())
    s.press(K_DOWN)
    s.press(K_DOWN)
    rig.idle("desksb")

    def design():
        rig.menu(E, 2, 3)
        ok = rig.wait(lambda: rig.shown(F), 160)
        rig.idle("deskform")
        return ok
    check("Run, Window: the designer", design(), lambda: rig.windows())
    rig.brim("deskform", "DESKFORM")
    rig.shot("new")
    pic = lambda: [c for c in rig.controls(F) if c[0] not in (1, 2, 3, 5)][0]

    def spot(x, y):                     # a column and a line of the picture, in the pointer's pixels
        c, w = pic(), rig.win(F)
        return (w[0] + c[2] + x) * 4 + 2, rig.top(F) + c[3] + y

    def put(row, x, y, what):           # a tool, a place, its text
        rig.cell(F, row * 2, 3)
        rig.click(*spot(x, y))
        rig.idle("deskform")
        if what is not None:
            s.type(what + "\n", 5)
            rig.idle("deskform")
    put(1, 4, 16, "Your name:")
    put(3, 17, 14, "")
    put(2, 4, 40, "Greet")
    check("a label, a field, a button, put in with the mouse", [(t[0], t[6]) for t in things()] == [(7, "My window"), (1, "Your name:"), (3, ""), (2, "Greet")], things())
    rig.shot("three")
    b = things()[3]
    rig.point(*spot(1 + b[1] + 3, 12 + b[2] + 5))       # dragged
    rig.button(1)
    rig.point(*spot(1 + b[1] + 3 + 10, 12 + b[2] + 5 + 20))
    rig.shot("drag")
    rig.button(0)
    rig.idle("deskform")
    a = things()[3]
    check("the button dragged", (a[1] - b[1], a[2] - b[2]) == (10, 20), (b, a))
    s.press(K_RIGHT)
    rig.idle("deskform")
    check("  and by a key", things()[3][1] == a[1] + 1, things()[3])
    w = things()[0]
    rig.point(*spot(1 + w[3] - 1, 12 + w[4] - 2))
    rig.button(1)
    rig.point(*spot(1 + w[3] + 7, 12 + w[4] + 18))
    rig.button(0)
    rig.idle("deskform")
    n = things()[0]
    check("the window sized by its corner", (n[3] - w[3], abs(n[4] - w[4] - 20) < 3) == (8, True), (w, n))
    rig.shot("done")
    left = rig.margin("deskform", "DESKFORM", 32)
    check("the designer's stack has never come to its data (%d bytes)" % left, left > 300)
    rig.push(F, "Done")
    check("Done: it closes, the lines are in the program", rig.wait(lambda: not rig.raw(F) and "wbutton" in text(), 160), lambda: (rig.windows(), text()))
    t = text()
    check("  where the cursor was", t.startswith("' a program\nx = 1\nw = window(") and t.rstrip().endswith("wclose w"), t)
    rig.shot("lines")
    # the cursor is at the end: up to one of the window's lines, and again
    for _ in range(9):
        s.press(K_UP)
    rig.idle("desksb")
    check("again, from a line of the window", design(), lambda: rig.windows())
    check("  it has the same things", [(x[0], x[6]) for x in things()] == [(7, "My window"), (1, "Your name:"), (3, ""), (2, "Greet")] and things()[3][1] == a[1] + 1, things())
    put(4, 4, 60, "")
    rig.push(F, "Done")
    rig.wait(lambda: not rig.raw(F) and "wlist" in text(), 160)
    t2 = text()
    check("  a list more, in its place; the rest as it was", "l1 = wlist(w, 3," in t2 and re.sub(r"l1 = wlist.*\n", "", t2) == t, t2)
    left = rig.margin("desksb", "DESKSB", 41)
    check("the editor's stack has never come to its data (%d bytes)" % left, left > 60)
    # the program runs
    rig.menu(E, 2, 0)
    check("Run: the window is there", rig.wait(lambda: rig.shown("My window"), 400), lambda: rig.windows())
    rig.s.frames(300)
    rig.shot("run")
    got = [(c[0], c[2], c[3], c[4], c[7]) for c in rig.controls("My window")]
    check("  with its things where they were drawn", [g[4] for g in got] == ["Your name:", "", "Greet", ""] and got[2][1:3] == (a[1] + 1, a[2]), got)
    rig.close("My window")
    rig.wait(lambda: not rig.raw("My window"), 100)
    # alone, from the start menu
    for st, t, _ in rig.windows():
        if st == 3:
            rig.close(t, 200)
    rig.start(F)
    rig.wait(lambda: rig.shown(F), 100)
    rig.idle("deskform")
    rig.push(F, "Copy")
    rig.idle("deskform")
    check("alone: Copy, and it stays", rig.raw(F) and say() == "Copied: CTRL+V in the editor", lambda: rig.controls(F))
    check("  the clipboard", "wclose w" in " ".join(rig.shell("cat /tmp/.clip0", 300)))
    return done("sbform")


if __name__ == "__main__":
    sys.exit(main())
