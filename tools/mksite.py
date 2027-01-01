#!/usr/bin/env python3
"""mksite - what the web site (web/, plan item 209) gives away: the discs, the ROMs, the packages.

    python3 tools/mksite.py dist/site            (make site, after make all)

    dist/site/files.json        the release, the files with their sizes and SHA-256, the packages
    dist/site/files/            the discs, the ROMs in a zip
    dist/site/repo/0.9.0/       the packages, as cpk asks for them

Copy the directory to the server, to where Site:Files points (web/README.md). The texts here are
English; the site has their Greek in web/LinCPC.Web/Lang/el.json, and tests/web.py looks for it.
"""
import glob, hashlib, json, os, re, shutil, sys, time, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIST = os.path.join(ROOT, "dist")
MORE, ROMS, PC = "More discs", "For ROM boards", "For your PC: LinCPC Bridge"
FILES = [
    ("lincpc.dsk", "The system", "The boot disc: LinCPC itself"),
    ("lincpc-test.dsk", MORE, "The test disc: does LinCPC work on your CPC, with its boards?"),
    ("lincpc-code.dsk", MORE, "cc, the C++ compiler that runs on the CPC, and the editor for projects with its debugger"),
    ("lincpc-csc.dsk", MORE, "csc, the C# compiler that runs on the CPC (with cc)"),
    ("lincpc-games.dsk", MORE, "Games: snake and comet, in C++ and in C#"),
    ("lincpc-games2.dsk", MORE, "Games: blocks, bricks and boxes; cpcrun, for the CPC's own games"),
    ("lincpc-vrouves.dsk", MORE, "The game Let's Go for Vrouves"),
    ("lincpc-apps.dsk", MORE, "The Markdown editor and curl"),
    ("lincpc-net.dsk", MORE, "A web browser and a mail program for the console"),
    ("lincpc-hdb.dsk", MORE, "HellenDB, a database"),
    ("lincpc-lang.dsk", MORE, "Languages of the console: Greek, Western and Central Europe"),
    ("lincpc-src.dsk", MORE, "Sources of sample programs, for cc"),
    ("lincpc-rom.dsk", ROMS, "The disc that goes with the ROMs"),
    ("lincpc-roms.zip", ROMS, "The ROM images, for an M4 Board or another ROM board"),
]
# the program on a PC that fetches web pages, maps and mail for the CPC (bridge/): those of them that "make bridge" and
# "make bridge-setup" have made
BRIDGE = [
    ("lincpc-bridge-setup.exe", PC, "Web pages, maps and mail for your CPC, by your own PC: Windows, with an installer"),
    ("lincpc-bridge-*-win-x64.zip", PC, "The same for Windows, without an installer"),
    ("lincpc-bridge-*-linux-x64.tar.gz", PC, "The same for Linux"),
    ("lincpc-bridge-*-osx-arm64.tar.gz", PC, "The same for a Mac with Apple's processor"),
    ("lincpc-bridge-*-osx-x64.tar.gz", PC, "The same for a Mac with Intel's processor"),
]


def packages(index):
    """(the groups' titles, the packages) of an INDEX and its further parts (pkmanager.md, section 3)"""
    titles, out, text, k = {}, [], "", 1
    while os.path.exists(index + (".%d" % k if k > 1 else "")):
        text += open(index + (".%d" % k if k > 1 else ""), encoding="latin-1").read() + "\n"
        k += 1
    for part in text.split("\n\n"):
        p = {}
        for line in part.split("\n"):
            if line[:2] == "T ":
                g, title = line[2:].split(" ", 1)
                titles[g] = title
            elif line[1:2] == " " and line[0] not in p:
                p[line[0]] = line[2:]
        if "P" in p:
            text = re.sub(r" \([^()]*\)$", "", p.get("D", ""))      # (without the names of its commands)
            out.append(dict(name=p["P"], version=p.get("V", ""), text=text, group=p.get("G", "system").split()[0]))
    titles["system"] = "The system"
    order = ["system"] + list(titles)
    out.sort(key=lambda p: (order.index(p["group"]), p["name"]))
    return titles, out


def main():
    to = sys.argv[1]
    files = os.path.join(to, "files")
    shutil.rmtree(to, ignore_errors=True)
    os.makedirs(files)
    release = re.search(r'"([0-9.]+)"', open(os.path.join(ROOT, "src", "release.asm")).read())[1]
    roms = os.path.join(DIST, "rom")
    with zipfile.ZipFile(os.path.join(files, "lincpc-roms.zip"), "w", zipfile.ZIP_DEFLATED) as z:
        for name in sorted(os.listdir(roms)):
            z.write(os.path.join(roms, name), name)
    out = []
    bridge = [(os.path.basename(f), group, text) for name, group, text in BRIDGE for f in sorted(glob.glob(os.path.join(DIST, name)))[-1:]]
    for name, group, text in FILES + bridge:
        path = os.path.join(files, name)
        if not os.path.exists(path):
            shutil.copy(os.path.join(DIST, name), path)
        data = open(path, "rb").read()
        out.append(dict(name=name, group=group, text=text, size=len(data), sha256=hashlib.sha256(data).hexdigest()))
    repo = os.path.join(DIST, "repo")
    shutil.copytree(repo, os.path.join(to, "repo"))
    titles, pkgs = packages(os.path.join(repo, sorted(os.listdir(repo))[-1], "INDEX"))
    json.dump(dict(release=release, date=time.strftime("%Y-%m-%d"), files=out, packages=pkgs, groups=titles),
              open(os.path.join(to, "files.json"), "w"), indent=1)
    print("mksite: release %s, %d files, %d packages in %s" % (release, len(out), len(pkgs), to))


if __name__ == "__main__":
    main()
