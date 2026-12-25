// sql.cpp - reading a statement: the text becomes g_st and the nodes of its
// expressions. Nothing is done yet: a statement with a mistake changes nothing.
#include "hdb.h"

enum { TK_EOF = 0, TK_IDENT = 256, TK_NUM, TK_STR, TK_VAR, TK_LE, TK_GE, TK_NE, TK_KW = 300 };

enum {
    K_SELECT, K_FROM, K_WHERE, K_INSERT, K_INTO, K_VALUES, K_UPDATE, K_SET, K_DELETE, K_CREATE, K_DROP, K_TABLE,
    K_DATABASE, K_DATABASES, K_TABLES, K_SHOW, K_USE, K_DESCRIBE, K_DESC, K_ASC, K_AND, K_OR, K_NOT, K_NULL, K_IS,
    K_LIKE, K_ORDER, K_BY, K_LIMIT, K_INT, K_INTEGER, K_VARCHAR, K_CHAR, K_PRIMARY, K_KEY, K_UNIQUE, K_AS, K_JOIN,
    K_INNER, K_ON, K_IF, K_EXISTS, K_GROUP, K_DIV, K_MOD, K_IN, K_BETWEEN, K_DEFAULT, K_TRUE, K_FALSE, K_EXPLAIN,
    K_CROSS, K_LEFT, K_DISTINCT, K_HAVING, K_RIGHT, K_OUTER,
    K_OFFSET, K_AUTO_INCREMENT, K_COUNT, K_SUM, K_MIN, K_MAX, K_AVG, K_COLUMNS, K_FIELDS, K_SCHEMA, K_SCHEMAS,
    K_USER, K_PASSWORD, K_FOR, K_IDENTIFIED, K_BEGIN, K_START, K_TRANSACTION, K_COMMIT, K_ROLLBACK, K_NAMES, K_WORK,
    K_FULL, K_SESSION, K_GLOBAL, K_VARIABLES,                   // SHOW [FULL | SESSION | GLOBAL] ...
    K_STATUS, K_ENGINES, K_CHARSET, K_CHARACTER, K_COLLATION,   // SHOWs that answer without rows
    K_INDEX, K_INDEXES, K_KEYS, K_TRIGGERS, K_PROCEDURE, K_FUNCTION
};

Node g_node[NNODES];
int g_nnodes;
Stmt g_st;
char g_sqlbuf[SQLMAX + 8];
int g_params;                           // a ? stands for a value: in a statement that is prepared, not done

static char *g_sql;                     // the statement
static char *lx;                        // what of it is still to be read
static int tk;                          // the token at hand,
static char *tks;                       // where it begins in the text,
static char *tkp;                       // where its own characters are,
static int tkn;                         // how long,
static i32 tkv;                         // and the value of a number
static int depth;                       // brackets inside brackets
static char g_high[NNODES];             // of every node: the nodes below it, and itself

static int syntax(void)
{
    return failn(1064, "You have an error in your SQL syntax; check the manual that corresponds to your HellenDB "
                 "server version for the right syntax to use near '%s' at line 1", tks, 48);
}

int unsupported(const char *what)
{
    return fail(1235, "This version of HellenDB doesn't yet support '%s'", what);
}

int word_of(const char *p, int n, const char *w)        // which of the words, each with a blank behind it: or -1
{
    int k = 0;
    int i, j, c;
    while (*w) {
        for (i = 0; w[i] != ' '; i++)
            ;
        if (i == n) {
            for (j = 0; j < n; j++) {
                c = p[j];
                if (c >= 'A' && c <= 'Z')
                    c += 32;
                if (c != w[j])
                    break;
            }
            if (j == n)
                return k;
        }
        w += i + 1;
        k++;
    }
    return -1;
}

// The words of the language, in the order of the K_ numbers above. The ones
// from "offset" on are also good as names (a column called count or user).
static int keyword(const char *p, int n)        // its K_ number, or -1
{
    return word_of(p, n,
        "select from where insert into values update set delete create drop table database databases tables show "
        "use describe desc asc and or not null is like order by limit int integer varchar char primary key unique "
        "as join inner on if exists group div mod in between default true false explain cross left distinct having "
        "right outer "
        "offset auto_increment count sum min max avg columns fields schema schemas user password for identified "
        "begin start transaction commit rollback names work full session global variables status engines charset "
        "character collation index indexes keys triggers procedure function ");
}

static void next(void)
{
    char *o;
    int c, q, k;
    for (;;) {                          // blanks and comments
        c = *lx;
        if (c == ' ' || c == 9 || c == 10 || c == 13 || c == 26)
            lx++;
        else if (c == '#' || (c == '-' && lx[1] == '-' && (lx[2] == ' ' || lx[2] == 0))) {
            while (*lx && *lx != 10)
                lx++;
        } else if (c == '/' && lx[1] == '*') {
            lx += 2;
            while (*lx && !(lx[0] == '*' && lx[1] == '/'))
                lx++;
            if (*lx)
                lx += 2;
        } else
            break;
    }
    tks = tkp = lx;
    tkn = 0;
    if (c == 0) {
        tk = TK_EOF;
        return;
    }
    if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_') {
        while ((*lx >= 'a' && *lx <= 'z') || (*lx >= 'A' && *lx <= 'Z') || (*lx >= '0' && *lx <= '9') || *lx == '_'
               || *lx == '$')
            lx++;
        tkn = lx - tkp;
        k = keyword(tkp, tkn);
        tk = k < 0 ? TK_IDENT : TK_KW + k;
        return;
    }
    if (c >= '0' && c <= '9') {
        while (*lx >= '0' && *lx <= '9')
            lx++;
        tkn = lx - tkp;
        tk = TK_NUM;
        if (*lx == '.' || str_num(tkp, tkn, &tkv) != 1)
            unsupported("numbers that are not 32 bit integers");
        return;
    }
    if (c == '`') {                     // a name in backquotes
        tkp = ++lx;
        while (*lx && *lx != '`')
            lx++;
        tkn = lx - tkp;
        if (*lx)
            lx++;
        tk = TK_IDENT;
        return;
    }
    if (c == '\'' || c == '"') {        // a string: made ready where it stands
        q = c;
        o = tkp = ++lx;
        for (;;) {
            c = *lx;
            if (c == 0) {
                tk = TK_EOF;
                syntax();
                return;
            }
            lx++;
            if (c == q) {
                if (*lx != q)
                    break;
                lx++;                   // '' is one '
            } else if (c == '\\' && *lx) {
                c = *lx++;
                if (c == 'n')
                    c = 10;
                else if (c == 't')
                    c = 9;
                else if (c == 'r')
                    c = 13;
                else if (c == '0')
                    c = 0;
                else if (c == '%' || c == '_')
                    *o++ = '\\';        // these two keep their backslash: LIKE looks for it
            }
            *o++ = c;
        }
        tkn = o - tkp;
        while (o < lx - 1)
            *o++ = ' ';                 // (what the escapes left over)
        tk = TK_STR;
        return;
    }
    if (c == '@' && lx[1] == '@') {     // a system variable: @@name, @@session.name
        lx += 2;
        tkp = lx;
        while ((*lx >= 'a' && *lx <= 'z') || (*lx >= 'A' && *lx <= 'Z') || *lx == '_' || *lx == '.') {
            if (*lx == '.')
                tkp = lx + 1;
            lx++;
        }
        tkn = lx - tkp;
        tk = TK_VAR;
        return;
    }
    lx++;
    tk = c;
    if (c == '<' && *lx == '=')
        tk = TK_LE;
    else if (c == '>' && *lx == '=')
        tk = TK_GE;
    else if ((c == '<' && *lx == '>') || (c == '!' && *lx == '='))
        tk = TK_NE;
    if (tk != c)
        lx++;
}

static int got(int t)                   // that token? Then on to the next
{
    if (tk != t)
        return 0;
    next();
    return 1;
}

static int gotk(int k)
{
    return got(TK_KW + k);
}

static int want(int t)
{
    if (got(t))
        return 0;
    return syntax();
}

static int wantk(int k)
{
    return want(TK_KW + k);
}

static int is_name(void)
{
    return tk == TK_IDENT || tk >= TK_KW + K_OFFSET;
}

static int name(const char **p, int *n)
{
    if (!is_name())
        return syntax();
    *p = tkp;
    *n = tkn;
    next();
    return 0;
}

static int then_bracket(void)           // is the next thing a ( ?
{
    char *p = lx;
    while (*p == ' ')
        p++;
    return *p == '(';
}

static int too_deep(void)               // the stack of a CPC is some hundred bytes
{
    return fail(1436, "Thread stack overrun: the expression is too deep for HellenDB", 0);
}

static int node(int op, int l, int r)
{
    Node *e;
    int h = 1;
    if (g_errno)
        return -1;
    if (g_nnodes == NNODES) {
        unsupported("a statement with that many parts");
        return -1;
    }
    if (op >= N_ADD) {                  // how many are on top of each other: eval() goes that deep
        h = g_high[l] + 1;
        if (op != N_NEG && op != N_NOT && op != N_ISNULL && g_high[r] >= h)
            h = g_high[r] + 1;
    } else if ((op == N_FUNC && l == FN_LENGTH) || (op == N_AGG && l != A_COUNT_ALL))
        h = g_high[r] + 1;
    if (h > MAXHIGH)
        return too_deep();
    g_high[g_nnodes] = h;
    e = &g_node[g_nnodes];
    e->op = op;
    e->l = l;
    e->r = r;
    e->tab = 0;
    e->num = 0;
    e->str = 0;
    e->len = 0;
    return g_nnodes++;
}

static int expr(void);

static int column(const char *p, int n)         // a column, with the table's name in front or without
{
    const char *q = p;
    int qn = n;
    int e = node(N_COL, 0, 0);
    if (e < 0)
        return -1;
    if (got('.')) {                     // table.column: how long the table's name is, and how far back
        if (name(&p, &n) < 0)
            return -1;
        g_node[e].num = ((i32)qn << 16) | (i32)(p - q);
    }
    g_node[e].str = p;
    g_node[e].len = n;
    return e;
}

static int aggregate(int fn)
{
    int e, distinct;
    int arg = 0;
    next();
    if (want('(') < 0)
        return -1;
    distinct = gotk(K_DISTINCT);        // COUNT(DISTINCT x): every value once
    if (fn == A_COUNT && !distinct && got('*'))
        fn = A_COUNT_ALL;
    else
        arg = expr();
    if (arg < 0 || want(')') < 0)
        return -1;
    if (g_st.nagg == MAXAGG) {
        unsupported("more than 4 aggregate functions in a statement");
        return -1;
    }
    e = node(N_AGG, fn, arg);
    if (e < 0)
        return -1;
    g_node[e].num = g_st.nagg;
    g_node[e].tab = distinct && fn < A_MIN;     // (of the smallest and the largest it is all the same)
    g_st.agg[g_st.nagg++] = e;
    return e;
}

static int function(const char *p, int n)
{
    int fn = 0;
    int arg = 0;
    if (ieq(p, n, "database") || ieq(p, n, "schema"))
        fn = FN_DATABASE;
    else if (ieq(p, n, "version"))
        fn = FN_VERSION;
    else if (ieq(p, n, "user") || ieq(p, n, "current_user"))
        fn = FN_USER;
    else if (ieq(p, n, "length") || ieq(p, n, "char_length"))
        fn = FN_LENGTH;
    else if (ieq(p, n, "connection_id"))
        fn = FN_CONNECTION_ID;
    else if (ieq(p, n, "last_insert_id"))
        fn = FN_LAST_INSERT_ID;
    else {
        failn(1305, "FUNCTION %s does not exist", p, n);
        return -1;
    }
    next();                             // the (
    if (fn == FN_LENGTH)
        arg = expr();
    if (arg < 0 || want(')') < 0)
        return -1;
    return node(N_FUNC, fn, arg);
}

static int primary(void)
{
    const char *p;
    int n, e;
    if (g_errno)
        return -1;
    switch (tk) {
    case TK_NUM:
        e = node(N_INT, 0, 0);
        if (e >= 0)
            g_node[e].num = tkv;
        next();
        return e;
    case TK_STR:
    case TK_VAR:
        e = node(tk == TK_STR ? N_STR : N_VAR, 0, 0);
        if (e >= 0) {
            g_node[e].str = tkp;
            g_node[e].len = tkn;
        }
        next();
        return e;
    case '(':
        next();
        e = expr();
        if (e < 0 || want(')') < 0)
            return -1;
        return e;
    case '?':                           // (what it stands for comes when the statement is done)
        if (!g_params)
            break;
        next();
        return node(N_NULL, 0, 0);
    case TK_KW + K_NULL:
        next();
        return node(N_NULL, 0, 0);
    case TK_KW + K_TRUE:
    case TK_KW + K_FALSE:
        e = node(N_INT, 0, 0);
        if (e >= 0)
            g_node[e].num = tk == TK_KW + K_TRUE;
        next();
        return e;
    }
    if (then_bracket()) {
        if (tk == TK_KW + K_COUNT)
            return aggregate(A_COUNT);
        if (tk == TK_KW + K_SUM)
            return aggregate(A_SUM);
        if (tk == TK_KW + K_MIN)
            return aggregate(A_MIN);
        if (tk == TK_KW + K_MAX)
            return aggregate(A_MAX);
        if (tk == TK_KW + K_AVG)
            return aggregate(A_AVG);
        if (is_name() || tk == TK_KW + K_DATABASE) {
            p = tkp;
            n = tkn;
            next();
            return function(p, n);
        }
    }
    if (name(&p, &n) < 0)
        return -1;
    return column(p, n);
}

static int unary(void)                  // signs in front: as many as an int has bits for, and no
{                                       // call for each (they could be a thousand)
    unsigned ops = 0;                   // the last one read in bit 0: 1 for a minus, 0 for a !
    int n = 0;
    int e;
    for (;;) {
        if (got('-'))
            ops = (ops << 1) | 1;
        else if (got('!'))
            ops = ops << 1;
        else if (got('+'))
            continue;
        else
            break;
        if (++n > 15) {
            unsupported("that many signs in a row");
            return -1;
        }
    }
    e = primary();
    while (n > 0 && e >= 0) {
        if (!(ops & 1))
            e = node(N_NOT, e, 0);
        else if (g_node[e].op == N_INT && g_node[e].num > 0)
            g_node[e].num = -g_node[e].num;     // a constant: no node for the minus
        else
            e = node(N_NEG, e, 0);
        ops = ops >> 1;
        n--;
    }
    return e;
}

static int mul(void)
{
    int op, r;
    int l = unary();
    while (l >= 0) {
        if (tk == '*')
            op = N_MUL;
        else if (tk == '%' || tk == TK_KW + K_MOD)
            op = N_MOD;
        else if (tk == TK_KW + K_DIV)
            op = N_DIV;
        else if (tk == '/') {
            unsupported("/ (numbers here are integers: write DIV)");
            return -1;
        } else
            break;
        next();
        r = unary();
        l = r < 0 ? -1 : node(op, l, r);
    }
    return l;
}

static int add(void)
{
    int op, r;
    int l = mul();
    while (l >= 0 && (tk == '+' || tk == '-')) {
        op = tk == '+' ? N_ADD : N_SUB;
        next();
        r = mul();
        l = r < 0 ? -1 : node(op, l, r);
    }
    return l;
}

static int compare(void)
{
    int op, r, a, b, neg;
    int l = add();
    while (l >= 0) {
        neg = 0;
        if (tk == TK_KW + K_IS) {
            next();
            neg = gotk(K_NOT);
            if (wantk(K_NULL) < 0)
                return -1;
            l = node(N_ISNULL, l, neg);
            continue;
        }
        if (tk == TK_KW + K_NOT) {      // NOT LIKE, NOT IN, NOT BETWEEN
            next();
            neg = 1;
            if (tk != TK_KW + K_LIKE && tk != TK_KW + K_IN && tk != TK_KW + K_BETWEEN) {
                syntax();
                return -1;
            }
        }
        if (gotk(K_LIKE)) {
            r = add();
            l = r < 0 ? -1 : node(N_LIKE, l, r);
        } else if (gotk(K_IN)) {        // a IN (x, y): a = x OR a = y
            if (want('(') < 0)
                return -1;
            a = l;
            l = -1;
            do {
                r = expr();
                if (r < 0)
                    return -1;
                r = node(N_EQ, a, r);
                l = l < 0 ? r : node(N_OR, l, r);
            } while (got(','));
            if (want(')') < 0)
                return -1;
        } else if (gotk(K_BETWEEN)) {   // a BETWEEN x AND y: a >= x AND a <= y
            a = add();
            if (a < 0 || wantk(K_AND) < 0)
                return -1;
            b = add();
            if (b < 0)
                return -1;
            l = node(N_AND, node(N_GE, l, a), node(N_LE, l, b));
        } else {
            if (tk == '=')
                op = N_EQ;
            else if (tk == TK_NE)
                op = N_NE;
            else if (tk == '<')
                op = N_LT;
            else if (tk == TK_LE)
                op = N_LE;
            else if (tk == '>')
                op = N_GT;
            else if (tk == TK_GE)
                op = N_GE;
            else
                break;
            next();
            r = add();
            l = r < 0 ? -1 : node(op, l, r);
        }
        if (neg && l >= 0)
            l = node(N_NOT, l, 0);
    }
    return l;
}

static int negation(void)
{
    int e;
    int n = 0;
    while (gotk(K_NOT))
        if (++n > MAXHIGH)
            return too_deep();
    e = compare();
    while (n > 0 && e >= 0) {
        e = node(N_NOT, e, 0);
        n--;
    }
    return e;
}

static int conjunction(void)
{
    int r;
    int l = negation();
    while (l >= 0 && gotk(K_AND)) {
        r = negation();
        l = r < 0 ? -1 : node(N_AND, l, r);
    }
    return l;
}

static int expr(void)                   // every way into brackets comes through here
{
    int r, l;
    if (++depth > MAXDEPTH + 1) {
        unsupported("brackets that deep");
        l = -1;
    } else if (pf_stack() < STACK_MIN)
        l = too_deep();
    else
        l = conjunction();
    while (l >= 0 && gotk(K_OR)) {
        r = conjunction();
        l = r < 0 ? -1 : node(N_OR, l, r);
    }
    depth--;
    return g_errno ? -1 : l;
}

// ---- the statements ----

static int table_ref(void)              // a table in FROM: name, or db.name, and another name for it
{
    int t = g_st.ntab;
    if (t == MAXTABS)
        return unsupported("more than two tables in a statement");
    if (name(&g_st.tname[t], &g_st.tlen[t]) < 0)
        return -1;
    if (got('.')) {
        g_st.db = g_st.tname[t];
        g_st.dblen = g_st.tlen[t];
        if (name(&g_st.tname[t], &g_st.tlen[t]) < 0)
            return -1;
    }
    g_st.alias[t] = g_st.tname[t];
    g_st.alen[t] = g_st.tlen[t];
    if (gotk(K_AS) || tk == TK_IDENT || tk >= TK_KW + K_FULL)
        if (name(&g_st.alias[t], &g_st.alen[t]) < 0)
            return -1;
    g_st.ntab++;
    return 0;
}

static int also(int e)                  // one more condition for WHERE
{
    if (e < 0)
        return -1;
    g_st.where = g_st.where < 0 ? e : node(N_AND, g_st.where, e);
    return 0;
}

static int then_key_end(void)           // is nothing more of a sort key behind the token at hand?
{
    const char *p = lx;
    while (*p == ' ' || *p == 9 || *p == 10 || *p == 13 || *p == 26)
        p++;
    return *p == 0 || *p == ',' || *p == ';' || ieq(p, 4, "desc") || ieq(p, 3, "asc") || ieq(p, 5, "limit")
        || ieq(p, 5, "order");
}

// ORDER BY and GROUP BY: how many, or -1. A number alone is a column of the
// answer, ORDER BY 2 the second one: which that is shows only when the * of
// the list are spelled out, so it is left as -1 - the number for exec.cpp.
static int key_list(int *list, int *desc)
{
    int n = 0;
    int e, i;
    do {
        if (n == MAXKEYS)
            return unsupported("more than 4 columns to sort by");
        e = -1;
        if (tk == TK_NUM && tkv >= 1 && then_key_end()) {
            e = -1 - (tkv > 255 ? 255 : (int)tkv);
            next();
        } else if (is_name() && !then_bracket()) {              // or a heading given with AS
            for (i = 0; i < g_st.nsel; i++)
                if (g_st.sel[i].node >= 0 && g_st.sel[i].len == tkn && cmp_str(tkp, tkn, g_st.sel[i].name, tkn) == 0)
                    e = g_st.sel[i].node;
            if (e >= 0)
                next();
        }
        if (e == -1)
            e = expr();
        if (e == -1)
            return -1;
        list[n] = e;
        if (desc) {
            desc[n] = gotk(K_DESC);
            if (!desc[n])
                gotk(K_ASC);
        }
        n++;
    } while (got(','));
    return n;
}

static int limit(void)
{
    if (!gotk(K_LIMIT))
        return 0;
    if (g_params && tk == '?')          // LIMIT ?: as a number
        tk = TK_NUM;
    if (tk != TK_NUM)
        return syntax();
    g_st.limit = tkv;
    next();
    if (got(',')) {                     // LIMIT skip, count
        g_st.offset = g_st.limit;
        if (tk != TK_NUM)
            return syntax();
        g_st.limit = tkv;
        next();
    } else if (gotk(K_OFFSET)) {
        if (tk != TK_NUM)
            return syntax();
        g_st.offset = tkv;
        next();
    }
    return 0;
}

static int where(void)
{
    if (gotk(K_WHERE))
        return also(expr());
    return 0;
}

static int select(void)
{
    SelItem *s;
    char *start;
    int e;
    g_st.kind = S_SELECT;
    g_st.distinct = gotk(K_DISTINCT);
    do {
        if (g_st.nsel == MAXSEL)
            return unsupported("more than 16 columns in an answer");
        s = &g_st.sel[g_st.nsel];
        s->node = -1;
        s->len = 0;
        if (got('*'))
            ;
        else if (is_name() && lx[0] == '.' && lx[1] == '*') {  // table.*
            s->name = tkp;
            s->len = tkn;
            next();
            next();
            next();
        } else {
            start = tks;
            e = expr();
            if (e < 0)
                return -1;
            s->node = e;
            s->name = start;            // the heading: the expression as it was written,
            s->len = tks - start;
            while (s->len > 0 && start[s->len - 1] == ' ')
                s->len--;
            if (g_node[e].op == N_COL) {        // the name of a column without its table,
                s->name = g_node[e].str;
                s->len = g_node[e].len;
            } else if (g_node[e].op == N_STR) {
                s->name = g_node[e].str;
                s->len = g_node[e].len;
            }
            if (gotk(K_AS) || tk == TK_IDENT || tk >= TK_KW + K_FULL || tk == TK_STR) {    // or the name AS gives
                if (tk != TK_STR && !is_name())
                    return syntax();
                s->name = tkp;
                s->len = tkn;
                next();
            }
        }
        g_st.nsel++;
    } while (got(','));
    if (gotk(K_FROM)) {
        if (table_ref() < 0)
            return -1;
        for (;;) {
            if (got(',')) {
                if (table_ref() < 0)
                    return -1;
            } else if (tk == TK_KW + K_JOIN || tk == TK_KW + K_INNER || tk == TK_KW + K_CROSS) {
                if (tk != TK_KW + K_JOIN)
                    next();
                if (wantk(K_JOIN) < 0 || table_ref() < 0)
                    return -1;
                if (gotk(K_ON) && also(expr()) < 0)
                    return -1;
            } else if (tk == TK_KW + K_LEFT || tk == TK_KW + K_RIGHT) {
                g_st.left = tk == TK_KW + K_LEFT ? 1 : 2;
                next();
                gotk(K_OUTER);
                if (wantk(K_JOIN) < 0 || table_ref() < 0 || wantk(K_ON) < 0)
                    return -1;
                g_st.on = expr();
                if (g_st.on < 0)
                    return -1;
            } else
                break;
        }
    }
    if (where() < 0)
        return -1;
    if (gotk(K_GROUP)) {
        if (wantk(K_BY) < 0)
            return -1;
        g_st.ngroup = key_list(g_st.group, 0);
        if (g_st.ngroup < 0)
            return -1;
    }
    if (gotk(K_HAVING)) {
        e = g_nnodes;
        g_st.having = expr();
        if (g_st.having < 0)
            return -1;
        for (; e < g_nnodes; e++)       // names given with AS are good there: exec.cpp sees which they are
            if (g_node[e].op == N_COL)
                g_node[e].tab = 1;
    }
    if (gotk(K_ORDER)) {
        if (wantk(K_BY) < 0)
            return -1;
        g_st.norder = key_list(g_st.order, g_st.desc);
        if (g_st.norder < 0)
            return -1;
    }
    return limit();
}

static int insert(void)
{
    int e, n;
    g_st.kind = S_INSERT;
    gotk(K_INTO);
    if (table_ref() < 0)
        return -1;
    if (got('(')) {                     // the columns that get the values
        do {
            if (g_st.nset == MAXCOLS)
                return fail(1136, "Column count doesn't match value count at row 1", 0);
            if (name(&g_st.setcol[g_st.nset], &g_st.setlen[g_st.nset]) < 0)
                return -1;
            g_st.nset++;
        } while (got(','));
        if (want(')') < 0)
            return -1;
    }
    if (wantk(K_VALUES) < 0)
        return -1;
    do {
        if (want('(') < 0)
            return -1;
        n = 0;
        do {
            e = gotk(K_DEFAULT) ? node(N_NULL, 0, 0) : expr();
            if (e < 0)
                return -1;
            if (g_st.nvals == NNODES)
                return unsupported("a statement with that many parts");
            g_st.vals[g_st.nvals++] = e;
            n++;
        } while (got(','));
        if (want(')') < 0)
            return -1;
        if (g_st.percol == 0)
            g_st.percol = n;
        else if (n != g_st.percol) {
            fail(1136, "Column count doesn't match value count at row ", 0);
            fmt_num((g_st.nvals - n) / g_st.percol + 1, g_errmsg + strlen(g_errmsg));
            return -1;
        }
    } while (got(','));
    return 0;
}

static int update(void)
{
    int e;
    g_st.kind = S_UPDATE;
    if (table_ref() < 0 || wantk(K_SET) < 0)
        return -1;
    do {
        if (g_st.nset == MAXCOLS)
            return unsupported("that many columns in SET");
        if (name(&g_st.setcol[g_st.nset], &g_st.setlen[g_st.nset]) < 0 || want('=') < 0)
            return -1;
        e = expr();
        if (e < 0)
            return -1;
        g_st.setval[g_st.nset++] = e;
    } while (got(','));
    if (where() < 0)
        return -1;
    return limit();
}

static int key_list_end(void)           // (length) and ASC or DESC behind the column of a key: read and left alone
{
    if (got('(')) {
        next();
        if (want(')') < 0)
            return -1;
    }
    if (!gotk(K_ASC))
        gotk(K_DESC);
    return 0;
}

static int key_columns(Table *t, int flag)      // [name] (column): in CREATE TABLE
{
    const char *kp = 0;
    const char *p;
    int kn = 0;
    int c, n;
    if (is_name() && name(&kp, &kn) < 0)        // (the key's own name)
        return -1;
    if (want('(') < 0 || name(&p, &n) < 0 || key_list_end() < 0)
        return -1;
    c = tb_column(t, p, n);
    if (c < 0)
        return failn(1072, "Key column '%s' doesn't exist in table", p, n);
    if (tk == ',') {
        if (flag != F_INDEX)
            return unsupported("a key of several columns");
        while (tk != TK_EOF && tk != ')')       // an index only finds rows sooner: the first column will do
            next();
    }
    if (want(')') < 0)
        return -1;
    t->col[c].flags |= flag;
    if (!(flag & F_PRIMARY)) {          // (exec.cpp writes the name down)
        g_st.setcol[c] = kp;
        g_st.setlen[c] = kn;
    }
    return 0;
}

static int column_def(Table *t)
{
    Column *k;
    const char *p;
    int n, c;
    if (tk == TK_KW + K_PRIMARY || tk == TK_KW + K_UNIQUE) {    // PRIMARY KEY (name), UNIQUE (name)
        c = tk == TK_KW + K_PRIMARY ? F_PRIMARY | F_NOTNULL : F_UNIQUE;
        next();
        if (!gotk(K_KEY))
            gotk(K_INDEX);
        return key_columns(t, c);
    }
    if (gotk(K_KEY) || gotk(K_INDEX))           // KEY name (columns): an index of the first of them
        return key_columns(t, F_INDEX);
    if (t->ncols == MAXCOLS)
        return fail(1117, "Too many columns: a HellenDB table has 16 at most", 0);
    if (name(&p, &n) < 0)
        return -1;
    if (n >= COLNAME)
        return failn(1059, "Identifier name '%s' is too long", p, n);
    if (tb_column(t, p, n) >= 0)
        return failn(1060, "Duplicate column name '%s'", p, n);
    k = &t->col[t->ncols];
    memset(k->name, 0, COLNAME);
    memcpy(k->name, p, n);
    k->flags = 0;
    k->len = 0;
    if (gotk(K_INT) || gotk(K_INTEGER))
        k->type = T_INT;
    else if (tk == TK_KW + K_VARCHAR || tk == TK_KW + K_CHAR) {
        k->type = tk == TK_KW + K_CHAR ? T_CHAR : T_VARCHAR;
        k->len = 1;
        if (!then_bracket() && k->type == T_VARCHAR)
            return syntax();
        next();
    } else
        return failn(1235, "This version of HellenDB doesn't yet support 'the type %s'", tkp, tkn);
    if (got('(')) {                     // (length)
        if (tk != TK_NUM)
            return syntax();
        if (k->type != T_INT) {
            if (tkv < 1 || tkv > 255)
                return fail(1074, "Column length too big for column '%s' (max = 255)", k->name);
            k->len = (int)tkv;
        }
        next();
        if (want(')') < 0)
            return -1;
    }
    for (;;) {
        if (gotk(K_NOT)) {
            if (wantk(K_NULL) < 0)
                return -1;
            k->flags |= F_NOTNULL;
        } else if (gotk(K_NULL))
            ;
        else if (gotk(K_PRIMARY)) {
            gotk(K_KEY);
            k->flags |= F_PRIMARY | F_NOTNULL;
        } else if (gotk(K_UNIQUE)) {
            gotk(K_KEY);
            k->flags |= F_UNIQUE;
        } else if (gotk(K_AUTO_INCREMENT))
            k->flags |= F_AUTOINC | F_NOTNULL;
        else if (gotk(K_DEFAULT)) {
            if (!gotk(K_NULL))
                return unsupported("DEFAULT with a value");
        } else
            break;
    }
    t->ncols++;
    return 0;
}

static int check_keys(Table *t)
{
    int c;
    int keys = 0;
    int autos = 0;
    for (c = 0; c < t->ncols; c++) {
        if (t->col[c].flags & F_PRIMARY)
            keys++;
        if (t->col[c].flags & F_AUTOINC) {
            autos++;
            if (t->col[c].type != T_INT || !(t->col[c].flags & (F_PRIMARY | F_UNIQUE)))
                autos = 2;
        }
    }
    if (autos > 1)
        return fail(1075, "Incorrect table definition; there can be only one auto column and it must be "
                    "defined as a key", 0);
    if (keys > 1)
        return fail(1068, "Multiple primary key defined", 0);
    return 0;
}

static int create_table(void)
{
    Table *t = &g_tab[0];
    g_st.kind = S_CREATE_TABLE;
    if (gotk(K_IF)) {
        if (wantk(K_NOT) < 0 || wantk(K_EXISTS) < 0)
            return -1;
        g_st.ifexists = 1;
    }
    if (table_ref() < 0 || want('(') < 0)
        return -1;
    t->ncols = 0;
    do {
        if (column_def(t) < 0)
            return -1;
    } while (got(','));
    if (want(')') < 0 || check_keys(t) < 0)
        return -1;
    while (tk != TK_EOF && tk != ';')   // ENGINE=..., DEFAULT CHARSET=...: read and left alone
        next();
    return 0;
}

// ---- ALTER TABLE: what it says is read only when the table is there (alter.cpp calls alter_list), and done
// to its definition as it is read. A statement with a mistake has changed nothing in the files by then.

static int is_word(const char *w)       // an unquoted word that is no keyword (it is still good as a name elsewhere)
{
    return tk == TK_IDENT && tkp == tks && ieq(tkp, tkn, w);
}

static int gotw(const char *w)
{
    if (!is_word(w))
        return 0;
    next();
    return 1;
}

static int table_name(void)             // name or db.name, and nothing behind it that would be another name for it
{
    if (name(&g_st.tname[0], &g_st.tlen[0]) < 0)
        return -1;
    if (got('.')) {
        g_st.db = g_st.tname[0];
        g_st.dblen = g_st.tlen[0];
        if (name(&g_st.tname[0], &g_st.tlen[0]) < 0)
            return -1;
    }
    g_st.ntab = 1;
    return 0;
}

static int no_column(Table *t, const char *p, int n)
{
    failn(1054, "Unknown column '%s' in '", p, n);
    strcat(g_errmsg, t->name);
    strcat(g_errmsg, "'");
    return -1;
}

static int old_column(Table *t)         // a column by its name: its number
{
    const char *p;
    int n, c;
    if (name(&p, &n) < 0)
        return -1;
    c = tb_column(t, p, n);
    return c < 0 ? no_column(t, p, n) : c;
}

static char *al_map, *al_names;

static void column_to(Table *t, int from, int to)       // the column moves there, with what belongs to it
{
    Column k;
    char nm[COLNAME];
    char m = al_map[from];
    int nx;
    k = t->col[from];
    memcpy(nm, al_names + from * COLNAME, COLNAME);
    while (from != to) {
        nx = from < to ? from + 1 : from - 1;
        t->col[from] = t->col[nx];
        al_map[from] = al_map[nx];
        memcpy(al_names + from * COLNAME, al_names + nx * COLNAME, COLNAME);
        from = nx;
    }
    t->col[to] = k;
    al_map[to] = m;
    memcpy(al_names + to * COLNAME, nm, COLNAME);
}

static int alter_place(Table *t, int c) // [FIRST | AFTER column]: where the column at c goes
{
    int to;
    if (gotw("first"))
        column_to(t, c, 0);
    else if (gotw("after")) {
        to = old_column(t);
        if (to < 0)
            return -1;
        if (to != c)
            column_to(t, c, to < c ? to + 1 : to);
    }
    return 0;
}

static void keep_name(Table *t, int c)  // the column gets another name: its index stays called as it was
{
    char *s = al_names + c * COLNAME;
    if (!*s && (t->col[c].flags & (F_UNIQUE | F_INDEX)))
        memcpy(s, t->col[c].name, COLNAME);
}

static int key_by_name(Table *t, const char *p, int n)  // the column whose index is called so, or -1
{
    int c;
    const char *s;
    for (c = 0; c < t->ncols; c++) {
        s = al_names + c * COLNAME;
        if ((t->col[c].flags & (F_UNIQUE | F_INDEX)) && ieq(p, n, *s ? s : t->col[c].name))
            return c;
    }
    return failn(1091, "Can't DROP INDEX '%s'; check that it exists", p, n);
}

static int alter_add(Table *t)          // ADD ...
{
    int c;
    int n = t->ncols;
    int key = tk == TK_KW + K_PRIMARY || tk == TK_KW + K_UNIQUE || tk == TK_KW + K_KEY || tk == TK_KW + K_INDEX;
    char old[MAXCOLS];
    if (key)
        for (c = 0; c < n; c++) {       // (key_columns only sets flags: which column got one?)
            old[c] = t->col[c].flags;
            t->col[c].flags &= F_NOTNULL | F_AUTOINC;
            g_st.setlen[c] = 0;
        }
    else {
        if (is_word("constraint") || is_word("foreign") || is_word("fulltext") || is_word("spatial"))
            return failn(1235, "This version of HellenDB doesn't yet support '%s'", tkp, tkn);
        gotw("column");
    }
    if (column_def(t) < 0)
        return -1;
    if (!key) {
        if (n == MAXCOLS)
            return fail(1117, "Too many columns: a HellenDB table has 16 at most", 0);
        al_map[n] = 255;
        al_names[n * COLNAME] = 0;
        return alter_place(t, n);
    }
    for (c = 0; c < n; c++) {
        if (t->col[c].flags & (F_PRIMARY | F_UNIQUE | F_INDEX)) {
            if ((old[c] & (F_UNIQUE | F_INDEX)) || ((old[c] & F_PRIMARY) && !(t->col[c].flags & F_PRIMARY)))
                return unsupported("two indexes of one column");
            if (old[c] & F_PRIMARY)
                return fail(1068, "Multiple primary key defined", 0);
            if (g_st.setlen[c] >= COLNAME)
                return failn(1059, "Identifier name '%s' is too long", g_st.setcol[c], g_st.setlen[c]);
            memset(al_names + c * COLNAME, 0, COLNAME);
            if (g_st.setlen[c])
                memcpy(al_names + c * COLNAME, g_st.setcol[c], g_st.setlen[c]);
        }
        t->col[c].flags |= old[c];
    }
    if (!gotw("visible"))               // (MySQL 8 says so of an index, and Workbench to a server it takes for one)
        gotw("invisible");
    return 0;
}

static int alter_change(Table *t, int rename)   // CHANGE old definition, MODIFY definition
{
    int c, n;
    const char *p = tkp;
    int pn = tkn;
    char flags;
    if (rename) {
        c = old_column(t);
        if (c < 0)
            return -1;
    } else {
        if (!is_name())
            return syntax();
        c = tb_column(t, p, pn);
        if (c < 0)
            return no_column(t, p, pn);
    }
    n = t->ncols;
    flags = t->col[c].flags & (F_PRIMARY | F_UNIQUE | F_INDEX);
    keep_name(t, c);
    t->col[c].name[0] = 0;              // (the new one may be called as the old one is)
    if (column_def(t) < 0)
        return -1;
    if (ieq(al_names + c * COLNAME, strlen(al_names + c * COLNAME), t->col[n].name))
        al_names[c * COLNAME] = 0;      // (it is)
    t->ncols = n;
    if ((t->col[n].flags & (F_PRIMARY | F_UNIQUE)) && flags && !(flags & (F_PRIMARY | F_UNIQUE)))
        return unsupported("two indexes of one column");
    t->col[c] = t->col[n];
    t->col[c].flags |= flags & F_PRIMARY ? flags | F_NOTNULL : flags;
    return alter_place(t, c);
}

static int alter_drop(Table *t)
{
    const char *p;
    int n, c;
    if (gotk(K_PRIMARY)) {
        if (wantk(K_KEY) < 0)
            return -1;
        for (c = 0; c < t->ncols; c++)
            if (t->col[c].flags & F_PRIMARY) {
                t->col[c].flags &= 255 - F_PRIMARY;
                return 0;
            }
        return fail(1091, "Can't DROP INDEX 'PRIMARY'; check that it exists", 0);
    }
    if (gotk(K_INDEX) || gotk(K_KEY)) {
        if (name(&p, &n) < 0)
            return -1;
        c = key_by_name(t, p, n);
        if (c < 0)
            return -1;
        t->col[c].flags &= 255 - F_UNIQUE - F_INDEX;
        al_names[c * COLNAME] = 0;
        return 0;
    }
    gotw("column");
    if (!is_name())
        return syntax();
    c = tb_column(t, tkp, tkn);
    if (c < 0)
        return failn(1091, "Can't DROP COLUMN '%s'; check that it exists", tkp, tkn);
    next();
    if (t->ncols == 1)
        return fail(1090, "You can't delete all columns with ALTER TABLE; use DROP TABLE instead", 0);
    column_to(t, c, t->ncols - 1);
    t->ncols--;
    return 0;
}

int alter_list(Table *t, char *map, char *names, const char **to, int *tolen)   // t: a copy of the definition, map
{                                       // the number each of its columns had (255: a new one), names those of its
    const char *p;                      // indexes ("": the column's). to: a new name for the table, if there is one
    int n, c, e;
    al_map = map;
    al_names = names;
    next();
    do {
        if (g_st.kind == S_RENAME ? gotw("to") : gotw("rename")) {
            if (g_st.kind == S_ALTER && (gotk(K_INDEX) || gotk(K_KEY))) {
                c = name(&p, &n) < 0 ? -1 : key_by_name(t, p, n);
                if (c < 0 || (!gotw("to") && syntax()) || name(&p, &n) < 0)
                    return -1;
                if (n >= COLNAME)
                    return failn(1059, "Identifier name '%s' is too long", p, n);
                memset(names + c * COLNAME, 0, COLNAME);
                memcpy(names + c * COLNAME, p, n);
            } else if (g_st.kind == S_ALTER && gotw("column")) {
                c = old_column(t);
                if (c < 0 || (!gotw("to") && syntax()) || name(&p, &n) < 0)
                    return -1;
                if (n >= COLNAME)
                    return failn(1059, "Identifier name '%s' is too long", p, n);
                e = tb_column(t, p, n);
                if (e >= 0 && e != c)
                    return failn(1060, "Duplicate column name '%s'", p, n);
                keep_name(t, c);
                memset(t->col[c].name, 0, COLNAME);
                memcpy(t->col[c].name, p, n);
            } else {
                if (!gotw("to"))
                    gotk(K_AS);
                if (name(to, tolen) < 0)
                    return -1;
                if (got('.')) {         // (into another database: no)
                    if (*tolen != (int)strlen(t->db) || !ieq(*to, *tolen, t->db))
                        return unsupported("a table that moves to another database");
                    if (name(to, tolen) < 0)
                        return -1;
                }
            }
        } else if (g_st.kind == S_RENAME)
            return syntax();
        else if (gotw("add")) {
            if (alter_add(t) < 0)
                return -1;
        } else if (gotk(K_DROP)) {
            if (alter_drop(t) < 0)
                return -1;
        } else if ((c = gotw("change")) != 0 || gotw("modify")) {
            gotw("column");
            if (alter_change(t, c) < 0)
                return -1;
        } else if (gotk(K_AUTO_INCREMENT)) {
            got('=');
            if (tk != TK_NUM)
                return syntax();
            t->autoinc = tkv;
            next();
        } else if (is_word("engine") || is_word("collate") || is_word("comment") || is_word("row_format")
                   || tk == TK_KW + K_DEFAULT || tk == TK_KW + K_CHARSET || tk == TK_KW + K_CHARACTER)
            while (tk != TK_EOF && tk != ',' && tk != ';')      // read and left alone, as in CREATE TABLE
                next();
        else
            return syntax();
        if (g_errno)
            return -1;
    } while (got(','));
    got(';');
    if (tk != TK_EOF)
        return syntax();
    return g_errno ? -1 : check_keys(t);
}

static int index_of(int unique)         // CREATE [UNIQUE] INDEX name ON table (column), DROP INDEX name ON table
{
    if (name(&g_st.str, &g_st.slen) < 0 || wantk(K_ON) < 0 || table_ref() < 0)
        return -1;
    if (g_st.kind == S_DROP_INDEX)
        return 0;
    g_st.full = unique;
    if (want('(') < 0 || name(&g_st.setcol[0], &g_st.setlen[0]) < 0 || key_list_end() < 0)
        return -1;
    if (tk == ',')
        return unsupported("an index of several columns");
    return want(')');
}

static int user_name(void)              // 'name'@'host': the name
{
    if (tk != TK_STR && !is_name())
        return syntax();
    g_st.tname[0] = tkp;
    g_st.tlen[0] = tkn;
    next();
    if (got('@'))
        next();
    return 0;
}

static int password(void)               // PASSWORD('text'), or 'text'
{
    int fn = gotk(K_PASSWORD);
    if (fn && want('(') < 0)
        return -1;
    if (tk != TK_STR)
        return syntax();
    g_st.str = tkp;
    g_st.slen = tkn;
    next();
    return fn ? want(')') : 0;
}

static int statement(void)
{
    int n, c;
    if (gotk(K_SELECT))
        return select();
    if (gotk(K_INSERT))
        return insert();
    if (gotk(K_UPDATE))
        return update();
    if (gotk(K_DELETE)) {
        g_st.kind = S_DELETE;
        if (wantk(K_FROM) < 0 || table_ref() < 0 || where() < 0)
            return -1;
        return limit();
    }
    if (is_word("alter") || is_word("rename")) {        // the rest is read by alter_list()
        g_st.kind = is_word("alter") ? S_ALTER : S_RENAME;
        next();
        if (wantk(K_TABLE) < 0 || table_name() < 0)
            return -1;
        lx = tks;
        tk = TK_EOF;
        return 0;
    }
    if (gotk(K_USE)) {
        g_st.kind = S_USE;
        return name(&g_st.db, &g_st.dblen);
    }
    if (gotk(K_DESCRIBE) || gotk(K_DESC) || gotk(K_EXPLAIN)) {
        if (gotk(K_SELECT)) {           // EXPLAIN SELECT: how it would be done
            g_st.explain = 1;
            return select();
        }
        g_st.kind = S_DESCRIBE;
        return table_ref();
    }
    if (gotk(K_SHOW)) {
        while (tk >= TK_KW + K_FULL && tk <= TK_KW + K_GLOBAL) {
            g_st.full |= tk == TK_KW + K_FULL;  // SHOW FULL TABLES, SHOW FULL COLUMNS: more columns
            next();
        }
        if (gotk(K_CREATE)) {
            if (!gotk(K_TABLE))
                return failn(1235, "This version of HellenDB doesn't yet support 'SHOW CREATE %s'", tkp, tkn);
            g_st.kind = S_SHOW_CREATE;
            return table_ref();
        }
        if (gotk(K_DATABASES) || gotk(K_SCHEMAS))
            g_st.kind = S_SHOW_DBS;
        else if (gotk(K_TABLES)) {
            g_st.kind = S_SHOW_TABLES;
            if ((gotk(K_FROM) || gotk(K_IN)) && name(&g_st.db, &g_st.dblen) < 0)
                return -1;
        } else if (gotk(K_COLUMNS) || gotk(K_FIELDS)) {
            g_st.kind = S_DESCRIBE;
            if (!gotk(K_FROM) && !gotk(K_IN))
                return syntax();
            if (table_ref() < 0)
                return -1;
        } else if (gotk(K_VARIABLES))
            g_st.kind = S_SHOW_VARS;
        else if (gotk(K_INDEX) || gotk(K_INDEXES) || gotk(K_KEYS)) {
            g_st.kind = S_SHOW_INDEX;
            if (!gotk(K_FROM) && !gotk(K_IN))
                return syntax();
            if (table_ref() < 0)
                return -1;
            if ((gotk(K_FROM) || gotk(K_IN)) && name(&g_st.db, &g_st.dblen) < 0)
                return -1;
        }
        else if (gotk(K_TABLE) && tk != TK_KW + K_STATUS)
            return syntax();
        else if (tk >= TK_KW + K_STATUS) {      // what clients ask on their own (MySQL Workbench at every
            g_st.kind = S_SHOW_NONE;            // connection): HellenDB has none of it, the answer no rows
            while (tk != TK_EOF && tk != ';')
                next();
        } else
            return failn(1235, "This version of HellenDB doesn't yet support 'SHOW %s'", tkp, tkn);
        if (gotk(K_LIKE)) {             // ... LIKE 'pattern': only the names that fit it
            if (tk != TK_STR)
                return syntax();
            g_st.str = tkp;
            g_st.slen = tkn;
            next();
        }
        return 0;
    }
    if (tk == TK_KW + K_CREATE || tk == TK_KW + K_DROP) {
        n = tk == TK_KW + K_DROP;
        next();
        c = !n && gotk(K_UNIQUE);
        if (gotk(K_INDEX)) {
            g_st.kind = n ? S_DROP_INDEX : S_CREATE_INDEX;
            return index_of(c);
        }
        if (c)
            return syntax();
        if (gotk(K_TABLE)) {
            if (!n)
                return create_table();
            g_st.kind = S_DROP_TABLE;
            if (gotk(K_IF)) {
                if (wantk(K_EXISTS) < 0)
                    return -1;
                g_st.ifexists = 1;
            }
            return table_ref();
        }
        if (gotk(K_DATABASE) || gotk(K_SCHEMA)) {
            g_st.kind = n ? S_DROP_DB : S_CREATE_DB;
            if (gotk(K_IF)) {
                if (!n && wantk(K_NOT) < 0)
                    return -1;
                if (wantk(K_EXISTS) < 0)
                    return -1;
                g_st.ifexists = 1;
            }
            return name(&g_st.db, &g_st.dblen);
        }
        if (gotk(K_USER)) {             // CREATE USER name IDENTIFIED BY 'password', DROP USER name
            g_st.kind = n ? S_DROP_USER : S_SET_PASSWORD;
            if (user_name() < 0)
                return -1;
            if (!n && gotk(K_IDENTIFIED)) {
                if (wantk(K_BY) < 0)
                    return -1;
                return password();
            }
            return 0;
        }
        return syntax();
    }
    if (tk == TK_IDENT && ieq(tkp, tkn, "do"))
        tk = TK_KW + K_SET;             // DO 1 (how MySQL Workbench sees that the server is there): as SET
    if (gotk(K_SET)) {
        if (gotk(K_PASSWORD)) {         // SET PASSWORD [FOR name] = PASSWORD('text')
            g_st.kind = S_SET_PASSWORD;
            if (gotk(K_FOR) && user_name() < 0)
                return -1;
            if (want('=') < 0)
                return -1;
            return password();
        }
        g_st.kind = S_NOTHING;          // SET NAMES, SET autocommit ...: taken note of
        while (tk != TK_EOF && tk != ';')
            next();
        return 0;
    }
    if (gotk(K_BEGIN) || gotk(K_COMMIT) || gotk(K_ROLLBACK) || gotk(K_START)) {
        g_st.kind = S_NOTHING;          // every statement is final here, as with MyISAM tables
        gotk(K_TRANSACTION);
        gotk(K_WORK);
        return 0;
    }
    return syntax();
}

int parse(char *sql)
{
    g_errno = 0;
    g_nnodes = 0;
    depth = 0;
    memset(&g_st, 0, sizeof(Stmt));
    g_st.where = -1;
    g_st.having = -1;
    g_st.on = -1;
    g_st.limit = -1;
    g_sql = sql;
    lx = sql;
    next();
    if (tk == TK_EOF && !g_errno) {     // nothing at all
        g_st.kind = S_NOTHING;
        return 0;
    }
    if (g_errno || statement() < 0)
        return -1;
    got(';');
    if (tk != TK_EOF)
        return syntax();
    return g_errno ? -1 : 0;
}
