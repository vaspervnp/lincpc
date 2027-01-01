// dsk.cpp - floppies into disc images (.dsk) and back (plan item 234)
//
//      dsk read [-b] [-2] [-t TRACKS] FILE.dsk     the disc into a file
//      dsk write [-b] [-n] [-y] FILE.dsk           a file onto a disc, which is formatted as the image is;
//                                                  -n: not read back; -y: does not ask first
//      dsk format [-b] [-s] [-y]                   an empty disc of AMSDOS's DATA format; -s: SYSTEM
//      dsk list FILE.dsk                           the files in an image
//      dsk get FILE.dsk NAME [TO]                  one of them
//          -b  drive B     -2  both sides     -q  one line at the end alone
//
// The image is what the disc's controller says of it: each track's sectors in their order, with their numbers, sizes,
// marks of deletion and errors of reading, as the emulators' files have them (CPCEMU's format; the "extended" one if the
// tracks differ or something could not be read). What only a copier's tricks can write (sectors of several sizes on a
// track, weak ones) can be read into an image and not be written from one, and it says so.
//
// The controller is driven from here (fdc.asm), not by the kernel, which must not have the disc mounted meanwhile.
//
//      tools/lcc.py sdk/dsk/dsk.cpp -o DSK -I build/dsk --pages 52
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include "fdcb.h"

enum { LIST = 16, MAXSEC = 29, BUF = 6400, TINFO = 256, CMD = 9, MAXT = 84 };
int desk_call(int address, int a, int b, int c, int d, int e);
int g_at;                               // where fdc.asm's code is
char *g_list;                           // commands and their results, LIST bytes each
char *g_buf;                            // a track's bytes, as they lie on it
char *g_info;                           // an image's block about a track; its first block at the end
char g_size[MAXT * 2];                  // the size of each track in the image, in pages of 256
int g_unit, g_sides = 1, g_tracks, g_quiet, g_yes, g_fast;
int g_bad;                              // sectors that could not be read or written well
long g_lost;                            // jiffies in which the clock stood still
const char *g_file;

// ---- the controller -------------------------------------------------------------------------------------
void fdc_begin()
{
    int i;
    char *h;
    g_at = (int)fdc_code;
    h = (char *)g_at - 1;
    for (i = 0; i < fdc_nrel; i++) {
        h += fdc_gap[i];
        *(unsigned *)h += g_at;
    }
}

void motor(int on)
{
    desk_call(g_at + 3, 0xFA7E, on, 0, 0, 0);
}

int run(int count, char *buf, int n)    // the first count commands of g_list: how many were done
{
    int k = desk_call(g_at, (int)g_list, count, (int)buf, n, 0);
    unsigned *w = (unsigned *)(g_at + 6);
    g_lost += ((long)*w * 10 + (n == CMD ? 17000L * count : 0)) / 20000;
    *w = 0;
    return k;
}

char *cmd(int k, int a, int b, int c)   // the entry k of g_list, its first bytes
{
    char *e = g_list + k * LIST;
    memset(e, 0, LIST);
    e[0] = a;
    e[1] = b;
    e[2] = c;
    return e;
}

int ready()                             // is there a disc, and may it be written? 1, 2 (it may not), 0 none
{
    char *e = cmd(0, 4, g_unit, 0);
    if (run(1, g_buf, 2) != 1 || !(e[9] & 0x20))
        return 0;
    return e[9] & 0x40 ? 2 : 1;
}

int seek(int track)                     // the head there (0: found anew): 0, or -1
{
    char *e;
    int i;
    if (track)
        cmd(0, 15, g_unit, track);
    else
        cmd(0, 7, g_unit, 0);
    if (run(1, g_buf, track ? 3 : 2) != 1)
        return -1;
    for (i = 0; i < 150; i++) {
        msleep(20);
        e = cmd(0, 8, 0, 0);
        if (run(1, g_buf, 1) != 1)
            return -1;
        if (e[9] & 0x20) {
            msleep(20);                 // (the head comes to rest)
            return e[9] & 0xC0 ? -1 : 0;
        }
        if ((e[9] & 0xC0) == 0x40)      // (the drive is not ready)
            return -1;
    }
    return -1;
}

int spin()                              // the motor at its speed, the head at track 0: 0, or why not
{
    char *e = cmd(0, 3, 0xA1, 3);       // (step rate and head times as AMSDOS sets them; no DMA)
    int k;
    if (run(1, g_buf, 3) != 1)
        return -1;
    motor(1);
    msleep(1000);
    k = ready();
    if (!k)
        return -2;
    if (seek(0) < 0 && seek(0) < 0)     // (once more: a head beyond track 77 needs two)
        return -2;
    return k == 2 ? 2 : 0;
}

// ---- tracks ----------------------------------------------------------------------------------------------
int g_ns;                               // the sectors of the track, in their order, 8 bytes each as an image has them:
char g_sec[MAXSEC * 8];                 // C H R N, ST1, ST2, how many bytes

int find_ids(int side, int first)       // the sectors' numbers of the track under the head: how many, -1: no disc
{
    int n = 12, i, k;
    char *e;
    for (;;) {
        for (i = 0; i < n; i++)
            cmd(i, 0x4A, g_unit | side << 2, 0);
        k = run(n, g_buf, 2);
        if (k != n)
            return -1;
        if (g_list[9] & 8)
            return -1;
        if (g_list[9] & 0xC0)
            return 0;                   // (nothing is written on it)
        for (i = 1; i < n; i++)
            if (!memcmp(g_list + i * LIST + 12, g_list + 12, 4))
                break;
        if (i < n || n == MAXSEC + 1)
            break;
        n = MAXSEC + 1;
    }
    if (i == n)
        i--;
    k = i;
    // They begin where the head is now, which is behind the last that was read; that is best for reading them
    for (i = 0; i < k; i++) {
        e = g_sec + i * 8;
        memset(e, 0, 8);
        memcpy(e, g_list + ((n + i) % k) * LIST + 12, 4);
    }
    return k;
}

int bytes_of(const char *s)             // a sector's length by its N
{
    return s[3] > 6 ? 0 : 128 << s[3];
}

int good(const char *e)                 // the results of a transfer
{
    return !(e[9] & 8) && !(e[10] & 0x37) && !(e[11] & 0x33);
}

char *transfer(int k, int what, int side, const char *s)
{
    char *e = cmd(k, what, g_unit | side << 2, s[0]);
    e[3] = s[1];
    e[4] = s[2];
    e[5] = s[3];
    e[6] = s[2];
    e[7] = 0x2A;
    e[8] = 0xFF;
    return e;
}

int read_track(int t, int side)         // its sectors into g_sec and g_buf: 0, or -1: the disc is gone
{
    int i, k, at, all, n, tries;
    char *e, *s;
    motor(1);                           // (the kernel stops it some seconds after it used the disc itself)
    g_ns = find_ids(side, 0);
    if (g_ns < 0)
        return -1;
    for (i = all = 0; i < g_ns; i++) {
        k = bytes_of(g_sec + i * 8);
        if (all + k > BUF || !k) {      // (a sector longer than a track: not even its own drive reads it)
            g_ns = i;
            g_bad++;
            break;
        }
        all += k;
    }
    memset(g_buf, 0xE5, all);
    for (i = 0; i < g_ns; i++)
        transfer(i, 0x46, side, g_sec + i * 8);
    if (g_ns && run(g_ns, g_buf, CMD) != g_ns)
        return -1;
    n = 0;
    for (i = at = 0; i < g_ns; i++) {
        s = g_sec + i * 8;
        k = bytes_of(s);
        e = g_list + i * LIST;
        s[4] = e[10];
        s[5] = e[11];
        if (!good(e))
            n++;
    }
    if (n)                              // what went wrong again, each on its own
        for (i = at = 0; i < g_ns; i++) {
            s = g_sec + i * 8;
            k = bytes_of(s);
            for (tries = 0; tries < 4 && (s[4] & 0x37 || s[5] & 0x33); tries++) {
                if (tries == 2 && (seek(0) < 0 || seek(t) < 0))
                    return -1;
                e = transfer(0, 0x46, side, s);
                if (run(1, g_buf + at, CMD) != 1 || e[9] & 8)
                    return -1;
                s[4] = e[10];
                s[5] = e[11];
            }
            at += k;
        }
    for (i = 0; i < g_ns; i++) {
        s = g_sec + i * 8;
        k = bytes_of(s);
        s[4] &= 0x37;                   // (that it was the last sector asked for is no error)
        s[5] &= 0x73;
        if (s[4] || s[5] & 0x33)
            g_bad++;
        s[6] = k;
        s[7] = k >> 8;
    }
    return 0;
}

// ---- words -----------------------------------------------------------------------------------------------
void progress(const char *what, int t)
{
    if (!g_quiet)
        printf("\r%s %d ", what, t);
}

int say(const char *s, const char *t)
{
    printf("%s%s%s\n", g_quiet ? "" : "\r", s, t);
    return 1;
}

int no_disc(int why)
{
    motor(0);
    return say(why == -1 ? "The floppy controller does not answer" : "There is no disc in drive ", why == -1 ? "" : g_unit ? "B" : "A");
}

int mounted()                           // the kernel has the disc
{
    char b[64];
    int i;
    for (i = 0; i < 8 && !g_unit; i++)
        if (sysinfo(SI_MOUNT, i, b) >= 0 && (b[0] || b[1]) && !strcmp(b + 10, "/media/fd0")) {
            say("The disc is in use: umount /media/fd0", "");
            return 1;
        }
    return 0;
}

int sure(const char *what)
{
    char c[8];
    int i;
    if (g_yes)
        return 1;
    printf("%s in drive %c: all that is on it goes. Go on (y/n)? ", what, 'A' + g_unit);
    i = read(0, c, 8);
    return i > 0 && (c[0] | 32) == 'y';
}

void clock_on()                         // the clock goes on by what it lost, if it is root who runs this
{
    struct lc_time t;
    char b[8];
    int s = (int)(g_lost / 50);
    if (s < 1 || getuid())
        return;
    gettime(&t);
    if (t.minute == 59 && t.second + s >= 60)
        return;                         // (rather that than another day)
    s += t.second;
    b[0] = t.year;
    b[1] = t.year >> 8;
    b[2] = t.month;
    b[3] = t.day;
    b[4] = t.hour;
    b[5] = t.minute + s / 60;
    b[6] = s % 60;
    if (b[5] < 60)
        desk_call(g_at + 8, (int)b, 0, 0, 0, 0);
}

int cannot(const char *file)
{
    char t[44];
    strerror_r(errno, t, 40);
    printf("%s%s: %s\n", g_quiet ? "" : "\r", file, t);
    if (errno == ENOSPC && memcmp(file, "/mnt", 4))
        say("A disc is 191K: name a file on the SD card, /mnt/...", "");
    return 1;
}

void sum_up(const char *what, int t)
{
    if (!g_quiet)
        printf("\r");
    if (g_bad)
        printf("%d tracks %s, %d sectors with errors\n", t, what, g_bad);
    else
        printf("%d tracks %s\n", t, what);
}

// ---- the disc into a file ----------------------------------------------------------------------------------
int put(int fd, const char *p, int n)
{
    int k;
    while (n) {
        k = write(fd, p, n > 512 ? 512 : n);
        if (k <= 0)
            return -1;
        p += k;
        n -= k;
    }
    return 0;
}

int cmd_read()
{
    int fd, t, side, i, k, n, low, at, off[MAXSEC + 1], same = 1, plain = 1;
    char *s;
    struct lc_time now;
    if (mounted())
        return 1;
    k = spin();
    if (k < 0)
        return no_disc(k);
    fd = open(g_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        motor(0);
        return cannot(g_file);
    }
    memset(g_info, 0, TINFO);
    n = put(fd, g_info, TINFO);
    for (t = 0; t < (g_tracks ? g_tracks : MAXT) && !n; t++) {
        progress("Track", t);
        k = t && seek(t) < 0;
        if (k && t >= 40)
            break;
        for (side = 0; side < g_sides && !n; side++) {
            i = g_bad;
            if (k || read_track(t, side) < 0) {
                if (t >= 40 && !g_tracks) {
                    n = 1;              // (behind the last track, too)
                    break;
                }
                close(fd);
                unlink(g_file);
                motor(0);
                return say("The disc could not be read on: has it been taken out?", "");
            }
            // behind the last track: nothing, or the same track again (the head goes no further)
            if (!side && !g_tracks && t >= 40 && (!g_ns || g_sec[0] != t)) {
                g_bad = i;
                n = 1;
                break;
            }
            for (i = at = low = 0; i < g_ns; i++) {
                off[i] = at;
                at += bytes_of(g_sec + i * 8);
                if (g_sec[i * 8 + 2] < g_sec[low * 8 + 2])
                    low = i;
                if (g_sec[i * 8 + 4] || g_sec[i * 8 + 5])
                    plain = 0;
            }
            i = t * g_sides + side;
            g_size[i] = g_ns ? (at + 255 >> 8) + 1 : 0;
            if (g_size[i] != g_size[0] || g_size[i] == 0)
                same = 0;
            if (!g_ns)
                continue;
            memset(g_info, 0, TINFO);
            memcpy(g_info, "Track-Info\r\n", 12);
            g_info[0x10] = t;
            g_info[0x11] = side;
            g_info[0x14] = g_sec[3];
            g_info[0x15] = g_ns;
            g_info[0x16] = g_ns > 9 ? 0x18 : 0x4E;
            g_info[0x17] = 0xE5;
            for (i = 0; i < g_ns; i++) {        // from the lowest number on: so a disc has them behind its index hole
                s = g_sec + (low + i) % g_ns * 8;
                memcpy(g_info + 0x18 + i * 8, s, 8);
            }
            k = put(fd, g_info, TINFO);
            for (i = 0; i < g_ns && !k; i++) {
                s = g_sec + (low + i) % g_ns * 8;
                k = put(fd, g_buf + off[(low + i) % g_ns], bytes_of(s));
            }
            if (!k && at & 255) {
                memset(g_info, 0, TINFO);
                k = put(fd, g_info, 256 - (at & 255));
            }
            if (k)
                n = -1;
        }
        if (n)
            break;
    }
    motor(0);
    clock_on();
    if (n < 0) {
        k = errno;
        close(fd);
        unlink(g_file);
        errno = k;
        return cannot(g_file);
    }
    memset(g_info, 0, TINFO);           // the first block, now that it is known what the disc is like
    if (same && plain) {
        memcpy(g_info, "MV - CPCEMU Disk-File\r\nDisk-Info\r\n", 34);
        g_info[0x33] = g_size[0];
    } else {
        memcpy(g_info, "EXTENDED CPC DSK File\r\nDisk-Info\r\n", 34);
        memcpy(g_info + 0x34, g_size, t * g_sides);
    }
    memcpy(g_info + 0x22, "LinCPC dsk", 10);
    g_info[0x30] = t;
    g_info[0x31] = g_sides;
    lseek(fd, 0);
    k = put(fd, g_info, TINFO);
    if (close(fd) < 0 || k)
        return cannot(g_file);
    sum_up("read", t);
    return g_bad ? 3 : 0;
}

// ---- a file onto the disc --------------------------------------------------------------------------------------
int g_ext;                              // the image is an extended one
unsigned g_tsize;                       // or: the size of its tracks

int image_open()                        // its first block read into g_size and so on: the file, or -1
{
    int fd = open(g_file, O_RDONLY, 0), i;
    if (fd < 0) {
        cannot(g_file);
        return -1;
    }
    if (read(fd, g_info, TINFO) != TINFO || (memcmp(g_info, "MV - CPC", 8) && memcmp(g_info, "EXTENDED", 8))
        || !g_info[0x30] || g_info[0x30] > MAXT || !g_info[0x31] || g_info[0x31] > 2) {
        say(g_file, " is not a disc image");
        close(fd);
        return -1;
    }
    g_ext = g_info[0] == 'E';
    g_tracks = g_info[0x30];
    g_sides = g_info[0x31];
    for (i = 0; i < g_tracks * g_sides; i++)
        g_size[i] = g_ext ? g_info[0x34 + i] : g_info[0x33];
    return fd;
}

int fill(int fd, char *p, int n)        // n bytes of it, or -1
{
    int k;
    while (n) {
        k = read(fd, p, n > 512 ? 512 : n);
        if (k <= 0)
            return -1;
        p += k;
        n -= k;
    }
    return 0;
}

// a track of the image into g_sec and g_buf; 0, 1: it is empty, -1: the file is damaged
int image_track(int fd, int i)
{
    int k, n, all = 0;
    char *s;
    if (!g_size[i])
        return 1;
    if (fill(fd, g_info, TINFO) < 0 || memcmp(g_info, "Track-Info", 10))
        return -1;
    g_ns = g_info[0x15];
    if (g_ns > MAXSEC)
        return -1;
    memcpy(g_sec, g_info + 0x18, g_ns * 8);
    n = (g_size[i] - 1) << 8;
    if (n > BUF)
        return -1;
    if (fill(fd, g_buf, n) < 0)
        return -1;
    for (i = 0; i < g_ns; i++) {
        s = g_sec + i * 8;
        k = bytes_of(s);
        if (!g_ext) {
            s[6] = k;
            s[7] = k >> 8;
        }
        all += (s[6] & 255) | (s[7] & 255) << 8;
    }
    return all > n ? -1 : g_ns ? 0 : 1;
}

int format(int side, int gap, int filler)       // the track under the head, with the sectors of g_sec: 0, or -1
{
    char *e = cmd(0, 0x4D, g_unit | side << 2, g_sec[3]), ids[MAXSEC * 4];
    int i;
    e[3] = g_ns;
    e[4] = gap;
    e[5] = filler;
    for (i = 0; i < g_ns; i++)
        memcpy(ids + i * 4, g_sec + i * 8, 4);
    if (run(1, ids, 6) != 1)
        return -1;
    g_lost += 10;
    return good(e) ? 0 : -1;
}

int pass(int writes, int side)          // the sectors of g_sec, one after the other: 0 all is well
{
    int i, k;
    for (i = 0; i < g_ns; i++)
        transfer(i, !writes ? 0x46 : g_sec[i * 8 + 5] & 0x40 ? 0x49 : 0x45, side, g_sec + i * 8);
    k = run(g_ns, g_buf, CMD) != g_ns;
    for (i = 0; i < g_ns; i++)
        if (!good(g_list + i * LIST))
            k = 1;
    return k;
}

int cmd_write()
{
    int fd, t, side, i, k, n, tries, odd = 0;
    unsigned was;
    unsigned long pos = TINFO;
    char *s;
    fd = image_open();
    if (fd < 0 || mounted())
        return 1;
    if (!sure("The disc")) {
        close(fd);
        return 1;
    }
    k = spin();
    if (k) {
        close(fd);
        if (k == 2) {
            motor(0);
            return say("The disc is closed to writing", "");
        }
        return no_disc(k);
    }
    for (t = 0; t < g_tracks; t++) {
        progress("Track", t);
        if (t && seek(t) < 0)
            break;
        for (side = 0; side < g_sides; side++) {
            if (t + side)
                pos += (unsigned long)(g_size[t * g_sides + side - 1] & 255) << 8;
            k = image_track(fd, t * g_sides + side);
            if (k < 0) {
                motor(0);
                close(fd);
                return say(g_file, " is damaged");
            }
            if (k)
                continue;
            motor(1);
            n = bytes_of(g_sec);
            for (i = 0; i < g_ns; i++) {        // one FORMAT makes sectors of one size, and nothing wrong in them
                s = g_sec + i * 8;
                if (s[3] != g_sec[3] || ((s[6] & 255) | (s[7] & 255) << 8) != n)
                    k = 1;
                if (s[4] & 0x37 || s[5] & 0x33)
                    g_bad++;
            }
            if (k || !n) {
                odd++;
                continue;
            }
            was = memsum(g_buf, n * g_ns);
            for (tries = 0; tries < 3; tries++) {
                if (tries && (lseekl(fd, pos) < 0 || image_track(fd, t * g_sides + side)))
                    break;              // (what was read back lies over what was to be written)
                k = format(side, g_info[0x16], g_info[0x17]) < 0;
                if (!k)
                    k = pass(1, side);
                if (!k && !g_fast) {
                    k = pass(0, side);
                    if (memsum(g_buf, n * g_ns) != was)
                        k = 1;
                }
                if (!k)
                    break;
            }
            if (k)
                g_bad += g_ns;
        }
    }
    motor(0);
    close(fd);
    clock_on();
    if (t < g_tracks)
        printf("\rThe drive has only %d tracks\n", t);
    if (odd)
        printf("\r%d tracks have sectors of several sizes: they cannot be written\n", odd);
    sum_up(g_fast ? "written" : "written and read back", t);
    return g_bad || odd ? 3 : 0;
}

int cmd_format(int system)
{
    int t, i, k, tries;
    const char *order = "\1\6\2\7\3\010\4\011\5";
    if (mounted() || !sure("The disc"))
        return 1;
    k = spin();
    if (k) {
        if (k == 2) {
            motor(0);
            return say("The disc is closed to writing", "");
        }
        return no_disc(k);
    }
    g_ns = 9;
    for (t = 0; t < 40; t++) {
        progress("Track", t);
        if (t && seek(t) < 0)
            break;
        for (i = 0; i < 9; i++) {
            g_sec[i * 8] = t;
            g_sec[i * 8 + 1] = 0;
            g_sec[i * 8 + 2] = order[i] + (system ? 0x40 : 0xC0);
            g_sec[i * 8 + 3] = 2;
        }
        motor(1);
        for (tries = 0; tries < 3; tries++) {
            k = format(0, 0x52, 0xE5);
            if (!k)
                k = pass(0, 0);
            if (!k)
                break;
        }
        if (k)
            g_bad++;
    }
    motor(0);
    clock_on();
    if (g_bad || t < 40) {
        printf("%s%d tracks could not be formatted\n", g_quiet ? "" : "\r", g_bad + 40 - t);
        return 3;
    }
    return say(system ? "An empty SYSTEM disc: 171K" : "An empty DATA disc: 178K", "") - 1;
}

// ---- the files in an image ------------------------------------------------------------------------------------------
int g_first, g_off;                     // the lowest number of its sectors, the track where its files begin
char g_dir[2048];                       // its directory

int track_at(int fd, int t, unsigned long *at)  // where the track's block is; its g_info read: 0, or -1
{
    unsigned long a = 256;
    int i;
    for (i = 0; i < t * g_sides; i++)
        a += (unsigned long)(g_size[i] & 255) << 8;
    *at = a;
    return t >= g_tracks || !g_size[t * g_sides] || lseekl(fd, a) < 0 || fill(fd, g_info, TINFO) < 0 ? -1 : 0;
}

int g_is;                               // the track whose block g_info is
unsigned long g_isat;

int sector(int fd, int n, char *to)     // the logical sector n, 512 bytes: 0, or -1
{
    int t = n / 9 + g_off, r = n % 9 + g_first, i, k;
    unsigned long at;
    if (t != g_is) {
        g_is = -1;
        if (track_at(fd, t, &g_isat) < 0)
            return -1;
        g_is = t;
    }
    at = g_isat + 256;
    for (i = 0; i < (g_info[0x15] & 255); i++) {
        k = bytes_of(g_info + 0x18 + i * 8);
        if (g_ext)
            k = (g_info[0x1E + i * 8] & 255) | (g_info[0x1F + i * 8] & 255) << 8;
        if (g_info[0x1A + i * 8] == r)
            return k < 512 || lseekl(fd, at) < 0 ? -1 : fill(fd, to, 512);
        at += k;
    }
    return -1;
}

int dir_open()                          // the image's directory: the file, or -1
{
    int fd = image_open(), t, i;
    unsigned long at;
    if (fd < 0)
        return -1;
    g_is = -1;
    if (!track_at(fd, 0, &at)) {
        g_first = 255;
        for (i = 0; i < g_info[0x15]; i++)
            if (g_info[0x1A + i * 8] < g_first)
                g_first = g_info[0x1A + i * 8];
        g_off = g_first == 0x41 ? 2 : g_first == 0xC1 ? 0 : g_first == 1 ? 1 : 9;
        for (t = 0; t < 4 && g_off < 9 && !sector(fd, t, g_dir + t * 512); t++)
            ;
        if (t == 4 && g_off < 9)
            return fd;
    }
    say(g_file, " has no files of AMSDOS or CP/M");
    close(fd);
    return -1;
}

void name_of(const char *e, char *to)   // of a directory entry
{
    int i;
    for (i = 1; i < 12; i++) {
        if (i == 9 && (e[9] & 127) != ' ')
            *to++ = '.';
        if ((e[i] & 127) != ' ')
            *to++ = e[i] & 127;
    }
    *to = 0;
}

int one_file(const char *e)             // an entry that has a name
{
    int i;
    if (e[0] > 15)
        return 0;
    for (i = 1; i < 12; i++)
        if ((e[i] & 127) < 32)
            return 0;
    return 1;
}

int cmd_list()
{
    int fd = dir_open(), i, k, j, n = 0, used = 0, size;
    char a[14], *e, *f;
    if (fd < 0)
        return 1;
    close(fd);
    for (i = 0; i < 64; i++) {
        e = g_dir + i * 32;
        if (!one_file(e))
            continue;
        for (k = 16; k < 32; k++)
            if (e[k])
                used++;
        for (k = 0; k < i; k++)         // (counted with its first entry already)
            if (one_file(g_dir + k * 32) && !memcmp(g_dir + k * 32, e, 12))
                break;
        if (k < i)
            continue;
        size = 0;
        for (j = i; j < 64; j++) {
            f = g_dir + j * 32;
            if (one_file(f) && !memcmp(f, e, 12))
                for (k = 16; k < 32; k++)
                    if (f[k])
                        size++;
        }
        name_of(e, a);
        printf("%s", a);
        for (k = strlen(a); k < 14; k++)
            printf(" ");
        printf("%dK%s", size, e[9] & 128 ? " read-only" : "");
        if (e[0])
            printf(" user %d", e[0]);
        printf("\n");
        n++;
    }
    printf("%d files, %dK free\n", n, (g_tracks > 40 ? 40 - g_off : g_tracks - g_off) * 9 / 2 - 2 - used);
    return 0;
}

int cmd_get(const char *name, const char *to)
{
    int fd = dir_open(), out, i, k, ext, left, found = 0, n, bad = 0;
    char a[14], *e, b[512];
    if (fd < 0)
        return 1;
    out = -1;
    for (ext = 0; ext < 32 && !bad; ext++) {
        for (i = 0; i < 64; i++) {
            e = g_dir + i * 32;
            if (!one_file(e) || ((e[12] & 31) != ext))
                continue;
            name_of(e, a);
            for (k = 0; name[k] && a[k] && (a[k] == name[k] || a[k] == (name[k] & 0xDF)); k++)
                ;
            if (!name[k] && !a[k])
                break;
        }
        if (i == 64)
            break;
        if (!found++) {
            out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (out < 0) {
                close(fd);
                return cannot(to);
            }
        }
        left = (e[15] & 255) * 128;     // (records of 128 bytes in this entry)
        for (k = 16; k < 32 && left > 0 && !bad; k++)
            for (i = 0; i < 2 && left > 0 && !bad; i++) {
                if (sector(fd, e[k] * 2 + i, b) < 0)
                    bad = 2;
                n = left < 512 ? left : 512;
                if (!bad && put(out, b, n) < 0)
                    bad = 1;
                left -= n;
            }
    }
    close(fd);
    if (!found)
        return say(name, " is not in it");
    if (close(out) < 0 && !bad)
        bad = 1;
    if (bad == 1)
        return cannot(to);
    if (bad)
        return say(g_file, " is damaged");
    return 0;
}

int usage()
{
    printf("usage: dsk read [-b] [-2] [-t TRACKS] FILE.dsk\n"
           "       dsk write [-b] [-n] [-y] FILE.dsk\n"
           "       dsk format [-b] [-s] [-y]\n"
           "       dsk list FILE.dsk | dsk get FILE.dsk NAME [TO]\n");
    return 2;
}

int main(int argc, char **argv)
{
    int i, n = 0, system = 0, r;
    char *a, *w[4], to[14];
    if (argc < 2)
        return usage();
    for (i = 1; i < argc; i++) {
        a = argv[i];
        if (a[0] != '-') {
            if (n == 4)
                return usage();
            w[n++] = a;
            continue;
        }
        for (a++; *a; a++)
            if (*a == 'b') g_unit = 1;
            else if (*a == '2') g_sides = 2;
            else if (*a == 'n') g_fast = 1;
            else if (*a == 'y') g_yes = 1;
            else if (*a == 'q') g_quiet = 1;
            else if (*a == 's') system = 1;
            else if (*a == 't' && !a[1] && i + 1 < argc) {
                g_tracks = atoi(argv[++i]);
                if (g_tracks < 1 || g_tracks > MAXT)
                    return usage();
                break;
            } else
                return usage();
    }
    if (!n)
        return usage();
    g_list = (char *)malloc(LIST * (MAXSEC + 1));
    g_info = (char *)malloc(TINFO);
    fdc_begin();
    g_file = n > 1 ? w[1] : "";
    if (!strcmp(w[0], "list") && n == 2)
        return cmd_list();
    if (!strcmp(w[0], "get") && n > 2) {
        for (i = 0; i < 13 && w[2][i]; i++)
            to[i] = w[2][i] >= 'A' && w[2][i] <= 'Z' ? w[2][i] + 32 : w[2][i];
        to[i] = 0;
        return cmd_get(w[2], n > 3 ? w[3] : to);
    }
    g_buf = (char *)malloc(BUF);
    if (!g_buf)
        return say("Not enough memory", "");
    r = !strcmp(w[0], "read") && n == 2 ? cmd_read() : !strcmp(w[0], "write") && n == 2 ? cmd_write()
        : !strcmp(w[0], "format") && n == 1 ? cmd_format(system) : usage();
    return r;
}
