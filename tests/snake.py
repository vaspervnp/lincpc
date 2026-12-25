#!/usr/bin/env python3
"""Test the snake game, in C++ and in C# (sdk/examples/snake.cpp, snake.cs), in the headless emulator.

    python3 tests/snake.py [--cc]      (or: make test-snake)

The two programs of the games disc are installed with the disc's own script
and then played. The test plays as a person would: it looks at the screen,
where the head is "oo", the food "()" and the wall and the snake are inverse
video, finds a way to the food that touches neither, and presses the cursor
keys. So it sees what the games draw, and that they do what the keys say:
eating, growing, the score, the speed going up, a pause, running into the
snake itself and into the wall, another game, the best score kept in the
player's home and found there by the other program, leaving with the
terminal as it was; a start speed, a wrong one, no terminal, another user
with a best score of his own, and a window, where the field is as small as
the window.

--cc tests the C++ source once more as cc, the compiler that runs on the CPC,
compiles it (its stages built with the PC's gcc).

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
"""
import os, re, shutil, subprocess, sys, tempfile
from collections import deque

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
from cpctest import K_UP, K_DOWN, K_LEFT, K_RIGHT
import cc as cctest

BUILD = os.path.join(ROOT, "build", "snake")
DISC = os.path.join(ROOT, "build", "gamesdisc")         # what make puts on dist/lincpc-games.dsk
KEYS = {(0, -1): K_UP, (0, 1): K_DOWN, (-1, 0): K_LEFT, (1, 0): K_RIGHT}
bad = 0


def check(what, ok, s=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if s is not None:
            s.show("screen")
    return ok


def until(s, test, frames=1500, step=5):
    """Run until test(rows of the screen) holds: whether it did."""
    for _ in range(0, frames, step):
        if test(s.screen()):
            return True
        s.frames(step)
    return False


class Field:
    """The field as the screen shows it, in squares of two characters. `left` and `top`: where the wall begins."""

    def __init__(self, s, left=0, top=2):
        self.s, self.left, self.top = s, left, top
        self.said = None
        inv = s.inverse()
        n = 0
        while left + n < 80 and inv[top][left + n] == "#":
            n += 1
        self.w = n // 2 - 2                             # squares between the walls
        self.h = 0
        while top + 1 + self.h < 25 and inv[top + 1 + self.h][left:left + 2] == "##" \
                and inv[top + 1 + self.h][left + 2:left + 4] != "##":
            self.h += 1
        self.look()

    def look(self):
        self.rows, self.inv = self.s.screen(), self.s.inverse()
        self.head, self.food = self.find("oo"), self.find("()")

    def playing(self):
        """Looks again: whether the snake is there and no message is (or is still being wiped away)."""
        self.look()
        return self.head is not None and not self.message()

    def text(self, x, y):
        row = self.rows[self.top + 1 + y].ljust(80)
        c = self.left + 2 + 2 * x
        return row[c:c + 2]

    def solid(self, x, y):
        """A wall, or the snake."""
        if x < 0 or y < 0 or x >= self.w or y >= self.h:
            return True
        c = self.left + 2 + 2 * x
        return self.inv[self.top + 1 + y][c:c + 2] == "##"

    def find(self, what):
        for y in range(self.h):
            for x in range(self.w):
                if self.text(x, y) == what:
                    return (x, y)
        return None

    def length(self):
        """The squares of the snake (a message in the field is inverse video too: not its line)."""
        said = self.said_on()
        return sum(1 for y in range(self.h) if y != said for x in range(self.w) if self.solid(x, y))

    def steady(self):
        """The length of the snake as most of three looks have it: a step is drawn in pieces (the tail
        goes, then the head comes), and a look may fall between them."""
        seen = []
        for i in range(3):
            if i:
                self.s.frames(2)
            self.look()
            seen.append(self.length())
        return max(set(seen), key=seen.count)

    def status(self):
        """(score, best, speed) as the line above the field says (as it said last, while it is being written)."""
        m = re.search(r"Score (\d+) +Best (\d+) +Speed (\d)(?!\d)", self.rows[self.top - 1])
        if m:
            self.said = tuple(int(v) for v in m.groups())
        return self.said

    def said_on(self):
        """The line of the field the game has written a message on, or -1."""
        for y in range(self.h):
            row = self.rows[self.top + 1 + y].ljust(80)
            if re.search(r"[A-Za-z]{4}", row[self.left + 2:self.left + 2 + 2 * self.w]):
                return y
        return -1

    def message(self):
        """What the game says in the field, if it says something."""
        y = self.said_on()
        if y < 0:
            return ""
        return self.rows[self.top + 1 + y].ljust(80)[self.left + 2:self.left + 2 + 2 * self.w].strip()

    def way(self, going, eat=True):
        """The step to make next. eat: the first step of a shortest way from the head to the food that
        touches neither wall nor snake (any free step if there is no such way). Not eat: a step that
        leaves room and keeps away from the food. None: there is nowhere to go."""
        start = self.head
        first = {}
        todo = deque()
        for d in sorted(KEYS, key=lambda d: d != going):        # straight on first
            if going and d == (-going[0], -going[1]):
                continue                                # it cannot turn round on the spot
            p = (start[0] + d[0], start[1] + d[1])
            if not self.solid(*p) and (eat or p != self.food):
                first[p] = d
                todo.append(p)
        if not todo:
            return None
        if not eat:                                     # the step with the most room behind it
            def room(p, d):
                n = 0
                while n < 4 and not self.solid(p[0] + n * d[0], p[1] + n * d[1]) \
                        and (p[0] + n * d[0], p[1] + n * d[1]) != self.food:
                    n += 1
                return n
            return max(first.items(), key=lambda kv: (room(kv[0], kv[1]), kv[1] == going))[1]
        some = first[todo[0]]
        while todo:
            p = todo.popleft()
            if p == self.food:
                return first[p]
            for d in KEYS:
                q = (p[0] + d[0], p[1] + d[1])
                if q not in first and q != start and not self.solid(*q):
                    first[q] = first[p]
                    todo.append(q)
        return some


class Player:
    """Plays: looks at the field after every step of the snake and presses the key for the next one."""

    def __init__(self, s, field):
        self.s, self.f = s, field
        self.going = (1, 0)                             # a game starts to the right
        self.last = None

    def step(self, eat=True, steer=True, frames=200):
        """Until the snake has made its next step (and the key for the one after is pressed): whether it did."""
        f = self.f
        for _ in range(frames):
            f.look()
            if f.message():
                return False                            # the game says something: it is over, or it waits
            if f.head is not None and f.head != self.last:
                if self.last is not None and abs(f.head[0] - self.last[0]) + abs(f.head[1] - self.last[1]) == 1:
                    self.going = (f.head[0] - self.last[0], f.head[1] - self.last[1])
                first = self.last is None
                self.last = f.head
                if steer:
                    d = f.way(self.going, eat and f.food is not None)
                    if d is not None and d != self.going:
                        self.s.press(KEYS[d])
                if not first:
                    return True
            self.s.frames(1)
        return False

    def eat(self, pieces, steps=1500):
        """Steer to the food until `pieces` more are eaten: whether that happened."""
        self.f.look()
        score = self.f.status()[0]
        for _ in range(steps):
            if not self.step():
                return False
            now = self.f.status()[0]
            if now > score:
                score = now
                pieces -= 1
                if pieces == 0:
                    return True
        return False

    def stroll(self, steps):
        """Some steps that eat nothing and hit nothing (the squares it has still to grow come out)."""
        return all(self.step(eat=False) for _ in range(steps))

    def turn_back(self):
        """Three turns to the same side bring the head back onto its own neck. Whether the keys were pressed."""
        f = self.f
        for _ in range(80):                             # until there is room to turn in, to one side or the other
            if not self.step(steer=False):              # (a step with no key pressed: no turn is waiting now)
                return False
            h, g = f.head, self.going
            for side in ((-g[1], g[0]), (g[1], -g[0])):
                # the two squares the turn goes through, from here or from one step on, away from the wall
                squares = [(h[0] + k * g[0] + side[0] - b * g[0], h[1] + k * g[1] + side[1] - b * g[1])
                           for k in (0, 1) for b in (0, 1)]
                if any(f.solid(*p) or p == f.food or not (0 < p[0] < f.w - 1 and 0 < p[1] < f.h - 1) for p in squares) \
                        or f.solid(h[0] + g[0], h[1] + g[1]) or f.solid(h[0] + 2 * g[0], h[1] + 2 * g[1]):
                    continue
                self.s.press(KEYS[side])
                self.s.press(KEYS[(-g[0], -g[1])])      # two turns wait for their steps,
                if not (self.step(steer=False) and self.step(steer=False)):
                    return False
                self.s.press(KEYS[(-side[0], -side[1])])        # and the third one closes the square
                return True
            d = f.way(g, eat=False)                     # no room here: on, and round what is in the way
            if d is not None and d != g:
                self.s.press(KEYS[d])
                if not self.step(steer=False):
                    return False
        return False


def play(s, name, best, more):
    """A whole visit to one of the two programs. best: the score it must find kept; more: pieces to eat
    beyond the first four. Returns the best score it leaves."""
    s.type("clear; %s\n" % name)
    ok = until(s, lambda r: "Press a key to start" in "\n".join(r), 1500)
    f = Field(s)
    check("%s: the field with its wall (%d by %d squares), the snake in it, the score line" % (name, f.w, f.h),
          ok and (f.w, f.h) == (37, 21) and f.status() == (0, best, 1) and f.head == (18, 9)
          and f.solid(17, 9) and f.solid(16, 9) and not f.solid(15, 9) and f.length() == 3
          and "Arrows or WASD" in f.rows[1] and f.inv[24][:78] == "#" * 78 and f.inv[24][78:] == "  ", s)
    s.type("x")
    ok = until(s, lambda r: f.playing() and f.food is not None, 500, 1)
    check("%s: a key starts it: the message goes, food appears, the snake moves" % name,
          ok and f.head[0] >= 18 and f.steady() == 3, s)

    me = Player(s, f)
    ok = me.eat(4) and me.stroll(3)
    check("%s: it is steered to the food four times: 40 points, eleven squares long, speed 2" % name,
          ok and f.status() == (40, max(best, 40), 2) and f.steady() == 11, s)
    ok = me.eat(more) and me.stroll(3)
    score = 40 + 20 * more
    check("%s: %d more at speed 2, 20 points each: %d points, %d squares" % (name, more, score, 11 + 2 * more),
          ok and f.status() == (score, max(best, score), 2) and f.steady() == 11 + 2 * more, s)
    best = max(best, score)

    s.type("p")
    ok = until(s, lambda r: "Paused: press a key" in "\n".join(r), 200, 1)
    f.look()
    where = f.find("oo")
    s.frames(60)
    f.look()
    still = where is not None and f.find("oo") == where
    s.type("x")
    gone = until(s, lambda r: f.playing(), 300, 1)
    check("%s: P stops it where it is, a key lets it go on" % name, ok and still and gone and me.stroll(2), s)

    turned = me.turn_back()
    ok = until(s, lambda r: "Game over. Again? (Y/N)" in "\n".join(r), 600, 2)
    f.look()
    h = f.find("oo")
    check("%s: turned back into itself, the game is over, away from the wall; the best score is %d" % (name, best),
          turned and ok and h is not None and 0 < h[0] < f.w - 1 and 0 < h[1] < f.h - 1
          and f.status()[:2] == (score, best), s)

    s.type("y")
    ok = until(s, lambda r: "Press a key to start" in "\n".join(r) and "Score 0 " in r[1], 800, 2)
    f.look()
    check("%s: Y gives another game: no points, the best score still there" % name,
          ok and f.status() == (0, best, 1) and f.length() == 3, s)
    s.type("x")
    ok = until(s, lambda r: "Game over. Again? (Y/N)" in "\n".join(r), 1500, 5)
    f.look()
    check("%s: left alone, the snake runs into the wall on the right" % name,
          ok and f.find("oo") == (f.w - 1, 9) and f.status()[1] == best, s)
    s.type("n")
    ok = until(s, lambda r: any(l.startswith("root@lincpc") for l in r), 600, 5)
    s.line("echo it is $? and here; cat /root/.snake")
    until(s, lambda r: "it is 0 and here" in r, 300, 5)
    s.frames(40)
    rows = [l.rstrip() for l in s.screen()]
    check("%s: N ends it: the screen cleared, how it went, status 0, the terminal as it was, %d in ~/.snake"
          % (name, best), ok and re.fullmatch(r"Snake: (0|10) points\. The best so far: %d\." % best, rows[1])
          and "it is 0 and here" in rows and str(best) in rows and "".join(s.inverse()[1:]).count("#") <= 1, s)    # (the cursor)
    return best


def others(s, name):
    """A start speed, W A S D, leaving in the middle of a game, and a speed there is not."""
    s.type("clear; %s 4\n" % name)
    ok = until(s, lambda r: "Press a key to start" in "\n".join(r), 1500)
    f = Field(s)
    start = f.status()
    s.type("d")                                         # (a key that also means "to the right")
    until(s, lambda r: f.playing() and f.food is not None, 500, 1)
    a = f.head
    s.frames(50)
    until(s, lambda r: f.playing(), 100, 1)
    b = f.head
    s.type("s")                                         # W A S D turn it as well: down
    down = until(s, lambda r: f.playing() and b is not None and f.head[1] > b[1], 150, 1)
    s.type("q")
    left = until(s, lambda r: any(l.startswith("root@lincpc") for l in r), 600, 5)
    check("%s 4 starts at speed 4 (%d squares in a second), S turns it down, Q leaves in the middle of the game"
          % (name, b[0] - a[0] if a and b else 0),
          ok and start is not None and start[2] == 4 and a and b and b[0] - a[0] >= 6 and down and left, s)
    s.line("clear; %s 7; echo rc=$?" % name)
    ok = until(s, lambda r: "rc=1" in r, 1500)
    check("%s 7: no such speed, and it says which there are" % name,
          ok and "usage: snake [1-6]    the speed to start at" in s.screen(), s)


def as_user(s, names):
    """Another user has a best score of his own, in his own home."""
    s.line("su cpc")
    until(s, lambda r: any(l.startswith("cpc@lincpc") for l in r), 300, 5)
    s.line("clear; echo 123 > /home/cpc/.snake")
    s.frames(60)
    for name in names:
        s.type("clear; %s\n" % name)
        ok = until(s, lambda r: "Press a key to start" in "\n".join(r), 1500)
        f = Field(s)
        check("%s for the user cpc: the best score is the one in /home/cpc/.snake, 123" % name,
              ok and f.status() == (0, 123, 1), s)
        s.type("q")
        until(s, lambda r: any(l.startswith("cpc@lincpc") for l in r), 600, 5)
    s.line("exit")
    until(s, lambda r: any(l.startswith("root@lincpc") for l in r), 300, 5)


def window(s, names):
    """In a window the field is as large as the window lets it be."""
    s.line("clear; xterm")
    s.frames(100)
    s.fkey(7)                                           # desktop 1, where the window is
    s.frames(100)
    s.line("root")
    s.frames(40)
    s.line("lincpc")
    s.frames(150)
    for name in names:
        s.type("clear; %s\n" % name)
        ok = until(s, lambda r: "Press a key" in "\n".join(r), 2000)
        rows, inv = s.screen(), s.inverse()
        top = next((i for i, l in enumerate(inv) if "########" in l and "Score" in rows[i - 1]), None)
        left = inv[top].index("########") if top is not None else 0
        f = Field(s, left, top) if top is not None else None
        fits = f is not None and 8 <= f.w < 37 and 5 <= f.h < 21 and f.length() == 3
        s.type("x")
        moved = False
        if fits:
            a = f.head
            moved = until(s, lambda r: f.playing() and f.head[0] >= a[0] + 3, 300, 1)
        check("%s in a window: a field of %s squares inside it, the snake moves" %
              (name, "%d by %d" % (f.w, f.h) if f else "?"), ok and fits and moved, s)
        s.type("q")
        s.frames(200)
    s.line("exit")
    s.frames(100)


def main():
    os.makedirs(BUILD, exist_ok=True)
    boot = os.path.join(ROOT, "dist", "lincpc.dsk")
    files = sorted(f for f in os.listdir(DISC) if not f.endswith((".CPP", ".CS", ".H"))
                   and not f.startswith(("COMET", "VROUVES2"))) if os.path.isdir(DISC) else []
    # (the repository of the games disc, its snakes; its sources, there to read, comet (tests/gfx.py) and
    # vrouves2 (tests/vrouves.py cpp) have no room on the test's disc)
    if "SNAKE.LPK" not in files or "SNAKECS.LPK" not in files:
        sys.exit("FAIL: no games in build/gamesdisc: run make first")
    dsk = os.path.join(BUILD, "snake.dsk")
    shutil.copy(boot, dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO")
    dsk2 = os.path.join(BUILD, "snake2.dsk")    # (the packages have one of their own: cpk 1.9 is 48K)
    if os.path.exists(dsk2):
        os.remove(dsk2)
    subprocess.run(["iDSK", dsk2, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    with tempfile.TemporaryDirectory() as work:
        if "--cc" in sys.argv[1:]:                      # the C++ game as the compiler on the CPC makes it
            stages = cctest.host_stages()
            shutil.copy(os.path.join(ROOT, "sdk", "examples", "snake.cpp"), os.path.join(work, "snake.cpp"))
            err = cctest.host_compile(stages, "snake.cpp", "SNAKE", work, ["-m", "8"])
            if not check("cc compiles snake.cpp" + (":\n" + err if err else ""), err is None):
                return 1
        if "--cc" in sys.argv[1:]:
            os.rename(os.path.join(work, "SNAKE"), os.path.join(work, "SNAKECC"))
            files.append("SNAKECC")
        for f in files:
            src = os.path.join(work, f) if f == "SNAKECC" else os.path.join(DISC, f)
            subprocess.run(["iDSK", dsk if f == "SNAKECC" else dsk2, "-i", src, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                           check=True)
    if cpctest.disc_free(dsk)[0] < 0 or cpctest.disc_free(dsk2)[0] < 0:
        sys.exit("FAIL: the test disc is full")
    s = cctest.login(dsk)
    ok = cctest.cpk(s, "snake snakecs", disc=dsk2, back=dsk)
    if "--cc" in sys.argv[1:]:                          # (the snake that cc made, over the package's)
        ok = ok and cctest.until(s, "cp /media/fd0/snakecc /usr/bin/snake", "cpcc")
    check("cpk installs the games from the disc", ok, s)
    if "--cc" in sys.argv[1:]:
        best = play(s, "snake", 0, 1)
        others(s, "snake")
    else:
        best = play(s, "snake", 0, 1)                   # 60 points,
        best = play(s, "snakecs", best, 2)              # which the other program finds, and beats with 80
        others(s, "snake")
        others(s, "snakecs")
        s.line("clear; echo | snake; echo rc=$?")
        ok = until(s, lambda r: "rc=1" in r, 1500)
        check("snake without a terminal says that it needs one", ok and "snake: this needs a terminal" in s.screen(), s)
        as_user(s, ("snake", "snakecs"))
        window(s, ("snake", "snakecs"))
    print("%d failed" % bad if bad else "all passed")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
