// proto.cpp - MariaDB's client/server protocol, as much of it as a client
// needs to log in, send statements and get rows back: the mariadb and mysql
// command line clients and the connectors of most languages.
//
// Everything travels in packets: 3 bytes of length, a number that counts up
// within one question and its answer, then the bytes. A client is served
// until it leaves, then the next one: one at a time.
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
static char g_name[20];                 // who logged in

static void flush(void)
{
    if (g_on)
        pf_send(g_conn, g_obuf, g_on);
    g_on = 0;
}

static void pk_start(void)
{
    g_pn = 4;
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
    pk_bytes(p, n);
}

static void pk_send(void)
{
    int n = g_pn - 4;
    int k;
    const char *p = g_pk;
    g_pk[0] = n & 255;
    g_pk[1] = (n >> 8) & 255;
    g_pk[2] = 0;
    g_pk[3] = g_seq++;
    n = g_pn;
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
        pk_start();
        pk_num(ncols);
        pk_send();
    }
    void column(const char *name, int len, int type, int width) {
        pk_start();
        pk_str("def", 3);
        pk_str(g_db, strlen(g_db));
        pk_byte(0);                     // the table, and its real name
        pk_byte(0);
        pk_str(name, len);
        pk_str(name, len);
        pk_byte(12);
        pk_16(type == V_INT ? 63 : 8);  // numbers, or text in latin1
        pk_16(width);
        pk_16(0);
        pk_byte(type == V_INT ? 3 : 253);       // a long, or a string of some length
        pk_16(0);
        pk_byte(0);
        pk_16(0);
        pk_send();
    }
    void columns_end() {
        eof();
        pk_start();
    }
    void cell(const Value *v) {
        char num[12];
        if (v->type == V_NULL)
            pk_byte(251);
        else if (v->type == V_INT)
            pk_str(num, fmt_num(v->num, num));
        else
            pk_str(v->str, v->len);
    }
    void row_end() {
        pk_send();
        pk_start();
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

static void session(void)
{
    NetOut out;
    int n;
    if (login(&out) < 0)
        return;
    for (;;) {
        n = pk_read(g_sqlbuf, SQLMAX);
        if (n == -1)
            return;
        g_errno = 0;
        if (n == -2) {
            fail(1153, "Got a packet bigger than 'max_allowed_packet' bytes", 0);
            out.error(g_errno, g_errmsg);
            continue;
        }
        if (n < 1)
            continue;
        g_sqlbuf[n] = 0;
        switch (g_sqlbuf[0]) {
        case 1:                         // quit
            return;
        case 2:                         // "use" as a command of its own
            memmove(g_sqlbuf + 5, g_sqlbuf + 1, n);
            memcpy(g_sqlbuf, "use `", 5);
            strcat(g_sqlbuf, "`");
            run(g_sqlbuf, &out);
            break;
        case 3:                         // a statement
            run(g_sqlbuf + 1, &out);
            break;
        case 4:                         // the columns of a table, the old way: none
        case 27:
            eof();
            flush();
            break;
        case 14:                        // ping
            out.ok(0, 0);
            break;
        default:
            fail(1047, "Unknown command", 0);
            out.error(g_errno, g_errmsg);
        }
    }
}

void serve(int port)
{
    for (;;) {
        g_conn = pf_serve(port);
        if (g_conn < 0) {
            puts("hellendb: cannot listen on that port (is the network up?)");
            return;
        }
        g_db[0] = 0;
        g_insert_id = 0;
        g_on = 0;
        session();
        g_user = "root";
        pf_hangup(g_conn);
    }
}
