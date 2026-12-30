#!/usr/bin/env python3
"""The test disc for a real CPC (plan item 227): LinCPC as it is, with an /etc/rc that starts hwtest.

    tools/mkhwdisc.py BUILD DIR             writes to DIR the disc's own LCK2.BIN and LCROOT.BIN

It must not touch the system of the machine it is tried on: a card has that system's LINCPC.SAV,
which any LinCPC reads at its boot and writes again. So the names of the saved system and of the
swap file, texts in kernel bank 2, are others of the same length here: LCTEST.SAV and so on. And
its /etc/rc mounts no /usr, starts no kexec and no services; the seed's cpkrom gives its room."""
import os, re, struct, sys

PROGS = "hwinfo hwmem hwclock hwcard hwfloppy hwnet hwscreen hwsound hwkeys hwmouse hwsave"
RC = b"""# rc of the test disc: the test, on a console of its own
mount /media/fd0
mount /mnt
D=
[ -f /mnt/hwtest/hwtest ] && D=/mnt/hwtest
[ -f /media/fd0/hwtest ] && D=/media/fd0
if free | grep "RAM: 128K" > /dev/null; then
umount /media/fd0
exit
fi
[ "$D" ] || exit
mkdir /tmp/hw
for f in hwtest %s; do
cp $D/$f /tmp/hw/$f
chmod 755 /tmp/hw/$f
done
openvt -s /tmp/hw/hwtest -b /tmp/hw
""" % PROGS.encode()
# without a RAM expansion there is no room for a program that starts the others, nor for a second console: this
# script does it, at the login. A program's file goes as soon as it runs, and the disc is not held meanwhile
SMALL = b"""# the test, without a RAM expansion
R=/media/fd0/hwtest.txt
L="hwinfo hwmem hwfloppy hwscreen hwsound hwkeys"
N=0
if [ -f /root/hwsave.bin ]; then
L=
N=2
else
mount /media/fd0
echo LinCPC on a real machine: hwtest 1.0 > $R
umount /media/fd0
fi
for f in $L hwback; do
mount /media/fd0
[ -f /tmp/r ] && cat /tmp/r >> $R
rm -f /tmp/r
cp /media/fd0/$f /tmp/t
umount /media/fd0
chmod 755 /tmp/t
/tmp/t /tmp/r $N
done
mount /media/fd0
cat /tmp/r >> $R
rm -f /tmp/r
echo
grep "=>" $R
echo The report is HWTEST.TXT, on the disc in drive A.
umount /media/fd0
[ $N = 2 ] && exit
echo "One thing more: whether the system comes back after a reset. Type reboot, then"
echo "RUN and LINCPC as before, and log in again."
"""
PROFILE = b"""free | grep "RAM: 128K" > /dev/null && sh /etc/hwtest
"""
ISSUE = b"""
LinCPC's test disc. With a RAM expansion the test starts by itself, on the next
screen, a little after this. Without one, or if it did not find its programs (on
this disc in drive A, or in the folder HWTEST of the SD card): log in here, user
root, password lincpc.

"""


def records(seed):
    """(kind, mode, uid, gid, time and date, path, data) of a seed image (src/rootfs.asm)"""
    at = 0
    while seed[at]:
        kind, mode, uid, gid, size, tm, dt, n = struct.unpack_from("<cHHHHHHB", seed, at)
        at += struct.calcsize("<cHHHHHHB")
        path = seed[at:at + n - 1].decode()
        at += n
        data = seed[at:at + size] if kind == b"F" else b""
        at += len(data)
        yield kind, mode, uid, gid, tm, dt, path, data


def main():
    build, out = sys.argv[1:3]
    os.makedirs(out, exist_ok=True)
    k2 = open(os.path.join(build, "LCK2.BIN"), "rb").read()
    for ext in (b"SAV\0", b"NEW\0", b"LOG\0", b"SWP\0"):
        if k2.count(b"LINCPC." + ext) != 1:
            sys.exit("mkhwdisc: LINCPC.%s is not once in LCK2.BIN" % ext[:3].decode())
        k2 = k2.replace(b"LINCPC." + ext, b"LCTEST." + ext)
    open(os.path.join(out, "LCK2.BIN"), "wb").write(k2)
    seed = open(os.path.join(build, "LCROOT.BIN"), "rb").read()
    new, seen = b"", 0
    for kind, mode, uid, gid, tm, dt, path, data in records(seed):
        if path == "/etc/cpkrom":
            continue
        if path in ("/etc/rc", "/etc/issue", "/etc/profile", "/etc/motd"):
            data = {"/etc/rc": RC, "/etc/issue": ISSUE, "/etc/profile": data + PROFILE, "/etc/motd": b""}[path]
            seen += 1
        name = path.encode() + b"\0"
        if path == "/etc/profile":
            new += struct.pack("<cHHHHHHB", b"F", mode, uid, gid, len(SMALL), 0, 0, 12) + b"/etc/hwtest\0" + SMALL
        new += struct.pack("<cHHHHHHB", kind, mode, uid, gid, len(data), tm, dt, len(name)) + name + data
    new += b"\0"
    text = open(os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src", "defs.asm")).read()
    room = int(re.search(r"^SEED_PAGES +equ +(\d+)", text, re.M).group(1)) * 256     # (behind it: code, src/u1/shx.asm)
    if seen != 4 or len(new) > room:
        sys.exit("mkhwdisc: the seed does not look as expected, or has %d bytes for %d" % (len(new), room))
    open(os.path.join(out, "LCROOT.BIN"), "wb").write(new + bytes(room - len(new)) + seed[room:])


main()
