#!/usr/bin/env python3
"""Test `code`, the editor for projects (sdk/code), its helpers and the PC's build server.

    python3 tests/code.py [pc] [emu]       (or: make test-code; nothing said: both)

pc   on this PC, without an emulator:
     - the text of the editor (sdk/code/text.cpp) against a list of strings, after
       random changes that make it pass 64K, fill its table and write it out again
       (tests/code/fuzz.cpp, built with g++);
     - the editor itself built with g++ for Linux, on a pseudo-terminal: typing,
       indenting, the keys that move, cut, copy and paste, find, go to a line,
       save, save as, the question when changes would be lost, the file list,
       the menu, new projects of the three kinds;
     - tools/rbuildd.py, the build server: C# and C++ projects, a file, what the
       compilers say, and the requests it must refuse.
emu  in the headless emulator (it wants a RAM expansion: CPCEMU_DIR=build/cpcemu576):
     code, codemk and rbuild installed from their own disc with its script; a
     source of 527 lines opened, walked, searched, changed and saved; a file of
     40K, larger than the editor's memory, changed at both ends and saved, and
     both files compared on the PC; a new C++ project built with cc and run; a
     mistake in it, and the editor at its line with the compiler's words; what
     the build said; a C# project, which wants the PC and says so; and rbuild's
     request carried to tools/rbuildd.py and its answer back, the program built
     on the PC then running in LinCPC; and a C# project built in LinCPC by csc
     (from its own disc), run, and a mistake in it found.
"""
import os, random, re, shutil, socket, subprocess, sys, tempfile, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
sys.path.insert(0, os.path.join(ROOT, "tests", "code"))
BUILD = os.path.join(ROOT, "build", "codetest")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


# ---- on the PC ---------------------------------------------------------------------------------
def pc():
    from term import Program, UP, DOWN, LEFT, RIGHT, DEL, ESC, ctrl
    os.makedirs(BUILD, exist_ok=True)
    fuzz, host = os.path.join(BUILD, "fuzz"), os.path.join(BUILD, "code")
    for src, out in (("tests/code/fuzz.cpp", fuzz), ("sdk/code/code.cpp", host)):
        r = subprocess.run(["g++", "-funsigned-char", "-O1", "-w", "-I", "sdk/code", "-o", out, src], cwd=ROOT,
                           stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if not check("g++ builds %s" % src, r.returncode == 0, r.stdout):
            return
    for seed in (1, 2, 3):
        r = subprocess.run([fuzz, "300000", str(seed)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        check("the text against a list of strings, seed %d: %s" % (seed, r.stdout.strip()[:110]),
              r.returncode == 0 and r.stdout.startswith("ok"), r.stdout)

    work = tempfile.mkdtemp(prefix="codetest")
    env = dict(os.environ, HOME=work)

    def start(*args, cwd=work, cols=80, rows=24):
        return Program([host] + list(args), cwd=cwd, cols=cols, rows=rows, env=env)

    def file(name):
        return open(os.path.join(work, name)).read()

    try:
        # typing, indenting, saving
        open(os.path.join(work, "a.cpp"), "w").write("int main()\n{\n    return 0;\n}\n")
        p = start("a.cpp")
        scr = p.screen
        check("a file opens with its name on top and the keys at the bottom",
              "a.cpp" in scr.line(0) and scr.line(1) == "int main()" and "ESC menu" in scr.line(23)
              and scr.inverse_on(0).startswith("code"), scr.text)
        p.keys(DOWN * 2 + ctrl("E"))
        check("the cursor goes where the keys say", "Ln 3 Col 14" in scr.line(0) and (scr.r, scr.c) == (3, 13), scr.text)
        p.keys("\r"); p.type("if (a) {"); p.keys("\r"); p.type("b();"); p.keys("\r"); p.type("}")
        check("a new line is as far in as the one before, four more behind a {, a } goes back",
              scr.lines()[3:7] == ["    return 0;", "    if (a) {", "        b();", "    }"], scr.text)
        check("a changed text has a * on top", "a.cpp *" in scr.line(0), scr.text)
        p.keys(ctrl("S"))
        check("CTRL+S saves", file("a.cpp") == "int main()\n{\n    return 0;\n    if (a) {\n        b();\n    }\n}\n"
              and "Saved: 7 lines" in scr.line(23) and "*" not in scr.line(0), scr.text)
        # backspace, delete, joining lines, tab
        p.keys(ctrl("A") + "\x7f")
        check("BACKSPACE at the start of a line joins it to the one before",
              scr.line(5) == "        b();    }" and "Ln 5 Col 13" in scr.line(0), scr.text)
        p.keys(DEL * 4)
        check("DEL takes the character under the cursor", scr.line(5) == "        b();}", scr.text)
        p.keys(ctrl("A") + DEL + "\t")
        check("TAB is blanks to the next column that 4 divides", scr.line(5) == " " * 11 + "b();}" and "Col 5" in scr.line(0),
              scr.text)
        p.keys(RIGHT * 4 + "\x7f")
        check("BACKSPACE in front of the text goes back four columns", scr.line(5) == " " * 7 + "b();}", scr.text)
        # cut, copy, paste
        p.keys(ctrl("T") + ctrl("X") + ctrl("X"))
        check("CTRL+X cuts lines", scr.lines()[1:3] == ["    return 0;", "    if (a) {"] and "Ln 1" in scr.line(0), scr.text)
        p.keys(DOWN + DOWN + ctrl("V"))
        check("CTRL+V puts the cut lines in above the cursor",
              scr.lines()[1:7] == ["    return 0;", "    if (a) {", "int main()", "{", " " * 7 + "b();}", "}"], scr.text)
        p.keys(ctrl("T") + ctrl("C") + ctrl("C") + ctrl("Z") + ctrl("V"))
        check("CTRL+C copies lines and goes down, CTRL+Z goes to the end",
              scr.lines()[6:9] == ["    return 0;", "    if (a) {", "}"], scr.text)
        # find, go to a line
        p.keys(ctrl("T") + ctrl("F")); p.type("main\r")
        check("CTRL+F finds", "Ln 3 Col 5" in scr.line(0), scr.text)
        p.keys(ctrl("N"))
        check("CTRL+N finds the next, round the end", "Ln 3 Col 5" in scr.line(0) and "Not found" not in scr.line(23),
              scr.text)
        p.keys(ctrl("F")); p.type("\x7f\x7f\x7f\x7fnothing\r")
        check("what is not there is not found", "Not found" in scr.line(23), scr.text)
        p.keys(ctrl("G")); p.type("5\r")
        check("CTRL+G goes to a line", "Ln 5 Col 1" in scr.line(0), scr.text)
        # leaving with changes, save as
        p.keys(ctrl("Q"))
        check("CTRL+Q asks about the changes", "Save the changes?" in scr.line(23), scr.text)
        p.keys(ESC)
        check("ESC stays", p.proc.poll() is None and "*" in scr.line(0), scr.text)
        p.keys(ESC); p.keys("W"); p.type("\x7f" * 5 + "b.cpp\r")
        check("save as", os.path.exists(os.path.join(work, "b.cpp")) and file("a.cpp").count("\n") == 7
              and "b.cpp" in scr.line(0) and file("b.cpp").startswith("    return 0;\n    if (a) {\nint main()"), scr.text)
        p.keys(ctrl("Q"))
        check("CTRL+Q leaves when nothing is changed", p.ended() == 0)
        p.close()
        # characters of several bytes (UTF-8): a column each
        open(os.path.join(work, "u.txt"), "w", encoding="utf-8").write("\u03b1\u03b2\u03b3\nabcdef\n")
        p = start("u.txt")
        scr = p.screen
        p.keys(ctrl("E"))
        check("UTF-8: a Greek line shows a character a column, the cursor behind it",
              scr.line(1) == "\u03b1\u03b2\u03b3" and "Ln 1 Col 4" in scr.line(0) and (scr.r, scr.c) == (1, 3), scr.text)
        p.type("\u03b4")
        p.keys(LEFT * 2)
        check("typed, and the cursor keys go by characters", scr.line(1) == "\u03b1\u03b2\u03b3\u03b4"
              and "Col 3" in scr.line(0), scr.text)
        p.keys(DEL + "\x7f")
        p.type("\u03c9")
        check("DEL and BACKSPACE take whole characters, one goes in between",
              scr.line(1) == "\u03b1\u03c9\u03b4" and "Col 3" in scr.line(0), scr.text)
        p.keys(DOWN)
        check("down keeps the column", "Ln 2 Col 3" in scr.line(0) and (scr.r, scr.c) == (2, 2), scr.text)
        p.keys(ctrl("S") + ctrl("Q"))
        check("and it is saved as UTF-8", open(os.path.join(work, "u.txt"), encoding="utf-8").read()
              == "\u03b1\u03c9\u03b4\nabcdef\n" and p.ended() == 0, scr.text)
        p.close()
        # a long text: the screen moves with the cursor
        open(os.path.join(work, "long.txt"), "w").write("".join("line %d\n" % i for i in range(1, 301)))
        p = start("long.txt")
        scr = p.screen
        p.keys(DOWN * 23)
        check("the text moves up a line when the cursor leaves the screen at the bottom",
              scr.line(1) == "line 3" and scr.line(22) == "line 24" and (scr.r, scr.c) == (22, 0), scr.text)
        p.keys(ctrl("D"))
        check("CTRL+D: a screen down", scr.line(1) == "line 24" and "Ln 45" in scr.line(0), scr.text)
        p.keys(ctrl("Z"))
        check("the end of the text stands at the bottom", scr.line(22) == "line 300" and "Ln 300" in scr.line(0), scr.text)
        p.keys(ctrl("U") + ctrl("U"))
        check("CTRL+U: a screen up", "Ln 258" in scr.line(0) and scr.line(scr.r) == "line 258", scr.text)
        p.keys(ctrl("T"))
        check("CTRL+T: the top", scr.line(1) == "line 1" and (scr.r, scr.c) == (1, 0), scr.text)
        p.keys(ctrl("E")); p.type("x" * 100)
        check("a long line moves the screen sideways",
              "Col 107" in scr.line(0) and scr.line(1).startswith("x" * 26) and scr.c < 80, scr.text)
        p.keys(ctrl("Q") + "n")
        check("N: leaves without saving", p.ended() == 0 and file("long.txt").startswith("line 1\nline 2\n"))
        p.close()
        # the file list
        os.makedirs(os.path.join(work, "dir"), exist_ok=True)
        p = start("a.cpp")
        scr = p.screen
        p.keys(ctrl("O"))
        names = [l.strip() for l in scr.lines()[1:6]]
        check("CTRL+O lists the directory: .., directories, files", names[:3] == ["../", "dir/", "a.cpp"], scr.text)
        p.keys(DOWN * 3 + "\r")
        check("RETURN opens a file", "b.cpp" in scr.line(0) and scr.line(1) == "    return 0;", scr.text)
        p.keys(ctrl("O") + DOWN + "\r" + "n"); p.type("c.txt\r"); p.type("hello"); p.keys(ctrl("S"))
        check("a new file in another directory", open(os.path.join(work, "dir", "c.txt")).read() == "hello\n", scr.text)
        p.keys(ESC)
        check("ESC shows the commands", "the commands" in scr.line(0) and any("New project" in l for l in scr.lines()),
              scr.text)
        p.keys(ESC + ctrl("Q"))
        p.ended()
        p.close()
        # new projects
        for kind, name, made in (("1", "Hello", ("Hello.cproj", "main.cpp")), ("2", "Big", ("Big.cproj", "main.cpp")),
                                 ("3", "Here", ("Here.csproj", "Program.cs")), ("4", "Sharp", ("Sharp.csproj", "Program.cs"))):
            p = start()
            scr = p.screen
            p.keys(ESC + "N" + kind); p.type(name + "\r")
            d = os.path.join(work, name)
            proj = open(os.path.join(d, made[0])).read() if os.path.exists(os.path.join(d, made[0])) else ""
            first = open(os.path.join(d, made[1])).read() if os.path.exists(os.path.join(d, made[1])) else ""
            ok = made[0] in scr.line(0) and made[1] in scr.line(0) and "Hello from %s!" % name in first
            ok = ok and "<AssemblyName>%s</AssemblyName>" % name.lower() in proj
            ok = ok and (("<Compiler>cc</Compiler>" if kind == "1" else "<Compiler>pc</Compiler>") in proj if kind < "3"
                         else "Microsoft.NET.Sdk" in proj and (("<Compiler>csc</Compiler>" in proj) == (kind == "3")))
            check("a new project (%s): %s and %s" % (("C++, cc", "C++ on the PC", "C#, csc", "C# on the PC")[int(kind) - 1],
                                                    made[0], made[1]),
                  ok, scr.text)
            p.keys(ctrl("Q"))
            p.ended()
            p.close()
        p = start("Hello")
        check("code DIRECTORY opens its project", "Hello.cproj: main.cpp" in p.screen.line(0), p.screen.text)
        p.keys(ctrl("Q")); p.close()
        p = start("Sharp/Sharp.csproj")
        check("code PROJECT opens its Program.cs", "Sharp.csproj: Program.cs" in p.screen.line(0), p.screen.text)
        p.keys(ctrl("Q")); p.close()
        p = start(cols=38, rows=10)
        check("a window of 38 x 10", "ESC" in p.screen.line(9) and p.screen.unknown == [], p.screen.text)
        p.keys(ESC)
        check("the commands in a window", "save as" in p.screen.text(), p.screen.text)
        p.keys(ESC + ctrl("Q")); p.close()
    finally:
        shutil.rmtree(work, ignore_errors=True)

    # the build server
    import rbuildd

    def ask(target, files):
        data = b"RBUILD 1 %s\n" % target.encode()
        for name, body in files.items():
            body = body.encode()
            data += b"F %s %d\n" % (name.encode(), len(body)) + body
        data += b"E\n"
        lines, at = data.split(b"\n"), [0]
        buf = [data]

        def read_line():
            i = buf[0].index(b"\n")
            line, buf[0] = buf[0][:i], buf[0][i + 1:]
            return line.decode()

        def read_bytes(n):
            out, buf[0] = buf[0][:n], buf[0][n:]
            return out
        out, log = rbuildd.serve(read_line, read_bytes)
        m = re.match(rb"M (\d+)\n", out)
        said = out[m.end():m.end() + int(m.group(1))].decode()
        rest = out[m.end() + int(m.group(1)):]
        prog = re.match(rb"P - (\d+)\n", rest)
        mp = re.search(rb"P \.map (\d+)\n", rest)
        ask.map = rest[mp.end():mp.end() + int(mp.group(1))].decode() if mp else None
        return said, (rest[prog.end():prog.end() + int(prog.group(1))] if prog else None), int(rest.split()[-1])

    proj = '<Project Sdk="Microsoft.NET.Sdk">\n<PropertyGroup><OutputType>Exe</OutputType><AssemblyName>hi</AssemblyName></PropertyGroup>\n</Project>\n'
    said, prog, st = ask("Hi.csproj", {"Hi.csproj": proj, "Program.cs": 'System.Console.WriteLine(Two.It());\n',
                                       "Lib/Two.cs": "static class Two { public static int It() => 2; }\n"})
    check("rbuildd builds a C# project of two files: %s" % said.strip(), st == 0 and prog and prog[:2] == b"LX"
          and said.startswith("hi:"), said)
    mp = ask.map or ""
    check("and sends its map, with the project's names of the files",
          "\nF Program.cs\n" in mp and "\nF Lib/Two.cs\n" in mp and "rbuild" not in mp and "/tmp" not in mp, mp[:300])
    said, prog, st = ask("Hi.csproj", {"Hi.csproj": proj, "Program.cs": "Console.WriteLine(1 + );\n"})
    check("what lcs says comes back: %s" % said.strip(), st == 1 and prog is None and said.startswith("Program.cs(1): error"),
          said)
    said, prog, st = ask("t.cproj", {"t.cproj": "<Project><PropertyGroup><LinCPCPages>8</LinCPCPages></PropertyGroup></Project>",
                                     "main.cpp": '#include "x.h"\nint main() { return X; }\n', "x.h": "#define X 3\n"})
    check("rbuildd builds a C++ project: %s" % said.strip(), st == 0 and prog[:2] == b"LX" and "8 pages" in said, said)
    said, prog, st = ask("q.cpp", {"q.cpp": "int main() { return y; }\n"})
    check("what lcc says comes back: %s" % said.strip(), st == 1 and "q.cpp:1:" in said, said)
    for target, files, why in (("../q.cpp", {"q.cpp": ""}, "file name"), ("q.cs", {"/etc/x.cs": ""}, "file name"),
                               ("q.cs", {"a/../../x.cs": ""}, "file name"), ("q.cs", {"r.cs": ""}, "was not sent"),
                               ("q.txt", {"q.txt": ""}, "not a project")):
        said, prog, st = ask(target, files)
        check("rbuildd refuses %s %s" % (target, list(files)), st == 1 and prog is None and why in said, said)


# ---- in the emulator ---------------------------------------------------------------------------
CRASH = """#include <stdio.h>

int down(int n)
{
    int pad[16];
    pad[0] = n;
    return down(n + 1) + pad[0];
}

int main(int argc, char **argv)
{
    printf("going down\\n");
    return down(1);
}
"""
CRASH_FIRST, CRASH_CALL = 6, 7         # the first line of down, where Stack overflow. finds it; the line that calls it


def emu():
    import cpctest
    import cc as cctest
    import rbuildd
    from cpctest import K_UP, K_DOWN, K_LEFT, K_RIGHT
    for f in ("dist/lincpc-code.dsk", "build/gamesdisc/SNAKE.CPP"):
        if not os.path.exists(os.path.join(ROOT, f)):
            sys.exit("FAIL: %s is missing: run make first" % f)
    os.makedirs(BUILD, exist_ok=True)
    # the editor comes from the code disc, with cpk (and cc with it); the test's files are on a disc of
    # their own, which the editor also saves to
    dsk = os.path.join(BUILD, "code.dsk")
    if os.path.exists(dsk):
        os.remove(dsk)
    subprocess.run(["iDSK", dsk, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    # cdb, the debugger, is taken out after the install and comes back from a disc of its own: the RAM has
    # no room for it as well as for the 80K that the test writes (it comes in for the part that debugs, and goes again)
    cdbdsk = os.path.join(BUILD, "cdb.dsk")
    if os.path.exists(cdbdsk):
        os.remove(cdbdsk)
    subprocess.run(["iDSK", cdbdsk, "-n"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    subprocess.run(["iDSK", cdbdsk, "-i", os.path.join(ROOT, "build", "code", "CDB"), "-t", "2"],
                   stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
    big = "".join("%04d %s\n" % (i, "abcdefghij" * (i % 7 + 1)) for i in range(1, 801))     # 40K, 800 lines
    work = tempfile.mkdtemp(prefix="codetest")

    def put(name, data, disc=dsk):
        """A file onto the disc. A text is filled up to whole records of 128 bytes with #1A, as CP/M has it
        (LinCPC leaves that out when it reads the file); what iDSK would fill them with is zeros."""
        if not isinstance(data, bytes):
            data = data.encode()
            data += b"\x1a" * (-len(data) % 128)
        path = os.path.join(work, name)
        open(path, "wb").write(data)
        subprocess.run(["iDSK", disc, "-i", path, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

    def get(name, disc):
        """A file of the disc in the drive, as the machine left it (the emulator keeps what it writes in memory)."""
        open(disc, "wb").write(s.cpc.disc_image())
        here = os.path.join(work, "got")
        shutil.rmtree(here, ignore_errors=True)
        os.makedirs(here)
        subprocess.run(["iDSK", disc, "-g", name.upper()], cwd=here, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        path = os.path.join(here, name.upper())
        # (iDSK -g gives whole blocks for an extent that uses all 16 of its blocks, the record count
        # notwithstanding: what was never written there is #E5; then CP/M's #1A padding)
        return open(path, "rb").read().rstrip(b"\xe5").rstrip(b"\x1a") if os.path.exists(path) else None

    shutil.copy(os.path.join(ROOT, "build", "gamesdisc", "SNAKE.CPP"), os.path.join(work, "snake.cpp"))
    subprocess.run(["iDSK", dsk, "-i", os.path.join(work, "snake.cpp"), "-t", "2"], stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL, check=True)
    put("big.txt", big)
    put("crash.cpp", CRASH)
    snake = open(os.path.join(ROOT, "sdk", "examples", "snake.cpp")).read()

    s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
    ok = cctest.cpk(s, "code", disc=os.path.join(ROOT, "dist", "lincpc-code.dsk"), back=dsk)
    check("cpk installs code, and cc that it needs, from the code disc",
          ok and cctest.until(s, "ls /usr/bin/cc /usr/bin/code; rm /usr/bin/cdb", "inst"), s.text)
    s.line("clear; cp /media/fd0/snake.cpp /root/snake.cpp; cp /media/fd0/big.txt /root/big.txt; echo copied")
    s.wait_for("copied", 3000)

    def top():
        return s.screen()[1]

    def where():
        m = re.search(r"Ln (\d+) Col (\d+)", top())
        return (int(m.group(1)), int(m.group(2))) if m else None

    def idle(quiet=25, limit=6000):
        """Until the editor waits for a key: the screen has not changed for a while."""
        s.settle(quiet=quiet, limit=limit)

    def wait(test, frames=6000, step=5):
        for _ in range(0, frames, step):
            if test():
                return True
            s.frames(step)
        return test()

    def text_rows():
        return s.screen()[2:24]

    def bottom():
        return s.screen()[24]

    # a source of 527 lines
    s.line("clear; code snake.cpp", settle=0)
    t0 = s.cpc.frames if hasattr(s.cpc, "frames") else None
    ok = wait(lambda: where() == (1, 1))
    idle()
    lines = snake.split("\n")
    check("code opens snake.cpp (%d lines)" % (len(lines) - 1), ok and text_rows()[0] == lines[0][:80].rstrip(), s.text)
    for i in range(25):
        s.press(K_DOWN); s.frames(3)
    idle()
    check("25 lines down: the text has moved up", where() == (26, 1) and text_rows()[0] == lines[4][:80].rstrip(), s.text)
    step = 1 + [l.startswith("int Game::step()") for l in lines].index(True)    # (its line in the file as it is now)
    s.ctrl("f"); s.frames(20); s.type("Game::step\n")
    ok = wait(lambda: where() == (step, 5), 3000)
    idle()
    check("CTRL+F finds Game::step on line %d" % step, ok and any(r.startswith("int Game::step()") for r in text_rows()), s.text)
    s.ctrl("e"); s.type(" // here"); idle()
    s.ctrl("t"); idle(); s.ctrl("x"); idle()
    s.ctrl("z"); idle(); s.ctrl("v"); idle()
    s.ctrl("s")
    check("the changes are saved", wait(lambda: "Saved: %d lines" % (len(lines) - 1) in bottom(), 3000), s.text)
    s.ctrl("q")
    wait(lambda: "root@lincpc" in s.text(), 1500)
    # a file larger than the editor's memory
    s.line("clear; code big.txt", settle=0)
    check("a file of 40K opens", wait(lambda: where() == (1, 1), 6000) and text_rows()[0] == "0001 " + "abcdefghij" * 2,
          s.text)
    idle()
    s.ctrl("e"); s.type(" first"); idle()
    s.ctrl("z"); idle()
    s.type("the end\n"); idle()
    s.ctrl("g"); s.frames(20); s.type("400\n"); idle()
    s.ctrl("x"); idle()
    s.ctrl("s")
    check("it is saved", wait(lambda: "Saved: 800 lines" in bottom(), 6000), s.text)
    s.ctrl("q")
    wait(lambda: "root@lincpc" in s.text(), 1500)
    s.line("clear; cp /root/snake.cpp /media/fd0/snake2.cpp; cp /root/big.txt /media/fd0/big2.txt; echo copied")
    s.wait_for("copied", 6000)
    s.line("umount /media/fd0"); s.settle()
    want = lines[1:-1]
    want.insert(len(lines) - 3, lines[0])            # (the first line, cut and put in above the last)
    want[step - 2] += " // here"
    got = get("snake2.cpp", dsk)
    check("snake.cpp as the editor saved it, on the PC", got == ("\n".join(want) + "\n").encode(),
          lambda: "\n".join(difflines(got, "\n".join(want) + "\n")))
    bl = big.split("\n")[:-1]
    bl[0] += " first"
    bl[-1] += "the end"
    bl.append("")
    del bl[399]
    got = get("big2.txt", dsk)
    check("big.txt as the editor saved it, on the PC", got == ("\n".join(bl) + "\n").encode(),
          lambda: "\n".join(difflines(got, "\n".join(bl) + "\n")))
    s.line("clear; mount /media/fd0"); s.settle()

    # a new C++ project, built with cc and run
    s.line("clear; mkdir /root/p; cd /root/p; code", settle=0)
    wait(lambda: where() is not None); idle()
    s.press(27); idle(); s.type("n"); idle(); s.type("1"); idle(); s.type("hello\n")
    check("a new C++ project", wait(lambda: "hello.cproj: main.cpp" in top(), 1500), s.text)
    idle()
    for i in range(5):
        s.press(K_DOWN); s.frames(3)
    s.ctrl("e"); s.type("\nprintf(\"%d arguments\\n\", argc - 1);"); idle()
    s.ctrl("b")
    check("CTRL+B builds it with cc", wait(lambda: "Built hello" in bottom(), 30000), s.text)
    idle()
    s.press(27); idle(); s.type("a"); idle(); s.type("one two\n"); idle()
    s.ctrl("r")
    ok = wait(lambda: "RETURN goes back" in s.text(), 3000)
    check("CTRL+R runs it, with the arguments it was given",
          ok and "Hello from hello!" in s.screen() and "2 arguments" in s.screen(), s.text)
    s.type("\n")
    check("RETURN: back in the editor, at its place", wait(lambda: where() == (7, 40), 3000), s.text)
    idle()
    s.ctrl("a"); s.type("x = ")
    s.ctrl("b")
    ok = wait(lambda: "main.cpp:7:" in bottom(), 30000)
    check("a mistake: the editor is at its line with what cc said (%s)" % bottom().strip(), ok and where() == (7, 1),
          s.text)
    idle()
    s.ctrl("l")
    ok = wait(lambda: "What the build said" in top(), 1500)
    idle()
    check("CTRL+L shows what the build said", ok and any("main.cpp:7:" in r for r in s.screen()), s.text)
    s.press(27); idle()
    s.ctrl("a"); s.press(127); idle()
    for i in range(4):
        s.press(127); s.frames(3)       # (the BACKSPACE above went to the line before: the line is as it was again)
    idle()
    s.ctrl("q"); s.frames(30)
    if "Save the changes" in bottom():
        s.type("n")
    wait(lambda: "root@lincpc" in s.text(), 1500)

    # a program that fails: the editor goes to the line where it was (codemk keeps its error output,
    # where turns the "at" line into the lines of PROG.map, which cc wrote beside the program)
    s.line("clear; cp /media/fd0/crash.cpp /root/p/hello/main.cpp; echo copied")
    s.wait_for("copied", 3000)
    s.line("clear; cd /root/p/hello; code", settle=0)
    wait(lambda: where() is not None); idle()
    s.ctrl("r")
    ok = wait(lambda: "RETURN goes back" in s.text(), 40000)
    check("CTRL+R: a program that recurses for ever ends with Stack overflow. and where it was",
          ok and "Stack overflow." in s.screen() and any(l.startswith("   at ") for l in s.screen()), s.text)
    s.type("\n")
    want = "Stopped at main.cpp:%d: in down" % CRASH_FIRST
    ok = wait(lambda: want in bottom(), 3000)
    idle()
    check("RETURN: the editor is at the line where it stopped (%s)" % bottom().strip(),
          ok and where() == (CRASH_FIRST, 1), s.text)
    s.ctrl("l")
    ok = wait(lambda: "What the build said" in top(), 1500)
    idle()
    check("CTRL+L shows the functions that called it, line %d" % CRASH_CALL,
          ok and any("main.cpp:%d: in down" % CRASH_CALL in r for r in s.screen()), s.text)
    s.press(27); idle()
    # Debug (ESC D): the program under cdb, with the map that cc wrote
    s.ctrl("q"); s.frames(30)
    wait(lambda: "root@lincpc" in s.text(), 1500)
    open(dsk, "wb").write(s.cpc.disc_image())          # (what was written to the code disc stays)
    s.line("umount /media/fd0"); s.settle()
    s.cpc.insert_disc(cdbdsk); s.frames(100)
    s.line("clear; mount /media/fd0; cp /media/fd0/cdb /usr/bin/cdb; chmod 755 /usr/bin/cdb; echo back")
    s.wait_for("back", 3000)
    s.line("umount /media/fd0"); s.settle()
    s.cpc.insert_disc(dsk); s.frames(100)
    s.line("clear; mount /media/fd0"); s.settle()
    s.line("clear; code", settle=0)
    wait(lambda: where() is not None); idle()
    s.press(27); idle(); s.type("d")
    ok = wait(lambda: any(r.rstrip() == "(cdb)" for r in s.screen()), 6000)
    check("ESC D: the program runs under cdb", ok, s.text)
    for cmd, want in (("break down", "Breakpoint 1 at main.cpp:%d" % CRASH_FIRST),
                      ("run", "Breakpoint 1, down () at main.cpp:%d" % CRASH_FIRST),
                      ("next", "return down(n + 1) + pad[0];"),
                      ("bt", "#1  main (")):
        s.line(cmd, settle=0)
        ok = wait(lambda: want in s.text(), 6000)
        s.frames(30)
        check("cdb: %s -> %s" % (cmd, want), ok, s.text)
    s.line("quit", settle=0)
    ok = wait(lambda: "RETURN goes back" in s.text(), 3000)
    s.type("\n")
    ok = ok and wait(lambda: where() is not None, 3000)
    idle()
    check("quit, RETURN: back in the editor", ok, s.text)
    s.ctrl("q"); s.frames(30)
    wait(lambda: "root@lincpc" in s.text(), 1500)
    s.line("clear; rm /usr/bin/cdb")    # (its 28K of RAM: csc wants them below)
    wait(lambda: "root@lincpc" in s.text(), 1500)
    s.line("clear; cd /root/p")

    # a C# project, which is built on the PC
    s.line("clear; code", settle=0)
    wait(lambda: where() is not None); idle()
    s.press(27); idle(); s.type("n"); idle(); s.type("4"); idle(); s.type("Sharp\n")
    check("a new C# project", wait(lambda: "Sharp.csproj: Program.cs" in top(), 1500), s.text)
    idle()
    s.ctrl("b")
    ok = wait(lambda: "where is the PC" in " ".join(s.screen()), 6000)
    idle()
    check("without a PC to build on, it says so", ok, s.text)
    s.ctrl("q")
    wait(lambda: "root@lincpc" in s.text(), 1500)
    # rbuild's request, carried to the PC; the answer, carried back
    s.line("clear; cd /root/p/Sharp; rbuild -w /root/req; echo rc=$?")
    s.wait_for("rc=", 3000)
    ok = "rc=0" in s.text()
    s.line("clear; cp /root/req /media/fd0/req; echo copied"); s.wait_for("copied", 3000)
    s.line("umount /media/fd0"); s.settle()
    req = get("req", dsk) or b""
    check("rbuild writes its request: %s" % req.split(b"\n")[0].decode(errors="replace"),
          ok and req.startswith(b"RBUILD 1 Sharp.csproj\n") and b"F Program.cs" in req, req[:200])
    buf = [req]

    def read_line():
        i = buf[0].index(b"\n")
        line, buf[0] = buf[0][:i], buf[0][i + 1:]
        return line.decode()

    def read_bytes(n):
        out, buf[0] = buf[0][:n], buf[0][n:]
        return out
    data, log = rbuildd.serve(read_line, read_bytes)
    check("rbuildd builds it: %s" % log, data.endswith(b"S 0\n"), data[:200])
    put("ans", data)
    s.cpc.insert_disc(dsk); s.frames(100)
    s.line("clear; mount /media/fd0; cp /media/fd0/ans /root/ans; rbuild -a /root/ans; echo rc=$?")
    ok = s.wait_for("rc=", 3000) and "rc=0" in s.text() and "sharp:" in s.text()
    s.line("clear; ./sharp")
    ok2 = s.wait_for("Hello from Sharp!", 3000)
    check("rbuild takes the answer: the program the PC built runs here", ok and ok2, s.text)
    # and the map: where finds the C# line of an address of it
    m = re.search(rb"P \.map (\d+)\n", data)
    mp = data[m.end():m.end() + int(m.group(1))].decode() if m else ""
    fno = [l.split()[1] for l in mp.split("\n") if l[:2] in ("F ", "S ")]
    row = next((l.split() for l in mp.split("\n")
                if l.startswith("l ") and fno[int(l.split()[2])] == "Program.cs"), None) if fno else None
    if row:
        s.line("clear; where sharp 0:%04x; echo rc=$?" % (int(row[1], 16) + 1))
        ok = s.wait_for("rc=", 3000) and ("Program.cs:%s:" % row[3]) in s.text()
    check("rbuild keeps the map too: where sharp gives Program.cs:%s" % (row[3] if row else "?"), bool(row) and ok,
          lambda: mp[:300] + "\n" + s.text())

    # a C# project built here, by csc (from its own disc). On a machine that has just booted: csc's code is
    # seven parts, each a run of up to 58 pages in a bank of its own, and here, without an SD card, every file
    # is in RAM too; between what the checks above leave behind there are not seven such runs
    if os.path.exists(os.path.join(ROOT, "dist", "lincpc-csc.dsk")):
        s = cctest.login(os.path.join(ROOT, "dist", "lincpc.dsk"))
        ok = cctest.cpk(s, "code", disc=os.path.join(ROOT, "dist", "lincpc-code.dsk")) and \
            cctest.cpk(s, "csc", disc=os.path.join(ROOT, "dist", "lincpc-csc.dsk"))
        check("cpk installs csc from its disc", ok, s.text)
        cctest.until(s, "rm /usr/bin/cpk; mkdir /root/p", "rmlp")
        s.line("clear; cd /root/p; code", settle=0)
        wait(lambda: where() is not None); idle()
        s.press(27); idle(); s.type("n"); idle(); s.type("3"); idle(); s.type("Here\n")
        check("a new C# project to be built here", wait(lambda: "Here.csproj: Program.cs" in top(), 1500), s.text)
        idle()
        s.ctrl("e")
        s.type("\nfor (int i = 1; i <= 3; i++)\nConsole.WriteLine($\"{i} x 7 = {i * 7}\");")
        idle()
        s.ctrl("r")
        ok = wait(lambda: "RETURN goes back" in s.text(), 60000)
        check("CTRL+R: csc and cc build it in LinCPC, and it runs",
              ok and "Hello from Here!" in s.screen() and "3 x 7 = 21" in s.screen(), s.text)
        s.type("\n")
        wait(lambda: where() is not None, 3000); idle()
        s.ctrl("a"); s.type("x")
        s.ctrl("b")
        ok = wait(lambda: "Program.cs(" in bottom(), 60000)
        check("a mistake in it: the editor is at its line with what csc said (%s)" % bottom().strip(), ok, s.text)
    shutil.rmtree(work, ignore_errors=True)


def difflines(got, want):
    import difflib
    got = (got or b"").decode(errors="replace").split("\n")
    return list(difflib.unified_diff(want.split("\n"), got, "wanted", "saved", lineterm="", n=1))[:30]


def main():
    what = sys.argv[1:] or ["pc", "emu"]
    if "pc" in what:
        pc()
    if "emu" in what:
        emu()
    print("code: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
