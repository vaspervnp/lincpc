// ask.cpp - ask: a question to a model on the PC, or to Claude, by way of LinCPC Bridge (plan item 256)
//
//      ask QUESTION...                 the answer, and back to the shell
//      ask                             a conversation: a line each, an empty one ends it
//      COMMAND | ask QUESTION...       what the command says goes along: dmesg | ask what went wrong
//      -f FILE                         a file's text goes along
//      -m N                            model N of the list; -l shows the list
//      -b                              about SuperBASIC: it is told the words that ours has
//
//      on the PC:   tools/lcc.py sdk/bridge/ask.cpp -o ASK --pages 24
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <http.h>
#define U_BUF 512
#include "../desk/util.h"
#include "brask.h"
#include "asker.h"

enum { LONG = 400 };
char g_q[LONG + 2], g_in[24];
int g_wide = 80, g_tty, g_col, g_code;
char g_word[130];                       // the word that is coming
int g_wn, g_wc;                         // its bytes, its letters

void flush_word(int c)                  // the word, and the blank or the end of the line behind it
{
    if (g_wn) {
        if (g_tty && !g_code && g_col && g_col + g_wc >= g_wide) {
            write(1, "\n", 1);
            g_col = 0;
        }
        write(1, g_word, g_wn);
        g_col += g_wc;
    }
    g_wn = g_wc = 0;
    if (c == '\n') {
        write(1, "\n", 1);
        g_col = 0;
    } else if (c && (g_code || !g_tty || (g_col && g_col < g_wide - 1))) {
        write(1, " ", 1);
        g_col++;
    }
}

int say(const char *file)               // the question g_q: its answer, broken between words
{
    int c, shown = 0;
    if (ak_say(g_q, file) != 200) {
        printf("ask: %s\n", ak_why);
        return 1;
    }
    while ((c = ak_next()) >= 0) {
        if (c == 1 && g_tty && !shown) {
            write(1, ".", 1);           // (it thinks)
            g_col = 1;
        }
        if (c < 5 && c != 3 && c != 4)
            continue;
        if (!shown && g_col && c > 4) {
            write(1, "\r\033[K", 4);
            g_col = 0;
        }
        shown = 1;
        if (c == 3 || c == 4) {         // (a program stands by itself)
            flush_word(g_col || g_wn ? '\n' : 0);
            g_code = c == 3;
        } else if (c == ' ' || c == '\n')
            flush_word(c);
        else {
            g_word[g_wn++] = c;
            g_wc += (c & 0xC0) != 0x80;
            if (g_wn > 120)
                flush_word(0);
        }
    }
    flush_word(g_col || g_wn ? '\n' : 0);
    g_code = 0;
    if (ak_why[0])
        printf("ask: %s\n", ak_why);
    return ak_why[0] != 0;
}

void ak_line(int k, char *t) { printf("%d  %s\n", k, t); }

int main(int argc, char **argv)
{
    char t[64], *file = 0;
    int i, n, m = 0, about = 0, r, fd;
    g_tty = isatty(1);
    n = ioctl(1, TIOCGTTY, 0);
    if (n >= 0 && sysinfo(SI_TERM, n, t) >= 0 && (t[1] & 255) >= 20)
        g_wide = t[1] & 255;
    for (i = 1; i < argc && argv[i][0] == '-'; i++)
        if (!strcmp(argv[i], "-l")) {
            r = ak_models();
            if (r < 0)
                printf("ask: %s\n", ak_why);
            return r < 0;
        } else if (!strcmp(argv[i], "-b"))
            about = 1;
        else if (!strcmp(argv[i], "-m") && i + 1 < argc)
            m = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-f") && i + 1 < argc)
            file = argv[++i];
        else {
            puts("usage: ask [-m N] [-b] [-f FILE] [QUESTION...]    ask -l: which models there are");
            return 2;
        }
    for (; i < argc; i++)
        if (strlen(g_q) + strlen(argv[i]) < LONG) {
            if (g_q[0])
                strcat(g_q, " ");
            strcat(g_q, argv[i]);
        }
    if (!isatty(0) && g_q[0] && !file) {        // (the other end of a pipe: into a file, whose length is known)
        strcpy(g_in, "/tmp/.ask");
        u_num(g_in, getpid());
        fd = open(g_in, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        for (r = 0; fd >= 0 && r < AK_MOST && (n = read(0, ak_buf, 256)) > 0; r += n)
            write(fd, ak_buf, n);
        if (fd >= 0)
            close(fd);
        file = r ? g_in : 0;
    }
    if (ak_new(m, about) != 200) {
        printf("ask: %s\n", ak_why);
        r = 1;
    } else if (g_q[0])
        r = say(file);
    else {
        printf("%s, %s. An empty line ends it.\n", ak_who, ak_model);
        for (;;) {
            write(1, "> ", 2);
            if (getline(g_q, LONG) <= 0)
                break;
            say(file);
            file = 0;
        }
        r = 0;
    }
    if (g_in[0])
        unlink(g_in);
    return r;
}
