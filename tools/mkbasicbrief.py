#!/usr/bin/env python3
"""SuperBASIC in some nine thousand letters, for the assistant of LinCPC Bridge (plan item 256): of each word how it is written and
what it does, out of sdk/sb/help.src by way of build/sb/help.txt, and one program.

    python3 tools/mkbasicbrief.py build/sb/help.txt bridge/LinCPC.Bridge/Assistant/superbasic.txt
"""
import os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def brief(text):
    out, seen = [], set()
    for l in text.split("\n"):
        f = l.split("\t")
        if len(f) == 3 and (f[1], f[2]) not in seen:
            seen.add((f[1], f[2]))
            out.append(f[1] + "\t" + f[2])
    program = open(os.path.join(ROOT, "sdk", "sb", "examples", "guess.sb")).read().strip()
    return "How it is written, a TAB, what it does:\n" + "\n".join(out) + "\n\nA program:\n" + program + "\n"


if __name__ == "__main__":
    open(sys.argv[2], "w").write(brief(open(sys.argv[1]).read()))
