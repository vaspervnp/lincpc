// bbs.cpp - bbs: a board where others call by telnet: messages, files, games (plan item 259)
//
//      bbs                 on this machine itself, as its keeper (sysop) does
//      bbs -l N            line N: a caller, at the descriptors 0 and 1 (bbsd, the service, starts it)
//
//      on LinCPC:  tools/lcc.py sdk/bbs/bbs.cpp -o BBS --pages 38
//      on Linux:   g++ -funsigned-char -o bbs sdk/bbs/bbs.cpp         (for its tests)
//
// Each caller has a process. All of them run as the user bbs and not as root: what comes from outside, a game's saved places
// too, can write where that one may. The passwords are the BBS's own, hashed as those of LinCPC; over the line they go as
// they are, as all that telnet carries.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#ifdef __LINCPC__
#include <lincpc.h>
typedef unsigned u16;
#else
#include "../../tests/bbs/pc.h"
#endif
#ifndef __LINCPC__
#define long int                        // (pwcheck.h's are of 32 bits)
#endif
#define PW_FILE g_text                  // (a message's place: none is being written while accounts are read)
extern char g_text[];
#include "../desk/pwcheck.h"
#undef long
#include "line.h"
#define X_BUF g_text                    // (nor while a file goes or comes)
#include "xmodem.h"
#include "conf.h"
#include "store.h"

int g_line;                             // which one this is, 0: on this machine
int g_talk;                             // as much of the conversation as was seen here
long g_began;

// ---- showing things ----------------------------------------------------------------------------------------------
int show(const char *name)              // a text of ours: 0 there is none
{
    char t[130];
    int fd = open(in_dir(name), O_RDONLY, 0), n, k;
    if (fd < 0)
        return 0;
    while (!l_gone && !l_skip && (n = read(fd, t, 128)) > 0) {
        while (n && (t[n - 1] & 0x80) && read(fd, t + n, 1) == 1)       // (no letter in two pieces)
            if ((t[n++] & 0xC0) != 0x80 || n == 129)
                break;
        t[n] = 0;
        for (k = 0; k < n; k++)
            if (t[k] == 13 || !t[k])
                t[k] = ' ';
        put(t);
    }
    close(fd);
    return 1;
}

void day(u16 date, u16 time)            // 24.12. 18:30
{
    char t[14];
    int d = date & 31, m = date >> 5 & 15, h = time >> 11 & 31, i = time >> 5 & 63;
    t[0] = '0' + d / 10; t[1] = '0' + d % 10; t[2] = '.';
    t[3] = '0' + m / 10; t[4] = '0' + m % 10; t[5] = '.'; t[6] = ' ';
    t[7] = '0' + h / 10; t[8] = '0' + h % 10; t[9] = ':';
    t[10] = '0' + i / 10; t[11] = '0' + i % 10; t[12] = 0;
    put(t);
}

void item_(int c)
{
    char t[2];
    t[0] = c;
    t[1] = 0;
    say("  ");
    code("7m");
    put(t);
    code("m");
    say("  ");
    put(l_tit);
}

void item(int c, const char *what)      // a line of a menu
{
    strcpy(l_tit, what);
    item_(c);
}

void news_of(int n, const char *what)
{
    if (n) {
        say(", ");
        num(n);
        put(what);
    }
    say("\n");
}

void keep_me(int pass)                  // the user's record; what the keeper has changed in it meanwhile stays (pass: but the password)
{
    struct User u;
    int fd = open(in_dir("users"), O_RDONLY, 0), ok;
    if (fd < 0)
        return;
    lseek(fd, (long)g_uno * (int)sizeof u);
    ok = read(fd, (char *)&u, sizeof u) == sizeof u && same(u.name, g_u.name);
    close(fd);
    if (!ok)
        return;
    g_u.flags = (g_u.flags & ~(U_SYSOP | U_OUT)) | (u.flags & (U_SYSOP | U_OUT));
    if (!pass)
        memcpy(g_u.salt, u.salt, 12);   // (and the hash behind it)
    user_keep(g_uno, &g_u);
    if (g_u.flags & U_OUT) {            // (barred while they are here)
        say("\nThe keeper of this BBS ends the call.\n");
        flush();
        l_gone = 1;
    }
}

// ---- writing -----------------------------------------------------------------------------------------------------
enum { LINES = 60 };

int editor(int keep)                    // a text into g_text, a line each; an empty line asks what to do. keep: what is in it stays. 1 it is to go
{
    char l[82];
    int n = keep ? strlen(g_text) : 0, c, k, at, i;
    g_text[n] = 0;
    say("Write, RETURN ends a line. An empty line: what now?\n");
    for (;;) {
        say("> ");
        l[0] = 0;
        if (line_of(l, l_cols > 80 ? 80 : l_cols - 3, 0) < 0)
            return 0;
        if (l[0]) {
            k = strlen(l);
            if (n + k + 1 >= TEXT) {
                say("It is full: that line has no room.\n");
                continue;
            }
            memcpy(g_text + n, l, k);
            n += k;
            g_text[n++] = '\n';
            g_text[n] = 0;
            continue;
        }
        say("S send, L list, C change a line, E an empty line, A away with it, RETURN go on: ");
        c = choice();
        if (!c)
            return 0;
        if (c == 's') {
            if (n)
                return 1;
            say("There is nothing in it.\n");
        } else if (c == 'a')
            return 0;
        else if (c == 'e') {
            if (n + 1 < TEXT) {
                g_text[n++] = '\n';
                g_text[n] = 0;
            }
        } else if (c == 'l' || c == 'c') {
            for (at = k = 0; at < n;) {
                num(++k);
                say(": ");
                for (i = at; g_text[i] != '\n'; i++)
                    ;
                g_text[i] = 0;
                put(g_text + at);
                g_text[i] = '\n';
                say("\n");
                at = i + 1;
            }
            if (c == 'c') {
                say("Which one? ");
                l[0] = 0;
                if (line_of(l, 4, 0) < 0)
                    return 0;
                k = atoi(l);
                for (at = 0; k > 1 && at < n; at++)
                    if (g_text[at] == '\n')
                        k--;
                if (k != 1 || at >= n)
                    continue;
                for (i = at; g_text[i] != '\n'; i++)
                    ;
                k = i - at;
                if (k > 79)
                    k = 79;
                memcpy(l, g_text + at, k);
                l[k] = 0;
                say("> ");
                if (line_of(l, 80, 0) < 0)
                    return 0;
                k = strlen(l);
                if (!k)
                    i++;                // (an empty one: the line goes)
                if (n - (i - at) + k >= TEXT) {
                    say("It is full.\n");
                    continue;
                }
                memmove(g_text + at + k, g_text + i, n - i + 1);
                memcpy(g_text + at, l, k);
                n += k - (i - at);
            }
        }
    }
}

void cut(char *s, int n)                // n bytes of it at most, no letter in two
{
    if ((int)strlen(s) <= n)
        return;
    while (n && (s[n] & 0xC0) == 0x80)
        n--;
    s[n] = 0;
}

void write_m(int b, const char *who, const char *what)  // a message, or an answer: to whom, about what
{
    char to[NAME + 1], about[SUBJ];
    struct User u;
    strcpy(to, who);
    strcpy(about, what);
    if (!b && !to[0])
        for (;;) {
            say("To: ");
            if (line_of(to, NAME, 0) <= 0)
                return;
            if (user_find(to, &u) >= 0) {
                strcpy(to, u.name);
                break;
            }
            say("Nobody here has that name.\n");
            to[0] = 0;
        }
    say("About: ");
    if (line_of(about, SUBJ - 2, 0) <= 0)
        return;
    if (!editor(what[0] != 0)) {
        say("It was not sent.\n");
        return;
    }
    int no = post(b, to, about);
    if (!no) {
        say("It could not be kept: the disk is full.\n");
        return;
    }
    if (g_u.seen[b] + 1 == no)          // (one's own is not new to oneself)
        g_u.seen[b] = no;
    g_u.posts++;
    keep_me(0);
    say("It is there.\n");
}

// ---- reading -----------------------------------------------------------------------------------------------------
void quote()                            // g_text with "> " before its first lines
{
    int n = strlen(g_text), at = 0, k = 0;
    while (at < n && k < 8 && n < TEXT - 4) {
        memmove(g_text + at + 2, g_text + at, n - at + 1);
        g_text[at] = '>';
        g_text[at + 1] = ' ';
        n += 2;
        k++;
        while (g_text[at] && g_text[at++] != '\n')
            ;
    }
    g_text[at] = 0;
}

int find_m(int b, u16 no, int way)      // the first from number no on (way 1), or the last up to it (-1): 1 it is in g_m
{
    struct Msg m;
    int ok = 0;
    first(b);
    while (next_m()) {
        if (!mine(b))
            continue;
        if (way > 0 && g_m.no >= no)
            return 1;
        if (way < 0 && g_m.no <= no) {
            memcpy((char *)&m, (char *)&g_m, sizeof m);
            ok = 1;
        }
    }
    if (ok)
        memcpy((char *)&g_m, (char *)&m, sizeof m);
    return ok;
}

void read_m(int b, u16 no)              // messages one after the other, from number no on
{
    char who[NAME], about[SUBJ + 4];
    int c, ok = find_m(b, no, 1);
    u16 at;
    if (!ok)
        say("There is none.\n");
    while (ok && !l_gone) {
        at = g_m.no;
        text_of(b);
        clear();
        code("7m");
        say(" ");
        num(at);
        say(" ");
        put(g_m.about);
        say(" ");
        code("m");
        say("\nFrom ");
        put(g_m.from);
        if (g_m.to[0]) {
            say(" to ");
            put(g_m.to);
        }
        say(", ");
        day(g_m.date, g_m.time);
        say("\n\n");
        put(g_text);
        if (at > g_u.seen[b])
            g_u.seen[b] = at;
        int own = same(g_m.from, g_u.name) || (!b && same(g_m.to, g_u.name)) || g_u.flags & U_SYSOP;
        do {
            l_skip = 0;
            say(own ? "\nRETURN next, - the one before, A answer, D delete, Q enough: " : "\nRETURN next, - the one before, A answer, Q enough: ");
            c = choice();
        } while (c && c != 13 && c != ' ' && c != '-' && c != 'a' && c != 'q' && !(c == 'd' && own));
        if (!c || c == 'q')
            break;
        if (c == 'a') {
            strcpy(who, g_m.from);
            strcpy(about, begins(g_m.about, "Re: ") ? "" : "Re: ");
            strcat(about, g_m.about);
            cut(about, SUBJ - 3);
            if (yes("With its first lines in it?", 0))
                quote();
            else
                g_text[0] = 0;
            write_m(b, who, about);
            hold();
        } else if (c == 'd' && yes("Delete it?", 0)) {
            gone(b, at);
            say("It is gone.\n");
        }
        ok = c == '-' ? at > 1 && find_m(b, at - 1, -1) : find_m(b, at + 1, 1);
        if (!ok)
            say(c == '-' ? "That was the first.\n" : "That was the last.\n");
    }
    keep_me(0);
}

void list_m(int b)
{
    int n = 0;
    title(g_board[b]);
    first(b);
    while (next_m() && !l_skip && !l_gone)
        if (mine(b)) {
            char t[8];
            itoa(g_m.no, t);
            say(g_m.no > g_u.seen[b] ? "*" : " ");
            column(t, 6);
            column(g_m.from, 15);
            column(g_m.about, SUBJ);
            if (l_cols >= 64)
                day(g_m.date, g_m.time);
            say("\n");
            n++;
        }
    if (!n)
        say("Nothing yet.\n");
}

void board(int b)
{
    char t[8];
    int c, n;
    for (;;) {
        n = fresh(b);
        title(g_board[b]);
        item('R', "read the new ones");
        news_of(n, "");
        item('L', "list\n");
        item('N', "from a number on\n");
        item('W', "write one\n");
        item('Q', "back\n\n? ");
        c = choice();
        if (c == 'r')
            read_m(b, g_u.seen[b] + 1);
        else if (c == 'l')
            list_m(b);
        else if (c == 'n') {
            say("Number: ");
            t[0] = 0;
            if (line_of(t, 6, 0) > 0)
                read_m(b, (u16)atoi(t));
        } else if (c == 'w') {
            g_text[0] = 0;
            write_m(b, "", "");
        } else if (c == 'q' || c == 13 || !c)
            return;
        hold();
        if (l_gone)
            return;
    }
}

void boards()
{
    int c, b;
    for (;;) {
        title("Boards");
        for (b = 1; b < g_boards; b++) {
            item('0' + b, g_board[b]);
            news_of(fresh(b), " new");
        }
        item('Q', "back\n\n? ");
        c = choice();
        if (c > '0' && c < '0' + g_boards)
            board(c - '0');
        else if (c == 'q' || c == 13 || !c)
            return;
    }
}

// ---- files -------------------------------------------------------------------------------------------------------
int good_name(const char *s)            // 1 to 14 letters that a file may have, and none to lead it elsewhere
{
    int n = 0;
    if (*s == '.' || *s == '-')
        return 0;
    for (; *s; s++, n++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') || *s == '.' || *s == '-' || *s == '_'))
            return 0;
    return n > 0 && n < 15;
}

char *a_file(const char *name)
{
    char t[24];
    strcpy(t, "files/");
    strcat(t, name);
    return in_dir(t);
}

// the line of a file in DIR/files.txt: NAME, who brought it, what it is, TABs between them. 1 it is in l
int about_file(const char *name, char *l, int size)
{
    int fd = open(in_dir("files.txt"), O_RDONLY, 0), n, k = 0, i, ok = 0, len = strlen(name);
    while (fd >= 0 && !ok && (n = read(fd, x_buf, 1024)) > 0)
        for (i = 0; i < n && !ok; i++)
            if (x_buf[i] == '\n') {
                l[k] = 0;
                k = 0;
                ok = l[len] == '\t' && !memcmp(l, name, len);
            } else if (k < size - 1)
                l[k++] = x_buf[i];
    if (fd >= 0)
        close(fd);
    return ok;
}

void list_f()
{
    char name[16], l[100], t[12], *p;
    struct stat st;
    int d, n = 0;
    title("Files");
    d = opendir(in_dir("files"));
    while (d >= 0 && readdir(d, name) && !l_skip && !l_gone) {
        if (name[0] == '.' || stat(a_file(name), &st) < 0 || (st.st_mode & 0170000) == S_IFDIR)
            continue;
        column(name, 16);
        long size = st.st_sizehi * 65536L + st.st_size;
        itoa((int)(size > 9999 ? size + 1023 >> 10 : size), t);
        if (size > 9999)
            strcat(t, "K");
        column(t, 8);
        if (about_file(name, l, 100) && (p = strchr(l, '\t')) != 0) {
            char *q = strchr(++p, '\t');
            if (q) {
                *q++ = 0;
                if (l_cols >= 64)
                    column(p, 15);
                cut(q, l_cols >= 64 ? 38 : 14);
                put(q);
            }
        }
        say("\n");
        n++;
    }
    if (d >= 0)
        close(d);
    if (!n)
        say("None yet.\n");
}

int which(char *name)
{
    say("Its name: ");
    name[0] = 0;
    if (line_of(name, 15, 0) <= 0)
        return 0;
    if (!good_name(name)) {
        say("No file can have that name here: 14 letters, digits, . - _\n");
        return 0;
    }
    return 1;
}

int text_file(int fd)                   // is it a text? (and back to its beginning)
{
    int n = read(fd, x_buf, 256), k, odd = 0;
    for (k = 0; k < n; k++)
        odd += x_buf[k] < ' ' && x_buf[k] != '\n' && x_buf[k] != 13 && x_buf[k] != 9;
    lseek(fd, 0L);
    return !odd;
}

void transfer(int fd, int up, int large)
{
    int ok;
    flush();
    if (l_net) {                        // (both ways without telnet's ideas of a line's end)
        option(251, 0);
        option(253, 0);
    }
    ok = up ? x_get(fd) : x_send(fd, large);
    if (l_net) {
        option(252, 0);
        option(254, 0);
    }
    flush();
    msleep(1000);
    while (byte(10) >= 0)
        ;
    say("\n");
    num(x_bytes);
    say(" bytes. ");
    say(ok ? "Done.\n" : x_why);
    if (!ok) {
        say("\n");
        x_bytes = -1;
    }
}

void files()
{
    char name[16], l[100];
    int c, fd;
    for (;;) {
        title("Files");
        item('L', "list\n");
        item('R', "read a text here\n");
        item('D', "get one, by XMODEM\n");
        if (g_up)
            item('U', "send one, by XMODEM\n");
        item('K', "delete one of yours\n");
        item('Q', "back\n\n? ");
        c = choice();
        if (c == 'q' || c == 13 || !c)
            return;
        if (c == 'l')
            list_f();
        else if (c == 'r' || c == 'd') {
            if (!which(name))
                continue;
            fd = open(a_file(name), O_RDONLY, 0);
            if (fd < 0)
                say("There is none of that name.\n");
            else if (c == 'd') {
                say("K: blocks of 1024 bytes, RETURN: of 128? ");
                c = choice();
                say("Now let your program receive ...\n");
                transfer(fd, 0, c == 'k');
                close(fd);
            } else if (!text_file(fd)) {
                close(fd);
                say("It is no text: get it with D.\n");
            } else {
                close(fd);
                clear();
                strcpy(l, "files/");
                strcat(l, name);
                show(l);
            }
        } else if (c == 'u' && g_up) {
            if (!which(name))
                continue;
            if (size_of(a_file(name)) >= 0) {
                say("There is one of that name.\n");
                hold();
                continue;
            }
            say("What is it? ");
            l[0] = 0;
            if (line_of(l, 60, 0) < 0)
                return;
            fd = open(a_file(name), O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd < 0) {
                say("It cannot be written here.\n");
                hold();
                continue;
            }
            say("Now let your program send ...\n");
            transfer(fd, 1, 0);
            if (close(fd) < 0 || x_bytes < 0)
                unlink(a_file(name));
            else {
                fd = open(in_dir("files.txt"), O_WRONLY | O_CREAT | O_APPEND, 0600);
                if (fd >= 0) {
                    strcpy(x_buf, name);
                    strcat(x_buf, "\t");
                    strcat(x_buf, g_u.name);
                    strcat(x_buf, "\t");
                    strcat(x_buf, l);
                    strcat(x_buf, "\n");
                    write(fd, x_buf, strlen(x_buf));
                    close(fd);
                }
                g_u.files++;
                keep_me(0);
            }
        } else if (c == 'k') {
            if (!which(name))
                continue;
            char *p = about_file(name, l, 100) ? strchr(l, '\t') : 0, *q = p ? strchr(p + 1, '\t') : 0;
            if (q)
                *q = 0;
            if (!(g_u.flags & U_SYSOP) && !(q && same(p + 1, g_u.name)))
                say("It is not yours.\n");
            else if (yes("Delete it?", 0))
                put(unlink(a_file(name)) < 0 ? "There is none of that name.\n" : "It is gone.\n");
        }
        hold();
        if (l_gone)
            return;
    }
}

// ---- games and other programs: on a terminal of their own, which bbsdoor carries to the line -----------------------
// A game may want 96 pages, and none lies over the program that starts it: so this program goes, bbsdoor comes in its place,
// starts the game, and starts this program again. What is to be known then waits in DIR/doorN.
struct Back { int uno; long end, began; int net, ansi, utf8, rows, cols, binary; };

char *back_file()
{
    char t[8];
    strcpy(t, "door0");
    t[4] = '0' + g_line;
    return in_dir(t);
}

void door(char *what)                   // "Name|/usr/bin/program its words"
{
#ifdef __LINCPC__
    struct Back b;
    char words[100];
    int fd;
    b.uno = g_uno;
    b.end = l_end;
    b.began = g_began;
    b.net = l_net; b.ansi = l_ansi; b.utf8 = l_utf8; b.rows = l_rows; b.cols = l_cols; b.binary = l_binary;
    strcpy(words, l_net ? "n0 " : "t0 ");
    words[1] += g_line;
    strcat(words, strchr(what, '|') + 1);
    fd = open(back_file(), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0 && write(fd, (char *)&b, sizeof b) == sizeof b && close(fd) == 0) {
        clear();
        flush();
        exec("/usr/bin/bbsdoor", words);
    }
    say("It could not be started.\n");
#else
    put(what);
    say("\n");
#endif
}

int back()                              // from a game: 1 the caller is who it was
{
    struct Back b;
    int fd = open(back_file(), O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, (char *)&b, sizeof b);
    if (fd >= 0)
        close(fd);
    unlink(back_file());
    if (n != sizeof b)
        return 0;
    g_uno = b.uno;
    l_end = b.end;
    g_began = b.began;
    l_net = b.net; l_ansi = b.ansi; l_utf8 = b.utf8; l_rows = b.rows; l_cols = b.cols; l_binary = b.binary;
    return user_get(g_uno, &g_u);
}

void doors()
{
    int c, k;
    for (;;) {
        title("Games");
        for (k = 0; k < g_doors; k++) {
            char *p = strchr(g_door[k], '|');
            *p = 0;
            item('1' + k, g_door[k]);
            *p = '|';
            say("\n");
        }
        if (!g_doors)
            say("None.\n");
        item('Q', "back\n\n? ");
        c = choice();
        if (c >= '1' && c < '1' + g_doors) {
            door(g_door[c - '1']);
            hold();
        } else if (c == 'q' || c == 13 || !c)
            return;
    }
}

// ---- who else is here --------------------------------------------------------------------------------------------
char *on_file(int k)                    // DIR/onK: who is on line K
{
    char t[6];
    strcpy(t, "on0");
    t[2] = '0' + k;
    return in_dir(t);
}

void said(const char *name, const char *text, int n)    // behind a file of ours
{
    int fd = open(in_dir(name), O_WRONLY | O_CREAT | O_APPEND, 0600);
    if (fd >= 0) {
        write(fd, text, n);
        close(fd);
    }
}

int others(int tell)                    // who is on the other lines: how many
{
    char t[20];
    int k, fd, n, c = 0;
    for (k = 0; k < 4; k++) {
        if (k == g_line && !tell)
            continue;
        fd = open(on_file(k), O_RDONLY, 0);
        if (fd < 0)
            continue;
        n = read(fd, t, 16);
        close(fd);
        t[n > 0 ? n : 0] = 0;
        c += k != g_line;
        if (tell) {
            say("  ");
            column(t, 16);
            if (k) {
                say("line ");
                num(k);
            } else
                say("at the Amstrad itself");
            say(k == g_line ? ": you\n" : "\n");
        }
    }
    return c;
}

void callers()
{
    title("Who is here");
    others(1);
    say("\nThe last calls:\n\n");
    show("callers");
}

void talk()                             // what each writes goes into a file, and each shows what is new in it
{
    char l[90], t[110];
    int fd, n, c, k;
    title("Talk");
    if (!others(0)) {
        say("Nobody else is here now.\n");
        hold();
        return;
    }
    others(1);
    say("\nWrite a line, RETURN sends it. /q goes back.\n\n");
    fd = open(in_dir("talk"), O_RDONLY | O_CREAT, 0600);
    g_talk = (int)size_of(in_dir("talk"));
    if (g_talk > 20000) {
        close(fd);
        unlink(in_dir("talk"));
        fd = open(in_dir("talk"), O_RDONLY | O_CREAT, 0600);
        g_talk = 0;
    }
    strcpy(t, "* ");
    strcat(t, g_u.name);
    strcat(t, " comes\n");
    said("talk", t, strlen(t));
    n = 0;
    l[0] = 0;
    for (k = 0; !l_gone && k < 6000;) { // (ten minutes without a key)
        lseek(fd, (long)g_talk);
        c = read(fd, t, 100);
        if (c > 0) {
            t[c] = 0;
            char *q = strchr(t, '\n');
            if (!q)
                q = t + c - 1;
            q[1] = 0;
            g_talk += strlen(t);
            raw(13);
            for (c = wide(l) + 2; c; c--)
                raw(' ');
            raw(13);
            l_row = 0;
            put(t);
            say("> ");
            put(l);
            flush();
            continue;
        }
        flush();
        c = byte(10);
        if (c < 0) {
            k++;
            continue;
        }
        k = 0;
        if (c == 127 || c == 8) {
            if (n) {
                do
                    n--;
                while (n && (l[n] & 0xC0) == 0x80);
                l[n] = 0;
                raw(8); raw(' '); raw(8);
            }
        } else if (c == 13) {
            if (!strcmp(l, "/q"))
                break;
            if (n) {
                strcpy(t, g_u.name);
                strcat(t, ": ");
                strcat(t, l);
                strcat(t, "\n");
                said("talk", t, strlen(t));
                raw(13);
                for (c = wide(l) + 2; c; c--)
                    raw(' ');
                raw(13);
            }
            n = 0;
            l[0] = 0;
        } else if (c >= 32 && n < 76 && (c < 128 || l_utf8)) {
            l[n++] = c;
            l[n] = 0;
            raw(c);
        }
    }
    close(fd);
    strcpy(t, "* ");
    strcat(t, g_u.name);
    strcat(t, " goes\n");
    said("talk", t, strlen(t));
}

// ---- the user ----------------------------------------------------------------------------------------------------
int password(struct User *u)            // a new one, twice: 0 there is none
{
    char a[32], b[32], h[12];
    for (int k = 0; k < 3; k++) {
        say("A password, 6 letters or more: ");
        if (line_of(a, 32, 1) < 0)
            return 0;
        if (strlen(a) < 6)
            continue;
        say("Once more: ");
        if (line_of(b, 32, 1) < 0)
            return 0;
        if (strcmp(a, b)) {
            say("They are not the same.\n");
            continue;
        }
        unsigned long s = (unsigned long)jiffies() * 69069 + (unsigned long)getpid() * 977 + g_began;
        u->salt[0] = s;
        u->salt[1] = s >> 8;
        u->salt[2] = s >> 16;
        u->salt[3] = s >> 24;
        memcpy(h, u->salt, 4);
        memcpy(h + 4, "LinC", 4);
        pw_hash((unsigned char *)h, a);
        memcpy(u->hash, h, 8);
        memset(a, 0, 32);
        memset(b, 0, 32);
        return 1;
    }
    return 0;
}

int is_it(struct User *u, const char *pass)
{
    char h[12];
    memcpy(h, u->salt, 4);
    memcpy(h + 4, "LinC", 4);
    pw_hash((unsigned char *)h, pass);
    return !memcmp(h, u->hash, 8);
}

void letters()                          // how the other side's letters are
{
    int was = l_utf8;
    l_utf8 = 1;
    say("\nDo you see three Greek letters here: αβγ");
    l_utf8 = yes("?", was);
    g_u.flags = (g_u.flags & ~(U_UTF8 | U_ANSI)) | U_KEEP | (l_utf8 ? U_UTF8 : 0) | (l_ansi ? U_ANSI : 0);
}

int stranger(char *name)                // somebody new: 1 they are in
{
    struct User u;
    say("\nYou are new here. Welcome!\n");
    for (;;) {
        say("The name that the others shall see: ");
        name[0] = 0;
        if (line_of(name, NAME, 0) <= 0)
            return 0;
        if (strlen(name) < 2 || !good_name(name) || same(name, "new") || same(name, "all"))
            say("2 to 14 letters or digits.\n");
        else if (user_find(name, &u) >= 0)
            say("That one is taken.\n");
        else
            break;
    }
    memset((char *)&g_u, 0, sizeof g_u);
    strcpy(g_u.name, name);
    if (!password(&g_u))
        return 0;
    g_u.rows = 24;
    letters();
    for (int b = 1; b < g_boards; b++)  // (the last ten of each are new to them)
        if (first(b)) {
            while (next_m())
                ;
            g_u.seen[b] = g_m.no > 10 ? g_m.no - 10 : 0;
        }
    g_uno = user_keep(-1, &g_u);
    if (g_uno == 0 && !g_line) {        // the first of all, at the machine itself: its keeper
        g_u.flags |= U_SYSOP;
        user_keep(0, &g_u);
        say("\nYou are the keeper of this BBS: X in the menu.\n");
    }
    if (g_uno < 0)
        say("It could not be kept: the disk is full.\n");
    return g_uno >= 0;
}

int enter()                             // who is it? 1 they are in
{
    char name[16], pass[32];
    for (int k = 0; k < 4 && !l_gone; k++) {
        say(g_new ? "\nYour name here (NEW: you have none yet): " : "\nYour name here: ");
        name[0] = 0;
        if (line_of(name, NAME, 0) < 0)
            return 0;
        if (!name[0])
            continue;
        if (g_new && same(name, "new"))
            return stranger(name);
        g_uno = user_find(name, &g_u);
        say("Password: ");
        if (line_of(pass, 32, 1) < 0)
            return 0;
        if (g_uno >= 0 && is_it(&g_u, pass)) {
            memset(pass, 0, 32);
            if (g_u.flags & U_OUT) {
                say("The keeper of this BBS does not let you in.\n");
                return 0;
            }
            l_utf8 = (g_u.flags & U_UTF8) != 0;
            l_rows = g_u.rows;
            return 1;
        }
        msleep(2000);
        say("That is not right.\n");
    }
    return 0;
}

void own()                              // settings of one's own
{
    char t[6];
    int c;
    for (;;) {
        title(g_u.name);
        say("  ");
        num(g_u.calls);
        say(" calls, ");
        num(g_u.posts);
        say(" messages, ");
        num(g_u.files);
        say(" files\n\n");
        item('P', "another password\n");
        item('L', l_utf8 ? "letters: Greek too\n" : "letters: ASCII, Greek as Latin\n");
        item('R', "lines of your screen: ");
        num(l_rows);
        say("\n");
        item('Q', "back\n\n? ");
        c = choice();
        if (c == 'p') {
            if (password(&g_u)) {
                keep_me(1);
                say("It is the new one from now on.\n");
            }
        } else if (c == 'l')
            letters();
        else if (c == 'r') {
            say("How many (10 to 60)? ");
            t[0] = 0;
            line_of(t, 4, 0);
            c = atoi(t);
            if (c >= 10 && c <= 60)
                g_u.rows = l_rows = c;
        } else if (c == 'q' || c == 13 || !c)
            return;
        keep_me(0);
    }
}

// ---- the keeper --------------------------------------------------------------------------------------------------
void keeper()
{
    struct User u;
    char name[16];
    int c, k, fd;
    for (;;) {
        title("The keeper's");
        item('U', "the users\n");
        item('B', "bar one, or let one in again\n");
        item('S', "make one a keeper, or not any more\n");
        item('P', "a new password for one\n");
        item('N', "write the news\n");
        item('Q', "back\n\n? ");
        c = choice();
        if (c == 'q' || c == 13 || !c)
            return;
        if (c == 'u') {
            title("Users");
            fd = open(in_dir("users"), O_RDONLY, 0);
            while (fd >= 0 && !l_skip && !l_gone && read(fd, (char *)&u, sizeof u) == sizeof u) {
                column(u.name, 16);
                num(u.calls);
                say(" calls, ");
                num(u.posts);
                say(" messages, last ");
                day(u.date, u.time);
                say(u.flags & U_SYSOP ? "  keeper" : u.flags & U_OUT ? "  barred" : "");
                say("\n");
            }
            if (fd >= 0)
                close(fd);
        } else if (c == 'b' || c == 's' || c == 'p') {
            say("Who? ");
            name[0] = 0;
            if (line_of(name, NAME, 0) <= 0)
                continue;
            k = user_find(name, &u);
            if (k < 0)
                say("Nobody has that name.\n");
            else if (k == g_uno && c != 'p')
                say("Not you yourself.\n");
            else {
                if (c == 'p') {
                    if (!password(&u))
                        continue;
                } else
                    u.flags ^= c == 'b' ? U_OUT : U_SYSOP;
                user_keep(k, &u);
                say(c == 'p' ? "It is changed.\n" : u.flags & (c == 'b' ? U_OUT : U_SYSOP) ? "From now on.\n" : "Not any more.\n");
            }
        } else if (c == 'n') {
            g_text[0] = 0;
            if (editor(0)) {
                fd = open(in_dir("news.txt"), O_WRONLY | O_CREAT | O_TRUNC, 0600);
                if (fd >= 0) {
                    write(fd, g_text, strlen(g_text));
                    close(fd);
                }
                say("They are there.\n");
            }
        }
        hold();
        if (l_gone)
            return;
    }
}

// ---- a call ------------------------------------------------------------------------------------------------------
void note()                             // DIR/callers: the last twenty
{
    char l[60];
    u16 t, d;
    int n, fd = open(in_dir("callers"), O_RDONLY, 0), k = 0, i, cut = 0;
    n = fd < 0 ? 0 : read(fd, x_buf, 960);
    if (fd >= 0)
        close(fd);
    if (n < 0)
        n = 0;
    now(&t, &d);
    l[0] = '0' + (d & 31) / 10; l[1] = '0' + (d & 31) % 10; l[2] = '.';
    l[3] = '0' + (d >> 5 & 15) / 10; l[4] = '0' + (d >> 5 & 15) % 10; l[5] = '.'; l[6] = ' ';
    l[7] = '0' + (t >> 11 & 31) / 10; l[8] = '0' + (t >> 11 & 31) % 10; l[9] = ':';
    l[10] = '0' + (t >> 5 & 63) / 10; l[11] = '0' + (t >> 5 & 63) % 10; l[12] = ' '; l[13] = ' '; l[14] = 0;
    strcat(l, g_u.name);
    strcat(l, "\n");
    for (i = 0; i < n; i++)
        k += x_buf[i] == '\n';
    for (i = 0; k >= 20 && i < n; i++)
        if (x_buf[i] == '\n') {
            k--;
            cut = i + 1;
        }
    memcpy(x_buf + n, l, strlen(l));
    fd = open(in_dir("callers"), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        write(fd, x_buf + cut, n + strlen(l) - cut);
        close(fd);
    }
}

void menu()
{
    int c;
    long m;
    while (!l_gone) {
        title(g_name);
        item('M', "messages, the boards\n");
        item('P', "private mail");
        news_of(fresh(0), " new");
        item('F', "files\n");
        if (g_doors)
            item('G', "games\n");
        item('N', "news\n");
        item('W', "who is here\n");
        item('T', "talk");
        say(others(0) ? ": somebody is here\n" : "\n");
        item('S', "settings of your own\n");
        if (g_u.flags & U_SYSOP)
            item('X', "the keeper's\n");
        item('Q', "goodbye\n\n");
        if (l_end) {
            m = (l_end - jiffies()) / 3000;
            num(m > 0 ? m : 0);
            say(" minutes left. ");
        }
        say("? ");
        c = choice();
        if (c == 'm')
            boards();
        else if (c == 'p')
            board(0);
        else if (c == 'f')
            files();
        else if (c == 'g' && g_doors)
            doors();
        else if (c == 'n') {
            title("News");
            if (!show("news.txt"))
                say("None.\n");
            hold();
        } else if (c == 'w') {
            callers();
            hold();
        } else if (c == 't')
            talk();
        else if (c == 's')
            own();
        else if (c == 'x' && g_u.flags & U_SYSOP)
            keeper();
        else if (c == 'q') {
            if (yes("Do you want to go?", 1))
                return;
        }
    }
}

void stay();

void call()                             // one, from its beginning to its end
{
    int fd;
    if (l_net) {
        l_out[l_on++] = 255; l_out[l_on++] = 251; l_out[l_on++] = 1;    // we echo, and there are no lines
        l_out[l_on++] = 255; l_out[l_on++] = 251; l_out[l_on++] = 3;
    }
    l_ansi = answers();
    title(g_name);
    show("welcome.txt");
    if (!enter() || l_gone) {
        flush();
        return;
    }
    if (g_line && g_minutes)
        l_end = g_began + g_minutes * 3000L;
    g_u.calls++;
    say("\nHello ");
    put(g_u.name);
    say(", this is call ");
    num(g_u.calls);
    if (g_u.calls > 1) {
        say(". The last one: ");
        day(g_u.date, g_u.time);
    }
    say(".\n\n");
    now(&g_u.time, &g_u.date);
    keep_me(0);
    fd = open(on_file(g_line), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    write(fd, g_u.name, strlen(g_u.name));
    close(fd);
    note();
    if (show("news.txt"))
        hold();
    stay();
}

void stay()                             // until the caller goes
{
    menu();
    keep_me(0);
    unlink(on_file(g_line));
    say("\nUntil next time, ");
    put(g_u.name);
    say("!\n");
    flush();
}

// ---- starting ----------------------------------------------------------------------------------------------------
int main(int argc, char **argv)
{
    int n;
    settings();
    g_began = jiffies();
#ifdef __LINCPC__
    if (argc > 2 && !strcmp(argv[1], "-b")) {   // bbsdoor: the game is over
        g_line = atoi(argv[2]);
        if (!back())
            return 1;
        if (l_net) {
            socktimeout(0, 500);
            ioctl(0, SIOCSWTIMEO, 62);
        } else
            ttymode(0, 1 << TL_NDELAY);
        hold();
        doors();
        stay();
        if (!l_net)
            ttymode(0, COOKED);
        return 0;
    }
#endif
    if (argc > 2 && !strcmp(argv[1], "-l")) {
        l_net = 1;
        g_line = atoi(argv[2]);
        socktimeout(0, 500);
#ifdef __LINCPC__
        ioctl(0, SIOCSWTIMEO, 62);
#endif
        call();
        return 0;
    }
    if (argc > 1) {
        puts("usage: bbs   (man bbs; the service is bbsd)");
        return 2;
    }
#ifdef __LINCPC__
    char t[64];
    n = ioctl(0, TIOCGTTY, 0);
    if (n >= 0 && sysinfo(SI_TERM, n, t) >= 0 && t[1] && t[2])
        l_cols = t[1] & 255;
    become();
#endif
    n = open(in_dir("users"), O_RDONLY | O_CREAT, 0600);
    if (n < 0) {
        printf("bbs: %s cannot be written by you: sudo bbs\n", g_dir);
        return 1;
    }
    close(n);
    ttymode(0, 1 << TL_NDELAY);
    call();
    ttymode(0, COOKED);
    return 0;
}
