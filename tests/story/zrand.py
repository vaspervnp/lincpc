"""zrand - stories made at random, for the two interpreters to be held against each other (tests/story.py): routines of sums, tables,
things, texts, calls and branches that always end, with what they have printed at each step. Of tools/mkstory.py's lower half."""
import os, random, sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
from mkstory import Routine, Story, Ref, Var, SP

WORDS = "lamp sword troll mailbox a the It's nothing, (really)? 42% of \"this\" ~ {odd} CAPITALS MiXeD north-east thing:things".split()


def value(r):
    return r.choice([0, 1, 2, 3, 7, 255, 256, 32767, 32768, 65535, 65534, r.randrange(65536), r.randrange(256), r.randrange(20)])


def text(r, n=None):
    return " ".join(r.choice(WORDS) for _ in range(n or r.randrange(1, 9))) + r.choice(["", "\n", ".", " "])


def story(seed, version, big=0):
    r = random.Random(seed)
    s = Story(version)
    s.globals = [value(r) for _ in range(40)]
    nprop, nfl = (31, 32) if version < 4 else (63, 48)
    names = ["o%d" % k for k in range(r.randrange(8, 30))]
    for p in range(1, nprop + 1):
        s.defaults[p] = value(r)
    for k, n in enumerate(names):
        props = {}
        for p in r.sample(range(1, nprop + 1), r.randrange(0, 7)):
            props[p] = bytes(r.randrange(256) for _ in range(r.choice([1, 2, 2, 2, 4, 8] + ([30, 64] if version > 3 else []))))
        s.thing(n, text(r, r.randrange(1, 4)).strip(), r.choice([None] + names[:k]) if k else None, r.sample(range(nfl), r.randrange(6)), props)
    plist = [t[4] for t in s.things]
    s.array("tab", [value(r) for _ in range(64)])
    s.array("byt", bytes(r.randrange(256) for _ in range(64)))
    s.array("pad", bytes(r.randrange(1, 3) + big))      # (what follows begins at any address)
    s.array("buf", bytes([40]) + bytes(60))
    s.array("par", bytes([8]) + bytes(40))
    s.array("out", bytes(600))
    for w in ("lamp", "sword", "mailbox", "north", "42", "x", "the", ",b", "nothing"):
        s.word(w)
    for _ in range(12):
        s.string(text(r))
    strings = list(s.strings)
    s.choose_abbrev(strings * 3 + [t[1] for t in s.things])
    nr = r.randrange(3, 9)
    arity = [r.randrange(0, 7) for _ in range(nr)]
    obj = lambda: r.randrange(1, len(names) + 1)

    def routine(k, name):
        nl = arity[k] if name != "main" else 0
        loc = nl + r.randrange(0, 8) if name != "main" else 0
        q = Routine(s, name, loc, [value(r) for _ in range(loc)])
        wr = lambda: Var(r.choice([16 + r.randrange(40)] * 2 + ([r.randrange(1, loc + 1)] * 3 if loc else [])))
        val = lambda: wr() if r.random() < .5 else value(r)

        def show(v):
            q.op("print_num", v)
            q.op("print_char", 32)

        def one(depth):
            c = r.randrange(38)
            if c < 8:
                v = wr()
                q.op(r.choice(["add", "sub", "mul", "or", "and"]), val(), val(), to=v)
                show(v)
            elif c == 8:
                v = wr()
                q.op(r.choice(["div", "mod"]), val(), r.choice([1, 2, 3, 7, 10, 65535, 65530, 300, 32768]), to=v)
                show(v)
            elif c == 9:
                q.op("push", val())
                q.op("push", val())
                q.op("sub", SP, SP, to=SP)
                v = wr()
                q.op("pull", v.n)
                show(v)
            elif c in (10, 11):
                v = wr()
                q.op(r.choice(["inc", "dec"]), v.n)
                show(v)
            elif c == 12:
                v = wr()
                q.op("loadw", Ref("array", "tab"), r.randrange(64), to=v)
                show(v)
                q.op("storew", Ref("array", "tab"), r.randrange(64), val())
                q.op("storeb", Ref("array", "byt"), r.randrange(64), val())
                q.op("loadb", Ref("array", "byt"), r.randrange(64), to=v)
                show(v)
            elif c < 18:                # a condition
                no, end = q.label(), q.label()
                w = r.randrange(7)
                how = {r.choice(["yes", "no"]): no}
                if w < 2: q.op("je", val(), *[val() for _ in range(r.randrange(1, 4))], **how)
                elif w == 2: q.op("jl", val(), val(), **how)
                elif w == 3: q.op("jg", val(), val(), **how)
                elif w == 4: q.op("jz", val(), **how)
                elif w == 5: q.op("test", val(), r.choice([1, 2, 3, 128, 255, value(r)]), **how)
                else: q.op(r.choice(["inc_chk", "dec_chk"]), wr().n, val(), **how)
                q.op("print", text="yes ")
                if depth < 3:
                    for _ in range(r.randrange(3)):
                        one(depth + 1)
                q.op("jump", end)
                q.at(no)
                q.op("print", text="no ")
                if depth < 3:
                    for _ in range(r.randrange(3)):
                        one(depth + 1)
                q.at(end)
            elif c == 18:
                q.op("print", text=text(r))
            elif c == 19:
                q.op("print_paddr", Ref("string", r.choice(strings)))
            elif c == 20:
                q.op("print_obj", obj())
                q.op("new_line")
            elif c == 21:
                o = obj()
                q.op(r.choice(["set_attr", "clear_attr"]), o, r.randrange(nfl))
                f = q.label()
                q.op("test_attr", o, r.randrange(nfl), no=f)
                q.op("print", text="flag ")
                q.at(f)
            elif c == 22:
                a, b = sorted(r.sample(range(1, len(names) + 1), 2))
                q.op("insert_obj", b, a) if r.random() < .8 else q.op("remove_obj", b)
            elif c == 23:
                o = obj()
                for w in ("get_child", "get_sibling"):
                    f = q.label()
                    v = wr()
                    q.op(w, o, to=v, **{r.choice(["yes", "no"]): f})
                    q.op("print", text="fell ")
                    q.at(f)
                    show(v)
                q.op("get_parent", o, to=v)
                show(v)
                f = q.label()
                q.op("jin", o, obj(), yes=f)
                q.op("print", text="not in ")
                q.at(f)
            elif c in (24, 25):
                o = obj()
                ps = [p for p, b in plist[o - 1].items()]
                small = [p for p, b in plist[o - 1].items() if len(b) in (1, 2)]
                v = wr()
                lacks = [p for p in range(1, nprop + 1) if p not in ps]
                q.op("get_prop", o, r.choice(small + lacks[:2]), to=v)
                show(v)
                p = r.choice(ps + lacks[:1])
                q.op("get_prop_addr", o, p, to=v)
                show(v)
                q.op("get_prop_len", v, to=v)
                show(v)
                q.op("get_next_prop", o, r.choice([0] + ps), to=v)
                show(v)
                if small:
                    q.op("put_prop", o, r.choice(small), val())
            elif c == 26:
                v = wr()
                q.op("random", r.choice([6, 100, 1000, 32767]), to=v)
                show(v)
            elif c == 27:
                v = wr()
                q.op("not", val(), to=v)
                show(v)
                q.op("load", v.n, to=wr())
                q.op("store", wr().n, val())
            elif c in (28, 29, 30, 31) and k + 1 < nr:
                t = r.randrange(k + 1, nr)
                n = r.randrange(0, min(arity[t], 3) + 1)
                if version >= 4 and r.random() < .5:
                    n = min(n, 1) if r.random() < .5 else r.randrange(0, 8)
                    w = {0: "call_1s", 1: "call_2s"}.get(n, "call_vs2")
                    if version >= 5 and r.random() < .4:
                        q.op(w.replace("s", "n") if w != "call_vs2" else "call_vn2", Ref("routine", "r%d" % t), *[val() for _ in range(n)])
                        return
                    v = wr()
                    q.op(w, Ref("routine", "r%d" % t), *[val() for _ in range(n)], to=v)
                else:
                    v = wr()
                    q.op("call_vs", Ref("routine", "r%d" % t), *[val() for _ in range(n)], to=v)
                show(v)
            elif c == 32 and depth < 2:     # a loop, counted in a table of its own
                top, end = q.label(), q.label()
                q.op("push", r.randrange(1, 4))
                q.at(top)
                one(3) if r.random() < .7 else None
                q.op("dec", 0)
                q.op("load", 0, to=SP)
                q.op("jg", SP, 0, yes=top)
                q.op("pull", wr().n)
            elif c == 33:
                q.op("output_stream", 3, Ref("array", "out"))
                q.op("print", text=text(r))
                q.op("print_num", val())
                q.op("output_stream", 65533)
                v = wr()
                q.op("loadw", Ref("array", "out"), 0, to=v)
                show(v)
                q.op("loadb", Ref("array", "out"), r.randrange(2, 9), to=v)
                show(v)
            elif c == 34 and version >= 5:
                v = wr()
                q.op(r.choice(["log_shift", "art_shift"]), val(), r.choice([0, 1, 5, 15, 65535, 65533, 65521]), to=v)
                show(v)
                f = q.label()
                q.op("check_arg_count", r.randrange(1, 8), yes=f)
                q.op("print", text="fewer ")
                q.at(f)
            elif c == 35 and version >= 5:
                q.op("copy_table", Ref("array", "byt"), Ref("array", "byt", r.randrange(20)), r.choice([0, 5, 30, 65536 - 30]))
                q.op("print_table", Ref("array", "buf", 20), 0, 1) if False else None
                q.op("encode_text", Ref("array", "buf", 2), r.randrange(1, 9), 0, Ref("array", "out"))
                v = wr()
                for a in range(3):
                    q.op("loadw", Ref("array", "out"), a, to=v)
                    show(v)
            elif c == 36 and version >= 4:
                v, f = wr(), q.label()
                if version >= 5 and r.random() < .5:
                    q.op("scan_table", val(), Ref("array", "byt"), r.randrange(1, 60), r.choice([1, 0x82, 3]), to=v, yes=f)
                else:
                    q.op("scan_table", val(), Ref("array", "tab"), r.randrange(1, 60), to=v, yes=f)
                q.op("print", text="not there ")
                q.at(f)
                show(v)
            elif c == 37 and version >= 5:
                v, f = wr(), q.label()
                q.op("save_undo", to=v)
                show(v)
                q.op("je", v, 2, yes=f)
                one(3)
                if r.random() < .5:
                    q.op("restore_undo", to=v)
                    show(v)
                q.at(f)
            else:
                q.op("new_line")
        for _ in range(r.randrange(4, 16)):
            one(0)
        if name == "main":
            for t in range(r.randrange(1, 4)):
                if version >= 5:
                    q.op("storeb", Ref("array", "buf"), 1, 0)
                    q.op("read", Ref("array", "buf"), Ref("array", "par"), to=Var(20))
                else:
                    q.op("read", Ref("array", "buf"), Ref("array", "par"))
                v = Var(21)
                for a in range(1, 33):
                    q.op("loadb", Ref("array", "par"), a, to=v)
                    show(v)
                one(0)
            f = q.label()
            q.op("verify", yes=f)
            q.op("print", text="bad sum ")
            q.at(f)
            q.op("quit")
        else:
            e = r.randrange(4)
            if e == 0: q.op("rtrue")
            elif e == 1: q.op("print_ret", text=text(r))
            elif e == 2:
                q.op("push", val())
                q.op("ret_popped")
            else: q.op("ret", val())
        s.routines.append(q)
    for k in range(nr):
        routine(k, "main" if k == 0 else "r%d" % k)
    return s.build(), [" ".join(r.choice(["lamp", "sword,mailbox", "North.", "42", "x", "the", ",b", "nothing", "zzz", "\"lamp\"", "mailboxes"]) for _ in range(r.randrange(0, 9)))[:39] for _ in range(4)]


if __name__ == "__main__":
    b, keys = story(int(sys.argv[1]), int(sys.argv[2]), int(sys.argv[4]) if len(sys.argv) > 4 else 0)
    open(sys.argv[3], "wb").write(b)
    open(sys.argv[3] + ".in", "w").write("\n".join(keys) + "\n")
