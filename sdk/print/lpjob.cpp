// lpjob.cpp - prints a job of the queue (plan item 233); lpr starts it, nobody else has to
//
//      lpjob /tmp/.lpNNN       the job (job.h): waits for those before it, sends it, takes it away
//      lpjob - WHERE           what it reads, at once (lpr -w)
//
// To the printer port (port.asm) or to port 9100 of a printer on the network. A printer that is not ready, or not
// there, is waited for: the job says so in lpr -q. On each printer one job at a time (j_lock).
//
//      tools/lcc.py sdk/print/lpjob.cpp -o LPJOB -I build/print --pages 10
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include "portb.h"
#include "job.h"

int desk_call(int address, int a, int b, int c, int d, int e);
char g_buf[256];
int g_job = -1, g_say, g_state;         // the job's file; once more, to write what it is at; that
int g_port, g_sock = -1;
char g_lock[16];

void state(int s)
{
    char b[1];
    if (s == g_state)
        return;
    g_state = s;
    b[0] = s;
    if (g_job >= 0) {
        lseek(g_say, J_STATE);
        write(g_say, b, 1);
    } else if (s >= JS_BUSY)
        write(2, s == JS_BUSY ? "lpr: the printer is not ready\n" : "lpr: the printer does not answer\n",
              s == JS_BUSY ? 30 : 33);
}

int to_port(const char *p, int n)
{
    int k, idle = 0;
    while (n) {
        k = desk_call(g_port, (int)p, n, 0, 0, 0);
        p += k;
        n -= k;
        if (k) {
            idle = 0;
            state(JS_PRINT);
        } else {
            if (++idle == 100)          // (two seconds: a printer that prints a line is busy that long)
                state(JS_BUSY);
            msleep(idle > 100 ? 200 : 20);
        }
    }
    return 0;
}

int figures(const char *s, char *to)    // a.b.c.d
{
    int i, v;
    for (i = 0; i < 4; i++) {
        if (*s < '0' || *s > '9')
            return -1;
        for (v = 0; *s >= '0' && *s <= '9'; s++)
            v = v * 10 + *s - '0';
        to[i] = v;
        if (v > 255 || *s != (i < 3 ? '.' : 0))
            return -1;
        s++;
    }
    return 0;
}

int net_begin(const char *to)
{
    char host[40], at[4], *c;
    int port = 9100;
    strcpy(host, to);
    c = strchr(host, ':');
    if (c) {
        *c = 0;
        port = atoi(c + 1);
    }
    if (figures(host, at) < 0 && resolve(host, at) < 0)
        return -1;
    g_sock = socket(SOCK_STREAM);
    if (g_sock < 0)
        return -1;
    if (connect(g_sock, at, port) < 0) {
        close(g_sock);
        g_sock = -1;
        return -1;
    }
    return 0;
}

int to_net(const char *p, int n)
{
    int k;
    while (n) {
        k = write(g_sock, p, n);
        if (k <= 0)
            return -1;
        p += k;
        n -= k;
    }
    return 0;
}

int send_all(int fd, const char *to, int copies)        // 0, or -1: the network's connection broke
{
    int n, net = strcmp(to, "port"), r = 0;
    for (; copies && !r; copies--) {
        if (g_job >= 0)
            lseek(fd, J_HEAD);
        if (net) {
            while (net_begin(to) < 0) {
                state(JS_NET);
                if (g_job < 0)
                    return -1;
                sleep(20);
            }
            state(JS_PRINT);
        }
        while (!r && (n = read(fd, g_buf, net ? 256 : 128)) > 0)
            r = net ? to_net(g_buf, n) : to_port(g_buf, n);
        if (net) {
            close(g_sock);
            g_sock = -1;
        }
    }
    return r;
}

int prints(int pid)                     // is it one, and still there?
{
    char p[20];
    struct stat st;
    strcpy(p, "/proc/");
    itoa(pid, p + 6);
    return pid > 0 && !stat(p, &st);
}

void turn()                             // waits until nobody prints
{
    char b[8];
    int fd, n;
    for (;;) {
        fd = open(g_lock, O_WRONLY | O_CREAT | O_EXCL, 0644);
        if (fd >= 0) {
            itoa(getpid(), b);
            write(fd, b, strlen(b));
            close(fd);
            return;
        }
        fd = open(g_lock, O_RDONLY, 0);
        if (fd >= 0) {
            n = read(fd, b, 7);
            close(fd);
            b[n > 0 ? n : 0] = 0;
            if (!prints(atoi(b)))       // (it ended without a word)
                unlink(g_lock);
        }
        sleep(1);
    }
}

int main(int argc, char **argv)
{
    char h[J_HEAD], b[2];
    int pid = getpid(), r;
    if (argc < 2)
        return 2;
    g_port = (int)port_code;            // (it has no addresses of its own in it: it runs where it lies)
    if (!strcmp(argv[1], "-")) {
        j_lock(g_lock, argc > 2 ? argv[2] : "port");
        turn();
        r = send_all(0, argc > 2 ? argv[2] : "port", 1);
        unlink(g_lock);
        return r < 0;
    }
    signal(SIGHUP, 1);
    signal(SIGINT, 1);
    g_job = open(argv[1], O_RDONLY, 0);
    g_say = open(argv[1], O_WRONLY, 0);
    if (g_job < 0 || g_say < 0 || read(g_job, h, J_HEAD) != J_HEAD || memcmp(h, "LPJ", 3))
        return 1;
    h[J_TITLE - 1] = 0;
    b[0] = pid;
    b[1] = pid >> 8;
    lseek(g_say, J_PID);
    write(g_say, b, 2);
    g_state = -1;
    state(JS_WAIT);
    j_lock(g_lock, h + J_TO);
    turn();
    r = send_all(g_job, h + J_TO, h[J_COPIES]);
    unlink(g_lock);
    if (!r)
        unlink(argv[1]);
    close(g_job);
    return r < 0;
}
