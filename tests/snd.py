#!/usr/bin/env python3
"""Test the sound (snd: src/k2/snd.asm, the AY driver in src/low/snd.asm, sdk/include/snd.h) and the
joystick as cursor keys (src/low/kbd.asm).

    python3 tests/snd.py                (or: make test-snd)

A C++ program queues notes, and the test reads the AY's registers in the emulator frame by frame
(cpc.psg_regs):

  - a tune of three notes on channel A, a tone that falls and fades on B, a noise on C: the
    periods, the volumes, the mixer (the tone and noise bits, and port A left an input for the
    keyboard);
  - a full queue (8 notes), snd_busy, snd_stop;
  - another program gets EBUSY, the terminal's bell is silent while a program has the sound;
  - the program ends without snd_close: silence, and the sound is free;
  - the bell (BEL) beeps when no program has the sound;
  - the joystick: a raw reader gets the cursor keys' sequences, and RETURN for the fire button;
  - with a RAM expansion, the same in C# through LinCPC.Audio, every member of it.
It runs in the 576K emulator (python3 tests/snd.py) and in the plain 6128 (tests/snd.py 128K).
"""
import os, shutil, subprocess, sys, tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.join(ROOT, "tests"))
BUILD = os.path.join(ROOT, "build", "sndtest")
bad = 0

PROG = r"""#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <lincpc.h>
#include <snd.h>

char notes[10 * 6];

int main(int argc, char **argv)
{
    int n, b, c, pid, st;
    char *what = argc > 1 ? argv[1] : "";
    if (strcmp(what, "try") == 0) {             /* the sound is another program's */
        n = snd_play(1, notes, 1);
        printf("try %d %d\n", n, errno);
        return 0;
    }
    if (strcmp(what, "bel") == 0) {
        printf("rang\a\n");
        return 0;
    }
    if (strcmp(what, "joy") == 0) {             /* raw: what each key gives, in hex, until q */
        ioctl(0, TIOCSFLAGS, COOKED & ~(1 << TL_ICANON) & ~(1 << TL_ECHO));
        printf("joy ready\n");
        for (;;) {
            c = getchar();
            if (c == 'q' || c < 0)
                break;
            printf("<%x>", c);
        }
        ioctl(0, TIOCSFLAGS, COOKED);
        printf("\njoy done\n");
        return 0;
    }
    snd_note(notes, snd_pitch(4, 0), 0, 12, 0, 10, 0);          /* C4 E4 G4 on A */
    snd_note(notes + 6, snd_pitch(4, 4), 0, 12, 0, 10, 0);
    snd_note(notes + 12, snd_pitch(4, 7), 0, 12, 0, 10, 0);
    n = snd_play(0, notes, 3);
    snd_note(notes, 300, 0, 15, 2, 20, -10);                    /* B: falls, fades */
    snd_play(1, notes, 1);
    snd_noise(2, 15, 30, 14);                                   /* C: a noise */
    printf("tune %d\n", n);
    getchar();
    for (n = 0; n < 10; n++)
        snd_note(notes + n * 6, 400 + n, 0, 9, 0, 200, 0);
    n = snd_play(0, notes, 10);
    b = snd_busy(0);
    printf("fill %d %d\n", n, b);
    getchar();
    snd_stop(1);
    printf("stopped %d\n", snd_busy(0));
    snd_tone(1, 500, 250, 10);                                  /* a long one on B */
    pid = spawn("/usr/bin/sndt", "try");
    wait(&st);
    printf("\a");                                               /* no beep: the sound is ours */
    printf("held\n");
    getchar();
    exit(0);                                                    /* without snd_close */
}
"""

# notes of a frame each, every one a little lower, queued at any moment
RISE = r"""#include <stdlib.h>
#include <snd.h>

char notes[6];

int main()
{
    int n, b, c;
    n = 100;
    for (b = 0; b < 3000; b++) {
        if (b % 64 == 0) {                  /* (a rest beside them: when nothing goes on, the tick makes silence) */
            snd_note(notes, 0, 0, 0, 0, 200, 0);
            snd_play(2, notes, 1);
        }
        for (c = 0; c < 2; c++, n++) {
            snd_note(notes, n & 4095, 0, 9, 0, 1, 0);
            snd_play(0, notes, 1);
            snd_play(1, notes, 1);
        }
        while (snd_busy(0) > 4)
            ;
        for (c = rand() % 700; c; c--)
            ;
    }
    return 0;
}
"""

# the same in C#, through LinCPC.Audio (sdk/cs/lib): every member of it
PROGCS = r"""using LinCPC.Audio;

var tune = new byte[3 * Sound.NoteSize];
Sound.SetNote(tune, 0, Sound.Pitch(4, 9), 0, 11, 0, 20, 0);
Sound.SetNote(tune, 1, Sound.Period(1000), 0, 11, 0, 20, 0);
Sound.SetNote(tune, 2, 0, 0, 0, 0, 1, 0);
int n = Sound.Play(0, tune, 0, 2);
Sound.Tone(1, 333, 150, 13);
Sound.Noise(2, 9, 150, 15);
Console.WriteLine($"cs {n} {Sound.Busy(0)} {Sound.Busy(1)} {Sound.QueueLength}");
try { Sound.Play(3, tune); } catch (ArgumentOutOfRangeException) { Console.WriteLine("channel 3 refused"); }
Console.ReadLine();
Sound.Stop(2);
Console.WriteLine($"b {Sound.Busy(1)}");
Console.ReadLine();
Sound.Stop();
Console.WriteLine($"all {Sound.Busy(0) + Sound.Busy(1) + Sound.Busy(2)} {Sound.Play(0, tune)}");
Sound.Close();
Console.Beep();
Console.WriteLine("closed");
"""


def check(what, ok, show=None):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
        if show:
            print(show() if callable(show) else show)
    return ok


def run(label):
    import cpctest
    import cc as cctest
    work = tempfile.mkdtemp(prefix="sndtest")
    try:
        for name, text in (("sndt", PROG), ("sndr", RISE)):
            open(os.path.join(work, name + ".cpp"), "w").write(text)
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcc.py"), name + ".cpp", "-o", name.upper(),
                            "--pages", "6", "--no-map"], cwd=work, check=True, stdout=subprocess.DEVNULL)
        dsk = os.path.join(BUILD, "snd.dsk")
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "CPK")
        cs = label != "128K"            # (C# wants a RAM expansion)
        files = ["SNDT", "SNDR"]
        if cs:
            open(os.path.join(work, "sndcs.cs"), "w").write(PROGCS)
            subprocess.run([sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "sndcs.cs", "-o", "SNDCS"],
                           cwd=work, check=True, stdout=subprocess.DEVNULL)
            files.append("SNDCS")
        for f in files:
            subprocess.run(["iDSK", dsk, "-i", os.path.join(work, f), "-t", "2"], check=True,
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        s = cctest.login(dsk)
        sym = s.sym
        until = cctest.until
        until(s, "cp /media/fd0/sndt /usr/bin/sndt; chmod 755 /usr/bin/sndt", "cp")
        regs = s.cpc.psg_regs

        def period(r, ch):
            return r[ch * 2] | (r[ch * 2 + 1] & 15) << 8

        s.line("clear; sndt; echo mark_a=$?", settle=0)
        s.wait_for("tune 3", frames=1500, step=1)
        n = s.byte(sym["JIFFIES"])      # (sampled in the middle between two ticks of the kernel's clock, whose
        while s.byte(sym["JIFFIES"]) == n:      # place in the emulator's frame is another one after every boot)
            s.cpc.run_us(200)
        s.cpc.run_us(8000)
        seen = []
        for _ in range(45):             # 45 frames: the tune, the slide, the noise
            seen.append(regs())
            s.frames(1)
        while seen and seen[0][8] == seen[0][9] == 0:  # (the frames before the first tick)
            seen.pop(0)
        first = seen[0]
        check("a tune on A, a falling tone on B, a noise on C: the mixer, port A an input",
              first[7] & 0x40 == 0 and first[7] & 1 == 0 and first[7] & 2 == 0 and first[7] & 0x20 == 0
              and first[6] == 15 and first[8] == 12, lambda: [hex(v) for v in first])
        tune = []
        for r in seen:
            p = period(r, 0)
            if r[8] and (not tune or tune[-1] != p):
                tune.append(p)
        check("A plays C4 E4 G4 (periods 239 190 159), 10 frames each, then is silent",
              tune == [239, 190, 159] and seen[-1][8] == 0
              and sum(1 for r in seen if r[8] and period(r, 0) == 190) in (9, 10, 11), lambda: (tune, [r[8] for r in seen]))
        bp = [period(r, 1) for r in seen[:18]]
        bv = [r[9] for r in seen[:18]]
        check("B falls by 10 a frame and fades a step every 2 frames",
              all(bp[i] - bp[i + 1] == 10 for i in range(len(bp) - 1)) and bv[0] >= 14
              and bv[-1] < bv[0] - 6, lambda: (bp, bv))
        check("C: noise only (its tone bit off), quieter as it goes",
              first[7] & 4 != 0 and seen[20][10] < first[10] and seen[-1][10] == 0,
              lambda: ([hex(r[7]) for r in seen[:3]], [r[10] for r in seen]))

        s.cpc.key_down(13); s.frames(5); s.cpc.key_up(13)
        s.wait_for("fill", frames=1500, step=1)
        s.frames(5)
        t = s.text()
        line = [l for l in t.splitlines() if l.startswith("fill")]
        nb = line[0].split()[1:] if line else ["?", "?"]
        check("a full queue: snd_play queues 8 (9 if the tick took one meanwhile), snd_busy agrees",
              nb[0] in ("8", "9") and nb[0] == nb[1] and period(regs(), 0) == 400 and regs()[8] == 9, lambda: (t, regs()))
        s.cpc.key_down(13); s.frames(5); s.cpc.key_up(13)
        s.wait_for("held", frames=1500, step=1)
        s.frames(3)
        r = regs()
        t = s.text()
        check("snd_stop: A silent and its queue empty; another program gets EBUSY; no bell while it is ours",
              "stopped 0" in t and "try -1 16" in t and r[8] == 0 and r[9] == 10 and period(r, 1) == 500,
              lambda: (t, r))
        check("the sound is the program's", s.byte(sym["SND_OWNER"]) != 0)
        s.cpc.key_down(13); s.frames(5); s.cpc.key_up(13)
        ok = s.wait_for("mark_a=0", frames=1500)
        s.frames(3)
        r = regs()
        check("its end without snd_close: silence, and the sound is nobody's",
              ok and r[8] == r[9] == r[10] == 0 and s.byte(sym["SND_OWNER"]) == 0, lambda: (s.text(), r))

        # each note goes where it belongs, whenever it is queued: until plan item 240 the tick could come between the two
        # numbers its place is worked out of, and an old note was played (one in some 1300: a wrong note a minute)
        until(s, "rm /usr/bin/sndt; cp /media/fd0/sndr /usr/bin/sndr; chmod 755 /usr/bin/sndr", "cr")
        s.line("clear; sndr; echo mark_r=$?", settle=0)
        last, back, heard = [0] * 2, [], 0
        for k in range(7000):
            s.frames(1)
            r = regs()
            if not r[8]:
                if "mark_r=0" in s.text():
                    break
                continue
            heard += 1
            for ch in range(2):
                p = period(r, ch)
                if r[8 + ch] and 0 < (last[ch] - p) % 4096 < 100:       # (12 bits: it begins again at 0)
                    back.append((k, ch, last[ch], p))
                last[ch] = p
        check("six thousand notes on two channels, queued at any moment: none is played out of its turn", heard > 5000 and not back, lambda: (heard, len(back), back[:6]))

        until(s, "rm /usr/bin/sndr; cp /media/fd0/sndt /usr/bin/sndt; chmod 755 /usr/bin/sndt", "cs")
        s.line("clear; sndt bel; echo mark_b=$?", settle=0)
        s.wait_for("rang", frames=1500, step=1)
        s.frames(2)
        r = regs()
        check("BEL beeps when no program has the sound (800 Hz on A, and it fades away)",
              period(r, 0) == 78 and 0 < r[8] <= 12 and r[7] & 1 == 0, lambda: r)
        s.frames(40)
        check("and stops", regs()[8] == 0, regs)

        s.line("clear; sndt joy; echo mark_c=$?", settle=0)
        s.wait_for("joy ready", frames=1500)
        s.frames(10)
        s.cpc.set_joystick_type(1)
        for m in (1, 2, 4, 8, 16):      # up, down, left, right, fire
            s.cpc.joystick(m)
            s.frames(4)
            s.cpc.joystick(0)
            s.frames(8)
        s.cpc.set_joystick_type(0)
        s.cpc.key_down("q"); s.frames(4); s.cpc.key_up("q")
        ok = s.wait_for("mark_c=0", frames=1500)
        t = s.text().replace("\n", "")
        check("the joystick: the cursor keys' sequences (ESC [ A, B, D, C) and RETURN for fire",
              ok and "<1b><5b><41><1b><5b><42><1b><5b><44><1b><5b><43><d>" in t, lambda: s.text())
        if not cs:
            return

        until(s, "cp /media/fd0/sndcs /usr/bin/sndcs; chmod 755 /usr/bin/sndcs", "cs")
        s.line("clear; sndcs; echo mark_d=$?", settle=0)
        ok = s.wait_for("channel 3", frames=3000, step=2)
        s.frames(5)
        r = regs()
        check("C#: Pitch, Period, SetNote, Play from a note on, Tone, Noise, Busy; a channel that is none",
              ok and "cs 2 2 1 8" in s.text() and period(r, 0) == 142 and r[8] == 11 and period(r, 1) == 333
              and r[9] == 13 and r[6] == 9 and r[7] & 0x20 == 0, lambda: (s.text(), r))
        s.cpc.key_down(13); s.frames(5); s.cpc.key_up(13)
        s.wait_for("b 0", frames=1500, step=2)
        s.frames(3)
        r = regs()
        check("C#: Stop(2): B silent", "b 0" in s.text() and r[9] == 0 and r[10] != 0, lambda: (s.text(), r))
        s.cpc.key_down(13); s.frames(5); s.cpc.key_up(13)
        ok = s.wait_for("mark_d=0", frames=1500, step=1)
        s.frames(2)
        r = regs()
        check("C#: Stop(), Play's count, Close, and Console.Beep() beeps once the sound is free",
              ok and "all 0 3" in s.text() and "closed" in s.text() and period(r, 0) == 78 and r[8] > 0
              and r[10] == 0, lambda: (s.text(), r))
    finally:
        shutil.rmtree(work, ignore_errors=True)


def main():
    os.makedirs(BUILD, exist_ok=True)
    run(sys.argv[1] if len(sys.argv) > 1 else "576K")
    print("snd: %s" % ("all ok" if not bad else "%d FAILED" % bad))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
