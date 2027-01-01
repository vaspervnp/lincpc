"""zbench - a long story whose turn goes through 120 of its 340 routines, all over its 120K: what the blocks of `story` cost
(tests/story.py). And one that only computes: what an instruction does."""
import os, random, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
from mkstory import Routine, Story, Ref, Var, SP


def turns(s, body):
    m = Routine(s, "main")
    s.array("buf", bytes([40]) + bytes(60))
    s.array("par", bytes([8]) + bytes(40))
    top = m.label()
    m.at(top)
    m.op("print", text="\n>")
    if s.version >= 5:
        m.op("storeb", Ref("array", "buf"), 1, 0)
        m.op("read", Ref("array", "buf"), Ref("array", "par"), to=Var(20))
    else:
        m.op("read", Ref("array", "buf"), Ref("array", "par"))
    body(m)
    m.op("print_num", Var(21))
    m.op("jump", top)
    return m


def wide(version=3, n=340, calls=120):
    r = random.Random(3)
    s = Story(version)
    s.globals = [0] * 40
    s.thing("hall", "The hall")
    s.word("go")
    s.globals[0] = Ref("thing", "hall")
    s.array("state", bytes(9000))
    s.array("seed", [0] * 4)
    step = Routine(s, "step", 2)
    step.op("loadw", Ref("array", "table"), Var(1), to=Var(2))
    step.op("call_vs", Var(2), Var(1), to=SP)
    step.op("ret_popped")

    def body(m):
        t = m.label()
        m.op("store", 22, calls)
        m.at(t)
        m.op("mul", Var(23), 181, to=Var(23))
        m.op("add", Var(23), 359, to=Var(23))
        m.op("and", Var(23), 0x7FFF, to=Var(24))
        m.op("mod", Var(24), n, to=Var(24))
        m.op("call_vs", Ref("routine", "step"), Var(24), to=Var(21))
        m.op("dec_chk", 22, 1, no=t)
    s.routines = [turns(s, body), step]
    for k in range(n):
        q = Routine(s, "r%d" % k, 3)
        for j in range(6):
            q.op("add", Var(1), r.randrange(200), to=Var(2))
            q.op("storeb", Ref("array", "state"), r.randrange(9000), Var(2))
            q.op("loadb", Ref("array", "state"), r.randrange(9000), to=Var(3))
            f = q.label()
            q.op("jl", Var(3), Var(2), yes=f)
            q.op("sub", Var(2), 1, to=Var(2))
            q.at(f)
        q.op("ret", Var(2))
        q.op("print", text=" ".join("filling" for _ in range(28)))      # (never said)
        s.routines.append(q)
    s.array("table", [Ref("routine", "r%d" % k) for k in range(n)])
    return s.build()


def sums(version=3, loops=1000):
    s = Story(version)
    s.globals = [0] * 40
    s.thing("hall", "The hall")
    s.word("go")
    s.globals[0] = 1
    one = Routine(s, "one", 3)
    one.op("add", Var(1), Var(2), to=Var(3))
    one.op("ret", Var(3))

    def body(m):                        # 8 instructions a loop
        t, a = m.label(), m.label()
        m.op("store", 22, loops)
        m.at(t)
        m.op("call_vs", Ref("routine", "one"), Var(22), 3, to=Var(21))
        m.op("loadw", Ref("array", "buf"), 2, to=SP)
        m.op("jz", SP, no=a)
        m.at(a)
        m.op("test_attr", 1, 5, yes=a)
        m.op("je", Var(21), 1, 2, yes=a)
        m.op("dec_chk", 22, 1, no=t)
    s.routines = [turns(s, body), one]
    return s.build()


if __name__ == "__main__":
    b = dict(wide=wide, sums=sums)[sys.argv[1]](int(sys.argv[2][-1]))
    open(sys.argv[2], "wb").write(b)
    print(len(b), "bytes, static memory from", b[14] << 8 | b[15])
