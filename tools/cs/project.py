r"""A .NET project file (.csproj, or any .proj of that kind), as far as lcs has a use for it.

    <Project Sdk="Microsoft.NET.Sdk">
      <PropertyGroup>
        <OutputType>Exe</OutputType>
        <TargetFramework>net10.0</TargetFramework>
        <ImplicitUsings>enable</ImplicitUsings>
        <AssemblyName>stock</AssemblyName>
        <LinCPCPages>32</LinCPCPages>
      </PropertyGroup>
      <ItemGroup>
        <ProjectReference Include="../money/Money.csproj" />
      </ItemGroup>
    </Project>

What is read, the way MSBuild reads it (properties first, then items):

  the files        every .cs file under the project's directory (not bin, obj and directories whose name
                   begins with a dot), as the SDK takes them; <Compile Include="..." /> adds files,
                   <Compile Remove="..." /> takes some out, both with * ? and **;
                   <EnableDefaultCompileItems>false: only the ones that are included. A project without
                   Sdk="..." (the old kind) has the files it lists
  OutputType       Exe: a program. Anything else is a library: lcs compiles it into the program that
                   refers to it, and makes nothing of it alone
  AssemblyName     the name of the program (the project file's, if it is not said)
  ImplicitUsings   enable: the files see System, System.IO, System.Linq ... without a using line. If
                   not, they do not: as in .NET
  <Using Include="X" /> (Static="true", Alias="Y")   a using line for every file of the project;
  <Using Remove="X" />   one implicit namespace less
  DefineConstants  symbols for #if. LINCPC is always defined here (and never by .NET)
  <ProjectReference Include="..\lib\Lib.csproj" />   another project, a library: of its classes the
                   program gets what it uses
  LinCPCPages, LinCPCStack, LinCPCFast, LinCPCUnchecked   what --pages, --stack, --fast and --unchecked
                   say on the command line. MSBuild does not know them and does not mind
  <Import Project="common.props" />   that file's properties and items, as if they stood here
  Condition="..."  on a group, a property or an item: 'a' == 'b', 'a' != 'b', Exists('file'), and, or, !
                   and brackets. $(LinCPC) is true here and nothing under .NET, so
                   Condition="'$(LinCPC)' == 'true'" marks what is for LinCPC alone, and != what is not
  $(Name)          a property: one of the file's, or MSBuildProjectName, MSBuildProjectDirectory,
                   MSBuildThisFileDirectory, Configuration (Release, unless -p Configuration=... says
                   otherwise)

What cannot be: <PackageReference> and <Reference> (there is no NuGet and no assembly here: what a
program uses is source, its own or a library's), and they are refused by name. Everything else in a
project file (the target framework, nullable, the language version, packaging ...) decides nothing
here and is passed over, as MSBuild passes over what it does not know.
"""
import glob, os, re
import xml.etree.ElementTree as ET

from .lex import CsError
from .names import IMPLICIT

EXTENSIONS = (".csproj", ".proj")


def is_project(path):
    return path.lower().endswith(EXTENSIONS)


def find_in(directory):
    """The project file of a directory: the one there is."""
    found = sorted(f for f in os.listdir(directory) if is_project(f))
    if not found:
        raise CsError("there is no project file (.csproj) in this directory", 0, directory)
    if len(found) > 1:
        raise CsError("there are %d project files here (%s): say which" % (len(found), ", ".join(found)), 0, directory)
    return os.path.join(directory, found[0])


class Project:
    def __init__(self, path, given=None, chain=()):
        """path: the project file. given: properties from the command line (-p Name=Value), which win.
        chain: the projects that led here through their references (a circle of them is a mistake)."""
        self.path = os.path.abspath(path)
        self.dir = os.path.dirname(self.path)
        self.name = os.path.splitext(os.path.basename(self.path))[0]
        self.given = dict(given or {})
        if os.path.realpath(self.path) in chain:
            self.err("the projects refer to each other in a circle")
        try:
            root = ET.parse(self.path).getroot()
        except OSError as e:
            raise CsError("cannot read the project file: %s" % (e.strerror or e), 0, self.path)
        except ET.ParseError as e:
            raise CsError("the project file is not well-formed XML: %s" % e.msg, e.position[0], self.path)
        if self.tag(root) != "Project":
            self.err("this is not a project file: its outermost element is <%s>, not <Project>" % self.tag(root))
        self.sdk = bool(root.get("Sdk")) or any(self.tag(e) == "Sdk" or (self.tag(e) == "Import" and e.get("Sdk"))
                                                 for e in root)
        self.props = {"LinCPC": "true", "Configuration": "Release", "MSBuildProjectName": self.name,
                      "MSBuildProjectFile": os.path.basename(self.path), "MSBuildProjectFullPath": self.path,
                      "MSBuildProjectDirectory": self.dir, "MSBuildThisFileDirectory": self.dir + os.sep,
                      "MSBuildProjectExtension": os.path.splitext(self.path)[1]}
        self.props.update(self.given)
        groups = self.flatten(root, self.dir, ())
        for here, e in groups:          # the properties, in the order they stand in
            if self.tag(e) == "PropertyGroup" and self.holds(e, here):
                for p in e:
                    name = self.tag(p)
                    if name not in self.given and self.holds(p, here):
                        self.props[name] = self.expand(p.text or "", p).strip()
        files = self.default_files() if self.sdk and not self.off("EnableDefaultCompileItems") else []
        self.usings, self.less, refs = [], set(), []
        for here, e in groups:          # then the items
            if self.tag(e) != "ItemGroup" or not self.holds(e, here):
                continue
            for item in e:
                kind = self.tag(item)
                if not self.holds(item, here):
                    continue
                if kind in ("PackageReference", "Reference"):
                    what = "a NuGet package" if kind == "PackageReference" else "an assembly"
                    self.err("<%s Include=\"%s\">: %s cannot be used here. What a program uses is source: its "
                             "own files, a library (sdk/cs/lib, or one of your own), or another project "
                             "(<ProjectReference>)" % (kind, item.get("Include", ""), what), item)
                if kind == "Compile":
                    if item.get("Include") is not None:
                        got = self.files(item.get("Include"), here, item)
                        if not got and not re.search(r"[*?]", self.expand(item.get("Include"), item)):
                            self.err("<Compile Include=\"%s\">: there is no such file" % item.get("Include"), item)
                        gone = set(self.files(item.get("Exclude"), here, item)) if item.get("Exclude") else set()
                        files += [f for f in got if f not in files and f not in gone]
                    if item.get("Remove") is not None:
                        gone = set(self.files(item.get("Remove"), here, item))
                        files = [f for f in files if f not in gone]
                elif kind == "Using":
                    for name in self.words(item.get("Remove"), item):
                        self.less.add(name)
                        self.usings = [u for u in self.usings if u[0] != name]
                    for name in self.words(item.get("Include"), item):
                        if not re.fullmatch(r"[A-Za-z_]\w*(\.[A-Za-z_]\w*)*", name):
                            self.err("<Using Include=\"%s\">: that is not the name of a namespace or a type" % name, item)
                        alias = self.expand(item.get("Alias") or "", item).strip()
                        static = self.expand(item.get("Static") or "", item).strip().lower() == "true"
                        self.usings.append((name, static, alias))
                elif kind == "ProjectReference":
                    for name in self.words(item.get("Include"), item):
                        refs.append((os.path.normpath(os.path.join(here, name.replace("\\", os.sep))), item))
        self.sources = sorted(files, key=lambda f: os.path.relpath(f, self.dir).lower())
        self.program = self.props.get("OutputType", "").strip().lower() in ("exe", "winexe")
        self.assembly = self.props.get("AssemblyName", "").strip() or self.name
        on = self.props.get("ImplicitUsings", "").strip().lower() in ("enable", "true")
        self.spaces = tuple(ns for ns in IMPLICIT if ns not in self.less) if on else ()
        self.defines = set(w for w in re.split(r"[;,\s]+", self.props.get("DefineConstants", "")) if w)
        self.refs = []
        seen = chain + (os.path.realpath(self.path),)
        for where, item in refs:
            if not os.path.isfile(where):
                self.err("<ProjectReference Include=\"%s\">: there is no such project file" % item.get("Include"), item)
            if not any(os.path.samefile(where, r.path) for r in self.refs):
                self.refs.append(Project(where, self.given, seen))

    # ---- what the project says, for lcs ----
    def number(self, name, low, high):
        """A property that is a number (LinCPCPages ...), or None if the project does not say."""
        text = self.props.get(name, "").strip()
        if not text:
            return None
        if not text.isdigit() or not low <= int(text) <= high:
            self.err("<%s>%s</%s>: a number from %d to %d is meant" % (name, text, name, low, high))
        return int(text)

    def on(self, name):
        return self.props.get(name, "").strip().lower() in ("true", "enable", "yes", "1")

    def off(self, name):
        return self.props.get(name, "").strip().lower() in ("false", "disable", "no", "0")

    def all_refs(self):
        """The projects this one refers to, and theirs, each once."""
        out = []
        for r in self.refs:
            for p in [r] + r.all_refs():
                if not any(os.path.samefile(p.path, q.path) for q in out):
                    out.append(p)
        return out

    def usings_text(self):
        """The <Using> items as the C# they stand for (MSBuild writes such a file too: GlobalUsings.g.cs)."""
        lines = []
        for name, static, alias in self.usings:
            lines.append("global using %s%s%s;" % ("static " if static else "", alias + " = " if alias else "", name))
        return "\n".join(lines) + "\n" if lines else ""

    # ---- reading ----
    def err(self, msg, at=None):
        raise CsError(msg, 0, self.path)

    @staticmethod
    def tag(e):
        return e.tag.split("}")[-1] if isinstance(e.tag, str) else ""

    def flatten(self, root, here, seen):
        """The groups of the file in their order, with what it imports in its place: [(directory, element)]."""
        out = []
        for e in root:
            kind = self.tag(e)
            if kind in ("PropertyGroup", "ItemGroup"):
                out.append((here, e))
            elif kind == "Import" and e.get("Project") and not e.get("Sdk"):
                out.append((here, e))           # (looked at when its turn comes: its condition may use properties)
        flat = []
        for where, e in out:
            if self.tag(e) != "Import":
                flat.append((where, e))
                continue
            # an import is read with the properties that are known where it stands
            for w, g in flat:
                if self.tag(g) == "PropertyGroup" and self.holds(g, w):
                    for p in g:
                        if self.tag(p) not in self.given and self.holds(p, w):
                            self.props[self.tag(p)] = self.expand(p.text or "", p).strip()
            if not self.holds(e, where):
                continue
            path = os.path.normpath(os.path.join(where, self.expand(e.get("Project"), e).replace("\\", os.sep)))
            if os.path.realpath(path) in seen:
                self.err("<Import Project=\"%s\">: the files import each other in a circle" % e.get("Project"))
            try:
                other = ET.parse(path).getroot()
            except OSError:
                self.err("<Import Project=\"%s\">: there is no such file" % e.get("Project"))
            except ET.ParseError as x:
                raise CsError("the file is not well-formed XML: %s" % x.msg, x.position[0], path)
            flat += self.flatten(other, os.path.dirname(path), seen + (os.path.realpath(path),))
        return flat

    def expand(self, text, at=None):
        """$(Name) -> what the property holds (nothing, if there is none: as MSBuild has it)."""
        if "$([" in text or "@(" in text or "%(" in text:
            self.err("\"%s\": lcs reads $(Name) in a project file, not MSBuild's functions, lists @(...) or "
                     "metadata %%(...)" % text.strip())
        return re.sub(r"\$\((\w+)\)", lambda m: self.props.get(m.group(1), ""), text)

    def words(self, text, at=None):
        return [w.strip() for w in self.expand(text or "", at).split(";") if w.strip()]

    def holds(self, e, here):
        cond = e.get("Condition")
        return True if cond is None else self.condition(cond, here)

    def condition(self, text, here):
        toks = re.findall(r"'[^']*'|==|!=|[()!]|[^\s()!=']+", self.expand(text))
        at = [0]
        fail = lambda: self.err("Condition=\"%s\": lcs understands 'a' == 'b', 'a' != 'b', Exists('file'), and, "
                                "or, ! and brackets in a condition, and not this one" % text)
        peek = lambda: toks[at[0]] if at[0] < len(toks) else None

        def take():
            at[0] += 1
            return toks[at[0] - 1]

        def value(t):
            return t[1:-1] if t.startswith("'") else t

        def one():
            t = peek()
            if t is None:
                fail()
            take()
            if t == "!":
                return not one()
            if t == "(":
                v = either()
                if peek() != ")":
                    fail()
                take()
                return v
            if t.lower() == "exists" and peek() == "(":
                take()
                name = value(take()) if peek() not in (None, ")") else ""
                if peek() != ")":
                    fail()
                take()
                return os.path.exists(os.path.join(here, name.replace("\\", os.sep)))
            if t in (")", "==", "!=") or t.lower() in ("and", "or"):
                fail()
            if peek() in ("==", "!="):
                op = take()
                if peek() is None or peek() in ("(", ")", "!", "==", "!="):
                    fail()
                other = value(take())
                same = value(t).lower() == other.lower()        # (MSBuild compares texts without regard to case)
                return same if op == "==" else not same
            if value(t).lower() in ("true", "false"):
                return value(t).lower() == "true"
            fail()

        def both():
            v = one()
            while peek() is not None and peek().lower() == "and":
                take()
                w = one()
                v = v and w
            return v

        def either():
            v = both()
            while peek() is not None and peek().lower() == "or":
                take()
                w = both()
                v = v or w
            return v

        v = either()
        if peek() is not None:
            fail()
        return v

    def default_files(self):
        """Every .cs file under the project's directory, as the SDK takes them."""
        out = []
        for base, dirs, names in os.walk(self.dir):
            top = os.path.samefile(base, self.dir)
            dirs[:] = sorted(d for d in dirs if not d.startswith(".") and not (top and d.lower() in ("bin", "obj")))
            out += [os.path.join(base, n) for n in sorted(names) if n.lower().endswith(".cs")]
        return out

    def files(self, patterns, here, at=None):
        """The files a list of patterns names (a;b, with * ? and **), in order."""
        out = []
        for w in self.words(patterns, at):
            pattern = os.path.join(here, w.replace("\\", os.sep))
            for f in sorted(glob.glob(pattern, recursive=True)):
                f = os.path.normpath(f)
                if os.path.isfile(f) and f not in out:
                    out.append(f)
        return out
