// catalog.h - the packages that the sources offer, as cpk and Apps (deskapps) go through them
//
// A repository gives its list in parts (plan item 252): INDEX has the first packages, INDEX.2 the
// next ones, and so on (tools/mkrepo.py, pkmanager.md section 3). No program has the list in its
// memory. Of a package it keeps where its block begins, a letter's worth of its name to find it by
// (g_hash), what it is and how it stands here (g_fl): five bytes, and cpk six more and what each
// needs. Name, version and description are read from the list for what is on the screen (head).
//
// Going through a list of 72 packages takes five seconds, so what came of it is kept beside it:
// /var/lib/cpk/CATALOG, the same arrays, which `cpk update` writes and every command reads in a
// moment. It is good as long as each list has the size and the date that it was made from; else,
// and for a disc (no dates) or `cpk -s`, the lists are gone through again.
//
// CATALOG_CPK: with what only cpk wants (groups, sizes, needs, and writing it).

enum { NITEM = 400, NNEED = 300, AWAY = 0x7FFF };
enum { NSRC = 4 };

// g_fl: 1 it is installed, 2 an older one is, 4 and 8 chosen (to install, to remove), 16 the machine
// lacks something for it, 32 programs of the terminal, 64 of the desktop, 128 for a moment's use.
// In CATALOG the first four bits say what it asks of a machine: RAM, an M4 Board, a SYMBiFACE II, more.
enum { F_HERE = 1, F_OLD = 2, F_ST = 3, F_ADD = 4, F_DEL = 8, F_NO = 16, F_KIND = 96, F_TMP = 128 };

const char *g_lib = "/var/lib/cpk";
const char *g_status = "/var/lib/cpk/status";
const char *g_sources = "/etc/cpk/sources";
char g_src[NSRC][72];                   // the sources, each ending in /
int g_nsrc;
int g_only;                             // -s: a source for this command only
int g_copied;                           // a bit a source: its INDEX is read from a copy in /tmp
char g_line[160];

unsigned g_pos[NITEM];                   // where in its part of the list its block begins
char g_pt[NITEM];                       // the source (bits 6, 7) and the part; ONLYHERE: no list has it,
enum { ONLYHERE = 255 };                // and g_pos is where its line in status begins
char g_fl[NITEM], g_hash[NITEM];
int g_nit;
#ifdef CATALOG_CPK
unsigned g_grp[NITEM];                  // a bit a group
char g_szk[NITEM], g_ink[NITEM];        // K to fetch and K of disk space
unsigned g_nd[NNEED][2];                // a package, and one that it needs (AWAY: no source has it)
int g_nnd;
int g_count[NSRC];                      // how many packages each source has
#endif

void strncpy0(char *to, const char *from, int size)     // at most size - 1 characters, and the 0
{
    int n = strlen(from);
    if (n >= size)
        n = size - 1;
    memcpy(to, from, n);
    to[n] = 0;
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

void path2(char *out, const char *dir, const char *name)
{
    strcpy(out, dir);
    if (out[strlen(out) - 1] != '/')
        strcat(out, "/");
    strcat(out, name);
}

// ---- a text file, a line at a time (a CP/M text ends at #1A) ----
class Lines {
    int fd, n, at;
    unsigned end;                       // where in the file the buffer ends
    char buf[128];
public:
    Lines(const char *path) { fd = -1; open2(path); }
    ~Lines() { if (fd >= 0) close(fd); }
    int open2(const char *path);        // another file: 1, 0 when there is none
    int ok() { return fd >= 0; }
    unsigned tell() { return end - n + at; }    // where the next line begins
    int seek(unsigned to);              // 0: a file that cannot (a floppy's)
    int next(char *line, int size);     // 1 and the line without its end, 0 when there is none left
};

int Lines::open2(const char *path)
{
    if (fd >= 0)
        close(fd);
    n = at = 0;
    end = 0;
    fd = open(path, O_RDONLY, 0);
    return fd >= 0;
}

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
int sources_read()                      // /etc/cpk/sources: 0 when there is no such file
{
    char *p;
    int k;
    Lines f(g_sources);
    g_nsrc = 0;
    if (!f.ok())
        return 0;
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
    return 1;
}

// where a part (from 0) of the list of source n is read from: a directory's own; what `update`
// brought of a web source, the first part in /var/lib/cpk (an older cpk looks for it there) and the
// others in /usr/lib/cpk, which is on the SD card where there is one (/etc/rc mounts it, and not
// /mnt): what is in RAM is saved with the system, and read back at each boot; the copy in /tmp of a
// floppy's
void index_path(int n, int part, char *out)
{
    char *p;
    if (g_copied & 1 << n) {
        strcpy(out, "/tmp/cpi");
        itoa(getpid(), out + 8);
        strcat(out, ".0");
        out[strlen(out) - 1] += n;
    } else if (!is_http(g_src[n]))
        path2(out, g_src[n], "INDEX");
    else {
        path2(out, part ? "/usr/lib/cpk" : g_lib, part ? "INDEX0" : "INDEX.0");
        p = out + strlen(out) - 1;
        if (g_only)
            *p = 's';
        else
            *p += n;
    }
    if (part) {
        strcat(out, ".");
        itoa(part + 1, out + strlen(out));
    }
}

int copy_file(const char *from, const char *to)         // 0, or -1 (errno)
{
    int in, out, n;
    char buf[128];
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

void copies_away()
{
    char path[80];
    for (int n = 0; n < g_nsrc; n++)
        if (g_copied & 1 << n) {
            index_path(n, 0, path);
            unlink(path);
        }
    g_copied = 0;
}

void copy_lists()                       // of a floppy, which cannot seek: its INDEX is read from /tmp
{
    char from[80], to[80];
    int n, fd, r;
    copies_away();                      // (it may be another disc by now)
    for (n = 0; n < g_nsrc; n++) {
        if (is_http(g_src[n]))
            continue;
        index_path(n, 0, from);
        fd = open(from, O_RDONLY, 0);
        if (fd < 0)
            continue;
        r = lseek(fd, 1);
        close(fd);
        if (r >= 0)
            continue;
        g_copied |= 1 << n;
        index_path(n, 0, to);
        if (copy_file(from, to) < 0) {
            unlink(to);
            g_copied &= ~(1 << n);
        }
    }
}

// ---- a package, as a block of INDEX ----
struct Pkg {
    unsigned at;                        // where its block begins
    unsigned mem;                       // so many K of RAM or it is of no use (M; 0: any)
    long size;
    long inst;
    char kinds;                         // its programs (B lines): 1 the terminal's, 2 the desktop's
    char kind;                          // the same of the K line, for a list without B lines
    char name[16];
    char ver[12];
    char crc[10];
    char req[24];
    char needs[48];
    char groups[48];                    // the groups it is in (G)
    char files[96];
    char desc[100];
};
Pkg g_p;                                // (one package for all that looks one up: a small stack)

int is_desk(const char *v)              // a B line's program of the desktop: "B name desk": 1, else 0
{
    int n = strlen(v);
    return n > 5 && !strcmp(v + n - 5, " desk");
}

#ifdef CATALOG_CPK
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
#endif

int g_brief;                            // only what cat_build wants of a block

int pkg_next(Lines *f)                  // the next block into g_p: 1, 0 at the end of the file
{
    int any = 0;
    char *v;
    unsigned at;
    memset(&g_p, 0, sizeof(Pkg));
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
        if (g_brief && strchr("VDHF", g_line[0]))
            continue;
        switch (g_line[0]) {
        case 'P': g_p.at = at; strncpy0(g_p.name, v, 16); break;
        case 'B': g_p.kinds |= is_desk(v) + 1; break;
        case 'K': g_p.kind = (*v == 'd') + 1; break;
        case 'V': strncpy0(g_p.ver, v, 12); break;
        case 'D': strncpy0(g_p.desc, v, 100); break;
#ifdef CATALOG_CPK
        case 'N': strncpy0(g_p.needs, v, 48); break;
        case 'Q': strncpy0(g_p.req, v, 24); break;
        case 'S': g_p.size = atol(v); break;
        case 'I': g_p.inst = atol(v); break;
        case 'H': strncpy0(g_p.crc, v, 10); break;
        case 'F': strncpy0(g_p.files, v, 96); break;
        case 'G': strncpy0(g_p.groups, v, 48); break;
        case 'M': g_p.mem = atoi(v); break;
        case 'T': group_title(v); break;
#endif
        }
    }
    return any;
}

// every package of every part of every source: walk_start, then walk until it is 0
int g_wn, g_wp;                         // the source and the part that are being read

void walk_start()
{
    g_wn = 0;
    g_wp = -1;
}

int walk(Lines *f)
{
    char path[80];
    while (g_wn < g_nsrc) {
        if (g_wp >= 0 && pkg_next(f))
            return 1;
        index_path(g_wn, ++g_wp, path);
        if (g_wp > 60 || !f->open2(path)) {
            g_wn++;
            g_wp = -1;
        }
    }
    return 0;
}

// ---- of a package in the list: its name, its version, its description ----
char g_hb[132];                         // the first bytes of its block (the last one asked for)
char *g_hver, *g_hdesc;                 // (the name stands in front)
int g_hi = -1;                          // whose they are
int g_hfd = -1, g_hpt;                  // the file they come from, and what g_pt says of it

void head_close()                       // (the lists are others, or may be)
{
    if (g_hfd >= 0)
        close(g_hfd);
    g_hfd = g_hi = -1;
}

char *head(int i)                       // its name; the next call takes its place
{
    char path[80], *p, *e;
    int n, pt = g_pt[i];
    if (i == g_hi)
        return g_hb + 2;
    if (g_hfd < 0 || g_hpt != pt) {
        head_close();
        g_hpt = pt;
        if (pt == ONLYHERE)
            strcpy(path, g_status);
        else
            index_path(pt >> 6, pt & 63, path);
        g_hfd = open(path, O_RDONLY, 0);
    }
    g_hi = i;
    g_hb[2] = 0;
    p = pt == ONLYHERE ? g_hb + 2 : g_hb;
    n = -1;
    if (g_hfd >= 0 && lseek(g_hfd, g_pos[i]) >= 0)
        n = read(g_hfd, p, 128);
    if (n < 0)
        n = 0;
    p[n] = 0;
    g_hver = g_hdesc = p + n;
    if (pt == ONLYHERE) {               // "name version ..."
        e = strchr(p, 10);
        if (e)
            *e = 0;
        e = strchr(p, ' ');
        if (e) {
            *e = 0;
            g_hver = e + 1;
            e = strchr(g_hver, ' ');
            if (e)
                *e = 0;
        }
        return p;
    }
    for (n = 0; n < 3 && *p; n++) {     // "P name", "V version", "D description", each on its line
        e = strchr(p, 10);
        if (*p == 'V')
            g_hver = p + 2;
        else if (*p == 'D')
            g_hdesc = p + 2;
        if (!e)
            break;
        *e = 0;
        if (e[-1] == 13)
            e[-1] = 0;
        p = e + 1;
    }
    return g_hb + 2;
}

int hash(const char *s)
{
    int h = 0;
    while (*s)
        h += h + *s++;
    return h & 255;
}

int item(const char *name)              // the package of that name, or -1
{
    int h = hash(name), i = 0;
    char *p;
    while (i < g_nit && (p = memchr(g_hash + i, h, g_nit - i))) {
        i = p - g_hash;
        if (!strcmp(head(i), name))
            return i;
        i++;
    }
    return -1;
}

#ifdef CATALOG_CPK
int item_read(int i)                    // its whole block into g_p
{
    char path[80];
    if (g_pt[i] == ONLYHERE)
        return 0;
    index_path(g_pt[i] >> 6, g_pt[i] & 63, path);
    Lines f(path);
    return f.seek(g_pos[i]) && pkg_next(&f);
}
#endif

int item_new(const char *name, int pt, unsigned at)     // -1: no room
{
    if (g_nit == NITEM) {
#ifdef CATALOG_CPK
        printf("cpk: more than %d packages: the rest are left out\n", NITEM);
#endif
        return -1;
    }
    g_hash[g_nit] = hash(name);
    g_pt[g_nit] = pt;
    g_pos[g_nit] = at;
    g_fl[g_nit] = 0;
#ifdef CATALOG_CPK
    g_grp[g_nit] = 0;
    g_szk[g_nit] = g_ink[g_nit] = 0;
#endif
    return g_nit++;
}

// ---- CATALOG ----
unsigned g_key[2];                      // what the lists are: their names, sizes and dates

void key_add(unsigned v)
{
    g_key[0] = g_key[0] * 31 + v;
    g_key[1] = (g_key[1] ^ v) * 57 + 1;
}

int cat_key()                           // 0: one of them has no date
{
    char path[80];
    struct stat st;
    g_key[0] = g_key[1] = 0;
    for (int n = 0; n < g_nsrc; n++) {
        for (char *s = g_src[n]; *s; s++)
            key_add(*s);
        for (int part = 0; index_path(n, part, path), stat(path, &st) >= 0; part++) {
            if (!st.st_date || g_copied & 1 << n)
                return 0;
            key_add(st.st_size);
            key_add(st.st_time);
            key_add(st.st_date);
        }
    }
    return 1;
}

int g_cf, g_cw;                         // the file, and whether it is being written

int col(void *p, int n)
{
    return (g_cw ? write(g_cf, p, n) : read(g_cf, p, n)) == n;
}

int cat_cols()                          // the arrays, as far as they are filled; cpk's own come last
{
    return col(g_pos, 2 * g_nit) && col(g_pt, g_nit) && col(g_fl, g_nit) && col(g_hash, g_nit)
#ifdef CATALOG_CPK
           && col(g_grp, 2 * g_nit) && col(g_szk, g_nit) && col(g_ink, g_nit) && col(g_nd, 4 * g_nnd)
           && col(g_gname, 12 * g_ng) && col(g_gtitle, 44 * g_ng)
#endif
        ;
}

struct CatHead {
    char magic[4];
    unsigned key[2];
    int nit, nnd, ng;
};

int cat_read()                          // 1: the lists are the ones it was made of, and here it is
{
    struct CatHead h;
    int ok;
    g_cf = open("/var/lib/cpk/CATALOG", O_RDONLY, 0);
    if (g_cf < 0)
        return 0;
    g_cw = 0;
    ok = col(&h, sizeof(h)) && !memcmp(h.magic, "CAT1", 4) && h.key[0] == g_key[0] && h.key[1] == g_key[1]
         && h.nit <= NITEM && h.nnd <= NNEED;
    if (ok) {
        g_nit = h.nit;
#ifdef CATALOG_CPK
        g_nnd = h.nnd;
        g_ng = h.ng;
#endif
        ok = cat_cols();
    }
    close(g_cf);
    return ok;
}

#ifdef CATALOG_CPK
void cat_save()                         // (root's; where there is no room, none)
{
    struct CatHead h;
    int ok;
    memcpy(h.magic, "CAT1", 4);
    memcpy(h.key, g_key, 4);
    h.nit = g_nit;
    h.nnd = g_nnd;
    h.ng = g_ng;
    g_cf = open("/var/lib/cpk/CATALOG", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (g_cf < 0)
        return;
    g_cw = 1;
    ok = col(&h, sizeof(h)) && cat_cols();
    close(g_cf);
    if (!ok)
        unlink("/var/lib/cpk/CATALOG");
}
#endif

void cat_build()                        // the lists gone through: the first source that has a package wins
{
    int i, k;
#ifdef CATALOG_CPK
    int end = 0, g;
    unsigned j;
    char w[16];
    char *text = (char *)g_tlo;         // the names of what is needed, each once (in the tables of the
                                        // CRCs, which are made again when one is asked for)
    memset(g_count, 0, sizeof(g_count));
    g_nnd = g_ng = 0;
#endif
    Lines f("");
    g_nit = 0;
    g_brief = 1;
    walk_start();
    while (walk(&f)) {
#ifdef CATALOG_CPK
        g_count[g_wn]++;
#endif
        if (item(g_p.name) >= 0)
            continue;
        i = item_new(g_p.name, g_wn << 6 | g_wp, g_p.at);
        if (i < 0)
            break;
        k = (g_p.kinds ? g_p.kinds : g_p.kind) << 5;
#ifdef CATALOG_CPK
        if (g_p.mem)
            k |= 8;
        for (g = 0; word(g_p.req, g, w, 16); g++)
            k |= !strcmp(w, "ram") ? 1 : !strcmp(w, "m4") ? 2 : !strcmp(w, "sf2") ? 4 : 8;
        g_szk[i] = (g_p.size + 1023) >> 10;
        g_ink[i] = (g_p.inst + 1023) >> 10;
        for (g = 0; word(g_p.groups, g, w, 12); g++) {
            int n = group(w, 1);
            if (n >= 0)
                g_grp[i] |= 1 << n;
        }
        for (g = 0; word(g_p.needs, g, w, 16); g++) {
            for (j = 0; j < end && strcmp(text + j, w); j += strlen(text + j) + 1)
                ;
            if (g_nnd == NNEED || j > 1000) {
                printf("cpk: %s needs more than there is room for\n", g_p.name);
                g_nit--;                // (so it is not offered: without what it needs it is of no use)
                while (g_nnd && g_nd[g_nnd - 1][0] == i)
                    g_nnd--;
                break;
            }
            if (j == end) {
                strcpy(text + end, w);
                end += strlen(w) + 1;
            }
            g_nd[g_nnd][0] = i;
            g_nd[g_nnd++][1] = j | 0x8000;
        }
#endif
        g_fl[i] = k;
    }
    g_brief = 0;
#ifdef CATALOG_CPK
    for (j = 0; j < end; j += strlen(text + j) + 1) {
        g = item(text + j);
        for (k = 0; k < g_nnd; k++)
            if (g_nd[k][1] == (j | 0x8000))
                g_nd[k][1] = g < 0 ? AWAY : g;
    }
    memset(g_tlo, 0, 1024);
#endif
}

void status_join()                      // which of them are installed, and what is that no list has
{
    char w[16], v[12];
    unsigned at;
    int i;
    Lines f(g_status);
    while (at = f.tell(), f.next(g_line, 160)) {
        if (!word(g_line, 0, w, 16))
            continue;
        v[0] = 0;
        word(g_line, 1, v, 12);
        i = item(w);
        if (i >= 0)
            g_fl[i] |= vercmp(g_hver, v) > 0 ? F_OLD : F_HERE;
        else {
            if (g_nit == NITEM)         // (no room for it; those after it may be in the lists)
                continue;
            i = item_new(w, ONLYHERE, at);
            g_fl[i] = F_HERE;
        }
    }
}
