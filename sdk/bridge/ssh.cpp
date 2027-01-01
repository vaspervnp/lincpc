// ssh.cpp - ssh: a shell on another machine, by way of LinCPC Bridge (plan item 255)
//
//      ssh [USER@]HOST[:PORT]          as one would say it to the ssh of the PC, whose keys and ~/.ssh/config serve
//      ssh                             asks where to
//      -p PORT                         the same as :PORT
//      -r                              for what has no shell, a router: it is not told how large our screen is
//      -w                              waits for a key at the end (the start menu's Terminal window)
//
//      on the PC:   tools/lcc.py sdk/bridge/ssh.cpp -o SSH --pages 24
//
// ssh itself takes the CPC a minute and a half to log in (sdk/sshd has the other direction). So the PC does it: the bridge
// starts its OpenSSH, is the xterm that programs over there expect, and sends us what our terminal has to be told to look
// the same (bridge/LinCPC.Bridge/Shell). That comes in pieces, two bytes of length and the text; each is answered with a 0
// when it is written, and until then there comes no other. RETURN ~ . ends it from here, as with every ssh.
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

enum { PIECE = 1536 };
struct http g_h;
char g_to[100], g_why[82], g_last[60], g_old[100];
char g_buf[PIECE + 2];

int take(char *to, int n)               // n bytes of the line: 0 it has ended
{
    int k, got = 0;
    while (got < n) {
        if (g_h.at < g_h.n) {           // (what came with the head)
            to[got++] = g_h.buf[g_h.at++];
            continue;
        }
        k = read(g_h.fd, to + got, n - got);
        if (k <= 0)
            return 0;
        got += k;
    }
    return 1;
}

int coming()                            // 1: bytes wait, 0: none, -1: it has ended
{
    if (g_h.at < g_h.n)
        return 1;
    int n = sockavail(g_h.fd);
    if (n > 0)
        return 1;
    n = ioctl(g_h.fd, 0, 0);
    return n == 3 || n < 0 || n >= 0xF0 ? -1 : 0;
}

void head()                             // as br_head, for a line that stays open both ways
{
    br_put(" HTTP/1.1\r\nHost: ");
    br_put(br_host);
    br_put("\r\nConnection: Upgrade\r\nUpgrade: lincpc-terminal");
    if (br_code[0]) {
        br_put("\r\nKey: ");
        br_put(br_code);
    }
    br_put("\r\n\r\n");
    br_flush();
}

int call(int plain)                     // the connection: 0, or it is said
{
    char t[64];
    int w = 80, h = 24, n = ioctl(0, TIOCGTTY, 0), r = br_open();
    if (n >= 0 && sysinfo(SI_TERM, n, t) >= 0 && t[1] && t[2]) {
        w = t[1] & 255;
        h = t[2] & 255;
    }
    if (!r)
        r = br_begin(&g_h, "GET /api/ssh");
    if (!r) {
        br_arg("?to=", g_to);
        br_num("&w=", w);
        br_num("&h=", h);
        if (plain)
            br_put("&plain=1");
        head();
        r = br_answer(&g_h);
    }
    if (r == 101)
        return 0;
    printf("ssh: %s\n", br_why(&g_h, r, "The bridge has no ssh (--ssh)", g_why, 80));
    return 1;
}

int talk()                              // until one of the two ends it: 1 from here
{
    char k[32];
    int n, line = 1, i, way;
    for (;;) {
        way = coming();
        if (way > 0) {
            if (!take(g_buf, 2))
                return 0;
            n = (g_buf[0] & 255) | (g_buf[1] & 255) << 8;
            if (n < 1 || n > PIECE || !take(g_buf, n))
                return 0;
            write(1, g_buf, n);
            k[0] = 0;
            write(g_h.fd, k, 1);
        }
        n = read(0, k, 31);
        if (n > 0) {
            // ("~" first in a line waits for what follows: "." ends, another goes with it)
            for (i = 0; i < n; i++) {
                int c = k[i] & 255;
                if (line == 2) {
                    line = 0;
                    if (c == '.')
                        return 1;
                    if (c != '~')       // (~~ is one)
                        write(g_h.fd, "~", 1);
                } else if (line == 1 && c == '~') {
                    if (i)
                        write(g_h.fd, k, i);
                    line = 2;
                    n -= i + 1;
                    memmove(k, k + i + 1, n);
                    i = -1;
                    continue;
                }
                line = c == 13;
            }
            if (n > 0 && line != 2)
                write(g_h.fd, k, n);
        } else if (way < 0)
            return 0;
        else if (!way)
            msleep(20);
    }
}

void last(int put)                      // where to the last time: ~/.sshto
{
    int fd, n;
    u_home(g_last);
    strcat(g_last, strcmp(g_last, "/") ? "/.sshto" : ".sshto");
    fd = open(g_last, put ? O_WRONLY | O_CREAT | O_TRUNC : O_RDONLY, 0600);
    if (fd < 0)
        return;
    if (put)
        write(fd, g_to, strlen(g_to));
    else {
        n = read(fd, g_old, 90);
        g_old[n > 0 ? n : 0] = 0;
    }
    close(fd);
}

int main(int argc, char **argv)
{
    int plain = 0, wait = 0, i, r;
    char *port = 0;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-r"))
            plain = 1;
        else if (!strcmp(argv[i], "-w"))
            wait = 1;
        else if (!strcmp(argv[i], "-p") && i + 1 < argc)
            port = argv[++i];
        else if (argv[i][0] == '-' || g_to[0] || strlen(argv[i]) > 80) {
            puts("usage: ssh [-p PORT] [-r] [USER@]HOST[:PORT]   (man ssh)");
            return 2;
        } else
            strcpy(g_to, argv[i]);
    if (!g_to[0]) {
        last(0);
        printf(g_old[0] ? "Where to (RETURN: %s)? " : "Where to (user@machine)? ", g_old);
        if (getline(g_to, 80) < 0)
            return 1;
        if (!g_to[0])
            strcpy(g_to, g_old);
        if (!g_to[0])
            return 1;
    }
    if (port && strlen(port) < 6) {
        strcat(g_to, ":");
        strcat(g_to, port);
    }
    r = call(plain);
    if (!r) {
        last(1);
        ttymode(0, 1 << TL_NDELAY);
        r = talk();
        http_close(&g_h);
        ttymode(0, COOKED);
        write(1, "\033[m\033[?25h", 9);
        if (r)
            puts("\nEnded from here.");
        else
            putchar('\n');
    }
    if (wait) {
        printf("A key closes the window.");
        ttymode(0, 0);
        read(0, g_why, 1);
        ttymode(0, COOKED);
    }
    return 0;
}
