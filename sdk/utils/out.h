// out.h - what find, sort, diff and man write (plan item 230): gathered, and sent in pieces of 256 bytes
#ifndef UTILS_OUT_H
#define UTILS_OUT_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#ifdef __LINCPC__
#include <lincpc.h>
#else
#include "../../tests/utils/pc.h"
#endif

char o_buf[256];
int o_n, o_fd = 1, o_bad;               // o_bad: it could not be written (a full disc, a pipe that nobody reads)

void o_flush()
{
    if (o_n && !o_bad && write(o_fd, o_buf, o_n) != o_n)
        o_bad = 1;
    o_n = 0;
}

void o_put(const char *s, int n)
{
    int k;
    while (n > 0) {
        k = (int)sizeof o_buf - o_n;
        if (k > n)
            k = n;
        memcpy(o_buf + o_n, s, k);
        o_n += k;
        s += k;
        n -= k;
        if (o_n == (int)sizeof o_buf)
            o_flush();
    }
}

void o_text(const char *s) { o_put(s, strlen(s)); }

void o_int(int n)
{
    char t[8];
    itoa(n, t);
    o_text(t);
}

// "find: what: why" on the error output; why is errno's text if there is none
void complain(const char *who, const char *what, const char *why)
{
    char t[44];
    int e = errno;
    o_flush();
    write(2, who, strlen(who));
    write(2, ": ", 2);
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
