// out.h - what lpr writes (plan item 233): gathered, counted, sent on in pieces
#ifndef PRINT_OUT_H
#define PRINT_OUT_H
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#ifdef __LINCPC__
#include <lincpc.h>
#else
#include "../../tests/print/pc.h"
#endif

enum { OBUF = 512 };
char o_buf[OBUF];
int o_n, o_fd = 1, o_bad;               // o_bad: errno of the write that failed
unsigned long o_all;                    // so many bytes since the beginning (a PDF needs to know)

void o_flush()
{
    int k = 0, n;
    while (k < o_n && !o_bad) {
        n = write(o_fd, o_buf + k, o_n - k);
        if (n <= 0)
            o_bad = n < 0 ? errno : ENOSPC;
        else
            k += n;
    }
    o_n = 0;
}

void o_put(const char *s, int n)
{
    int k;
    o_all += n;
    while (n > 0) {
        k = OBUF - o_n;
        if (k > n)
            k = n;
        memcpy(o_buf + o_n, s, k);
        o_n += k;
        s += k;
        n -= k;
        if (o_n == OBUF)
            o_flush();
    }
}

void o_ch(int c)
{
    o_buf[o_n++] = c;
    o_all++;
    if (o_n == OBUF)
        o_flush();
}

void o_text(const char *s) { o_put(s, strlen(s)); }

void o_int(int n)
{
    char t[8];
    itoa(n, t);
    o_text(t);
}

void o_long(unsigned long n, int width)         // with zeroes in front, width figures at least
{
    char t[12];
    int i = 11;
    t[11] = 0;
    do {
        t[--i] = '0' + (int)(n % 10);
        n /= 10;
        width--;
    } while (n);
    while (width-- > 0)
        t[--i] = '0';
    o_text(t + i);
}

void o_hex(int c)
{
    o_ch("0123456789ABCDEF"[c >> 4 & 15]);
    o_ch("0123456789ABCDEF"[c & 15]);
}

// "lpr: what: why" on the error output; why is errno's text if there is none
void complain(const char *what, const char *why)
{
    char t[44];
    int e = errno;
    write(2, "lpr: ", 5);
    write(2, what, strlen(what));
    write(2, ": ", 2);
    if (!why) {
        strerror_r(e, t, 40);
        why = t;
    }
    write(2, why, strlen(why));
    write(2, "\n", 1);
}
#endif
