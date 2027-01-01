// backup.cpp - the files of the users and of the system into a zip with its date, and back (plan item 246)
//
//      backup [-q]                     makes one: /home, /etc and /root into /mnt/backup/270131a.zip (year month day, a letter)
//      backup -a                       the same, unless there is one of today (for /etc/rc)
//      backup -l                       what there are
//      backup -l NAME [TEXT]           the files in one; with TEXT in their path only
//      backup -r NAME [PATH...]        puts back these files and directories, or all; asks before it writes over one
//      backup -r -y ... | -n ...       writes over them without asking | never
//      backup -d DIR -r ...            not to where they were but under DIR
//
//      tools/lcc.py sdk/utils/backup.cpp -o BACKUP -I build/desk --pages 41
//
// /etc/backup.conf says what, where to and how many are kept: "what /home /etc /root", "to /mnt/backup", "keep 5".
// The files are stored as they are, so any unzip reads them; owner, group and rights stand beside each, as Linux's zip
// writes them. Once it is whole a backup is read again and every file compared with its sum; only then do old ones go.
// A file that is put back is written beside the old one and takes its place when it is whole and right.
#include "out.h"
#ifdef __LINCPC__
#include "../desk/crc.h"
#endif

enum { LONGEST = 118, NAMES = 3500, OLDS = 100, BUF = 1024, KINDS = 0170000, DIR_ = 0040000, FILE_ = 0100000, EXTRA = 15 };
char g_what[80], g_to[48];              // the settings
int g_keep;
char *g_buf, *g_names;
int g_ntop;
char g_path[LONGEST + 20], g_zip[70], g_tmp[70], g_rec[24];
int g_fd = -1, g_dir = -1;              // the zip; the records of its directory, in /tmp while one is made
long g_at;                              // so many bytes of it are written
int g_n, g_bad, g_quiet, g_over;        // g_over: 1 write over what is there, -1 never, 0 ask
char g_h[46];                           // an entry's record
char g_name[LONGEST + 4];               // its name
const char *g_base = "";                // where things are put back

#ifndef __LINCPC__                      // (on the PC: crc.h is in assembler)
unsigned g_crc;
void cr_begin() { g_crc = ~0u; }
void cr_add(const char *p, int n)
{
    for (; n--; p++) {
        g_crc ^= (unsigned char)*p;
        for (int k = 0; k < 8; k++)
            g_crc = g_crc & 1 ? g_crc >> 1 ^ 0xEDB88320 : g_crc >> 1;
    }
}
void cr_end(char *to)
{
    for (int k = 0; k < 4; k++)
        to[k] = ~g_crc >> 8 * k;
}
#endif

void put2(char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

unsigned get2(const char *p) { return (p[0] & 255) | (p[1] & 255) << 8; }

void put4(char *p, long v)
{
    put2(p, v);
    put2(p + 2, v >> 16);
}

long get4(const char *p) { return (long)get2(p) | (long)get2(p + 2) << 16; }

void say(const char *s)
{
    if (!g_quiet)
        o_text(s);
}

void number(long v, int wide)           // v in decimal, its last digit at wide
{
    char t[14];
    int k = 13;
    t[13] = 0;
    do {
        t[--k] = '0' + (int)(v % 10);
        v /= 10;
    } while (v && k);
    while (13 - k < wide && k)
        t[--k] = ' ';
    o_text(t + k);
}

void two(int v)
{
    char t[3];
    t[0] = '0' + v / 10 % 10;
    t[1] = '0' + v % 10;
    t[2] = 0;
    o_text(t);
}

void when(unsigned date, unsigned time)
{
    o_int(1980 + (date >> 9));
    o_text("-");
    two(date >> 5 & 15);
    o_text("-");
    two(date & 31);
    o_text(" ");
    two(time >> 11);
    o_text(":");
    two(time >> 5 & 63);
}

// ---- the settings, the names of the backups ------------------------------------------------------------
int settings()
{
    int fd = open("/etc/backup.conf", O_RDONLY, 0), n = 0;
    char *p, *q;
    strcpy(g_what, "/home /etc /root");
    strcpy(g_to, "/mnt/backup");
    g_keep = 5;
#ifndef __LINCPC__
    fd = open(getenv("BACKUP_CONF"), O_RDONLY, 0);
#endif
    if (fd < 0)
        return 0;
    n = read(fd, g_buf, BUF - 1);
    close(fd);
    g_buf[n > 0 ? n : 0] = 0;
    for (p = g_buf; *p; p = q) {
        for (q = p; *q && *q != '\n'; q++)
            ;
        if (*q)
            *q++ = 0;
        if (!memcmp(p, "what ", 5) && strlen(p) < 85)
            strcpy(g_what, p + 5);
        else if (!memcmp(p, "to ", 3) && strlen(p) < 50)
            strcpy(g_to, p + 3);
        else if (!memcmp(p, "keep ", 5))
            g_keep = atoi(p + 5);
        else if (*p && *p != '#') {
            complain("backup", "/etc/backup.conf", p);
            return -1;
        }
    }
    n = strlen(g_to);
    while (n > 1 && g_to[n - 1] == '/')
        g_to[--n] = 0;
    return 0;
}

int ours(const char *s)                 // 270131a.zip: is it a backup's name?
{
    int k;
    for (k = 0; k < 6; k++)
        if (s[k] < '0' || s[k] > '9')
            return 0;
    return s[6] >= 'a' && s[6] <= 'z' && !strcmp(s + 7, ".zip");
}

char g_old[OLDS][8];                    // their names without .zip, in their order
int g_nold;

void olds()
{
    int fd = opendir(g_to), k;
    char name[20];
    g_nold = 0;
    while (fd >= 0 && readdir(fd, name) > 0) {
        for (k = 0; name[k]; k++)       // (a card may show its names in capitals)
            if (name[k] >= 'A' && name[k] <= 'Z')
                name[k] += 32;
        if (!ours(name) || g_nold == OLDS)
            continue;
        name[7] = 0;
        for (k = g_nold++; k && strcmp(g_old[k - 1], name) > 0; k--)
            strcpy(g_old[k], g_old[k - 1]);
        strcpy(g_old[k], name);
    }
    if (fd >= 0)
        close(fd);
}

void zip_of(const char *name)           // the path of that backup into g_zip
{
    strcpy(g_zip, g_to);
    strcat(g_zip, "/");
    strcat(g_zip, name);
    strcat(g_zip, ".zip");
}

// ---- making one -----------------------------------------------------------------------------------------
void die(const char *what)
{
    complain("backup", what, 0);
    if (g_fd >= 0)
        close(g_fd);
    if (g_dir >= 0)
        close(g_dir);
    if (g_tmp[0])
        unlink(g_tmp);
    if (g_rec[0])
        unlink(g_rec);
    exit(1);
}

void out(const char *p, int n)
{
    if (write(g_fd, p, n) != n)
        die(g_tmp);
    g_at += n;
}

void add(struct stat *st, int dir)      // g_path: a file, or a directory by itself
{
    int fd = -1, n, nl;
    long at = g_at, size = 0;
    char x[EXTRA];
    if (!dir && (fd = open(g_path, O_RDONLY, 0)) < 0) {
        complain("backup", g_path, 0);
        g_bad++;
        return;
    }
    strcpy(g_name, g_path + 1);         // (without the / in front, as zips have it)
    if (dir)
        strcat(g_name, "/");
    nl = strlen(g_name);
    memset(g_h, 0, 46);
    memcpy(g_h, "PK\3\4", 4);
    g_h[4] = 10;
    put2(g_h + 10, st->st_time);
    put2(g_h + 12, st->st_date);
    put2(g_h + 26, nl);
    put2(g_h + 28, EXTRA);
    memset(x, 0, EXTRA);                // (Info-ZIP's "ux": whose it is)
    memcpy(x, "ux\13\0\1\4", 6);
    put2(x + 6, st->st_uid);
    x[10] = 4;
    put2(x + 11, st->st_gid);
    out(g_h, 30);
    out(g_name, nl);
    out(x, EXTRA);
    cr_begin();
    while (!dir && (n = read(fd, g_buf, BUF)) > 0) {
        cr_add(g_buf, n);
        out(g_buf, n);
        size += n;
    }
    if (fd >= 0)
        close(fd);
    cr_end(g_h + 14);
    put4(g_h + 18, size);
    put4(g_h + 22, size);
    if (size && (lseekl(g_fd, at + 14) < 0 || write(g_fd, g_h + 14, 12) != 12 || lseekl(g_fd, g_at) < 0))
        die(g_tmp);
    memmove(g_h + 6, g_h + 4, 26);      // its record in the directory
    memcpy(g_h, "PK\1\2\24\3", 6);      // (made on a Unix: its rights are below)
    memset(g_h + 32, 0, 14);
    g_h[38] = dir ? 16 : 0;
    put2(g_h + 40, (dir ? DIR_ : FILE_) | (st->st_mode & 07777));
    put4(g_h + 42, at);
    if (write(g_dir, g_h, 46) != 46 || write(g_dir, g_name, nl) != nl || write(g_dir, x, EXTRA) != EXTRA)
        die(g_rec);
    g_n++;
}

void walk()                             // g_path: a file, or a directory with all that is in it
{
    struct stat st;
    char name[20];
    int from = g_ntop, n, fd, k, at, end;
    if (stat(g_path, &st) < 0) {
        complain("backup", g_path, 0);
        g_bad++;
        return;
    }
    if ((st.st_mode & KINDS) == FILE_)
        add(&st, 0);
    if ((st.st_mode & KINDS) != DIR_ || !strcmp(g_path, g_to))
        return;
    add(&st, 1);
    fd = opendir(g_path);
    if (fd < 0) {
        complain("backup", g_path, 0);
        g_bad++;
        return;
    }
    while (readdir(fd, name) > 0) {     // (all its names first: nothing stays open while it goes down)
        k = strlen(name) + 1;
        if (!strcmp(name, ".") || !strcmp(name, "..") || !memcmp(name, ".trash", 6))
            continue;
        if (g_ntop + k > NAMES) {
            complain("backup", g_path, "too many names: not all of them are in it");
            g_bad++;
            break;
        }
        memcpy(g_names + g_ntop, name, k);
        g_ntop += k;
    }
    close(fd);
    n = strlen(g_path);
    end = g_ntop;
    for (at = from; at < end; at += strlen(g_names + at) + 1) {
        if (n + 1 + (int)strlen(g_names + at) > LONGEST - 2) {
            complain("backup", g_path, "the paths in it are too long");
            g_bad++;
            break;
        }
        g_path[n] = '/';
        strcpy(g_path + n + 1, g_names + at);
        walk();
        g_path[n] = 0;
    }
    g_ntop = from;
}

// ---- reading one ------------------------------------------------------------------------------------------
int g_total;                            // its entries
long g_next, g_here;                    // the next record of the directory; where the data of this entry begin
long g_size;
unsigned g_mode, g_uid, g_gid;

int first()                             // the zip g_zip open, before its first entry: -1, said, if it is none
{
    long end;
    struct stat st;
    g_fd = open(g_zip, O_RDONLY, 0);
    if (g_fd < 0 || stat(g_zip, &st) < 0) {
        complain("backup", g_zip, 0);
        return -1;
    }
    end = ((long)st.st_sizehi << 16 | st.st_size) - 22;     // (no comment behind it: they are ours)
    if (end < 0 || lseekl(g_fd, end) < 0 || read(g_fd, g_buf, 22) != 22 || memcmp(g_buf, "PK\5\6", 4)) {
        complain("backup", g_zip, "not whole, or no backup");
        close(g_fd);
        g_fd = -1;
        return -1;
    }
    g_total = get2(g_buf + 10);
    g_next = get4(g_buf + 16);
    return 0;
}

int entry()                             // the next one: g_name and what belongs to it; 0: none, -1: damaged
{
    char x[40];
    int n, k, m;
    if (!g_total)
        return 0;
    if (lseekl(g_fd, g_next) < 0 || read(g_fd, g_h, 46) != 46 || memcmp(g_h, "PK\1\2", 4) || get2(g_h + 10))
        return -1;
    n = get2(g_h + 28);
    m = get2(g_h + 30);
    if (n < 1 || n > LONGEST || read(g_fd, g_name, n) != n)
        return -1;
    g_name[n] = 0;
    k = m < 0 || m > 40 ? 40 : m;
    if (k && read(g_fd, x, k) != k)
        return -1;
    g_uid = g_gid = 0;
    if (k >= EXTRA && !memcmp(x, "ux", 2)) {
        g_uid = get2(x + 6);
        g_gid = get2(x + 11);
    }
    g_mode = get2(g_h + 40);
    g_size = get4(g_h + 24);
    g_here = get4(g_h + 42) + 30 + n + (m ? EXTRA : 0);
    g_next += 46 + n + m + get2(g_h + 32);
    g_total--;
    return 1;
}

int copy(int to)                        // this entry's bytes to a file (-1: nowhere), 1 if their sum is right; -1: not written
{
    long left = g_size;
    int n, k;
    char c[4];
    if (lseekl(g_fd, g_here) < 0)
        return 0;
    cr_begin();
    while (left) {
        k = left < BUF ? (int)left : BUF;
        n = read(g_fd, g_buf, k);
        if (n != k)
            return 0;
        cr_add(g_buf, n);
        if (to >= 0 && write(to, g_buf, n) != n)
            return -1;
        left -= n;
    }
    cr_end(c);
    return !memcmp(c, g_h + 16, 4);
}

int make(int today)                     // a backup
{
    struct lc_time t;
    char name[12], *p, *q;
    int k, r, files;
    long bytes = 0;
    gettime(&t);
    name[0] = '0' + t.year / 10 % 10;
    name[1] = '0' + t.year % 10;
    name[2] = '0' + t.month / 10;
    name[3] = '0' + t.month % 10;
    name[4] = '0' + t.day / 10;
    name[5] = '0' + t.day % 10;
    name[6] = 'a';
    name[7] = 0;
    if (mkdir(g_to, 0700) == 0)
        chmod(g_to, 0700);              // (a card keeps the rights that chmod gives: /etc/shadow is in them)
    olds();
    for (k = 0; k < g_nold; k++)
        if (!memcmp(g_old[k], name, 6)) {
            if (today)
                return 0;
            name[6] = g_old[k][6] + 1;
        }
    if (name[6] > 'z') {
        complain("backup", g_to, "26 of today are there");
        return 1;
    }
    strcpy(g_tmp, g_to);                // (one that is cut short has no backup's name)
    strcat(g_tmp, "/new.tmp");
    strcpy(g_rec, "/tmp/.bk");
    itoa(getpid(), g_rec + 8);
    g_fd = open(g_tmp, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_fd < 0)
        die(g_tmp);
    g_dir = open(g_rec, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_dir < 0)
        die(g_rec);
    for (p = g_what; *p; p = q) {
        while (*p == ' ')
            p++;
        for (q = p; *q && *q != ' '; q++)
            ;
        k = q - p;
        while (k > 1 && p[k - 1] == '/')
            k--;
        if (*p != '/' || k < 2 || k > 60)
            continue;
        memcpy(g_path, p, k);
        g_path[k] = 0;
        say(g_path);
        say(" ...\n");
        o_flush();
        walk();
    }
    bytes = g_at;
    lseekl(g_dir, 0);                   // the directory behind the files
    while ((k = read(g_dir, g_buf, BUF)) > 0)
        out(g_buf, k);
    memset(g_h, 0, 22);
    memcpy(g_h, "PK\5\6", 4);
    put2(g_h + 8, g_n);
    put2(g_h + 10, g_n);
    put4(g_h + 12, g_at - bytes);
    put4(g_h + 16, bytes);
    out(g_h, 22);
    close(g_dir);
    g_dir = -1;
    unlink(g_rec);
    g_rec[0] = 0;
    k = close(g_fd);
    g_fd = -1;
    if (k < 0)
        die(g_tmp);
    say("Reading it back ...\n");
    o_flush();
    strcpy(g_zip, g_tmp);
    files = g_n;
    r = first();
    while (!r && (k = entry()) > 0)
        if (copy(-1) != 1)
            k = r = -1;
    if (r || k < 0) {
        complain("backup", g_tmp, "what was written is not what was read: the card?");
        unlink(g_tmp);
        return 1;
    }
    close(g_fd);
    g_fd = -1;
    zip_of(name);
    if (rename(g_tmp, g_zip) < 0)
        die(g_zip);
    chmod(g_zip, 0600);
    g_tmp[0] = 0;
    olds();
    for (k = 0; g_keep > 0 && k < g_nold - g_keep; k++) {
        zip_of(g_old[k]);
        unlink(g_zip);
    }
    if (!g_quiet) {
        zip_of(name);
        o_text(g_zip);
        o_text(": ");
        o_int(files);
        o_text(" files and directories, ");
        number((g_at + 1023) >> 10, 0);
        o_text("K\n");
    }
    return g_bad != 0;
}

// ---- lists, and back --------------------------------------------------------------------------------------
int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int has(const char *s, const char *what)        // is what in s, capitals or not?
{
    int k;
    for (; *s; s++) {
        for (k = 0; what[k] && low(what[k]) == low(s[k]); k++)
            ;
        if (!what[k])
            return 1;
    }
    return !*what;
}

int which(const char *name)             // the backup of that name (with .zip or its path too) open; -1
{
    char t[12];
    const char *b = name, *p;
    int k;
    for (p = name; *p; p++)
        if (*p == '/')
            b = p + 1;
    for (k = 0; b[k] && b[k] != '.' && k < 11; k++)
        t[k] = low(b[k]);
    t[k] = 0;
    if (b != name && strlen(name) < 70)
        strcpy(g_zip, name);
    else
        zip_of(t);
    return first();
}

int list(const char *name, const char *text)
{
    struct stat st;
    int k, r;
    if (!name) {
        olds();
        for (k = 0; k < g_nold && !o_bad; k++) {
            zip_of(g_old[k]);
            if (stat(g_zip, &st) < 0 || first() < 0)
                continue;
            close(g_fd);
            o_text(g_old[k]);
            o_text("  ");
            when(st.st_date, st.st_time);
            number(g_total, 6);
            o_text(" files ");
            number(((long)st.st_sizehi << 6) + (st.st_size >> 10) + 1, 6);
            o_text("K\n");
        }
        if (!g_nold) {
            o_text("No backups in ");
            o_text(g_to);
            o_text("\n");
        }
        return 0;
    }
    if (which(name) < 0)
        return 1;
    while ((r = entry()) > 0 && !o_bad)
        if (!text || has(g_name, text)) {
            number(g_size, 8);
            o_text("  ");
            when(get2(g_h + 14), get2(g_h + 12));
            o_text("  /");
            o_text(g_name);
            o_text("\n");
        }
    close(g_fd);
    if (r < 0)
        complain("backup", g_zip, "damaged");
    return r < 0;
}

int wanted(char **names, int n)         // g_name is one of them, or in one
{
    int k, l;
    const char *p;
    if (!n)
        return 1;
    for (k = 0; k < n; k++) {
        for (p = names[k]; *p == '/'; p++)
            ;
        l = strlen(p);
        while (l && p[l - 1] == '/')
            l--;
        if (!l || (!memcmp(g_name, p, l) && (!g_name[l] || g_name[l] == '/')))
            return 1;
    }
    return 0;
}

int ask(const char *path)               // write over it?
{
    char c[40];
    int n;
    if (g_over)
        return g_over > 0;
    o_text(path);
    o_text(" is there. Write over it? (y, n, a: all) ");
    o_flush();
    n = read(0, c, 40);
    if (n <= 0) {
        g_over = -1;
        o_text("\n");
        return 0;
    }
    if (low(c[0]) == 'a')
        g_over = 1;
    return low(c[0]) == 'y' || low(c[0]) == 'a';
}

int owned(const char *path)             // its owner and its rights as they were
{
    if (getuid() == 0 && chown(path, g_uid, g_gid) < 0)
        return -1;
    return chmod(path, g_mode & 07777);
}

void parents(char *path)                // the directories above it, those that are not there
{
    struct stat st;
    char *p;
    for (p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            if (stat(path, &st) < 0)
                mkdir(path, 0755);
            *p = '/';
        }
}

int back(char **names, int n)           // the entries that are wanted, to where they were
{
    struct stat st;
    char path[LONGEST + 60], tmp[LONGEST + 60], *p;
    int r, k, fd, there, did = 0, left = 0, seen = 0;
    while ((r = entry()) > 0) {
        if (!wanted(names, n))
            continue;
        seen++;
        for (p = g_name; *p; p++)       // (no way out of where it goes)
            if (p[0] == '.' && p[1] == '.' && (p == g_name || p[-1] == '/') && (p[2] == '/' || !p[2]))
                break;
        if (*p || g_name[0] == '/')
            continue;
        strcpy(path, g_base);
        strcat(path, "/");
        strcat(path, g_name);
        k = strlen(path);
        there = stat(path, &st) == 0;
        if (path[k - 1] == '/') {
            path[k - 1] = 0;
            there = stat(path, &st) == 0;
            if (!there) {
                parents(path);
                if (mkdir(path, 0755) < 0 || owned(path) < 0) {
                    complain("backup", path, 0);
                    g_bad++;
                }
            }
            continue;
        }
        if (there && ((st.st_mode & KINDS) != FILE_ || !ask(path))) {
            left++;
            continue;
        }
        parents(path);
        strcpy(tmp, path);
        for (p = tmp + strlen(tmp); p[-1] != '/'; p--)
            ;
        strcpy(p, "~backup");
        fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        k = fd < 0 ? -1 : copy(fd);
        if (fd >= 0 && close(fd) < 0)
            k = -1;
        if (k == 1 && (owned(tmp) < 0 || rename(tmp, path) < 0))
            k = -1;
        if (k != 1) {
            complain("backup", path, k ? 0 : "damaged in the backup: not put back");
            unlink(tmp);
            g_bad++;
            continue;
        }
        did++;
        say(path);
        say("\n");
    }
    close(g_fd);
    if (r < 0) {
        complain("backup", g_zip, "damaged");
        return 1;
    }
    if (!seen) {
        complain("backup", n ? names[0] : g_zip, "not in this backup");
        return 1;
    }
    o_int(did);
    o_text(" put back");
    if (left) {
        o_text(", ");
        o_int(left);
        o_text(" left as they are");
    }
    o_text("\n");
    return g_bad != 0;
}

int usage()
{
    o_text("usage: backup [-q | -a]                       make one (/etc/backup.conf)\n"
           "       backup -l [NAME [TEXT]]               what there are, what is in one\n"
           "       backup [-y | -n] [-d DIR] -r NAME [PATH]...   put back\n");
    o_flush();
    return 2;
}

int main(int argc, char **argv)
{
    int i, r, what = 0, today = 0;
    g_buf = (char *)malloc(BUF + 4);
    g_names = (char *)malloc(NAMES);
    if (!g_buf || !g_names) {
        complain("backup", "memory", 0);
        return 1;
    }
    if (settings() < 0)
        return 1;
    for (i = 1; i < argc && argv[i][0] == '-'; i++)
        if (!argv[i][1] || argv[i][2])
            return usage();
        else if (argv[i][1] == 'l' || argv[i][1] == 'r')
            what = argv[i][1];
        else if (argv[i][1] == 'q')
            g_quiet = 1;
        else if (argv[i][1] == 'a')
            g_quiet = today = 1;
        else if (argv[i][1] == 'y')
            g_over = 1;
        else if (argv[i][1] == 'n')
            g_over = -1;
        else if (argv[i][1] == 'd' && i + 1 < argc && strlen(argv[i + 1]) < 50) {
            g_base = argv[++i];
            if (!strcmp(g_base, "/"))
                g_base = "";
        } else
            return usage();
    if (what == 'l')
        r = list(i < argc ? argv[i] : 0, i + 1 < argc ? argv[i + 1] : 0);
    else if (what == 'r' && i < argc)
        r = which(argv[i]) < 0 ? 1 : back(argv + i + 1, argc - i - 1);
    else if (what || i < argc)
        return usage();
    else
        r = make(today);
    o_flush();
    return r;
}
