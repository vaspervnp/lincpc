// hwclock.cpp - the SYMBiFACE II's clock: its battery, its pace against the CPC's interrupt, and `date` setting it
#define HW_RATE
#include "hw.h"

int reg(int r)                          // a register of the DS12887
{
    return portread(0xFD15, r, 0xFD14);
}

int val(int r)                          // one of its numbers, whether it counts in binary or in decimal digits
{
    int v;
    while (reg(10) & 128)               // (it is just counting on)
        ;
    v = reg(r);
    return reg(11) & 4 ? v : (v >> 4) * 10 + (v & 15);
}

void two(int n, int c)
{
    char t[4];
    t[0] = '0' + n / 10 % 10;
    t[1] = '0' + n % 10;
    t[2] = c;
    t[3] = 0;
    say(t);
}

void add(char *s, int n, int c)
{
    s = s + strlen(s);
    if (n > 99) {
        itoa(n, s);
        s = s + 4;
    } else {
        *s++ = '0' + n / 10;
        *s++ = '0' + n % 10;
    }
    *s++ = c;
    *s = 0;
}

int set(int y, int mo, int d, int h, int mi, int s)     // by the command `date`, as a person does it
{
    char a[24], f[4];
    int pid, st = 1;
    a[0] = 0;
    add(a, d, '/');
    add(a, mo, '/');
    add(a, y, ' ');
    add(a, h, ':');
    add(a, mi, ':');
    add(a, s, 0);
    f[0] = 0;
    f[1] = 1;
    f[2] = 2;
    f[3] = 0;
    pid = spawnfd("/bin/date", a, f);
    if (pid > 0)
        wait(&st);
    return st;
}

int main(int argc, char **argv)
{
    struct lc_time t;
    char b[64];
    int s0, s, n, h, mi, sec;
    long j0, j;
    begin(argc, argv, "clock", "the SYMBiFACE II's real-time clock (twelve seconds)");
    sysinfo(SI_HW, 0, b);
    if (!b[1]) {
        say("  none here\n");
        done(HW_SKIP);
    }
    if (!(reg(13) & 128))
        bad("its battery is flat: it does not keep the time");
    say("  it says ");
    two(val(7), '/');
    two(val(8), '/');
    two(val(9), ' ');
    two(val(4) & 127, ':');
    two(val(2), ':');
    two(val(0), '\n');
    // its seconds against the interrupt's fiftieths
    s0 = val(0);
    j0 = jiffies();
    while ((s = val(0)) == s0)
        if (jiffies() - j0 > 150) {
            bad("it stands still");
            done(HW_BAD);
        }
    j0 = jiffies();
    for (n = 0; n < 10; n++) {
        s0 = s;
        while ((s = val(0)) == s0)
            if (jiffies() - j0 > 1000) {
                bad("it stops now and then");
                done(HW_BAD);
            }
    }
    j = jiffies() - j0;
    say("  ten of its seconds: ");
    tenths(j / 5);
    say(" of the CPC's\n");
    if (j < 490 || j > 510)
        bad("the two do not agree");
    // set by `date`, and read back from the chip; then as it was, with the seconds that went by
    gettime(&t);
    j0 = jiffies();
    if (set(2031, 2, 28, 23, 59, 58)) {
        say("  (only root sets it: not tried)\n");
        done(HW_OK);
    }
    sleep(3);
    if (val(9) == t.year % 100 && val(8) == t.month && val(7) == t.day)
        bad("it does not take the time it is set to (an emulator's does not)");
    else if (val(9) != 31 || val(8) != 3 || val(7) != 1 || val(4) != 0 || val(2) != 0)
        bad("set to 28/02/2031 23:59:58, it is not at 01/03/2031 00:00 three seconds later");
    else
        say("  set with `date`, and over midnight of a February: right\n");
    n = (int)((jiffies() - j0 + 25) / HZ);
    h = t.hour;
    mi = t.minute;
    sec = t.second + n;
    if (sec > 59) {
        sec -= 60;
        mi++;
    }
    if (mi > 59) {
        mi = 0;
        h++;
    }
    if (h > 23) {                       // (at midnight: a second before it, rather than a wrong date)
        h = 23;
        mi = 59;
        sec = 59;
    }
    set(t.year, t.month, t.day, h, mi, sec);
    if (val(2) != mi || val(7) != t.day)
        bad("it did not go back to the time it had: set it with date");
    done(HW_OK);
    return 0;
}
