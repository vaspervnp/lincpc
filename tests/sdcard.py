#!/usr/bin/env python3
"""The SD card as a Unix file system (plan item 61), in the 1984 emulator with its M4 Board.

    python3 tests/sdcard.py /path/to/1984      (or EMU1984=...; the folder with 1984.exe and roms/)

The headless emulator of the other tests has no M4, so this one boots a copy of the boot disc in
1984 (from WSL: 1984.exe runs on Windows, and reaches the SD folder through \\\\wsl.localhost). Its
/etc/rc mounts /usr and /mnt and runs three scripts from the card, as root, as cpc (su < file) and
as root again, which write what they see to the card; the test reads that and the PERM.SAV files
(one in each directory that has records).

What is checked: /usr is the card's /usr, made root's rwxr-xr-x at the first mount, with its bin
(a new card has neither: the test's card starts without them, and cp puts more there); /home is the
card's too, and cpc's home there is made at cpc's login (su -), cpc's, 0700; a program runs
from the card; chmod and chown on the card are kept (PERM.SAV) and obeyed: a file of cpc's mode
600, a directory of root's mode 700 whose files inherit it; mv of a file and of a directory, which
carries their records (a directory's PERM.SAV goes with it); PERM.SAV is not listed and cpc cannot
read it; cpc may not write /usr nor start a program there that group can write, nor
read in root's 700 directory, nor chmod a file that is not cpc's; rm drops a record.
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
bad = 0

T_SH = """echo == usr
ls -l /usr
cp /mnt/more /usr/bin
cp /mnt/more /usr/bin/more2
chmod 755 /usr/bin/more
ls -l /usr/bin
/usr/bin/more /etc/hostname
echo more=$?
chmod 775 /usr/bin/more2
ls -l /usr/bin
echo hello > /mnt/a.txt
mv /mnt/a.txt /mnt/b.txt
echo mv=$?
mv /mnt/nothing /mnt/c.txt
echo mvnone=$?
cat /mnt/b.txt
chmod 600 /mnt/b.txt
chown 1000 /mnt/b.txt
ls -l /mnt/b.txt
mkdir /mnt/d
chmod 700 /mnt/d
echo x > /mnt/d/f
echo z > /mnt/d/g
chmod 604 /mnt/d/g
mv /mnt/d /mnt/e
echo mvd=$?
ls -l /mnt/e
ls /mnt
ls /usr/bin
echo == done
"""
U_SH = """id
pwd
echo hi > note.txt
ls -l /home/cpc
cat /mnt/b.txt
echo catb=$?
cat /mnt/e/f
echo catf=$?
echo y > /usr/x
echo usrx=$?
more /etc/hostname
echo more=$?
more2 /etc/hostname
echo more2=$?
chmod 644 /mnt/b.txt
echo chmodb=$?
echo y > /mnt/y
chmod 644 /mnt/y
echo chmody=$?
cat /mnt/PERM.SAV
echo permsav=$?
"""
V_SH = """ls -l /home
rm /mnt/b.txt
echo rm=$?
mv /usr/bin/more2 /usr/bin/more3
echo mv3=$?
ls -l /usr/bin
ls /usr/bin
echo == done
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show)


def records(path):
    """A PERM.SAV -> {name: (mode, uid, gid)} of the records in use."""
    out = {}
    perm = open(path, "rb").read() if os.path.exists(path) else b""
    for i in range(0, len(perm) - 63, 64):
        r = perm[i:i + 64]
        if r[0]:
            name = r[:58].split(b"\0")[0].decode()
            out[name] = tuple(int.from_bytes(r[58 + 2 * k:60 + 2 * k], "little") for k in range(3))
    return out


def main():
    emu = sys.argv[1] if len(sys.argv) > 1 else os.environ.get("EMU1984")
    if not emu or not os.path.isfile(os.path.join(emu, "1984.exe")):
        sys.exit("usage: tests/sdcard.py /path/to/1984   (the folder with 1984.exe and roms/)")
    work = tempfile.mkdtemp(prefix="sdcard", dir=os.environ.get("TMPDIR"))
    rc = os.path.join(ROOT, "rootfs", "etc", "rc")
    saved = open(rc, "rb").read()
    try:                                # the boot disc, with an /etc/rc of the test's
        open(rc, "w").write("mount /usr\nmount /home\nmount /mnt\nsh /mnt/T.SH > /mnt/OUT.TXT\n"
                            "su - cpc < /mnt/U.SH > /mnt/OUT2.TXT\nsh /mnt/V.SH > /mnt/OUT3.TXT\n")
        subprocess.run(["make", "dsk"], cwd=ROOT, check=True, stdout=subprocess.DEVNULL)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), os.path.join(work, "SDT.DSK"))
    finally:
        open(rc, "wb").write(saved)
        subprocess.run(["make", "dsk"], cwd=ROOT, stdout=subprocess.DEVNULL)
    for f in os.listdir(emu):           # the emulator, beside it
        p = os.path.join(emu, f)
        (shutil.copytree if os.path.isdir(p) else shutil.copy)(p, os.path.join(work, f))
    exe = os.path.join(work, "1984.exe")
    os.chmod(exe, 0o755)
    sd = os.path.join(work, "sd")
    os.makedirs(sd)                     # a new card: no usr, more on top as in the 1984 kit
    shutil.copy(os.path.join(ROOT, "build", "MORE"), os.path.join(sd, "more"))
    for name, text in (("T.SH", T_SH), ("U.SH", U_SH), ("V.SH", V_SH)):
        open(os.path.join(sd, name), "w").write(text)
    win = subprocess.run(["wslpath", "-w", work], capture_output=True, text=True).stdout.strip()
    open(os.path.join(work, "t.conf"), "w").write(
        "[machine]\nmodel=6128\nmemory=576\n[hardware]\nmx4=true\nm4=true\nm4_path=%s\\sd\n"
        "rtc=true\nsymbiface_mouse=true\n" % win)
    print("booting in 1984 (about four minutes)...")
    subprocess.run([exe, "--config=%s\\t.conf" % win, "--headless", "--disk-a=%s\\SDT.DSK" % win,
                    "--paste=|disc\\nrun\"lincpc\\n", "--screenshot-at=13000:%s\\end.ppm" % win],
                   cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, timeout=900)

    def text(name):
        p = os.path.join(sd, name)
        return open(p, errors="replace").read() if os.path.exists(p) else ""
    o1, o2, o3 = text("OUT.TXT"), text("OUT2.TXT"), text("OUT3.TXT")
    check("the scripts ran", "== done" in o1 and "== done" in o3, o1 + o2 + o3)
    check("/usr is the card's, root's rwxr-xr-x", "drwxr-xr-x   1 root     root" in o1 and " bin" in o1, o1)
    check("a new card's /usr has bin, a directory: cp x /usr/bin goes into it",
          os.path.isdir(os.path.join(sd, "usr", "bin")) and os.path.isfile(os.path.join(sd, "usr", "bin", "more")), o1)
    check("a program runs from the card", "lincpc\nmore=0" in o1, o1)
    check("chmod 775 is kept", "-rwxrwxr-x   1 root     root        1800" in o1, o1)
    check("mv of a file, and of one that is not there", "mv=0\n" in o1 and "mvnone=1\nhello" in o1, o1)
    check("chmod 600 and chown cpc", "-rw-------   1 cpc " in o1, o1)
    check("mv of a directory keeps its mode, its file inherits it",
          "mvd=0" in o1 and any(l.startswith("-rwx------   1 root ") and l.endswith(" f") for l in o1.split("\n")), o1)
    for want in ("uid=1000(cpc)", "catb=0", "catf=1", "more=0", "chmodb=0", "chmody=1"):
        check("as cpc: " + want, want in o2, o2)
    check("as cpc: /usr is not writable", "usrx=0" not in o2 and not os.path.exists(os.path.join(sd, "usr", "x")), o2)
    check("as cpc: a program that group can write does not start", "more2=0" not in o2, o2)
    check("rm and mv on /usr", "rm=0" in o3 and "mv3=0" in o3 and "more3" in o3, o3)
    check("/home is the card's: cpc's home made at the login, cpc's, 0700",
          "\n/home/cpc\n" in o2 and "drwx------   1 cpc      cpc" in o3, o2 + o3)
    check("a file of cpc's there is cpc's", "-rwx------   1 cpc      cpc            3" in o2
          and open(os.path.join(sd, "home", "cpc", "note.txt")).read().strip() == "hi"
          if os.path.exists(os.path.join(sd, "home", "cpc", "note.txt")) else False, o2)
    hm = records(os.path.join(sd, "home", "PERM.SAV"))
    check("home's PERM.SAV: cpc 700 1000:1000", hm.get("cpc") == (0o40700, 1000, 1000), hm)
    check("PERM.SAV is not listed", "PERM.SAV" not in o1 + o3 and "e\n" in o1, o1 + o3)
    check("as cpc: PERM.SAV cannot be read", "permsav=0" not in o2 and "permsav=" in o2, o2)
    check("mv of a directory: its file keeps its mode", "-rw----r--   1 root " in o1, o1)
    top = records(os.path.join(sd, "PERM.SAV"))
    ub = records(os.path.join(sd, "usr", "bin", "PERM.SAV"))
    e = records(os.path.join(sd, "e", "PERM.SAV"))
    check("top PERM.SAV: usr root 755, e 700, d and b.txt gone", top.get("usr") == (0o40755, 0, 0)
          and top.get("e", (0,))[0] & 0o777 == 0o700 and "d" not in top and "b.txt" not in top, top)
    check("usr/bin's PERM.SAV: more3 775, more2 gone", ub.get("more3", (0,))[0] & 0o777 == 0o775
          and "more2" not in ub, ub)
    check("e's PERM.SAV (was d's): g 604", e.get("g", (0,))[0] & 0o777 == 0o604, e)
    if bad == 0:
        shutil.rmtree(work, ignore_errors=True)
    else:
        print("left in", work)
    print("%d failed" % bad if bad else "all passed")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
