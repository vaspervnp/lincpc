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
//                       --lib-define LX_NOTRACE --lib-define LX_CMP1
//
// A source is a repository: http://host/repo/0.9.0/ (fetched with http.h, the M4 Board's
// sockets) or a directory, file:/dir/ or /dir, such as a disc made by tools/mkrepo.py. It
// holds INDEX, the packages one block each (the first of them; INDEX.2, INDEX.3 ... have the
// others: catalog.h), INDEX.sum, and the package files (.lpk).
//
// What is installed is written down in /var/lib/cpk: status (a line per package: name,
// version, what it needs) and NAME.list (its files, F path or C path for a configuration
// file, and the Y lines that run before it is removed). INDEX.N is what `update` brought of
// source N, CATALOG what came of all the lists (catalog.h). Downloads go to /mnt/cpk/cache on the SD card, else to /tmp.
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
#pragma part pl_s install_one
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

const char *g_default = "# cpk: where packages come from, a line per repository; the first that has one wins\n"
                        "http://lincpc.revive8bit.com/repo/0.9.0/\n";
#define PART 61440L                     // the pieces of a large package (a long: 61440 is no int)

int g_yes, g_purge, g_inst;
char g_cache[24];
int g_changed;                          // something was installed or removed
int g_refused;                          // the answer to "Go on?" was no

// ---- CRC-32 (zlib's), kept in two halves of 16 bits ----
// The loop over the bytes is crc.asm (build/cpk/crc.h, tools/mkblob.py): in C it was most of
// the time of unpacking a package. Its bytes run from g_crcx, in cpk's data, through the
// library's desk_call (which calls a routine at an address with the arguments after it).
#include "crc.h"
int desk_call(int address, int a, int b, int c, int d, int e);
unsigned g_tlo[512];                    // the low halves, and behind them the high ones
#define g_thi (g_tlo + 256)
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

#define CATALOG_CPK
#include "catalog.h"

// ---- small things ----
void say_error(const char *what, int err)
{
    char text[40];
    strerror_r(err, text, 40);
    printf("cpk: %s: %s\n", what, text);
}

char g_digits[12];

char *digits(long n)                    // a number of 32 bits in letters (the next call takes its place)
{
    int i = 11;
    do {
        g_digits[--i] = '0' + n % 10;
        n /= 10;
    } while (n);
    return g_digits + i;
}

void put_k(long n)                      // a size in K, rounded up
{
    printf("%sK", digits((n + 1023) >> 10));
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

void pl_l(long n) { pl_s(digits(n)); }

void pl_k(long n) { pl_l((n + 1023) >> 10); pl_s("K"); }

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

void put(int fd, const char *s) { write(fd, s, strlen(s)); }

void tilde(char *out, const char *path) // the name a file has until its package has checked out
{
    strcpy(out, path);
    strcat(out, "~");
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

// ---- the sources ----
void sources_load()
{
    int k;
    if (g_only || sources_read())
        return;
    mkdir("/etc/cpk", 0755);            // the first time: the file LinCPC comes with
    k = open(g_sources, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (k >= 0) {
        put(k, g_default);
        close(k);
    }
    strcpy(g_src[0], "http://lincpc.revive8bit.com/repo/0.9.0/");
    g_nsrc = 1;
}

int have_index()                        // there is something to look in
{
    char path[80];
    struct stat st;
    for (int n = 0; n < g_nsrc; n++) {
        index_path(n, 0, path);
        if (stat(path, &st) >= 0)
            return 1;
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
int fetch(const char *url, const char *to, const char *what)     // 0, or says why not and -1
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
const char *g_lack[7] = {"", "more RAM", "an M4 Board", "a SYMBiFACE II", "what this cpk does not know",
                         "more RAM", "what cannot be here"};
unsigned g_kram;                        // the machine's K of RAM (0: not asked yet)
int g_banks, g_hw[2];                   // its banks; an M4 Board, a SYMBiFACE II

int lacks()                             // the first thing of g_p's Q and M lines that it has not
{
    char w[12];
    for (int k = 0; word(g_p.req, k, w, 12); k++) {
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
    return g_p.mem > g_kram ? L_MEM : L_NO;
}

// ---- the packages: catalog.h's arrays, as a command wants them ----
int g_list[NITEM];                      // the items to install, in the order they go in (what one needs
int g_ntodo;                            // before it); in the menu also the packages of the group shown

int here(int i, int g)                  // it is of group g (g_ng: every package is)
{
    return g == g_ng || (g_grp[i] & 1 << g) != 0;
}

int cannot(int d)                       // what needs d cannot be here either
{
    return d == AWAY || (g_fl[d] & (F_NO | F_ST)) == F_NO;
}

void need_name(int k, char *w)          // the name of the other one of pair k of g_nd (w: 16 letters)
{
    int i = g_nd[k][0], j = 0;
    while (k && g_nd[--k][0] == i)      // (a package's pairs stand together, in the order of its N line)
        j++;
    w[0] = 0;
    if (item_read(i))
        word(g_p.needs, j, w, 16);
}

void items_load(int fresh)              // every package of every source, the first that has it wins; fresh:
{                                       // not as CATALOG has them
    int i, k, r, dated, more;
    char w[16], info[64];
    sysinfo(SI_MEM, 0, info);
    g_kram = (info[0] & 255) | (info[1] & 255) << 8;
    g_banks = info[6] & 255;
    sysinfo(SI_HW, 0, info);
    g_hw[0] = info[0];
    g_hw[1] = info[1];
    head_close();
    copy_lists();
    dated = cat_key();
    if (fresh || g_only || !dated || !cat_read()) {
        cat_build();
        if (dated && !g_only && !geteuid())
            cat_save();
    }
    for (i = 0; i < g_nit; i++) {       // what it asks for, against what the machine has
        r = g_fl[i] & 15;
        g_fl[i] &= F_KIND;
        if ((r & 1 && g_banks <= 5) || (r & 2 && !g_hw[0]) || (r & 4 && !g_hw[1])
            || (r & 8 && item_read(i) && lacks()))
            g_fl[i] |= F_NO;
    }
    status_join();
    for (k = 0; k < g_nnd; k++)         // what no source has may be installed: that is enough
        if (g_nd[k][1] == AWAY) {
            need_name(k, w);
            r = item(w);
            if (r >= 0)
                g_nd[k][1] = r;
        }
    do {                                // what needs a package that cannot be here cannot either
        more = 0;
        for (k = 0; k < g_nnd; k++) {
            i = g_nd[k][0];
            if (!(g_fl[i] & F_NO) && cannot(g_nd[k][1])) {
                g_fl[i] |= F_NO;
                more = 1;
            }
        }
    } while (more);
}

void todo_none()
{
    g_ntodo = 0;
    for (int i = 0; i < g_nit; i++)
        g_fl[i] &= ~F_TMP;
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

int part_sum(const char *path, char *out)       // the CRC of a part as it is: 1, 0 when it cannot be read
{
    int fd = open(path, O_RDONLY, 0), k;
    char *z = 0, buf[128];
    if (fd < 0)
        return 0;
    crc_start();
    while (!z && (k = read(fd, buf, 128)) > 0) {
        z = memchr(buf, 26, k);         // (the end of a CP/M text)
        crc_add(buf, z ? z - buf : k);
    }
    close(fd);
    crc_text(out);
    return 1;
}

int cmd_update()                        // INDEX.sum has a line for each part of the list: INDEX, INDEX.2 ...
{
    int n, part, web, bad = 0;
    char want[10], got[10], name[10], path[80], tmp[84], url[100], sum[84];
    if (!g_only && need_root())
        return 1;
    mkdir("/var/lib", 0755);
    mkdir(g_lib, 0755);
    g_tty = isatty(1);
    for (n = 0; n < g_nsrc; n++) {
        web = is_http(g_src[n]);
        path2(sum, g_src[n], "INDEX.sum");
        if (web) {
            strcpy(url, sum);
            path2(sum, g_lib, "sum~");
        } else
            printf("%s\n", g_src[n]);
        for (part = 0; ; part++) {
            strcpy(name, "INDEX");
            if (part) {
                strcat(name, ".");
                itoa(part + 1, name + 6);
            }
            index_path(n, part, path);
            strcpy(tmp, path);
            if (web) {
                if (!part && fetch(url, sum, 0) < 0)
                    break;
                tilde(tmp, path);
            }
            g_line[0] = 0;
            {
                Lines s(sum);
                for (int k = part; s.next(g_line, 160) && k; k--)
                    ;
            }
            strncpy0(want, g_line, 9);
            if (part && !want[0]) {     // (that was the last)
                while (web && !unlink(path))
                    index_path(n, ++part, path);
                part = -1;
                break;
            }
            if (web) {
                if (part) {
                    mkdir("/usr/lib", 0755);
                    mkdir("/usr/lib/cpk", 0755);
                }
                path2(url, g_src[n], name);
                pg_get(url, name);
                if (fetch(url, tmp, name) < 0)
                    break;
            }
            if (!part_sum(tmp, got)) {
                say_error(tmp, errno);
                break;
            }
            if (strcmp(want, got)) {
                printf("cpk: the list of packages is damaged (CRC %s, INDEX.sum says %s)\n", got, want);
                if (web)
                    unlink(tmp);
                break;
            }
            if (web)
                rename(tmp, path);
        }
        if (part >= 0)
            bad = 1;
        if (web)
            unlink(sum);
    }
    items_load(1);
    for (n = 0; n < g_nsrc; n++)
        printf("  %d packages\n", g_count[n]);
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

void put_programs(int i)                // show: its programs (B lines), each with its kind
{
    const char *sep = " ";
    char w[16], path[80];
    index_path(g_pt[i] >> 6, g_pt[i] & 63, path);
    Lines f(path);
    f.seek(g_pos[i]);
    printf("Programs:");
    while (f.next(g_line, 160) && g_line[0])
        if (g_line[1] == ' ' && g_line[0] == 'B' && word(g_line + 2, 0, w, 16)) {
            printf("%s%s%s", sep, w, g_kname[is_desk(g_line) + 1]);
            sep = ", ";
        }
    printf(*sep == ' ' ? " -\n" : "\n");
}

int cmd_list(int argc, char **argv)
{
    int len, i, any = 0;
    const char *in = argc && argv[0][0] == '@' ? argv[0] + 1 : 0;      // a group's
    char v[12], w[16];
    page_start();
    if (g_inst) {
        if (argc && have_index())
            items_load(0);              // (the description is in the list)
        Lines f(g_status);
        while (f.next(g_line, 160)) {
            word(g_line, 0, w, 16);
            word(g_line, 1, v, 12);
            if (argc && !has_word(w, argv[0]) && ((i = item(w)) < 0 || !item_read(i) || !has_word(g_p.desc, argv[0])))
                continue;
            if (!page_lines(1))
                return 0;
            printf("%s %s\n", w, v);
        }
        return 0;
    }
    if (no_index())
        return 1;
    Lines f("");
    walk_start();
    while (walk(&f)) {
        if (in ? !in_list(g_p.groups, in) : argc && !has_word(g_p.name, argv[0]) && !has_word(g_p.desc, argv[0]))
            continue;
        any = 1;
        len = strlen(g_p.desc) + 2;     // (a description longer than a line takes two)
        if (!page_lines(1 + (len + g_cols - 1) / g_cols))
            return 0;
        printf("%s %s%s", g_p.name, g_p.ver, g_kname[g_p.kinds & 3]);
        if (installed(g_p.name, v))
            printf(strcmp(v, g_p.ver) ? " [installed: %s]" : " [installed]", v);
        printf("\n  %s\n", g_p.desc);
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
    items_load(0);
    for (int g = 0; g < g_ng; g++) {
        int n = 0, in = 0;
        for (int i = 0; i < g_nit; i++)
            if (here(i, g)) {
                n++;
                if (g_fl[i] & F_ST)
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

int about(int i)                        // everything about package i
{
    char v[12];
    item_read(i);
    printf("Package: %s\nVersion: %s\n", g_p.name, g_p.ver);
    printf("Installed: %s\n", installed(g_p.name, v) ? v : "no");
    printf("Needs: %s\nMachine: %s\nSize: ", g_p.needs[0] ? g_p.needs : "-", g_p.req[0] ? g_p.req : "-");
    put_k(g_p.size);
    printf(" to fetch, ");
    put_k(g_p.inst);
    printf(" installed\n");
    put_programs(i);
    printf("Groups: %s\n", g_p.groups[0] ? g_p.groups : "-");
    printf("Source: %s\nDescription: %s\n", g_src[g_pt[i] >> 6], g_p.desc);
    return 0;
}

int cmd_show(const char *name)
{
    int i;
    if (no_index())
        return 1;
    items_load(0);
    i = item(name);
    if (i < 0 || g_pt[i] == ONLYHERE) {
        printf("cpk: no package %s\n", name);
        return 1;
    }
    return about(i);
}

// item i and what it needs to the list of what is to be installed: 0, or 1: it cannot be
int plan(int i, int asked, int depth)
{
    int k, n;
    char w[16];
    if (g_fl[i] & F_TMP)                // (it is there)
        return 0;
    if (g_fl[i] & F_HERE) {
        if (asked) {                    // (what is installed is enough, also when no source has it)
            installed(head(i), w);
            printf("%s is already the newest version (%s)\n", head(i), w);
        }
        return 0;
    }
    if (depth > 8) {
        printf("cpk: %s needs itself\n", head(i));
        return 1;
    }
    if (g_fl[i] & F_NO && item_read(i)) {
        k = lacks();
        if (k && k < L_MEM) {
            printf("cpk: it needs %s\ncpk: %s cannot be installed here\n", g_lack[k], g_p.name);
            return 1;
        }
        if (k == L_MEM)                 // (it can be put there, and says itself what it lacks)
            printf("cpk: %s is for %dK of RAM: this machine has %dK\n", g_p.name, g_p.mem, g_kram);
    }
    for (k = 0; k < g_nnd; k++) {
        if (g_nd[k][0] != i)
            continue;
        n = g_nd[k][1];
        if (n == AWAY) {
            need_name(k, w);
            printf("cpk: no package %s\n", w);
            return 1;
        }
        if (plan(n, 0, depth + 1))
            return 1;
    }
    g_list[g_ntodo++] = i;
    g_fl[i] |= F_TMP;
    return 0;
}

int plan_group(int g)                   // all of it that can be on this machine
{
    int i, was = g_ntodo, out = 0;
    for (i = 0; i < g_nit; i++)
        if (here(i, g))
            if ((g_fl[i] & (F_NO | F_ST)) == F_NO)
                printf(out++ ? " %s" : "Left out, not for this machine: %s", head(i));
            else if (plan(i, 0, 0))
                return 1;
    if (out)
        printf("\n");
    if (g_ntodo == was)
        printf("Of %s nothing is left to install.\n", g_gname[g]);
    return 0;
}

#define NFILE 40                        // the files a package may hold
#define NLET 1000                       // and the letters of their names (tools/mkrepo.py stops at both)

int ctl_next(const char *ctl, int k)    // where the line after the one at k begins
{
    const char *e = strchr(ctl + k, 10);
    return e ? e - ctl + 1 : k + strlen(ctl + k);
}

int unpack(Reader *r)                   // the files of the package, g_p, into place: 0, or says why not and 1
{
    const char *p1;
    int nfile = 0, c, i, k, out, bad = 0, conf, nlet = 0;
    unsigned mode, size, n;
    char crc[10], path[64], tmp[66], lst[48], buf[128];
    char *names[NFILE], ctl[400], letters[NLET];
    crc_start();
    if (r->get(buf, 6) != 6 || memcmp(buf, "LPK\1", 4)) {
        printf("cpk: %s: not a package\n", g_p.name);
        return 1;
    }
    n = (buf[4] & 255) | (buf[5] & 255) << 8;
    if (n >= 400) {
        printf("cpk: %s: not a package\n", g_p.name);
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
        k = strlen(path) + 1;
        if (nfile < NFILE && k <= 40 && nlet + k <= NLET) {
            names[nfile++] = strcpy(letters + nlet, path);
            nlet += k;
            chmod(tmp, mode & 07777);
        } else {
            printf("cpk: %s: too many files, or a path of 40 characters\n", g_p.name);
            unlink(tmp);
            bad = 1;
        }
        if (bad)
            break;
    }
    crc_text(crc);
    if (!bad && (r->bad || r->count() != g_p.size)) {
        printf("cpk: %s: the package is shorter than INDEX says\n", g_p.name);
        bad = 1;
    }
    if (!bad && strcmp(crc, g_p.crc)) {
        printf("cpk: %s: the package is damaged (CRC %s, INDEX says %s)\n", g_p.name, crc, g_p.crc);
        bad = 1;
    }
    if (bad) {
        for (i = 0; i < nfile; i++) {
            tilde(tmp, names[i]);
            unlink(tmp);
        }
        return 1;
    }
    list_path(g_p.name, lst);            // the files of a version before that this one has not: away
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
                    printf("cpk: %s: \"%s\" failed\n", g_p.name, g_line + 2);
            }
        }
    }
    if (out >= 0)
        close(out);
    strcpy(g_line, g_p.name);
    strcat(g_line, " ");
    strcat(g_line, g_p.ver);
    if (g_p.needs[0]) {
        strcat(g_line, " ");
        strcat(g_line, g_p.needs);
    }
    return 0;
}

int install_one(int i)                  // (its block in g_p, which nothing here reads another into)
{
    int k, bad;
    char piece[40], what[40], path[80], url[120];
    if (!item_read(i))
        return 1;
    strcpy(what, g_p.name);
    strcat(what, " ");
    strcat(what, g_p.ver);
    Reader r(g_p.size);
    const char *src = g_src[g_pt[i] >> 6];
    if (is_http(src)) {                 // fetched into the cache first, all of it
        cache_dir();
        for (k = 0; word(g_p.files, k, piece, 40); k++) {
            path2(url, src, piece);
            strcpy(path, g_cache);
            strcat(path, "/dl0.lpk");
            path[strlen(g_cache) + 3] = '0' + k;
            pg_get(url, what);
            if (word(g_p.files, 1, path + 60, 8)) {     // (in pieces: which)
                printf(" (%d/", k + 1);
                for (bad = k; word(g_p.files, bad, path + 60, 8); bad++)
                    ;
                printf("%d)", bad);
            }
            strcpy(path, g_cache);
            strcat(path, "/dl0.lpk");
            path[strlen(g_cache) + 3] = '0' + k;
            if (fetch(url, path, g_p.name) < 0) {
                while (!strcmp(g_cache, "/tmp") && k--) {      // (what came already: not kept in RAM)
                    path[7] = '0' + k;
                    unlink(path);
                }
                return 1;
            }
            r.add(path);
        }
    } else
        for (k = 0; word(g_p.files, k, piece, 40); k++) {
            path2(path, src, piece);
            r.add(path);
        }
    printf("Unpacking %s ...\n", what);
    g_up_name = g_p.name;
    bad = unpack(&r);
    pl_clear();
    if (!strcmp(g_cache, "/tmp") && is_http(src))
        for (k = 0; word(g_p.files, k, piece, 40); k++) {       // (in RAM: not kept)
            strcpy(path, "/tmp/dl0.lpk");
            path[7] = '0' + k;
            unlink(path);
        }
    if (!bad) {
        status_set(g_p.name, g_line);   // (the line that unpack has left there)
        printf("%s %s is installed\n", g_p.name, g_p.ver);
        g_fl[i] = (g_fl[i] & ~F_ST) | F_HERE;
    }
    return bad;
}

int install_todo()                      // what g_list has: 0, 1 when something went wrong
{
    long fetch_sz = 0, inst_sz = 0;
    int k, col = 14, n;
    g_pg_total = g_pg_done = g_pg_jif = 0;      // (the menu may come here again)
    g_pg_t0 = -1;
    g_pg_n = 0;
    printf("%d to install:", g_ntodo);
    for (k = 0; k < g_ntodo; k++) {
        item_read(g_list[k]);
        n = strlen(g_p.name) + strlen(g_p.ver) + 2;
        if (col + n > 78) {
            printf("\n ");
            col = 1;
        }
        col += n;
        printf(" %s %s", g_p.name, g_p.ver);
        fetch_sz += g_p.size;
        inst_sz += g_p.inst;
        if (is_http(g_src[g_pt[g_list[k]] >> 6]))
            g_pg_total += g_p.size;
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
        if (install_one(g_list[k]))
            return 1;
    pg_fetched();
    return 0;
}

int cmd_install(int argc, char **argv, int upgrade)
{
    int k, i, g;
    if (need_root() || no_index())
        return 1;
    items_load(0);
    todo_none();
    if (upgrade) {
        for (i = 0; i < g_nit; i++)
            if (g_fl[i] & F_OLD && plan(i, 0, 0))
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

// the names of what is to be removed: copies, since each package that goes changes what is installed
enum { NGO = 120, NGOL = 1100 };
struct Going {
    int n, at;
    const char *name[NGO];
    char letters[NGOL];
};

int going(Going *g, const char *name)   // one more, if it is not among them: 0 when there is no room
{
    for (int k = 0; k < g->n; k++)
        if (!strcmp(g->name[k], name))
            return 1;
    if (g->n == NGO || g->at > NGOL - 16) {
        printf("cpk: too many at once\n");
        return 0;
    }
    g->name[g->n++] = strcpy(g->letters + g->at, name);
    g->at += strlen(name) + 1;
    return 1;
}

int remove_all(int argc, const char **argv);

int cmd_remove(int argc, char **argv)   // the names of the command line, groups among them
{
    int k, i, g;
    Going go;
    if (need_root())
        return 1;
    go.n = go.at = 0;
    for (k = 0; k < argc; k++) {
        if (argv[k][0] != '@' && installed(argv[k], 0)) {
            going(&go, argv[k]);
            continue;
        }
        if (!g_nit)
            items_load(0);
        g = group_arg(argv[k]);
        if (g == -1)
            printf("cpk: %s is not installed\n", argv[k]);
        if (g < 0)
            return 1;
        for (i = 0; i < g_nit; i++)
            if (here(i, g) && g_fl[i] & F_ST && !going(&go, head(i)))
                return 1;
    }
    if (!go.n) {
        printf("Nothing of it is installed.\n");
        return 0;
    }
    return remove_all(go.n, go.name);
}

int remove_all(int argc, const char **argv)     // these, which are installed
{
    int k, i, bad = 0;
    char w[16], lst[48], buf[128];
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
enum { C_IN = NGROUP + 1, C_PLUS = 2 * C_IN, C_MINUS = 3 * C_IN };
int g_cn[4 * C_IN];                     // of each group: packages for this machine; then installed ones,
                                        // those to install, those to remove
char g_row[150];                        // a row of the screen on its way there
int g_rn;

void r_s(const char *s)
{
    while (*s && g_rn < 149)
        g_row[g_rn++] = *s++;
}

void r_n(long v) { r_s(digits(v)); }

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
    int i, g, f, *c;
    unsigned m;
    memset(g_cn, 0, sizeof(g_cn));
    for (i = 0; i < g_nit; i++) {
        f = g_fl[i];
        if ((f & (F_NO | F_ST)) == F_NO)
            continue;
        for (g = 0, m = g_grp[i]; g <= g_ng; g++, m >>= 1)
            if (m & 1 || g == g_ng) {
                c = g_cn + g;
                c[0]++;
                if (f & F_ST)
                    c[C_IN]++;
                if (f & F_ADD)
                    c[C_PLUS]++;
                if (f & F_DEL)
                    c[C_MINUS]++;
            }
    }
}

void draw_sum()                         // what is chosen, in all
{
    int i, k, n = 0, all = 0, more;
    long rd = 0, disk = 0;
    for (i = 0; i < g_nit; i++) {
        g_fl[i] &= ~F_TMP;
        if (g_fl[i] & F_ADD) {
            n++;
            g_fl[i] |= F_TMP;
        }
    }
    do {                                // and what they need, and what that needs
        more = 0;
        for (k = 0; k < g_nnd; k++) {
            i = g_nd[k][1];
            if (g_fl[g_nd[k][0]] & F_TMP && i != AWAY && !(g_fl[i] & (F_TMP | F_HERE))) {
                g_fl[i] |= F_TMP;
                more = 1;
            }
        }
    } while (more);
    for (i = 0; i < g_nit; i++)
        if (g_fl[i] & F_TMP) {
            all++;
            rd += g_szk[i];
            disk += g_ink[i];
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
        r_n(rd);
        r_s("K to read, ");
        r_n(disk);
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

void row_lack(int i)                    // what it is that this machine has not
{
    int k;
    char w[16];
    r_s("needs ");
    item_read(i);
    k = lacks();
    if (k) {
        r_s(g_lack[k]);
        return;
    }
    for (k = 0; k < g_nnd; k++)
        if (g_nd[k][0] == i && cannot(g_nd[k][1])) {
            need_name(k, w);
            r_s(w);
            return;
        }
}

void row_desc(char *d)                  // a description, cut behind a word where the row ends
{
    int k = strlen(d), n = g_cols - 1 - (g_rn - g_r0);
    if (k > n && n > 12) {
        for (k = n - 3; k > n - 14 && d[k] != ' '; k--)
            ;
        d[k] = 0;
        r_s(d);
        d = "...";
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
        int i = g_list[k], f = g_fl[i], no = (f & (F_NO | F_ST)) == F_NO;
        m = f & F_ADD ? '+' : f & F_DEL ? '-' : f & F_HERE ? '*' : f & F_OLD ? 'o' : ' ';
        r_s(no ? "  " : " [");
        g_row[g_rn++] = m;
        r_s(no ? "  " : "] ");
        r_s(head(i));
        r_to(19);
        r_s(g_hver);
        r_to(26);
        if (no)
            row_lack(i);
        else if (g_pt[i] == ONLYHERE)
            r_s("(in no list of packages)");
        else {
            row_desc(g_hdesc);
            g_hi = -1;                  // (it may have been cut)
        }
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
        if (here(i, g))
            g_list[g_lines++] = i;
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
    if (k < g_top || k >= g_top + g_high) {     // half a screen on; no more than a whole one, or F would
        was = g_top;                            // pass over packages that were never on the screen
        g_top = k < was ? k - g_high / 2 : k - g_high + 1 + g_high / 2;
        if (g_top > was + g_high)
            g_top = was + g_high;
        if (g_top < was - g_high)
            g_top = was - g_high;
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

int kept(int i)                         // the packages that a whole group's R leaves alone
{
    return !strcmp(head(i), "cpk") || !strcmp(head(i), "base");
}

int wrong(int i, const char *why)
{
    say(head(i), why);
    return 0;
}

int choose(int remove)                  // SPACE and R, on the line chosen: 0 when they do not go for it
{
    int i, f, on = 0, m = remove ? F_DEL : F_ADD;
    if (g_in >= 0) {                    // a package
        i = g_list[g_at];
        f = g_fl[i];
        if (remove) {
            if (!(f & (F_ST | F_ADD | F_DEL)))
                return wrong(i, " is not installed");
            m = f & F_ST ? (f & F_DEL) ^ F_DEL : 0;
        } else if (f & (F_ADD | F_DEL))
            m = 0;
        else if (f & F_HERE)
            return wrong(i, " is installed already (R: to remove it)");
        else if (f & F_NO)
            return wrong(i, " is not for this machine");
        g_fl[i] = (f & ~(F_ADD | F_DEL)) | m;
    } else {                            // a group: all of it, or if all of it is, none
        for (int pass = 0; pass < 2; pass++)
            for (i = 0; i < g_nit; i++) {
                if (!here(i, g_at))
                    continue;
                f = g_fl[i];
                int can = remove ? f & F_ST && !kept(i) : !(f & (F_HERE | F_NO));
                if (pass)
                    g_fl[i] = (f & ~(F_ADD | F_DEL)) | (on && can ? m : 0);
                else if (can && !(f & m))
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

int remove_marked()                     // (by itself: its names are not on the stack while go installs)
{
    Going go;
    go.n = go.at = 0;
    for (int i = 0; i < g_nit; i++)
        if (g_fl[i] & F_DEL && !going(&go, head(i)))
            return 1;
    return go.n ? remove_all(go.n, go.name) : 0;
}

void go()                               // G: what is chosen
{
    int i, bad;
    plain();
    bad = remove_marked();
    todo_none();                        // (from here on g_list is not the group's: menu opens it again)
    for (i = 0; i < g_nit && !bad; i++)
        if (g_fl[i] & F_ADD)
            bad = plan(i, 0, 0);
    if (g_ntodo && !bad)
        install_todo();
    again();
}

void menu_load()
{
    printf("Reading the lists of packages ...\n");
    items_load(0);
    counts();
    g_changed = 0;
}

int menu()
{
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
                i = g_list[g_at];
                if (g_pt[i] == ONLYHERE)
                    printf("%s %s, in no list of packages\n", head(i), g_hver);
                else
                    about(i);
                again();
                draw_all();
            }
        } else if (k == 'u') {
            for (i = k = 0; i < g_nit; i++)
                if (g_fl[i] & F_OLD) {
                    g_fl[i] = (g_fl[i] & ~F_DEL) | F_ADD;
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
            }
            k = g_in;                   // (the group's packages may be others now)
            i = g_at;
            if (k >= 0) {
                open_group(k);
                g_at = i < g_lines ? i : 0;
                g_top = g_at >= g_high ? g_at - g_high + 1 : 0;
            }
            draw_all();
        }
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

int command(int argc, char **argv)
{
    char *args[16];
    int n = 0, k, len;
    const char *cmd;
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

int main(int argc, char **argv)
{
    int r;
    stackguard();                       // (a stack that grew into the data would wreck the system)
    from_linpk();
    r = command(argc, argv);
    copies_away();
    return r;
}
