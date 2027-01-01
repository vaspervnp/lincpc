// store.h - what a BBS keeps (plan item 259): its users, and its boards with their messages
//
// DIR/users       a record of 64 bytes each
// DIR/bN.ix       board N's messages, a record of 64 bytes each, by their numbers; N 0 has the private ones
// DIR/bN          their texts, one behind the other; the older half goes when there are 60,000 bytes
// Two lines may write at once: who does holds DIR/lock.
#ifndef BBS_STORE_H
#define BBS_STORE_H

enum { BOARDS = 9, NAME = 15, SUBJ = 25, TEXT = 3000 };
enum { U_SYSOP = 1, U_OUT = 2, U_ANSI = 4, U_UTF8 = 8, U_KEEP = 16 };   // (U_KEEP: how the letters are, was asked)
enum { M_GONE = 1 };
struct User {
    char name[16];
    char salt[4], hash[8];
    char flags, rows;
    u16 calls, posts, files;
    u16 time, date;                     // of the last call, as the files have them
    u16 seen[BOARDS];
    char left[6];
};
struct Msg {
    u16 no, at, len, time, date;
    char flags;
    char from[NAME], to[NAME], about[SUBJ - 2];
};
struct User g_u;                        // who this is
int g_uno = -1;                         // and the record
struct Msg g_m;
char g_text[TEXT + 2];

char *board_file(int b, const char *more)
{
    char t[8];
    t[0] = 'b';
    t[1] = '0' + b;
    strcpy(t + 2, more);
    return in_dir(t);
}

long size_of(const char *path)          // its bytes, -1: there is none
{
    struct stat st;
    return stat(path, &st) < 0 ? -1L : st.st_sizehi * 65536L + st.st_size;
}

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int same(const char *a, const char *b)  // but for capitals
{
    while (*a && low(*a & 255) == low(*b & 255)) {
        a++;
        b++;
    }
    return !*a && !*b;
}

void now(u16 *time, u16 *date)
{
    struct lc_time t;
    gettime(&t);
    *time = (u16)((t.hour & 255) << 11 | (t.minute & 255) << 5 | (t.second & 255) >> 1);
    *date = (u16)((t.year - 1980) << 9 | (t.month & 255) << 5 | (t.day & 255));
}

void lock()
{
    int k;
    char t[72];
    strcpy(t, g_dir);
    strcat(t, "/lock");
    for (k = 0; k < 100 && mkdir(t, 0700) < 0; k++)
        msleep(100);                    // (after ten seconds whoever had it is no more)
}

void unlock()
{
    rmdir(in_dir("lock"));
}

// ---- users -------------------------------------------------------------------------------------------------------
int user_get(int k, struct User *u)     // record k: 1 there is one
{
    int fd = open(in_dir("users"), O_RDONLY, 0), ok;
    ok = fd >= 0 && k >= 0 && lseek(fd, (long)k * sizeof(struct User)) >= 0 && read(fd, (char *)u, sizeof *u) == sizeof *u;
    if (fd >= 0)
        close(fd);
    return ok;
}

int user_find(const char *name, struct User *u)         // the record's number, -1: nobody of that name
{
    int fd = open(in_dir("users"), O_RDONLY, 0), k = 0;
    while (fd >= 0 && read(fd, (char *)u, sizeof(struct User)) == sizeof(struct User)) {
        if (same(u->name, name)) {
            close(fd);
            return k;
        }
        k++;
    }
    if (fd >= 0)
        close(fd);
    return -1;
}

int user_keep(int k, struct User *u)    // k -1: a new one. The record's number, -1 it cannot be written
{
    int fd, r;
    lock();
    fd = open(in_dir("users"), O_RDWR | O_CREAT, 0600);
    r = -1;
    if (fd >= 0) {
        if (k < 0)
            k = (int)(size_of(g_f) / (int)sizeof(struct User));
        lseek(fd, (long)k * (int)sizeof(struct User));
        if (write(fd, (char *)u, sizeof(struct User)) == sizeof(struct User))
            r = k;
        close(fd);
    }
    unlock();
    return r;
}

// ---- boards ------------------------------------------------------------------------------------------------------
int g_ix = -1;                          // the index that is being read

int first(int b)                        // from the beginning of board b: 0 it has nothing
{
    if (g_ix >= 0)
        close(g_ix);
    g_ix = open(board_file(b, ".ix"), O_RDONLY, 0);
    return g_ix >= 0;
}

int next_m()                            // the next message into g_m, 0: that was all
{
    return g_ix >= 0 && read(g_ix, (char *)&g_m, sizeof g_m) == sizeof g_m;
}

int mine(int b)                         // may this user see g_m?
{
    if (g_m.flags & M_GONE)
        return 0;
    return b || same(g_m.to, g_u.name) || same(g_m.from, g_u.name);
}

int fresh(int b)                        // so many that the user has not seen
{
    int n = 0;
    first(b);
    while (next_m())
        if (g_m.no > g_u.seen[b] && mine(b) && !same(g_m.from, g_u.name))
            n++;
    return n;
}

int text_of(int b)                      // the text of g_m into g_text
{
    int fd = open(board_file(b, ""), O_RDONLY, 0), n = 0;
    if (fd >= 0) {
        lseek(fd, (long)g_m.at);
        n = read(fd, g_text, g_m.len > TEXT ? TEXT : g_m.len);
        close(fd);
    }
    g_text[n > 0 ? n : 0] = 0;
    return n > 0;
}

void trim(int b, u16 upto)              // the texts before that place go, and their messages
{
    char to[72], part[128];             // (g_text has the message that wants the room)
    int in = open(board_file(b, ""), O_RDONLY, 0), out, n;
    strcpy(to, board_file(b, "~"));
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    lseek(in, (long)upto);
    while (out >= 0 && (n = read(in, part, 128)) > 0)
        write(out, part, n);
    close(in);
    close(out);
    unlink(board_file(b, ""));
    rename(to, board_file(b, ""));
    first(b);
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while (next_m())
        if (g_m.at >= upto) {
            g_m.at -= upto;
            write(out, (char *)&g_m, sizeof g_m);
        }
    close(out);
    close(g_ix);
    g_ix = -1;
    unlink(board_file(b, ".ix"));
    rename(to, board_file(b, ".ix"));
}

int post(int b, const char *to, const char *about)      // g_text as a new message: its number, 0 it cannot be written
{
    int fd, n = strlen(g_text), no = 0, ok;
    unsigned end = 0, cut = 0;
    struct Msg m;
    lock();
    first(b);
    while (next_m()) {
        no = g_m.no;
        end = g_m.at + g_m.len;
        if (!cut && end > 30000u)
            cut = end;
    }
    if (end + n > 60000u) {
        trim(b, (u16)cut);
        end -= cut;
    }
    memset((char *)&m, 0, sizeof m);
    m.no = (u16)(no + 1);
    m.at = (u16)end;
    m.len = (u16)n;
    now(&m.time, &m.date);
    strcpy(m.from, g_u.name);
    strcpy(m.to, to);
    strcpy(m.about, about);
    fd = open(board_file(b, ""), O_WRONLY | O_CREAT, 0600);
    ok = fd >= 0 && lseek(fd, (long)end) >= 0 && write(fd, g_text, n) == n;
    if (fd >= 0)
        close(fd);
    if (ok) {
        fd = open(board_file(b, ".ix"), O_WRONLY | O_CREAT | O_APPEND, 0600);
        ok = fd >= 0 && write(fd, (char *)&m, sizeof m) == sizeof m;
        if (fd >= 0)
            close(fd);
    }
    unlock();
    return ok ? no + 1 : 0;
}

void gone(int b, u16 no)                // message no of it is deleted
{
    int k = 0, fd;
    lock();
    first(b);
    while (next_m()) {
        if (g_m.no == no) {
            g_m.flags |= M_GONE;
            fd = open(board_file(b, ".ix"), O_RDWR, 0);
            if (fd >= 0) {
                lseek(fd, (long)k * (int)sizeof g_m);
                write(fd, (char *)&g_m, sizeof g_m);
                close(fd);
            }
            break;
        }
        k++;
    }
    unlock();
}
#endif
