#!/usr/bin/env python3
"""pccs - a C# program for LinCPC, built and run on the PC with .NET 10 (plan item 49).

    tools/pccs.py SOURCE.cs ... -o build/pc/NAME [-D SYMBOL ...] [--data DIR=/cpc/path ...] [--run] [-- ARGS]
    tools/pccs.py SOURCE.cs ... -o build/pc/NAME --rid win-x64     (or osx-arm64, osx-x64, linux-x64)

The same sources as for tools/lcs.py. They are compiled by .NET itself, with sdk/cs/pc in place of
sdk/cs/lib: LinCPC, LinCPC.Graphics (the screen in a window at twice the CPC's size, Avalonia),
LinCPC.Audio (a simple AY through PulseAudio). The project goes to the output directory, NAME.csproj,
and the program to its bin/; `global using` aliases send the program's File, Directory, FileStream,
StreamReader, StreamWriter and Environment through LinCPC.Pc (sdk/cs/pc/Files.cs), so the paths it
names are under the CPC's root, OUT/cpcroot, unless $LINCPC_ROOT says otherwise.

--data DIR=/usr/share/x copies the files of DIR there, in small letters as linpk installs them.
--rid publishes it for another system, with .NET inside (self-contained): OUT/RID/, to copy to that
machine with its cpcroot. The sound is the system's own there (sdk/cs/pc/AudioOut.cs).
--run runs it afterwards (with what follows --). The PC's dotnet is the one on the PATH, or
~/.dotnet/dotnet. Avalonia comes from NuGet (version AVALONIA); once fetched it is in the cache.
"""
import os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PCLIB = os.path.join(ROOT, "sdk", "cs", "pc")
AVALONIA = "11.3.22"
ALIASES = ["File", "Directory", "FileStream", "StreamReader", "StreamWriter", "Environment"]


def dotnet():
    for exe in (shutil.which("dotnet"), os.path.expanduser("~/.dotnet/dotnet")):
        if exe and os.path.exists(exe):
            return exe
    sys.exit("pccs: no dotnet (.NET 10) on this PC")


def project(name, sources, defines):
    comp = "\n".join('    <Compile Include="%s" />' % os.path.abspath(s) for s in sources)
    lib = "\n".join('    <Compile Include="%s" />' % os.path.join(PCLIB, f)
                    for f in sorted(os.listdir(PCLIB)) if f.endswith(".cs"))
    using = "\n".join('    <Using Include="LinCPC.Pc.%s" Alias="%s" />' % (a, a) for a in ALIASES)
    return """<Project Sdk="Microsoft.NET.Sdk">
  <!-- made by tools/pccs.py: a LinCPC C# program on .NET 10 -->
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net10.0</TargetFramework>
    <AssemblyName>%s</AssemblyName>
    <RootNamespace>%s</RootNamespace>
    <Nullable>disable</Nullable>
    <ImplicitUsings>enable</ImplicitUsings>
    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <WarningLevel>0</WarningLevel>
    <NoWarn>$(NoWarn);CS0162;CS0168;CS0169;CS0219;CS0414;CS0649;CS8981;CA1416</NoWarn>
    <DefineConstants>$(DefineConstants);LINCPC_PC%s</DefineConstants>
    <InvariantGlobalization>true</InvariantGlobalization>
    <StartupObject>LinCPC.Pc.Boot</StartupObject>
  </PropertyGroup>
  <ItemGroup>
%s
%s
  </ItemGroup>
  <ItemGroup>
%s
  </ItemGroup>
  <ItemGroup>
    <PackageReference Include="Avalonia.Desktop" Version="%s" />
  </ItemGroup>
</Project>
""" % (name, name, "".join(";" + d for d in defines), comp, lib, using, AVALONIA)


def main():
    args = sys.argv[1:]
    rest = []
    if "--" in args:
        rest = args[args.index("--") + 1:]
        args = args[:args.index("--")]
    out, defines, data, run, sources, rid = None, [], [], False, [], None
    i = 0
    while i < len(args):
        a = args[i]
        if a == "-o":
            out = args[i + 1]
            i += 1
        elif a == "-D":
            defines.append(args[i + 1])
            i += 1
        elif a == "--data":
            data.append(args[i + 1])
            i += 1
        elif a == "--rid":
            rid = args[i + 1]
            i += 1
        elif a == "--run":
            run = True
        elif a.endswith(".cs"):
            sources.append(a)
        else:
            sys.exit("pccs: what is %s?\n%s" % (a, __doc__))
        i += 1
    if not sources or not out:
        sys.exit(__doc__)
    out = os.path.abspath(out)
    name = os.path.basename(out.rstrip("/"))
    os.makedirs(out, exist_ok=True)
    proj = os.path.join(out, name + ".csproj")
    text = project(name, sources, defines)
    if not os.path.exists(proj) or open(proj).read() != text:
        open(proj, "w").write(text)
    root = os.environ.get("LINCPC_ROOT") or os.path.join(out, "cpcroot")
    for d in data:
        src, dest = d.split("=", 1)
        target = os.path.join(root, dest.strip("/"))
        os.makedirs(target, exist_ok=True)
        for f in sorted(os.listdir(src)):
            if os.path.isfile(os.path.join(src, f)):
                shutil.copyfile(os.path.join(src, f), os.path.join(target, f.lower()))
    os.makedirs(root, exist_ok=True)
    if rid:
        dest = os.path.join(out, rid)
        r = subprocess.run([dotnet(), "publish", proj, "-c", "Release", "-r", rid, "--self-contained", "-o", dest,
                            "-nologo", "-v", "q", "-clp:NoSummary;ErrorsOnly"], capture_output=True, text=True)
        if r.returncode:
            sys.exit("pccs: dotnet publish failed:\n" + r.stdout + r.stderr)
        shutil.copytree(root, os.path.join(dest, "cpcroot"), dirs_exist_ok=True)
        print("pccs: %s for %s in %s (with its cpcroot beside it)" % (name, rid, dest))
        return
    r = subprocess.run([dotnet(), "build", proj, "-c", "Release", "-o", os.path.join(out, "bin"), "-nologo",
                        "-v", "q", "-clp:NoSummary;ErrorsOnly"], capture_output=True, text=True)
    if r.returncode:
        sys.exit("pccs: dotnet build failed:\n" + r.stdout + r.stderr)
    print("pccs: %s built: %s" % (name, os.path.join(out, "bin", name + ".dll")))
    if run:
        env = dict(os.environ, LINCPC_ROOT=root)
        sys.exit(subprocess.run([dotnet(), os.path.join(out, "bin", name + ".dll")] + rest, env=env).returncode)


if __name__ == "__main__":
    main()
