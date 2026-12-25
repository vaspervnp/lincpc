// hellendb.cpp - HellenDB: a small relational database that speaks MariaDB
//
//      hellendb [-d directory] [-t] [database]     statements typed at the terminal, or from a file
//                                                  (-t: answers in boxes also when they go to a file)
//      hellendb [-d directory] -e "statement"      one statement
//      hellendb [-d directory] -s [-p port]        a server for MariaDB clients (port 3306)
//      hellendb -h host [-P port] [-u user] [-p[password]] [-t] [database | -e "statement"]
//                                                  a client: the statements go to a server (client.cpp)
//
// On LinCPC:  tools/lcc.py sdk/hellendb/hellendb.cpp -o HELLENDB --pages 35
// On Linux:   g++ -funsigned-char -o hellendb sdk/hellendb/hellendb.cpp
//
// This file is the whole program for the compiler: it takes the others in.
#include "hdb.h"
#ifdef __LINCPC__
#include "pf_lincpc.cpp"
#else
#include "pf_linux.cpp"
#endif
#include "util.cpp"
#include "sha1.cpp"
#include "store.cpp"
#include "index.cpp"
#include "sql.cpp"
#include "exec.cpp"
#include "alter.cpp"
#include "proto.cpp"

// ---- answers on the terminal ----
enum { T_TABS, T_MEASURE, T_TABLE };

class TermOut : public Out {
    int n, at;                          // columns, and the one the next cell belongs to
    u32 rows, expected;
    int width[MAXSEL];
    char right[MAXSEL];                 // numbers stand at the right
    const char *name[MAXSEL];
    int len[MAXSEL];
    void rule();
    void pad(int count);
    void heads();
public:
    int mode;                           // T_TABS: columns apart by tabs, as mysql -B. T_MEASURE and then
                                        // T_TABLE: the statement is run twice, the second time for a box
    void ok(u32 affected, u32 insert_id);
    void error(int code, const char *text);
    void begin(int ncols);
    void column(const char *name, int len, int type, int width);
    void columns_end();
    void cell(const Value *v);
    void row_end();
    void end();
};

static void put(const char *p, int n)
{
    while (n-- > 0)
        putchar(*p++);
}

void TermOut::pad(int count)
{
    while (count-- > 0)
        putchar(' ');
}

void TermOut::rule()
{
    int i, k;
    for (i = 0; i < n; i++) {
        putchar('+');
        for (k = 0; k < width[i] + 2; k++)
            putchar('-');
    }
    puts("+");
}

void TermOut::heads()                   // the line of headings, once it is known that rows follow
{
    int i;
    if (mode == T_TABLE)
        rule();
    for (i = 0; i < n; i++) {
        if (mode == T_TABLE)
            printf("| ");
        else if (i)
            putchar(9);
        put(name[i], len[i]);
        if (mode == T_TABLE)
            pad(width[i] - len[i] + 1);
    }
    puts(mode == T_TABLE ? "|" : "");
    if (mode == T_TABLE)
        rule();
}

void TermOut::ok(u32 affected, u32 insert_id)
{
    if (mode == T_TABS)
        return;
    printf("Query OK, %u row%s affected\n\n", (unsigned)affected, affected == 1 ? "" : "s");
}

void TermOut::error(int code, const char *text)
{
    printf("ERROR %d (%s): %s\n", code, sqlstate(code), text);
    if (mode != T_TABS)
        puts("");
}

void TermOut::begin(int ncols)
{
    n = ncols;
    at = 0;
    if (mode == T_MEASURE)
        expected = 0;
    rows = 0;
}

void TermOut::column(const char *text, int length, int type, int w)
{
    name[at] = text;
    len[at] = length;
    right[at] = type != V_STR;
    if (mode == T_MEASURE)
        width[at] = length;
    at++;
}

void TermOut::columns_end()
{
    at = 0;
}

void TermOut::cell(const Value *v)
{
    char num[12];
    const char *p = "NULL";
    int k = 4;
    if (v->type == V_INT) {
        k = fmt_num(v->num, num);
        p = num;
    } else if (v->type == V_STR) {
        p = v->str;
        k = v->len;
    }
    if (mode == T_MEASURE) {
        if (k > width[at])
            width[at] = k;
    } else {
        if (at == 0 && rows == 0)
            heads();
        if (mode == T_TABS) {
            if (at)
                putchar(9);
            put(p, k);
        } else {
            printf("| ");
            if (right[at])
                pad(width[at] - k);
            put(p, k);
            pad(right[at] ? 1 : width[at] - k + 1);
        }
    }
    at++;
}

void TermOut::row_end()
{
    if (mode == T_MEASURE)
        expected++;
    else
        puts(mode == T_TABLE ? "|" : "");
    rows++;
    at = 0;
}

void TermOut::end()
{
    if (mode != T_TABLE)
        return;
    if (rows == 0)
        puts("Empty set\n");
    else {
        rule();
        printf("%u row%s in set\n\n", (unsigned)rows, rows == 1 ? "" : "s");
    }
}

static TermOut g_term;

static void answer(char *sql, int boxes)
{
    g_term.mode = T_TABS;
    if (parse(sql) == 0) {
        if (boxes && (g_st.kind == S_SELECT || (g_st.kind >= S_SHOW_DBS && g_st.kind <= S_SHOW_NONE))) {
            g_term.mode = T_MEASURE;    // once for the widths of the columns,
            execute(&g_term);
        }
        if (!g_errno) {
            if (boxes)
                g_term.mode = T_TABLE;  // and once more to print
            execute(&g_term);
        }
    }
    if (g_errno) {
        if (boxes)
            g_term.mode = T_TABLE;
        g_term.error(g_errno, g_errmsg);
    }
}

#include "client.cpp"

static void shell(int boxes)            // statements from the terminal or from a file: each ends with ;
{
    char prompt[40];
    int tty = pf_isatty();
    char *z;
    int len = 0;
    int last = 0;
    int n;
    if (tty)
        puts("HellenDB " HDB_VERSION ". Statements end with ;  quit leaves.\n");
    while (!last) {
        prompt[0] = 0;
        if (tty) {
            strcpy(prompt, len ? "    -> " : "HellenDB [");
            if (!len) {
                strcat(prompt, g_db[0] ? g_db : "(none)");
                strcat(prompt, "]> ");
            }
        }
        n = pf_getline(prompt, g_sqlbuf + len, SQLMAX - len);
        if (n < 0)
            break;
        z = strchr(g_sqlbuf + len, 26);         // (a file from a CP/M disc ends with these)
        if (z) {
            n = z - (g_sqlbuf + len);
            last = 1;
        }
        if (len == 0 && (ieq(g_sqlbuf, n, "quit") || ieq(g_sqlbuf, n, "exit") || ieq(g_sqlbuf, n, "\\q")))
            break;
        len += n;
        while (len > 0 && (g_sqlbuf[len - 1] == ' ' || g_sqlbuf[len - 1] == 13 || g_sqlbuf[len - 1] == 10))
            len--;
        g_sqlbuf[len] = 0;
        if (len == 0)
            continue;
        if (g_sqlbuf[len - 1] == ';') {
            if (c_fd < 0)
                answer(g_sqlbuf, tty || boxes);
            else {
                g_sqlbuf[len - 1] = 0;  // (a server wants no ;)
                if (c_answer(g_sqlbuf, tty || boxes) < 0)
                    break;
            }
            len = 0;
        } else if (len >= SQLMAX - 2) {
            puts("ERROR: a statement may have 640 characters");
            len = 0;
        } else
            g_sqlbuf[len++] = 10;         // it goes on in the next line
    }
    if (tty)
        puts("Bye");
}

static void make_dirs(char *path)       // the directory, and those above it
{
    char *p;
    for (p = path + 1; *p; p++)
        if (*p == '/') {
            *p = 0;
            pf_mkdir(path);
            *p = '/';
        }
    pf_mkdir(path);
}

int main(int argc, char **argv)
{
    char use[NAMELEN + 12];
    const char *one = 0;
    const char *db = 0;
    const char *host = 0;
    const char *user = "root";
    char password[40];
    int ask = 0;
    int server = 0;
    int boxes = 0;
    int port = 3306;
    int i;
    strcpy(g_data, PF_DATA);
    password[0] = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-s") == 0)
            server = 1;
        else if (strcmp(argv[i], "-t") == 0)
            boxes = 1;
        else if (strcmp(argv[i], "-d") == 0 && i + 1 < argc && strlen(argv[i + 1]) < PATHLEN - 2 * NAMELEN - 4)
            strcpy(g_data, argv[++i]);
        else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc && argv[i + 1][0] >= '0' && argv[i + 1][0] <= '9')
            port = atoi(argv[++i]);     // (the server's port; -P too)
        else if (strcmp(argv[i], "-P") == 0 && i + 1 < argc)
            port = atoi(argv[++i]);
        else if (strcmp(argv[i], "-p") == 0)
            ask = 1;                    // a client's password: asked for
        else if (argv[i][0] == '-' && argv[i][1] == 'p' && strlen(argv[i]) < 40)
            strcpy(password, argv[i] + 2);      // -psecret, as mysql has it
        else if (strcmp(argv[i], "-h") == 0 && i + 1 < argc)
            host = argv[++i];
        else if (strcmp(argv[i], "-u") == 0 && i + 1 < argc)
            user = argv[++i];
        else if (strcmp(argv[i], "-e") == 0 && i + 1 < argc)
            one = argv[++i];
        else if (argv[i][0] != '-' && strlen(argv[i]) <= NAMELEN)
            db = argv[i];
        else {
            puts("usage: hellendb [-d directory] [-t] [database | -e \"statement\" | -s [-p port]]\n"
                 "       hellendb -h host [-P port] [-u user] [-p[password]] [-t] [database | -e \"statement\"]");
            return 2;
        }
    }
    if (host) {                         // a client of a server elsewhere
        if (ask)
            pf_getpass("Enter password: ", password, 40);
        if (c_login(host, port, user, password, db) < 0)
            return 1;
        if (one) {
            strcpy(g_sqlbuf, one);
            i = c_answer(g_sqlbuf, boxes || pf_isatty());
        } else {
            shell(boxes);
            i = 0;
        }
        c_quit();
        return i ? 1 : 0;
    }
    g_tab[0].fd = -1;
    g_tab[1].fd = -1;
    if (!pf_isdir(g_data))
        make_dirs(g_data);
    if (!pf_isdir(g_data)) {
        printf("hellendb: cannot use the directory %s\n", g_data);
        return 1;
    }
    if (server) {
        printf("hellendb: serving %s on port %d\n", g_data, port);
        serve(port);
        return 1;
    }
    if (db) {
        strcpy(use, "use `");
        strcat(use, db);
        strcat(use, "`");
        answer(use, 0);
        if (g_errno)
            return 1;
    }
    if (one) {
        strcpy(g_sqlbuf, one);
        answer(g_sqlbuf, boxes || pf_isatty());
        return g_errno ? 1 : 0;
    }
    shell(boxes);
    return 0;
}
