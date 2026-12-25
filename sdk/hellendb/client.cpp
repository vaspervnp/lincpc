// client.cpp - hellendb as a client (plan item 76): the statements typed at
// the terminal go to a server over the network, HellenDB on another machine
// or a MariaDB or MySQL, and its answers come back in the same boxes.
//
//      hellendb -h host [-P port] [-u user] [-p[password]] [-t] [database | -e "statement"]
//
// MariaDB's client/server protocol from the other side of proto.cpp: the
// server's greeting, a login with mysql_native_password (SHA-1, sha1.cpp: the
// password itself does not cross the network), then COM_QUERY and its answer:
// OK, an error, or a result set (columns, rows of texts, an end). Packets
// longer than g_pk are cut: a row of HellenDB holds 300 bytes. A statement
// whose answer is a box is sent twice, once for the widths of its columns and
// once to print, as the terminal does with a statement of its own.

static int c_fd = -1;
static int c_seq;

static int c_read(char *p, int n)       // exactly n bytes: 0, or -1 when the server has gone
{
    int k;
    while (n > 0) {
        k = pf_recv(c_fd, p, n);
        if (k <= 0)
            return -1;
        p += k;
        n -= k;
    }
    return 0;
}

static int c_packet(void)               // the next packet into g_pk: its length (cut to PKMAX), -1 gone
{
    char h[4], skip[32];
    u32 len, rest;
    int keep, k;
    if (c_read(h, 4))
        return -1;
    len = (u32)(h[0] & 255) | (u32)(h[1] & 255) << 8 | (u32)(h[2] & 255) << 16;
    c_seq = (h[3] & 255) + 1;
    keep = len > PKMAX ? PKMAX : (int)len;
    if (c_read(g_pk, keep))
        return -1;
    for (rest = len - keep; rest > 0; rest -= k) {
        k = rest > 32 ? 32 : (int)rest;
        if (c_read(skip, k))
            return -1;
    }
    return keep;
}

static int c_send(const char *p, int n)  // one packet of n bytes
{
    char h[4];
    h[0] = n;
    h[1] = n >> 8;
    h[2] = 0;
    h[3] = c_seq++;
    return pf_send(c_fd, h, 4) < 0 || pf_send(c_fd, p, n) < 0 ? -1 : 0;
}

static u32 c_lenenc(int *at, int *null)  // a number of MariaDB's lengths at g_pk[*at]
{
    int c = g_pk[*at] & 255;
    u32 v = 0;
    int n = 0, i;
    (*at)++;
    *null = 0;
    if (c < 251)
        return c;
    if (c == 251) {
        *null = 1;
        return 0;
    }
    n = c == 252 ? 2 : c == 253 ? 3 : 8;
    for (i = 0; i < n; i++)
        if (i < 4)
            v |= (u32)(g_pk[*at + i] & 255) << (8 * i);
    *at += n;
    return v;
}

static void c_error(Out *out, int n)    // an ERR packet: its number, its text
{
    int code = (g_pk[1] & 255) | (g_pk[2] & 255) << 8;
    int at = 3;
    if (g_pk[3] == '#')
        at = 9;                         // (the SQL state: ours comes from the number)
    g_pk[n < PKMAX ? n : PKMAX - 1] = 0;
    out->error(code, g_pk + at);
}

// the answer to the server's challenge: SHA1(password) XOR SHA1(challenge, SHA1(SHA1(password)))
static void c_token(const char *password, const char *challenge, char *out)
{
    char h1[20], h2[20], both[40];
    int i;
    sha1(password, strlen(password), h1);
    sha1(h1, 20, h2);
    memcpy(both, challenge, 20);
    memcpy(both + 20, h2, 20);
    sha1(both, 40, h2);
    for (i = 0; i < 20; i++)
        out[i] = h1[i] ^ h2[i];
}

// connect and log in: 0, or -1 having said why
int c_login(const char *host, int port, const char *user, const char *password, const char *db)
{
    char challenge[20];
    int n, at, k, len;
    u32 caps;
    c_fd = pf_connect(host, port);
    if (c_fd < 0) {
        printf("hellendb: cannot connect to %s:%d\n", host, port);
        return -1;
    }
    n = c_packet();                     // the greeting
    if (n < 0 || g_pk[0] == (char)255) {
        if (n > 0)
            c_error(&g_term, n);
        else
            puts("hellendb: the server said nothing");
        return -1;
    }
    at = 1 + strlen(g_pk + 1) + 1 + 4;  // its version, the connection's number
    memcpy(challenge, g_pk + at, 8);
    at += 8 + 1 + 2 + 1 + 2 + 2 + 1 + 10;
    memcpy(challenge + 8, g_pk + at, 12);
    caps = 1 | 0x200 | 0x2000 | 0x8000 | 0x80000L | (db ? 8 : 0);
    len = 0;
    for (k = 0; k < 4; k++)
        g_pk[len++] = caps >> (8 * k);
    g_pk[len++] = 0;                    // the largest packet: 16M
    g_pk[len++] = 0;
    g_pk[len++] = 0;
    g_pk[len++] = 1;
    g_pk[len++] = 8;                    // latin1
    memset(g_pk + len, 0, 23);
    len += 23;
    strcpy(g_pk + len, user);
    len += strlen(user) + 1;
    if (*password) {
        g_pk[len++] = 20;
        c_token(password, challenge, g_pk + len);
        len += 20;
    } else
        g_pk[len++] = 0;
    if (db) {
        strcpy(g_pk + len, db);
        len += strlen(db) + 1;
    }
    strcpy(g_pk + len, "mysql_native_password");
    len += 22;
    c_seq = 1;
    if (c_send(g_pk, len) < 0)
        return -1;
    n = c_packet();
    if (n > 0 && g_pk[0] == (char)254 && n >= 21 + 22) {        // another challenge, the same way
        at = 1 + strlen(g_pk + 1) + 1;
        memcpy(challenge, g_pk + at, 20);
        if (*password)
            c_token(password, challenge, g_pk);
        if (c_send(g_pk, *password ? 20 : 0) < 0)
            return -1;
        n = c_packet();
    }
    if (n < 0) {
        puts("hellendb: the server hung up");
        return -1;
    }
    if (g_pk[0] == (char)255) {
        c_error(&g_term, n);
        return -1;
    }
    if (db)
        strcpy(g_db, db);
    return 0;
}

static int c_numeric(int type)          // MariaDB's whole-number types: 1; decimals: 2
{
    if (type == 0 || type == 246)
        return 2;
    return type == 1 || type == 2 || type == 3 || type == 8 || type == 9 || type == 13;
}

// one statement and its answer, given to out (the result set's columns: up to MAXSEL):
// 0, 1 when it was an error, -1 when the server has gone
static int c_run(const char *sql, Out *out)
{
    char pool[320];                     // the columns' names, one after the other (an expression's
    int used = 0;                       // name is longer than a table's column's)
    char numeric[MAXSEL];
    char h[5];
    int n, at, k, null, ncol, i, kept;
    u32 v;
    Value val;
    k = strlen(sql) + 1;                // COM_QUERY, from the statement's own buffer (640 characters)
    h[0] = k;
    h[1] = k >> 8;
    h[2] = 0;
    h[3] = 0;
    h[4] = 3;
    c_seq = 1;
    if (pf_send(c_fd, h, 5) < 0 || pf_send(c_fd, sql, k - 1) < 0 || (n = c_packet()) < 0)
        return -1;
    if (g_pk[0] == 0) {                 // OK: what it changed
        at = 1;
        v = c_lenenc(&at, &null);
        out->ok(v, c_lenenc(&at, &null));
        return 0;
    }
    if (g_pk[0] == (char)255) {
        c_error(out, n);
        return 1;
    }
    at = 0;
    ncol = (int)c_lenenc(&at, &null);
    kept = ncol > MAXSEL ? MAXSEL : ncol;
    out->begin(kept);
    for (i = 0; i < ncol; i++) {        // the columns
        if (c_packet() < 0)
            return -1;
        at = 0;
        for (k = 0; k < 4; k++)         // catalog, database, table, table's own name
            at += (int)c_lenenc(&at, &null);
        v = c_lenenc(&at, &null);       // its name
        if (i < kept) {
            k = (int)v;
            if (k > 318 - used)
                k = 318 - used;
            if (k < 0)
                k = 0;
            memcpy(pool + used, g_pk + at, k);
            pool[used + k] = 0;
        }
        at += (int)v;
        at += (int)c_lenenc(&at, &null);        // the column's own name
        at++;                           // (0x0C: the length of what follows)
        at += 2;                        // character set
        v = (u32)(g_pk[at] & 255) | (u32)(g_pk[at + 1] & 255) << 8;    // its width
        at += 4;
        if (i < kept) {
            char *name = pool + used;
            used += strlen(name) + 1;
            numeric[i] = c_numeric(g_pk[at] & 255);
            out->column(name, strlen(name), numeric[i] == 2 ? V_DEC : numeric[i] ? V_INT : V_STR, (int)v);
        }
    }
    out->columns_end();
    if (c_packet() < 0)                 // the end of the columns
        return -1;
    for (;;) {                          // the rows
        n = c_packet();
        if (n < 0)
            return -1;
        if (g_pk[0] == (char)254 && n < 9)
            break;
        if (g_pk[0] == (char)255) {
            c_error(out, n);
            return 1;
        }
        at = 0;
        for (i = 0; i < ncol && at < n; i++) {
            v = c_lenenc(&at, &null);
            if (i < kept) {
                val.type = null ? V_NULL : numeric[i] == 1 ? V_INT : V_STR;
                val.str = g_pk + at;
                val.len = at + (int)v > n ? n - at : (int)v;
                val.num = 0;
                if (val.type == V_INT) {        // (a number as text: its value)
                    for (k = 0; k < val.len; k++)
                        if (val.str[k] >= '0' && val.str[k] <= '9')
                            val.num = val.num * 10 + val.str[k] - '0';
                    if (val.len && val.str[0] == '-')
                        val.num = -val.num;
                }
                out->cell(&val);
            }
            at += (int)v;
        }
        out->row_end();
    }
    out->end();
    return 0;
}

static int c_rows(const char *sql)      // does its answer come as a box?
{
    while (*sql == ' ' || *sql == 10 || *sql == '(')
        sql++;
    return ieq(sql, 6, "select") || ieq(sql, 4, "show") || ieq(sql, 8, "describe") || ieq(sql, 4, "desc")
           || ieq(sql, 7, "explain");
}

// the statement over the network; in boxes, twice. -1: the server has gone
int c_answer(char *sql, int boxes)
{
    int r = 0;
    char *p;
    g_term.mode = T_TABS;
    if (boxes && c_rows(sql)) {
        g_term.mode = T_MEASURE;
        r = c_run(sql, &g_term);
    }
    if (r == 0) {                       // (an error was said in the first round already)
        if (boxes)
            g_term.mode = T_TABLE;
        r = c_run(sql, &g_term);
    }
    p = sql;
    while (*p == ' ')
        p++;
    if (r == 0 && ieq(p, 4, "use ")) {  // the prompt follows USE
        p += 4;
        while (*p == ' ' || *p == '`')
            p++;
        int n = 0;
        while (p[n] && p[n] != ' ' && p[n] != '`' && p[n] != ';' && n < NAMELEN)
            n++;
        memcpy(g_db, p, n);
        g_db[n] = 0;
    }
    if (r < 0)
        puts("hellendb: the server has gone");
    return r;
}

void c_quit(void)
{
    if (c_fd < 0)
        return;
    c_seq = 0;
    g_pk[0] = 1;                        // COM_QUIT
    c_send(g_pk, 1);
    pf_hangup(c_fd);
    c_fd = -1;
}
