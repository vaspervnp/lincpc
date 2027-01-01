// telnet.cpp - telnet: a call to a BBS, or to any machine that answers to telnet (plan item 259)
//
//      telnet HOST [PORT]      port 23; HOST:PORT too
//      telnet                  asks where to; the last nine calls have a number (~/.telnet)
//      -c, -u                  its letters are those of old PCs (CP437), or UTF-8; else it is seen from what comes
//      -w                      waits for a key at the end (the start menu's Terminal window)
//
//      CTRL+] and then         Q ends, R receives a file by XMODEM, S sends one, E shows what one types oneself or does not
//
//      on the PC:   tools/lcc.py sdk/bbs/telnet.cpp -o TELNET --pages 24
//
// Our terminal knows most of what a BBS sends to a terminal of ANSI's; what it does not is left out here: colours (a
// coloured ground is inverse), and the frames and shades of CP437, which become - | + #.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#define U_BUF 512
#include "../desk/util.h"

enum { IAC = 255, DONT, DO = 253, WONT = 252, WILL = 251, SB = 250, SE = 240 };
int g_s = -1;                           // the line
int l_gone;
char g_in[256], g_out[256], g_scr[256];
int g_ix, g_n, g_on, g_sn;
int g_st, g_verb, g_sb;                 // where we are in an IAC; what an SB is about
int g_bin, g_echo = 1, g_page;          // both sides send bytes as they are; who we call echoes; 1 CP437, 2 UTF-8, 0 as it comes
int g_w = 80, g_h = 24;
int g_esc, g_par[8], g_np;              // a sequence of ANSI's that is coming
char g_u[4];                            // a letter of UTF-8 that is coming
int g_un, g_need;
char g_to[80], g_list[500], g_file[80];

void flush()                            // to the line
{
    if (g_on && write(g_s, g_out, g_on) != g_on)
        l_gone = 1;
    g_on = 0;
}

void plain(int c)
{
    if (g_on == 256)
        flush();
    g_out[g_on++] = c;
}

void raw(int c)
{
    plain(c);
    if ((c & 255) == IAC)
        plain(c);
}

void option(int verb, int what)
{
    plain(IAC);
    plain(verb);
    plain(what);
}

int come(int ticks)                     // a byte of the line: -1 none in that time, -2 it has ended
{
    if (g_ix < g_n)
        return g_in[g_ix++] & 255;
    if (l_gone)
        return -2;
    g_ix = 0;
    socktimeout(g_s, ticks > 0 ? ticks : 1);
    g_n = read(g_s, g_in, 256);
    if (g_n > 0)
        return g_in[g_ix++] & 255;
    if (g_n == 0 || errno != ETIMEDOUT)
        l_gone = 1;
    g_n = 0;
    return l_gone ? -2 : -1;
}

void wanted(int verb, int what)         // what the other side does or wants
{
    if (verb == WILL) {
        if (what == 1)
            g_echo = 1;
        option(what == 0 || what == 1 || what == 3 ? DO : DONT, what);
    } else if (verb == WONT) {
        if (what == 1)
            g_echo = 0;
    } else if (verb == DO) {
        if (what == 0)
            g_bin = 1;
        option(what == 0 || what == 3 || what == 24 || what == 31 ? WILL : WONT, what);
        if (what == 31) {               // how large our screen is
            plain(IAC); plain(SB); plain(31);
            plain(0); plain(g_w); plain(0); plain(g_h);
            plain(IAC); plain(SE);
        }
    } else if (what == 0) {
        g_bin = 0;
        option(WONT, 0);
    }
    flush();
}

int byte(int ticks)                     // the same as come, telnet's own taken out
{
    int c;
    for (;;) {
        c = come(ticks);
        if (c < 0)
            return c;
        if (!g_st) {
            if (c != IAC)
                return c;
            g_st = 1;
        } else if (g_st == 1) {
            g_st = 0;
            if (c == IAC)
                return c;
            if (c == SB)
                g_st = 3;
            else if (c > SB) {
                g_verb = c;
                g_st = 2;
            }
        } else if (g_st == 2) {
            g_st = 0;
            wanted(g_verb, c);
        } else if (g_st == 3) {
            g_sb = c;
            g_st = 4;
        } else if (g_st == 4) {
            if (c == IAC)
                g_st = 5;
        } else {
            g_st = c == SE ? 0 : 4;
            if (c == SE && g_sb == 24) {        // what kind of terminal
                plain(IAC); plain(SB); plain(24); plain(0);
                plain('A'); plain('N'); plain('S'); plain('I');
                plain(IAC); plain(SE);
                flush();
            }
        }
    }
}

int some(char *to, int n, int ticks)    // n bytes of a file, or as many as come: how many
{
    int k = 0, c, m;
    while (k < n) {
        if (!g_st && g_ix < g_n) {
            m = g_n - g_ix;
            if (m > n - k)
                m = n - k;
            char *p = (char *)memchr(g_in + g_ix, IAC, m);
            if (p)
                m = p - (g_in + g_ix);
            if (m) {
                memcpy(to + k, g_in + g_ix, m);
                k += m;
                g_ix += m;
                continue;
            }
        }
        c = byte(ticks);
        if (c < 0)
            break;
        to[k++] = c;
    }
    return k;
}

void raws(const char *s, int n)
{
    for (; n; n--)
        raw(*s++);
}

#include "xmodem.h"

// ---- what comes, on our screen -----------------------------------------------------------------------------------
void seen()
{
    if (g_sn)
        write(1, g_scr, g_sn);
    g_sn = 0;
}

void out(int c)
{
    if (g_sn == 256)
        seen();
    g_scr[g_sn++] = c;
}

// 128 to 255 of CP437, as near as ASCII comes
const char *g_437 = "CueaaaaceeeiiiAAEaAooouuyOUcLYPfaiounNao?--24!<>:%#|++++++|+++++++++-++++++++-+++++++++++++#####aBGpSsutFOWd8fen=+><()/~o..Vn2# ";

void old(int c)                         // a byte of CP437
{
    out(g_437[c - 128]);
}

void ansi(int c)                        // the letter that ends ESC [ ...
{
    char t[8];
    int k, inv = 0, off = !g_np;
    if (c == 'm') {
        for (k = 0; k < g_np; k++) {
            if (g_par[k] == 0)
                off = 1;
            if (g_par[k] == 7 || (g_par[k] > 40 && g_par[k] < 48))
                inv = 1;
            if (g_par[k] == 27 || g_par[k] == 40)
                off = 1;
        }
        if (!off && !inv)
            return;
        g_np = inv;
        g_par[0] = 7;
    } else if (c == 'n') {              // where the cursor is (it is asked for how large the screen is, or whether we know this)
        if (g_np == 1 && g_par[0] == 6) {
            raw(27); raw('[');
            itoa(g_h, t);
            for (k = 0; t[k]; k++)
                raw(t[k]);
            raw(';');
            itoa(g_w, t);
            for (k = 0; t[k]; k++)
                raw(t[k]);
            raw('R');
            flush();
        }
        return;
    } else if (!strchr("HfJKABCDsu", c))
        return;
    out(27);
    out('[');
    for (k = 0; k < g_np && k < 2; k++) {
        if (k)
            out(';');
        itoa(g_par[k] > 250 ? 250 : g_par[k], t);
        for (char *p = t; *p; p++)
            out(*p);
    }
    out(c);
}

void screen(int c)                      // a byte of what comes
{
    int k;
    if (g_esc == 2) {
        if (c >= '0' && c <= '9') {
            if (!g_np)
                g_np = 1;
            if (g_np <= 8 && g_par[g_np - 1] < 3000)
                g_par[g_np - 1] = g_par[g_np - 1] * 10 + c - '0';
        } else if (c == ';') {
            if (!g_np)
                g_np = 1;
            if (g_np < 8)
                g_np++;
        } else if (c == '?' || c == '=' || c == '>' || c == '!')
            g_esc = 3;
        else {
            g_esc = 0;
            ansi(c);
        }
        return;
    }
    if (g_esc == 3) {                   // (ours are not those)
        if (c >= '@')
            g_esc = 0;
        return;
    }
    if (g_esc == 1) {
        g_esc = c == '[' ? 2 : 0;
        memset((char *)g_par, 0, sizeof g_par);
        g_np = 0;
        return;
    }
    if (g_need) {                       // in a letter of UTF-8
        if ((c & 0xC0) == 0x80) {
            g_u[g_un++] = c;
            if (g_un == g_need) {
                for (k = 0; k < g_un; k++)
                    out(g_u[k]);
                g_need = 0;
            }
            return;
        }
        for (k = 0; k < g_un; k++)      // (it was none)
            old(g_u[k] & 255);
        g_need = 0;
    }
    if (c == 27)
        g_esc = 1;
    else if (c >= 128) {
        // (not told, C4 to CD begin no letter: a corner of an old frame behind its line, C4 BF, is one of UTF-8 too, but
        // none that this machine could show)
        if (g_page != 1 && c >= 0xC2 && c < 0xF0 && (g_page == 2 || c < 0xC4 || c > 0xCD)) {
            g_u[0] = c;
            g_un = 1;
            g_need = c < 0xE0 ? 2 : 3;
        } else if (g_page != 2)
            old(c);
    } else if (c >= 32 || c == 13 || c == 10 || c == 8 || c == 9)
        out(c);
    // (a bell, and what else there is: nothing)
}

// ---- CTRL+] ------------------------------------------------------------------------------------------------------
void text(const char *s) { write(1, s, strlen(s)); }

int answer(const char *what)            // g_file: a line of the user's
{
    text(what);
    ttymode(0, COOKED);
    int n = getline(g_file, 78);
    ttymode(0, 1 << TL_NDELAY);
    return n > 0;
}

void carry(int up)                      // a file goes, or comes
{
    char t[12];
    int fd, ok;
    if (!answer(up ? "\r\nWhich file goes? " : "\r\nIts name here: "))
        return;
    fd = up ? open(g_file, O_RDONLY, 0) : open(g_file, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        strerror_r(errno, x_buf, 60);
        text(x_buf);
        text("\r\n");
        return;
    }
    text(up ? "It goes ...\r\n" : "It comes ...\r\n");
    ok = up ? x_send(fd, 0) : x_get(fd);
    if (close(fd) < 0)
        ok = 0;
    int k = 11;
    t[k] = 0;
    do
        t[--k] = '0' + (int)(x_bytes % 10);
    while (x_bytes /= 10);
    text(t + k);
    text(" bytes. ");
    text(ok ? "Done.\r\n" : x_why);
    if (!ok) {
        text("\r\n");
        if (!up)
            unlink(g_file);
    }
}

int ours()                              // 1: that is the end
{
    char k[2];
    text("\r\n[Q end, R receive a file, S send one, E echo, another key: go on] ");
    while (read(0, k, 1) <= 0)
        msleep(40);
    k[0] |= 32;
    text("\r\n");
    if (k[0] == 'q')
        return 1;
    if (k[0] == 'e')
        g_echo = !g_echo;
    else if (k[0] == 'r' || k[0] == 's')
        carry(k[0] == 's');
    return 0;
}

int talk()                              // until one of the two ends it: 1 from here
{
    char k[32];
    int c, n, i;
    for (;;) {
        for (n = 0; n < 400 && (c = byte(0)) >= 0; n++) {
            screen(c);
            if (g_ix == g_n)
                break;
        }
        seen();
        if (c == -2)
            return 0;
        i = n;
        n = read(0, k, 31);
        for (c = 0; c < n; c++) {
            if (k[c] == 29) {
                flush();
                if (ours())
                    return 1;
                continue;
            }
            if (k[c] == 13) {
                raw(13);
                raw(g_bin ? 0 : 10);
                if (!g_echo) {
                    out(13);
                    out(10);
                }
                if (g_bin)
                    g_on--;             // (as it is: no more than the CR)
                continue;
            }
            raw(k[c] == 127 ? 8 : k[c]);
            if (!g_echo)
                out(k[c]);
        }
        flush();
        seen();
        if (n <= 0 && !i)
            msleep(20);
    }
}

// ---- where to ----------------------------------------------------------------------------------------------------
void listed()                           // ~/.telnet into g_list
{
    int fd, n;
    u_home(g_file);
    strcat(g_file, strcmp(g_file, "/") ? "/.telnet" : ".telnet");
    fd = open(g_file, O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, g_list, 499);
    if (fd >= 0)
        close(fd);
    g_list[n > 0 ? n : 0] = 0;
}

void remember()                         // g_to is its first line from now on, and there are nine at most
{
    int fd, n = strlen(g_to), k = 1, at = 0, end;
    listed();
    fd = open(g_file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return;
    write(fd, g_to, n);
    write(fd, "\n", 1);
    while (g_list[at] && k < 9) {
        for (end = at; g_list[end] && g_list[end] != '\n'; end++)
            ;
        if (end - at != n || memcmp(g_list + at, g_to, n)) {
            write(fd, g_list + at, end - at);
            write(fd, "\n", 1);
            k++;
        }
        at = g_list[end] ? end + 1 : end;
    }
    close(fd);
}

int ask()                               // g_to: 0 nowhere
{
    int k = 1, at, n;
    listed();
    for (at = 0; g_list[at]; k++) {
        printf("%d  ", k);
        for (n = at; g_list[n] && g_list[n] != '\n'; n++)
            ;
        write(1, g_list + at, n - at);
        puts("");
        at = g_list[n] ? n + 1 : n;
    }
    printf(k > 1 ? "Where to (a number, or HOST [PORT])? " : "Where to (HOST [PORT])? ");
    if (getline(g_to, 78) <= 0)
        return 0;
    if (g_to[0] >= '1' && g_to[0] <= '9' && !g_to[1]) {
        for (at = 0, k = g_to[0] - '1'; k && g_list[at]; at++)
            if (g_list[at] == '\n')
                k--;
        for (n = 0; g_list[at] && g_list[at] != '\n'; n++)
            g_to[n] = g_list[at++];
        g_to[n] = 0;
    }
    return g_to[0] != 0;
}

int call()                              // 0, or it is said why not
{
    char host[80], addr[4], *p, *q;
    int port = 23, n;
    strcpy(host, g_to);
    for (p = host; *p && *p != ' ' && *p != ':'; p++)
        ;
    if (*p) {
        *p++ = 0;
        port = atoi(p);
    }
    for (q = host; (*q >= '0' && *q <= '9') || *q == '.'; q++)
        ;
    if (*q)
        n = resolve(host, addr);
    else
        for (q = host, n = 0; n < 4; n++) {
            addr[n] = atoi(q);
            while (*q && *q++ != '.')
                ;
        }
    if (n < 0) {
        printf("telnet: nobody knows %s\n", host);
        return 1;
    }
    g_s = socket(SOCK_STREAM);
    if (g_s >= 0)
        socktimeout(g_s, 1000);
    if (g_s < 0 || connect(g_s, addr, port) < 0) {
        printf("telnet: %s does not answer on port %d\n", host, port);
        if (g_s >= 0)
            close(g_s);
        return 1;
    }
    ioctl(g_s, SIOCSWTIMEO, 62);
    printf("%s answers. CTRL+] and Q ends the call.\n", host);
    return 0;
}

int main(int argc, char **argv)
{
    char t[64];
    int i, r, wait = 0;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-c"))
            g_page = 1;
        else if (!strcmp(argv[i], "-u"))
            g_page = 2;
        else if (!strcmp(argv[i], "-w"))
            wait = 1;
        else if (argv[i][0] == '-' || strlen(argv[i]) + strlen(g_to) > 76) {
            puts("usage: telnet [-c | -u] [HOST [PORT]]   (man telnet)");
            return 2;
        } else {
            if (g_to[0])
                strcat(g_to, " ");
            strcat(g_to, argv[i]);
        }
    i = ioctl(0, TIOCGTTY, 0);
    if (i >= 0 && sysinfo(SI_TERM, i, t) >= 0 && t[1] && t[2]) {
        g_w = t[1] & 255;
        g_h = t[2] & 255;
    }
    if (!g_to[0] && !ask())
        return 1;
    r = call();
    if (!r) {
        remember();
        ttymode(0, 1 << TL_NDELAY);
        r = talk();
        close(g_s);
        ttymode(0, COOKED);
        write(1, "\033[m\n", 4);
        puts(r ? "Ended from here." : "The other side has ended it.");
        r = 0;
    }
    if (wait) {
        printf("RETURN closes this window.");
        getline(t, 60);
    }
    return r;
}
