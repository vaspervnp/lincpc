// asksql.h - a program that asks HellenDB (plan item 260): hellendb beside it, statements and answers through two pipes
//
//      db_start("-d /my/data")                 hellendb's own words; also "-h 192.168.1.5 -u me -psecret": a server elsewhere
//      if (db_ask("select * from items"))      1: it was understood; 0: db_err says why not
//          while (db_line(line, sizeof line))  the names of the columns first, then the rows, TABs between the values
//      db_stop()
//
// The answer has to be read to its end before the next statement. After each statement another one is sent whose answer is a
// mark: that is how the end is known. (sdk/hellendb/workbench.cs does the same in C#.)
#ifndef HDB_ASKSQL_H
#define HDB_ASKSQL_H
#include <string.h>
#include <unistd.h>

int db_in = -1, db_out = -1;            // to hellendb, and from it
char db_buf[256], db_err[80];
int db_at, db_n, db_more;               // db_more: an answer is being read
int db_rows;                            // lines of it so far

int db_start(const char *words)         // 0, or -1: it is not there
{
    int a[2], b[2], pid;
    char fds[4];
    if (pipe(a) < 0 || pipe(b) < 0)
        return -1;
    fds[0] = a[0];
    fds[1] = fds[2] = b[1];
    fds[3] = 1;
    pid = spawnfd("/usr/bin/hellendb", words, fds);
    close(a[0]);
    close(b[1]);
    db_in = a[1];
    db_out = b[0];
    return pid < 0 ? -1 : 0;
}

void db_stop()
{
    close(db_in);                       // (at the end of its input it ends)
    close(db_out);
    db_in = db_out = -1;
}

int db_raw(char *to, int size)          // a line as it comes, cut at size: 0 hellendb has ended
{
    int n = 0, c;
    for (;;) {
        if (db_at == db_n) {
            db_at = 0;
            db_n = read(db_out, db_buf, sizeof db_buf);
            if (db_n <= 0) {
                db_n = 0;
                strcpy(db_err, "hellendb has ended");
                to[n] = 0;
                return 0;
            }
        }
        c = db_buf[db_at++];
        if (c == '\n')
            break;
        if (n < size - 1)
            to[n++] = c;
    }
    to[n] = 0;
    return 1;
}

int db_line(char *to, int size)         // 0: that was the answer
{
    if (!db_more)
        return 0;
    while (db_raw(to, size)) {
        if (!strcmp(to, "~fm~")) {
            db_raw(to, size);           // (the mark's value, after its name)
            break;
        }
        if (!memcmp(to, "ERROR ", 6)) {
            char *p = strchr(to, ')');
            p = p && p[1] == ':' ? p + 3 : to;
            if (!db_err[0]) {
                int n = strlen(p) < 79 ? strlen(p) : 79;
                memcpy(db_err, p, n);
                db_err[n] = 0;
            }
            continue;
        }
        db_rows++;
        return 1;
    }
    db_more = 0;
    return 0;
}

void db_end()                           // the rest of an answer is not wanted
{
    char t[16];
    while (db_line(t, sizeof t))
        ;
}

void db_ask(const char *s)
{
    db_end();
    db_err[0] = 0;
    db_rows = 0;
    write(db_in, s, strlen(s));
    write(db_in, ";\nselect '~fm~';\n", 17);
    db_more = 1;
}

int db_do(const char *s)                // one without an answer: 1 done, 0 db_err says why not
{
    db_ask(s);
    db_end();
    return !db_err[0];
}

int db_one(const char *s, char *to, int size)           // the first row of the answer: 0 there is none
{
    int ok;
    db_ask(s);
    ok = db_line(to, size) && db_line(to, size);
    db_end();
    if (!ok)
        to[0] = 0;
    return ok && !db_err[0];
}

char *db_quote(char *to, const char *s)         // 'it''s' behind what stands in to: where that ends
{
    *to++ = '\'';
    for (; *s; s++) {
        if (*s == '\'' || *s == '\\')
            *to++ = *s;
        *to++ = *s;
    }
    *to++ = '\'';
    *to = 0;
    return to;
}
#endif
