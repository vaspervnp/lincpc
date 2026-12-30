/* hw.h - what the programs of hwtest share (plan item 227): lines that go to the screen and into the
   report, questions that do not wait for ever, and how a test ends.

   Each test is a program of its own, small enough for a CPC 6128 without a RAM expansion. hwtest starts
   them one after the other with the report's path as the argument, and goes by the status they end with.
   The report is written to at the start and at the end of a test: a machine that stops in the middle of
   one leaves a report that says in which. */
#ifndef HW_H
#define HW_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>

enum { HW_OK = 0, HW_BAD = 1, HW_SKIP = 2, HW_MUTE = 3 };      /* how a test ends (its exit status) */

char h_rep[40];                         /* the report's path */
const char *h_name;                     /* the test */
char *h_out;                            /* lines on their way to it (malloc: the big things are in the private
                                           memory, the globals are in the pool with the code) */
int h_n;
int h_bad;                              /* faults found so far */

void flush()                            /* the lines into the report, and the file closed again */
{
    int fd;
    if (h_n && h_rep[0]) {
        fd = open(h_rep, O_WRONLY | O_CREAT | O_APPEND, 0644);
        if (fd >= 0) {
            write(fd, h_out, h_n);
            close(fd);
        }
    }
    h_n = 0;
}

void rep(const char *s)                 /* into the report only */
{
    for (; *s; s++) {
        if (h_n == 399)
            flush();
        if (*s == '\n')
            h_out[h_n++] = '\r';
        h_out[h_n++] = *s;
    }
}

void scr(const char *s)                 /* on the screen only */
{
    write(1, s, strlen(s));
}

void say(const char *s)
{
    scr(s);
    rep(s);
}

void num(unsigned n)
{
    char b[6];
    int i = 5;
    b[5] = 0;
    do {
        b[--i] = '0' + n % 10;
        n = n / 10;
    } while (n);
    say(b + i);
}

#ifdef HW_RATE                          /* (a program takes what it uses: each must fit in 4K of code) */
void tenths(long n)                     /* 123: 12.3 */
{
    num((unsigned)(n / 10));
    say(".");
    num((unsigned)(n % 10));
}

unsigned rate(long bytes, long time)    /* bytes a second from fiftieths */
{
    return (unsigned)(bytes * HZ / (time ? time : 1));
}
#endif

#ifdef HW_HEX
void hex(int n)
{
    char b[3];
    b[0] = "0123456789ABCDEF"[(n >> 4) & 15];
    b[1] = "0123456789ABCDEF"[n & 15];
    b[2] = 0;
    say(b);
}
#endif

int word(const char *p)
{
    return *(int *)p;
}

void begin(int argc, char **argv, const char *name, const char *what)
{
    h_out = malloc(400);
    h_rep[0] = 0;
    if (argc > 1 && strlen(argv[1]) < 40)
        strcpy(h_rep, argv[1]);
    if (!strcmp(h_rep, "/tmp/r"))       /* a CPC without an expansion (tools/mkhwdisc.py): the memory of this */
        unlink("/tmp/t");               /* program's own file is wanted back */
    h_name = name;
    say("\n[");
    say(name);
    say("] ");
    say(what);
    say("\n");
    flush();
}

void bad(const char *s)                 /* a fault, a line of its own */
{
    say("  FAULT: ");
    say(s);
    say("\n");
    h_bad++;
}

void badno(const char *s)               /* the same with the system's words for errno */
{
    char t[40];
    int e = errno;
    say("  FAULT: ");
    say(s);
    say(": ");
    say(strerror_r(e, t, 40));
    say("\n");
    h_bad++;
}

void done(int status)                   /* the end of the test */
{
    if (h_bad)
        status = HW_BAD;
    say("  => ");
    say(h_name);
    say(status == HW_OK ? ": ok\n" : status == HW_BAD ? ": FAILED\n" : status == HW_SKIP ? ": not here\n" : ": nobody answered\n");
    flush();
    exit(status);
}

#ifdef HW_KEY
int key(int seconds)                    /* a key, 0 when none came in that time (0: only a look) */
{
    char c[1];
    long end = jiffies() + (long)seconds * HZ;
    int got = 0;
    ttymode(0, 1 << TL_NDELAY);
    for (;;) {
        got = read(0, c, 1) == 1;
        if (got || jiffies() >= end)
            break;
        msleep(40);
    }
    ttymode(0, COOKED);
    return got ? c[0] : 0;
}
#endif

#ifdef HW_ASK                          /* (with HW_KEY) */
int yes(const char *question)           /* 1 yes, 0 no, -1 nobody answered (a minute) */
{
    int c, r = -1;
    say("  ");
    say(question);
    scr(" [y/n] ");
    do
        c = key(60) | 32;
    while (c != 'y' && c != 'n' && c != 32);
    if (c != 32)
        r = c == 'y';
    say(r < 0 ? " -\n" : r ? " yes\n" : " no\n");
    return r;
}
#endif

#endif
