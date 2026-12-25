// proto.cpp - MariaDB's client/server protocol, as much of it as a client
// needs to log in, send statements and get rows back: the mariadb and mysql
// command line clients and the connectors of most languages.
//
// Everything travels in packets: 3 bytes of length, a number that counts up
// within one question and its answer, then the bytes. Several clients are
// served at a time, a packet and its answer at a time (serve, below).
//
// Prepared statements (MySQL Workbench changes the rows of its grid with them)
// wait in files, one each: 2 bytes how many ? there are, 2 for the type of each
// (MAXPAR places), then the text. To be done, a statement is put together
// with its values written in it, and goes the way of any other; only its
// rows travel in another form.
#include "hdb.h"

enum { PKMAX = 400, OBUF = 128 };
enum { CAPS_LOW = 0xA20F, CAPS_HIGH = 0x0008 };     // what this server can do: the 4.1 protocol, passwords
                                                    // by challenge, a database named at login, plugins

static int g_conn;                      // the client
static char g_pk[PKMAX];                // a packet being made: 4 bytes for its head first
static int g_pn;
static int g_seq;
static char g_obuf[OBUF];               // what goes to the client, collected
static int g_on;
static char *g_name;                    // who logged in (20 characters)
static const char *g_tail;              // of the packet: what does not go through g_pk (a long string at its end),
static int g_tailn;                     // and how much of it
static int g_bin;                       // rows in the binary form: 1 + the column that comes next
static char g_type[MAXSEL];             // of the columns,
static int g_ncols;                     // and how many there are

static void flush(void)
{
    if (g_on)
        pf_send(g_conn, g_obuf, g_on);
    g_on = 0;
}

static void pk_start(void)
{
    g_pn = 4;
    g_tailn = 0;
}

static void pk_byte(int b)
{
    if (g_pn < PKMAX)
        g_pk[g_pn++] = b;
}

static void pk_bytes(const char *p, int n)
{
    while (n-- > 0)
        pk_byte(*p++);
}

static void pk_16(unsigned v)
{
    pk_byte(v & 255);
    pk_byte((v >> 8) & 255);
}

static void pk_num(u32 v)               // a number in as few bytes as it needs
{
    if (v < 251)
        pk_byte((int)v);
    else {
        pk_byte(v < 65536 ? 252 : 254);
        pk_16((unsigned)(v & 0xFFFF));
        if (v >= 65536) {
            pk_16((unsigned)(v >> 16));
            pk_16(0);
            pk_16(0);
        }
    }
}

static void pk_str(const char *p, int n)        // a string with its length in front
{
    pk_num(n);
    if (n > PKMAX - g_pn) {             // (the last of its packet)
        g_tail = p;
        g_tailn = n;
    } else
        pk_bytes(p, n);
}

static void out(const char *p, int n)
{
    int k;
    while (n > 0) {
        if (g_on == OBUF)
            flush();
        k = OBUF - g_on;
        if (k > n)
            k = n;
        memcpy(g_obuf + g_on, p, k);
        g_on += k;
        p += k;
        n -= k;
    }
}

static void pk_send(void)
{
    int n = g_pn - 4 + g_tailn;
    g_pk[0] = n & 255;
    g_pk[1] = (n >> 8) & 255;
    g_pk[2] = 0;
    g_pk[3] = g_seq++;
    out(g_pk, g_pn);
    out(g_tail, g_tailn);
    g_tailn = 0;
}

static void row_start(void)
{
    int i;
    pk_start();
    if (g_bin) {                        // a 0, and a bit for every column that is NULL (from the third on)
        g_bin = 1;
        for (i = 0; i < 1 + (g_ncols + 9) / 8; i++)
            pk_byte(0);
    }
}

static void eof(void)
{
    pk_start();
    pk_byte(254);
    pk_16(0);
    pk_16(2);
    pk_send();
}

class NetOut : public Out {
public:
    void ok(u32 affected, u32 insert_id) {
        pk_start();
        pk_byte(0);
        pk_num(affected);
        pk_num(insert_id);
        pk_16(2);                       // (every statement is final at once: "autocommit")
        pk_16(0);
        pk_send();
        flush();
    }
    void error(int code, const char *text) {
        pk_start();
        pk_byte(255);
        pk_16(code);
        pk_byte('#');
        pk_bytes(sqlstate(code), 5);
        pk_bytes(text, strlen(text));
        pk_send();
        flush();
    }
    void begin(int ncols) {
        g_ncols = 0;
        pk_start();
        pk_num(ncols);
        pk_send();
    }
    void column(const char *name, int len, int type, int width) {
        if (g_ncols < MAXSEL)
            g_type[g_ncols] = type;
        g_ncols++;
        pk_start();
        pk_str("def", 3);
        pk_str(g_db, strlen(g_db));
        pk_byte(0);                     // the table, and its real name
        pk_byte(0);
        pk_str(name, len);
        pk_str(name, len);
        pk_byte(12);
        pk_16(type != V_STR ? 63 : 8);  // numbers, or text in latin1
        pk_16(width);
        pk_16(0);
        pk_byte(type == V_INT ? 3 : type == V_DEC ? 246 : 253);         // a long, a decimal, or a string of
        pk_16(0);                                                       // some length
        pk_byte(type == V_DEC ? 4 : 0);         // (places behind the point)
        pk_16(0);
        pk_send();
    }
    void columns_end() {
        eof();
        row_start();
    }
    void cell(const Value *v) {
        char num[12];
        int c = g_bin - 1;
        if (g_bin)
            g_bin++;
        if (v->type == V_NULL && c >= 0)
            g_pk[5 + (c + 2) / 8] |= 1 << ((c + 2) & 7);
        else if (v->type == V_NULL)
            pk_byte(251);
        else if (c >= 0 && c < MAXSEL && g_type[c] == V_INT) {
            put32(num, to_num(v));
            pk_bytes(num, 4);
        }
        else if (v->type == V_INT)
            pk_str(num, fmt_num(v->num, num));
        else
            pk_str(v->str, v->len);
    }
    void row_end() {
        pk_send();
        row_start();
    }
    void end() {
        eof();
        flush();
    }
};

static int get(char *buf, int n)        // exactly n bytes from the client: 0, or -1 if it is gone
{
    int k;
    while (n > 0) {
        k = pf_recv(g_conn, buf, n);
        if (k <= 0)
            return -1;
        buf += k;
        n -= k;
    }
    return 0;
}

static int pk_read(char *buf, int max)  // a packet: its length; -1 the client is gone, -2 it was too long
{
    char h[4];
    u32 len;
    int k;
    if (get(h, 4) < 0)
        return -1;
    len = (u32)h[0] | ((u32)h[1] << 8) | ((u32)h[2] << 16);
    g_seq = h[3] + 1;
    if (len <= (u32)max)
        return get(buf, (int)len) < 0 ? -1 : (int)len;
    while (len) {                       // read past it
        k = len > (u32)max ? max : (int)len;
        if (get(buf, k) < 0)
            return -1;
        len -= k;
    }
    return -2;
}

static int login(NetOut *out)           // 0: the client may ask
{
    char scramble[20];
    char hash[20], x[20], y[20];
    char both[40];
    char second[24];
    const char *user, *token, *db, *plugin;
    char *p, *end;
    unsigned caps, more;
    int i, n, r;
    int tn = 0;
    int ok = 0;
    for (i = 0; i < 20; i++)
        scramble[i] = 33 + pf_random() % 90;
    pk_start();
    pk_byte(10);
    pk_bytes(HDB_VERSION, strlen(HDB_VERSION) + 1);
    pk_16(1);                           // the number of the connection
    pk_16(0);
    pk_bytes(scramble, 8);
    pk_byte(0);
    pk_16(CAPS_LOW);
    pk_byte(8);                         // latin1
    pk_16(2);
    pk_16(CAPS_HIGH);
    pk_byte(21);
    for (i = 0; i < 10; i++)
        pk_byte(0);
    pk_bytes(scramble + 8, 12);
    pk_byte(0);
    pk_bytes("mysql_native_password", 22);
    g_seq = 0;
    pk_send();
    flush();
    n = pk_read(g_sqlbuf, SQLMAX);
    if (n < 33)
        return -1;
    caps = get16(g_sqlbuf);
    more = get16(g_sqlbuf + 2);
    end = g_sqlbuf + n;
    *end = 0;
    p = g_sqlbuf + 32;
    user = p;
    p += strlen(p) + 1;
    token = db = plugin = "";
    if (p < end) {
        tn = *p++;
        token = p;
        p += tn;
    }
    if ((caps & 8) && p < end) {
        db = p;
        p += strlen(p) + 1;
    }
    if ((more & 8) && p < end)
        plugin = p;
    for (i = 0; i < 19 && user[i]; i++)
        g_name[i] = user[i];
    g_name[i] = 0;
    for (i = 0; i < 19 && db[i]; i++)   // (the packet buffer is about to be used again)
        second[i] = db[i];
    second[i] = 0;
    if (*plugin && strcmp(plugin, "mysql_native_password") != 0) {
        pk_start();                     // the client proves its password some other way: ask for ours
        pk_byte(254);
        pk_bytes("mysql_native_password", 22);
        pk_bytes(scramble, 20);
        pk_byte(0);
        pk_send();
        flush();
        tn = pk_read(g_sqlbuf, SQLMAX);
        if (tn < 0)
            return -1;
        token = g_sqlbuf;
    }
    r = user_hash(g_name, hash);
    if (r == 0)
        ok = tn == 0;
    else if (r == 1 && tn == 20) {      // token = SHA1(password) XOR SHA1(scramble, SHA1(SHA1(password)))
        memcpy(both, scramble, 20);
        memcpy(both + 20, hash, 20);
        sha1(both, 40, x);
        for (i = 0; i < 20; i++)
            x[i] = x[i] ^ token[i];
        sha1(x, 20, y);
        ok = memcmp(y, hash, 20) == 0;
    }
    g_errno = 0;
    if (!ok) {
        fail(1045, "Access denied for user '%s'", g_name);
        strcat(g_errmsg, tn ? " (using password: YES)" : " (using password: NO)");
        out->error(g_errno, g_errmsg);
        return -1;
    }
    g_user = g_name;
    if (second[0]) {                    // a database named at login
        strcpy(g_sqlbuf, "use `");
        strcat(g_sqlbuf, second);
        strcat(g_sqlbuf, "`");
        run(g_sqlbuf, out);
        return g_errno ? -1 : 0;
    }
    out->ok(0, 0);
    return 0;
}

// ---- prepared statements ----
enum { MAXPAR = 16, MAXSTMT = 16, PARHEAD = 2 + 2 * MAXPAR };

static unsigned *g_open;                // of the client: a bit for each of its statements
static int g_no;                        // which client it is

static void st_path(char *path, int id) // the file of statement id, 1 to MAXSTMT
{
    char *p;
    pf_tmp(path);
    p = path + strlen(path);
    *p++ = '.';
    *p++ = 'a' + g_no;
    *p++ = 'a' + id;
    *p = 0;
}

static void st_close(int id)
{
    char path[PATHLEN];
    if (id < 1 || id > MAXSTMT || !(*g_open & (1u << (id - 1))))
        return;
    *g_open &= ~(1u << (id - 1));
    st_path(path, id);
    pf_unlink(path);
}

static int in_text(int q, const char *p)        // the quote that is open behind the character at p, if it was q
{
    if (q)
        return *p == q ? 0 : q;         // ('' ends one and begins the next)
    return *p == '\'' || *p == '"' || *p == '`' ? *p : 0;
}

static void st_prepare(NetOut *out, int n)      // the statement is in g_sqlbuf + 1, n characters
{
    char head[PARHEAD];
    char path[PATHLEN];
    const char *p;
    int fd, i;
    int id = 1;
    int q = 0;
    int pars = 0;
    while (id <= MAXSTMT && (*g_open & (1u << (id - 1))))
        id++;
    if (id > MAXSTMT) {
        fail(1461, "Can't create more than max_prepared_stmt_count statements (current value: 16)", 0);
        return;
    }
    for (p = g_sqlbuf + 1; *p; p++) {
        if (q && q != '`' && *p == '\\' && p[1]) {
            p++;
            continue;
        }
        q = in_text(q, p);
        if (!q && *p == '?')
            pars++;
    }
    if (pars > MAXPAR) {
        unsupported("more than 16 parameters in a statement");
        return;
    }
    memset(head, 0, PARHEAD);
    put16(head, pars);
    st_path(path, id);
    fd = pf_open(path, PF_CREATE);
    if (fd < 0 || pf_write(fd, head, PARHEAD) != PARHEAD || pf_write(fd, g_sqlbuf + 1, n) != n)
        fail(1021, "Disk full writing '%s'", path);
    if (fd >= 0)
        pf_close(fd);
    *g_open |= 1u << (id - 1);
    g_params = 1;
    if (!g_errno)
        parse(g_sqlbuf + 1);            // is it one?
    g_params = 0;
    if (g_errno) {
        st_close(id);
        return;
    }
    pk_start();
    pk_byte(0);
    pk_16(id);
    pk_16(0);
    pk_16(0);                           // the columns of its answer: they come with the answer (as MariaDB has it
    pk_16(pars);                        // for SHOW)
    pk_byte(0);
    pk_16(0);
    pk_send();
    for (i = 0; i < pars; i++)
        out->column("?", 1, V_STR, 64);
    if (pars)
        eof();
    flush();
}

static const char *literal(char *o, char **end, int type, const char *p)        // a value of that type at p, written as
{                                       // SQL has it at o: what is behind it at p, 0 for an error. end: of o; then where
    i32 v = 0;                          // the text ends
    int n, k;
    char *max = *end;
    type &= 0x80FF;                     // (0x8000: unsigned)
    switch (type & 255) {
    case 1:
        v = p[0];
        if (!(type & 0x8000) && v > 127)
            v -= 256;
        p++;
        break;
    case 2:
        v = (i32)get16(p);
        if (!(type & 0x8000) && v > 32767)
            v -= 65536;
        p += 2;
        break;
    case 3:
    case 8:
        v = get32(p);
        n = v < 0 ? 255 : 0;
        if ((type & 0x8000) && v < 0)
            type = 0;
        p += 4;
        if ((type & 255) == 8) {
            for (k = 0; k < 4; k++)
                if (*p++ != n)
                    type = 0;
        }
        if (!type) {
            unsupported("numbers that are not 32 bit integers");
            return 0;
        }
        break;
    case 246: case 249: case 250: case 251: case 252: case 253: case 254: case 15:
        n = *p++;
        if (n == 252) {
            n = get16(p);
            p += 2;
        }
        if (o + n + 2 < max)
            *o++ = '\'';
        while (n-- > 0) {
            k = *p++;
            if (k == '\'' || k == '\\' || k == 0) {
                if (o < max)
                    *o++ = '\\';
                if (!k)
                    k = '0';
            }
            if (o < max)
                *o++ = k;
        }
        if (o < max)
            *o++ = '\'';
        *end = o;
        return p;
    default:
        unsupported("parameters of that type");
        return 0;
    }
    if (o + 14 < max) {
        k = (u32)v == 0x80000000;       // (the smallest number of all has to go as a string: a - and what is behind
        if (k)                          // it are two things in a statement)
            *o++ = '\'';
        o += fmt_num(v, o);
        if (k)
            *o++ = '\'';
    } else
        o = max;
    *end = o;
    return p;
}

static int st_text(int n)               // the request to do one is in g_sqlbuf, n bytes: its values go to the
{                                       // statement's memory, and the text is put together where they were
    char head[PARHEAD];
    char path[PATHLEN];
    char b[34];
    const char *val, *nulls;
    char *o, *e;
    int id = get16(g_sqlbuf + 1);
    int q = 0;
    int esc = 0;
    int par = 0;
    int fd, i, k, pars;
    st_path(path, id);
    if (n < 10 || id < 1 || id > MAXSTMT || !(*g_open & (1u << (id - 1))) || (fd = pf_open(path, PF_RDWR)) < 0)
        return fail(1243, "Unknown prepared statement handler given to EXECUTE", 0);
    memcpy(g_arena, g_sqlbuf, n);
    pf_read(fd, head, PARHEAD);
    pars = get16(head);
    nulls = g_arena + 10;
    val = nulls + (pars + 7) / 8;
    if (pars > MAXPAR)
        unsupported("parameters sent in pieces");
    else if (pars && *val++) {          // the types come with the values the first time, and are kept
        memcpy(head + 2, val, 2 * pars);
        val += 2 * pars;
        pf_seek(fd, 0);
        pf_write(fd, head, PARHEAD);
    }
    pf_seek(fd, PARHEAD);
    o = g_sqlbuf;
    while (!g_errno && (k = pf_read(fd, b, 32)) > 0)
        for (i = 0; i < k && !g_errno; i++) {
            e = g_sqlbuf + SQLMAX;
            if (!esc)
                q = in_text(q, b + i);
            esc = !esc && q && q != '`' && b[i] == '\\';
            if (q || b[i] != '?')
                e = o < e ? (*o = b[i], o + 1) : o;
            else {
                if (nulls[par >> 3] & (1 << (par & 7))) {
                    if (o + 4 < e)
                        memcpy(o, "NULL", 4);
                    e = o + 4;
                } else
                    val = literal(o, &e, get16(head + 2 + 2 * par), val);
                par++;
            }
            o = e;
            if (o >= g_sqlbuf + SQLMAX)
                fail(1153, "Got a packet bigger than 'max_allowed_packet' bytes", 0);
        }
    pf_close(fd);
    *o = 0;
    return g_errno ? -1 : 0;
}

static int request(NetOut *out)         // a packet from the client, answered: -1 when the client has gone
{
    int n = pk_read(g_sqlbuf, SQLMAX);
    if (n == -1)
        return -1;
    g_errno = 0;
    if (n == -2) {
        fail(1153, "Got a packet bigger than 'max_allowed_packet' bytes", 0);
        out->error(g_errno, g_errmsg);
        return 0;
    }
    if (n < 1)
        return 0;
    g_sqlbuf[n] = 0;
    switch (g_sqlbuf[0]) {
    case 1:                             // quit
        return -1;
    case 2:                             // "use" as a command of its own
        memmove(g_sqlbuf + 5, g_sqlbuf + 1, n);
        memcpy(g_sqlbuf, "use `", 5);
        strcat(g_sqlbuf, "`");
        run(g_sqlbuf, out);
        break;
    case 3:                             // a statement
        run(g_sqlbuf + 1, out);
        break;
    case 4:                             // the columns of a table, the old way: none
    case 27:
        eof();
        flush();
        break;
    case 14:                            // ping
        out->ok(0, 0);
        break;
    case 22:                            // a statement to be prepared, one to be done, one that is not wanted any more
        st_prepare(out, n - 1);         // (that has no answer)
        if (g_errno)
            out->error(g_errno, g_errmsg);
        break;
    case 23:
        if (st_text(n) < 0)
            out->error(g_errno, g_errmsg);
        else {
            g_bin = 1;
            run(g_sqlbuf, out);
            g_bin = 0;
        }
        break;
    case 24:                            // a value in pieces: not known here, and no answer
        break;
    case 25:
        st_close(get16(g_sqlbuf + 1));
        break;
    case 26:                            // forget what was sent for it: nothing is kept
        out->ok(0, 0);
        break;
    default:
        fail(1047, "Unknown command", 0);
        out->error(g_errno, g_errmsg);
    }
    return 0;
}

// Several clients at a time (MySQL Workbench alone comes with two
// connections and keeps both). While nobody is there, accept waits in the
// system; while somebody is, the server takes turns: a new client at the
// socket that listens again, a client that has sent a packet; and when
// nothing happens it naps, the longer the longer nothing happens (20 ms to
// 0.64 s), so that a sleeping server costs the others little.
// On LinCPC a client is a socket of the M4 Board, which has four for all
// the processes: four clients when nothing else has one (the socket that
// listened becomes the connection, and with none free the server listens
// again when one has gone). On the PC sixteen.
#ifdef __LINCPC__
enum { NCONN = 4 };
#else
enum { NCONN = 16 };
#endif
struct Conn {
    int fd;                             // -1: a free place
    int in;                             // logged in
    unsigned open;                      // its prepared statements
    u32 insert_id;                      // its g_insert_id while another is answered
    char db[NAMELEN + 1];               // what g_db and g_name point to while it is answered
    char name[20];
};
static Conn g_cn[NCONN];

void serve(int port)
{
    NetOut out;
    Conn *c, *room;
    int l = -1;                         // the socket that waits for a client, -1: none
    int n, k;
    int nap = 1;
    for (c = g_cn; c < g_cn + NCONN; c++)
        c->fd = -1;
    for (;;) {
        n = 0;
        room = 0;
        for (c = g_cn; c < g_cn + NCONN; c++) {
            if (c->fd < 0)
                room = c;               // a place for one more,
            else
                n++;                    // and the clients here
        }
        k = -1;
        if (room) {
            if (l < 0)
                l = pf_listen(port, !n);
            if (l < 0 && !n) {
                puts("hellendb: cannot listen on that port (is the network up?)");
                return;
            }
            if (l >= 0) {
                k = pf_accept(l, !n);   // with nobody here: wait for somebody
                if (k == -2)
                    pf_hangup(l);
                if (k == -2 || k == l)  // (the board's way: the socket that listened is the connection now)
                    l = -1;
            }
        }
        nap += nap;
        for (c = g_cn; c < g_cn + NCONN; c++) {
            if (c == room && k >= 0) {  // a new client
                memset(c, 0, sizeof(Conn));
                c->fd = k;
            } else if (c->fd < 0 || !pf_ready(c->fd))
                continue;
            g_conn = c->fd;
            g_db = c->db;
            g_user = g_name = c->name;
            g_insert_id = c->insert_id;
            g_open = &c->open;
            g_no = c - g_cn;
            n = c->in ? request(&out) : login(&out);
            c->insert_id = g_insert_id;
            c->in = 1;
            if (n < 0) {
                for (n = 1; n <= MAXSTMT; n++)
                    st_close(n);
                pf_hangup(c->fd);
                c->fd = -1;
            }
            nap = 1;
        }
        if (nap > 1)
            pf_nap(nap > 32 ? 32 : nap / 2);
        if (nap > 64)
            nap = 64;
    }
}
