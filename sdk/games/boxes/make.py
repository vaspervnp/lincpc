#!/usr/bin/env python3
"""make.py - the rooms of boxes (plan item 224): made at random, solved, and the best of them kept.

    python3 sdk/games/boxes/make.py [seconds a size] > sdk/games/boxes/rooms.h

Nobody's rooms but ours: a room is put together from pieces of 3 x 3 squares, the goals are laid
into it, and the boxes are pulled away from them in every way there is (a search over all states,
backwards from the end). The state that is most pushes away is the room's beginning, so every room
can be solved, and its fewest pushes are known. Of many rooms of a size the one is kept that wants
the most pushes with the most changes between the boxes.
"""
import random, sys, time

PIECES = ["         ", "#        ", "##       ", "###      ", "## #     ", "#  #  #  ", "#     #  ", "  #   #  ",
          " #       ", "    #    ", "##    #  ", "# #      "]


def turned(p):
    for _ in range(random.randrange(4)):
        p = "".join(p[6 - 3 * (i % 3) + i // 3] for i in range(9))
    return p if random.random() < 0.5 else p[2::-1] + p[5:2:-1] + p[8:5:-1]


def room(pw, ph):
    """the floor squares of a room of pw x ph pieces: (width with its walls, set of places)"""
    w = pw * 3 + 2
    floor = set()
    for y in range(ph):
        for x in range(pw):
            p = turned(random.choice(PIECES))
            for i, c in enumerate(p):
                if c == " ":
                    floor.add((1 + y * 3 + i // 3) * w + 1 + x * 3 + i % 3)
    seen, todo = set(), [next(iter(floor))] if floor else []
    while todo:
        a = todo.pop()
        if a in seen:
            continue
        seen.add(a)
        todo += [a + d for d in (1, -1, w, -w) if a + d in floor]
    if len(seen) != len(floor):
        return None
    for a in floor:                     # no large empty places, no dead ends of one square
        if all(a + dy * w + dx in floor for dy in range(3) for dx in range(4)):
            return None
        if all(a + dy * w + dx in floor for dy in range(4) for dx in range(3)):
            return None
        if sum(a + d not in floor for d in (1, -1, w, -w)) == 3 and random.random() < 0.7:
            return None
    return w, floor


def reach(floor, boxes, a, w):
    seen, todo = {a}, [a]
    while todo:
        b = todo.pop()
        for d in (1, -1, w, -w):
            c = b + d
            if c in floor and c not in boxes and c not in seen:
                seen.add(c)
                todo.append(c)
    return seen


def farthest(w, floor, goals, most):
    """backwards from the goals: the (pushes, state) that is most pushes away"""
    start = frozenset(goals)
    layer, seen = {}, set()
    left = set(floor) - start
    while left:                         # the player may stand in any of the parts the boxes make
        r = reach(floor, start, next(iter(left)), w)
        left -= r
        layer[(start, min(r))] = (0, 0)
        seen.add((start, min(r)))
    n = 0
    while True:
        after = {}
        for (boxes, p), (changes, last) in layer.items():
            r = reach(floor, boxes, p, w)
            for b in boxes:
                for d in (1, -1, w, -w):
                    if b + d in r and b + 2 * d in floor and b + 2 * d not in boxes:
                        nb = (boxes - {b}) | {b + d}
                        s = (nb, min(reach(floor, nb, b + 2 * d, w)))
                        ch = changes + (last != b)
                        if s not in seen or (s in after and after[s][0] < ch):
                            seen.add(s)
                            after[s] = (ch, b + d)
        if not after or len(seen) > most:
            break
        layer = after
        n += 1
    s, (ch, _) = max(layer.items(), key=lambda i: i[1][0])
    return n, ch, s


def text(w, h, floor, goals, boxes, p):
    out = []
    for y in range(h):
        row = ""
        for x in range(w):
            a = y * w + x
            near = any(a + dy * w + dx in floor for dy in (-1, 0, 1) for dx in (-1, 0, 1) if 0 <= x + dx < w)
            row += ("*" if a in goals else "$") if a in boxes else ("+" if a in goals else "@") if a == p else \
                "." if a in goals else " " if a in floor else "#" if near else "-"
        out.append(row)
    while all(r[0] in "-" for r in out):
        out = [r[1:] for r in out]
    while all(r[-1] in "-" for r in out):
        out = [r[:-1] for r in out]
    return [r.rstrip("-").replace("-", "_") for r in out if r.strip("-")]


SIZES = [(2, 1, 1), (2, 1, 2), (2, 2, 2), (3, 1, 2), (2, 2, 2), (3, 2, 2), (2, 2, 3), (3, 1, 3), (3, 2, 2), (2, 2, 3),
         (3, 2, 3), (2, 3, 3), (3, 2, 3), (2, 2, 3), (3, 2, 3), (4, 1, 3), (3, 2, 3), (2, 2, 4), (3, 2, 3), (2, 3, 3),
         (3, 3, 3), (3, 2, 4), (2, 3, 4), (3, 2, 4)]


def one(job):
    k, (pw, ph, n), seconds = job
    random.seed(1000 + k)
    end, best = time.time() + seconds, None
    while time.time() < end:
        r = room(pw, ph)
        if not r:
            continue
        w, floor = r
        if len(floor) < n * 3 + 4:
            continue
        goals = set(random.sample(sorted(floor), n))
        pushes, ch, (boxes, p) = farthest(w, floor, goals, 60000 if n < 4 else 150000)
        if len(set(boxes) & goals) or pushes < 3:
            continue
        score = pushes + ch * 3 - len(floor) * 0.3
        if best is None or score > best[0]:
            best = (score, pushes, ch, text(w, ph * 3 + 2, floor, goals, boxes, p))
    return k, best


def main():
    from multiprocessing import Pool
    seconds = float(sys.argv[1]) if len(sys.argv) > 1 else 60
    with Pool(8) as pool:
        got = pool.map(one, [(k, s, seconds) for k, s in enumerate(SIZES)], chunksize=1)
    rooms = [b for _, b in got if b]
    rooms.sort(key=lambda b: b[1] + b[2] * 2)
    print("/* rooms.h, made by sdk/games/boxes/make.py: do not edit. # a wall, $ a box, . a goal, * a box on")
    print("   one, @ the player, + on a goal, _ nothing; / ends a row. The fewest pushes stand behind each. */")
    print("enum { ROOMS = %d };" % len(rooms))
    print("const char fewest[ROOMS] = { %s };" % ", ".join(str(b[1]) for b in rooms))
    print("const char *rooms[ROOMS] = {")
    for i, (_, pushes, ch, t) in enumerate(rooms):
        print('    "%s"%s  // %d: %d pushes' % ("/".join(t), "," if i + 1 < len(rooms) else "", i + 1, pushes))
    print("};")


if __name__ == "__main__":
    main()
