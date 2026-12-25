// exec.cpp - doing what a statement says
//
// There is little memory, so nothing is kept that the files hold already. A
// SELECT reads its table row by row (two tables: the second one once for
// every row of the first) and sends each row that fits straight on. What
// must be sorted is not copied either: only the places of the rows are kept,
// in order, and the rows are read again when they are compared and sent.
// GROUP BY is a sort by the group's columns followed by one pass, DISTINCT a
// sort by all columns that takes no row twice. Where a condition says that a
// column with an index equals something, only the rows are read that the
// index names (plan, index.cpp).
#include "hdb.h"

u32 g_insert_id;
const char *g_user = "root";

static Out *g_out;
static char *g_row[MAXTABS];            // the rows that expressions look at,
static char *g_alt[MAXTABS];            // and a second set, to compare two answers
static char g_who[32];

struct Agg {
    int has;                            // has it seen a value?
    int type;
    i32 num;
    i32 hi;                             // of AVG: the upper half of the sum
    u32 count;
    char *keep;                         // the smallest or largest string so far
    int len;
};
static Agg g_agg[MAXAGG];

static int g_ncol;                      // the columns of the answer: nodes and headings
static char g_cnode[MAXSEL];
static const char *g_cname[MAXSEL];
static int g_clen[MAXSEL];

static u16 *g_sort;                     // the answers that are sorted first: for each, a slot per table
static int g_nsort, g_sortcap;
static int g_nkeys, *g_keys, *g_desc;
static int g_uniq;                      // the sort takes no two answers with the same keys
static int g_dup;                       // groups: the row at hand has the keys of the one before it, all of them
static i32 g_skip, g_left;              // LIMIT: rows to pass over, rows still to give (-1: all)
enum { M_EMIT, M_SORT, M_AGG };
static int g_mode, g_stop;

static int g_outer;                     // the table that is read in the outer loop,
static int g_kval[MAXTABS];             // and for each the value (a node) that an index finds its rows by, or -1:
static int g_kcol[MAXTABS];             // all of them are read; and the column that has the index

// ---- expressions ----

i32 to_num(const Value *v)              // a string counts as the number it begins with
{
    i32 x;
    if (v->type != V_STR)
        return v->num;
    str_num(v->str, v->len, &x);
    return x;
}

static int truth(const Value *v)
{
    return v->type != V_NULL && (to_num(v) != 0 || (v->type == V_DEC && v->len));
}

int cmp_values(const Value *a, const Value *b)  // neither is NULL
{
    i32 x, y;
    if (a->type == V_STR && b->type == V_STR)
        return cmp_str(a->str, a->len, b->str, b->len);
    x = to_num(a);
    y = to_num(b);
    if (x == y) {                       // what AVG gives has a fraction, the others have none
        x = a->type == V_DEC ? a->len : 0;
        y = b->type == V_DEC ? b->len : 0;
    }
    return x < y ? -1 : x > y;
}

static void arith(int op, i32 a, i32 b, Value *v)       // 32 bits: what does not fit is an error
{
    u32 ua = (u32)a;
    u32 ub = (u32)b;
    u32 ma = a < 0 ? 0 - ua : ua;
    u32 mb = b < 0 ? 0 - ub : ub;
    u32 r = 0;
    int neg = (a < 0) != (b < 0);
    int over = 0;
    v->type = V_INT;
    if (op == N_ADD) {
        r = ua + ub;
        over = (int)(((ua ^ r) & (ub ^ r)) >> 31);
    } else if (op == N_SUB) {
        r = ua - ub;
        over = (int)(((ua ^ ub) & (ua ^ r)) >> 31);
    } else if (op == N_MUL) {
        if (ma && mb) {
            if (ma > 0xFFFFFFFF / mb)
                over = 1;
            else {
                r = ma * mb;
                if (r > (neg ? 0x80000000 : 0x7FFFFFFF))
                    over = 1;
                if (neg)
                    r = 0 - r;
            }
        }
    } else {                            // DIV and MOD: towards 0, as in MariaDB
        if (b == 0) {
            v->type = V_NULL;
            return;
        }
        if (op == N_DIV) {
            r = ma / mb;
            if (!neg && r > 0x7FFFFFFF)
                over = 1;
            if (neg)
                r = 0 - r;
        } else {
            r = ma % mb;
            if (a < 0)
                r = 0 - r;
        }
    }
    if (over)
        fail(1690, "INT value is out of range in the expression", 0);
    v->num = (i32)r;
}

static void variable(Node *e, Value *v)
{
    v->type = V_STR;
    if (ieq(e->str, e->len, "version_comment"))
        v->str = "HellenDB";
    else if (ieq(e->str, e->len, "version"))
        v->str = HDB_VERSION;
    else if (ieq(e->str, e->len, "sql_mode"))
        v->str = "STRICT_TRANS_TABLES";
    else {
        v->type = V_INT;
        v->num = 1;
        if (ieq(e->str, e->len, "max_allowed_packet"))
            v->num = SQLMAX;
        else if (!ieq(e->str, e->len, "autocommit") && !ieq(e->str, e->len, "lower_case_table_names"))
            failn(1193, "Unknown system variable '%s'", e->str, e->len);
        return;
    }
    v->len = strlen(v->str);
}

static void eval(int n, Value *v);

static void function(Node *e, Value *v)
{
    Value a;
    v->type = V_INT;
    switch (e->l) {
    case FN_LENGTH:
        eval(e->r, &a);
        if (a.type == V_NULL)
            v->type = V_NULL;
        else if (a.type == V_INT)
            v->num = fmt_num(a.num, g_who);
        else
            v->num = a.len;
        return;
    case FN_CONNECTION_ID:
        v->num = 1;
        return;
    case FN_LAST_INSERT_ID:
        v->num = (i32)g_insert_id;
        return;
    }
    v->type = V_STR;
    if (e->l == FN_DATABASE) {
        v->str = g_db;
        if (!g_db[0])
            v->type = V_NULL;
    } else if (e->l == FN_VERSION)
        v->str = HDB_VERSION;
    else {
        strcpy(g_who, g_user);
        strcat(g_who, "@%");
        v->str = g_who;
    }
    if (v->type == V_STR)
        v->len = strlen(v->str);
}

static void average(Agg *g, Value *v)   // the sum, 64 bits of it, divided: four places behind the point, as MariaDB
{
    u32 lo = (u32)g->num;
    u32 hi = (u32)g->hi;
    u32 n = g->count;
    u32 r;
    int i;
    int f = 0;
    int neg = g->hi < 0;
    if (neg) {
        lo = 0 - lo;
        hi = ~hi + (lo == 0);
    }
    r = hi % n;                         // (hi / n is 0: an average of 32 bit numbers has 32)
    if (!r) {
        hi = lo / n;
        r = lo % n;
    } else
        for (hi = 0, i = 0; i < 32; i++) {
            r = (r << 1) | (lo >> 31);
            lo = lo << 1;
            hi = hi << 1;
            if (r >= n) {
                r -= n;
                hi |= 1;
            }
        }
    for (i = 0; i < 4; i++) {
        r = r * 10;
        f = f * 10 + (int)(r / n);
        r = r % n;
    }
    if (r * 2 >= n && ++f == 10000) {
        f = 0;
        hi++;
    }
    v->type = V_DEC;
    v->num = neg ? (i32)(0 - hi) : (i32)hi;
    v->len = neg ? -f : f;
}

static void aggregate(Node *e, Value *v)        // what COUNT(), SUM() ... have come to
{
    Agg *g = &g_agg[(int)e->num];
    v->type = V_INT;
    if (e->l == A_COUNT || e->l == A_COUNT_ALL)
        v->num = (i32)g->count;
    else if (!g->has)
        v->type = V_NULL;
    else if (e->l == A_AVG)
        average(g, v);
    else if (g->type == V_INT)
        v->num = g->num;
    else {
        v->type = V_STR;
        v->str = g->keep;
        v->len = g->len;
    }
}

static void logic(int is_or, Value *a, const Value *b)  // AND, OR into a, with NULL for "not known"
{
    int an = a->type == V_NULL;
    int bn = b->type == V_NULL;
    a->type = V_INT;
    if ((!an && truth(a) == is_or) || (!bn && truth(b) == is_or))
        a->num = is_or;
    else if (an || bn)
        a->type = V_NULL;
    else
        a->num = !is_or;
}

static void compare(int op, Value *a, Value *b) // = < > LIKE ... of two that are not NULL, into a
{
    char na[12], nb[12];
    int c;
    if (op == N_LIKE) {
        if (a->type == V_INT) {
            a->len = fmt_num(a->num, na);
            a->str = na;
        }
        if (b->type == V_INT) {
            b->len = fmt_num(b->num, nb);
            b->str = nb;
        }
        c = like(a->str, a->len, b->str, b->len);
    } else {
        c = cmp_values(a, b);
        switch (op) {
        case N_EQ: c = c == 0; break;
        case N_NE: c = c != 0; break;
        case N_LT: c = c < 0; break;
        case N_LE: c = c <= 0; break;
        case N_GT: c = c > 0; break;
        default: c = c >= 0; break;
        }
    }
    a->type = V_INT;
    a->num = c;
}

// The value of a node. It calls itself for what is below the node, as deep
// as the expression is high (MAXHIGH at most), and the stack of a CPC is
// small: so it keeps little of its own, one value, and leaves the rest to
// functions that come back before it goes deeper.
static void eval(int n, Value *v)
{
    Node *e = &g_node[n];
    Value b;
    v->type = V_NULL;
    if (g_errno)
        return;
    switch (e->op) {
    case N_INT:
        v->type = V_INT;
        v->num = e->num;
        return;
    case N_STR:
        v->type = V_STR;
        v->str = e->str;
        v->len = e->len;
        return;
    case N_NULL:
        return;
    case N_COL:
        row_get(&g_tab[(int)e->tab], g_row[(int)e->tab], e->l, v);
        return;
    case N_VAR:
        variable(e, v);
        return;
    case N_FUNC:
        function(e, v);
        return;
    case N_AGG:
        aggregate(e, v);
        return;
    }
    if (pf_stack() < STACK_MIN) {
        fail(1436, "Thread stack overrun: the expression is too deep for HellenDB", 0);
        return;
    }
    eval(e->l, v);
    if (v->type == V_DEC && (e->op <= N_NEG || e->op == N_LIKE)) {
        unsupported("arithmetic with AVG");
        return;
    }
    switch (e->op) {
    case N_NEG:
        if (v->type != V_NULL)
            arith(N_SUB, 0, to_num(v), v);
        return;
    case N_NOT:
        if (v->type != V_NULL) {
            v->num = !truth(v);
            v->type = V_INT;
        }
        return;
    case N_ISNULL:
        v->num = (v->type == V_NULL) != (e->r != 0);
        v->type = V_INT;
        return;
    }
    eval(e->r, &b);
    if (e->op == N_AND || e->op == N_OR) {
        logic(e->op == N_OR, v, &b);
        return;
    }
    if (v->type == V_NULL || b.type == V_NULL || g_errno) {
        v->type = V_NULL;
        return;
    }
    if (e->op >= N_ADD && e->op <= N_MOD) {
        if (b.type == V_DEC)
            unsupported("arithmetic with AVG");
        arith(e->op, to_num(v), to_num(&b), v);
    }
    else
        compare(e->op, v, &b);
}

// ---- COUNT, SUM, MIN, MAX ----

static void agg_reset(void)
{
    int i;
    for (i = 0; i < g_st.nagg; i++) {
        g_agg[i].has = 0;
        g_agg[i].count = 0;
        g_agg[i].num = 0;
        g_agg[i].hi = 0;
    }
}

static void agg_step(void)              // the rows at hand count for all of them
{
    Node *e;
    Agg *g;
    Value v, cur;
    int i, c;
    for (i = 0; i < g_st.nagg && !g_errno; i++) {
        e = &g_node[(int)g_st.agg[i]];
        g = &g_agg[i];
        if (e->l == A_COUNT_ALL) {
            g->count++;
            continue;
        }
        if (e->tab && g_dup)            // (DISTINCT x): it had this x
            continue;
        eval(e->r, &v);
        if (v.type == V_NULL)
            continue;
        g->count++;
        if (e->l == A_AVG) {
            cur.num = to_num(&v);
            g->num = (i32)((u32)g->num + (u32)cur.num);
            g->hi += (cur.num < 0 ? -1 : 0) + ((u32)g->num < (u32)cur.num);
        } else if (e->l == A_SUM) {
            arith(N_ADD, g->num, to_num(&v), &cur);
            g->num = cur.num;
            g->type = V_INT;
        } else if (e->l != A_COUNT) {
            if (g->has) {
                cur.type = g->type;
                cur.num = g->num;
                cur.str = g->keep;
                cur.len = g->len;
                c = cmp_values(&v, &cur);
                if (c == 0 || (c < 0) != (e->l == A_MIN))
                    continue;
            }
            g->type = v.type;
            g->num = v.num;
            if (v.type == V_STR) {
                if (!g->keep)
                    g->keep = arena_get(256);
                if (!g->keep)
                    return;
                memcpy(g->keep, v.str, v.len);
                g->len = v.len;
            }
        }
        g->has = 1;
    }
}

// ---- tables and columns ----

static char g_dbname[NAMELEN + 1];

static const char *the_db(void)         // the database the statement is about, or 0
{
    if (g_st.dblen) {
        if (name_ok(g_st.db, g_st.dblen, g_dbname) < 0)
            return 0;
    } else
        strcpy(g_dbname, g_db);
    if (!g_dbname[0]) {
        fail(1046, "No database selected", 0);
        return 0;
    }
    if (!db_exists(g_dbname)) {
        fail(1049, "Unknown database '%s'", g_dbname);
        return 0;
    }
    return g_dbname;
}

static int open_tables(void)
{
    char name[NAMELEN + 1];
    const char *db = the_db();
    int t;
    if (!db)
        return -1;
    for (t = 0; t < g_st.ntab; t++)
        if (name_ok(g_st.tname[t], g_st.tlen[t], name) < 0 || tb_open(&g_tab[t], db, name) < 0)
            return -1;
    return 0;
}

static int by_heading(Node *e)          // HAVING n > 2: a name that AS gave to something in the answer
{
    SelItem *s;
    int i;
    for (i = 0; i < g_st.nsel; i++) {
        s = &g_st.sel[i];
        if (s->node >= 0 && s->len == e->len && cmp_str(s->name, s->len, e->str, e->len) == 0
            && g_node[s->node].op != N_COL) {
            *e = g_node[s->node];
            return 1;
        }
    }
    return 0;
}

static int bind(int ntab)               // every column that is named: found in one of the first ntab tables
{
    Node *e;
    const char *q;
    int i, t, c, qn, found;
    for (i = 0; i < g_nnodes; i++) {
        e = &g_node[i];
        if (e->op != N_COL || e->num < 0)
            continue;
        qn = (int)(e->num >> 16);
        q = e->str - (int)(e->num & 0xFFFF);
        found = 0;
        if (e->tab && !qn && by_heading(e))
            continue;
        for (t = 0; t < ntab; t++) {
            if (qn && cmp_str(q, qn, g_st.alias[t], g_st.alen[t]) != 0)
                continue;
            c = tb_column(&g_tab[t], e->str, e->len);
            if (c < 0)
                continue;
            if (found)
                return failn(1052, "Column '%s' in field list is ambiguous", e->str, e->len);
            found = 1;
            e->tab = t;
            e->l = c;
        }
        if (!found)
            return failn(1054, "Unknown column '%s' in 'field list'", e->str, e->len);
        e->num = -1;
    }
    return 0;
}

static int add_column(int node, const char *name, int len)
{
    if (g_ncol == MAXSEL)
        return unsupported("more than 16 columns in an answer");
    g_cnode[g_ncol] = node;
    g_cname[g_ncol] = name;
    g_clen[g_ncol] = len;
    g_ncol++;
    return 0;
}

static int positions(int *list, int n)  // ORDER BY 2: now that the * are spelled out, the second column
{
    char num[12];
    int i, p;
    for (i = 0; i < n; i++) {
        if (list[i] >= 0)
            continue;
        p = -1 - list[i];
        if (p > g_ncol)
            return failn(1054, "Unknown column '%s' in 'order clause'", num, fmt_num(p, num));
        list[i] = g_cnode[p - 1];
    }
    return 0;
}

static int columns(void)                // the list behind SELECT, with * spelled out
{
    SelItem *s;
    Node *e;
    Table *tb;
    int i, t, c, any;
    g_ncol = 0;
    for (i = 0; i < g_st.nsel; i++) {
        s = &g_st.sel[i];
        if (s->node >= 0) {
            if (add_column(s->node, s->name, s->len) < 0)
                return -1;
            continue;
        }
        any = 0;
        for (t = 0; t < g_st.ntab; t++) {
            if (s->len && cmp_str(s->name, s->len, g_st.alias[t], g_st.alen[t]) != 0)
                continue;
            any = 1;
            tb = &g_tab[t];
            for (c = 0; c < tb->ncols; c++) {
                if (g_nnodes == NNODES)
                    return unsupported("a statement with that many parts");
                e = &g_node[g_nnodes];
                e->op = N_COL;
                e->tab = t;
                e->l = c;
                e->num = -1;
                if (add_column(g_nnodes++, tb->col[c].name, strlen(tb->col[c].name)) < 0)
                    return -1;
            }
        }
        if (!any) {
            if (s->len)
                return failn(1051, "Unknown table '%s'", s->name, s->len);
            return fail(1096, "No tables used", 0);
        }
    }
    return 0;
}

static int node_type(int n, int *width) // what a column of the answer holds, and how wide it can be
{
    Node *e = &g_node[n];
    Column *k;
    *width = 11;
    switch (e->op) {
    case N_STR:
        *width = e->len;
        return V_STR;
    case N_NULL:
        *width = 4;
        return V_STR;
    case N_COL:
        k = &g_tab[(int)e->tab].col[(int)e->l];
        if (k->type == T_INT)
            return V_INT;
        *width = k->len;
        return V_STR;
    case N_VAR:
        if (ieq(e->str, e->len, "max_allowed_packet") || ieq(e->str, e->len, "autocommit")
            || ieq(e->str, e->len, "lower_case_table_names"))
            return V_INT;
        *width = 32;
        return V_STR;
    case N_FUNC:
        if (e->l >= FN_LENGTH)
            return V_INT;
        *width = 32;
        return V_STR;
    case N_AGG:
        if (e->l == A_AVG) {
            *width = 16;
            return V_DEC;
        }
        if (e->l == A_MIN || e->l == A_MAX)
            return node_type(e->r, width);
    }
    return V_INT;
}

static void heading(void)
{
    int i, type, width;
    g_out->begin(g_ncol);
    for (i = 0; i < g_ncol; i++) {
        type = node_type(g_cnode[i], &width);
        g_out->column(g_cname[i], g_clen[i], type, width);
    }
    g_out->columns_end();
}

static void heads(const char *h, int n) // the columns of an answer: n names, each ended by a 0
{
    g_out->begin(n);
    while (n--) {
        g_out->column(h, strlen(h), V_STR, 64);
        h += strlen(h) + 1;
    }
    g_out->columns_end();
}

static void text(const char *s)         // a cell with that text (32 characters at most: a copy, so that the
{                                       // texts written in calls stay in the code's bank, hdb.h)
    char b[33];
    Value v;
    v.type = V_STR;
    v.str = b;
    v.len = strlen(strcpy(b, s));
    g_out->cell(&v);
}

// ---- SELECT ----

static void as_text(Value *v, char *b)  // what AVG gave, as clients get it: 12.5000
{
    int f = v->len;
    int n = 0;
    int i;
    if (v->num < 0 || f < 0)
        b[n++] = '-';
    n += fmt_num(v->num < 0 ? (i32)(0 - (u32)v->num) : v->num, b + n);
    if (f < 0)
        f = -f;
    b[n] = '.';
    for (i = 4; i > 0; i--) {
        b[n + i] = '0' + f % 10;
        f = f / 10;
    }
    v->type = V_STR;
    v->str = b;
    v->len = n + 5;
}

static int emit(void)                   // the rows at hand are an answer. 1: no more are wanted
{
    Value v;
    char b[20];
    int i;
    if (g_st.having >= 0) {
        eval(g_st.having, &v);
        if (g_errno)
            return 1;
        if (!truth(&v))
            return 0;
    }
    if (g_skip > 0) {
        g_skip--;
        return 0;
    }
    if (g_left == 0)
        return 1;
    for (i = 0; i < g_ncol; i++) {
        eval(g_cnode[i], &v);
        if (g_errno)
            return 1;
        if (v.type == V_DEC)
            as_text(&v, b);
        g_out->cell(&v);
    }
    g_out->row_end();
    if (g_left > 0)
        g_left--;
    return g_left == 0;
}

static void swap_rows(void)
{
    char *p;
    int t;
    for (t = 0; t < MAXTABS; t++) {
        p = g_row[t];
        g_row[t] = g_alt[t];
        g_alt[t] = p;
    }
}

static void load(int i, char **rows)    // the rows of sorted answer i, read again
{
    int t;
    u16 slot;
    for (t = 0; t < g_st.ntab; t++) {
        slot = g_sort[i * g_st.ntab + t];
        if (slot == NOSLOT)             // (LEFT JOIN: a row without a partner)
            memset(rows[t], 255, g_tab[t].rowsize);
        else
            tb_fetch(&g_tab[t], slot, rows[t]);
    }
}

static int key_cmp(void)                // the answer in g_row against the one in g_alt
{
    Value a, b;
    int k, c;
    for (k = 0; k < g_nkeys && !g_errno; k++) {
        eval(g_keys[k], &a);
        swap_rows();
        eval(g_keys[k], &b);
        swap_rows();
        if (a.type == V_NULL || b.type == V_NULL)
            c = (a.type != V_NULL) - (b.type != V_NULL);        // NULL comes first
        else
            c = cmp_values(&a, &b);
        if (c)
            return g_desc && g_desc[k] ? -c : c;
    }
    return 0;
}

static void sort_add(void)              // put the answer at hand where it belongs among the others
{
    int lo = 0;
    int hi = g_nsort;
    int nt = g_st.ntab;
    int m, t, c;
    while (lo < hi) {
        m = (lo + hi) / 2;
        load(m, g_alt);
        if (g_errno)
            return;
        c = key_cmp();
        if (c == 0 && g_uniq)
            return;
        if (c < 0)
            hi = m;
        else
            lo = m + 1;
    }
    if (g_nsort == g_sortcap) {
        fail(1038, "Out of sort memory: too many rows to sort", 0);
        return;
    }
    memmove(g_sort + (lo + 1) * nt, g_sort + lo * nt, (g_nsort - lo) * nt * 2);
    for (t = 0; t < nt; t++)
        g_sort[lo * nt + t] = g_tab[t].pos - 1;
    g_nsort++;
}

static void visit(void)                 // a row, or a pair of rows, has been read
{
    Value v;
    if (g_st.where >= 0) {
        eval(g_st.where, &v);
        if (g_errno || !truth(&v))
            return;
    }
    if (g_mode == M_SORT)
        sort_add();
    else if (g_mode == M_AGG)
        agg_step();
    else if (emit())
        g_stop = 1;
}

// ---- which rows are read ----

static int by_key(int n, int t, int other)      // is node n "column of table t with an index = something" that is
{                                               // known before t is read? other: a table that is read before t, or -1
    Node *e = &g_node[n];
    Node *k, *v;
    int i, text;
    if (e->op != N_EQ)
        return 0;
    for (i = 0; i < 2; i++) {
        k = &g_node[(int)(i ? e->r : e->l)];
        v = &g_node[(int)(i ? e->l : e->r)];
        if (k->op != N_COL || k->tab != t || !ix_has(&g_tab[t], k->l))
            continue;
        text = g_tab[t].col[(int)k->l].type != T_INT;
        if (v->op == N_COL ? v->tab == other && (!text || g_tab[other].col[(int)v->l].type != T_INT)
            : v->op == N_STR || (v->op == N_INT && !text)) {    // (a string = a number compares as numbers)
            g_kcol[t] = k->l;
            g_kval[t] = i ? e->l : e->r;
            return 1;
        }
    }
    return 0;
}

static int key_in(int n, int t, int other)      // the same for the conditions that AND puts together in n
{
    g_kval[t] = -1;
    while (n >= 0 && g_node[n].op == N_AND) {
        if (by_key(g_node[n].r, t, other))
            return 1;
        n = g_node[n].l;
    }
    return n >= 0 && by_key(n, t, other);
}

static void plan(void)
{
    int inner;
    g_outer = g_st.left == 2;
    inner = !g_outer;
    g_kval[0] = -1;
    g_kval[1] = -1;
    if (g_st.ntab == 2) {
        if (g_st.left)
            key_in(g_st.on, inner, g_outer);
        else if (!key_in(g_st.where, inner, g_outer) && key_in(g_st.where, g_outer, inner)) {
            inner = g_outer;            // the first table has the index: the second one goes in front
            g_outer = !inner;
        }
        if (g_kval[inner] >= 0 && ix_open(&g_tab[inner]) < 0)
            g_kval[inner] = -1;
    }
    if (g_st.ntab && key_in(g_st.where, g_outer, -1) && ix_open(&g_tab[g_outer]) < 0)
        g_kval[g_outer] = -1;           // (no index at hand: all rows are read then)
    ix_close();
    if (g_errno == 1016)
        g_errno = 0;
}

static void again(int t)                // table t from its beginning
{
    Value v;
    if (g_kval[t] < 0) {
        tb_rewind(&g_tab[t]);
        return;
    }
    eval(g_kval[t], &v);
    ix_first(&g_tab[t], g_kcol[t], &v);
}

static int more(int t)
{
    return g_kval[t] < 0 ? tb_next(&g_tab[t], g_row[t]) : ix_next(&g_tab[t], g_row[t]);
}

static void scan(void)
{
    Value v;
    int a = g_outer;
    int b = !a;
    int hit;
    g_stop = 0;
    again(a);
    while (!g_stop && !g_errno && more(a) > 0) {
        if (g_st.ntab < 2) {
            visit();
            continue;
        }
        hit = 0;
        again(b);
        while (!g_stop && !g_errno && more(b) > 0) {
            if (g_st.left) {
                eval(g_st.on, &v);
                if (!truth(&v))
                    continue;
                hit = 1;
            }
            visit();
        }
        if (g_st.left && !hit && !g_stop && !g_errno) {         // no partner: NULLs in its place
            memset(g_row[b], 255, g_tab[b].rowsize);
            g_tab[b].pos = 0;
            visit();
        }
    }
}

static void groups(void)                // the sorted answers: one row for every run with the same keys
{
    int i, c;
    int all = g_nkeys;                  // the group's own, and behind them what (DISTINCT x) wants in order
    for (i = 0; i < g_nsort && !g_errno; i++) {
        load(i, g_alt);
        g_dup = 0;
        if (i > 0) {
            g_nkeys = g_st.ngroup;
            c = key_cmp();
            g_nkeys = all;
            if (c) {
                if (emit())
                    return;
                agg_reset();
            } else if (all > g_st.ngroup)
                g_dup = key_cmp() == 0;
        }
        swap_rows();
        agg_step();
    }
    if ((g_nsort || !g_st.ngroup) && !g_errno)
        emit();
}

static int same(int a, int b)           // do two nodes say the same?
{
    Node *x = &g_node[a];
    Node *y = &g_node[b];
    return a == b || (x->op == N_COL && y->op == N_COL && x->tab == y->tab && x->l == y->l);
}

static int same_keys(void)              // ORDER BY names what GROUP BY names?
{
    int i;
    if (g_st.norder != g_st.ngroup)
        return 0;
    for (i = 0; i < g_st.norder; i++)
        if (!same(g_st.order[i], g_st.group[i]))
            return 0;
    return 1;
}

static void add_key(int node, int desc)
{
    int i;
    for (i = 0; i < g_nkeys; i++)
        if (same(g_keys[i], node))
            return;
    g_keys[g_nkeys] = node;
    g_desc[g_nkeys++] = desc;
}

static int sort_keys(void)              // what the answers are sorted by, if by anything. -1: this cannot be done
{
    Node *e;
    int i, k;
    int x = -1;
    g_keys = (int *)arena_get((MAXKEYS + MAXSEL) * sizeof(int));
    g_desc = (int *)arena_get((MAXKEYS + MAXSEL) * sizeof(int));
    if (g_errno)
        return -1;
    g_nkeys = 0;
    g_uniq = 0;
    if (g_st.ngroup) {
        if (g_st.distinct)
            return unsupported("DISTINCT with GROUP BY");
        if (g_st.norder && !same_keys())
            return unsupported("ORDER BY other columns than those of GROUP BY");
        for (i = 0; i < g_st.ngroup; i++)
            add_key(g_st.group[i], g_st.norder ? g_st.desc[i] : 0);
        g_st.ngroup = g_nkeys;          // (GROUP BY a, a)
    } else if (!g_st.nagg) {
        for (i = 0; i < g_st.norder; i++) {
            for (k = 0; k < g_ncol && !same(g_cnode[k], g_st.order[i]); k++)
                ;
            if (g_st.distinct && k == g_ncol)
                return unsupported("ORDER BY what SELECT DISTINCT does not give");
            add_key(g_st.order[i], g_st.desc[i]);
        }
        if (g_st.distinct) {
            for (i = 0; i < g_ncol; i++)
                add_key(g_cnode[i], 0);
            g_uniq = 1;
        }
    }
    for (i = 0; i < g_st.nagg; i++) {   // COUNT(DISTINCT x): equal ones side by side
        e = &g_node[(int)g_st.agg[i]];
        if (!e->tab)
            continue;
        if (x >= 0 && !same(x, e->r))
            return unsupported("DISTINCT of two different things");
        x = e->r;
    }
    if (x >= 0) {
        k = g_nkeys;
        add_key(x, 0);
        g_uniq = 1;                     // (none twice, if nothing else wants all rows)
        for (i = 0; i < g_st.nagg; i++)
            if (!g_node[(int)g_st.agg[i]].tab)
                g_uniq = 0;
    }
    return 0;
}

static void explain(void)               // EXPLAIN SELECT: the tables in the order they are read, and by which index
{
    char h[88];
    char b[COLNAME];
    Table *t;
    Value v;
    int i, n;
    heads((char *)memcpy(h, "id\0select_type\0table\0type\0possible_keys\0key\0key_len\0ref\0rows\0Extra", 67), 10);
    for (i = 0; i < g_st.ntab; i++) {
        n = i ? !g_outer : g_outer;
        t = &g_tab[n];
        v.type = V_INT;
        v.num = 1;
        g_out->cell(&v);
        text("SIMPLE");
        v.type = V_STR;
        v.str = g_st.alias[n];
        v.len = g_st.alen[n];
        g_out->cell(&v);
        if (g_kval[n] < 0) {
            text("ALL");
            v.type = V_NULL;
            g_out->cell(&v);
            g_out->cell(&v);
        } else {
            text(t->col[g_kcol[n]].flags & (F_PRIMARY | F_UNIQUE) ? i ? "eq_ref" : "const" : "ref");
            if (ix_name(t, g_kcol[n], b) < 0)
                return;
            text(b);
            text(b);
            v.type = V_NULL;
        }
        g_out->cell(&v);
        if (g_kval[n] >= 0 && g_node[g_kval[n]].op == N_COL)
            text(g_tab[!n].col[(int)g_node[g_kval[n]].l].name);
        else if (g_kval[n] >= 0)
            text("const");
        else
            g_out->cell(&v);
        v.type = V_INT;
        v.num = t->nslots - t->nfree;
        g_out->cell(&v);
        text(i == 0 && g_nkeys ? "Using filesort" : g_st.where >= 0 ? "Using where" : "");
        g_out->row_end();
    }
    g_out->end();
}

static void do_select(void)
{
    Value v;
    int t, i, width;
    if (g_st.ntab && open_tables() < 0)
        return;
    if (bind(g_st.ntab) < 0 || columns() < 0 || positions(g_st.group, g_st.ngroup) < 0
        || positions(g_st.order, g_st.norder) < 0)
        return;
    if (sort_keys() < 0)
        return;
    plan();
    if (g_errno)
        return;
    if (g_st.explain) {
        explain();
        return;
    }
    memset(g_agg, 0, sizeof(g_agg));
    g_dup = 0;
    for (t = 0; t < g_st.ntab; t++) {
        g_row[t] = arena_get(g_tab[t].rowsize);
        if (g_nkeys)
            g_alt[t] = arena_get(g_tab[t].rowsize);
    }
    for (i = 0; i < g_st.nagg; i++)     // (room for MIN and MAX of strings, before the sort takes the rest)
        if (g_node[(int)g_st.agg[i]].l >= A_MIN && node_type(g_st.agg[i], &width) == V_STR)
            g_agg[i].keep = arena_get(256);
    if (g_nkeys && g_st.ntab) {
        g_sortcap = (ARENA - g_atop) / (2 * g_st.ntab);
        g_sort = (u16 *)arena_get(g_sortcap * 2 * g_st.ntab);
        g_nsort = 0;
    }
    if (g_errno)
        return;
    heading();
    g_skip = g_st.offset;
    g_left = g_st.limit;
    if (g_st.ntab == 0) {               // SELECT 1 + 1
        if (g_st.where >= 0)
            eval(g_st.where, &v);
        if (g_st.where < 0 || truth(&v))
            emit();
    } else {
        for (t = 0; t < g_st.ntab; t++)
            memset(g_row[t], 255, g_tab[t].rowsize);    // no row yet: every column NULL
        g_mode = g_nkeys ? M_SORT : g_st.nagg ? M_AGG : M_EMIT;
        if (g_left != 0 || g_mode != M_EMIT)
            scan();
        if (g_errno)
            return;
        if (g_nkeys && (g_st.ngroup || g_st.nagg))
            groups();
        else if (g_nkeys) {
            for (i = 0; i < g_nsort && !g_errno; i++) {
                load(i, g_row);
                if (emit())
                    break;
            }
        } else if (g_st.nagg)
            emit();
    }
    if (!g_errno)
        g_out->end();
}

// ---- INSERT, UPDATE, DELETE ----

static int set_columns(Table *t, char *map)     // the columns that are named: their numbers
{
    int i, j;
    for (i = 0; i < g_st.nset; i++) {
        map[i] = tb_column(t, g_st.setcol[i], g_st.setlen[i]);
        if (map[i] == 255)
            return failn(1054, "Unknown column '%s' in 'field list'", g_st.setcol[i], g_st.setlen[i]);
        for (j = 0; j < i; j++)
            if (map[j] == map[i])
                return failn(1110, "Column '%s' specified twice", g_st.setcol[i], g_st.setlen[i]);
    }
    return 0;
}

static void do_insert(void)
{
    Table *t = &g_tab[0];
    Value v;
    char map[MAXCOLS];
    char *row, *other;
    unsigned slot;
    u32 first = 0;
    u32 count = 0;
    int n, r, i, c;
    if (open_tables() < 0 || bind(0) < 0 || set_columns(t, map) < 0)
        return;
    n = g_st.nset;
    if (!n)
        for (n = 0; n < t->ncols; n++)
            map[n] = n;
    if (g_st.percol != n) {
        fail(1136, "Column count doesn't match value count at row 1", 0);
        return;
    }
    row = arena_get(t->rowsize);
    other = arena_get(t->rowsize);
    if (g_errno || ix_begin(t) < 0)
        return;
    for (r = 0; r * n < g_st.nvals && !g_errno; r++) {
        row_clear(t, row);
        row[1] = 255;                   // every column NULL until it gets a value
        row[2] = 255;
        for (i = 0; i < n && !g_errno; i++) {
            eval(g_st.vals[r * n + i], &v);
            c = map[i];
            if ((t->col[c].flags & F_AUTOINC) && (v.type == V_NULL || (v.type == V_INT && v.num == 0)))
                continue;               // the table counts for itself
            row_put(t, row, c, &v, r + 1);
        }
        for (c = 0; c < t->ncols && !g_errno; c++) {
            if (t->col[c].flags & F_AUTOINC) {
                row_get(t, row, c, &v);
                if (v.type == V_NULL) {
                    v.type = V_INT;
                    v.num = t->autoinc;
                    row_put(t, row, c, &v, r + 1);
                    if (!first)
                        first = (u32)v.num;
                }
                if (v.num >= t->autoinc)
                    t->autoinc = v.num + 1;
            } else if ((t->col[c].flags & F_NOTNULL) && (row[1 + (c >> 3)] & (1 << (c & 7))))
                fail(1364, "Field '%s' doesn't have a default value", t->col[c].name);
        }
        if (g_errno || tb_place(t, row, NOSLOT, other, &slot) < 0)
            break;
        if (slot < t->nslots)
            t->nfree--;
        if (tb_store(t, slot, row) < 0 || ix_put(t, slot, 0, row) < 0)
            break;
        count++;
    }
    if (count || first)
        tb_sync(t);
    ix_end(t);
    if (first)
        g_insert_id = first;
    if (!g_errno)
        g_out->ok(count, first);
}

static void do_modify(void)             // UPDATE and DELETE
{
    Table *t = &g_tab[0];
    Value v;
    char map[MAXCOLS];
    char *row, *nw, *other;
    unsigned slot, unused;
    u32 count = 0;
    int i;
    int keyed = 0;
    if (open_tables() < 0 || bind(1) < 0 || set_columns(t, map) < 0)
        return;
    plan();
    if (g_errno || ix_begin(t) < 0)
        return;
    for (i = 0; i < g_st.nset; i++)
        if (t->col[(int)map[i]].flags & (F_PRIMARY | F_UNIQUE))
            keyed = 1;
    row = arena_get(t->rowsize);
    nw = arena_get(t->rowsize);
    other = arena_get(t->rowsize);
    if (g_errno)
        return;
    g_row[0] = row;
    again(0);
    while (!g_errno && (g_st.limit < 0 || count < (u32)g_st.limit) && more(0) > 0) {
        slot = t->pos - 1;
        if (g_st.where >= 0) {
            eval(g_st.where, &v);
            if (g_errno || !truth(&v))
                continue;
        }
        if (g_st.kind == S_DELETE) {
            row[0] = 0;
            if (tb_store(t, slot, row) < 0 || ix_put(t, slot, row, 0) < 0)
                break;
            t->nfree++;
            count++;
            continue;
        }
        memcpy(nw, row, t->rowsize);
        g_row[0] = nw;                  // SET a = a + 1, b = a: b gets the new a, as in MariaDB
        for (i = 0; i < g_st.nset && !g_errno; i++) {
            eval(g_st.setval[i], &v);
            row_put(t, nw, map[i], &v, (int)count + 1);
        }
        g_row[0] = row;
        if (g_errno || memcmp(nw, row, t->rowsize) == 0)
            continue;                   // (a row that stays as it is does not count)
        if (keyed && tb_place(t, nw, slot, other, &unused) < 0)
            break;
        if (tb_store(t, slot, nw) < 0 || ix_put(t, slot, row, nw) < 0)
            break;
        count++;
    }
    if (g_st.kind == S_DELETE && count)
        tb_sync(t);
    ix_end(t);
    if (!g_errno)
        g_out->ok(count, 0);
}

// ---- databases, tables, lists ----

static int unlike(const char *s)        // SHOW ... LIKE 'pattern': is this name left out?
{
    return g_st.str && !like(s, strlen(s), g_st.str, g_st.slen);
}

static void names(const char *dir, int dirs, const char *head)  // what a directory holds, in order
{
    char path[PATHLEN + 20];
    char name[20];
    char *list = g_arena + g_atop;
    int n = 0;
    int i;
    int full = !dirs && g_st.full;      // SHOW FULL TABLES: and what each is
    int d = pf_opendir(dir);
    if (d >= 0) {
        while (pf_readdir(d, name) && (n + 1) * 16 <= ARENA - g_atop) {
            strcpy(path, dir);
            strcat(path, "/");
            strcat(path, name);
            if (name[0] == '.' || pf_isdir(path) != dirs || unlike(name))
                continue;
            for (i = n; i > 0 && strcmp(name, list + (i - 1) * 16) < 0; i--)
                memcpy(list + i * 16, list + (i - 1) * 16, 16);
            strcpy(list + i * 16, name);
            n++;
        }
        pf_closedir(d);
    }
    if (full)                           // (the head is in a buffer then, with room behind it)
        strcpy((char *)head + strlen(head) + 1, "Table_type");
    heads(head, 1 + full);
    for (i = 0; i < n; i++) {
        text(list + i * 16);
        if (full)
            text("BASE TABLE");
        g_out->row_end();
    }
    g_out->end();
}

static void do_describe(void)           // DESCRIBE, SHOW [FULL] COLUMNS
{
    Table *t = &g_tab[0];
    Column *k;
    Value v;
    char type[16];
    int c;
    int full = g_st.full;
    char h[72];                         // (memcpy: the texts stay in the code's bank)
    if (open_tables() < 0)
        return;
    if (full)
        heads((char *)memcpy(h, "Field\0Type\0Collation\0Null\0Key\0Default\0Extra\0Privileges\0Comment", 63), 9);
    else
        heads((char *)memcpy(h, "Field\0Type\0Null\0Key\0Default\0Extra", 34), 6);
    v.type = V_NULL;
    for (c = 0; c < t->ncols; c++) {
        k = &t->col[c];
        if (unlike(k->name))
            continue;
        text(k->name);
        if (k->type == T_INT)
            strcpy(type, "int(11)");
        else {
            strcpy(type, k->type == T_CHAR ? "char(" : "varchar(");
            fmt_num(k->len, type + strlen(type));
            strcat(type, ")");
        }
        text(type);
        if (full) {
            if (k->type == T_INT)
                g_out->cell(&v);
            else
                text("latin1_swedish_ci");
        }
        text(k->flags & F_NOTNULL ? "NO" : "YES");
        text(k->flags & F_PRIMARY ? "PRI" : k->flags & F_UNIQUE ? "UNI" : k->flags & F_INDEX ? "MUL" : "");
        g_out->cell(&v);
        text(k->flags & F_AUTOINC ? "auto_increment" : "");
        if (full) {
            text("select,insert,update,references");
            text("");
        }
        g_out->row_end();
    }
    g_out->end();
}

static void do_vars(void)               // SHOW VARIABLES; and SHOW STATUS, ENGINES ...: of those, no rows
{
    char b[108];
    Node e;
    Value v;
    char *p = (char *)memcpy(b, "Variable_name\0Value", 20);
    heads(p, 2);
    memcpy(b + 20, "autocommit\0lower_case_table_names\0max_allowed_packet\0sql_mode\0version\0version_comment\0",
           87);                         // (a 0 more behind the last: the end)
    for (p += 20; *p && g_st.kind == S_SHOW_VARS; p += e.len + 1) {
        e.str = p;
        e.len = strlen(p);
        if (unlike(p))
            continue;
        text(p);
        variable(&e, &v);
        g_out->cell(&v);
        g_out->row_end();
    }
    g_out->end();
}

static void index_names(const char *db, const char *name)       // KEY name (column) in CREATE TABLE
{
    Table *t = &g_tab[0];
    int c;
    for (c = 0; c < t->ncols; c++)
        if (g_st.setlen[c]) {
            if (t->fd < 0 && tb_open(t, db, name) < 0)
                return;
            ix_rename(t, c, g_st.setcol[c], g_st.setlen[c]);
        }
}

static void index_row(Table *t, int c)  // a row of SHOW INDEX, as MariaDB has it
{
    char b[COLNAME];
    Value v;
    if (ix_name(t, c, b) < 0)
        return;
    text(t->name);
    text(t->col[c].flags & (F_PRIMARY | F_UNIQUE) ? "0" : "1");
    text(b);
    text("1");
    text(t->col[c].name);
    text("A");
    v.type = V_INT;
    v.num = t->nslots - t->nfree;
    g_out->cell(&v);
    v.type = V_NULL;
    g_out->cell(&v);
    g_out->cell(&v);
    text(t->col[c].flags & F_NOTNULL ? "" : "YES");
    text("HASH");
    text("");
    text("");
    g_out->row_end();
}

static int index_named(Table *t)        // the column whose index has the statement's name, or -1
{
    char b[COLNAME];
    int c;
    for (c = 0; c < t->ncols && !g_errno; c++)
        if (ix_has(t, c) && ix_name(t, c, b) == 0 && ieq(g_st.str, g_st.slen, b))
            return c;
    return -1;
}

static void do_index(void)              // CREATE INDEX, DROP INDEX, SHOW INDEX
{
    Table *t = &g_tab[0];
    Value v;
    char *row, *other;
    char h[132];
    unsigned s;
    int c, flag;
    if (open_tables() < 0)
        return;
    if (g_st.kind == S_SHOW_INDEX) {
        heads((char *)memcpy(h, "Table\0Non_unique\0Key_name\0Seq_in_index\0Column_name\0Collation\0Cardinality\0"
                             "Sub_part\0Packed\0Null\0Index_type\0Comment\0Index_comment", 127), 13);
        for (flag = 1; flag >= 0; flag--)               // the primary key first
            for (c = 0; c < t->ncols && !g_errno; c++)
                if (ix_has(t, c) && ((t->col[c].flags & F_PRIMARY) != 0) == flag)
                    index_row(t, c);
        g_out->end();
        return;
    }
    if (g_st.kind == S_DROP_INDEX) {
        c = index_named(t);
        if (c < 0) {
            if (!g_errno)
                failn(1091, "Can't DROP INDEX '%s'; check that it exists", g_st.str, g_st.slen);
            return;
        }
        if (t->col[c].flags & F_PRIMARY) {
            unsupported("dropping the primary key");
            return;
        }
        ix_rename(t, c, "", 0);
        t->col[c].flags &= 255 - F_UNIQUE - F_INDEX;
    } else {
        c = tb_column(t, g_st.setcol[0], g_st.setlen[0]);
        if (c < 0) {
            failn(1072, "Key column '%s' doesn't exist in table", g_st.setcol[0], g_st.setlen[0]);
            return;
        }
        if (g_st.slen >= COLNAME) {
            failn(1059, "Identifier name '%s' is too long", g_st.str, g_st.slen);
            return;
        }
        if (index_named(t) >= 0)
            failn(1061, "Duplicate key name '%s'", g_st.str, g_st.slen);
        else if (ix_has(t, c))
            unsupported("two indexes of one column");
        flag = g_st.full ? F_UNIQUE : F_INDEX;
        t->col[c].flags |= flag;
        if (!g_errno && ix_room(t) < t->nslots)
            fail(1114, "The table '%s' is full", t->name);
        ix_close();                     // (the file is made anew: it lacks this one)
        if (g_errno || ix_rename(t, c, g_st.str, g_st.slen) < 0)
            return;
        if (g_st.full) {                // UNIQUE: is it?
            row = arena_get(t->rowsize);
            other = arena_get(t->rowsize);
            for (s = 0; s < t->nslots && !g_errno; s++) {
                if (tb_fetch(t, s, row) < 0 || !row[0])
                    continue;
                row_get(t, row, c, &v);
                if (v.type != V_NULL && ix_find(t, c, &v, s, other) > 0)
                    duplicate(t, c, &v);
            }
            if (g_errno)                // (the file has one too many now, and is made again when it is wanted)
                return;
        }
    }
    if (tb_flags(t, c) < 0)
        return;
    for (c = 0; c < t->ncols && !ix_has(t, c); c++)
        ;
    if (c == t->ncols)
        ix_unlink_file(t);
    if (!g_errno)
        g_out->ok(0, 0);
}

static void do_tables(void)             // CREATE TABLE, DROP TABLE, SHOW TABLES
{
    char path[PATHLEN];
    char name[NAMELEN + 1];
    char head[NAMELEN + 24];            // Tables_in_db, a 0, Table_type
    unsigned size;
    int there;
    const char *db = the_db();
    if (!db)
        return;
    if (g_st.kind == S_SHOW_TABLES) {
        db_path(path, db, 0);
        strcpy(head, "Tables_in_");
        strcat(head, db);
        names(path, 0, head);
        return;
    }
    if (name_ok(g_st.tname[0], g_st.tlen[0], name) < 0)
        return;
    db_path(path, db, name);
    there = pf_size(path, &size) == 0;
    if (g_st.kind == S_CREATE_TABLE) {
        if (there && !g_st.ifexists)
            fail(1050, "Table '%s' already exists", name);
        else if (!there && tb_create(db, name, &g_tab[0]) == 0)
            index_names(db, name);
    } else if (there) {
        pf_unlink(path);
        strcpy(g_tab[0].name, name);
        g_tab[0].db = db;
        ix_unlink_file(&g_tab[0]);
    } else if (!g_st.ifexists) {
        strcpy(path, db);
        strcat(path, ".");
        strcat(path, name);
        fail(1051, "Unknown table '%s'", path);
    }
    if (!g_errno)
        g_out->ok(0, 0);
}

static void do_databases(void)          // CREATE DATABASE, DROP DATABASE, USE
{
    char path[PATHLEN];
    char file[PATHLEN + 20];
    char name[20];
    char table[20];
    int there, d;
    u32 n = 0;
    if (name_ok(g_st.db, g_st.dblen, name) < 0)
        return;
    db_path(path, name, 0);
    there = pf_isdir(path);
    if (g_st.kind == S_USE) {
        if (there)
            strcpy(g_db, name);
        else
            fail(1049, "Unknown database '%s'", name);
    } else if (g_st.kind == S_CREATE_DB) {
        if (there && !g_st.ifexists)
            fail(1007, "Can't create database '%s'; database exists", name);
        else if (!there && pf_mkdir(path) < 0)
            fail(1006, "Can't create database '%s'", name);
        n = !there;
    } else if (!there) {
        if (!g_st.ifexists)
            fail(1008, "Can't drop database '%s'; database doesn't exist", name);
    } else {
        for (;;) {                      // its tables first: one at a time, the directory changes under us
            d = pf_opendir(path);
            if (d < 0 || !pf_readdir(d, table))
                break;
            pf_closedir(d);
            strcpy(file, path);
            strcat(file, "/");
            strcat(file, table);
            if (pf_unlink(file) < 0)
                break;
            n += table[0] != '.';       // (an index file goes with its table)
            d = -1;
        }
        if (d >= 0)
            pf_closedir(d);
        if (pf_rmdir(path) < 0)
            fail(1010, "Error dropping database (can't rmdir '%s')", name);
        if (strcmp(g_db, name) == 0)
            g_db[0] = 0;
    }
    if (!g_errno)
        g_out->ok(n, 0);
}

// ---- who may come in: <data>/hdb.users, a line "name:" and 40 hex digits for every user ----

static int users_load(char **buf)       // the file in memory, a 0 behind it: its length
{
    char path[PATHLEN];
    unsigned size;
    char *b;
    int fd;
    int n = 0;
    strcpy(path, g_data);
    strcat(path, "/hdb.users");
    if (pf_size(path, &size) < 0)
        size = 0;
    if (size > 1200)
        size = 1200;
    b = arena_get(size + 80);
    if (!b)
        return -1;
    if (size) {
        fd = pf_open(path, PF_READ);
        if (fd >= 0) {
            n = pf_read(fd, b, size);
            pf_close(fd);
        }
    }
    if (n < 0)
        n = 0;
    b[n] = 0;
    *buf = b;
    return n;
}

static char *user_line(char *b, const char *name, int len)
{
    while (*b) {
        if (memcmp(b, name, len) == 0 && b[len] == ':')
            return b;
        while (*b && *b != 10)
            b++;
        if (*b)
            b++;
    }
    return 0;
}

static int hex(int c)
{
    return c <= '9' ? c - '0' : (c & 15) + 9;
}

int user_hash(const char *name, char *hash)
{
    char *b, *l;
    int i;
    int r = -1;
    int save = g_atop;
    int n = users_load(&b);
    if (n <= 0)
        r = strcmp(name, "root") == 0 ? 0 : -1;        // nothing set up yet: root, and no password
    else {
        l = user_line(b, name, strlen(name));
        if (l) {
            l += strlen(name) + 1;
            r = 0;
            if (*l != 10 && *l != 0) {
                for (i = 0; i < 20; i++)
                    hash[i] = (hex(l[2 * i]) << 4) | hex(l[2 * i + 1]);
                r = 1;
            }
        }
    }
    g_atop = save;
    return r;
}

static const char *g_digits = "0123456789ABCDEF";

static void do_users(void)              // SET PASSWORD, CREATE USER, DROP USER
{
    char path[PATHLEN];
    char h1[20], h2[20];
    const char *name = g_user;
    char *b, *l, *e;
    int i, fd;
    int len = strlen(g_user);
    int n = users_load(&b);
    if (n < 0)
        return;
    if (g_st.tlen[0]) {
        name = g_st.tname[0];
        len = g_st.tlen[0];
    }
    if (len > 16 || g_st.slen > 55) {
        unsupported("names over 16 and passwords over 55 characters");
        return;
    }
    if (n == 0 && !ieq(name, len, "root")) {    // the first line written: root stays
        strcpy(b, "root:\n");
        n = 6;
    }
    l = user_line(b, name, len);
    if (l) {                            // the old line goes
        for (e = l; *e && *e != 10; e++)
            ;
        if (*e)
            e++;
        memmove(l, e, b + n + 1 - e);
        n -= e - l;
    } else if (g_st.kind == S_DROP_USER) {
        failn(1396, "Operation DROP USER failed for '%s'", name, len);
        return;
    }
    if (g_st.kind != S_DROP_USER) {
        memcpy(b + n, name, len);
        n += len;
        b[n++] = ':';
        if (g_st.slen) {                // what MariaDB keeps too: SHA1 of the SHA1 of the password
            sha1(g_st.str, g_st.slen, h1);
            sha1(h1, 20, h2);
            for (i = 0; i < 20; i++) {
                b[n++] = g_digits[(h2[i] >> 4) & 15];
                b[n++] = g_digits[h2[i] & 15];
            }
        }
        b[n++] = 10;
    }
    strcpy(path, g_data);
    strcat(path, "/hdb.users");
    fd = pf_open(path, PF_CREATE);
    if (fd < 0 || pf_write(fd, b, n) != n)
        fail(1004, "Can't write the file of users in '%s'", g_data);
    if (fd >= 0)
        pf_close(fd);
    if (!g_errno)
        g_out->ok(0, 0);
}

void execute(Out *out)
{
    int nodes = g_nnodes;
    g_out = out;
    g_atop = 0;
    switch (g_st.kind) {
    case S_SELECT: do_select(); break;
    case S_INSERT: do_insert(); break;
    case S_UPDATE:
    case S_DELETE: do_modify(); break;
    case S_CREATE_TABLE:
    case S_DROP_TABLE:
    case S_SHOW_TABLES: do_tables(); break;
    case S_CREATE_DB:
    case S_DROP_DB:
    case S_USE: do_databases(); break;
    case S_SHOW_DBS: names(g_data, 1, "Database"); break;
    case S_DESCRIBE: do_describe(); break;
    case S_SHOW_VARS:
    case S_SHOW_NONE: do_vars(); break;
    case S_SHOW_INDEX:
    case S_CREATE_INDEX:
    case S_DROP_INDEX: do_index(); break;
    case S_SET_PASSWORD:
    case S_DROP_USER: do_users(); break;
    default: out->ok(0, 0); break;
    }
    ix_close();
    tb_close(&g_tab[0]);
    tb_close(&g_tab[1]);
    g_nnodes = nodes;
}

void run(char *sql, Out *out)
{
    if (parse(sql) == 0)
        execute(out);
    if (g_errno)
        out->error(g_errno, g_errmsg);
}
