// hwmem.cpp - the memory test of hwtest: every page that is free is written, read back and compared, and
// once more with every bit turned round.
//
// It goes through the RAM file system, so it is the memory as LinCPC uses it: all banks of an expansion,
// by the kernel's own switching. Every 256 bytes begin with their own number: a page that answers at two
// addresses is found too. The kernel's own pages and those of running programs are not in it.
#define HW_HEX
#define HW_KEY
#include "hw.h"

enum { BLOCK = 1024, FILE_K = 48, MAXF = 100 };
char *g_pat, *g_buf, g_name[16];
char *g_bank0, *g_bank1;                // the lowest and the highest bank a file's pages came from
char *g_free;
int g_banks;

void name(int f)
{
    strcpy(g_name, "/tmp/hwmem");
    itoa(f, g_name + 10);
}

void stamp(char *b, int f, int k)       // the pattern, each page of it with its number
{
    int i;
    for (i = 0; i < BLOCK; i += 256) {
        b[i] = f;
        b[i + 1] = k;
        b[i + 2] = i >> 8;
        b[i + 3] = ~(f + k);
    }
}

void banks(int f)                       // which banks have fewer free pages than before? (f -1: only look)
{
    char b[64];
    int i, lo = 255, hi = 0;
    for (i = 0; i < g_banks; i++) {
        if (sysinfo(SI_BANK, i, b) < 0)
            continue;
        if (f >= 0 && b[2] != g_free[i]) {
            if (lo == 255)
                lo = i;
            hi = i;
        }
        g_free[i] = b[2];
    }
    if (f >= 0) {
        g_bank0[f] = lo;
        g_bank1[f] = hi;
    }
}

void at(int f, int k)                   // where a fault is
{
    char b[64];
    say("  FAULT: file ");
    num(f);
    say(", ");
    num(k);
    say("K; bank ");
    num(g_bank0[f]);
    if (g_bank1[f] != g_bank0[f]) {
        say(" to ");
        num(g_bank1[f]);
    }
    if (sysinfo(SI_BANK, g_bank0[f], b) >= 0) {
        say(" (");
        hex(b[0]);
        say(")");
    }
    say("\n");
    h_bad++;
}

void own()                              // the memory of programs: as much of it as this one could get
{
    int size = (stackroom() - 700) & 0xFC00, pass, k;
    char *p = malloc(size);
    for (pass = 0; pass < 2; pass++) {
        for (k = 0; k < size; k += BLOCK) {
            stamp(g_pat, pass, k >> 10);
            memcpy(p + k, g_pat, BLOCK);
        }
        for (k = 0; k < size; k += BLOCK) {
            stamp(g_pat, pass, k >> 10);
            if (memcmp(p + k, g_pat, BLOCK))
                bad("the memory of programs");
        }
        for (k = 0; k < BLOCK; k++)
            g_pat[k] = ~g_pat[k];
    }
    say("  ");
    num(size >> 10);
    say("K of the memory of programs\n");
}

int main(int argc, char **argv)
{
    int f, k, n, fd, files, full, pass, i, c;
    int total = 0, wrote;
    begin(argc, argv, "memory", "all that is free, written and read (ESC leaves it)");
    g_pat = malloc(BLOCK);
    g_buf = malloc(BLOCK);
    g_bank0 = malloc(MAXF);
    g_bank1 = malloc(MAXF);
    g_free = malloc(256);
    sysinfo(SI_MEM, 0, g_buf);
    g_banks = g_buf[6] & 255;
    if (g_banks == 0)
        g_banks = 256;
    for (i = 0; i < BLOCK; i++)
        g_pat[i] = i * 37 + (i >> 8) * 91;
    own();
    c = 0;
    for (pass = 0; pass < 2 && c != 27; pass++) {
        scr(pass ? "  the other way round: " : "  ");
        banks(-1);
        wrote = 0;
        full = 0;
        for (f = 0; f < MAXF && !full && c != 27; f++) {
            name(f);
            fd = open(g_name, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd < 0)
                break;
            for (k = 0; k < FILE_K && !full; k++) {
                stamp(g_pat, f, k);
                n = write(fd, g_pat, BLOCK);
                if (n != BLOCK)
                    full = 1;           // (what was written of the last block is not looked at)
                else
                    wrote++;
            }
            close(fd);
            banks(f);
            scr("w");
            c = key(0);
        }
        files = f;
        for (f = 0; f < files; f++) {
            name(f);
            fd = c == 27 ? -1 : open(g_name, O_RDONLY, 0);
            if (fd >= 0) {
                for (k = 0; k < FILE_K && wrote > 0; k++, wrote--) {
                    n = read(fd, g_buf, BLOCK);
                    stamp(g_pat, f, k);
                    if (n != BLOCK) {
                        at(f, k);
                        badno("read");
                        break;
                    }
                    if (memcmp(g_buf, g_pat, BLOCK)) {
                        at(f, k);
                        for (i = 0; g_buf[i] == g_pat[i]; i++)
                            ;
                        say("  byte ");
                        num(i);
                        say(": wrote ");
                        hex(g_pat[i]);
                        say(", read ");
                        hex(g_buf[i]);
                        say("\n");
                        if (h_bad > 12) {
                            say("  (more of them: not looked for)\n");
                            c = 27;
                            break;
                        }
                    }
                    total++;
                }
                close(fd);
            }
            unlink(g_name);
            scr("r");
            if (c != 27)
                c = key(0);
        }
        for (i = 0; i < BLOCK; i++)
            g_pat[i] = ~g_pat[i];
        scr("\n");
    }
    say("  ");
    num(total >> 1);
    say("K of files, in ");
    num(g_banks);
    say(" banks: all of it twice\n");
    if (c == 27 && !h_bad)
        done(HW_SKIP);
    done(HW_OK);
    return 0;
}
