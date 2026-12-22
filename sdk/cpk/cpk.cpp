// cpk.cpp - the package manager of LinCPC (pkmanager.md); linpk until 2026-12-15
//
//      cpk update                    fetch the list of packages of every source
//      cpk install NAME ...          install them, and what they need
//      cpk remove NAME ...           take their files away again (--purge: configuration too)
//      cpk upgrade                   newer versions of everything installed
//      cpk list [--installed] [WORD] what there is, or what is here; with WORD only the packages
//                                      whose name or description has it (a page at a time on a terminal)
//                                      and what its programs are: (terminal), (desktop) or both
//      cpk search WORD               the same as list WORD
//      cpk show NAME                 everything about one package, with its programs
//      cpk clean                     empty the download cache
//      cpk source [add URL | del N]  the sources (/etc/cpk/sources)
//
//      -y      answer yes                -s SOURCE   only this source, for this command:
//                                                    a directory (a disc: /media/fd0) or http://
//
//      on the PC:   tools/lcc.py sdk/cpk/cpk.cpp -o CPK --pages 32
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
enum { NSRC = 4, NTODO = 16 };
#define PART 61440L                     // the pieces of a large package (a long: 61440 is no int)

int g_yes, g_purge, g_inst;
char g_src[NSRC][72];                   // the sources, each ending in /
int g_nsrc;
int g_only;                             // -s: a source for this command only
char g_cache[24];
char g_line[160];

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

void crc_init()
{
    unsigned lo, hi;
    int i, k;
    for (i = 0; i < 256; i++) {
        lo = i;
        hi = 0;
        for (k = 0; k < 8; k++) {
            if (lo & 1) {
                lo = ((lo >> 1) | (hi << 15)) ^ 0x8320;
                hi = (hi >> 1) ^ 0xEDB8;
            } else {
                lo = (lo >> 1) | (hi << 15);
                hi = hi >> 1;
            }
        }
        g_tlo[i] = lo;
        g_thi[i] = hi;
    }
    memcpy(g_crcx, crc_code, crc_size);
}

void crc_start() { g_crc[0] = 0xFFFF; g_crc[1] = 0xFFFF; }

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
    int i;
    for (i = 0; from[i] && i < size - 1; i++)
        to[i] = from[i];
    to[i] = 0;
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
    int i;
    for (;;) {
        while (*list == ' ')
            list++;
        if (!*list)
            return 0;
        if (!k--)
            break;
        while (*list && *list != ' ')
            list++;
    }
    for (i = 0; list[i] && list[i] != ' ' && i < size - 1; i++)
        out[i] = list[i];
    out[i] = 0;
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
public:
    Lines(const char *path) { fd = open(path, O_RDONLY, 0); n = 0; at = 0; }
    ~Lines() { if (fd >= 0) close(fd); }
    int ok() { return fd >= 0; }
    int next(char *line, int size);     // 1 and the line without its end, 0 when there is none left
};

int Lines::next(char *line, int size)
{
    int len = 0, c, any = 0;
    if (fd < 0)
        return 0;
    for (;;) {
        if (at == n) {
            n = read(fd, buf, 128);
            at = 0;
            if (n <= 0) {
                n = 0;
                break;
            }
        }
        c = buf[at++];
        if (c == 26) {
            at = n = 0;
            close(fd);
            fd = -1;
            break;
        }
        any = 1;
        if (c == 10) {
            line[len] = 0;
            return 1;
        }
        if (c != 13 && len < size - 1)
            line[len++] = c;
    }
    line[len] = 0;
    return any && len > 0;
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
            write(k, g_default, strlen(g_default));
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
    int src;
    char kinds;                         // its programs (B lines): 1 the terminal's, 2 the desktop's
};

int is_desk(const char *v)              // a B line's program of the desktop: "B name desk": 1, else 0
{
    int n = strlen(v);
    return n > 5 && !strcmp(v + n - 5, " desk");
}

int pkg_next(Lines *f, Pkg *p)          // the next block: 1, 0 at the end of the file
{
    int any = 0;
    char *v;
    memset(p, 0, sizeof(Pkg));
    while (f->next(g_line, 160)) {
        if (!g_line[0]) {
            if (any)
                return 1;
            continue;
        }
        if (g_line[1] != ' ')
            continue;
        v = g_line + 2;
        any = 1;
        switch (g_line[0]) {
        case 'P': strncpy0(p->name, v, 16); break;
        case 'V': strncpy0(p->ver, v, 12); break;
        case 'D': strncpy0(p->desc, v, 100); break;
        case 'N': strncpy0(p->needs, v, 48); break;
        case 'Q': strncpy0(p->req, v, 24); break;
        case 'S': p->size = atol(v); break;
        case 'I': p->inst = atol(v); break;
        case 'H': strncpy0(p->crc, v, 10); break;
        case 'F': strncpy0(p->files, v, 96); break;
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

int no_index()                          // 1 (and says so) when there is nothing to look in
{
    char path[80];
    int n, fd;
    for (n = 0; n < g_nsrc; n++) {
        index_path(n, path);
        fd = open(path, O_RDONLY, 0);
        if (fd >= 0) {
            close(fd);
            return 0;
        }
    }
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
    if (given)
        strncpy0(line, given, 96);      // (it may be g_line, which the reading below uses)
    strcpy(tmp, g_status);
    strcat(tmp, "~");
    out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0)
        return;
    {
        Lines f(g_status);
        while (f.next(g_line, 160)) {
            word(g_line, 0, w, 16);
            if (strcmp(w, name)) {
                write(out, g_line, strlen(g_line));
                write(out, "\n", 1);
            }
        }
    }
    if (given) {
        write(out, line, strlen(line));
        write(out, "\n", 1);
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
    if (getline(a, 8) < 0)
        return 0;
    return !a[0] || a[0] == 'y' || a[0] == 'Y';
}

int machine_has(const char *req)        // 0, or says what is missing and 1
{
    char info[64], w[12];
    int k;
    for (k = 0; word(req, k, w, 12); k++) {
        if (!strcmp(w, "ram")) {
            sysinfo(SI_MEM, 0, info);
            if ((info[6] & 255) > 5)
                continue;
            printf("cpk: it needs a RAM expansion\n");
        } else if (!strcmp(w, "m4") || !strcmp(w, "sf2")) {
            sysinfo(SI_HW, 0, info);
            if (info[w[0] == 'm' ? 0 : 1])
                continue;
            printf("cpk: it needs %s\n", w[0] == 'm' ? "an M4 Board" : "a SYMBiFACE II");
        } else
            printf("cpk: it needs %s, which this cpk does not know\n", w);
        return 1;
    }
    return 0;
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
            strcpy(tmp, path);
            strcat(tmp, "~");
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
    int n, len;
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
            if (argc && !has_word(p.name, argv[0]) && !has_word(p.desc, argv[0]))
                continue;
            len = strlen(p.desc) + 2;       // (a description longer than a line takes two)
            if (!page_lines(1 + (len + g_cols - 1) / g_cols))
                return 0;
            printf("%s %s%s", p.name, p.ver, g_kname[p.kinds & 3]);
            if (installed(p.name, v))
                printf(strcmp(v, p.ver) ? " [installed: %s]" : " [installed]", v);
            printf("\n  %s\n", p.desc);
        }
    }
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
    printf("Source: %s\nDescription: %s\n", g_src[p.src], p.desc);
    return 0;
}

// the packages to install, in the order they go in (what one needs before it)
char g_todo[NTODO][16];
int g_ntodo;

Pkg g_p;                                // (one package for plan, so that its recursion stays small)

int plan(const char *name, int asked, int depth)       // 0, or 1: it cannot be
{
    char w[16], v[12], needs[48];
    int k;
    for (k = 0; k < g_ntodo; k++)
        if (!strcmp(g_todo[k], name))
            return 0;
    if (installed(name, v) && (!find(name, &g_p) || vercmp(v, g_p.ver) >= 0)) {
        if (asked)                      // (what is installed is enough, also when no source has it)
            printf("%s is already the newest version (%s)\n", name, v);
        return 0;
    }
    if (depth > 8 || !find(name, &g_p)) {
        printf("cpk: no package %s\n", name);
        return 1;
    }
    if (g_p.req[0] && machine_has(g_p.req)) {
        printf("cpk: %s cannot be installed here\n", name);
        return 1;
    }
    strcpy(needs, g_p.needs);
    for (k = 0; word(needs, k, w, 16); k++)
        if (plan(w, 0, depth + 1))
            return 1;
    if (g_ntodo == NTODO) {
        printf("cpk: too many packages at once\n");
        return 1;
    }
    strcpy(g_todo[g_ntodo++], name);
    return 0;
}

#define NFILE 40                        // the files a package may hold

int unpack(Pkg *p, Reader *r)           // the files of the package into place: 0, or says why not and 1
{
    char ctl[400], path[64], tmp[66], lst[48], crc[10];
    char names[NFILE][40];
    char buf[128];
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
        strcpy(tmp, path);
        strcat(tmp, "~");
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
            strcpy(tmp, names[i]);
            strcat(tmp, "~");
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
        strcpy(tmp, names[i]);
        strcat(tmp, "~");
        conf = 0;
        for (k = 0; ctl[k]; ) {         // a configuration file that is there already stays
            if (ctl[k] == 'C' && ctl[k + 1] == ' ' && !memcmp(ctl + k + 2, names[i], strlen(names[i]))
                && (ctl[k + 2 + strlen(names[i])] == 10 || !ctl[k + 2 + strlen(names[i])]))
                conf = 1;
            while (ctl[k] && ctl[k] != 10)
                k++;
            if (ctl[k])
                k++;
        }
        if (conf && (c = open(names[i], O_RDONLY, 0)) >= 0) {
            close(c);
            strcpy(path, names[i]);
            strcat(path, ".new");
            rename(tmp, path);
            printf("%s is kept: the new one is %s\n", names[i], path);
        } else
            rename(tmp, names[i]);
        if (out >= 0) {
            write(out, conf ? "C " : "F ", 2);
            write(out, names[i], strlen(names[i]));
            write(out, "\n", 1);
        }
    }
    for (k = 0; ctl[k]; ) {             // what runs before it is removed, and after it is installed
        if ((ctl[k] == 'Y' || ctl[k] == 'X') && ctl[k + 1] == ' ') {
            for (i = 0; ctl[k + i] && ctl[k + i] != 10 && i < 150; i++)
                g_line[i] = ctl[k + i];
            g_line[i] = 0;
            if (g_line[0] == 'Y' && out >= 0) {
                write(out, g_line, i);
                write(out, "\n", 1);
            } else if (g_line[0] == 'X') {
                strcpy(buf, "-c ");
                strncpy0(buf + 3, g_line + 2, 120);
                if (run("/bin/sh", buf))
                    printf("cpk: %s: \"%s\" failed\n", p->name, g_line + 2);
            }
        }
        while (ctl[k] && ctl[k] != 10)
            k++;
        if (ctl[k])
            k++;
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

int install_one(const char *name)
{
    char piece[40], path[80], url[120];
    int k, bad;
    Pkg p;
    if (!find(name, &p))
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
    if (!bad)
        printf("%s %s is installed\n", p.name, p.ver);
    return bad;
}

int cmd_install(int argc, char **argv, int upgrade)
{
    char w[16], v[12];
    long fetch_sz = 0, inst_sz = 0;
    int k;
    Pkg p;
    if (need_root() || no_index())
        return 1;
    g_ntodo = 0;
    if (upgrade) {
        Lines f(g_status);
        while (f.next(g_line, 160)) {
            word(g_line, 0, w, 16);
            word(g_line, 1, v, 12);
            if (find(w, &p) && vercmp(p.ver, v) > 0 && plan(w, 0, 0))
                return 1;
        }
    } else
        for (k = 0; k < argc; k++)
            if (plan(argv[k], 1, 0))
                return 1;
    if (!g_ntodo) {
        if (upgrade)
            printf("Everything is up to date.\n");
        return 0;
    }
    printf("%d to install:", g_ntodo);
    for (k = 0; k < g_ntodo; k++) {
        find(g_todo[k], &p);
        printf(" %s %s", p.name, p.ver);
        fetch_sz += p.size;
        inst_sz += p.inst;
        if (is_http(g_src[p.src]))
            g_pg_total += p.size;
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

int cmd_remove(int argc, char **argv)
{
    char w[16], lst[48], buf[128];
    int k, i, bad = 0;
    if (need_root())
        return 1;
    for (k = 0; k < argc; k++) {
        if (!installed(argv[k], 0)) {
            printf("cpk: %s is not installed\n", argv[k]);
            return 1;
        }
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
        write(fd, g_src[n], strlen(g_src[n]));
        write(fd, "\n", 1);
    }
    close(fd);
    printf("cpk update brings the lists of packages\n");
    return 0;
}

void usage()
{
    printf("usage: cpk [-y] [-s SOURCE] update | install NAME... | remove [--purge] NAME...\n"
           "             | upgrade | list [--installed] [WORD] | search WORD | show NAME | clean\n"
           "             | source [add URL | del N]\n");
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
    if (!n) {
        usage();
        return 1;
    }
    sources_load();
    crc_init();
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
