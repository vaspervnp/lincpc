#!/usr/bin/env python3
"""The console games of sdk/games (plan item 224), played by a program that looks at the screen.

    python3 tests/games.py [blocks] [bricks] [boxes]       (or: make test-games)
"""
import os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "games")
import cpctest
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what), flush=True)
    if not ok:
        bad += 1
        if show is not None:
            print("     ", show() if callable(show) else show)


import cpc                              # (the emulator's: cpctest puts its folder on the path)
ESC, UP, DOWN, LEFT, RIGHT = cpc.KEY_ESC, cpc.KEY_UP, cpc.KEY_DOWN, cpc.KEY_LEFT, cpc.KEY_RIGHT


class Game:
    """A game on the first console, its screen in Mode 0 and its keys."""

    def __init__(self, s, line, mark):
        self.s, self.cpc = s, s.cpc
        s.line("clear; %s; echo mark_%s=$?" % (line, mark), settle=0)
        self.mark = "mark_%s=" % mark
        for _ in range(100):
            s.frames(10)
            if s.byte(s.sym["GFX_SHOWN"]) == 1:
                break
        for i in range(200):            # until it has drawn its picture
            before = s.screen_ram()
            s.frames(5)
            if any(before) and s.screen_ram() == before:
                break
        self.took = i * 5

    def byte(self, x, y):
        return self.ram[((y & 7) << 11) + (self.off + (y >> 3) * 80 + x & 0x7FF)]

    def look(self):
        self.ram = self.s.screen_ram()
        self.off = self.s.word(self.s.sym["SCR_OFF"])
        return self

    def pen(self, x, y, n=0):           # pixel n of byte x of line y
        b = self.byte(x, y) << n
        return (b >> 7 & 1) | (b >> 2 & 2) | (b >> 3 & 4) | (b << 2 & 8)

    def tap(self, key, hold=2, gap=2):
        self.cpc.key_down(key)
        self.s.frames(hold)
        self.cpc.key_up(key)
        self.s.frames(gap)

    def end(self, key=ESC):
        """ESC, and what the game says as it ends"""
        for _ in range(3):
            self.tap(key, 4, 10)
            if self.s.wait_for(self.mark, frames=300):
                break
        self.s.frames(20)
        return [r.rstrip() for r in self.s.screen()[1:] if r.strip()]


def picture(s, name):
    s.screenshot(os.path.join(BUILD, name + ".ppm"))


# ---- blocks: every piece where it makes the fewest holes ----

SHAPES = [0x0F00, 0x2222, 0x00F0, 0x4444, 0x6600, 0x6600, 0x6600, 0x6600, 0x4E00, 0x4640, 0x0E40, 0x4C40,
          0x6C00, 0x4620, 0x06C0, 0x8C40, 0xC600, 0x2640, 0x0C60, 0x4C80, 0x8E00, 0x6440, 0x0E20, 0x44C0,
          0x2E00, 0x4460, 0x0E80, 0xC440]


def squares(k, t):
    return [(i & 3, i >> 2) for i in range(16) if SHAPES[k * 4 + t] << i & 0x8000]


def well(g):
    g.look()
    return [[g.pen(3 + x * 3 + 1, 12 + y * 9 + 4) for x in range(10)] for y in range(20)]


def best_place(field, k):
    """(cost, turns, x) of the place for piece k that leaves the tidiest well"""
    best = None
    for t in range(4):
        for x in range(-2, 10):
            sq = squares(k, t)
            if any(not 0 <= x + a < 10 for a, _ in sq):
                continue
            y = -2
            while all(y + 1 + b < 20 and (y + 1 + b < 0 or not field[y + 1 + b][x + a]) for a, b in sq):
                y += 1
            f = [r[:] for r in field]
            if any(y + b < 0 for _, b in sq):
                continue
            for a, b in sq:
                f[y + b][x + a] = 9
            rows = sum(all(r) for r in f)
            f = [[0] * 10] * rows + [r for r in f if not all(r)]
            tops = [next((i for i in range(20) if f[i][c]), 20) for c in range(10)]
            holes = sum(1 for c in range(10) for i in range(tops[c], 20) if not f[i][c])
            rough = sum(abs(tops[c] - tops[c + 1]) for c in range(9))
            cost = holes * 8 + rough * 2 + sum(20 - h for h in tops) * 0.6 - rows * 9
            if best is None or cost < best[0]:
                best = (cost, t, x)
    return best


def blocks(s):
    g = Game(s, "blocks -s 5", "bl")
    print("      drawn after %d frames" % g.took)
    check("blocks: it is in Mode 0, its well empty but for a piece", sum(c != 0 for r in well(g) for c in r) == 4,
          lambda: well(g))
    field = [[0] * 10 for _ in range(20)]
    rows = 0
    slow = 0
    for n in range(60):
        for i in range(100):            # until what has fallen lies there and the next piece is in
            w = well(g)
            now = [(x, y) for y in range(20) for x in range(10) if w[y][x] != field[y][x]]
            if len(now) == 4 and all(field[y][x] == 0 and y < 4 for x, y in now):
                break
            s.frames(1)
        slow = max(slow, i)
        if len(now) != 4:
            check("blocks: piece %d is seen" % n, False, "\n".join("".join(" #"[c > 0] for c in r) for r in w))
            break
        k = w[now[0][1]][now[0][0]] - 1
        cost, t, x = best_place(field, k)
        for _ in range(t):
            g.tap("a", 2, 3)
        left = min(a for a, _ in squares(k, t)) + x
        w = well(g)
        here = min(a for a in range(10) for y in range(20) if w[y][a] and not field[y][a])
        for _ in range(abs(left - here)):
            g.tap("x" if left > here else "z", 2, 3)
        if n == 25:
            picture(s, "blocks")
        g.tap(" ", 2, 0)
        # what must lie there now
        sq = squares(k, t)
        y = -2
        while all(y + 1 + b < 20 and (y + 1 + b < 0 or not field[y + 1 + b][x + a]) for a, b in sq):
            y += 1
        for a, b in sq:
            field[y + b][x + a] = k + 1
        full = sum(all(r) for r in field)
        if full:
            rows += full
            field = [[0] * 10 for _ in range(full)] + [r for r in field if not all(r)]
        if rows >= 11:
            break
    print("      the longest from a landing to the next piece: %d frames" % slow)
    s.frames(60)
    w = well(g)
    low = [r for r in w[8:]]
    check("blocks: %d pieces, %d rows gone, and the well is what it should be" % (n + 1, rows), rows >= 11 and low == field[8:],
          lambda: "\n      ".join("".join(".1234567"[c] for c in a) + "   " + "".join(".1234567"[c] for c in b) for a, b in zip(w, field)))
    g.tap("p", 4, 30)
    a = well(g)
    s.frames(150)
    check("blocks: P waits", well(g) == a)
    picture(s, "blocks2")
    r = g.end()
    said = [l for l in r if l.startswith("blocks:")]
    check("blocks: ESC ends it, with the points and %d rows" % rows, said and " %d rows; best " % rows in said[0], r)
    s.line("clear", settle=60)
    s.line("cat /root/.blocks")
    kept = [r.rstrip() for r in s.screen()[1:] if r.strip()]
    check("blocks: the best score is kept", said and said[0].split(" best ")[1] == kept[1].strip() + "0", (said, kept))


# ---- bricks: the bat goes where the ball is ----

def ball(g):
    """the lowest white thing between the wall of bricks and the bat: its middle in pixels, and its line"""
    g.look()
    for y in range(178, 100, -3):
        xs = [2 * x + n for x in range(2, 78) for n in (0, 1) if g.pen(x, y, n) == 9]
        if xs:                          # (its top line is two pixels, the others four)
            return (xs[0] + min(xs[-1], xs[0] + 3)) / 2, y
    return None


def bat_at(g):
    xs = [x for x in range(2, 78) if g.pen(x, 189) == 6 or g.pen(x, 189, 1) == 6]
    return (min(xs) + max(xs)) / 2 if xs else 40


def points(g):
    return sum(1 for y in range(8) for x in range(12) if g.pen(4 + x * 6 + 2, 28 + y * 9 + 4))


def bricks(s):
    g = Game(s, "bricks -s 3 -l 2", "br")
    print("      drawn after %d frames" % g.took)
    g.look()
    all_of_them = points(g)
    check("bricks: its second wall, 36 bricks, the bat, the ball on it", all_of_them == 36 and 30 < bat_at(g) < 50, all_of_them)
    picture(s, "bricks")
    g.tap(" ", 3, 5)
    track = []
    for _ in range(60):
        s.frames(1)
        track.append(ball(g))
    steps = [a[1] - b[1] for a, b in zip(track, track[1:]) if a and b and a[1] > b[1]]
    print("      the ball goes %.2f lines a frame" % (sum(steps) / max(1, len(track) and sum(1 for a, b in zip(track, track[1:]) if a and b and a[1] >= b[1]))))
    held, least, walls, falls, aim, bend, games = None, 36, 2, [], 40, 0, 1
    for n in range(12000):
        b = ball(g)
        if b and falls and b[1] > falls[-1][1]:         # on its way down: where will it be at the bat?
            falls.append(b)
            slope = (b[0] - falls[0][0]) / (b[1] - falls[0][1])
            if len(falls) > 2 and abs(falls[-1][0] - falls[-2][0] - slope * (b[1] - falls[-2][1])) > 6:
                falls = [b]             # (it has met the wall: another line)
            else:
                x = b[0] + slope * (180 - b[1])
                while not 6 <= x <= 154:
                    x = 12 - x if x < 6 else 308 - x
                aim = x / 2 + bend
        elif b:
            falls = [b]
            aim = b[0] / 2
        else:
            falls = []
            bend = n * 3 % 5 - 2        # (not always with the middle of the bat)
        d = aim - bat_at(g)
        want = "z" if d < -1.5 else "x" if d > 1.5 else None
        if want != held:
            if held:
                s.cpc.key_up(held)
            if want:
                s.cpc.key_down(want)
            held = want
        s.frames(2)
        if n == 300:
            picture(s, "bricks2")
        if n % 20 == 0:
            left = points(g)
            if left < least - 6:        # (a wall that is being drawn)
                s.frames(60)
                left = points(g)
            if left > least + 10:       # the next wall
                walls += 1
            if left != least:
                least = left
            if not b and any(g.pen(x, 184) == 9 for x in range(2, 78)):
                g.tap(" ", 3, 3)        # (it lies on the bat: a ball lost, or the next wall)
            if sum(g.pen(x, 124) == 9 for x in range(20, 60)) > 6:
                g.tap(" ", 3, 100)      # (GAME OVER: another game, the wall is whole again)
                least, games = 36, games + 1
            if walls == 3 or games > 6:
                break
    if held:
        s.cpc.key_up(held)
    picture(s, "bricks3")
    check("bricks: that wall is gone, and some of the next", walls == 3, (walls, least, n))
    print("      after %d looks, in game %d" % (n, games))
    r = g.end()
    said = [l for l in r if l.startswith("bricks:")]
    check("bricks: ESC ends it, at the third wall", said and " wall 3; best " in said[0], r)


# ---- boxes: every room solved here, the first of them there ----

def rooms():
    import re
    text = open(os.path.join(ROOT, "sdk", "games", "boxes", "rooms.h")).read()
    few = [int(x) for x in re.search(r"fewest\[ROOMS\] = \{ (.*?) \}", text).group(1).split(",")]
    return list(zip(re.findall(r'^    "([^"]+)"', text, re.M), few))


def solve(room):
    """(pushes, the keys) of a shortest solution by pushes: forward, while make.py went backwards"""
    rows = room.split("/")
    at = {(x, y): c for y, r in enumerate(rows) for x, c in enumerate(r)}
    floor = {p for p, c in at.items() if c not in "#_"}
    goals = {p for p, c in at.items() if c in ".*+"}
    boxes = frozenset(p for p, c in at.items() if c in "$*")
    man = next(p for p, c in at.items() if c in "@+")
    dirs = {"w": (0, -1), "s": (0, 1), "a": (-1, 0), "d": (1, 0)}

    def paths(boxes, a):
        seen, todo = {a: ""}, [a]
        for b in todo:
            for k, (dx, dy) in dirs.items():
                c = (b[0] + dx, b[1] + dy)
                if c in floor and c not in boxes and c not in seen:
                    seen[c] = seen[b] + k
                    todo.append(c)
        return seen
    # places from which a box can still get to a goal: pulled there from each
    alive, todo = set(goals), list(goals)
    for b in todo:
        for dx, dy in dirs.values():
            c, m = (b[0] + dx, b[1] + dy), (b[0] + 2 * dx, b[1] + 2 * dy)
            if c in floor and m in floor and c not in alive:
                alive.add(c)
                todo.append(c)
    layer, seen, n = {(boxes, min(paths(boxes, man))): (man, None, "")}, set(), 0
    trail = [layer]
    seen.update(layer)
    while layer:
        after = {}
        for s, (a, _, _) in layer.items():
            bs = s[0]
            way = paths(bs, a)
            for b in bs:
                for k, (dx, dy) in dirs.items():
                    f, to = (b[0] - dx, b[1] - dy), (b[0] + dx, b[1] + dy)
                    if f in way and to in alive and to not in bs:
                        nb = (bs - {b}) | {to}
                        ns = (nb, min(paths(nb, b)))
                        if ns in seen:
                            continue
                        seen.add(ns)
                        after[ns] = (b, s, way[f] + k)
                        if nb == goals:
                            keys, cur = way[f] + k, s
                            for l in reversed(trail):
                                _, before, w = l[cur]
                                keys = w + keys
                                cur = before
                            return n + 1, keys
        layer = after
        trail.append(layer)
        n += 1
    return None


def boxes(s):
    from multiprocessing import Pool
    all_rooms = rooms()
    with Pool(8) as pool:
        got = pool.map(solve, [r for r, _ in all_rooms], chunksize=1)
    check("boxes: %d rooms, all of them can be solved, in as few pushes as they say" % len(got),
          len(got) == 24 and all(g and g[0] == n for g, (_, n) in zip(got, all_rooms)),
          [(i + 1, g and g[0], n) for i, (g, (_, n)) in enumerate(zip(got, all_rooms))])
    g = Game(s, "boxes", "bo")
    print("      drawn after %d frames" % g.took)
    first = g.look().ram
    for k in "ds":                      # two steps and back again (and one into a wall)
        g.tap(k, 3, 6)
    g.look()
    moved = g.ram != first
    for _ in range(3):
        g.tap("u", 3, 6)
    check("boxes: U takes the steps back", moved and g.look().ram == first)
    for i in range(3):
        for n, k in enumerate(got[i][1]):
            g.tap(k, 3, 4)
            if i == 2 and n == 20:
                picture(s, "boxes")
        s.frames(60)
        g.tap(" ", 3, 100)
    picture(s, "boxes2")
    r = g.end()
    check("boxes: the first three rooms, and out", "boxes: room 4, 3 solved; you may enter 4 of 24" in r, r)
    g = Game(s, "boxes", "bp")
    r = g.end()
    check("boxes: it remembers how far one has come", "boxes: room 4, 0 solved; you may enter 4 of 24" in r, r)


def main():
    import cc as cctest
    names = [a for a in sys.argv[1:] if not a.startswith("-")] or ["blocks", "bricks", "boxes"]
    dsk = os.path.join(BUILD, "test.dsk")
    shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
    cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK")
    for n in names:
        subprocess.run(["iDSK", dsk, "-i", os.path.join(BUILD, n.upper()), "-t", "2"], check=True,
                       stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    s = cctest.login(dsk)
    for n in names:
        cctest.until(s, "cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n), "cp")
        globals()[n](s)
    print("games: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
