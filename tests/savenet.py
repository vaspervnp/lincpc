#!/usr/bin/env python3
"""The network while the system is saved (plan item 219), in 1984 with its M4 Board.

    python3 tests/savenet.py /path/to/1984      (the 1985 fork's Windows build; EMU1984=...)

A program of the test (tests/savenet/netpace.cpp) sends a byte to a server on the PC and waits for the answer, then
waits a second for one that does not come, over and over: with nothing else going on, while sync writes the whole
root file system (four files of 60K, and 160 small ones), and the same with a swap file in use. The times are the CPC's own, in fiftieths of a second.

Then on a machine with 576K, whose files are larger than its memory: twelve of 60K, most of them in the swap file,
are read over and over (so their pages come and go) while sync writes them all. The image must have them whole.
"""
import os, random, re, socket, subprocess, sys, threading, time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from rig1984 import ROOT, Rig, address, check, done, emulator


def serve(s):
    """answers every e with an E, and nothing else"""
    def one(c):
        try:
            while True:
                b = c.recv(64)
                if not b:
                    return
                c.sendall(b"E" * b.count(b"e"))
        except OSError:
            pass
    while True:
        try:
            c, _ = s.accept()
        except OSError:
            return
        c.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        threading.Thread(target=one, args=(c,), daemon=True).start()


SCRIPT = """cp /mnt/NETPACE /tmp/np
chmod 755 /tmp/np
/tmp/np {ip} {port} 10 > /tmp/n0
cp /tmp/n0 /mnt/N0.TXT
cp /mnt/B1.BIN /root/b1
cp /mnt/B2.BIN /root/b2
cp /mnt/B3.BIN /root/b3
cp /mnt/B4.BIN /root/b4
mkdir /root/s
for a in 1 2 3 4 5 6 7 8; do
for b in 1 2 3 4 5 6 7 8 9 0 a b c d e f g h i j; do
echo file $a$b > /root/s/$a$b
done
done
/tmp/np {ip} {port} 0 > /mnt/N1.TXT &
sleep 1
sync
sleep 3
echo > /mnt/A1.TXT
swapon 128
echo x > /root/note
/tmp/np {ip} {port} 0 > /mnt/N2.TXT &
sleep 1
sync
sleep 3
echo > /mnt/A2.TXT
"""

SWAP = """swapon 1024
for a in 1 2 3 4; do
for b in b c d; do
cp /mnt/B$a.BIN /root/$b$a
done
done
cp /mnt/L.SH /tmp/l.sh
sh /tmp/l.sh &
sleep 3
free > /mnt/F1.TXT
echo > /mnt/S0.TXT
sync
free > /mnt/F2.TXT
echo > /mnt/S1.TXT
"""
LOOP = """for a in 1 2 3 4 5 6; do
for b in b1 c4 d2 b3 c1 d4 b2 c3; do
cat /root/$b > /dev/null
echo $a$b >> /mnt/L.TXT
done
done
"""


def main():
    emu = emulator("savenet")
    srv = socket.socket()
    srv.bind(("0.0.0.0", 0))
    srv.listen(5)
    threading.Thread(target=serve, args=(srv,), daemon=True).start()
    with Rig(emu, "net", "mount /mnt\ncp /mnt/T.SH /tmp/t.sh\nsh /tmp/t.sh > /tmp/out\n") as r:
        prog = os.path.join(r.work, "NETPACE")
        subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), os.path.join(ROOT, "tests", "savenet", "netpace.cpp"),
                        "-o", prog], check=True, stdout=subprocess.DEVNULL)
        r.put("NETPACE", open(prog, "rb").read())
        rnd = random.Random(219)
        bigs = [rnd.randbytes(60000) for _ in range(4)]
        for k in range(4):
            r.put("B%d.BIN" % (k + 1), bigs[k])
        r.put("T.SH", SCRIPT.format(ip=address(), port=srv.getsockname()[1]))
        r.boot()
        r.wait("A2", 900)
        got = {}
        for n, what in (("N0", "nothing else going on"), ("N1", "a sync of the whole system"), ("N2", "the same with a swap file")):
            m = re.search(r"@ (\d+) jiffies: (\d+) answers, (\d+) on average, (\d+) at most; (\d+) limits of 50: "
                          r"(\d+) on average, (\d+) at most; (\d+) wrong", r.read(n))
            print("  %-28s %s" % (what, r.read(n).strip()[2:]))
            if check(what + ": the program measured", m is not None, r.read(n)):
                got[n] = [int(x) for x in m.groups()]
        if len(got) == 3:
            for n, what in (("N1", "during a sync"), ("N2", "with a swap file")):
                g = got[n]
                check("%s: every byte came back, every limit was one" % what, g[7] == 0 and g[1] > 3, g)
                check("%s: an answer waits half a second at most, a limit of a second ends within 1.3" % what,
                      g[3] <= 25 and g[6] <= 65, g)
        r.off()
        for f in os.listdir(r.sd):
            if f.startswith("LINCPC.") or f.endswith(".TXT"):
                os.remove(r.path(f))
        r.put("T.SH", SWAP)
        r.put("L.SH", LOOP)
        r.put("STOP.SAV", "\n")         # (init saves nothing: sync has all of it to write)
        r.boot(576)
        r.wait("S0", 600)
        before = len(r.read("L").split())
        t0 = time.time()
        check("with 576K, the save ends", r.wait("S1", 900), (os.listdir(r.sd), r.read("F1")))
        during = len(r.read("L").split()) - before
        print("  %.0f s; read over meanwhile: %d files of 60K" % (time.time() - t0, during))
        print("  " + "\n  ".join(l for l in (r.read("F1") + r.read("F2")).splitlines() if "Swap" in l))
        check("other programs ran during the save, their files coming and going", during >= 3, r.read("L"))
        x = os.path.join(r.work, "x")
        s = subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcsav.py"), r.path("LINCPC.SAV"), "-x", x],
                           capture_output=True, text=True)
        wrong = []
        for a in range(4):
            for b in "bcd":
                f = os.path.join(x, "root", "%s%d" % (b, a + 1))
                have = open(f, "rb").read()[:60000] if os.path.exists(f) else None
                if have != bigs[a]:
                    wrong.append((f, have and sum(p != q for p, q in zip(have, bigs[a]))))
        check("the image (tools/lcsav.py) has the twelve files whole", s.returncode == 0 and not wrong,
              (wrong, s.stdout[-300:], s.stderr[-300:]))
    return done("savenet")


if __name__ == "__main__":
    sys.exit(main())
