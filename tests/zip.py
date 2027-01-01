#!/usr/bin/env python3
"""Test zip, unzip, the window Zip and Files' Zip button (sdk/desk: zip.cpp, unzip.cpp, zipwin.cpp, files.cpp;
plan item 203).

    python3 tests/zip.py [SHOTS]        (or: make test-zip; the 1MB emulator)

Zips made here by Python (deflated in every way, stored, empty files, directories, a name with .. in it, one
whose CRC is wrong, one that is cut) are taken out on the CPC, and what came out is compared by its sums;
zips made on the CPC are read here, from the floppy they were copied to: every file, its bytes, its date,
its rights. Entries replaced and taken away. Then the desktop: a zip opened from Files, a file of it opened,
taken out, all of it, one put in, one removed; a file and a directory zipped with Files' button.
"""
import io, os, random, re, shutil, subprocess, sys, zipfile, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import deskrig
BUILD = os.path.join(ROOT, "build", "zip")
bad = 0


def check(what, ok, show=None):
    global bad
    print("%s: %s" % ("ok  " if ok else "FAIL", what))
    if not ok:
        bad += 1
        if show is not None:
            print(show() if callable(show) else show)
    return ok


def samples():
    r = random.Random(5)
    words = [bytes(r.choice(b"abcdefghijklmnopqrstuvwxyz") for _ in range(r.randint(2, 9))) for _ in range(300)]
    text = b"".join(r.choice(words) + (b"\n" if r.random() < .12 else b" ") for _ in range(4200))
    far = bytes(r.randrange(256) for _ in range(300))
    return {"text.txt": text, "noise.bin": bytes(r.randrange(256) for _ in range(5000)), "empty": b"",
            "zeros.bin": bytes(20000), "far.bin": far + text[:26000] + far, "one": b"1"}


def deflated(files, level=9, strategy=zlib.Z_DEFAULT_STRATEGY):     # a zip whose entries are made so
    out, central = io.BytesIO(), b""
    for n, b in files.items():
        c = zlib.compressobj(level, zlib.DEFLATED, -15, 9, strategy)
        d = c.compress(b) + c.flush()
        h = b"\x14\0\0\0\x08\0\0\0\x21\x5a" + zlib.crc32(b).to_bytes(4, "little") + len(d).to_bytes(4, "little") + len(b).to_bytes(4, "little") \
            + len(n).to_bytes(2, "little") + b"\0\0"
        central += b"PK\1\2\x14\0" + h + bytes(10) + out.tell().to_bytes(4, "little") + n.encode()
        out.write(b"PK\3\4" + h + n.encode() + d)
    at = out.tell()
    out.write(central + b"PK\5\6\0\0\0\0" + len(files).to_bytes(2, "little") * 2 + len(central).to_bytes(4, "little") + at.to_bytes(4, "little") + b"\0\0")
    return out.getvalue()


def fletcher(b):
    a = c = 0
    for v in b:
        a = a + v & 0xFFFF
        c = c + a & 0xFFFF
    return [len(b) & 0xFFFF, a, c]


def commands(rig, run, sums, f):        # zip and unzip themselves, on the console
    s = rig.s
    # ---- unzip
    t = run("cd /tmp; unzip -l /root/a.zip")
    check("unzip -l: the sizes and the names", all("%8d  %s" % (len(b), n) in t for n, b in
                                                   (("text.txt", f["text.txt"]), ("empty", b""), ("sub/deep/one", b"1"), ("far.bin", f["far.bin"]))), t)
    t0 = s.word(s.sym["JIFFIES"])
    t = run("unzip /root/a.zip")
    took = (s.word(s.sym["JIFFIES"]) - t0 & 0xFFFF) / 50
    ok = "4 taken out" in t and "rc0" in t
    print("      (%d bytes in %.1f s)" % (len(f["text.txt"]) + len(f["far.bin"]), took))
    check("deflate with its own codes, copies from 26K back, directories made", ok and all(sums(n) == fletcher(b) for n, b in (
        ("text.txt", f["text.txt"]), ("empty", b""), ("sub/deep/one", b"1"), ("far.bin", f["far.bin"]))), t)
    t = run("unzip /root/a.zip text.txt sub")
    check("what is there already stays, -o writes over it", "text.txt: is there already" in t and "sub/deep/one: is there already" in t
          and "0 taken out, 2 there already" in t and "far.bin" not in t, t)
    t = run("echo x > text.txt; unzip -o /root/a.zip text.txt")
    check("-o, and one file by its name", "1 taken out" in t and sums("text.txt") == fletcher(f["text.txt"]), t)
    t = run("rm text.txt far.bin; unzip -d here /root/b.zip")
    check("fixed codes; a name with .. or from the root stays inside the directory", "3 taken out" in t
          and sums("here/zeros.bin") == fletcher(f["zeros.bin"]) and sums("here/up.txt") == fletcher(b"stays inside\n")
          and sums("here/etc/root.txt") == fletcher(b"not there\n") and "No such" in run("ls up.txt"), t)
    t = run("unzip -d here /root/c.zip")
    check("stored entries, a comment at the end", "2 taken out" in t and sums("here/noise.bin") == fletcher(f["noise.bin"])
          and sums("here/dir/note.txt") == fletcher(b"A note.\n" * 9), t)
    t = run("unzip -d bad /root/d.zip")
    check("a wrong CRC is said, the others come", "bad/text.txt: it is damaged (its CRC)" in t and "1 taken out, 1 not" in t and "rc1" in t
          and sums("bad/good.txt") == fletcher(b"good\n"), t)
    t = run("unzip -d bad /root/e.zip")
    check("a zip that is cut, and what is none", "unzip: it is no zip" in t and "it is no zip" in run("unzip /etc/passwd")
          and "cannot read: nothing.zip" in run("unzip nothing.zip"), t)
    t = run("unzip -l /root/f.zip; cp /root/f.zip f.zip; zip f.zip text.txt; unzip -l f.zip")
    check("one that says impossible lengths brings nothing down", "rc" in t and "root:" in run("cat /etc/passwd"), t)
    run("rm -r here bad sub empty f.zip")

    # ---- zip
    subprocess.run(["iDSK", "out.dsk", "-n"], cwd=BUILD, check=True, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    def fetch(path):                    # a file of the CPC's, by way of a floppy: its length from ls (CP/M has 128s)
        rig.cctest.swap(s, os.path.join(BUILD, "out.dsk"))
        run("cp %s /media/fd0/got.zip" % path)
        m = re.search(r"sums (\d+)", run("sums " + path))
        run("sync")
        open(os.path.join(BUILD, "got.dsk"), "wb").write(s.cpc.disc_image())
        here = os.path.join(BUILD, "got")
        shutil.rmtree(here, ignore_errors=True)
        os.makedirs(here)
        subprocess.run(["iDSK", os.path.join(BUILD, "got.dsk"), "-g", "GOT.ZIP"], cwd=here, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        b = open(os.path.join(here, "GOT.ZIP"), "rb").read()
        return zipfile.ZipFile(io.BytesIO(b[:int(m.group(1))] if m else b))

    run("mkdir d; mkdir d/e; unzip -d d /root/c.zip noise.bin")     # (a line of the shell's has 98 characters)
    run("unzip -d d/e /root/a.zip text.txt empty")
    run("echo hello > d/e/x.sh; chmod 755 d/e/x.sh")
    t = run("zip my.zip d/noise.bin d/e")
    z = fetch("/tmp/my.zip")
    names = sorted(z.namelist())
    check("zip: a file and a directory; Python reads it whole", "4 put in, 4 in it" in t and z.testzip() is None
          and names == ["d/e/empty", "d/e/text.txt", "d/e/x.sh", "d/noise.bin"] and z.read("d/noise.bin") == f["noise.bin"]
          and z.read("d/e/text.txt") == f["text.txt"], lambda: (t, names))
    i = z.getinfo("d/e/x.sh")
    day = re.search(r"(\d+)/(\d+)/(\d{4})", s.text())
    check("its rights and its date are kept", i.external_attr >> 16 & 0o777 == 0o755 and i.date_time[0] >= 2026, lambda: (oct(i.external_attr >> 16), i.date_time))
    run("echo hello again > d/e/x.sh; cp /etc/passwd p")
    t = run("zip my.zip d/e/x.sh p nothing")
    z = fetch("/tmp/my.zip")
    check("again: an entry replaced, one more, the rest as they were; what is not there is said", "zip: nothing: No such" in t and "2 put in, 5 in it" in t
          and z.testzip() is None and z.read("d/e/x.sh") == b"hello again\n" and z.read("d/e/text.txt") == f["text.txt"] and "p" in z.namelist(), t)
    t = run("zip -d my.zip d/e p")
    z = fetch("/tmp/my.zip")
    check("-d: entries taken away, a directory with all in it", "4 taken away, 1 in it" in t and z.namelist() == ["d/noise.bin"] and z.testzip() is None, t)
    run("mkdir q; mkdir q/w; mkdir q/w/e; mkdir q/w/e/r; mkdir q/w/e/r/t")
    for i in ("q", "q/w", "q/w/e", "q/w/e/r", "q/w/e/r/t"):
        run("echo %s > %s/f; echo 2 > %s/z" % (i, i, i))
    t = run("zip q.zip q; unzip -l q.zip; rm -r q")
    check("five directories one in the other (a process has eight descriptors)", "10 put in, 10 in it" in t and "q/w/e/r/t/z" in t and "q/w/z" in t, t)
    t = run("cp /root/a.zip k.zip; zip k.zip /tmp/p; unzip -l k.zip")
    z = fetch("/tmp/k.zip")
    check("one from the PC takes a file more; a path from the root is kept without it", "1 put in, 5 in it" in t and z.testzip() is None
          and z.read("far.bin") == f["far.bin"] and "p" in z.namelist(), t)
    t = run("zip -d k.zip none; ls -a")
    check("nothing to do: the zip stays, no file is left behind", "nothing to do" in t and ".z" not in t.replace(".zip", ""), t)
    t = run("zip /etc/passwd p")
    check("a file that is no zip is not written over", "it is no zip" in t and "root:" in run("cat /etc/passwd"), t)
    run("cd; rm -r /tmp/d /tmp/my.zip /tmp/k.zip /tmp/q.zip /tmp/p")


def main():
    shutil.rmtree(BUILD, ignore_errors=True)
    os.makedirs(BUILD)
    f = samples()
    made = {}
    made["a.zip"] = deflated({"text.txt": f["text.txt"], "empty": b"", "sub/deep/one": b"1", "far.bin": f["far.bin"]})
    made["b.zip"] = deflated({"zeros.bin": f["zeros.bin"], "../up.txt": b"stays inside\n", "/etc/root.txt": b"not there\n"}, 9, zlib.Z_FIXED)
    w = io.BytesIO()
    with zipfile.ZipFile(w, "w", zipfile.ZIP_STORED) as z:
        z.writestr("noise.bin", f["noise.bin"])
        z.writestr("dir/", b"")
        z.writestr("dir/note.txt", b"A note.\n" * 9)
        z.comment = b"a comment at its end"
    made["c.zip"] = w.getvalue()
    d = bytearray(deflated({"text.txt": f["text.txt"][:900], "good.txt": b"good\n"}))
    d[14] ^= 1
    d[d.index(b"PK\1\2") + 16] ^= 1
    made["d.zip"] = bytes(d)
    made["e.zip"] = made["a.zip"][:9000]
    d = bytearray(deflated({"text.txt": f["text.txt"][:900], "good.txt": b"good\n"}))
    d[d.index(b"PK\1\2") + 29] = 0xF0    # (the length of a name: 61448)
    made["f.zip"] = bytes(d)
    for n, b in made.items():
        open(os.path.join(BUILD, n), "wb").write(b)
    subprocess.run([sys.executable, "tools/lcc.py", "tests/paint/sums.cpp", "-o", os.path.join(BUILD, "SUMS"), "--pages", "8", "--no-map"],
                   cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
    rig = deskrig.Desk("zip", [("build/ZIP", "/usr/bin/zip"), ("build/UNZIP", "/usr/bin/unzip"), (os.path.join(BUILD, "SUMS"), "/usr/bin/sums"),
                               ("build/desk/DESKZIP", "/usr/bin/deskzip"), ("build/desk/DESKFILE", "/usr/bin/deskfiles"),
                               ("build/desk/DESKOPEN", "/usr/bin/deskopen"), ("build/desk/DESKNOTE", "/usr/bin/desknote")]
                       + [(os.path.join(BUILD, n), "/root/" + n) for n in made],
                       apps=[("sdk/desk/zip.app", "zip"), ("sdk/desk/apps/files", "files")], shots=next((a for a in sys.argv[1:] if a != "window"), None))
    s = rig.s
    check("installed: the desktop, zip, unzip, Zip, Files", not rig.failed, rig.failed)

    def run(cmd, n=9000):               # a command's text (the second screen of the desktop's, or the console)
        s.line("clear; %s; echo rc$?" % cmd, settle=0)
        for _ in range(n // 25):
            s.frames(25)
            t = s.text()
            if re.search(r"^rc\d+", t, re.M) and "echo" not in t.split("\n")[-1]:
                break
        return s.text()

    def sums(path):
        m = re.search(r"sums (\d+) (\d+) (\d+)", run("sums " + path))
        return [int(v) for v in m.groups()] if m else None

    if "window" not in sys.argv:         # (window: the desktop's part alone)
        commands(rig, run, sums, f)

    # ---- the desktop
    rig.startx("1 0 2 1")
    T = "Zip"
    check("Files from the start menu", rig.start("Files") and rig.wait(lambda: rig.win("Files")), rig.windows)
    rig.idle("deskfiles")
    row = lambda t, n: next((k for k, r in enumerate(rig.text(t)) if n in r), None)
    r = row("Files", "a.zip")
    rig.cell("Files", r, 5)
    rig.push("Files", "Open")
    ok = rig.wait(lambda: rig.win(T), 60)
    rig.idle("deskzip")
    rows = [x.split() for x in rig.text(T)][:5] if ok else []
    check("a .zip opens in Zip: its files and their sizes", ok and [x[-2:] for x in rows[:4]] == [
        ["text.txt", str(len(f["text.txt"]))], ["empty", "0"], ["sub/deep/one", "1"], ["far.bin", str(len(f["far.bin"]))]] and rig.label(T) == "4 files",
          lambda: (rows, rig.windows()))
    rig.shot("zip")
    if ok:
        rig.push(T, "Take out")
        check("nothing chosen: it says so", rig.label(T) == "Choose a file first", rig.label(T))
        rig.cell(T, 2, 6)
        rig.push(T, "Open", 0)
        ok = rig.wait(lambda: rig.data("desknote"), 80)
        s.frames(200)
        check("Open: the file in the program for it", ok and any("Notepad" in t for _, t, _ in rig.windows()), lambda: [t for _, t, _ in rig.windows()])
        note = next((t for _, t, _ in rig.windows() if t.startswith("Notepad")), None)
        if note:
            rig.close(note, 200)
        rig.cell(T, 0, 6)
        rig.push(T, "Take out", 0)
        rig.wait(lambda: rig.label(T) == "1 taken out", 200)
        check("Take out: it lies beside the zip", rig.label(T) == "1 taken out", rig.label(T))
        rig.push(T, "All", 0)
        rig.wait(lambda: rig.label(T) == "4 taken out", 300)
        check("All: into a directory with the zip's name", rig.label(T) == "4 taken out", rig.label(T))
        rig.push(T, "Add", 0)
        rig.dialog("b.zip")
        rig.wait(lambda: rig.label(T) == "1 put in, 5 in it", 200)
        check("Add: a file more", rig.label(T) == "1 put in, 5 in it" and row(T, "b.zip") is not None, lambda: (rig.label(T), rig.text(T)[:6]))
        rig.cell(T, row(T, "far.bin"), 6)
        rig.push(T, "Remove", 0)
        rig.wait(lambda: rig.label(T) == "1 taken away, 4 in it" and row(T, "far.bin") is None, 200)     # (the rows come after the word)
        check("Remove: one less", rig.label(T) == "1 taken away, 4 in it" and row(T, "far.bin") is None, lambda: (rig.label(T), rig.text(T)[:6]))
        left = rig.margin("deskzip", "DESKZIP", 28)
        check("its stack never came near its data: %d bytes untouched" % left, left > 200)
        rig.close(T, 100)
    if not rig.data("desk"):
        rig.shot("gone")
        print(s.text())
    rig.push("Files", "Home")
    rig.idle("deskfiles")
    r = row("Files", " a/")
    rig.cell("Files", r, 5)
    rig.push("Files", "Zip", 0)
    rig.wait(lambda: rig.running("zip"), 20)
    rig.wait(lambda: not rig.running("zip"), 400)
    if not rig.data("desk"):
        rig.shot("gone2")
        print(s.text())
    rig.idle("deskfiles")
    r = row("Files", "text.txt")
    rig.cell("Files", r, 5)
    rig.push("Files", "Zip", 0)
    s.frames(100)
    rig.wait(lambda: not rig.running("zip"), 200)
    rig.idle("deskfiles")
    check("Files, Zip: text.txt goes into text.zip, which is there now", row("Files", "text.zip") is not None, lambda: rig.text("Files"))
    rig.shot("files")
    t = "\n".join(rig.shell("clear; unzip -l text.zip; unzip -l a.zip; sums text.txt", 1500))
    n = [str(v) for v in fletcher(f["text.txt"])]
    check("the zips hold what they must, a/ in the a.zip that was there", "%8d  text.txt" % len(f["text.txt"]) in t and "a/sub/deep/one" in t
          and "sums " + " ".join(n) in t, t)
    s.fkey(1)
    s.frames(100)
    rig.close("Files", 100)
    check("closed", rig.wait(lambda: not rig.data("deskfiles") and not rig.data("deskzip"), 40))
    print("zip: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
