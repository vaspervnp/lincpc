#!/usr/bin/env python3
"""lcs - a C# compiler for LinCPC programs.

    tools/lcs.py prog.cs [more.cs ...] [-o PROG] [-L DIR ...] [--pages N] [--stack N] [--cpp FILE] [-S]
    tools/lcs.py app.csproj [-o PROG] [-p NAME=VALUE ...] ...        (or a directory with one in it, or
                                                                      nothing at all, in such a directory)

It runs on the PC and writes a LinCPC executable (format LX), as tools/lcc.py
does for C++: the C# source is checked and turned into C++ (tools/cs), and
lcc.py compiles that, together with the runtime in sdk/cs/csrt.cpp, to Z80
code. Nothing is interpreted on the CPC and there is no .NET there.

    more.cs     a program may be several files: all of them are compiled
    app.csproj  a project file of .NET (.csproj, .proj) says which files: every .cs file under its
                directory unless it says otherwise, and the projects it refers to as libraries. It
                names the program (AssemblyName) and may hold what the options below say
                (LinCPCPages ...). What is read of such a file: tools/cs/project.py
    -p N=V      a property for the project file, as with msbuild: -p Configuration=Debug
    -D NAME     a symbol for #if (LINCPC is always defined; a project adds its DefineConstants)
    -L DIR      a directory with libraries. "using Name;" for a namespace that
                nothing declares brings in the library Name: the file Name.cs
                (or the .cs files of a directory Name) beside the file that
                asks, in the directories of -L, or among the SDK's own
                (sdk/cs/lib). Of a library only what the program uses is
                compiled (tools/cs/names.py)
    --pages N   the program's private memory, in pages of 256 bytes: its heap
                and its stack (24 if nothing is said; all programs that run
                share 64)
    --stack N   bytes of that the heap leaves to the stack (512)
    --cpp FILE  keep the C++ that was made
    -S          keep the assembler as well (PROG.s)
    --gc-stress for the tests of lcs itself: the program collects its garbage
                before every allocation and spoils what it frees, so that a
                reference the collector does not see cannot go unnoticed

What it compiles of C# and of .NET's library, and what not yet, is in
docs/CSHARP.md.
"""
import argparse, glob, os, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cs import lex
from cs.lex import CsError
from cs.parse import parse
from cs.gen import Gen
from cs.project import Project, is_project, find_in


PRELUDE = os.path.join(ROOT, "sdk", "cs", "prelude.cs")
LIBS = os.path.join(ROOT, "sdk", "cs", "lib")             # the libraries of the SDK


def read(path):
    try:
        return open(path, encoding="utf-8-sig").read()
    except (OSError, UnicodeDecodeError) as e:
        raise CsError("cannot read the file: %s" % e, 0, path)


class Finder:
    """Looks for the library that a using line names (tools/cs/names.py asks)."""
    def __init__(self, dirs, sources):
        self.dirs = [os.path.abspath(d) for d in dirs]
        self.sources = {os.path.realpath(p) for p in sources}   # the program's own files are no library
        self.taken = set(self.sources)
        self.used = []                  # the directories libraries came from: their C headers are there

    def places(self, asker):
        out = []
        for d in [os.path.dirname(os.path.abspath(asker))] + self.dirs:
            if d not in out:
                out.append(d)
        return out

    def find(self, ns, asker):
        """The library for namespace ns, asked for by the file asker -> (where it is, its files that are
        new: [(unit, path)]), or None. For A.B.C that is A.B.C.cs (or a directory A.B.C), else A.B.cs, else
        A.cs: the first place that has one."""
        parts = ns.split(".")
        for k in range(len(parts), 0, -1):
            name = ".".join(parts[:k])
            for d in self.places(asker):
                where = os.path.join(d, name + ".cs")
                if os.path.isfile(where):
                    files = [where]
                else:
                    where = os.path.join(d, name)
                    files = sorted(glob.glob(os.path.join(where, "*.cs"))) if os.path.isdir(where) else []
                files = [f for f in files if os.path.realpath(f) not in self.sources]
                if not files:
                    continue
                new = []
                for f in files:
                    if os.path.realpath(f) in self.taken:
                        continue
                    self.taken.add(os.path.realpath(f))
                    new.append((parse(read(f), f), f))
                    if os.path.dirname(f) not in self.used:
                        self.used.append(os.path.dirname(f))
                return where, new
        return None

    def looked(self, ns, asker):
        return "; looked in " + ", ".join(self.places(asker))


def translate(paths, reserve=512, stress=False, checks=True, libdirs=(), project=None, defines=()):
    """The C# program in the files at paths (or of the project) -> (C++ text, the directories its
    sources and libraries came from)."""
    if isinstance(paths, str):
        paths = [paths]
    symbols = set(lex.DEFINES) | set(defines)
    libs, fileopts = [], {}
    if project is None:
        units = [(parse(read(p), p, symbols), p) for p in paths]
    else:
        units = []

        def take(proj, into, group):
            """The files of a project, and its <Using> items as one more: they see what the project says."""
            mine = symbols | proj.defines
            for f in proj.sources:
                into.append((parse(read(f), f, mine), f))
                fileopts[f] = (group, proj.spaces)
            text = proj.usings_text()
            if text:                    # (what goes wrong in them is the project file's)
                into.append((parse(text, proj.path, mine), proj.path))
                fileopts[proj.path] = (group, proj.spaces)

        take(project, units, "program")
        if not project.sources:
            raise CsError("the project has no .cs files", 0, project.path)
        for ref in project.all_refs():  # the projects it refers to are libraries: what is used of them is compiled
            if not ref.sources:
                raise CsError("the project has no .cs files", 0, ref.path)
            take(ref, libs, ref.path)
    lex.DEFINES = symbols               # (for the libraries that using lines bring in later)
    lib = parse(open(PRELUDE, encoding="utf-8").read(), PRELUDE, set())    # the library's classes written in C#
    own = [p for _, p in units] + [p for _, p in libs]
    finder = Finder(list(libdirs) + [LIBS], own)
    gen = Gen(units[0][0], units[0][1], reserve, stress, lib=lib, lib_path=PRELUDE, checks=checks, more=units[1:],
              finder=finder, libs=libs, fileopts=fileopts)
    dirs = []
    for d in [os.path.dirname(os.path.abspath(p)) for p in own]:
        if d not in dirs:
            dirs.append(d)
    return gen.run(), dirs + [d for d in finder.used if d not in dirs]


def the_project(sources, given):
    """The project the command line means, if it means one: a project file, a directory that has one,
    or nothing at all in such a directory."""
    if not sources:
        if not any(is_project(f) for f in os.listdir(".")):
            sys.exit("lcs: what shall be compiled? A .cs file (or several), a project file (.csproj), or a "
                     "directory with one in it")
        return Project(find_in("."), given)
    if len(sources) == 1 and os.path.isdir(sources[0]):
        return Project(find_in(sources[0]), given)
    if any(is_project(f) for f in sources):
        if len(sources) > 1:
            sys.exit("lcs: a project file stands alone: it says itself which files belong to it")
        return Project(sources[0], given)
    return None


def main():
    ap = argparse.ArgumentParser(description="C# compiler for LinCPC")
    ap.add_argument("source", nargs="*")
    ap.add_argument("-o", dest="out")
    ap.add_argument("-L", dest="libdirs", action="append", default=[], help="a directory with libraries")
    ap.add_argument("-p", dest="props", action="append", default=[], metavar="NAME=VALUE",
                    help="a property for the project file")
    ap.add_argument("-D", dest="defines", action="append", default=[], metavar="NAME", help="a symbol for #if")
    ap.add_argument("--pages", type=int)
    ap.add_argument("--stack", type=int)
    ap.add_argument("--cpp")
    ap.add_argument("-S", action="store_true")
    ap.add_argument("--unchecked", action="store_true")
    ap.add_argument("--fast", action="store_true",
                    help="loops are left as they were compiled: a larger program (a tenth or so), and a faster one")
    ap.add_argument("--gc-stress", action="store_true", help=argparse.SUPPRESS)
    a = ap.parse_intermixed_args()      # (files and options in any order: lcs a.cs -o A b.cs)
    for d in a.libdirs:
        if not os.path.isdir(d):
            sys.exit("lcs: -L %s: there is no such directory" % d)
    given = {}
    for text in a.props:
        name, eq, value = text.partition("=")
        if not eq or not name.strip():
            sys.exit("lcs: -p %s: a property is given as NAME=VALUE" % text)
        given[name.strip()] = value
    for name in a.defines:
        if not name.isidentifier():
            sys.exit("lcs: -D %s: a symbol is a name" % name)
    proj, first = None, a.source[0] if a.source else "."

    def where(e):                       # the file an error is in: by its name, or from the project's directory
        if not e.path:
            return os.path.basename(first)
        if proj is not None and not os.path.isdir(e.path):
            return os.path.relpath(e.path, proj.dir)
        return os.path.basename(os.path.abspath(e.path))

    try:
        proj = the_project(a.source, given)
        if proj is not None:
            first = proj.path
            if not proj.program:
                raise CsError("this project is a library (its OutputType is not Exe): lcs makes programs, and "
                              "compiles a library into the program whose project refers to it "
                              "(<ProjectReference>)", 0, proj.path)
            pages = a.pages or proj.number("LinCPCPages", 1, 48) or 24
            stack = a.stack or proj.number("LinCPCStack", 128, 8192) or 512
            fast, unchecked = a.fast or proj.on("LinCPCFast"), a.unchecked or proj.on("LinCPCUnchecked")
            out = a.out or proj.assembly.upper()
        else:
            pages, stack, fast, unchecked = a.pages or 24, a.stack or 512, a.fast, a.unchecked
            out = a.out or os.path.splitext(os.path.basename(first))[0].upper()
        cpp, used = translate(a.source, stack, a.gc_stress, not unchecked, a.libdirs, proj, a.defines)
    except CsError as e:
        sys.exit("%s: error: %s" % ("%s(%d)" % (where(e), e.line) if e.line else where(e), e.msg))
    with tempfile.TemporaryDirectory() as tmp:
        src = a.cpp or os.path.join(tmp, os.path.splitext(os.path.basename(first))[0] + ".cpp")
        open(src, "w").write(cpp)
        cmd = [sys.executable, os.path.join(ROOT, "tools", "lcc.py"), src, "-o", out, "--pages", str(pages),
               "-I", os.path.join(ROOT, "sdk", "cs"),
               "--map-base", proj.dir if proj is not None else os.path.dirname(os.path.abspath(first))] + \
              (["-S"] if a.S else [])
        for d in used:                  # a C header named by [DllImport("name.h")]: beside the file that names it
            cmd += ["-I", d]
        # code that is repeated becomes routines (lcc.py, outline): everywhere, or outside loops only
        cmd += [] if fast or os.environ.get("LCS_MODE") == "fast" else ["--small"]
        r = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
        if r.returncode:
            keep = os.path.splitext(out)[0] + ".lcs.cpp"
            open(keep, "w").write(cpp)
            sys.exit("lcs: the C++ compiler did not take what lcs made of %s. That is a fault of lcs, not of the "
                     "program;\nthe C++ is kept in %s. It said:\n%s" % (os.path.basename(first), keep, r.stdout.strip()))
        print(r.stdout.strip().split("\n")[-1])


if __name__ == "__main__":
    main()
