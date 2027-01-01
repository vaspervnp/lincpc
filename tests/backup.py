#!/usr/bin/env python3
"""backup (sdk/utils/backup.cpp, plan item 246): the users' files and the system's into a zip with its date, and back.

    python3 tests/backup.py                     (make test-backup) on the PC, with the sanitizers; unzip and Python read its zips
    EMU1984=/path/to/1984 ... backup.py         and in 1984 with its M4 Board: /etc, /home and /root to the SD card and back
"""
import os, random, re, shutil, stat, subprocess, sys, tempfile, zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tests"))
from rig1984 import check, done, emulator


def on_pc():
    work = tempfile.mkdtemp(prefix="backup")
    exe = os.path.join(work, "backup")
    r = subprocess.run(["g++", "-std=c++11", "-funsigned-char", "-Wall", "-Wno-unused-function", "-g", "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=undefined", "-o", exe, os.path.join(ROOT, "sdk", "utils", "backup.cpp")], capture_output=True, text=True)
    if not check("it builds cleanly with g++", r.returncode == 0 and not r.stderr, r.stderr[:3000]):
        return
    top, to, conf = [os.path.join(work, n) for n in ("t", "b", "conf")]
    rnd = random.Random(246)
    files = {"etc/passwd": b"root:x:0\n", "etc/shadow": b"secret\n", "home/cpc/a.txt": b"one\n", "home/cpc/doc/deep/b.bin": rnd.randbytes(70001), "home/cpc/doc/empty": b"", "home/cpc/.trash/gone": b"x", "other/no": b"n"}
    for n, b in files.items():
        os.makedirs(os.path.dirname(os.path.join(top, n)), exist_ok=True)
        open(os.path.join(top, n), "wb").write(b)
    os.makedirs(top + "/home/cpc/nothing")
    os.chmod(top + "/etc/shadow", 0o600)
    os.chmod(top + "/home/cpc/doc", 0o700)
    open(conf, "w").write("# a line\nwhat %s/etc %s/home/\nto %s/\nkeep 3\n" % (top, top, to))

    def run(*a, day="270131", say=None):
        r = subprocess.run([exe, *a], capture_output=True, text=True, errors="replace", input=say or "", env=dict(os.environ, BACKUP_CONF=conf, TODAY=day), cwd=work)
        if "anitizer" in r.stderr or "runtime error" in r.stderr:
            check("no word from the sanitizers: %s" % (a,), False, r.stderr[:1500])
        return r
    r = run()
    z = os.path.join(to, "270131a.zip")
    check("one is made, with its date, and says what is in it", r.returncode == 0 and re.search(r"270131a.zip: 11 files and directories, 7\dK\n", r.stdout) and os.listdir(to) == ["270131a.zip"], r)
    check("nobody else may read it", stat.S_IMODE(os.stat(z).st_mode) == 0o600 and stat.S_IMODE(os.stat(to).st_mode) == 0o700)
    want = {(top + "/" + n)[1:]: b for n, b in files.items() if "trash" not in n and "other" not in n}
    with zipfile.ZipFile(z) as p:
        check("Python reads it: every file, every directory, no bin", p.testzip() is None and {n: p.read(n) for n in p.namelist() if n[-1] != "/"} == want
              and {n for n in p.namelist() if n[-1] == "/"} == {top[1:] + x for x in ("/etc/", "/home/", "/home/cpc/", "/home/cpc/doc/", "/home/cpc/doc/deep/", "/home/cpc/nothing/")}, lambda: p.namelist())
        i = p.getinfo(top[1:] + "/etc/shadow")
        check("with the rights and the owner", i.external_attr >> 16 == 0o100600 and i.extra == b"ux\x0b\0\1\4" + os.getuid().to_bytes(4, "little") + b"\4" + os.getgid().to_bytes(4, "little"), i)
    u = subprocess.run(["unzip", "-tq", z], capture_output=True, text=True)
    check("so does unzip", u.returncode == 0 and "No errors" in u.stdout, u)
    r = run("-l")
    check("-l: what there are", re.fullmatch(r"270131a  \d{4}-\d\d-\d\d \d\d:\d\d    11 files     7\dK\n", r.stdout), r)
    r = run("-l", "270131a")
    check("-l NAME: what is in it", len(r.stdout.splitlines()) == 11 and re.search(r"^   70001  \d{4}-\d\d-\d\d \d\d:\d\d  %s/home/cpc/doc/deep/b.bin$" % re.escape(top), r.stdout, re.M), r)
    check("-l NAME TEXT: some of it", len(run("-l", "270131a.zip", "B.BIN").stdout.splitlines()) == 1 and run("-l", "270131a", "nowhere").stdout == "")
    # ---- back
    for n in ("home/cpc/a.txt", "home/cpc/doc/deep/b.bin", "etc/shadow"):
        os.unlink(os.path.join(top, n))
    open(top + "/etc/passwd", "w").write("changed")
    shutil.rmtree(top + "/home/cpc/doc")
    r = run("-r", "270131a", top + "/home/cpc/doc/deep/b.bin")
    check("one file back, its directories too", r.returncode == 0 and open(top + "/home/cpc/doc/deep/b.bin", "rb").read() == files["home/cpc/doc/deep/b.bin"] and not os.path.exists(top + "/home/cpc/a.txt") and "1 put back" in r.stdout, r)
    shutil.rmtree(top + "/home/cpc/doc")
    r = run("-r", "270131a", top + "/home", top + "/etc", say="n\n")
    check("all of it: what is not there, as it was; what is there is asked about", r.returncode == 0 and "4 put back, 1 left" in r.stdout and "etc/passwd is there" in r.stdout
          and open(top + "/etc/passwd").read() == "changed" and stat.S_IMODE(os.stat(top + "/etc/shadow").st_mode) == 0o600 and stat.S_IMODE(os.stat(top + "/home/cpc/doc").st_mode) == 0o700, r)
    r = run("-r", "270131a")
    check("with nobody to ask nothing is written over", r.returncode == 0 and "0 put back, 5 left" in r.stdout and open(top + "/etc/passwd").read() == "changed", r)
    r = run("-y", "-r", "270131a", top[1:] + "/etc")
    check("-y: without asking; a path without its first / too", r.returncode == 0 and open(top + "/etc/passwd", "rb").read() == files["etc/passwd"] and "2 put back" in r.stdout, r)
    r = run("-d", work + "/else", "-r", "270131a")
    check("-d: to another place", r.returncode == 0 and all(open(work + "/else/" + n, "rb").read() == b for n, b in want.items()) and os.path.isdir(work + "/else" + top + "/home/cpc/nothing"), r)
    check("no names left over", not [n for _, _, f in os.walk(work) for n in f if "~" in n or n.endswith(".tmp")])
    r = run("-r", "270131a", "/none")
    check("what is not in it: said", r.returncode == 1 and "not in this backup" in r.stderr, r)
    # ---- many, damaged ones
    before = os.listdir(to)
    check("-a: not twice a day", run("-a").returncode == 0 and os.listdir(to) == before and run("-a", day="270201").stdout == "" and len(os.listdir(to)) == 2)
    for d in ("270202", "270202"):
        run("-q", day=d)
    open(to + "/mine.zip", "w").write("another's")
    run("-q", day="270203")
    check("three are kept, the last ones; other files of the directory stay", sorted(os.listdir(to)) == ["270202a.zip", "270202b.zip", "270203a.zip", "mine.zip"], os.listdir(to))
    b = bytearray(open(to + "/270203a.zip", "rb").read())
    k = b.index(files["home/cpc/doc/deep/b.bin"][:30])
    b[k + 5000] ^= 1
    open(to + "/270203a.zip", "wb").write(b)
    was = os.stat(top + "/home/cpc/doc/deep/b.bin").st_mtime_ns
    r = run("-y", "-r", "270203a", top + "/home/cpc")
    check("a damaged file in it is not put back, the one that is there stays", r.returncode == 1 and "damaged in the backup" in r.stderr and os.stat(top + "/home/cpc/doc/deep/b.bin").st_mtime_ns == was, r)
    open(to + "/270202a.zip", "wb").write(b[:60000])
    r = run("-r", "270202a")
    check("one that is cut short", r.returncode == 1 and "not whole" in r.stderr, r)
    for n in range(60):                 # rubbish in the directory of one: no crash, no file outside
        c = bytearray(open(to + "/270202b.zip", "rb").read())
        at = c.index(b"PK\1\2")
        for _ in range(6):
            c[rnd.randrange(at, len(c))] = rnd.randrange(256)
        open(to + "/270202b.zip", "wb").write(c) if n == 59 else open(work + "/r.zip", "wb").write(c)
        run("-n", "-d", work + "/rubbish", "-r", "./r.zip")
        run("-l", "./r.zip")
    evil = os.path.join(work, "evil.zip")
    with zipfile.ZipFile(evil, "w") as p:
        for n in ("../out", "a/../../out2", "/abs", "good"):
            p.writestr(n, "x")
    r = run("-y", "-d", work + "/in", "-r", evil)
    check("no way out of where it goes", sorted(os.listdir(work + "/in")) == ["good"] and not os.path.exists(work + "/out") and not os.path.exists(work + "/out2"), r)
    open(conf, "w").write("what /etc\nkeeep 3\n")
    r = run()
    check("a line of the settings that it does not know", r.returncode == 1 and "keeep 3" in r.stderr, r)
    shutil.rmtree(work)


RC = """mount /mnt
cp /mnt/PROG.LX /usr/bin/backup
chmod 755 /usr/bin/backup
sh /mnt/T.SH >/tmp/out 2>&1
cp /tmp/out /mnt/OUT.TXT
"""
SCRIPT = """echo == made
mkdir /home/cpc/doc
cp /usr/bin/backup /home/cpc/doc/prog
echo hello > /home/cpc/doc/h.txt
chown cpc /home/cpc/doc/h.txt
chmod 640 /home/cpc/doc/h.txt
cp /etc/passwd /tmp/passwd
backup
echo rc=$?
backup -l
ls -l /mnt/backup
ls -l /mnt
echo == lost
rm /home/cpc/doc/h.txt
rm /home/cpc/doc/prog
rmdir /home/cpc/doc
echo bad > /etc/passwd
backup -r 270101a /home/cpc/doc
backup -l
echo == back
"""


def in1984(emu):
    from rig1984 import Rig
    with Rig(emu, "backup", RC) as rig:
        rig.put("PROG.LX", open(os.path.join(ROOT, "build", "utils", "BACKUP"), "rb").read())
        s = SCRIPT.replace("backup -r 270101a /home/cpc/doc", "for i in /mnt/backup/*.zip\ndo backup -y -r $i /home/cpc/doc /etc/passwd\ndone") + "ls -l /home/cpc/doc\ncp /home/cpc/doc/prog /mnt/PROG2.LX\ncp /etc/passwd /mnt/PASSWD.TXT\nbackup -a\necho again=$?\nls /mnt/backup\n"
        rig.put("T.SH", s)
        rig.boot(frames=60000)
        if not check("1984: the script ran", rig.wait("OUT", 600), os.listdir(rig.sd)):
            return
        out = rig.read("OUT")
        print("\n".join("      " + l for l in out.splitlines()))
        check("1984: a backup on the card, whole when it is read back", "rc=0" in out and re.search(r"/mnt/backup/\d{6}a.zip: \d+ files and directories", out), None)
        zips = [os.path.join(rig.path("backup"), n) for n in os.listdir(rig.path("backup")) if n.lower().endswith(".zip")]
        with zipfile.ZipFile(zips[0]) as p:
            names = p.namelist()
            check("1984: the PC reads it: the system's files and the users'", p.testzip() is None and {"etc/passwd", "etc/shadow", "etc/rc", "home/cpc/doc/h.txt", "home/cpc/doc/prog"} <= set(names) and p.read("home/cpc/doc/h.txt") == b"hello\n"
                  and p.getinfo("home/cpc/doc/h.txt").extra[6:8] == b"\xe8\3", names)
        check("1984: what was lost is back, the program byte for byte, with owner and rights", open(rig.path("PROG2.LX"), "rb").read() == open(rig.path("PROG.LX"), "rb").read() and "root:x:0" in rig.read("PASSWD") and re.search(r"-rw-r-----.*cpc.*h.txt", out))
        check("1984: on the card too it is root's alone", re.search(r"-rw-------.*\d{6}a.zip", out) and re.search(r"drwx------.* backup$", out, re.M))
        check("1984: -a makes no second one", "again=0" in out and len(zips) == 1, zips)


if __name__ == "__main__":
    on_pc()
    if os.environ.get("EMU1984"):
        in1984(emulator("backup"))
    sys.exit(done("backup"))
