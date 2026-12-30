// hwinfo.cpp - hwtest's first program: what LinCPC found on this machine, and how fast its Z80 runs
#define HW_HEX
#include "hw.h"

enum { SPEED = 360 };                    // turns on a CPC with nothing else to do (measured in the emulators)

char b[64];

void crtc()                             // which CRTC: by what can be read back of it. R12 (where the picture starts)
{                                       // is never 0 here
    int r12 = portread(0xBC00, 12, 0xBF00), st = portread(0xBC00, 12, 0xBE00), i, s;
    int one = 0, zero = 0;
    say("  CRTC: ");
    if (r12 & 0x3F && r12 != 255) {
        if (r12 == st)
            say("type 3 or 4 (Plus, or a late 6128)");
        else
            say("type 0 (HD6845S, UM6845)");
    } else {
        for (i = 0; i < 800; i++) {     // type 1 has a status register: its bit 5 says that the frame flies back
            s = portread(0xBC00, 12, 0xBE00);
            if (s & 32)
                one++;
            else
                zero++;
        }
        say(one && zero ? "type 1 (UM6845R)" : "type 2 (MC6845)");
    }
    say(", read ");
    hex(r12);
    say(" ");
    hex(st);
    say("\n");
}

int main(int argc, char **argv)
{
    int i, n, fd;
    char *p, fds[4];
    long t, turns;
    begin(argc, argv, "machine", "what LinCPC finds here");
    sysinfo(SI_UNAME, 0, b);
    p = b + strlen(b) + 1;
    say("  LinCPC ");
    say(p);
    sysinfo(SI_MEM, 0, b);
    say(", ");
    num(word(b));
    say("K of RAM in ");
    n = b[6];
    num(n);
    say(" switched banks, ");
    num(word(b + 4));
    say(" of ");
    num(word(b + 2));
    say(" pages free\n");
    sysinfo(SI_HW, 0, b);
    say("  M4 Board: ");
    if (b[0]) {
        say("ROM slot ");
        num(b[0] - 1);
    } else
        say("no");
    say("; SYMBiFACE II clock: ");
    say(b[1] ? "yes" : "no");
    say("; mouse: ");
    say(b[2] ? "yes" : "no");
    say("; started from ");
    say(b[4] ? "ROM\n" : "disc\n");
    crtc();
    // the Z80's speed: turns of one loop in two seconds of the interrupt
    t = jiffies();
    while (jiffies() == t)
        ;
    t += 101;
    turns = 0;
    while (jiffies() < t) {
        for (i = 0; i < 100; i++)
            ;
        turns++;
    }
    say("  Z80: ");
    num((unsigned)(turns * 100 / SPEED));
    say("% of the speed expected\n");
    if (turns < SPEED * 6 / 10)
        bad("much slower than a CPC 6128");
    flush();
    if (h_rep[0]) {                     // the kernel's log goes into the report whole
        fd = open(h_rep, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) {
            fds[0] = 0;
            fds[1] = fd;
            fds[2] = fd;
            fds[3] = 0;
            i = spawnfd("/bin/dmesg", "", fds);
            close(fd);
            if (i > 0)
                waitpid(i, 0);
        }
    }
    done(HW_OK);
    return 0;
}
