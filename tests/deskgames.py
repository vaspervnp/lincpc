#!/usr/bin/env python3
"""Test the desktop's games that are drawn in pixels: Solitaire and Mines (plan item 202).

    python3 tests/deskgames.py [SHOTS]  (or: make test-deskgames; the 1MB emulator)

Each is played with the mouse, and after every move what the program has in its memory is compared
with what the rules, written down here once more, say it must be: the cards of every pile, the
squares that are open. In Solitaire a few dozen legal moves by dragging and by two clicks, moves that
are not legal, the stock one and three cards at a time, everything taken back again, a game won. In
Mines the first square, fields that open, flags with the right button and with the left, the squares
around a number, a mine, a game won and its time. Both in the three modes of the screen, and taken
to a desktop of another mode in the middle of a game.
"""
import os, random, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deskrig
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def box(rig, title, x, y, right=False, settle=30):
    """a click on pixel x, y (Mode 1's, whatever the mode) of the window's picture"""
    c = [c for c in rig.controls(title) if c[0] == 8][0]
    w = rig.win(title)
    rig.point((w[0] + c[2]) * rig.col() + x, rig.top(title) + c[3] + y)
    if right:
        rig.mouse(0, 0, 2)
        rig.s.frames(6)
        rig.mouse(0, 0, 0)
    else:
        rig.button(1)
        rig.button(0)
    rig.s.frames(settle)


# ---------------------------------------------------------------- Solitaire
STOCK, WASTE, SUITS, COLS = 0, 1, 2, 6


class Cards:
    def __init__(self, rig):
        self.rig = rig
        self.read()

    def read(self):
        v = lambda n, k: self.rig.var("desksol", "DESKSOL", n, k)
        n, h, p = v("g_n", 26), v("g_hid", 26), v("g_p", 13 * 52)
        self.n = [n[k * 2] for k in range(13)]
        self.hid = [h[k * 2] for k in range(13)]
        self.p = [list(p[k * 52:k * 52 + self.n[k]]) for k in range(13)]
        return self

    def state(self):
        return [list(q) for q in self.p], list(self.hid)

    def goes(self, c, to):
        q = self.p[to]
        if to >= COLS:
            return c % 13 == 12 if not q else (q[-1] // 13 & 1) != (c // 13 & 1) and q[-1] % 13 == c % 13 + 1
        return to >= SUITS and c // 13 == to - SUITS and c % 13 == len(q)

    def moves(self):
        out = []
        for f in [WASTE] + list(range(COLS, 13)):
            q = self.p[f]
            for k in range(self.hid[f] if f >= COLS else len(q) - 1, len(q)):
                if k < 0:
                    continue
                for t in range(SUITS, 13):
                    if t != f and (t >= COLS or k == len(q) - 1) and self.goes(q[k], t):
                        if t >= COLS and k == 0 and f >= COLS and not self.p[t]:
                            continue        # (a king from an empty column to another: nothing)
                        out.append((f, k, t))
        return out

    def do(self, f, k, t):
        self.p[t] += self.p[f][k:]
        del self.p[f][k:]
        if f >= COLS and self.p[f] and self.hid[f] == len(self.p[f]):
            self.hid[f] -= 1

    def at(self, p, k, three=False):    # the middle of what shows of card k of pile p, in Mode 1's pixels
        m0 = self.rig.s.cpc.mode == 0
        w, gap = (40, 2) if m0 else (40, 4)
        x = gap + (p if p < 2 else p + 1 if p < COLS else p - COLS) * (w + gap)
        if p < COLS:
            fan = max(0, k - max(0, len(self.p[p]) - 3)) * 16 if three and p == WASTE else 0
            return x + fan + 7, 15
        up = len(self.p[p]) - self.hid[p] - 1
        room = 160 - 40 - 34 - self.hid[p] * 3 - 1
        step = room // up if up > 0 and up * 9 > room else 9
        y = 40 + (k * 3 if k < self.hid[p] else self.hid[p] * 3 + (k - self.hid[p]) * step)
        return x + 20, y + 3


def solitaire(rig, T="Solitaire"):
    s = rig.s
    check("Solitaire from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle("desksol")
    g = Cards(rig)
    check("the deal: 52 cards, each once; 1 to 7 in the columns, one of each face up, 24 in the stock",
          sorted(sum(g.p, [])) == list(range(52)) and [len(q) for q in g.p] == [24, 0, 0, 0, 0, 0] + list(range(1, 8))
          and g.hid[COLS:] == list(range(7)), g.state)
    rig.shot("sol1")
    first, log, r, wrong = g.state(), [], random.Random(3), []

    def same(what):
        rig.idle("desksol")
        want, got = g.state(), Cards(rig).state()
        if want != got:
            wrong.append((what, want, got))
        return want == got

    def deal(three=1):
        box(rig, T, *g.at(STOCK, 0))
        log.append(g.state())
        if g.p[STOCK]:
            for _ in range(min(three, len(g.p[STOCK]))):
                g.p[WASTE].append(g.p[STOCK].pop())
        else:
            g.p[STOCK] = g.p[WASTE][::-1]
            g.p[WASTE] = []

    def play(f, k, t, how):
        a, b = g.at(f, k), g.at(t, max(0, len(g.p[t]) - 1))
        if how == 0:                    # taken there with the button held
            c = [c for c in rig.controls(T) if c[0] == 8][0]
            w = rig.win(T)
            ox, oy = (w[0] + c[2]) * rig.col(), rig.top(T) + c[3]
            rig.point(ox + a[0], oy + a[1])
            rig.button(1)
            rig.point(ox + (a[0] + b[0]) // 2, oy + (a[1] + b[1]) // 2)
            rig.point(ox + b[0], oy + b[1])
            rig.button(0)
            s.frames(30)
        elif how == 1:                  # a click on it, and one where it goes
            box(rig, T, *a)
            box(rig, T, *b)
        else:                           # two clicks on it: to its suit
            box(rig, T, *a)
            box(rig, T, *a)

    n = [0, 0, 0]
    for turn in range(60):
        m = g.moves()
        m = [v for v in m if v[2] < COLS] or m
        if not m or (r.random() < .25 and len(g.p[STOCK]) + len(g.p[WASTE])):
            if not g.p[STOCK] and not g.p[WASTE]:
                break
            deal()
            what = "the stock"
        else:
            f, k, t = r.choice(m)
            how = r.choice([0, 1]) if t >= COLS else r.choice([0, 1, 2])
            play(f, k, t, how)
            log.append(g.state())
            g.do(f, k, t)
            n[how] += 1
            what = (f, k, t, how)
        if not same(what):
            break
    check("%d moves: %d cards taken along, %d by two clicks, %d sent to their suit, and the stock" % (len(log), n[0], n[1], n[2]),
          not wrong and min(n) > 0 and len(log) > 40, lambda: wrong[:1] or (n, len(log)))
    check("the title counts them", rig.win("Solitaire - %d moves" % len(log)) is not None, lambda: [t for _, t, _ in rig.windows()])
    rig.shot("sol2")
    miss = [(f, len(g.p[f]) - 1, t) for f in range(COLS, 13) for t in range(COLS, 13) if f != t and g.p[f] and g.p[t]
            and not g.goes(g.p[f][-1], t)][:3]
    for f, k, t in miss:
        play(f, k, t, 0)
    check("a card where it does not go: it stays where it was", same("not legal") and len(miss) == 3, lambda: wrong[:1])
    for k in range(len(log)):
        s.type("u")
        g.p, g.hid = [list(q) for q in log[-1 - k][0]], list(log[-1 - k][1])
        if k % 9 == 0 and not same("undo %d" % k):
            break
    check("U, %d times: every move taken back, to the deal" % len(log), same("undo") and g.state() == first and not wrong,
          lambda: wrong[:1])
    # to a desktop of another mode, in the middle of the game
    deal()
    x, y, w = rig.win(T)[:3]
    rig.click((x + w - 5) * rig.col(), y + 4, 100)
    c = rig.col()
    rig.click((320 // c - 15 + 2 + 1) * c, 194, 300)
    rig.idle("desksol")
    check("the next desktop is in Mode 0: the game goes on there", s.cpc.mode == 0 and rig.win(T)[4] == 1 and same("mode 0"),
          lambda: (s.cpc.mode, rig.win(T), wrong[:1]))
    rig.shot("sol0")
    m = g.moves()
    if m:
        play(*m[0], 0)
        g.do(*m[0])
    check("a card taken along in Mode 0", m and same(m[:1]), lambda: (m[:1], wrong[:1]))
    x, y, w = rig.win(T)[:3]
    rig.click((x + w - 5) * rig.col(), y + 4, 100)
    c = rig.col()
    rig.click((320 // c - 15 + 4 + 1) * c, 194, 300)
    rig.idle("desksol")
    check("and in Mode 2", s.cpc.mode == 2 and rig.win(T)[4] == 2 and same("mode 2"), lambda: (s.cpc.mode, rig.win(T)))
    rig.shot("sol3")
    rig.menu(T, 0, 4)                   # three cards at a time
    rig.idle("desksol")
    g.read()
    deal(3)
    ok = same("three")
    rig.shot("three")
    m = [v for v in g.moves() if v[0] == WASTE]
    deal(3)
    check("Three cards: a new game, three of the stock at a time", ok and same("three") and len(g.p[WASTE]) == 6, lambda: wrong[-1:])
    # a game that is all but won: put in its memory, then F
    at = rig.data("desksol")
    sy = rig.syms["DESKSOL"]
    p, nn = bytearray(13 * 52), bytearray(26)
    for su in range(4):
        p[(SUITS + su) * 52:(SUITS + su) * 52 + 11] = bytes(range(su * 13, su * 13 + 11))
        nn[(SUITS + su) * 2] = 11
        p[(COLS + su) * 52:(COLS + su) * 52 + 2] = bytes([su * 13 + 12, ((su + 1) % 4) * 13 + 11])
        nn[(COLS + su) * 2] = 2
    s.cpc.write_ram(at + sy["g_p"], bytes(p))
    s.cpc.write_ram(at + sy["g_n"], bytes(nn))
    s.cpc.write_ram(at + sy["g_hid"], bytes(26))
    s.type("f")
    ok = rig.wait(lambda: [1 for st, t, e in rig.windows() if t == T and e[14] == 32], 80)
    g.read()
    check("F: all to their suits; You have won!", ok and [len(q) for q in g.p] == [0, 0, 13, 13, 13, 13] + [0] * 7, g.state)
    rig.shot("won")
    s.frames(60)
    e = next(e for st, t, e in rig.windows() if t == T and e[14] == 32)
    rig.click((e[10] + 5) * rig.col(), e[12] + 10 + 18 + 5, 100)
    rig.idle("desksol")
    g.read()
    check("Play again: a new deal", [len(q) for q in g.p] == [24, 0, 0, 0, 0, 0] + list(range(1, 8)), g.state)
    left = rig.margin("desksol", "DESKSOL", PAGES["DESKSOL"])
    check("its stack never came near its data: %d bytes untouched" % left, left > 200)
    rig.close(T, 100)
    check("closed", rig.wait(lambda: not rig.data("desksol"), 40))


# ---------------------------------------------------------------- Mines
MINE, OPEN, FLAG = 16, 32, 64


def mines(rig, T="Mines"):
    s = rig.s
    c = rig.col()
    rig.click((320 // c - 15 + 1) * c, 194, 300)        # the first desktop, in Mode 1
    check("Mines from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle("deskmine")
    field = lambda: rig.var("deskmine", "DESKMINE", "g_f", 32 * 18)
    state = lambda: rig.var("deskmine", "DESKMINE", "g_state")
    near = lambda a: [a + d for d in (-33, -32, -31, -1, 1, 31, 32, 33)]

    def spread(f, a):                   # what a click on a opens, as the rules say
        f, todo = bytearray(f), [a]
        while todo:
            a = todo.pop()
            if f[a] & (OPEN | FLAG):
                continue
            f[a] |= OPEN
            if not f[a] & 15:
                todo += near(a)
        return f

    def go(a, right=False):
        x, y = a % 32 - 1, a // 32 - 1
        box(rig, T, x * 8 + 4, y * 8 + 4, right)
        for _ in range(40):
            if rig.idle("deskmine", n=60):
                break

    def level(w, h, n, name):
        f = field()
        inside = [a for a in range(32 * 18) if 1 <= a % 32 <= w and 1 <= a // 32 <= h]
        check("%s: %d x %d, nothing open" % (name, w, h), all((f[a] == 0) == (a in inside) or f[a] == OPEN for a in range(32 * 18))
              and all(f[a] == 0 for a in inside), lambda: f.hex())
        a = (h // 2 + 1) * 32 + w // 2 + 1
        go(a)
        f = field()
        m = [b for b in inside if f[b] & MINE]
        bare = bytes(v & ~OPEN if k in inside else v for k, v in enumerate(f))
        check("the first square: %d mines, none beside it; every number is right; it opens as far as it goes" % n,
              len(m) == n and not set(near(a) + [a]) & set(m)
              and all(bare[b] & 15 == sum(1 for q in near(b) if q in m) for b in inside) and spread(bare, a) == f, lambda: (len(m), a))
        return inside, m

    inside, m = level(9, 9, 10, "Beginner")
    rig.shot("mines1")
    f = field()
    go(m[0], True)
    ok = field()[m[0]] & FLAG and "Mines 9" in rig.label(T)
    go(m[0], True)
    check("the right button: a flag on a square, and away again", ok and field() == f and "Mines 10" in rig.label(T),
          lambda: (ok, rig.label(T), field()[m[0]]))
    s.type("f")
    s.frames(30)
    go(m[0])
    ok = field()[m[0]] & FLAG
    s.type("f")
    s.frames(30)
    go(m[0])                            # (a click on a flag: nothing)
    check("F: the left button sets flags; without it a square with a flag stays closed", ok and field()[m[0]] == f[m[0]] | FLAG and state() == 1)
    # a number whose mines all have flags: a click on it opens the others around it
    f = field()
    best = None
    for b in inside:
        if f[b] & OPEN and f[b] & 15:
            closed = [q for q in near(b) if q in inside and not f[q] & OPEN]
            if len(closed) > f[b] & 15:
                best = b
                break
    if best:
        for q in near(best):
            if q in m and not field()[q] & FLAG:
                go(q, True)
        f = field()
        go(best)
        want = f
        for q in near(best):
            if q in inside:
                want = spread(want, q) if not want[q] & (MINE | FLAG) else want
        check("a click on a number that has its flags: the squares around it open", field() == bytes(want) and state() == 1)
    for b in inside:                    # the rest, one by one: won
        if state() != 1:
            break
        if not field()[b] & (OPEN | MINE):
            go(b)
    f = field()
    check("every square without a mine open: won, the mines have flags", state() == 3 and all(f[b] & FLAG for b in m)
          and all(f[b] & OPEN for b in inside if b not in m) and "Won!" in [c[7] for c in rig.controls(T)], lambda: (state(), rig.controls(T)))
    rig.shot("mines2")
    t = rig.label(T).split("Time ")[1].strip()
    rig.menu(T, 0, 4)
    rig.wait(lambda: rig.win("Best times"), 40)
    s.frames(60)
    l = [c[7] for c in rig.controls("Best times") if c[0] == 1]
    check("Best times: this one is the beginner's", int(t) > 0 and l[0].split() == ["Beginner", t, "s"] and "none yet" in l[1], lambda: (t, l))
    rig.push("Best times", "OK")
    rig.push(T, "Won!")
    rig.idle("deskmine")
    inside, m = level(9, 9, 10, "New")
    go(m[3])
    f = field()
    check("a click on a mine: lost", state() == 2 and "Bang!" in [c[7] for c in rig.controls(T)], lambda: (state(), rig.controls(T)))
    go(next(b for b in inside if not f[b] & (OPEN | MINE)))
    check("and nothing opens any more", field() == f)
    rig.shot("bang")
    rig.menu(T, 0, 3, 200)
    rig.idle("deskmine")
    level(30, 16, 99, "Expert")
    rig.shot("expert")
    t = "".join(r.strip() for r in rig.shell("cat /root/.mines"))
    check("the best time is in ~/.mines", " 0 0" in t, t)
    x, y, w = rig.win(T)[:3]
    f = field()
    rig.click((x + w - 5) * rig.col(), y + 4, 200)
    c = rig.col()
    rig.click((320 // c - 15 + 2 + 1) * c, 194, 400)
    rig.idle("deskmine")
    b = next(b for b in range(33, 32 * 17) if not f[b] & (OPEN | MINE) and f[b] & 15)
    go(b)
    check("on a desktop in Mode 0: the same field, 30 columns wide, and played on", s.cpc.mode == 0 and rig.win(T)[2] == 40
          and field() == bytes(spread(f, b)), lambda: (s.cpc.mode, rig.win(T)))
    rig.shot("mines0")
    left = rig.margin("deskmine", "DESKMINE", PAGES["DESKMINE"])
    check("its stack never came near its data: %d bytes untouched" % left, left > 200)
    rig.close(T, 100)
    check("closed", rig.wait(lambda: not rig.data("deskmine"), 40))


PAGES = {"DESKSOL": 26, "DESKMINE": 26}


def main():
    shots = next((a for a in sys.argv[1:] if a not in ("sol", "mines")), None)
    os.makedirs(os.path.join(ROOT, "build", "games"), exist_ok=True)     # (always the same cards)
    app = os.path.join(ROOT, "build", "games", "solitaire.app")
    open(app, "w").write(open(os.path.join(ROOT, "sdk/desk/solitaire.app")).read().replace("/usr/bin/desksol", "/usr/bin/desksol 3"))
    rig = deskrig.Desk("games", [("build/desk/DESKSOL", "/usr/bin/desksol"), ("build/desk/DESKMINE", "/usr/bin/deskmines")],
                       apps=[(app, "solitaire"), ("sdk/desk/mines.app", "mines")], shots=shots)
    check("installed: the desktop, the games", not rig.failed, rig.failed)
    rig.startx("1 0 2 1")
    if "mines" not in sys.argv:
        solitaire(rig)
    if "sol" not in sys.argv:
        mines(rig)
    left = rig.margin("desk", "DESK", 86)
    check("the desktop's own stack: %d bytes untouched" % left, left > 300)
    print("deskgames: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
