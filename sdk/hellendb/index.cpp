// index.cpp - indexes: which rows hold a value, found without reading the table
//
// The indexes of a table are in one file beside it, ".table" (and what of it
// does not fit in 64K in "-1table", "-2table" ...: places of rows). Every column
// that is a primary key, UNIQUE or has an index of its own has one there:
//
//   +0   "HDX1"   +4 a bit for every such column   +6 rows, +8 free rows of the
//        table when this was right   +10 1 while the table is being changed
//   +16  16 columns x 16: the name of the index ("" : that of the column)
//   then for every index 128 numbers: the first row of each chain, + 1
//   then for every row of the table and every index: the next row of its
//        chain (+ 1, 0: the last), and the hash of the value (2 + 2 bytes)
//
// A value's hash says in which of 128 chains the rows are that may have it; a
// chain goes from the first row of the table to the last, so what is found
// comes in the order a scan would give. NULLs are in no chain.
//
// The file can always be made again from the table, and that is what happens
// when it is not there or does not fit it (a table of HellenDB 1.4, a change
// that was cut off, an index more or less): ix_open sees it.
#include "hdb.h"

enum { IXHDR = 16, IXBASE = 16 + MAXCOLS * COLNAME, BUCKETS = 128 };

static int g_ix = -1;                   // the file that is open: one at a time, a process has 8 on LinCPC
static int g_ixseg;                     // which of the table's index files it is,
static int g_at;                        // and in which the place is that ix_head or ix_rec has just given
static const char *g_ixdb;
static unsigned g_ixper0, g_ixper;      // the rows that the first one has places for, and every other
static char g_ixname[NAMELEN + 1];      // for which table
static int g_ixk;                       // how many indexes are in it
static int g_ixbad;                     // a write went wrong: the file stays marked

int ix_has(Table *t, int c)             // has the column an index?
{
    return (t->col[c].flags & (F_PRIMARY | F_UNIQUE | F_INDEX)) != 0;
}

static int ix_no(Table *t, int c)       // which of the file's it is
{
    int i;
    int n = 0;
    for (i = 0; i < c; i++)
        n += ix_has(t, i);
    return n;
}

static unsigned per0(int k)             // rows in the first file, with k indexes
{
    return (0xFFFF - IXBASE - k * 2 * BUCKETS) / (4 * k);
}

unsigned ix_room(Table *t)              // the rows that the files have room for
{
    int k = ix_no(t, t->ncols);
    u32 n = k ? (u32)per0(k) + (u32)(0xFFFF / (4 * k)) * (MAXSEG - 1) : NOSLOT;
    return n >= NOSLOT ? NOSLOT - 1 : (unsigned)n;
}

static int ix_error(Table *t)
{
    g_ixbad = 1;
    return fail(1034, "Incorrect key file for table '%s'; try to repair it", t->name);
}

static int ix_file(int seg, int how)    // that file is open
{
    char path[PATHLEN];
    ix_close();
    seg_path(path, g_ixdb, g_ixname, 1, seg);
    g_ix = pf_open(path, how);
    g_ixseg = seg;
    return g_ix < 0 ? -1 : 0;
}

static int ix_seek(unsigned pos)        // to a place in file g_at
{
    if (g_ixseg != g_at && ix_file(g_at, PF_RDWR) < 0 && (ix_file(g_at, PF_CREATE) < 0 || ix_file(g_at, PF_RDWR) < 0))
        return -1;
    return pf_seek(g_ix, pos);
}

static int ix_rd(unsigned pos, char *p, int n)
{
    return ix_seek(pos) < 0 || pf_read(g_ix, p, n) != n ? -1 : 0;
}

static int ix_wr(unsigned pos, const char *p, int n)
{
    if (ix_seek(pos) < 0 || pf_write(g_ix, p, n) != n) {
        g_ixbad = 1;
        return -1;
    }
    return 0;
}

static unsigned ix_rec(unsigned slot, int no)   // where that row's place in that index is
{
    unsigned base = 4 * no;
    g_at = 0;
    if (slot < g_ixper0)
        base += IXBASE + g_ixk * 2 * BUCKETS;
    else {
        slot -= g_ixper0;
        g_at = 1 + slot / g_ixper;
        slot %= g_ixper;
    }
    return base + slot * (4 * g_ixk);
}

static unsigned ix_head(int no, unsigned h)     // where the chain of that hash begins
{
    g_at = 0;
    return IXBASE + (no * BUCKETS + (h & (BUCKETS - 1))) * 2;
}

static unsigned ix_hash(Table *t, int c, const Value *v)        // equal values have equal ones: strings as
{                                                               // cmp_str sees them
    u16 h = 0;
    u32 u;
    int n, k;
    const char *p;
    if (t->col[c].type == T_INT) {
        u = (u32)to_num(v);
        return (u16)u ^ (u16)(u >> 16);
    }
    p = v->str;
    n = v->len;
    while (n > 0 && p[n - 1] == ' ')
        n--;
    while (n-- > 0) {
        k = *p++;
        if (k >= 'A' && k <= 'Z')
            k += 32;
        h = (u16)((h << 5) - h + k);
    }
    return h;
}

static int ix_link(unsigned slot, int no, unsigned h)   // the row joins its chain, behind those in front of it
{
    char b[4];
    unsigned n;
    unsigned p = ix_head(no, h);
    int f;
    for (;;) {
        if (ix_rd(p, b, 2) < 0)
            return -1;
        n = get16(b);
        if (!n || n > slot)
            break;
        p = ix_rec(n - 1, no);          // (a place begins with the next of its chain, as a head does)
    }
    f = g_at;
    put16(b + 2, h);
    if (ix_wr(ix_rec(slot, no), b, 4) < 0)
        return -1;
    put16(b, slot + 1);
    g_at = f;
    return ix_wr(p, b, 2);
}

static int ix_unlink(unsigned slot, int no, unsigned h)
{
    char b[2];
    unsigned n;
    unsigned p = ix_head(no, h);
    int f;
    for (;;) {
        if (ix_rd(p, b, 2) < 0)
            return -1;
        n = get16(b);
        if (!n)
            return 0;
        if (n == slot + 1)
            break;
        p = ix_rec(n - 1, no);
    }
    f = g_at;
    if (ix_rd(ix_rec(slot, no), b, 2) < 0)
        return -1;
    g_at = f;
    return ix_wr(p, b, 2);
}

static int ix_mark(Table *t, int changing)      // the front of the file: what table it fits
{
    char h[IXHDR];
    int c;
    unsigned mask = 0;
    for (c = 0; c < t->ncols; c++)
        if (ix_has(t, c))
            mask |= 1u << c;
    memset(h, 0, IXHDR);
    memcpy(h, "HDX1", 4);
    put16(h + 4, mask);
    put16(h + 6, t->nslots);
    put16(h + 8, t->nfree);
    h[10] = changing;
    g_at = 0;
    return ix_wr(0, h, IXHDR);
}

void ix_close(void)
{
    if (g_ix >= 0)
        pf_close(g_ix);
    g_ix = -1;
}

static int zeros(unsigned n)            // n of them, from where the file stands
{
    char z[64];
    int k;
    memset(z, 0, 64);
    while (n) {
        k = n > 64 ? 64 : (int)n;
        if (pf_write(g_ix, z, k) != k)
            return -1;
        n -= k;
    }
    return 0;
}

static int ix_make(Table *t)            // all of them again: from the last row to the first, so that each
{                                       // joins its chain in front
    Value v;
    unsigned s, n;
    int c, no;
    int save = g_atop;
    char *row = arena_get(t->rowsize);
    if (!row)
        return -1;
    n = t->nslots < g_ixper0 ? t->nslots : g_ixper0;
    if (ix_mark(t, 1) < 0 || pf_seek(g_ix, IXBASE) < 0 || zeros(g_ixk * 2 * BUCKETS + n * (4 * g_ixk)) < 0)
        return ix_error(t);
    for (s = n; s < t->nslots; s += n) {        // (the places in the files behind the first)
        n = t->nslots - s < g_ixper ? t->nslots - s : g_ixper;
        if (ix_seek(ix_rec(s, 0)) < 0 || zeros(n * (4 * g_ixk)) < 0)
            return ix_error(t);
    }
    for (s = t->nslots; s-- > 0; ) {
        if (tb_fetch(t, s, row) < 0)
            return -1;
        if (!row[0])
            continue;
        no = 0;
        for (c = 0; c < t->ncols; c++) {
            if (!ix_has(t, c))
                continue;
            row_get(t, row, c, &v);
            if (v.type != V_NULL && ix_link(s, no, ix_hash(t, c, &v)) < 0)
                return ix_error(t);
            no++;
        }
    }
    g_atop = save;
    return ix_mark(t, 0) < 0 ? ix_error(t) : 0;
}

int ix_open(Table *t)                   // the indexes of t at hand: 0, or -1 (none, or an error that is set)
{
    char h[IXHDR], w[IXHDR];
    int c;
    unsigned mask = 0;
    if (g_ix >= 0) {
        if (strcmp(g_ixname, t->name) == 0)
            return 0;
        ix_close();
    }
    for (c = 0; c < t->ncols; c++)
        if (ix_has(t, c))
            mask |= 1u << c;
    if (!mask)
        return -1;
    g_ixk = ix_no(t, t->ncols);
    g_ixper0 = per0(g_ixk);
    g_ixper = 0xFFFF / (4 * g_ixk);
    g_ixbad = 0;
    g_ixdb = t->db;
    strcpy(g_ixname, t->name);
    if (ix_file(0, PF_RDWR) < 0 || pf_read(g_ix, h, IXHDR) != IXHDR || memcmp(h, "HDX1", 4) != 0) {
        if (ix_file(0, PF_CREATE) < 0 || zeros(IXBASE) < 0 || ix_file(0, PF_RDWR) < 0) {        // none yet
            ix_close();
            return fail(1016, "Can't open file: '%s'", t->name);
        }
        return ix_make(t);
    }
    memset(w, 0, IXHDR);
    memcpy(w, "HDX1", 4);
    put16(w + 4, mask);
    put16(w + 6, t->nslots);
    put16(w + 8, t->nfree);
    return memcmp(h, w, IXHDR) == 0 ? 0 : ix_make(t);
}

int ix_begin(Table *t)                  // rows of t are about to change
{
    int c;
    for (c = 0; c < t->ncols; c++)
        if (ix_has(t, c))
            return ix_open(t) < 0 ? -1 : ix_mark(t, 1) < 0 ? ix_error(t) : 0;
    return 0;
}

void ix_end(Table *t)                   // and that was all
{
    if (g_ix >= 0 && !g_ixbad)
        ix_mark(t, 0);
}

int ix_put(Table *t, unsigned slot, const char *old, const char *nw)    // the row there is now nw and was old (0: none)
{
    Value a, b;
    unsigned ha, hb;
    int c;
    int no = 0;
    if (g_ix < 0)
        return 0;
    if (!old && (ix_seek(ix_rec(slot, 0)) < 0 || zeros(4 * g_ixk) < 0))
        return ix_error(t);
    for (c = 0; c < t->ncols; c++) {
        if (!ix_has(t, c))
            continue;
        a.type = V_NULL;
        b.type = V_NULL;
        ha = 0;
        hb = 0;
        if (old)
            row_get(t, old, c, &a);
        if (nw)
            row_get(t, nw, c, &b);
        if (a.type != V_NULL)
            ha = ix_hash(t, c, &a);
        if (b.type != V_NULL)
            hb = ix_hash(t, c, &b);
        if (a.type == V_NULL || b.type == V_NULL || ha != hb) {
            if (a.type != V_NULL && ix_unlink(slot, no, ha) < 0)
                return ix_error(t);
            if (b.type != V_NULL && ix_link(slot, no, hb) < 0)
                return ix_error(t);
        }
        no++;
    }
    return 0;
}

int ix_first(Table *t, int c, const Value *v)   // the rows whose column c may be v: ix_next gives them
{
    char b[2];
    t->chain = 0;
    if (v->type == V_NULL)
        return 0;
    if (ix_open(t) < 0)
        return -1;
    t->chno = ix_no(t, c);
    t->chash = ix_hash(t, c, v);
    if (ix_rd(ix_head(t->chno, t->chash), b, 2) < 0)
        return ix_error(t);
    t->chain = get16(b);
    return 0;
}

int ix_next(Table *t, char *row)        // as tb_next
{
    char b[4];
    unsigned slot;
    while (t->chain) {
        slot = t->chain - 1;
        if (ix_open(t) < 0)
            return -1;
        if (ix_rd(ix_rec(slot, t->chno), b, 4) < 0)
            return ix_error(t);
        t->chain = get16(b);
        if (get16(b + 2) != t->chash)
            continue;
        if (tb_fetch(t, slot, row) < 0)
            return -1;
        t->pos = slot + 1;
        if (row[0])
            return 1;
    }
    return 0;
}

int ix_find(Table *t, int c, const Value *v, unsigned self, char *other)        // has a row other than self that
{                                                                               // value? 1, 0, -1
    Value a;
    unsigned chain = t->chain;          // (somebody may be going through the table by an index just now)
    unsigned pos = t->pos;
    unsigned hash = t->chash;
    int no = t->chno;
    int r = ix_first(t, c, v);
    while (r >= 0) {
        r = ix_next(t, other);
        if (r <= 0)
            break;
        if (t->pos - 1 == self)
            continue;
        row_get(t, other, c, &a);
        if (a.type != V_NULL && cmp_values(&a, v) == 0)
            break;
    }
    t->chain = chain;
    t->pos = pos;
    t->chash = hash;
    t->chno = no;
    return r;
}

int ix_name(Table *t, int c, char *name)        // what the index of column c is called (COLNAME bytes)
{
    if (t->col[c].flags & F_PRIMARY) {
        strcpy(name, "PRIMARY");
        return 0;
    }
    if (ix_open(t) < 0)
        return -1;
    g_at = 0;
    if (ix_rd(IXHDR + c * COLNAME, name, COLNAME) < 0)
        return ix_error(t);
    name[COLNAME - 1] = 0;
    if (!name[0])
        strcpy(name, t->col[c].name);
    return 0;
}

int ix_rename(Table *t, int c, const char *p, int n)    // it gets a name of n characters (0: that of the column)
{
    char name[COLNAME];
    if (ix_open(t) < 0)
        return -1;
    memset(name, 0, COLNAME);
    memcpy(name, p, n >= COLNAME ? COLNAME - 1 : n);
    g_at = 0;
    return ix_wr(IXHDR + c * COLNAME, name, COLNAME) < 0 ? ix_error(t) : 0;
}

void ix_unlink_file(Table *t)           // the table has no indexes any more, or goes itself
{
    char path[PATHLEN];
    int seg = 0;
    ix_close();
    do
        seg_path(path, t->db, t->name, 1, seg);
    while (pf_unlink(path) == 0 && ++seg < MAXSEG);
}

int ix_unique(Table *t, int c, char *row, char *other)
{
    Value v;
    unsigned s;
    for (s = 0; s < t->nslots && !g_errno; s++) {
        if (tb_fetch(t, s, row) < 0 || !row[0])
            continue;
        row_get(t, row, c, &v);
        if (v.type != V_NULL && ix_find(t, c, &v, s, other) > 0)
            duplicate(t, c, &v);
    }
    return g_errno ? -1 : 0;
}
