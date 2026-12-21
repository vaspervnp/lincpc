// kexec.cpp - the system started from its files on the SD card (plan item 149, package base)
//
//      kexec           which system runs, and which is on the card
//      kexec -b        at boot (/etc/rc): the card's system started when it is another
//      kexec -i        puts the line of kexec -b into /etc/rc (cpk runs it when it installs base)
//      kexec -r        the card's system is tried again at the next boot, after one that did not start
//
//      on the PC:   tools/mkblob.py sdk/kexec/kx.asm build/kexec/kx.h kx
//                   tools/lcc.py sdk/kexec/kexec.cpp -o KEXEC -I build/kexec
//
// LinCPC boots from a disc or from ROMs, which a package cannot write. Package `base` puts the six
// files of the system (LCLOW.BIN, LCROOT.BIN, LCK1.BIN, LCK2.BIN, LCU1.BIN, LCU2.BIN: what the
// disc's loader reads) into /mnt/boot on the SD card. Every system has its build at #0042, a
// CRC-32 of the six (tools/kstamp.py; 0 in a kernel of before). At boot `kexec -b` compares that
// with the bytes at #0042 of the card's LCLOW.BIN: the same, and it is done; another, and it reads
// the card's system over the one that runs and starts it (kx.asm), as the loader would, with
// "Loading LinCPC" and a dot a file on the screen. So the
// disc or the ROMs start whatever system the card has, a few seconds later, and `cpk upgrade`
// brings a new one.
//
// /mnt/boot/TRYING is made before the switch and removed by the system that then runs. If it is
// there at a boot, the card's system did not come up last time: it is left alone until `kexec -r`.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include "kx.h"

enum { MT_M4FS = 5, KX_SRC = 14, KX_FILES = 16, KX_REC = 22, NFILES = 6, AT_BUILD = 0x42 };
const char *g_dir = "/mnt/boot/";
const char *g_trying = "/mnt/boot/TRYING";
// the files in the order of kx.asm's table, and the most each may be (a bank; the core and the
// seed share base RAM's second quarter while they are read)
const char *g_name[NFILES] = { "LCK1.BIN", "LCK2.BIN", "LCU1.BIN", "LCU2.BIN", "LCLOW.BIN", "LCROOT.BIN" };
char g_kx[kx_size];
char g_buf[72];

int desk_call(int address, int a, int b, int c, int d, int e);     // (the library's: a routine in memory)

char *find(char *s, const char *w)      // where w is in s, 0 if not
{
    int n = strlen(w);
    for (; *s; s++)
        if (!memcmp(s, w, n))
            return s;
    return 0;
}

int on_card(const char *p)              // a mount point that has the SD card mounted on it (the mount table)
{
    char b[64];
    for (int slot = 0; slot < 8; slot++)
        if (sysinfo(SI_MOUNT, slot, b) >= 0 && (b[0] || b[1]) && !strcmp(b + 10, p))
            return b[2] == MT_M4FS;
    return 0;
}

int run(const char *prog, const char *args)
{
    int pid = spawn(prog, args), st = 0;
    if (pid < 0)
        return -1;
    while (wait(&st) != pid)
        ;
    return st ? -1 : 0;
}

int card()                              // the card at /mnt: 0, or -1 when there is none
{
    if (on_card("/mnt"))
        return 0;
    run("/bin/mount", "/mnt");
    return on_card("/mnt") ? 0 : -1;
}

void path(const char *name)             // -> g_buf
{
    strcpy(g_buf, g_dir);
    strcat(g_buf, name);
}

void hex8(const char *b, char *out)     // four bytes, the highest first
{
    const char *d = "0123456789ABCDEF";
    for (int i = 0; i < 4; i++) {
        int v = b[3 - i] & 255;
        *out++ = d[v >> 4];
        *out++ = d[v & 15];
    }
    *out = 0;
}

int card_build(char *b)                 // the build of the card's system into b: 0, or -1 without one
{
    char head[AT_BUILD + 4];
    path("LCLOW.BIN");
    int fd = open(g_buf, O_RDONLY, 0);
    if (fd < 0)
        return -1;
    int n = read(fd, head, sizeof head);
    close(fd);
    if (n != sizeof head)
        return -1;
    memcpy(b, head + AT_BUILD, 4);
    return 0;
}

int add_rc()                            // the line of kexec -b into /etc/rc, after ram -b's (the
{                                       // programs are in their place then), else after mount /usr
    char rc[600], out[680];
    int fd = open("/etc/rc", O_RDONLY, 0);
    int n = fd < 0 ? -1 : read(fd, rc, sizeof rc - 1);
    if (fd >= 0)
        close(fd);
    if (n < 0)
        return 1;
    rc[n] = 0;
    if (find(rc, "kexec -b"))
        return 0;
    // (the shell takes a script of 255 bytes: the first line, a comment, gives its place)
    const char *line = "[ -f /usr/bin/kexec ] && kexec -b\n";
    char *p = rc;
    if (rc[0] == '#' && n + strlen(line) > 255) {
        p = strchr(rc, '\n');
        p = p ? p + 1 : rc;
    }
    char *m = find(p, "ram -b\n");
    int skip = 7;
    if (!m) {
        m = find(p, "mount /usr\n");
        skip = 11;
    }
    int at = m ? m - p + skip : 0;
    memcpy(out, p, at);
    strcpy(out + at, line);
    strcat(out, p + at);
    if (strlen(out) > 255) {
        printf("kexec: /etc/rc has no room for its line: [ -f /usr/bin/kexec ] && kexec -b\n");
        return 1;
    }
    fd = open("/etc/rc", O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0)
        return 1;
    write(fd, out, strlen(out));
    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
    const char *opt = argc > 1 ? argv[1] : "";
    char here[4], there[4], h[10], t[10];
    struct stat st;
    memcpy(here, (const char *)AT_BUILD, 4);
    hex8(here, h);
    if (!strcmp(opt, "-i")) {
        if (geteuid()) {
            printf("kexec: -i is for root\n");
            return 1;
        }
        if (card() < 0 || card_build(there) < 0) {
            // (cpk wrote the files to /mnt with no card mounted there: they are in memory)
            printf("kexec: the system files are not on the SD card: mount /mnt, and install base again\n");
            return 1;
        }
        if (add_rc())
            return 1;
        hex8(there, t);
        if (memcmp(here, there, 4))
            printf("kexec: system %s is on the SD card (%s runs): it starts at the next boot\n", t, h);
        return 0;
    }
    if (card() < 0 || card_build(there) < 0) {
        if (!*opt)
            printf("system %s runs; none on the SD card (/mnt/boot: package base)\n", h);
        return *opt ? 1 : 0;
    }
    hex8(there, t);
    int same = !memcmp(here, there, 4), tried = stat(g_trying, &st) >= 0;
    if (!strcmp(opt, "-r")) {
        if (geteuid()) {
            printf("kexec: -r is for root\n");
            return 1;
        }
        unlink(g_trying);
        printf("kexec: system %s of the SD card starts at the next boot\n", t);
        return 0;
    }
    if (strcmp(opt, "-b")) {
        if (same)
            printf("system %s runs, the SD card's\n", h);
        else
            printf("system %s runs; %s is on the SD card%s\n", h, t,
                   tried ? ", and did not start: kexec -r to try it again" : ": it starts at the next boot");
        return 0;
    }
    if (geteuid())
        return 1;
    if (same) {                         // the card's system runs: it came up
        if (tried)
            unlink(g_trying);
        return 0;
    }
    if (tried) {
        printf("kexec: system %s of the SD card did not start: %s runs (kexec -r to try it again)\n", t, h);
        return 1;
    }
    // the lengths, into kx.asm's table; a file missing or of no length it could be: nothing starts
    memcpy(g_kx, kx_code, kx_size);
    for (int i = 0; i < NFILES; i++) {
        path(g_name[i]);
        if (stat(g_buf, &st) < 0 || st.st_sizehi || !st.st_size || st.st_size > 0x4000) {
            printf("kexec: %s is not a system file: %s runs\n", g_buf, h);
            return 1;
        }
        char *r = g_kx + KX_FILES + i * KX_REC;
        r[3] = st.st_size;
        r[4] = st.st_size >> 8;
    }
    g_kx[KX_SRC] = *(const char *)4;    // (from a disc or from ROMs: the new one is told the same)
    // where it runs: under #C000 (the M4's ROM comes in above), and not where it lies now
    unsigned a = (unsigned)g_kx, to = a < 0xA000 ? 0xB000 : 0x8000;
    for (int i = 0; i < kx_nrel; i++)
        g_kx[kx_rel[i]] += to >> 8;
    int fd = open(g_trying, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        printf("kexec: the SD card cannot be written: %s runs\n", h);
        return 1;
    }
    close(fd);
    msleep(100);                        // (the card's own work done)
    desk_call((int)a, 0, 0, 0, 0, 0);   // (it does not come back)
    return 1;
}
