#!/usr/bin/env python3
"""mkman - the manual of LinCPC in one file, for man (sdk/man, plan item 230).

    python3 tools/mkman.py build/man/man.db

sdk/man/pages.txt has the pages: a line @NAME[,ALIAS...]<TAB>GROUP<TAB>TITLE, then the text, a paragraph a line; a line
that begins with a space stays as it is; WHAT<TAB>TEXT is an option and what it does. The file made of it begins with
a line for each page, by groups: NAMES<TAB>GROUP<TAB>TITLE<TAB>PLACE<TAB>LENGTH, then an empty one, then the texts, and
PLACE counts from the first of them.
"""
import os, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GROUPS = ["shell", "files", "text", "processes", "users", "system", "network", "programs", "languages", "desktop"]


def pages(path=os.path.join(ROOT, "sdk", "man", "pages.txt")):
    """[(names, group, title, text)], and an error in words for whoever writes them"""
    out, seen = [], set()
    for n, line in enumerate(open(path, encoding="ascii"), 1):
        line = line.rstrip("\n")
        if line.startswith("@"):
            part = line[1:].split("\t")
            if len(part) != 3 or part[1] not in GROUPS or not part[2] or len(part[2]) > 50:
                sys.exit("%s:%d: @NAME<TAB>GROUP<TAB>TITLE is wanted (a title of 50 letters)" % (path, n))
            for name in part[0].split(","):
                if name in seen:
                    sys.exit("%s:%d: %s is there twice" % (path, n, name))
                seen.add(name)
            out.append((part[0], part[1], part[2], []))
        else:
            if len(line) > 900 or line[:1] == " " and len(line) > 76 or line.count("\t") > 1:
                sys.exit("%s:%d: too long, or two TABs" % (path, n))
            out[-1][3].append(line)
    return [(a, b, c, "\n".join(d).strip("\n") + "\n") for a, b, c, d in out]


def make(all_):
    index, texts, at = [], [], 0
    for names, group, title, text in sorted(all_, key=lambda p: (GROUPS.index(p[1]), p[0])):
        index.append("%s\t%s\t%s\t%d\t%d\n" % (names, group, title, at, len(text)))
        texts.append(text)
        at += len(text)
    return ("".join(index) + "\n" + "".join(texts)).encode("ascii")


if __name__ == "__main__":
    data = make(pages())
    if len(data) > 64000:
        sys.exit("mkman: %d bytes: a file has 64K at most" % len(data))
    os.makedirs(os.path.dirname(sys.argv[1]), exist_ok=True)
    open(sys.argv[1], "wb").write(data)
    print("mkman: %d pages, %d bytes" % (len(pages()), len(data)))
