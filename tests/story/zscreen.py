"""zscreen - a story of version 5 for the screen of `story` (tests/story.py): an upper window, places in it, inverse letters, a box
that is left behind, single keys, cursor keys, a read with a time, and a page longer than the screen."""
import os, sys
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))), "tools"))
from mkstory import Routine, Story, Ref, Var, SP


def build():
    s = Story(5)
    s.globals = [0] * 30
    s.thing("hall", "The hall")
    s.word("go")
    s.array("buf", bytes([40]) + bytes(60))
    s.array("par", bytes([8]) + bytes(40))
    tick = Routine(s, "tick")
    tick.op("inc", 21)
    tick.op("print", text=".")
    l = tick.label()
    tick.op("je", Var(21), 3, yes=l)
    tick.op("rfalse")
    tick.at(l)
    tick.op("rtrue")
    m = Routine(s, "main")

    def up(line, col, text, inv=0):
        m.op("set_cursor", line, col)
        m.op("set_text_style", 1) if inv else None
        m.op("print", text=text)
        m.op("set_text_style", 0) if inv else None
    m.op("split_window", 3)
    m.op("set_window", 1)
    up(1, 1, "TOP LEFT", 1)
    up(2, 30, "middle")
    up(3, 70, "right")
    m.op("set_window", 0)
    m.op("print", text="Below. A key: ")
    m.op("read_char", 1, to=Var(20))
    m.op("print_num", Var(20))
    m.op("print", text=" Another: ")
    m.op("read_char", 1, to=Var(20))
    m.op("print_num", Var(20))
    m.op("new_line")
    m.op("split_window", 8)             # (a quotation: its lines stay when the window is small again)
    m.op("set_window", 1)
    up(6, 20, "  A box of words  ", 1)
    m.op("set_window", 0)
    m.op("split_window", 1)
    m.op("print", text="Timed: ")
    m.op("read_char", 1, 5, Ref("routine", "tick"), to=Var(20))
    m.op("print", text=" gave ")
    m.op("print_num", Var(20))
    m.op("new_line")
    for k in range(30):
        m.op("print", text="Line ")
        m.op("print_num", k)
        m.op("new_line")
    m.op("print", text="Type: ")
    m.op("storeb", Ref("array", "buf"), 1, 0)
    m.op("read", Ref("array", "buf"), Ref("array", "par"), to=Var(20))
    m.op("print_num", Var(20))
    m.op("print", text=" letters ")
    m.op("loadb", Ref("array", "buf"), 1, to=Var(20))
    m.op("print_num", Var(20))
    m.op("new_line")
    m.op("print_unicode", 0x3B1)
    m.op("print", text=" said.")
    m.op("quit")
    s.routines = [m, tick]
    return s.build()


if __name__ == "__main__":
    open(sys.argv[1], "wb").write(build())
