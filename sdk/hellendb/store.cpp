// store.cpp - tables on the file system
//
// A database is a directory, a table a file in it:
//
//   +0  "HDB1"   +4 columns   +6 bytes of a row   +8 the next auto_increment
//   +12 free rows   (16 bytes in all)
//   then 20 bytes for every column: its name (16), type, length, flags, 0
//   then the rows, all of one size: +0 1 if it is in use, +1 a bit for every
//   column that is NULL (2 bytes), then the columns: an INT 4 bytes, the low
//   one first; a string its length and then as many bytes as it may have.
//
// A file is 64K at most, which is what LinCPC's RAM file system holds and
// what an unsigned int counts there. The rows that do not fit in the first
// are in "+1name", "+2name" ... (16 files at most), which hold nothing but
// rows; no table has such a name. One of them is open at a time.
#include "hdb.h"

enum { HDR = 16, COLREC = 20, ROWHEAD = 3 };

char g_data[PATHLEN];
static char g_dbbuf[NAMELEN + 1];
char *g_db = g_dbbuf;                   // (a server points it at its client's)
Table g_tab[MAXTABS];

int name_ok(const char *p, int n, char *out)
{
    int i, c;
    if (n < 1 || n > NAMELEN)
        return failn(1059, "Identifier name '%s' is too long", p, n);
    for (i = 0; i < n; i++) {
        c = p[i];
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '$'))
            return failn(1103, "Incorrect table name '%s'", p, n);
        out[i] = c;
    }
    out[n] = 0;
    return 0;
}

void db_path(char *out, const char *db, const char *table)
{
    strcpy(out, g_data);
    strcat(out, "/");
    strcat(out, db);
    if (table) {
        strcat(out, "/");
        strcat(out, table);
    }
}

void seg_path(char *out, const char *db, const char *name, int index, int seg)
{
    char file[NAMELEN + 3];
    char *p = file;
    if (index || seg)
        *p++ = !seg ? '.' : index ? '-' : '+';
    if (seg)
        *p++ = seg < 10 ? '0' + seg : 'a' - 10 + seg;
    strcpy(p, name);
    db_path(out, db, file);
}

int tb_move(const char *db, const char *name, const char *to)
{
    char path[PATHLEN], path2[PATHLEN];
    unsigned size;
    int index, seg;
    int r = 0;
    for (index = 0; index < 2; index++)
        for (seg = 0; seg < MAXSEG; seg++) {
            seg_path(path, db, name, index, seg);
            if (pf_size(path, &size) < 0)
                break;
            if (to)
                seg_path(path2, db, to, index, seg);
            if ((to ? pf_rename(path, path2) : pf_unlink(path)) < 0)
                r = -1;
        }
    return r;
}

int db_exists(const char *db)
{
    char path[PATHLEN];
    db_path(path, db, 0);
    return pf_isdir(path);
}

static int layout(Table *t)             // where the columns are in a row: -1 if it is too long
{
    int c;
    u32 most;
    int off = ROWHEAD;
    for (c = 0; c < t->ncols; c++) {
        t->col[c].off = off;
        off += t->col[c].type == T_INT ? 4 : t->col[c].len + 1;
    }
    t->rowsize = off;
    t->hdr = HDR + COLREC * t->ncols;
    if (off > MAXROW)
        return fail(1118, "Row size too large. The maximum row size of a HellenDB table is 300 bytes", 0);
    t->per0 = (0xFFFF - t->hdr) / off;
    t->per = 0xFFFF / off;
    most = (u32)t->per0 + (u32)t->per * (MAXSEG - 1);
    t->maxslots = most > NOSLOT - 1 ? NOSLOT - 1 : (unsigned)most;
    if (t->maxslots > ix_room(t))
        t->maxslots = ix_room(t);
    return 0;
}

static int io_error(Table *t)
{
    return fail(1030, "Got an error from the file of table '%s'", t->name);
}

static int use(Table *t, int seg, int make)     // that file of the table is open
{
    char path[PATHLEN];
    if (t->fd >= 0 && t->seg == seg)
        return 0;
    tb_close(t);
    seg_path(path, t->db, t->name, 0, seg);
    if (make && (t->fd = pf_open(path, PF_CREATE)) >= 0)
        tb_close(t);
    t->fd = pf_open(path, PF_RDWR);
    t->seg = seg;
    t->fpos = NOSLOT;
    return t->fd < 0 ? io_error(t) : 0;
}

int tb_sync(Table *t)
{
    char h[HDR];
    if (use(t, 0, 0) < 0)
        return -1;
    memset(h, 0, HDR);
    memcpy(h, "HDB1", 4);
    h[4] = t->ncols;
    put16(h + 6, t->rowsize);
    put32(h + 8, t->autoinc);
    put16(h + 12, t->nfree);
    t->fpos = NOSLOT;
    if (pf_seek(t->fd, 0) < 0 || pf_write(t->fd, h, HDR) != HDR)
        return io_error(t);
    return 0;
}

int tb_columns(Table *t)
{
    char rec[COLREC];
    int c;
    if (tb_sync(t) < 0)                 // (they are behind the header)
        return -1;
    for (c = 0; c < t->ncols; c++) {
        memset(rec, 0, COLREC);
        strcpy(rec, t->col[c].name);
        rec[16] = t->col[c].type;
        rec[17] = t->col[c].len;
        rec[18] = t->col[c].flags;
        if (pf_write(t->fd, rec, COLREC) != COLREC)
            return io_error(t);
    }
    return 0;
}

int tb_create(const char *db, const char *name, Table *t)
{
    char path[PATHLEN];
    if (layout(t) < 0)
        return -1;
    strcpy(t->name, name);
    t->db = db;
    ix_unlink_file(t);                  // (of a table that went without it)
    db_path(path, db, name);
    t->fd = pf_open(path, PF_CREATE);
    if (t->fd < 0)
        return fail(1005, "Can't create table '%s'", name);
    t->seg = 0;
    t->autoinc = 1;
    t->nfree = 0;
    tb_columns(t);
    tb_close(t);
    if (g_errno) {
        pf_unlink(path);
        return -1;
    }
    return 0;
}

int tb_open(Table *t, const char *db, const char *name)
{
    char path[PATHLEN];
    char rec[COLREC];
    unsigned size, n;
    int c;
    t->fd = -1;
    t->seg = 0;
    strcpy(t->name, name);
    t->db = db;
    t->chain = 0;
    db_path(path, db, name);
    if (pf_size(path, &size) < 0 || pf_isdir(path)) {
        strcpy(path, db);
        strcat(path, ".");
        strcat(path, name);
        return fail(1146, "Table '%s' doesn't exist", path);
    }
    t->fd = pf_open(path, PF_RDWR);
    if (t->fd < 0 || pf_read(t->fd, rec, HDR) != HDR || memcmp(rec, "HDB1", 4) != 0 || rec[4] > MAXCOLS)
        return fail(1033, "Incorrect information in the file of table '%s'", name);
    t->ncols = rec[4];
    t->autoinc = get32(rec + 8);
    t->nfree = get16(rec + 12);
    for (c = 0; c < t->ncols; c++) {
        if (pf_read(t->fd, rec, COLREC) != COLREC)
            return io_error(t);
        memcpy(t->col[c].name, rec, COLNAME);
        t->col[c].name[COLNAME - 1] = 0;
        t->col[c].type = rec[16];
        t->col[c].len = rec[17];
        t->col[c].flags = rec[18];
    }
    if (layout(t) < 0)
        return -1;
    t->nslots = n = (size - t->hdr) / t->rowsize;
    if (n == t->per0)                   // the first file is full: are there others?
        for (c = 1; c < MAXSEG; c++) {
            seg_path(path, db, name, 0, c);
            if (pf_size(path, &size) < 0)
                break;
            n = size / t->rowsize;
            t->nslots += n;
            if (n < t->per)
                break;
        }
    t->pos = 0;
    t->fpos = 0;
    return 0;
}

int tb_flags(Table *t, int c)
{
    char f = t->col[c].flags;
    if (use(t, 0, 0) < 0)
        return -1;
    t->fpos = NOSLOT;
    if (pf_seek(t->fd, HDR + COLREC * c + 18) < 0 || pf_write(t->fd, &f, 1) != 1)
        return io_error(t);
    return 0;
}

void tb_close(Table *t)
{
    if (t->fd >= 0)
        pf_close(t->fd);
    t->fd = -1;
}

static int at(Table *t, unsigned slot)  // the file stands at that row
{
    unsigned n = slot;
    int seg = 0;
    if (n >= t->per0) {
        n -= t->per0;
        seg = 1 + n / t->per;
        n %= t->per;
    }
    if (seg != t->seg && use(t, seg, slot == t->nslots && !n) < 0)
        return -1;
    if (t->fpos != slot && pf_seek(t->fd, (seg ? 0 : t->hdr) + n * t->rowsize) < 0)
        return io_error(t);
    t->fpos = slot;
    return 0;
}

void tb_rewind(Table *t)
{
    t->pos = 0;
}

int tb_fetch(Table *t, unsigned slot, char *row)
{
    if (at(t, slot) < 0)
        return -1;
    t->fpos = NOSLOT;
    if (pf_read(t->fd, row, t->rowsize) != t->rowsize)
        return io_error(t);
    t->fpos = slot + 1;
    return 0;
}

int tb_next(Table *t, char *row)
{
    while (t->pos < t->nslots) {
        if (tb_fetch(t, t->pos, row) < 0)
            return -1;
        t->pos++;
        if (row[0])
            return 1;
    }
    return 0;
}

int tb_store(Table *t, unsigned slot, const char *row)
{
    if (slot >= t->maxslots)
        return fail(1114, "The table '%s' is full", t->name);
    if (at(t, slot) < 0)
        return -1;
    t->fpos = NOSLOT;
    if (pf_write(t->fd, row, t->rowsize) != t->rowsize)
        return fail(1021, "Disk full writing table '%s'", t->name);
    t->fpos = slot + 1;
    if (slot == t->nslots)
        t->nslots++;
    return 0;
}

int tb_column(Table *t, const char *p, int n)
{
    int c;
    for (c = 0; c < t->ncols; c++)
        if (ieq(p, n, t->col[c].name))
            return c;
    return -1;
}

void row_clear(Table *t, char *row)
{
    memset(row, 0, t->rowsize);
    row[0] = 1;
}

void row_get(Table *t, const char *row, int c, Value *v)
{
    Column *k = &t->col[c];
    const char *p = row + k->off;
    if (row[1 + (c >> 3)] & (1 << (c & 7))) {
        v->type = V_NULL;
        return;
    }
    if (k->type == T_INT) {
        v->type = V_INT;
        v->num = get32(p);
    } else {
        v->type = V_STR;
        v->str = p + 1;
        v->len = p[0];
    }
}

static int at_row(int rowno)            // "... at row 3" behind the error just set
{
    strcat(g_errmsg, " at row ");
    fmt_num(rowno, g_errmsg + strlen(g_errmsg));
    return -1;
}

// Put a value into column c of a row, as MariaDB does in its strict mode:
// what does not fit the column is an error, not something else silently.
int row_put(Table *t, char *row, int c, const Value *v, int rowno)
{
    Column *k = &t->col[c];
    char *p = row + k->off;
    char *nulls = row + 1 + (c >> 3);
    char num[12];
    const char *s;
    int n, r;
    int bit = 1 << (c & 7);
    i32 x;
    if (v->type == V_NULL) {
        if (k->flags & F_NOTNULL)
            return fail(1048, "Column '%s' cannot be null", k->name);
        *nulls = *nulls | bit;
        memset(p, 0, k->type == T_INT ? 4 : k->len + 1);
        return 0;
    }
    *nulls = *nulls & (255 - bit);
    if (k->type == T_INT) {
        x = v->num;
        if (v->type == V_STR) {
            r = str_num(v->str, v->len, &x);
            if (r == 0) {
                failn(1366, "Incorrect integer value: '%s' for column '", v->str, v->len);
                strcat(g_errmsg, k->name);
                strcat(g_errmsg, "'");
                return at_row(rowno);
            }
            if (r == 2) {
                fail(1264, "Out of range value for column '%s'", k->name);
                return at_row(rowno);
            }
        }
        put32(p, x);
        return 0;
    }
    s = v->str;
    n = v->len;
    if (v->type == V_INT) {
        n = fmt_num(v->num, num);
        s = num;
    }
    if (k->type == T_CHAR)              // a CHAR keeps no blanks at its end
        while (n > 0 && s[n - 1] == ' ')
            n--;
    if (n > k->len) {
        fail(1406, "Data too long for column '%s'", k->name);
        return at_row(rowno);
    }
    p[0] = n;
    memmove(p + 1, s, n);               // (UPDATE t SET a = a: from where it goes to)
    memset(p + 1 + n, 0, k->len - n);
    return 0;
}

int duplicate(Table *t, int c, const Value *v)
{
    char num[12];
    if (v->type == V_INT)
        failn(1062, "Duplicate entry '%s' for key '", num, fmt_num(v->num, num));
    else
        failn(1062, "Duplicate entry '%s' for key '", v->str, v->len);
    strcat(g_errmsg, t->col[c].flags & F_PRIMARY ? "PRIMARY" : t->col[c].name);
    strcat(g_errmsg, "'");
    return -1;
}

int tb_place(Table *t, const char *row, unsigned self, char *other, unsigned *slot)
{
    Value a;
    unsigned s;
    int c, r;
    *slot = t->nslots;
    for (c = 0; c < t->ncols; c++) {
        if (!(t->col[c].flags & (F_PRIMARY | F_UNIQUE)))
            continue;
        row_get(t, row, c, &a);
        if (a.type == V_NULL)
            continue;
        r = ix_find(t, c, &a, self, other);
        if (r)
            return r < 0 ? -1 : duplicate(t, c, &a);
    }
    if (self == NOSLOT && t->nfree)     // a free one: the new row can go there
        for (s = 0; s < t->nslots; s++) {
            if (tb_fetch(t, s, other) < 0)
                return -1;
            if (!other[0]) {
                *slot = s;
                break;
            }
        }
    return 0;
}
