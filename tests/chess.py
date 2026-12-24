#!/usr/bin/env python3
"""Test Chess (sdk/desk: chess.h, chess.asm, chess.cpp; plan item 206).

    python3 tests/chess.py [SHOTS]      (or: make test-chess; the 1MB emulator)
    python3 tests/chess.py engine       (the engine alone, on the PC and on the CPC)

The rules: how many positions there are after so many moves, from positions whose numbers are known. On the
PC with the engine's C++, on the CPC with its assembler, and the player of both has to find the same moves,
worth the same, after as many positions. Then the window: games typed and taken along with the mouse (castling,
taking in passing, a pawn that becomes a rook, mates, a draw), the board in the program's memory and the names of
the moves against what they must be here, moves taken back, the program's own moves on every level, a mate it has
to find, a game kept and found again, all in the three modes.
"""
import os, re, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deskrig
BUILD = os.path.join(ROOT, "build", "chess")
bad = 0
T = "Chess"


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


NEW = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq -"
PERFT = [(NEW, 20, 400, 8902, 197281),
         ("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq -", 48, 2039, 97862),
         ("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", 14, 191, 2812, 43238),
         ("r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq -", 6, 264, 9467),
         ("r2q1rk1/pP1p2pp/Q4n2/bbp1p3/Np6/1B3NBn/pPPP1PPP/R3K2R b KQ -", 6, 264, 9467),
         ("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -", 44, 1486, 62379)]
BEST = [(NEW, 1), (NEW, 2), ("r1bqkbnr/pppp1ppp/2n5/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R b KQkq -", 2),
        ("r1bqkbnr/pppp1ppp/2n5/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq -", 3),
        ("8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - -", 3), ("rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ -", 2),
        ("6k1/5ppp/8/8/8/8/5PPP/3R2K1 w - -", 2), ("8/8/8/8/8/5k2/7q/5K2 b - -", 3), ("7k/5Q2/6K1/8/8/8/8/8 b - -", 2)]


def engine():
    os.makedirs(BUILD, exist_ok=True)
    pc = os.path.join(BUILD, "engine")
    r = subprocess.run(["g++", "-std=c++11", "-O1", "-g", "-fsanitize=address,undefined", "-funsigned-char", "-Wall", "-Wno-unused-function",
                        "tests/chess/engine.cpp", "-o", pc], cwd=ROOT, capture_output=True, text=True)
    if not check("chess.h builds cleanly with g++", r.returncode == 0 and "warning" not in r.stderr, r.stderr):
        return
    run = lambda *a: subprocess.run([pc] + list(a), capture_output=True, text=True)
    for fen, *n in PERFT:
        got = [run("perft", str(k + 1), *fen.split()) for k in range(len(n))]
        check("on the PC: %s: %s positions" % (fen.split()[0][:30], n[-1]), [g.stdout.split()[1:4] for g in got] == [[str(v), "bad", "0"] for v in n],
              lambda: [(g.stdout, g.stderr[-300:]) for g in got])
    subprocess.run([sys.executable, "tools/lcc.py", "tests/chess/engine.cpp", "-o", os.path.join(BUILD, "ENGINE"), "-I", "build/desk", "--pages", "48", "--no-map"],
                   cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    rig = deskrig.Desk("engine", [(os.path.join(BUILD, "ENGINE"), "/usr/bin/engine")])
    s = rig.s

    def cpc(cmd):
        s.line("clear; engine %s; echo rc$?" % cmd, settle=0)
        for _ in range(9000):
            s.frames(10)
            if re.search(r"^rc\d", s.text(), re.M):
                break
        return next((l for l in s.text().split("\n") if l[:5] in ("perft", "best ", "none")), s.text())
    for fen, *n in PERFT:
        got = cpc("perft 2 " + fen)
        check("on the CPC: %s: %d positions" % (fen.split()[0][:30], n[1]), got.split()[1:4] == [str(n[1]), "bad", "0"], got)
    for fen, d in BEST:
        want, got = run("best", str(d), *fen.split()).stdout.strip(), cpc("best %d %s" % (d, fen))
        m = re.search(r"(.*) time (\d+)", got)
        check("%s, %d plies: %s" % (fen.split()[0][:30], d, want), m and m.group(1) == want or got.strip() == want, lambda: (got, want))
        if m:
            n = int(want.split()[-1])
            print("      (%.1f s, %d positions a second)" % (int(m.group(2)) / 50, n * 50 / max(1, int(m.group(2)))))


# ---------------------------------------------------------------- the window
class Board:
    def __init__(self):
        self.b = {}
        for f, c in enumerate("RNBQKBNR"):
            self.b[f, 0], self.b[f, 1], self.b[f, 6], self.b[f, 7] = c, "P", "p", c.lower()

    def move(self, m):
        a, c = (ord(m[0]) - 97, int(m[1]) - 1), (ord(m[2]) - 97, int(m[3]) - 1)
        p = self.b.pop(a)
        if p in "Pp" and a[0] != c[0] and c not in self.b:
            del self.b[c[0], a[1]]
        if p in "Kk" and abs(a[0] - c[0]) == 2:
            self.b[(a[0] + c[0]) // 2, a[1]] = self.b.pop((7 if c[0] > a[0] else 0, a[1]))
        if p in "Pp" and c[1] in (0, 7):
            p = (m[4] if len(m) > 4 else "q").upper() if p == "P" else (m[4] if len(m) > 4 else "q")
        self.b[c] = p

    def rows(self):
        return ["".join(self.b.get((f, r), ".") for f in range(8)) for r in range(7, -1, -1)]


def window(shots):
    rig = deskrig.Desk("chess", [("build/desk/DESKCHES", "/usr/bin/deskchess")], apps=[("sdk/desk/chess.app", "chess")], shots=shots)
    s, P = rig.s, "deskches"
    check("installed: the desktop, Chess", not rig.failed, rig.failed)
    rig.startx("1 0 2 1")
    check("Chess from the start menu", rig.start(T) and rig.wait(lambda: rig.win(T)), rig.windows)
    rig.idle(P)
    rig.brim(P, "DESKCHES")             # (while it sleeps: its stack is where the kernel says)

    def place():                        # where the engine's memory is, in the machine's
        return rig.var(P, "DESKCHES", "ch_a") & 0xFFFF

    def rows():                         # the board as the program has it
        b = s.cpc.read_ram(place(), 128)
        return ["".join(".PNBRQK..pnbrqk"[v] if v < 15 else "?" for v in b[r * 16:r * 16 + 8]) for r in range(7, -1, -1)]

    def names():                        # the moves, as the list has them
        t = [r for r in rig.text(T) if r.strip()]
        return [x for r in t for x in (r[3:9].strip(), r[10:16].strip()) if x]

    def says():
        return rig.label(T).strip(), rig.label(T, 1).strip()

    def play(moves, want, how="type"):
        b = Board()
        for m in moves:
            b.move(m)
            if how == "mouse":
                place = lambda q: (lambda c: (c[0], c[1]))(where(q))
                x, y = place(m[:2])
                rig.point(x, y)
                rig.button(1)
                x, y = place(m[2:4])
                rig.point(x, y)
                rig.button(0)
            else:
                s.type(m[:4])
            s.frames(20)
            rig.idle(P)
            if len(m) > 4:
                rig.push("The pawn becomes", {"q": "Queen", "r": "Rook", "b": "Bishop", "n": "Knight"}[m[4]])
                rig.idle(P)
        return rows() == b.rows() and names() == want.split(), lambda: (rows(), b.rows(), names(), says())

    def where(q, flip=False):           # the middle of a square, in Mode 1's pixels
        c = [c for c in rig.controls(T) if c[0] == 8][0]
        w = rig.win(T)
        f, r = ord(q[0]) - 97, int(q[1]) - 1
        if flip:
            f, r = 7 - f, 7 - r
        x, y = (16, 20) if s.cpc.mode == 0 else (8, 20) if s.cpc.mode == 1 else (4, 20)
        return (w[0] + c[2]) * rig.col() + x + f * 20 + 10, rig.top(T) + c[3] + (7 - r) * 20 + 10

    check("a new game: the men in their places", rows() == Board().rows() and says() == ("White to move", "Level: 5 sec."), lambda: (rows(), says()))
    rig.shot("new")
    rig.menu(T, 0, 2)
    rig.idle(P)
    ok, show = play("f2f3 e7e5 g2g4 d8h4".split(), "f3 e5 g4 Qh4#")
    check("two players, typed: the fool's mate", ok and says() == ("Checkmate", "Black wins"), show)
    rig.shot("mate")
    s.type("a2a3")
    rig.idle(P)
    check("after its end nothing moves", len(names()) == 4, names)
    rig.menu(T, 0, 2)
    rig.idle(P)
    ok, show = play("e2e4 d7d5 e4d5 c7c5 d5c6 g8f6 c6b7 c8d7 b7a8r d8b6 g1f3 e7e6 f1b5 f8b4 e1g1 e8g8".split(),
                    "e4 d5 exd5 c5 dxc6 Nf6 cxb7 Bd7 bxa8R Qb6 Nf3 e6 Bb5 Bb4 O-O O-O", "mouse")
    check("with the mouse: in passing, a pawn becomes a rook, both castle", ok, show)
    rig.shot("castled")
    for _ in range(3):
        rig.push(T, "Undo")
        rig.idle(P)
    b = Board()
    for m in "e2e4 d7d5 e4d5 c7c5 d5c6 g8f6 c6b7 c8d7 b7a8r d8b6 g1f3 e7e6 f1b5".split():
        b.move(m)
    check("Undo, three times", rows() == b.rows() and len(names()) == 13 and says()[0] == "Black to move", lambda: (rows(), names()))
    s.type("a7a6")
    s.type("a6a5")
    rig.idle(P)
    check("a move that is none: it says so", len(names()) == 14, names)
    rig.menu(T, 0, 2)
    rig.idle(P)
    ok, show = play("g1f3 g8f6 f3g1 f6g8 g1f3 g8f6 f3g1 f6g8".split(), "Nf3 Nf6 Ng1 Ng8 Nf3 Nf6 Ng1 Ng8")
    check("the position for the third time: a draw", ok and says() == ("Draw: 3 times", "Nobody wins"), lambda: (show(), says()))
    rig.menu(T, 0, 2)
    rig.idle(P)
    ok, show = play("b1c3 d7d5 e2e3 c8f5 g1e2".split(), "Nc3 d5 e3 Bf5 Nge2")
    check("two knights may go there: which one is said", ok, show)

    # ---- the program's moves
    rig.menu(T, 0, 0)
    rig.idle(P)
    for level, most in ((0, 12), (1, 60), (2, 25)):
        rig.menu(T, 1, level)
        rig.idle(P)
        n = len(names())
        for m in {0: ("a2a3", "b2b3"), 1: ("h2h3",), 2: ("c2c3",)}[level]:
            t0 = s.word(s.sym["JIFFIES"])
            s.type(m)
            rig.wait(lambda: len(names()) == n + 2, 400, 10)
            took = (s.word(s.sym["JIFFIES"]) - t0 & 0xFFFF) / 50
            n += 2
            rig.idle(P)
            check("level %d: it answers after %.1f s: %s" % (level, took, names()[-1]), len(names()) == n and took < most and says()[0].startswith("White"),
                  lambda: (names(), says()))
    rig.push(T, "Hint", 0)
    rig.wait(lambda: says()[0] not in ("A moment...", "White to move"), 200)
    rig.idle(P)
    check("Hint: a move, and its man is chosen", re.match(r"[NBRQK]?[a-h]?[1-8]?x?[a-h][1-8]|O-O", says()[0]) and rig.var(P, "DESKCHES", "g_sel") != 0x80, says)
    rig.push(T, "Now", 0)
    rig.wait(lambda: len(names()) >= n + 2, 400)
    rig.idle(P)
    check("Now: it moves for the user, and answers", len(names()) == n + 2, names)
    rig.menu(T, 1, 3)
    rig.menu(T, 0, 1)
    ok = rig.wait(lambda: len(names()) == 1, 400)
    rig.idle(P)
    check("I am black: it begins, from its book at once; black is below", ok and says()[0].startswith("Black") and rig.var(P, "DESKCHES", "g_flip") == 1, lambda: (names(), says()))
    first = names()[0]
    reply = {"e4": "a7a6", "d4": "a7a6", "c4": "a7a6", "Nf3": "a7a6"}[first]
    x, y = where(reply[:2], True)
    rig.click(x, y)
    rig.idle(P)
    x, y = where(reply[2:], True)
    rig.click(x, y)
    s.frames(150)
    check("two clicks on the board that is turned; it thinks", len(names()) == 2 and says()[0] == "It thinks...", lambda: (names(), says()))
    rig.push(T, "Now", 0)
    ok = rig.wait(lambda: len(names()) == 3, 40)
    check("Now, while it thinks: it moves at once", ok, lambda: (names(), says()))
    rig.idle(P)
    was = (rows(), names())
    # ---- kept, and the other modes
    rig.close(T, 100)
    check("closed", rig.wait(lambda: not rig.data(P), 40))
    k = rig.col()
    rig.click((320 // k - 15 + 2 + 1) * k, 194, 300)
    rig.start(T)
    rig.wait(lambda: rig.win(T))
    rig.idle(P)
    rig.brim(P, "DESKCHES")             # (while it sleeps: its stack is where the kernel says)
    check("begun again on a desktop in Mode 0: the game goes on where it was", s.cpc.mode == 0 and (rows(), names()) == was, lambda: (rows(), names(), was))
    rig.shot("mode0")
    x, y, w = rig.win(T)[:3]
    rig.click((x + w - 5) * rig.col(), y + 4, 200)
    k = rig.col()
    rig.click((320 // k - 15 + 4 + 1) * k, 194, 400)
    rig.idle(P)
    check("taken to one in Mode 2: the same", s.cpc.mode == 2 and (rows(), names()) == was, lambda: (s.cpc.mode, rows(), names()))
    rig.shot("mode2")
    # ---- a mate that it has to find: white has a rook more, black's king is shut in
    rig.menu(T, 0, 2)
    rig.idle(P)
    at = place()
    fen = "6k1/5ppp/8/8/8/8/5PPP/3R2K1"
    m = bytearray(b"\0" * 128)
    for r, row in enumerate(fen.split("/")):
        f = 0
        for c in row:
            if c.isdigit():
                f += int(c)
            else:
                s.cpc.write_ram(at + (7 - r) * 16 + f, bytes([1 + "PNBRQK".index(c.upper()) + (8 if c.islower() else 0)]))
                m[(7 - r) * 16 + f] = 1
                f += 1
    for q in range(128):
        if not q & 0x88 and not m[q]:
            s.cpc.write_ram(at + q, b"\0")
    s.cpc.write_ram(at + 787, b"\0")        # (nobody may castle; the kings' squares)
    s.cpc.write_ram(at + 792, b"\6")
    s.cpc.write_ram(at + 800, b"\x76")
    rig.push(T, "Now", 0)
    rig.wait(lambda: says()[0] == "Checkmate", 400)
    ok = check("a mate in one: it finds it", says() == ("Checkmate", "White wins") and names() == ["Rd8#"], lambda: (says(), names(), rows(),
               [(n, rig.var(P, "DESKCHES", n)) for n in ("g_thinks", "g_drop", "ch_depth", "ch_value", "g_over", "g_me", "g_level", "ch_stop")], rig.controls(T)))
    if not ok:
        rig.shot("nomate")
    left = rig.margin(P, "DESKCHES", 41)
    check("its stack never came near its data: %d bytes untouched" % left, left > 80)
    rig.close(T, 100)
    check("closed", rig.wait(lambda: not rig.data(P), 40))


def main():
    if "window" not in sys.argv:
        engine()
    if "engine" not in sys.argv:
        window(next((a for a in sys.argv[1:] if a not in ("engine", "window")), None))
    print("chess: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
