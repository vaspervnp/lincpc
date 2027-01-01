// davsync.cpp - davsync: the calendar and the contacts of LinCPC, and those of a server, made the same (plan item 257)
//
//      davsync                         both, as far as the bridge has them
//      davsync calendar | contacts     one of them
//      -d                              also deletes there, where most of them are missing here (else it asks for this)
//      -q                              says only what went wrong
//
//      on the PC:   tools/lcc.py sdk/bridge/davsync.cpp -o DAVSYNC --pages 24
//
// LinCPC Bridge does it (bridge/LinCPC.Bridge/Dav): it gets ~/.calendar or ~/.contacts and gives back the file as it is to be, with
// a number. ~/.davsync has a name by which it knows this user of this Amstrad, and the two numbers of the files that were last
// put in the place of the old ones: what is missing in them the next time was deleted here. They are written in that order,
// so an Amstrad that was switched off before it had saved says the number of what it really has.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include <http.h>
#define U_BUF 512
#include "../desk/util.h"
#include "brask.h"

struct http g_h;
char g_home[60], g_path[80], g_new[84], g_line[82], g_why[82], g_buf[512];
char g_me[44];                          // ~/.davsync: 16 letters, and two numbers of 12: a blank before each
int g_quiet, g_sure;
unsigned g_key[3];

void in_home(char *to, const char *name)
{
    strcpy(to, g_home);
    if (strcmp(to, "/"))
        strcat(to, "/");
    strcat(to, name);
}

int remember()                          // g_me into the file: 0 it cannot be written
{
    int fd, n;
    in_home(g_path, ".davsync");
    fd = open(g_path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    n = fd < 0 ? 0 : write(fd, g_me, 42);
    if (fd >= 0)
        close(fd);
    return n == 42;
}

void whose()                            // g_me, made up when there is none
{
    int fd, n, k;
    unsigned v;
    struct lc_time t;
    in_home(g_path, ".davsync");
    fd = open(g_path, O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, g_me, 42);
    if (fd >= 0)
        close(fd);
    if (n == 42)
        return;
    netinfo(g_buf);                     // (the board's own number, the time, and how long it took to come here)
    gettime(&t);
    v = (unsigned)jiffies() * 31 + t.second * 977 + t.minute * 61 + getuid();
    for (k = 0; k < 16; k++) {
        v = v * 25173u + 13849u + (g_buf[17 + k % 6] & 255) + (k & 1 ? t.day * 24 + t.hour : t.year + t.month);
        g_me[k] = "abcdefghijkmnpqrstuvwxyz23456789"[v >> 8 & 31];
    }
    memcpy(g_me + 16, " ------------ ------------", 26);
}

int other()                             // the file is not the one any more that it was at the last call
{
    struct stat st;
    unsigned was[3];
    memcpy((char *)was, (char *)g_key, 6);
    if (stat(g_path, &st) < 0)
        st.st_size = st.st_time = st.st_date = 0;
    g_key[0] = st.st_size;
    g_key[1] = st.st_time;
    g_key[2] = st.st_date;
    return memcmp((char *)was, (char *)g_key, 6) != 0;
}

char *word(char *p, char *to)           // the next word of a line
{
    while (*p == ' ')
        p++;
    while (*p && *p != ' ')
        *to++ = *p++;
    *to = 0;
    return p;
}

void line(char *to)                     // a line of the answer: as bytes of its body, which are counted (http_line is for the head)
{
    int n = 0;
    char c[1];
    while (http_read(&g_h, c, 1) == 1 && c[0] != '\n')
        if (n < 80)
            to[n++] = c[0];
    to[n] = 0;
}

int one(const char *what)               // calendar or contacts: 0 done, 1 it went wrong, 2 the bridge has none, 3 once more
{
    char n[16], a[8], b[8], c[8], *p;
    int fd, r, k, out;
    unsigned size;
    char *last = g_me + (what[1] == 'a' ? 17 : 30);
    in_home(g_path, what[1] == 'a' ? ".calendar" : ".contacts");
    strcpy(g_new, g_path);
    strcat(g_new, "~");
    other();
    size = g_key[0];
    fd = open(g_path, O_RDONLY, 0);
    r = br_begin(&g_h, "POST /api/dav/");
    if (!r) {
        br_put(what);
        br_put("?id=");
        memcpy(g_line, g_me, 16);
        g_line[16] = 0;
        br_put(g_line);
        br_put("&last=");
        memcpy(g_line, last, 12);
        g_line[12] = 0;
        br_put(g_line);
        if (g_sure)
            br_put("&sure=1");
        br_head(size);
        while (size && (k = read(fd, g_buf, 512)) > 0) {
            if ((unsigned)k > size)
                k = size;
            write(g_h.fd, g_buf, k);
            size -= k;
        }
        socktimeout(g_h.fd, 6000);      // (the server of the calendar may take its time)
        r = br_answer(&g_h);
    }
    if (fd >= 0)
        close(fd);
    if (r != 200) {
        br_why(&g_h, r, "The bridge has no calendar (--calendar)", g_why, 80);
        if (!memcmp(g_why, "The bridge has no", 17))
            return 2;
        printf("davsync: %s: %s\n", what, g_why);
        return 1;
    }
    line(g_line);
    p = word(word(word(word(g_line, n), a), b), c);
    line(g_why);
    out = open(g_new, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    r = out < 0;
    while (!r && (k = http_read(&g_h, g_buf, 512)) != 0)
        r = k < 0 || write(out, g_buf, k) != k;
    if (out >= 0 && close(out) < 0)
        r = 1;
    http_close(&g_h);
    if (!r && other()) {                // (Calendar has written it meanwhile: the bridge is asked with that one)
        unlink(g_new);
        return 3;
    }
    if (!r) {
        unlink(g_path);
        r = rename(g_new, g_path) < 0;
    }
    if (r || strlen(n) != 12) {
        unlink(g_new);
        printf("davsync: %s: the new file could not be written\n", what);
        return 1;
    }
    memcpy(last, n, 12);
    if (!remember()) {
        printf("davsync: %s cannot be written\n", g_path);
        return 1;
    }
    if (!g_quiet) {
        if (!strcmp(a, "0") && !strcmp(b, "0") && !strcmp(c, "0"))
            printf("%s: nothing new\n", what);
        else
            printf("%s: %s came, %s went, %s deleted\n", what, a, b, c);
        if (g_why[0])
            puts(g_why);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *only = 0;
    int i, a = 2, b = 2;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-d"))
            g_sure = 1;
        else if (!strcmp(argv[i], "-q"))
            g_quiet = 1;
        else if (!strcmp(argv[i], "calendar") || !strcmp(argv[i], "contacts"))
            only = argv[i];
        else {
            puts("usage: davsync [-d] [-q] [calendar | contacts]   (man davsync)");
            return 2;
        }
    u_home(g_home);
    i = br_open();
    if (i < 0) {
        printf("davsync: %s\n", br_why(&g_h, i, "", g_why, 80));
        return 1;
    }
    whose();
    if (!only || only[1] == 'a')
        for (i = 0; i < 3 && (a = one("calendar")) == 3; i++)
            ;
    if (!only || only[1] == 'o')
        for (i = 0; i < 3 && (b = one("contacts")) == 3; i++)
            ;
    if (a == 2 && b == 2)
        printf("davsync: %s\n", only ? g_why : "the bridge has neither a calendar nor contacts");
    return a == 1 || b == 1 || a == 3 || b == 3 || (a == 2 && b == 2);
}
