// cpk.cpp - the package manager of LinCPC (pkmanager.md); linpk until 2026-12-15
//
//      cpk                           a menu: groups of packages and what is in them, to choose from
//      cpk update                    fetch the list of packages of every source
//      cpk install NAME ...          install them, and what they need; @GROUP is all of a group
//      cpk remove NAME ...           take their files away again (--purge: configuration too)
//      cpk upgrade                   newer versions of everything installed
//      cpk list [--installed] [WORD] what there is, or what is here; with WORD only the packages
//                                      whose name or description has it (a page at a time on a terminal)
//                                      and what its programs are: (terminal), (desktop) or both
//      cpk search WORD               the same as list WORD
//      cpk group [NAME]              the groups of packages, or what is in one (list @NAME)
//      cpk show NAME                 everything about one package, with its programs
//      cpk clean                     empty the download cache
//      cpk source [add URL | del N]  the sources (/etc/cpk/sources)
//
//      -y      answer yes                -s SOURCE   only this source, for this command:
//                                                    a directory (a disc: /media/fd0) or http://
//
//      on the PC:   tools/lcc.py sdk/cpk/cpk.cpp -o CPK -I build/cpk --pages 60 --small
//
// A source is a repository: http://host/repo/0.9.0/ (fetched with http.h, the M4 Board's
// sockets) or a directory, file:/dir/ or /dir, such as a disc made by tools/mkrepo.py. It
// holds INDEX, the packages one block each, INDEX.sum, and the package files (.lpk).
//
// What is installed is written down in /var/lib/cpk: status (a line per package: name,
// version, what it needs) and NAME.list (its files, F path or C path for a configuration
// file, and the Y lines that run before it is removed). INDEX.N is what `update` brought of
// source N. Downloads go to /mnt/cpk/cache on the SD card, else to /tmp.
//
// A package is checked against the size and CRC-32 that INDEX gives before anything of it
// is in place: its files are written as NAME~ first and renamed only when all is well.
// CRC-32 catches a damaged transfer, not a forgery: cpk trusts its sources (pkmanager.md
// section 6).
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <http.h>

#ifdef __LINCPC__                       // Three parts and no more: the ROMs that bring cpk hold 49,104 bytes
#pragma part writable install_todo
#endif
#ifndef SI_MEM                          // (the small headers of cc do not have the kernel's numbers)
#define SI_MEM 0
#define SI_MOUNT 5
#define SI_HW 6
#endif
#ifndef SI_TERM
#define SI_TERM 2
#define TIOCGTTY 7
#define COOKED 7
#endif

const char *g_sources = "/etc/cpk/sources";
const char *g_lib = "/var/lib/cpk";
const char *g_status = "/var/lib/cpk/status";
const char *g_default = "# cpk: where packages come from, a line per repository; the first that has one wins\n"
                        "http://lincpc.revive8bit.com/repo/0.9.0/\n";
enum { NSRC = 4 };
#define PART 61440L                     // the pieces of a large package (a long: 61440 is no int)

int g_yes, g_purge, g_inst;
char g_src[NSRC][72];                   // the sources, each ending in /
int g_nsrc;
int g_only;                             // -s: a source for this command only
char g_cache[24];
char g_line[160];
int g_changed;                          // something was installed or removed
int g_refused;                          // the answer to "Go on?" was no
int g_copied;                           // a bit a source: its INDEX is read from a copy in /tmp (the menu)

// ---- CRC-32 (zlib's), kept in two halves of 16 bits ----
// The loop over the bytes is crc.asm (build/cpk/crc.h, tools/mkblob.py): in C it was most of
// the time of unpacking a package. Its bytes run from g_crcx, in cpk's data, through the
// library's desk_call (which calls a routine at an address with the arguments after it).
#include "crc.h"
int desk_call(int address, int a, int b, int c, int d, int e);
unsigned g_tlo[256], g_thi[256];
unsigned g_crc[2];                      // the low half, the high half
char g_crcx[crc_size];
enum { IOB = 512 };
char g_io[IOB];                         // what is fetched and unpacked goes through this

void crc_init()                         // the table: each of its halves out of the ones before (a byte
{                                       // at a time, eight steps each, it took a second)
    unsigned lo = 1, hi = 0, i, j, odd;
    if (g_thi[1])
        return;
    for (i = 128; i; i >>= 1) {
        odd = lo & 1;
        lo >>= 1;
        if (hi & 1)
            lo |= 0x8000;
        hi >>= 1;
        if (odd) {
            lo ^= 0x8320;
            hi ^= 0xEDB8;
        }
        for (j = 0; j < 256; j += i + i) {
            g_tlo[i + j] = lo ^ g_tlo[j];
            g_thi[i + j] = hi ^ g_thi[j];
        }
    }
    memcpy(g_crcx, crc_code, crc_size);
}

void crc_start()
{
    crc_init();
    g_crc[0] = g_crc[1] = 0xFFFF;
}

void crc_add(const char *p, int n)
{
    if (n > 0)
        desk_call((int)g_crcx, (int)g_crc, (int)p, n, (int)g_tlo, (int)g_thi);
}

void hex4(unsigned v, char *out)
{
    int i;
    for (i = 3; i >= 0; i--) {
        out[i] = "0123456789abcdef"[v & 15];
        v >>= 4;
    }
}

void crc_text(char *out)                // the CRC so far, as 8 hex digits
{
    hex4(g_crc[1] ^ 0xFFFF, out);
    hex4(g_crc[0] ^ 0xFFFF, out + 4);
    out[8] = 0;
}

// ---- small things ----
void say_error(const char *what, int err)
{
    char text[40];
    strerror_r(err, text, 40);
    printf("cpk: %s: %s\n", what, text);
}

void put_long(long n)
{
    char d[12];
    int i = 0;
    if (n < 0) {
        putchar('-');
        n = -n;
    }
    do {
        d[i++] = '0' + n % 10;
        n /= 10;
    } while (n);
    while (i)
        putchar(d[--i]);
}

void put_k(long n)                      // a size in K, rounded up
{
    put_long((n + 1023) / 1024);
    putchar('K');
}

// ---- progress, as apt-get shows it (plan item 124) ----
// A line per download (Get:N host name version [size]), at the end how much came in how long
// (Fetched 21K in 6s (3K/s)), and on a terminal a line that is drawn again in place at most twice
// a second: the share of all there is to fetch, this file's K and the speed, or how far
// unpacking is. (Apps shows the terminal's last rows: the line fits its 70 columns.)
int g_tty;                              // the output is a terminal: the line in place
long g_pg_total, g_pg_done;             // bytes to fetch in all (0: unknown), fetched before this file
long g_pg_t0 = -1, g_pg_jif, g_pg_last; // jiffies: this fetch's start (-1: none yet), the fetches
                                        // before it together (not unpacking), the line last drawn
int g_pg_n, g_pg_w;                     // Get's number; how wide the line in place is now
char g_pl[48];
int g_pn;
const char *g_up_name = "";            // the package being unpacked

void pl_s(const char *s)
{
    while (*s && g_pn < 46)
        g_pl[g_pn++] = *s++;
}

void pl_l(long n)
{
    char d[12];
    int i = 0;
    do {
        d[i++] = '0' + n % 10;
        n /= 10;
    } while (n);
    while (i && g_pn < 46)
        g_pl[g_pn++] = d[--i];
}

void pl_k(long n) { pl_l((n + 1023) / 1024); pl_s("K"); }

void pl_rate(long bytes, long jif)      // 3K/s, or 700B/s
{
    long r = jif > 0 ? bytes * 50 / jif : bytes;
    if (r >= 1024) {
        pl_l(r / 1024);
        pl_s("K/s");
    } else {
        pl_l(r);
        pl_s("B/s");
    }
}

void pl_show()                          // the line in place, over what was there
{
    int n = g_pn;
    while (g_pn < g_pg_w && g_pn < 46)
        g_pl[g_pn++] = ' ';
    g_pl[g_pn] = 0;
    printf("\r%s\r", g_pl);
    g_pg_w = n;
    g_pg_last = jiffies();
}

void pl_clear()
{
    g_pn = 0;
    if (g_pg_w)
        pl_show();
    g_pg_w = 0;
}

int pl_due()                            // time for the line again (half a second)
{
    return g_tty && jiffies() - g_pg_last >= 25;
}

void pg_get(const char *url, const char *what)  // Get:1 host what
{
    const char *h = url;
    int i;
    if (!memcmp(h, "http://", 7))
        h += 7;
    for (i = 0; h[i] && h[i] != '/' && i < 30; i++)
        ;
    g_pg_t0 = jiffies();
    printf("Get:%d ", ++g_pg_n);
    for (int k = 0; k < i; k++)
        putchar(h[k]);
    printf(" %s", what);
}

void pg_fetch(const char *what, long got, long len)     // the line while a file comes
{
    long all = g_pg_total, now = g_pg_done + got;
    if (all < now)
        all = g_pg_done + (len > got ? len : got);
    g_pn = 0;
    pl_l(all ? now * 100 / all : 0);
    pl_s("% [");
    pl_s(what);
    pl_s(" ");
    pl_k(got);
    if (len > 0) {
        pl_s("/");
        pl_k(len);
    }
    pl_s("] ");
    pl_rate(now, g_pg_jif + jiffies() - g_pg_t0);
    pl_show();
}

void pg_fetched()                       // Fetched 21K in 6s (3K/s)
{
    long j;
    if (g_pg_t0 < 0)
        return;
    j = g_pg_jif;
    g_pn = 0;
    pl_s("Fetched ");
    pl_k(g_pg_done);
    pl_s(" in ");
    pl_l((j + 25) / 50);
    pl_s("s (");
    pl_rate(g_pg_done, j);
    pl_s(")");
    g_pl[g_pn] = 0;
    printf("%s\n", g_pl);
}

void strncpy0(char *to, const char *from, int size)     // at most size - 1 characters, and the 0
{
    int n = strlen(from);
    if (n >= size)
        n = size - 1;
    memcpy(to, from, n);
    to[n] = 0;
}

int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int has_word(const char *text, const char *word)        // word in text, in any case
{
    int i;
    for (; *text; text++) {
        for (i = 0; word[i] && lower(text[i]) == lower(word[i]); i++)
            ;
        if (!word[i])
            return 1;
    }
    return 0;
}

int in_list(const char *list, const char *name)         // name among the words of list
{
    int n = strlen(name);
    while (*list) {
        while (*list == ' ')
            list++;
        if (!memcmp(list, name, n) && (list[n] == ' ' || !list[n]))
            return 1;
        while (*list && *list != ' ')
            list++;
    }
    return 0;
}

int word(const char *list, int k, char *out, int size)  // the k-th word of list: 1, or 0 if there is none
{
    const char *e;
    int n;
    for (;;) {
        while (*list == ' ')
            list++;
        if (!*list)
            return 0;
        e = strchr(list, ' ');
        if (!k--)
            break;
        if (!e)
            return 0;
        list = e;
    }
    n = e ? e - list : strlen(list);
    if (n >= size)
        n = size - 1;
    memcpy(out, list, n);
    out[n] = 0;
    return 1;
}

int vercmp(const char *a, const char *b)                // <0, 0, >0: numbers and dots, part by part
{
    int x, y;
    while (*a || *b) {
        x = atoi(a);
        y = atoi(b);
        if (x != y)
            return x - y;
        while (*a && *a != '.')
            a++;
        while (*b && *b != '.')
            b++;
        if (*a)
            a++;
        if (*b)
            b++;
    }
    return 0;
}

int is_http(const char *s) { return !memcmp(s, "http", 4); }

void put(int fd, const char *s) { write(fd, s, strlen(s)); }

void tilde(char *out, const char *path) // the name a file has until its package has checked out
{
    strcpy(out, path);
    strcat(out, "~");
}

void path2(char *out, const char *dir, const char *name)
{
    strcpy(out, dir);
    if (out[strlen(out) - 1] != '/')
        strcat(out, "/");
    strcat(out, name);
}

int run(const char *prog, const char *args)             // start a program and wait: its status
{
    int st = 0, k;
    int pid = spawn(prog, args);
    if (pid < 0)
        return -1;
    while ((k = wait(&st)) != pid && k >= 0)
        ;
    return st;
}

int copy_file(const char *from, const char *to)         // 0, or -1 (errno)
{
    char buf[128];
    int in, out, n;
    in = open(from, O_RDONLY, 0);
    if (in < 0)
        return -1;
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        close(in);
        return -1;
    }
    while ((n = read(in, buf, 128)) > 0)
        if (write(out, buf, n) != n) {
            n = -1;
            break;
        }
    close(in);
    close(out);
    return n < 0 ? -1 : 0;
}

// ---- a text file, a line at a time (a CP/M text ends at #1A) ----
class Lines {
    char buf[128];
    int fd, n, at;
    unsigned end;                       // where in the file the buffer ends
public:
    Lines(const char *path) { fd = open(path, O_RDONLY, 0); n = 0; at = 0; end = 0; }
    ~Lines() { if (fd >= 0) close(fd); }
    int ok() { return fd >= 0; }
    unsigned tell() { return end - n + at; }    // where the next line begins
    int seek(unsigned to);              // 0: a file that cannot (a floppy's)
    int next(char *line, int size);     // 1 and the line without its end, 0 when there is none left
};

int Lines::seek(unsigned to)
{
    if (fd < 0 || lseek(fd, to) < 0)
        return 0;
    end = to;
    n = at = 0;
    return 1;
}

int Lines::next(char *line, int size)
{                                       // (by memchr and memcpy: a character at a time the list of 48
    int len = 0, k, m;                  // packages, 10K, took twelve seconds)
    char *p, *e, *z;
    while (fd >= 0) {
        if (at == n) {
            n = read(fd, buf, 128);
            at = 0;
            if (n <= 0) {
                n = 0;
                break;
            }
            end += n;
        }
        p = buf + at;
        e = memchr(p, 10, n - at);
        k = e ? e - p : n - at;
        z = memchr(p, 26, k);           // (the end of a CP/M text)
        if (z)
            k = z - p;
        m = size - 1 - len;
        if (m > k)
            m = k;
        memcpy(line + len, p, m);
        len += m;
        at += k;
        if (z) {
            at = n = 0;
            close(fd);
            fd = -1;
        } else if (e) {
            at++;
            if (len && line[len - 1] == 13)
                len--;
            line[len] = 0;
            return 1;
        }
    }
    line[len] = 0;
    return len > 0;
}

// ---- the sources ----
void sources_load()
{
    char *p;
    int k;
    if (g_only)
        return;
    Lines f(g_sources);
    if (!f.ok()) {                      // the first time: the file LinCPC comes with
        mkdir("/etc/cpk", 0755);
        k = open(g_sources, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (k >= 0) {
            put(k, g_default);
            close(k);
        }
        strcpy(g_src[0], "http://lincpc.revive8bit.com/repo/0.9.0/");
        g_nsrc = 1;
        return;
    }
    while (g_nsrc < NSRC && f.next(g_line, 160)) {
        p = g_line;
        while (*p == ' ')
            p++;
        if (!*p || *p == '#')
            continue;
        if (!memcmp(p, "file:", 5))
            p += 5;
        k = strlen(p);
        while (k && p[k - 1] == ' ')
            p[--k] = 0;
        if (k > 68)
            continue;
        strcpy(g_src[g_nsrc], p);
        if (p[k - 1] != '/')
            strcat(g_src[g_nsrc], "/");
        g_nsrc++;
    }
}

void index_path(int n, char *out)       // where the INDEX of source n is read from
{
    char num[4];
    if (g_copied & 1 << n) {
        strcpy(out, "/tmp/cpkidx0");
        out[11] += n;
        return;
    }
    if (!is_http(g_src[n])) {
        path2(out, g_src[n], "INDEX");
        return;
    }
    strcpy(out, g_lib);
    strcat(out, "/INDEX.");
    if (g_only)
        strcpy(num, "s");
    else {
        num[0] = '0' + n;
        num[1] = 0;
    }
    strcat(out, num);
}

// ---- a package, as a block of INDEX ----
struct Pkg {
    char name[16];
    char ver[12];
    char desc[100];
    char needs[48];
    char req[24];
    long size;
    long inst;
    char crc[10];
    char files[96];
    char groups[48];                    // the groups it is in (G)
    unsigned mem;                       // so many K of RAM or it is of no use (M; 0: any)
    unsigned dat;                       // where in INDEX its description is
    int src;
    char kinds;                         // its programs (B lines): 1 the terminal's, 2 the desktop's
};

int is_desk(const char *v)              // a B line's program of the desktop: "B name desk": 1, else 0
{
    int n = strlen(v);
    return n > 5 && !strcmp(v + n - 5, " desk");
}

// ---- the groups of packages (plan item 210) ----
// INDEX names them in lines of its first block, "T games Games": the name, the title; and in each
// package's block the groups it is in, "G desktop tools" (tools/mkrepo.py). An older cpk passes
// over both.
enum { NGROUP = 12 };
char g_gname[NGROUP][12], g_gtitle[NGROUP][44];
int g_ng;

int group(const char *name, int add)    // its number; add: a new one if there is none; -1
{
    for (int k = 0; k < g_ng; k++)
        if (!strcmp(g_gname[k], name))
            return k;
    if (!add || g_ng == NGROUP)
        return -1;
    strncpy0(g_gname[g_ng], name, 12);
    strncpy0(g_gtitle[g_ng], name, 44);
    return g_ng++;
}

void group_title(const char *v)         // of a T line
{
    char w[12];
    word(v, 0, w, 12);
    int k = strlen(w), g = group(w, 1);
    if (g >= 0 && v[k] == ' ')
        strncpy0(g_gtitle[g], v + k + 1, 44);
}

int g_brief;                            // only what items_load wants of a block

int pkg_next(Lines *f, Pkg *p)          // the next block: 1, 0 at the end of the file
{
    int any = 0;
    char *v;
    unsigned at;
    memset(p, 0, sizeof(Pkg));
    while (at = f->tell(), f->next(g_line, 160)) {
        if (!g_line[0]) {
            if (any)
                return 1;
            continue;
        }
        if (g_line[1] != ' ')
            continue;
        v = g_line + 2;
        any = 1;
        if (g_brief && strchr("BKHF", g_line[0]))
            continue;
        switch (g_line[0]) {
        case 'P': strncpy0(p->name, v, 16); break;
        case 'V': strncpy0(p->ver, v, 12); break;
        case 'D': p->dat = at + 2; if (!g_brief) strncpy0(p->desc, v, 100); break;
        case 'N': strncpy0(p->needs, v, 48); break;
        case 'Q': strncpy0(p->req, v, 24); break;
        case 'S': p->size = atol(v); break;
        case 'I': p->inst = atol(v); break;
        case 'H': strncpy0(p->crc, v, 10); break;
        case 'F': strncpy0(p->files, v, 96); break;
        case 'G': strncpy0(p->groups, v, 48); break;
        case 'M': p->mem = atoi(v); break;
        case 'T': group_title(v); break;
        case 'B': p->kinds |= is_desk(v) + 1; break;
        }
    }
    return any;
}

int find(const char *name, Pkg *p)      // the package of that name in the first source that has it
{
    char path[80];
    int n;
    for (n = 0; n < g_nsrc; n++) {
        index_path(n, path);
        Lines f(path);
        while (pkg_next(&f, p))
            if (!strcmp(p->name, name)) {
                p->src = n;
                return 1;
            }
    }
    return 0;
}

int have_index()                        // there is something to look in
{
    char path[80];
    int n, fd;
    for (n = 0; n < g_nsrc; n++) {
        index_path(n, path);
        fd = open(path, O_RDONLY, 0);
        if (fd >= 0) {
            close(fd);
            return 1;
        }
    }
    return 0;
}

int no_index()                          // 1 (and says so) when there is not
{
    if (have_index())
        return 0;
    printf("cpk: no list of packages: run cpk update first\n");
    return 1;
}

// ---- what is installed ----
int installed(const char *name, char *ver)              // 1 and its version, or 0
{
    char w[16];
    Lines f(g_status);
    while (f.next(g_line, 160)) {
        word(g_line, 0, w, 16);
        if (!strcmp(w, name)) {
            if (ver)
                word(g_line, 1, ver, 12);
            return 1;
        }
    }
    return 0;
}

void status_set(const char *name, const char *given)   // given 0: the package is gone
{
    char tmp[40], w[16], line[96];
    int out;
    g_changed = 1;
    if (given)
        strncpy0(line, given, 96);      // (it may be g_line, which the reading below uses)
    tilde(tmp, g_status);
    out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0)
        return;
    {
        Lines f(g_status);
        while (f.next(g_line, 160)) {
            word(g_line, 0, w, 16);
            if (strcmp(w, name)) {
                put(out, g_line);
                put(out, "\n");
            }
        }
    }
    if (given) {
        put(out, line);
        put(out, "\n");
    }
    close(out);
    rename(tmp, g_status);
}

void list_path(const char *name, char *out)
{
    strcpy(out, g_lib);
    strcat(out, "/");
    strcat(out, name);
    strcat(out, ".list");
}

// ---- reading a package: its pieces one after the other ----
class Reader {
    char pieces[4][64];
    int npiece, cur, fd;
    long size, done, inpiece, want, next;
public:
    int bad;                            // the files could not be read
    Reader(long total) { npiece = 0; cur = -1; fd = -1; size = total; done = 0; bad = 0; next = 1024; }
    ~Reader() { if (fd >= 0) close(fd); }
    void add(const char *path) { if (npiece < 4) strcpy(pieces[npiece++], path); }
    int get(char *buf, int n);          // n bytes (fewer only at the end), and into the CRC
    int byte();
    long count() { return done; }
};

int Reader::get(char *buf, int n)
{
    int got = 0, k;
    while (got < n && done < size) {
        if (fd < 0 || inpiece == want) {
            if (fd >= 0)
                close(fd);
            if (++cur >= npiece) {
                fd = -1;
                bad = 1;
                break;
            }
            fd = open(pieces[cur], O_RDONLY, 0);
            if (fd < 0) {
                bad = 1;
                break;
            }
            inpiece = 0;
            want = size - (long)cur * PART;
            if (want > PART)
                want = PART;
        }
        k = n - got;
        if (k > want - inpiece)
            k = want - inpiece;
        k = read(fd, buf + got, k);
        if (k <= 0) {                   // a floppy took the #1A at the end of the piece away
            k = n - got;
            if (k > want - inpiece)
                k = want - inpiece;
            memset(buf + got, 26, k);
        }
        crc_add(buf + got, k);
        got += k;
        inpiece += k;
        done += k;
        if (done >= next) {             // (the clock looked at every K)
            next = done + 1024;
            if (pl_due()) {
                g_pn = 0;
                pl_l(done * 100 / size);
                pl_s("% [unpacking ");
                pl_s(g_up_name);
                pl_s("]");
                pl_show();
            }
        }
    }
    return got;
}

int Reader::byte()
{
    char c;
    return get(&c, 1) == 1 ? c & 255 : -1;
}

// ---- fetching ----
// what: the name for the progress line (Get:N was said already), 0 for none
int fetch(const char *url, const char *to, long *len, const char *what)  // 0, or says why not and -1
{
    struct http h;
    int r, out, n;
    long total = 0;
    r = http_open(&h, url);
    if (r != 200) {
        if (what)
            printf("\n");
        printf("cpk: %s: %s\n", url, http_error(r));
        http_close(&h);
        return -1;
    }
    if (what) {                         // [12K]: what the server says comes
        if (h.length >= 0) {
            g_pn = 0;
            pl_s(" [");
            pl_k(h.length);
            pl_s("]");
            g_pl[g_pn] = 0;
            printf("%s", g_pl);
        }
        printf("\n");
        if (g_tty)
            pg_fetch(what, 0, h.length);
    }
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        say_error(to, errno);
        http_close(&h);
        return -1;
    }
    while ((n = http_read(&h, g_io, IOB)) > 0) {
        if (write(out, g_io, n) != n) {
            say_error(to, errno);
            n = -2;
            break;
        }
        total += n;
        if (what && pl_due())
            pg_fetch(what, total, h.length);
    }
    close(out);
    http_close(&h);
    if (what) {
        pl_clear();
        g_pg_done += total;
        g_pg_jif += jiffies() - g_pg_t0;
    }
    if (n < 0 || (h.length >= 0 && total != h.length)) {
        if (n == -1)
            printf("cpk: %s: the connection broke off\n", url);
        unlink(to);
        return -1;
    }
    if (len)
        *len = total;
    return 0;
}

int writable(const char *dir)           // can a file be made there? (and it is gone again)
{
    char path[40];
    int fd;
    path2(path, dir, "dl.tst");
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return 0;
    close(fd);
    unlink(path);
    return 1;
}

int card_mnt()                          // /mnt has the SD card mounted on it (the mount table: stat
{                                       // sees the directory under a mount)
    char b[64];
    for (int slot = 0; slot < 8; slot++)
        if (sysinfo(SI_MOUNT, slot, b) >= 0 && (b[0] || b[1]) && !strcmp(b + 10, "/mnt"))
            return b[2] == 5;           // (FS_M4FS, src/defs.asm)
    return 0;
}

// Where downloads go: the SD card if there is one, else /tmp. /mnt with no card mounted on it is a
// directory of the RAM file system: a cache made there (cpk to 1.7 did, when /mnt was not mounted
// yet: mkdir worked, so it never mounted the card) was saved with the system, every package
// downloaded written into LINCPC.LOG, 856K of it after forty packages, and read back at every
// boot (plan item 167). What such a cpk left there goes.
void cache_dir()
{
    struct stat st;
    char name[16], path[40];
    if (g_cache[0])
        return;
    if (!card_mnt()) {
        int d = opendir("/mnt/cpk/cache");
        if (d >= 0) {
            while (readdir(d, name) > 0)
                if (name[0] != '.') {
                    path2(path, "/mnt/cpk/cache", name);
                    unlink(path);
                }
            close(d);
            rmdir("/mnt/cpk/cache");
            rmdir("/mnt/cpk");
        }
        sysinfo(SI_HW, 0, path);
        if (path[0])                    // (an M4 Board: without one mount would only complain)
            run("/bin/mount", "/mnt");
    }
    if (card_mnt()) {
        if (stat("/mnt/cpk/cache", &st) < 0) {
            mkdir("/mnt/cpk", 0755);
            mkdir("/mnt/cpk/cache", 0755);
        }
        if (writable("/mnt/cpk/cache"))
            strcpy(g_cache, "/mnt/cpk/cache");
        else if (writable("/mnt"))      // (a card on which no directory can be made: its top)
            strcpy(g_cache, "/mnt");
    }
    if (!g_cache[0])
        strcpy(g_cache, "/tmp");
}

// ---- the commands ----
int need_root()
{
    if (geteuid()) {
        printf("cpk: only root changes what is installed (sudo cpk ...)\n");
        return 1;
    }
    return 0;
}

int ask()                               // 1: go on
{
    char a[8];
    if (g_yes)
        return 1;
    printf("Go on? [Y/n] ");
    if (getline(a, 8) >= 0 && (!a[0] || a[0] == 'y' || a[0] == 'Y'))
        return 1;
    g_refused = 1;
    return 0;
}

// ---- what the machine has ----
enum { L_NO, L_RAM, L_M4, L_SF2, L_WHAT, L_MEM, L_NEEDS };
const char *g_lack[7] = {"", "a RAM expansion", "an M4 Board", "a SYMBiFACE II", "a newer cpk", "more RAM",
                         "another package"};
unsigned g_kram;                        // its RAM in K, 0: not asked yet
int g_banks, g_hw[2];                   // its banks; an M4 Board, a SYMBiFACE II

int lacks(const char *req, unsigned mem)        // what a package wants of the machine and it has not: L_
{
    char info[64], w[12];
    int k;
    if (!g_kram) {
        sysinfo(SI_MEM, 0, info);
        g_kram = (info[0] & 255) | (info[1] & 255) << 8;
        g_banks = info[6] & 255;
        sysinfo(SI_HW, 0, info);
        g_hw[0] = info[0];
        g_hw[1] = info[1];
    }
    for (k = 0; word(req, k, w, 12); k++) {
        if (!strcmp(w, "ram")) {
            if (g_banks <= 5)
                return L_RAM;
        } else if (!strcmp(w, "m4")) {
            if (!g_hw[0])
                return L_M4;
        } else if (!strcmp(w, "sf2")) {
            if (!g_hw[1])
                return L_SF2;
        } else
            return L_WHAT;
    }
    return mem > g_kram ? L_MEM : L_NO;
}

// ---- the packages in memory: what a command works out, and the menu ----
enum { NITEM = 80, NONE = 255, AWAY = 254 };
struct Item {
    char name[16];
    char ver[8];
    char dep[4];                        // what it needs: other items (NONE: no more; AWAY: no source has it)
    unsigned groups;                    // a bit a group
    unsigned at, dat;                   // where in INDEX its block is, and its description
    long size, inst;
    char src;                           // the source (NONE: only installed)
    char st;                            // 1 installed; 2 an older one is
    char mark;                          // the menu: 1 to install, 2 to remove
    char no;                            // what the machine lacks for it: L_
};
Item g_it[NITEM];
int g_nit;
char g_todo[NITEM];                     // the items to install, in the order they go in (what one needs
int g_ntodo;                            // before it)
Pkg g_p;                                // (one package for all that looks one up: a small stack)

int here(Item *t, int g)                // it is of group g (g_ng: every package is)
{
    return g == g_ng || (t->groups & 1 << g) != 0;
}

int item(const char *name)              // the item of that name, or -1
{
    int c = name[0];
    Item *t = g_it;
    for (int i = 0; i < g_nit; i++, t++)
        if (t->name[0] == c && !strcmp(t->name, name))
            return i;
    return -1;
}

int item_new(const char *name, const char *ver, int src)       // -1: no room
{
    Item *t = g_it + g_nit;
    if (g_nit == NITEM) {
        printf("cpk: more than %d packages: the rest are left out\n", NITEM);
        return -1;
    }
    memset(t, 0, sizeof(Item));
    strncpy0(t->name, name, 16);
    strncpy0(t->ver, ver, 8);
    memset(t->dep, NONE, 4);
    t->src = src;
    return g_nit++;
}

int item_read(int i, Pkg *p)            // its block of INDEX, whole
{
    char path[80];
    if ((g_it[i].src & 255) == NONE)
        return 0;
    index_path(g_it[i].src, path);
    Lines f(path);
    f.seek(g_it[i].at);                 // (or from the beginning: a floppy)
    while (pkg_next(&f, p))
        if (!strcmp(p->name, g_it[i].name)) {
            p->src = g_it[i].src;
            return 1;
        }
    return 0;
}

void items_load()                       // every package of every source, the first that has it wins
{
    char path[80], w[16], v[12];
    unsigned need[NITEM], at;           // where in g_io what it needs is written, 0: nothing
    int n, i, k, full = 0, end = 1;
    Item *t;
    g_nit = 0;
    g_brief = 1;
    memset(need, 0, sizeof(need));
    for (n = 0; n < g_nsrc && !full; n++) {
        index_path(n, path);
        Lines f(path);
        while (at = f.tell(), pkg_next(&f, &g_p)) {
            if (n && item(g_p.name) >= 0)       // (an INDEX has a name once)
                continue;
            i = item_new(g_p.name, g_p.ver, n);
            if (i < 0) {
                full = 1;
                break;
            }
            t = g_it + i;
            t->at = at;
            t->dat = g_p.dat;
            t->size = g_p.size;
            t->inst = g_p.inst;
            t->no = lacks(g_p.req, g_p.mem);
            for (k = 0; word(g_p.groups, k, w, 12); k++) {
                int g = group(w, 1);
                if (g >= 0)
                    t->groups |= 1 << g;
            }
            k = strlen(g_p.needs);
            if (k && end + k < IOB) {
                need[i] = end;
                strcpy(g_io + end, g_p.needs);
                end += k + 1;
            }
        }
    }
    g_brief = 0;
    {
        Lines f(g_status);              // what is installed
        while (f.next(g_line, 160)) {
            word(g_line, 0, w, 16);
            word(g_line, 1, v, 12);
            i = item(w);
            if (i < 0 && !full)
                i = item_new(w, v, NONE);
            if (i >= 0) {
                t = g_it + i;
                t->st = vercmp(t->ver, v) > 0 ? 2 : 1;
            }
        }
    }
    for (i = 0, t = g_it; i < g_nit; i++, t++)
        for (k = 0; need[i] && k < 4 && word(g_io + need[i], k, w, 16); k++) {
            n = item(w);
            t->dep[k] = n < 0 ? AWAY : n;
        }
    do {                                // what needs a package that cannot be here cannot either
        full = 0;
        for (i = 0, t = g_it; i < g_nit; i++, t++)
            for (k = 0; k < 4 && !t->no; k++) {
                n = t->dep[k] & 255;
                if (n == NONE)
                    break;
                if (n == AWAY || (g_it[n].no && !g_it[n].st)) {
                    t->no = L_NEEDS;
                    full = 1;
                }
            }
    } while (full);
}

// a word of the command line that is a group: its number; -1: it is none; -2: said that there is none
int group_arg(const char *a)
{
    int g;
    if (*a != '@')
        return item(a) >= 0 ? -1 : group(a, 0);
    g = group(a + 1, 0);
    if (g < 0) {
        printf("cpk: no group %s (cpk group lists them)\n", a + 1);
        return -2;
    }
    return g;
}

int cmd_update()
{
    char path[80], tmp[84], url[100], sum[84], want[10];
    int n, count, bad = 0;
    long len;
    Pkg p;
    if (!g_only && need_root())
        return 1;
    mkdir("/var/lib", 0755);
    mkdir(g_lib, 0755);
    g_tty = isatty(1);
    for (n = 0; n < g_nsrc; n++) {
        if (is_http(g_src[n])) {
            index_path(n, path);
            tilde(tmp, path);
            path2(url, g_src[n], "INDEX");
            pg_get(url, "INDEX");
            if (fetch(url, tmp, &len, "INDEX") < 0) {
                bad = 1;
                continue;
            }
            path2(url, g_src[n], "INDEX.sum");
            strcpy(sum, g_lib);
            strcat(sum, "/sum~");
            if (fetch(url, sum, 0, 0) < 0) {
                unlink(tmp);
                bad = 1;
                continue;
            }
        } else {
            printf("%s\n", g_src[n]);
            index_path(n, tmp);
            path2(sum, g_src[n], "INDEX.sum");
        }
        {
            Lines s(sum);
            g_line[0] = 0;
            s.next(g_line, 160);
        }
        if (is_http(g_src[n]))
            unlink(sum);
        crc_start();
        {
            char buf[128];
            int fd = open(tmp, O_RDONLY, 0), k;
            if (fd < 0) {
                say_error(tmp, errno);
                bad = 1;
                continue;
            }
            while ((k = read(fd, buf, 128)) > 0) {
                for (count = 0; count < k && buf[count] != 26; count++)
                    ;
                crc_add(buf, count);
                if (count < k)
                    break;
            }
            close(fd);
        }
        crc_text(want);
        if (memcmp(g_line, want, 8)) {
            printf("cpk: the list of packages is damaged (CRC %s, INDEX.sum says %s)\n", want, g_line);
            if (is_http(g_src[n]))
                unlink(tmp);
            bad = 1;
            continue;
        }
        if (is_http(g_src[n]))
            rename(tmp, path);
        count = 0;
        {
            Lines f(is_http(g_src[n]) ? path : tmp);
            while (pkg_next(&f, &p))
                count++;
        }
        printf("  %d packages\n", count);
    }
    pg_fetched();
    return bad;
}

// A page at a time when both the output and the keys are a terminal: before lines that would push
// the first ones off the screen, "-- more --" and a key. SPACE: a page more, RETURN: a line more,
// q or ESC: no more (the list stops).
int g_rows, g_cols = 80, g_used, g_page;

void page_start()
{
    char info[64];
    int tty;
    g_rows = g_used = g_page = 0;
    if (!isatty(0) || !isatty(1))
        return;
    tty = ioctl(1, TIOCGTTY, 0);
    if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0 && info[2] > 2)
        g_rows = info[2] - 1;           // (the last row for the question)
    if (g_rows && info[1] > 20)
        g_cols = info[1];
    g_page = g_rows;
}

int page_lines(int n)                   // room for n lines more: 0 when the reader has had enough
{
    char c = 0;
    if (!g_rows || g_used + n <= g_page) {
        g_used += n;
        return 1;
    }
    printf("-- more: SPACE a page, RETURN a line, q stop --");
    ttymode(0, 0);                      // a key as it is pressed, not shown
    if (read(0, &c, 1) != 1)
        c = 'q';
    ttymode(0, COOKED);
    printf("\r                                               \r");
    if (c == 'q' || c == 'Q' || c == 27 || c == 3)
        return 0;
    g_page = g_used + (c == '\r' || c == '\n' ? n : g_rows);
    g_used += n;
    return 1;
}

const char *g_kname[4] = {"", " (terminal)", " (desktop)", " (desktop, terminal)"};

void put_programs(Pkg *p)               // show: its programs (B lines), each with its kind
{
    char path[80], w[16];
    const char *sep = " ";
    int mine = 0;
    index_path(p->src, path);
    Lines f(path);
    printf("Programs:");
    while (f.next(g_line, 160))
        if (g_line[1] == ' ' && g_line[0] == 'P')
            mine = !strcmp(g_line + 2, p->name);
        else if (mine && g_line[1] == ' ' && g_line[0] == 'B' && word(g_line + 2, 0, w, 16)) {
            printf("%s%s%s", sep, w, g_kname[is_desk(g_line) + 1]);
            sep = ", ";
        }
    printf(*sep == ' ' ? " -\n" : "\n");
}

int cmd_list(int argc, char **argv)
{
    char path[80], v[12];
    int n, len, any = 0;
    const char *in = argc && argv[0][0] == '@' ? argv[0] + 1 : 0;      // a group's
    Pkg p;
    page_start();
    if (g_inst) {
        Lines f(g_status);
        while (f.next(g_line, 160)) {
            word(g_line, 0, p.name, 16);
            word(g_line, 1, v, 12);
            if (argc && !has_word(p.name, argv[0])) {       // (the description is in the index)
                Pkg q;
                if (!find(p.name, &q) || !has_word(q.desc, argv[0]))
                    continue;
            }
            if (!page_lines(1))
                return 0;
            printf("%s %s\n", p.name, v);
        }
        return 0;
    }
    if (no_index())
        return 1;
    for (n = 0; n < g_nsrc; n++) {
        index_path(n, path);
        Lines f(path);
        while (pkg_next(&f, &p)) {
            if (in ? !in_list(p.groups, in) : argc && !has_word(p.name, argv[0]) && !has_word(p.desc, argv[0]))
                continue;
            any = 1;
            len = strlen(p.desc) + 2;       // (a description longer than a line takes two)
            if (!page_lines(1 + (len + g_cols - 1) / g_cols))
                return 0;
            printf("%s %s%s", p.name, p.ver, g_kname[p.kinds & 3]);
            if (installed(p.name, v))
                printf(strcmp(v, p.ver) ? " [installed: %s]" : " [installed]", v);
            printf("\n  %s\n", p.desc);
        }
    }
    if (in && !any) {
        printf("cpk: no group %s (cpk group lists them)\n", in);
        return 1;
    }
    return 0;
}

int cmd_group()                         // the groups: how many packages, how many of them are here
{
    if (no_index())
        return 1;
    items_load();
    for (int g = 0; g < g_ng; g++) {
        int n = 0, in = 0;
        Item *t = g_it;
        for (int i = 0; i < g_nit; i++, t++)
            if (here(t, g)) {
                n++;
                if (t->st)
                    in++;
            }
        printf("@%s", g_gname[g]);
        for (int k = strlen(g_gname[g]); k < 11; k++)
            putchar(' ');
        printf("%s (%d packages, %d installed)\n", g_gtitle[g], n, in);
    }
    if (!g_ng)
        printf("cpk: the list of packages has no groups\n");
    return 0;
}

int cmd_show(const char *name)
{
    char v[12];
    Pkg p;
    if (no_index())
        return 1;
    if (!find(name, &p)) {
        printf("cpk: no package %s\n", name);
        return 1;
    }
    printf("Package: %s\nVersion: %s\n", p.name, p.ver);
    printf("Installed: %s\n", installed(name, v) ? v : "no");
    printf("Needs: %s\nMachine: %s\nSize: ", p.needs[0] ? p.needs : "-", p.req[0] ? p.req : "-");
    put_k(p.size);
    printf(" to fetch, ");
    put_k(p.inst);
    printf(" installed\n");
    put_programs(&p);
    printf("Groups: %s\n", p.groups[0] ? p.groups : "-");
    printf("Source: %s\nDescription: %s\n", g_src[p.src], p.desc);
    return 0;
}

int plan(int i, int asked, int depth)   // item i and what it needs into g_todo: 0, or 1: it cannot be
{
    Item *t = g_it + i;
    char w[16];
    int k, n;
    for (k = 0; k < g_ntodo; k++)
        if (g_todo[k] == i)
            return 0;
    if (t->st == 1) {
        if (asked) {                    // (what is installed is enough, also when no source has it)
            installed(t->name, w);
            printf("%s is already the newest version (%s)\n", t->name, w);
        }
        return 0;
    }
    if (depth > 8) {
        printf("cpk: %s needs itself\n", t->name);
        return 1;
    }
    k = t->no;
    if (k && k < L_MEM) {
        printf("cpk: it needs %s\ncpk: %s cannot be installed here\n", g_lack[k], t->name);
        return 1;
    }
    if (k == L_MEM && item_read(i, &g_p))       // (it can be put there, and says itself what it lacks)
        printf("cpk: %s is for %dK of RAM: this machine has %dK\n", t->name, g_p.mem, g_kram);
    for (k = 0; k < 4; k++) {
        n = t->dep[k] & 255;
        if (n == NONE)
            break;
        if (n == AWAY) {
            item_read(i, &g_p);
            word(g_p.needs, k, w, 16);
            printf("cpk: no package %s\n", w);
            return 1;
        }
        if (plan(n, 0, depth + 1))
            return 1;
    }
    g_todo[g_ntodo++] = i;
    return 0;
}

int plan_group(int g)                   // all of it that can be on this machine
{
    int i, was = g_ntodo, out = 0;
    Item *t = g_it;
    for (i = 0; i < g_nit; i++, t++)
        if (here(t, g))
            if (t->no && !t->st)
                printf(out++ ? " %s" : "Left out, not for this machine: %s", t->name);
            else if (plan(i, 0, 0))
                return 1;
    if (out)
        printf("\n");
    if (g_ntodo == was)
        printf("Of %s nothing is left to install.\n", g_gname[g]);
    return 0;
}

#define NFILE 40                        // the files a package may hold

int ctl_next(const char *ctl, int k)    // where the line after the one at k begins
{
    const char *e = strchr(ctl + k, 10);
    return e ? e - ctl + 1 : k + strlen(ctl + k);
}

int unpack(Pkg *p, Reader *r)           // the files of the package into place: 0, or says why not and 1
{
    char ctl[400], path[64], tmp[66], lst[48], crc[10];
    char names[NFILE][40];
    char buf[128];
    const char *p1;
    int nfile = 0, c, i, k, out, bad = 0, conf;
    unsigned mode, size, n;
    crc_start();
    if (r->get(buf, 6) != 6 || memcmp(buf, "LPK\1", 4)) {
        printf("cpk: %s: not a package\n", p->name);
        return 1;
    }
    n = (buf[4] & 255) | (buf[5] & 255) << 8;
    if (n >= 400) {
        printf("cpk: %s: not a package\n", p->name);
        return 1;
    }
    r->get(ctl, n);
    ctl[n] = 0;
    for (;;) {
        for (i = 0; (c = r->byte()) > 0; )
            if (i < 63)
                path[i++] = c;
        path[i] = 0;
        if (c < 0 || !i)
            break;
        r->get(buf, 5);
        mode = (buf[0] & 255) | (buf[1] & 255) << 8;
        size = (buf[2] & 255) | (buf[3] & 255) << 8;
        for (k = 1; path[k]; k++)       // the directories on the way
            if (path[k] == '/') {
                path[k] = 0;
                mkdir(path, 0755);
                path[k] = '/';
            }
        tilde(tmp, path);
        out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (out < 0) {
            say_error(tmp, errno);
            bad = 1;
        }
        while (size) {
            k = size > IOB ? IOB : size;
            if (r->get(g_io, k) != k) {
                bad = 1;
                break;
            }
            if (out >= 0 && write(out, g_io, k) != k) {
                say_error(tmp, errno);
                bad = 1;
                close(out);
                out = -1;
            }
            size -= k;
        }
        if (out >= 0)
            close(out);
        if (nfile < NFILE && strlen(path) < 40) {
            strcpy(names[nfile++], path);
            chmod(tmp, mode & 07777);
        } else {
            printf("cpk: %s: more than %d files, or a path of 40 characters\n", p->name, NFILE);
            unlink(tmp);
            bad = 1;
        }
        if (bad)
            break;
    }
    crc_text(crc);
    if (!bad && (r->bad || r->count() != p->size)) {
        printf("cpk: %s: the package is shorter than INDEX says\n", p->name);
        bad = 1;
    }
    if (!bad && strcmp(crc, p->crc)) {
        printf("cpk: %s: the package is damaged (CRC %s, INDEX says %s)\n", p->name, crc, p->crc);
        bad = 1;
    }
    if (bad) {
        for (i = 0; i < nfile; i++) {
            tilde(tmp, names[i]);
            unlink(tmp);
        }
        return 1;
    }
    list_path(p->name, lst);            // the files of a version before that this one has not: away
    {
        Lines f(lst);
        while (f.next(g_line, 160)) {
            if (g_line[0] != 'F' || g_line[1] != ' ')
                continue;
            for (i = 0; i < nfile && strcmp(names[i], g_line + 2); i++)
                ;
            if (i == nfile)
                unlink(g_line + 2);
        }
    }
    out = open(lst, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    for (i = 0; i < nfile; i++) {
        tilde(tmp, names[i]);
        conf = 0;
        n = strlen(names[i]);
        for (c = 0; *(p1 = ctl + c); c = ctl_next(ctl, c))      // a configuration file that is there stays
            if (p1[0] == 'C' && p1[1] == ' ' && !memcmp(p1 + 2, names[i], n) && (p1[2 + n] == 10 || !p1[2 + n]))
                conf = 1;
        if (conf && (c = open(names[i], O_RDONLY, 0)) >= 0) {
            close(c);
            strcpy(path, names[i]);
            strcat(path, ".new");
            rename(tmp, path);
            printf("%s is kept: the new one is %s\n", names[i], path);
        } else
            rename(tmp, names[i]);
        if (out >= 0) {
            put(out, conf ? "C " : "F ");
            put(out, names[i]);
            put(out, "\n");
        }
    }
    for (k = 0; ctl[k]; k = ctl_next(ctl, k)) { // what runs before it is removed, and after it is installed
        p1 = ctl + k;
        if ((*p1 == 'Y' || *p1 == 'X') && p1[1] == ' ') {
            i = ctl_next(ctl, k) - k;   // (its end of line is not taken along)
            strncpy0(g_line, p1, i < 150 ? i : 150);
            if (g_line[0] == 'Y' && out >= 0) {
                put(out, g_line);
                put(out, "\n");
            } else if (g_line[0] == 'X') {
                strcpy(buf, "-c ");
                strncpy0(buf + 3, g_line + 2, 120);
                if (run("/bin/sh", buf))
                    printf("cpk: %s: \"%s\" failed\n", p->name, g_line + 2);
            }
        }
    }
    if (out >= 0)
        close(out);
    strcpy(g_line, p->name);
    strcat(g_line, " ");
    strcat(g_line, p->ver);
    if (p->needs[0]) {
        strcat(g_line, " ");
        strcat(g_line, p->needs);
    }
    status_set(p->name, g_line);
    return 0;
}

int install_one(int i)
{
    char piece[40], path[80], url[120];
    int k, bad;
    Pkg p;
    if (!item_read(i, &p))
        return 1;
    char what[40];
    strcpy(what, p.name);
    strcat(what, " ");
    strcat(what, p.ver);
    Reader r(p.size);
    if (is_http(g_src[p.src])) {        // fetched into the cache first, all of it
        cache_dir();
        for (k = 0; word(p.files, k, piece, 40); k++) {
            path2(url, g_src[p.src], piece);
            strcpy(path, g_cache);
            strcat(path, "/dl0.lpk");
            path[strlen(g_cache) + 3] = '0' + k;
            pg_get(url, what);
            if (word(p.files, 1, path + 60, 8)) {  // (in pieces: which)
                printf(" (%d/", k + 1);
                for (bad = k; word(p.files, bad, path + 60, 8); bad++)
                    ;
                printf("%d)", bad);
            }
            strcpy(path, g_cache);
            strcat(path, "/dl0.lpk");
            path[strlen(g_cache) + 3] = '0' + k;
            if (fetch(url, path, 0, p.name) < 0) {
                while (!strcmp(g_cache, "/tmp") && k--) {      // (what came already: not kept in RAM)
                    path[7] = '0' + k;
                    unlink(path);
                }
                return 1;
            }
            r.add(path);
        }
    } else
        for (k = 0; word(p.files, k, piece, 40); k++) {
            path2(path, g_src[p.src], piece);
            r.add(path);
        }
    printf("Unpacking %s ...\n", what);
    g_up_name = p.name;
    bad = unpack(&p, &r);
    pl_clear();
    if (!strcmp(g_cache, "/tmp") && is_http(g_src[p.src]))
        for (k = 0; word(p.files, k, piece, 40); k++) {    // (in RAM: not kept)
            strcpy(path, "/tmp/dl0.lpk");
            path[7] = '0' + k;
            unlink(path);
        }
    if (!bad) {
        printf("%s %s is installed\n", p.name, p.ver);
        g_it[i].st = 1;
    }
    return bad;
}

int install_todo()                      // what g_todo has: 0, 1 when something went wrong
{
    long fetch_sz = 0, inst_sz = 0;
    int k, col = 14, n;
    g_pg_total = g_pg_done = g_pg_jif = 0;      // (the menu may come here again)
    g_pg_t0 = -1;
    g_pg_n = 0;
    printf("%d to install:", g_ntodo);
    for (k = 0; k < g_ntodo; k++) {
        Item *t = g_it + g_todo[k];
        n = strlen(t->name) + strlen(t->ver) + 2;
        if (col + n > 78) {
            printf("\n ");
            col = 1;
        }
        col += n;
        printf(" %s %s", t->name, t->ver);
        fetch_sz += t->size;
        inst_sz += t->inst;
        if (is_http(g_src[t->src]))
            g_pg_total += t->size;
    }
    printf("\n");
    put_k(fetch_sz);
    printf(" to read, ");
    put_k(inst_sz);
    printf(" of disk space.\n");
    if (!ask())
        return 1;
    mkdir("/var/lib", 0755);
    mkdir(g_lib, 0755);
    g_tty = isatty(1);
    for (k = 0; k < g_ntodo; k++)
        if (install_one(g_todo[k]))
            return 1;
    pg_fetched();
    return 0;
}

int cmd_install(int argc, char **argv, int upgrade)
{
    int k, i, g;
    if (need_root() || no_index())
        return 1;
    items_load();
    g_ntodo = 0;
    if (upgrade) {
        for (i = 0; i < g_nit; i++)
            if (g_it[i].st == 2 && plan(i, 0, 0))
                return 1;
    } else
        for (k = 0; k < argc; k++) {
            g = group_arg(argv[k]);
            if (g == -2)
                return 1;
            if (g >= 0) {
                if (plan_group(g))
                    return 1;
                continue;
            }
            i = item(argv[k]);
            if (i < 0) {
                printf("cpk: no package %s\n", argv[k]);
                return 1;
            }
            if (plan(i, 1, 0))
                return 1;
        }
    if (!g_ntodo) {
        if (upgrade)
            printf("Everything is up to date.\n");
        return 0;
    }
    return install_todo();
}

int remove_all(int argc, const char **argv);

int cmd_remove(int argc, char **argv)   // the names of the command line, groups among them
{
    const char *names[NITEM];
    int k, i, j, g, n = 0;
    Item *t;
    if (need_root())
        return 1;
    for (k = 0; k < argc; k++) {
        if (argv[k][0] != '@' && installed(argv[k], 0)) {
            names[n++] = argv[k];
            continue;
        }
        if (!g_nit)
            items_load();
        g = group_arg(argv[k]);
        if (g == -1)
            printf("cpk: %s is not installed\n", argv[k]);
        if (g < 0)
            return 1;
        for (i = 0, t = g_it; i < g_nit; i++, t++) {
            if (!here(t, g) || !t->st)
                continue;
            for (j = 0; j < n && strcmp(names[j], t->name); j++)
                ;
            if (j == n && n < NITEM)
                names[n++] = t->name;
        }
    }
    if (!n) {
        printf("Nothing of it is installed.\n");
        return 0;
    }
    return remove_all(n, names);
}

int remove_all(int argc, const char **argv)     // these, which are installed
{
    char w[16], lst[48], buf[128];
    int k, i, bad = 0;
    for (k = 0; k < argc; k++) {
        Lines f(g_status);              // nothing that stays may need it
        while (f.next(g_line, 160)) {
            word(g_line, 0, w, 16);
            for (i = 0; i < argc && strcmp(w, argv[i]); i++)
                ;
            if (i == argc && in_list(g_line + strlen(w), argv[k])) {
                printf("cpk: %s is needed by %s\n", argv[k], w);
                bad = 1;
            }
        }
    }
    if (bad)
        return 1;
    printf("%d to remove:", argc);
    for (k = 0; k < argc; k++)
        printf(" %s", argv[k]);
    printf("\n");
    if (!ask())
        return 1;
    for (k = 0; k < argc; k++) {
        list_path(argv[k], lst);
        {
            Lines f(lst);               // first what it asks to be run
            while (f.next(g_line, 160))
                if (g_line[0] == 'Y' && g_line[1] == ' ') {
                    strcpy(buf, "-c ");
                    strncpy0(buf + 3, g_line + 2, 120);
                    run("/bin/sh", buf);
                }
        }
        {
            Lines f(lst);
            while (f.next(g_line, 160))
                if ((g_line[0] == 'F' || (g_line[0] == 'C' && g_purge)) && g_line[1] == ' ')
                    unlink(g_line + 2);
        }
        unlink(lst);
        status_set(argv[k], 0);
        printf("%s is removed\n", argv[k]);
    }
    return 0;
}

int cmd_clean()
{
    char name[16], path[48];
    int fd, n = 0, before, pass;
    if (need_root())
        return 1;
    cache_dir();
    for (pass = 0; pass < 8; pass++) {  // (a name taken out while the directory is read may hide the next)
        before = n;
        fd = opendir(g_cache);
        if (fd < 0)
            return 0;
        while (readdir(fd, name))
            if (!memcmp(name, "dl", 2) && strlen(name) == 7) {
                path2(path, g_cache, name);
                if (!unlink(path))
                    n++;
            }
        close(fd);
        if (n == before)
            break;
    }
    printf("%d files taken out of %s\n", n, g_cache);
    return 0;
}

int cmd_source(int argc, char **argv)
{
    int n, k, fd;
    if (!argc) {
        for (n = 0; n < g_nsrc; n++)
            printf("%d %s\n", n + 1, g_src[n]);
        return 0;
    }
    if (need_root())
        return 1;
    if (!strcmp(argv[0], "add") && argc == 2) {
        if (g_nsrc == NSRC) {
            printf("cpk: %d sources at most\n", NSRC);
            return 1;
        }
        if (strlen(argv[1]) > 68) {
            printf("cpk: too long\n");
            return 1;
        }
        strcpy(g_src[g_nsrc++], argv[1]);
    } else if (!strcmp(argv[0], "del") && argc == 2) {
        k = atoi(argv[1]) - 1;
        if (k < 0 || k >= g_nsrc) {
            printf("cpk: there is no source %s\n", argv[1]);
            return 1;
        }
        for (n = k; n < g_nsrc - 1; n++)
            strcpy(g_src[n], g_src[n + 1]);
        g_nsrc--;
    } else {
        printf("usage: cpk source [add URL | del N]\n");
        return 1;
    }
    fd = open(g_sources, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        say_error(g_sources, errno);
        return 1;
    }
    for (k = 0; g_default[k] != 10; k++)
        ;
    write(fd, g_default, k + 1);        // (its comment line)
    for (n = 0; n < g_nsrc; n++) {
        put(fd, g_src[n]);
        put(fd, "\n");
    }
    close(fd);
    printf("cpk update brings the lists of packages\n");
    return 0;
}

// ---- the menu: cpk alone, on a terminal (plan item 210) ----
void usage();
// First the groups, and after them all the packages as one more; RETURN shows what is in one. SPACE
// says that a package, or all of a group, is to be installed, R that it is to go; G does it, as
// cpk install and cpk remove would, and the menu is back. Drawn with the console's ESC sequences,
// a row at a time, in 80 columns or fewer: on a console, in a Terminal window, over telnet.
enum { K_UP = 1000, K_DOWN, K_RIGHT, K_LEFT, K_ESC };
enum { TOP = 3 };                       // the screen's row of the first line
int g_in;                               // the group that is shown; -1: the list of the groups
int g_at, g_top, g_lines;               // the line chosen, the first one that shows, how many there are
int g_gat, g_gtop;                      // the same two of the list of groups, while a group is shown
int g_high;                             // how many lines show
char g_see[NITEM];                      // the packages of the group that is shown
enum { C_IN = NGROUP + 1, C_PLUS = 2 * C_IN, C_MINUS = 3 * C_IN };
char g_cn[4 * C_IN];                    // of each group: packages for this machine; then installed ones,
                                        // those to install, those to remove
char g_row[150];                        // a row of the screen on its way there
int g_rn;
int g_dfd = -1, g_dsrc;                 // the INDEX that the descriptions are read from

void r_s(const char *s)
{
    while (*s && g_rn < 149)
        g_row[g_rn++] = *s++;
}

void r_n(long v)
{
    char d[12];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v /= 10;
    } while (v);
    while (i && g_rn < 149)
        g_row[g_rn++] = d[--i];
}

int g_r0;                               // where in g_row the row's text begins

void r_begin(int y, int inverse)        // row y of the screen, from 1
{
    g_rn = 0;
    r_s("\033[");
    r_n(y);
    r_s(inverse ? ";1H\033[7m" : ";1H");
    g_r0 = g_rn;
}

void r_to(int col)                      // blanks up to that column, or cut there
{
    col += g_r0;
    if (g_rn < col) {
        memset(g_row + g_rn, ' ', col - g_rn);
        g_rn = col;
    }
    g_rn = col;
}

void r_end(int inverse)
{
    int w = g_cols - 1;                 // (the last column stays empty: a character there may scroll)
    if (g_rn > g_r0 + w || inverse)
        r_to(w);
    r_s(inverse ? "\033[0m" : "\033[K");
    write(1, g_row, g_rn);
}

int key_next(char *c)                   // the next byte of a cursor key: at once on a console, a moment
{                                       // later where another program types them (plan item 194)
    int tty = ioctl(0, TIOCGTTY, 0), i;
    for (i = 0; i < (tty < 6 ? 1 : 25); i++) {
        if (read(0, c, 1) > 0)
            return 1;
        msleep(20);
    }
    return 0;
}

int key()
{
    char c;
    ttymode(0, 0);
    if (read(0, &c, 1) <= 0)
        return 'q';                     // (nobody types any more)
    if (c != 27)
        return lower(c);
    ttymode(0, 1 << TL_NDELAY);
    if (!key_next(&c) || c != '[' || !key_next(&c))
        c = 0;
    ttymode(0, 0);
    return c >= 'A' && c <= 'D' ? K_UP + (c - 'A') : K_ESC;
}

void counts()
{
    int i, g;
    unsigned m;
    Item *t = g_it;
    memset(g_cn, 0, sizeof(g_cn));
    for (i = 0; i < g_nit; i++, t++) {
        if (t->no && !t->st)
            continue;
        for (g = 0, m = t->groups; g <= g_ng; g++, m >>= 1)
            if (m & 1 || g == g_ng) {
                char *c = g_cn + g;
                c[0]++;
                if (t->st)
                    c[C_IN]++;
                if (t->mark)
                    c[t->mark == 1 ? C_PLUS : C_MINUS]++;
            }
    }
}

void want(int i, char *w)               // item i and what it needs
{
    if (w[i])
        return;
    w[i] = 1;
    for (int k = 0; k < 4; k++) {
        int d = g_it[i].dep[k] & 255;
        if (d < NITEM && g_it[d].st != 1)
            want(d, w);
    }
}

void draw_sum()                         // what is chosen, in all
{
    char w[NITEM];
    int i, n = 0, all = 0;
    long rd = 0, disk = 0;
    Item *t = g_it;
    memset(w, 0, NITEM);
    for (i = 0; i < g_nit; i++, t++)
        if (t->mark == 1) {
            n++;
            want(i, w);
        }
    for (i = 0, t = g_it; i < g_nit; i++, t++)
        if (w[i]) {
            all++;
            rd += t->size;
            disk += t->inst;
        }
    r_begin(TOP + g_high + 1, 0);
    if (n) {
        r_s(" To install: ");
        r_n(n);
        if (all > n) {
            r_s(" and ");
            r_n(all - n);
            r_s(" they need");
        }
        r_s(", ");
        r_n((rd + 1023) / 1024);
        r_s("K to read, ");
        r_n((disk + 1023) / 1024);
        r_s("K of disk space.");
    }
    if (g_cn[g_ng + C_MINUS]) {
        r_s(" To remove: ");
        r_n(g_cn[g_ng + C_MINUS]);
        r_s(".");
    } else if (!n)
        r_s(" Nothing is chosen yet.");
    r_end(0);
}

void say(const char *a, const char *b)  // the line above the sum
{
    r_begin(TOP + g_high, 0);
    r_s(" ");
    r_s(a);
    r_s(b);
    r_end(0);
}

void row_desc(Item *t)                  // its description, read where INDEX has it
{
    char path[80], d[80];
    int n, k;
    if (t->no && !t->st) {
        r_s("needs ");
        if (t->no == L_NEEDS && (t->dep[0] & 255) < NITEM)
            r_s(g_it[t->dep[0]].name);
        else
            r_s(g_lack[t->no]);
        return;
    }
    if ((t->src & 255) == NONE) {
        r_s("(in no list of packages)");
        return;
    }
    if (g_dfd < 0 || g_dsrc != t->src) {
        if (g_dfd >= 0)
            close(g_dfd);
        g_dsrc = t->src;
        index_path(g_dsrc, path);
        g_dfd = open(path, O_RDONLY, 0);
    }
    if (g_dfd < 0 || lseek(g_dfd, t->dat) < 0 || (n = read(g_dfd, d, 79)) <= 0)
        return;
    for (k = 0; k < n && d[k] != 10 && d[k] != 13; k++)
        ;
    d[k] = 0;
    n = g_cols - 1 - (g_rn - g_r0);     // (cut behind a word)
    if (k > n && n > 12) {
        for (k = n - 3; k > n - 14 && d[k] != ' '; k--)
            ;
        strcpy(d + k, "...");
    }
    r_s(d);
}

void draw_row(int k)                    // line k of the list
{
    int now = k == g_at, m;
    if (k < g_top || k >= g_top + g_high || k >= g_lines)
        return;
    r_begin(TOP + k - g_top, now);
    if (g_in < 0) {
        int n = g_cn[k], in = g_cn[k + C_IN], plus = g_cn[k + C_PLUS], minus = g_cn[k + C_MINUS];
        m = minus && !plus ? '-' : plus ? '+' : n && in == n ? '*' : ' ';
        r_s(" [");
        g_row[g_rn++] = m;
        r_s("] ");
        r_s(k == g_ng ? "All the packages" : g_gtitle[k]);
        r_to(48);
        r_n(n);
        r_s(n == 1 ? " package" : " packages");
        if (in) {
            r_s(", ");
            r_n(in);
            r_s(" here");
        }
    } else {
        Item *t = g_it + g_see[k];
        m = t->mark;
        m = m == 1 ? '+' : m ? '-' : t->st == 1 ? '*' : t->st ? 'o' : ' ';
        r_s(t->no && !t->st ? "  " : " [");
        g_row[g_rn++] = m;
        r_s(t->no && !t->st ? "  " : "] ");
        r_s(t->name);
        r_to(19);
        r_s(t->ver);
        r_to(26);
        row_desc(t);
    }
    r_end(now);
}

void draw_list()
{
    for (int k = g_top; k < g_top + g_high; k++)
        draw_row(k);
}

void draw_all()
{
    ttymode(0, 0);
    printf("\033[?25l\033[0m\033[2J");
    r_begin(1, 1);
    r_s(" cpk   ");
    r_s(g_in < 0 ? "The packages of LinCPC, in groups" : g_in == g_ng ? "All the packages" : g_gtitle[g_in]);
    r_end(1);
    draw_list();
    draw_sum();
    r_begin(TOP + g_high + 2, 0);
    r_s(g_in < 0 ? " [*] all of it is installed  [+] something to install  [-] to remove"
                 : " [*] installed  [o] an older one is  [+] to install  [-] to remove");
    r_end(0);
    r_begin(TOP + g_high + 3, 1);
    r_s(g_in < 0 ? " SPACE choose  R remove  RETURN open  G go  U newer ones  L new list  Q leave"
                 : " SPACE choose  R remove  RETURN about it  G go  LEFT the groups  Q leave");
    r_end(1);
}

void open_group(int g)                  // -1: the groups
{
    int i;
    if (g >= 0 && g_in < 0) {
        g_gat = g_at;
        g_gtop = g_top;
    }
    g_in = g;
    if (g < 0) {
        g_at = g_gat;
        g_top = g_gtop;
        g_lines = g_ng + 1;
        return;
    }
    g_lines = g_at = g_top = 0;
    for (i = 0; i < g_nit; i++)
        if (here(g_it + i, g))
            g_see[g_lines++] = i;
}

void go_to(int k)                       // the line chosen
{
    int was = g_at;
    if (k >= g_lines)
        k = g_lines - 1;
    if (k < 0)
        k = 0;
    if (k == was)
        return;
    g_at = k;
    if (k < g_top || k >= g_top + g_high) {     // (half a screen on)
        g_top = k < g_top ? k - g_high / 2 : k - g_high + 1 + g_high / 2;
        if (g_top > g_lines - g_high)
            g_top = g_lines - g_high;
        if (g_top < 0)
            g_top = 0;
        draw_list();
        return;
    }
    draw_row(was);
    draw_row(k);
}

int kept(Item *t)                       // the packages that a whole group's R leaves alone
{
    return !strcmp(t->name, "cpk") || !strcmp(t->name, "base");
}

int wrong(Item *t, const char *why)
{
    say(t->name, why);
    return 0;
}

int choose(int remove)                  // SPACE and R, on the line chosen: 0 when they do not go for it
{
    int i, on = 0;
    Item *t;
    if (g_in >= 0) {                    // a package
        t = g_it + g_see[g_at];
        if (remove) {
            if (!t->st && !t->mark)
                return wrong(t, " is not installed");
            t->mark = t->st && t->mark != 2 ? 2 : 0;
        } else if (t->mark)
            t->mark = 0;
        else if (t->st == 1)
            return wrong(t, " is installed already (R: to remove it)");
        else if (t->no)
            return wrong(t, " is not for this machine");
        else
            t->mark = 1;
    } else {                            // a group: all of it, or if all of it is, none
        int m = remove ? 2 : 1;
        for (int pass = 0; pass < 2; pass++)
            for (i = 0, t = g_it; i < g_nit; i++, t++) {
                if (!here(t, g_at))
                    continue;
                int can = remove ? t->st && !kept(t) : t->st != 1 && !t->no;
                if (pass)
                    t->mark = on && can ? m : 0;
                else if (can && t->mark != m)
                    on = 1;
            }
        if (!on)
            say(remove ? "Nothing of it is to be removed" : "Nothing of it is to be installed", "");
    }
    counts();
    if (g_in < 0)
        draw_list();                    // (a package may be in two groups)
    else
        draw_row(g_at);
    draw_sum();
    return 1;
}

int chosen() { return g_cn[g_ng + C_PLUS] || g_cn[g_ng + C_MINUS]; }

void plain()                            // the terminal as the commands want it
{
    printf("\033[0m\033[2J\033[H\033[?25h");
    ttymode(0, COOKED);
}

void again()                            // a key, before the menu covers what a command wrote
{
    printf("\n-- a key: the menu again --");
    key();
}

void go()                               // G: what is chosen
{
    const char *names[NITEM];
    int i, n = 0, bad = 0;
    Item *t = g_it;
    plain();
    for (i = 0; i < g_nit; i++, t++)
        if (t->mark == 2)
            names[n++] = t->name;
    if (n)
        bad = remove_all(n, names);
    g_ntodo = 0;
    for (i = 0; i < g_nit && !bad; i++)
        if (g_it[i].mark == 1)
            bad = plan(i, 0, 0);
    if (g_ntodo && !bad)
        install_todo();
    again();
}

void copy_lists()                       // of a floppy, which cannot seek: its INDEX is read from /tmp
{
    char from[80], to[16];
    for (int n = 0; n < g_nsrc; n++) {
        if (g_copied & 1 << n)
            continue;
        index_path(n, from);
        int fd = open(from, O_RDONLY, 0);
        if (fd < 0)
            continue;
        int r = lseek(fd, 1);
        close(fd);
        if (r >= 0)
            continue;
        g_copied |= 1 << n;
        index_path(n, to);
        if (copy_file(from, to) < 0) {
            unlink(to);
            g_copied &= ~(1 << n);
        }
    }
}

void menu_load()
{
    if (g_dfd >= 0)
        close(g_dfd);
    g_dfd = -1;
    printf("Reading the lists of packages ...\n");
    copy_lists();
    items_load();
    counts();
    g_changed = 0;
}

int menu()
{
    char path[80];
    int k, i, busy = 1;
    page_start();
    if (g_rows < 14 || g_cols < 40) {
        usage();
        return 1;
    }
    g_high = g_rows + 1 - 6;
    if (!have_index() && (cmd_update() || no_index()))
        return 1;
    menu_load();
    g_in = -1;
    g_gat = g_gtop = 0;
    open_group(-1);
    draw_all();
    while (busy) {
        k = key();
        if (g_in >= 0 && (k == K_LEFT || k == K_ESC || k == 127 || k == 8)) {
            open_group(-1);
            draw_all();
        } else if (k == 'q' || k == 3 || k == K_ESC) {
            if (chosen()) {
                say("Leave, and nothing of what is chosen is done? (y/n)", "");
                if (key() != 'y') {
                    say("", "");
                    continue;
                }
            }
            busy = 0;
        } else if (k == K_UP || k == K_DOWN)
            go_to(g_at + (k == K_UP ? -1 : 1));
        else if (k == 'b' || k == 'f')  // (a screen back, a screen on)
            go_to(g_at + (k == 'b' ? 1 - g_high : g_high - 1));
        else if (k == ' ' || k == 'r') {
            if (g_lines) {
                say("", "");
                choose(k == 'r');
            }
        } else if (g_in < 0 && (k == 13 || k == 10 || k == K_RIGHT)) {
            open_group(g_at);
            draw_all();
        } else if (k == 13 || k == 10) {        // about this package
            if (g_lines) {
                plain();
                cmd_show(g_it[g_see[g_at]].name);
                again();
                draw_all();
            }
        } else if (k == 'u') {
            for (i = k = 0; i < g_nit; i++)
                if (g_it[i].st == 2) {
                    g_it[i].mark = 1;
                    k++;
                }
            counts();
            draw_list();
            draw_sum();
            say(k ? "What has a newer version is chosen: G brings it" : "Everything is up to date", "");
        } else if (k == 'g' || k == 'l') {
            if (geteuid()) {
                say("Only root changes what is installed: sudo cpk", "");
                continue;
            }
            if (k == 'g' && !chosen()) {
                say("Nothing is chosen: SPACE chooses", "");
                continue;
            }
            g_refused = 0;
            if (k == 'g')
                go();
            else {
                plain();
                g_pg_done = g_pg_jif = g_pg_total = 0;
                g_pg_t0 = -1;
                g_pg_n = 0;
                cmd_update();
                again();
            }
            if (g_changed || k == 'l') {
                printf("\033[2J\033[H");
                menu_load();
                k = g_in;               // (the group's packages may be others now)
                i = g_at;
                if (k >= 0) {
                    open_group(k);
                    g_at = i < g_lines ? i : 0;
                    g_top = g_at >= g_high ? g_at - g_high + 1 : 0;
                }
            }
            draw_all();
        }
    }
    for (i = 0; i < g_nsrc; i++)
        if (g_copied & 1 << i) {
            index_path(i, path);
            unlink(path);
        }
    plain();
    return 0;
}

void usage()
{
    printf("usage: cpk [-y] [-s SOURCE] update | install NAME... | remove [--purge] NAME...\n"
           "             | upgrade | list [--installed] [WORD] | search WORD | show NAME | clean\n"
           "             | group [NAME] | source [add URL | del N]\n"
           "       NAME may be @GROUP, all of a group: cpk install @games\n"
           "       cpk alone, on a terminal: a menu to choose from\n");
}

// cpk was called linpk until 2026-12-15 (plan item 84). A system that had linpk keeps what it
// knew: its directories get the new names, and the old program and its entry go (cpk is it now).
void from_linpk()
{
    struct stat st;
    char l[48];
    if (geteuid() != 0 || stat("/var/lib/linpk", &st) < 0 || stat(g_lib, &st) >= 0)
        return;
    rename("/var/lib/linpk", g_lib);
    if (stat("/etc/linpk", &st) >= 0 && stat("/etc/cpk", &st) < 0)
        rename("/etc/linpk", "/etc/cpk");
    if (installed("linpk", 0)) {
        status_set("linpk", 0);
        list_path("linpk", l);
        unlink(l);
        unlink("/usr/bin/linpk");
        unlink("/usr/share/doc/linpk.txt");
    }
    printf("cpk: linpk's packages and sources are cpk's now (linpk is gone: cpk is its new name)\n");
}

int main(int argc, char **argv)
{
    char *args[16];
    int n = 0, k, len;
    const char *cmd;
    stackguard();                       // (a stack that grew into the data would wreck the system)
    from_linpk();
    for (k = 1; k < argc; k++) {
        if (!strcmp(argv[k], "-y"))
            g_yes = 1;
        else if (!strcmp(argv[k], "--purge"))
            g_purge = 1;
        else if (!strcmp(argv[k], "--installed"))
            g_inst = 1;
        else if (!strcmp(argv[k], "-s") && k + 1 < argc) {
            k++;
            len = strlen(argv[k]);
            if (len > 68) {
                printf("cpk: the source is too long\n");
                return 1;
            }
            strcpy(g_src[0], !memcmp(argv[k], "file:", 5) ? argv[k] + 5 : argv[k]);
            if (g_src[0][strlen(g_src[0]) - 1] != '/')
                strcat(g_src[0], "/");
            g_nsrc = 1;
            g_only = 1;
        } else if (argv[k][0] == '-') {
            usage();
            return 1;
        } else if (n < 16)
            args[n++] = argv[k];
    }
    if (!n && !(isatty(0) && isatty(1))) {
        usage();
        return 1;
    }
    sources_load();
    if (!n)
        return menu();
    cmd = args[0];
    if (!strcmp(cmd, "update"))
        return cmd_update();
    if (!strcmp(cmd, "install") && n > 1)
        return cmd_install(n - 1, args + 1, 0);
    if (!strcmp(cmd, "upgrade"))
        return cmd_install(0, args, 1);
    if (!strcmp(cmd, "remove") && n > 1)
        return cmd_remove(n - 1, args + 1);
    if (!strcmp(cmd, "list") && n <= 2)
        return cmd_list(n - 1, args + 1);
    if (!strcmp(cmd, "group") && n == 1)
        return cmd_group();
    if (!strcmp(cmd, "group") && n == 2) {
        g_line[0] = '@';                // (cpk list @games)
        strncpy0(g_line + 1, args[1][0] == '@' ? args[1] + 1 : args[1], 12);
        char name[16];
        strcpy(name, g_line);
        args[1] = name;
        return cmd_list(1, args + 1);
    }
    if (!strcmp(cmd, "search") && n == 2)
        return cmd_list(1, args + 1);
    if (!strcmp(cmd, "show") && n == 2)
        return cmd_show(args[1]);
    if (!strcmp(cmd, "clean"))
        return cmd_clean();
    if (!strcmp(cmd, "source"))
        return cmd_source(n - 1, args + 1);
    usage();
    return 1;
}
