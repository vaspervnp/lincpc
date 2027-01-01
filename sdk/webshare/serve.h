// serve.h - a small web server for one browser at a time: what webshare (plan item 229) and webscreen (item 235) share
//
// Clients that have come wait here, the head of a request is read a line at a time, an answer goes out in pieces, and
// whoever asks has to know a code of six letters: from a cookie, or as the password of "Basic".
#ifndef WEB_SERVE_H
#define WEB_SERVE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#ifdef __LINCPC__
#include <lincpc.h>
enum { FS_M4FS = 5 };                   // (st_fs: the SD card)
#else
#ifndef WEB_PC
#define WEB_PC "../../tests/webshare/pc.h"
#endif
#include WEB_PC
#endif

enum { LINE = 256, BUF = 1024, OUT = 256, WAIT = 3 };
char g_code[24];                        // what the browser has to say
int g_port;
int g_c = -1;                           // the client that is served
char *g_buf;                            // BUF bytes: a file on its way
char g_line[LINE];                      // a line of the head
char g_out[OUT];                        // what goes out, together
int g_on;                               // of that so many
int g_broken;                           // the client takes no more

#ifdef __LINCPC__
unsigned long g_noise;
unsigned noise()                        // what nobody can know: how far the Z80 gets in a tick, again and again
{
    struct lc_time t;
    int i, s;
    unsigned n;
    long j;
    if (!g_noise) {
        gettime(&t);
        g_noise = t.second * 251 + t.minute * 59 + t.hour + getpid() * 7;
        g_noise = g_noise * 69069 + uptime(&s) + s * 60;
    }
    for (i = 0; i < 2; i++) {
        j = jiffies();
        for (n = 0; jiffies() == j; n++)
            ;
        g_noise = (g_noise ^ n) * 69069 + (unsigned)j + 1;
        g_noise ^= g_noise >> 13;
    }
    return g_noise >> 16 & 0x7FFF;
}

int my_address(char *to)                // this machine's, in figures: -1 without a network
{
    char n[52], *p = to;
    int i;
    if (netinfo(n) < 0 || (n[0] & 3) != 3 || !(n[1] | n[2] | n[3] | n[4]))
        return -1;
    for (i = 1; i < 5; i++) {
        itoa(n[i] & 255, p);
        p += strlen(p);
        *p++ = i < 4 ? '.' : 0;
    }
    return 0;
}
#endif

// ---- small things --------------------------------------------------------------------------------
int has(const char *s, const char *with)      // does s begin with it?
{
    while (*with)
        if (*s++ != *with++)
            return 0;
    return 1;
}

int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

char *digits(char *to, unsigned long n)         // n in figures; what is behind it
{
    char t[12];
    int i = 0;
    do {
        t[i++] = '0' + (int)(n % 10);
        n /= 10;
    } while (n);
    while (i)
        *to++ = t[--i];
    *to = 0;
    return to;
}

char *two(char *to, int n)
{
    *to++ = '0' + n / 10;
    *to++ = '0' + n % 10;
    *to = 0;
    return to;
}

int load(const char *file, char *b, int n)      // a small text: its length
{
    int fd = open(file, O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, b, n - 1);
    if (fd >= 0)
        close(fd);
    if (n < 0)
        n = 0;
    b[n] = 0;
    return n;
}

// ---- clients -------------------------------------------------------------------------------------
// The board makes the socket that listens the connection of the first client that comes, so another one has to be there
// at once for the next (as in mcpd). And browsers open connections beforehand on which nothing comes: those that have
// come wait in g_wait, and the first on which something can be read is served.
int g_l = -1;                           // the socket that listens
int g_wait[WAIT], g_since[WAIT];        // who waits, and for how many turns
char g_in[128];                         // what was read of the client served
int g_ix, g_n;

void hangup(int *c)
{
    if (*c >= 0)
        close(*c);
    *c = -1;
}

void watch()                            // whoever has come is taken
{
    int i;
    for (i = 0; i < WAIT; i++)
        if (g_wait[i] < 0) {
            if (g_l < 0) {
                g_l = socket(SOCK_STREAM);
                if (g_l >= 0 && (bind(g_l, g_port) < 0 || listen(g_l) < 0))
                    hangup(&g_l);
            }
            if (g_l < 0)
                return;
            socktimeout(g_l, 1);
            int c = accept(g_l);
            if (c < 0) {
                if (errno != ETIMEDOUT)
                    hangup(&g_l);
                return;
            }
            g_wait[i] = c;
            g_since[i] = 0;
            if (c == g_l)
                g_l = -1;
        }
}

int next()                              // the next client that says something: g_c, its first bytes in g_in; 0: nobody
{
    int i, full;
    watch();
    full = g_wait[WAIT - 1] >= 0;
    for (i = 0; i < WAIT; i++) {
        if (g_wait[i] < 0)
            continue;
        socktimeout(g_wait[i], 1);
        g_ix = 0;
        g_n = read(g_wait[i], g_in, sizeof g_in);
        if (g_n > 0) {
            g_c = g_wait[i];
            g_wait[i] = -1;
            socktimeout(g_c, 500);      // ten seconds without a byte: it is gone
#ifndef WEB_PC
            ioctl(g_c, SIOCSWTIMEO, 62);        // and twenty in which it takes nothing
#endif
            return 1;
        }
        if (g_n == 0 || errno != ETIMEDOUT || ++g_since[i] > (full ? 25 : 250))
            hangup(&g_wait[i]);
    }
    return 0;
}

int get()                               // a byte of the client's, or -1
{
    if (g_ix == g_n) {
        g_ix = 0;
        g_n = read(g_c, g_in, sizeof g_in);
        if (g_n <= 0) {
            g_n = 0;
            return -1;
        }
    }
    return g_in[g_ix++] & 255;
}

int line()                              // a line of the head into g_line, cut at its end: 0 for an empty one, -1: gone
{
    int n = 0, c;
    for (;;) {
        c = get();
        if (c < 0)
            return -1;
        if (c == '\n')
            break;
        if (c != '\r') {
            if (n < LINE - 1)
                g_line[n] = c;
            n++;
        }
    }
    g_line[n < LINE - 1 ? n : LINE - 1] = 0;
    return n;
}

void send(const char *p, int n)
{
    while (n > 0 && !g_broken) {
        int k = write(g_c, p, n);
        if (k <= 0)
            g_broken = 1;
        p += k;
        n -= k;
    }
}

void flush()
{
    send(g_out, g_on);
    g_on = 0;
}

void put(int c)
{
    if (g_on == OUT)
        flush();
    g_out[g_on++] = c;
}

void puts_(const char *s)
{
    while (*s)
        put(*s++);
}

void putn(unsigned long n)
{
    char t[12];
    digits(t, n);
    puts_(t);
}

void head(const char *status, const char *type)
{
    g_on = 0;
    puts_("HTTP/1.1 ");
    puts_(status);
    puts_("\r\nConnection: close\r\nCache-Control: no-store\r\nX-Content-Type-Options: nosniff\r\nContent-Type: ");
    puts_(type);
    puts_("\r\n");
}

void answer(const char *status, const char *text)       // a short answer in words
{
    head(status, "text/plain; charset=utf-8");
    puts_("Content-Length: ");
    putn(strlen(text));
    puts_("\r\n\r\n");
    puts_(text);
    flush();
}

const char *is(const char *name)        // the value of the header in g_line, if that is its name (small letters)
{
    const char *l = g_line;
    while (*name)
        if (lower(*l++) != *name++)
            return 0;
    if (*l++ != ':')
        return 0;
    while (*l == ' ')
        l++;
    return l;
}

int same(const char *v)                 // the code, and nothing else, till the end or a ; or a &
{
    int bad = 0, i, n = strlen(g_code);
    for (i = 0; i < n; i++) {
        bad |= lower(*v) ^ g_code[i];
        if (*v)
            v++;
    }
    return !bad && (!*v || *v == ';' || *v == '&' || *v == ' ') && n;
}

#ifndef COOKIE                          // (a browser sends the cookies of all the ports of a machine to each)
#define COOKIE "code="
#endif
int cookie(const char *v)               // "a=b; code=CODE"
{
    for (; *v; v++)
        if (has(v, COOKIE) && same(v + strlen(COOKIE)))
            return 1;
    return 0;
}

int basic(const char *v)                // "Basic " and NAME:CODE in base 64
{
    char t[64];
    int n = 0, bits = 0, c;
    unsigned acc = 0;
    if (lower(v[0]) != 'b' || v[5] != ' ')
        return 0;
    for (v += 6; *v && n < 60; v++) {
        c = *v >= 'A' && *v <= 'Z' ? *v - 65 : *v >= 'a' && *v <= 'z' ? *v - 71 : *v >= '0' && *v <= '9' ? *v + 4 : *v == '+' ? 62 : *v == '/' ? 63 : -1;
        if (c < 0)
            break;
        acc = acc << 6 | c;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            t[n++] = acc >> bits;
        }
    }
    t[n] = 0;
    char *p = strchr(t, ':');
    return p && same(p + 1);
}

void code_new()                         // six letters and figures that nobody mistakes for others
{
    int i;
    for (i = 0; i < 6; i++)
        g_code[i] = "abcdefghjkmnpqrstuvwxyz2345678"[noise() % 30];
    g_code[6] = 0;
}

#endif
