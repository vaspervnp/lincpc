// alter.cpp - ALTER TABLE, RENAME TABLE and SHOW CREATE TABLE
//
// The definition of the table is copied to g_tab[1] and alter_list() (sql.cpp)
// does to the copy what the statement says. What only concerns names, or an
// index more or less, is then written into the table's own file. Anything
// else makes a new table, "#alter", with every row put into it as it is to be;
// when that has gone well its files take the place of the old ones. Nothing
// has changed if it has not.
#include "hdb.h"

static char g_alter[] = "#alter";       // (no table has such a name, and no list shows it)

// The rows of o as n has them, one after the other: how many, or -1
static i32 copy_rows(Table *o, Table *n, const char *map)
{
    Value v;
    i32 count = 0;
    int c, r;
    char *row = arena_get(o->rowsize);
    char *nw = arena_get(n->rowsize);
    if (g_errno)
        return -1;
    tb_rewind(o);
    while ((r = tb_next(o, row)) > 0) {
        row_clear(n, nw);
        count++;
        for (c = 0; c < n->ncols; c++) {
            v.type = V_NULL;
            if (map[c] != 255)
                row_get(o, row, map[c], &v);
            if (v.type == V_NULL && (n->col[c].flags & F_AUTOINC)) {    // they get their numbers now
                v.type = V_INT;
                v.num = n->autoinc;
            } else if (map[c] == 255 && (n->col[c].flags & F_NOTNULL)) {        // 0, or an empty string
                v.type = n->col[c].type == T_INT ? V_INT : V_STR;
                v.num = 0;
                v.str = "";
                v.len = 0;
            }
            if (row_put(n, nw, c, &v, (int)count) < 0)
                return -1;
            if ((n->col[c].flags & F_AUTOINC) && v.num >= n->autoinc)
                n->autoinc = v.num + 1;
        }
        if (tb_store(n, n->nslots, nw) < 0)
            return -1;
    }
    return r < 0 ? -1 : count;
}

static int index_mask(Table *t, int flags)
{
    int c;
    int m = 0;
    for (c = 0; c < t->ncols; c++)
        if (t->col[c].flags & flags)
            m |= 1 << c;
    return m;
}

// The indexes of n made and named; every column whose bit is in check has a value for each row
static int make_indexes(Table *n, int check, const char *names)
{
    int c;
    char *row, *other;
    if (!index_mask(n, F_PRIMARY | F_UNIQUE | F_INDEX)) {
        ix_unlink_file(n);
        return 0;
    }
    for (c = 0; c < n->ncols; c++)      // (the first of them opens the file, which makes the indexes anew)
        if (ix_rename(n, c, names + c * COLNAME, strlen(names + c * COLNAME)) < 0)
            return -1;
    row = arena_get(n->rowsize);
    other = arena_get(n->rowsize);
    for (c = 0; c < n->ncols && !g_errno; c++)
        if (check & (1 << c))
            ix_unique(n, c, row, other);
    return g_errno ? -1 : 0;
}

// Only names, keys and the counter are others: into the file that is there. onames: the old names of the indexes
static void in_place(Table *o, Table *n, int check, const char *names, const char *onames)
{
    Value v;
    char *row;
    int c;
    int keys = F_PRIMARY | F_UNIQUE | F_INDEX;
    int same = index_mask(o, keys) == index_mask(n, keys);
    n->fd = o->fd;
    n->seg = o->seg;
    n->fpos = NOSLOT;
    if (!same && ix_room(n) < n->nslots) {
        fail(1114, "The table '%s' is full", n->name);
        return;
    }
    if (n->autoinc < o->autoinc) {      // AUTO_INCREMENT = 1: as low as the rows let it be
        row = arena_get(n->rowsize);
        tb_rewind(n);
        while (!g_errno && tb_next(n, row) > 0)
            for (c = 0; c < n->ncols; c++)
                if (n->col[c].flags & F_AUTOINC) {
                    row_get(n, row, c, &v);
                    if (v.num >= n->autoinc)
                        n->autoinc = v.num + 1;
                }
    }
    if (g_errno || tb_columns(n) < 0)
        return;
    if ((same && memcmp(names, onames, MAXCOLS * COLNAME) == 0) || make_indexes(n, check, names) == 0)
        return;
    c = g_errno;                        // a value is there twice: all as it was, the error kept
    g_errno = 0;
    ix_close();
    o->fd = n->fd;
    o->seg = n->seg;
    if (tb_columns(o) == 0)
        make_indexes(o, 0, onames);
    n->fd = o->fd;
    g_errno = c;
}

void do_alter(Out *out)
{
    Table *o = &g_tab[0];
    Table *n = &g_tab[1];
    char map[MAXCOLS + 1];
    char name[NAMELEN + 1], to[NAMELEN + 1];
    char path[PATHLEN];
    char *names, *onames;
    const char *nto = 0;
    unsigned size;
    i32 count = 0;
    int c, nlen, check, was;
    int copy = 0;
    if (open_tables() < 0)
        return;
    names = arena_get((MAXCOLS + 1) * COLNAME);
    onames = arena_get(MAXCOLS * COLNAME);
    if (g_errno)
        return;
    memset(names, 0, (MAXCOLS + 1) * COLNAME);
    for (c = 0; c < o->ncols; c++) {
        map[c] = c;
        if (ix_has(o, c) && !(o->col[c].flags & F_PRIMARY)) {
            if (ix_name(o, c, names + c * COLNAME) < 0)
                return;
            if (strcmp(names + c * COLNAME, o->col[c].name) == 0)
                names[c * COLNAME] = 0;
        }
    }
    ix_close();
    memcpy(onames, names, MAXCOLS * COLNAME);
    strcpy(name, o->name);
    *n = *o;
    n->fd = -1;
    if (alter_list(n, map, names, &nto, &nlen) < 0)
        return;
    if (nto) {
        if (name_ok(nto, nlen, to) < 0)
            return;
        seg_path(path, o->db, to, 0, 0);
        if (strcmp(to, name) == 0)
            nto = 0;
        else if (pf_size(path, &size) == 0) {
            fail(1050, "Table '%s' already exists", to);
            return;
        }
    }
    check = index_mask(n, F_PRIMARY | F_UNIQUE);        // which columns must be looked through for a value that
    copy = n->ncols != o->ncols;                        // is there twice: a key that is new, or whose values are
    for (c = 0; c < n->ncols; c++) {
        was = map[c];
        if (was != c || n->col[c].type != o->col[c].type || n->col[c].len != o->col[c].len
            || ((n->col[c].flags ^ o->col[c].flags) & (F_NOTNULL | F_AUTOINC)))
            copy = 1;
        if (was != 255 && n->col[c].type == o->col[was].type && n->col[c].len == o->col[was].len
            && (o->col[was].flags & (F_PRIMARY | F_UNIQUE)))
            check &= ~(1 << c);
    }
    if (copy) {
        count = n->autoinc;
        tb_move(o->db, g_alter, 0);     // (one that was cut off)
        if (tb_create(o->db, g_alter, n) == 0 && tb_open(n, o->db, g_alter) == 0) {
            n->autoinc = count;
            for (c = 0; c < n->ncols; c++)      // (a counter that is new begins at 1)
                if ((n->col[c].flags & F_AUTOINC) && (map[c] == 255 || !(o->col[(int)map[c]].flags & F_AUTOINC)))
                    n->autoinc = 1;
            count = copy_rows(o, n, map);
            if (count >= 0 && tb_sync(n) == 0)
                make_indexes(n, check, names);
        }
        ix_close();
        tb_close(n);
        tb_close(o);
        if (g_errno) {
            tb_move(o->db, g_alter, 0);
            return;
        }
        if (tb_move(o->db, name, 0) < 0 || tb_move(o->db, g_alter, name) < 0) {
            fail(1025, "Error on rename of table '%s'", name);
            return;
        }
    } else {
        in_place(o, n, check, names, onames);
        o->fd = -1;                     // (n has it now)
        ix_close();
        tb_close(n);
        if (g_errno)
            return;
    }
    if (nto && tb_move(o->db, name, to) < 0)
        fail(1025, "Error on rename of table '%s'", name);
    if (!g_errno)
        out->ok(count, 0);
}

// ---- SHOW CREATE TABLE ----

static char *g_ct;                      // the text, in the statement's memory
static int g_ctn, g_ctmax;

static void add(const char *s)
{
    int n = strlen(s);
    if (g_ctn + n > g_ctmax) {
        fail(1037, "Out of memory: the statement needs more than this server has", 0);
        return;
    }
    memcpy(g_ct + g_ctn, s, n);
    g_ctn += n;
}

static void quoted(const char *s)
{
    add("`");
    add(s);
    add("`");
}

static void number(i32 n)
{
    char b[12];
    fmt_num(n, b);
    add(b);
}

void do_show_create(Out *out)
{
    Table *t = &g_tab[0];
    Column *k;
    Value v;
    char name[COLNAME];
    char h[24];
    int c, pass, flag;
    if (open_tables() < 0)
        return;
    g_ct = g_arena + g_atop;
    g_ctmax = ARENA - g_atop;
    g_ctn = 0;
    add("CREATE TABLE ");
    quoted(t->name);
    add(" (\n");
    for (c = 0; c < t->ncols; c++) {
        k = &t->col[c];
        add(c ? ",\n  " : "  ");
        quoted(k->name);
        add(k->type == T_INT ? " int(11" : k->type == T_CHAR ? " char(" : " varchar(");
        if (k->type != T_INT)
            number(k->len);
        add(k->flags & F_NOTNULL ? ") NOT NULL" : ") DEFAULT NULL");
        if (k->flags & F_AUTOINC)
            add(" AUTO_INCREMENT");
    }
    for (pass = 0; pass < 3; pass++) {  // the primary key, the others that are UNIQUE, the rest: MariaDB's order
        flag = pass == 0 ? F_PRIMARY : pass == 1 ? F_UNIQUE : F_INDEX;
        for (c = 0; c < t->ncols && !g_errno; c++) {
            k = &t->col[c];
            if (!(k->flags & flag) || (pass && (k->flags & F_PRIMARY)))
                continue;
            add(",\n  ");
            add(pass == 0 ? "PRIMARY KEY (" : pass == 1 ? "UNIQUE KEY " : "KEY ");
            if (pass) {
                if (ix_name(t, c, name) < 0)
                    return;
                quoted(name);
                add(" (");
            }
            quoted(k->name);
            add(")");
        }
    }
    add("\n) ENGINE=MyISAM");           // (what it behaves like: no transactions)
    if (t->autoinc > 1) {
        add(" AUTO_INCREMENT=");
        number(t->autoinc);
    }
    add(" DEFAULT CHARSET=latin1");
    if (g_errno)
        return;
    out->begin(2);
    memcpy(h, "Table\0Create Table", 19);
    out->column(h, 5, V_STR, 64);
    out->column(h + 6, 12, V_STR, 1024);
    out->columns_end();
    v.type = V_STR;
    v.str = t->name;
    v.len = strlen(t->name);
    out->cell(&v);
    v.str = g_ct;
    v.len = g_ctn;
    out->cell(&v);
    out->row_end();
    out->end();
}
