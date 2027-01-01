#!/usr/bin/env python3
"""cpk and Apps with a list of hundreds of packages (sdk/cpk/catalog.h, plan item 252), in the 1MB emulator.

    python3 tests/manypkg.py            (or: make test-manypkg)

Until cpk 1.10 and desk 2.40 a repository could have 72 packages: Apps had room for no more, and cpk
for 80. Now the list comes in parts (INDEX, INDEX.2 ...) and neither program keeps it in memory.

A repository of 380 packages in six parts, made here with mkrepo's functions, is put in the RAM
file system (of the package files only those that get installed). cpk: update, group, show,
list; a package of the last part is installed with what it needs, which is in the first part and
in the third; the catalogue (CATALOG) that update leaves is used, and is not when a part has
changed; the menu shows every package, each with its version and its description; a part that is
damaged; more packages than there is room for. Apps: the same list on the desktop, its first page
and its last, one installed from there and taken away again, and the lists changed behind its back.
"""
import os, random, re, shutil, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [os.path.join(ROOT, "tools"), os.path.join(ROOT, "tests")]
bad = 0
N = 380


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    sys.stdout.flush()
    return ok


def repository(d, n, work, newer=()):
    """n packages of the test's: what mkrepo wrote of them, {name: (version, description, needs, groups)}"""
    import mkrepo
    rnd = random.Random(252)
    hello = os.path.join(work, "t.txt")
    open(hello, "w").write("one of many\n")
    out, groups = {}, {"even": [], "third": []}
    for k in range(n):
        name = {0: "cpk", 1: "desk", 2: "afirst", 200: "middle", N - 1: "zlast"}.get(
            k, "%s%03d" % ("".join(rnd.choice("abcdefghkmnoprstuv") for _ in range(rnd.randrange(1, 9))), k))
        needs = "afirst middle" if name == "zlast" else "cpk" if k % 5 == 4 else ""
        ver = "%d.%d" % (k % 3 + 1, k % 11)
        desc = "Number %d of them, %s" % (k, " ".join(rnd.choice(("red", "green", "small", "quick", "old")) for _ in range(rnd.randrange(1, 12))))
        g = ["even"] * (k % 2 == 0) + ["third"] * (k % 3 == 0)
        for x in g:
            groups[x].append(name)
        out[name] = ("9.0" if name in newer else ver, desc, needs, g)
    mkrepo.GROUPS[:] = [(g, "Every %s one" % g, " ".join(names)) for g, names in groups.items()]
    mkrepo.NO_GROUP = set(out)
    mkrepo.PACKAGES.clear()
    for name, (ver, desc, needs, g) in out.items():
        mkrepo.PACKAGES[name] = (ver, desc, needs, "m4" if name == "desk" else "",
                                 lambda name=name: [(hello, "/usr/share/%s" % name, 0o644)], [])
    sys.argv = ["mkrepo", "--repo", d]
    mkrepo.main()
    return out


def main():
    import deskrig, mkrepo
    work = tempfile.mkdtemp(prefix="manypkg")
    try:
        repo = os.path.join(work, "r")
        want = repository(repo, N, work)
        parts = sorted((f for f in os.listdir(repo) if f.startswith("INDEX") and f != "INDEX.sum"), key=lambda f: int((f + ".1").split(".")[1]))
        check("mkrepo: %d packages in parts of %d, a sum for each" % (N, mkrepo.IN_PART),
              parts == ["INDEX"] + ["INDEX.%d" % k for k in range(2, 7)]
              and [open(os.path.join(repo, p)).read().count("\nP ") + 1 for p in parts] == [72] * 5 + [20]
              and open(os.path.join(repo, "INDEX.sum")).read().split() == [mkrepo.crc(open(os.path.join(repo, p), "rb").read()) for p in parts], parts)
        newer = os.path.join(work, "n")
        repository(newer, N, work, newer=("middle",))
        more = os.path.join(work, "m")
        sys.modules["mkrepo"].limits = lambda: None     # (more than cpk has room for: mkrepo would stop)
        repository(more, 410, work)

        files = [(os.path.join(ROOT, "build", "cpk", "CPK"), "/usr/bin/cpk"), (os.path.join(ROOT, "build", "desk", "DESKAPPS"), "/usr/bin/deskapps")]
        def text(path):                 # (a text on a disc: whole records, #1A to the end)
            to = os.path.join(work, os.path.relpath(path, work).replace("/", "-") + ".txt")
            shutil.copy(path, to)
            return to
        files += [(text(os.path.join(repo, p)), "/root/r/" + p) for p in parts + ["INDEX.sum"]]
        for name in ("afirst", "middle", "zlast"):
            f = "pkgs/%s_%s.lpk" % (name, want[name][0])
            files.append((os.path.join(repo, f), "/root/r/" + f))
        files += [(text(os.path.join(newer, "INDEX.3")), "/root/n3"), (text(os.path.join(more, "INDEX.6")), "/root/m6"),
                  (text(os.path.join(more, "INDEX.sum")), "/root/msum")]
        app = os.path.join(work, "apps.app")
        open(app, "w").write("Apps\n/usr/bin/deskapps\ndisk\nTest\n")
        d = deskrig.Desk("manypkg", files, [(app, "apps")], dirs=["/root/r", "/root/r/pkgs", "/etc/cpk"])
        s = d.s

        def screen():
            return "\n".join(r.rstrip() for r in s.screen() if r.strip())

        def timed(cmd, mark, frames=20000):
            s.line("clear; %s; echo %s=$?" % (cmd, mark), settle=0)
            for n in range(0, frames, 5):
                s.frames(5)
                for r in s.screen():
                    if r.startswith(mark + "="):
                        s.frames(10)
                        return any(x.rstrip() == mark + "=0" for x in s.screen()), n / 50
            return False, frames / 50
        check("installed", not d.failed, d.failed)
        d.until("echo file:/root/r > /etc/cpk/sources", "s")

        # ---- cpk
        ok, t = timed("cpk update", "u1")
        check("cpk update: all %d, in %.0f s" % (N, t), ok and "  %d packages" % N in screen(), screen)
        ok, t = timed("cpk group", "u2")
        count = {g: sum(g in v[3] for v in want.values()) for g in ("even", "third")}
        check("cpk group: how many are in each (%.1f s, by the catalogue)" % t, ok and t < 8 and all(
            "@%-10s Every %s one (%d packages, 0 installed)" % (g, g, k) in screen() for g, k in count.items()), (screen(), count))
        ok, t = timed("cpk show zlast", "u3")
        v = want["zlast"]
        check("cpk show: the last one of the last part (%.1f s)" % t, ok and t < 8 and "Version: " + v[0] in screen() and "Needs: afirst middle" in screen()
              and "Description: " + v[1][:60] in screen(), screen)
        d.until("cpk list zlast > /tmp/l; cpk list Number > /tmp/m; wc -l /tmp/l /tmp/m", "u4", 9000)
        check("cpk list: every part is looked through", re.search(r"^ *2 .*/tmp/l", screen(), re.M) and re.search(r"^ *%d .*/tmp/m" % (2 * N), screen(), re.M), screen)
        ok, t = timed("cpk -y install zlast", "u5")
        check("cpk install: what it needs comes from the first part and from the third (%.1f s)" % t,
              ok and "3 to install: afirst %s middle %s zlast %s" % tuple(want[n][0] for n in ("afirst", "middle", "zlast")) in screen()
              and "zlast %s is installed" % v[0] in screen(), screen)
        ok = d.until("cat /usr/share/afirst /usr/share/middle /usr/share/zlast", "u6")
        check("their files are there", ok and screen().count("one of many") == 3, screen)
        ok, t = timed("cpk -y upgrade", "u7")
        check("cpk upgrade: nothing to do", ok and "Everything is up to date" in screen(), screen)
        d.until("sleep 2; cp /root/r/INDEX.3 /root/o3; cp /root/n3 /root/r/INDEX.3", "u8")
        s.line("clear; cpk upgrade; echo u9=$?", settle=0)
        d.wait(lambda: "Go on?" in screen() or re.search(r"^u9=\d", screen(), re.M), 800)
        check("a part that has changed since: the catalogue is made again, and a newer version seen", "1 to install: middle 9.0" in screen(), screen)
        s.line("n")
        s.frames(60)
        ok, t = timed("cpk update", "v1")
        check("its sum is the old one: the list is damaged", not ok and "the list of packages is damaged" in screen(), screen)
        d.until("sleep 2; cp /root/o3 /root/r/INDEX.3", "v2")
        ok, t = timed("cpk update", "v3")
        check("and good again", ok and "  %d packages" % N in screen(), screen)
        # the menu: every package in its row
        s.line("clear; cpk; echo v4=$?", settle=0)
        check("cpk alone: the groups", d.wait(lambda: "SPACE choose" in screen(), 400), screen)
        s.frames(40)
        check("how many packages in all: this machine has no M4 Board, one is not counted", "%-48s%d packages, 3 here" % (" [ ] All the packages", N - 1) in screen(), screen)
        from cpctest import K_DOWN
        for k in (K_DOWN, K_DOWN, 13):
            s.press(k)
            s.frames(40)
        d.wait(lambda: "RETURN about it" in screen(), 100)
        names, seen, t = list(want), {}, 0
        for page in range(60):
            s.frames(120)
            for r in (r.rstrip() for r in s.screen()):
                m = re.match(r" (?:\[(.)\]|   ) (\S+) +(?:(\d+\.\d+) +(.*))?$", r)
                if m and m.group(2) in want:
                    seen[m.group(2)] = (m.group(1), m.group(3), m.group(4))
            if "zlast" in seen:
                break
            s.press(ord("f"))
        wrong = [(n, seen.get(n), want[n][:2]) for n in names if n not in seen or seen[n][1] != want[n][0][:7]
                 or not (n == "desk" and seen[n][2] == "needs an M4 Board" or want[n][1].startswith(seen[n][2].removesuffix("...").rstrip()) and len(seen[n][2]) > 9)]
        check("its list: all %d, each with its version and its description" % N, not wrong, lambda: (len(wrong), wrong[:5], screen()))
        check("and the three that are installed", [n for n in names if n in seen and seen[n][0] == "*"] == ["afirst", "middle", "zlast"], seen.get("zlast"))
        s.press(ord("q"))
        d.wait(lambda: re.search(r"^v4=\d", screen(), re.M), 100)

        # ---- Apps
        d.startx("1 0 2 1", "size screen")
        d.start("Apps", 0)
        d.wait(lambda: d.shown("Apps"), 200)

        def rows():
            return d.text("Apps")

        def status():
            return d.label("Apps")

        ok = d.wait(lambda: status() == "%d packages" % N and "Number" in rows()[11], 400)
        check("Apps: %d packages" % N, ok, lambda: (status(), rows()))

        def same(r, n):                 # a row of the list against what the repository says of that package
            return r[9:21].rstrip() == n[:12] and r[21:29].rstrip() == want[n][0] and r[42:70].rstrip() == want[n][1][:28].rstrip()
        check("its first page", all(same(r, n) for r, n in zip(rows(), names)) and "here" in rows()[2], rows)
        d.brim("deskapps", "DESKAPPS")
        w = d.win("Apps")
        bar = ((w[0] + 73) * d.col(), d.top("Apps") + 14 + 84 - 13)
        pages = slow = lost = 0
        while "zlast" not in "".join(rows()) and pages < 60:
            first = rows()[0]
            # (near the end the bar's own piece lies where the click was: there the arrow under it, a row at a time)
            d.click(bar[0], bar[1] + (10 if pages > 31 else 0), 0)

            def whole():                # the twelve rows are twelve packages of the list, one after the other
                r = rows()
                at = next((k for k, n in enumerate(names) if same(r[0], n)), -1)
                return at >= 0 and r[0] != first and len(names) - at >= 12 and all(same(x, n) for x, n in zip(r, names[at:at + 12]))
            took = 0
            while took < 400 and not whole():
                s.frames(2)
                took += 2
                if took == 150 and rows()[0] == first:  # (a press that came while the desktop was drawing)
                    lost += 1
                    d.click(bar[0], bar[1] + (10 if pages > 31 else 0), 0)
            if not whole():
                check("a page in the middle", False, rows)
                break
            s.frames(25)
            pages += 1
            slow = max(took, slow if pages > 1 else 0)
        check("page by page to the last one (%d of them, each in %.1f s at most)" % (pages, slow / 50), same(rows()[11], "zlast") and "here" in rows()[11], rows)
        check("no press was lost (%d)" % lost, not lost)
        d.cell("Apps", 11, 12, settle=60)
        ok = d.wait(lambda: v[1][:60] in d.text("Apps", 1)[0], 40)
        check("the chosen one's description", ok, lambda: d.text("Apps", 1))
        d.push("Apps", "Remove", 50)
        ok = d.wait(lambda: status() == "Done", 400)
        check("Remove: it is gone", ok and same(rows()[11], "zlast") and "here" not in rows()[11], lambda: (status(), rows(), d.text("Apps", 2)))
        d.cell("Apps", 11, 1, settle=60)
        check("marked", rows()[11].startswith("[x]") and status() == "%d packages, 1 marked" % N, lambda: (status(), rows()))
        d.push("Apps", "Install", 50)
        ok = d.wait(lambda: status() == "Done", 400)
        check("Install: here again", ok and same(rows()[11], "zlast") and "here" in rows()[11], lambda: (status(), rows(), d.text("Apps", 2)))
        check("its stack: %d bytes were never used" % d.margin("deskapps", "DESKAPPS", 37), d.margin("deskapps", "DESKAPPS", 37) > 300)
        # behind its back: the list is another one
        d.cell("Apps", 11, 12, settle=60)
        d.shell("sleep 2; cp /root/n3 /root/r/INDEX.3", 400)
        d.push("Apps", "Remove", 50)
        ok = d.wait(lambda: status() == "Lists changed: choose again", 800)
        check("lists that somebody else has changed: it reads them again, and nothing is removed", ok, lambda: (status(), d.text("Apps", 2)))
        d.close("Apps")
        d.wait(lambda: not d.running("deskapps"), 100)
        # more than there is room for
        d.shell("cp /root/m6 /root/r/INDEX.6; cp /root/msum /root/r/INDEX.sum", 200)
        d.shell("cp /root/o3 /root/r/INDEX.3; cpk update > /tmp/u; echo done > /tmp/v", 100)
        s.fkey(2)
        s.frames(60)
        d.wait(lambda: d.until("cat /tmp/v", "w"), 60, 50)
        d.until("cat /tmp/u; ls /tmp", "w2")
        check("410 packages: cpk says that it has room for 400", "cpk: more than 400 packages: the rest are left out" in screen(), screen)
        check("nothing of cpk or Apps is left in /tmp", "cpi" not in screen(), screen)
        check("no panic", not s.word(s.sym["PANIC_SP"]), s.text)
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("manypkg: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
