// pf_lincpc.cpp - HellenDB on LinCPC: the system underneath
#include <unistd.h>
#include <errno.h>
#include <lincpc.h>
#include "hdb.h"

#define PF_DATA "/var/lib/hellendb"     // where the databases are when nothing else is said

int pf_open(const char *path, int how)
{
    if (how == PF_CREATE)
        return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    return open(path, how == PF_RDWR ? O_RDWR : O_RDONLY, 0);
}

int pf_read(int fd, char *buf, int n) { return read(fd, buf, n); }
int pf_write(int fd, const char *buf, int n) { return write(fd, buf, n); }
int pf_seek(int fd, unsigned pos) { return lseek(fd, pos) < 0 ? -1 : 0; }
void pf_close(int fd) { close(fd); }

int pf_size(const char *path, unsigned *size)
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    *size = st.st_sizehi ? 0xFFFF : st.st_size;
    return 0;
}

int pf_isdir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

int pf_mkdir(const char *path) { return mkdir(path, 0755); }
int pf_rmdir(const char *path) { return rmdir(path); }
int pf_unlink(const char *path) { return unlink(path); }
int pf_rename(const char *path, const char *to) { return rename(path, to); }
void pf_tmp(char *path) { strcpy(path, "/tmp/.hdb"); }
int pf_opendir(const char *path) { return opendir(path); }
int pf_readdir(int d, char *name) { return readdir(d, name) > 0; }
void pf_closedir(int d) { close(d); }

// A read() gives a line of the terminal, but of a file as much as it is asked
// for: what comes after the line is kept here for the next time.
char pf_in[80];
int pf_inpos, pf_inlen;

int pf_getline(const char *prompt, char *buf, int size)
{
    int n = 0;
    int c;
    if (*prompt)
        write(1, prompt, strlen(prompt));
    for (;;) {
        if (pf_inpos == pf_inlen) {
            pf_inpos = 0;
            pf_inlen = read(0, pf_in, 80);
            if (pf_inlen <= 0) {
                pf_inlen = 0;
                buf[n] = 0;
                return n ? n : -1;
            }
        }
        c = pf_in[pf_inpos++];
        if (c == 10)
            break;
        if (n < size - 1)
            buf[n++] = c;
    }
    buf[n] = 0;
    return n;
}

int pf_isatty(void) { return isatty(0); }
unsigned pf_stack(void) { return stackroom(); }

int pf_seeded;

unsigned pf_random(void)                // the clock decides where the series begins: not much of a secret
{
    struct lc_time t;
    if (!pf_seeded) {
        gettime(&t);
        srand(t.second * 251 + t.minute * 59 + t.hour + getpid() * 7);
        pf_seeded = 1;
    }
    return rand();
}

// The M4 Board turns the socket that listens into the connection itself, so
// a new one is made for every client; and the port is free again only a
// moment after a client has gone, so it is tried for a while (patient). Not
// the first time: with no network at all there is nothing to wait for.
int pf_served;

int pf_listen(int port, int patient)
{
    int s;
    int tries = patient && pf_served ? 10 : 1;
    while (tries--) {
        s = socket(SOCK_STREAM);
        if (s >= 0) {
            if (bind(s, port) == 0 && listen(s) == 0) {
                pf_served = 1;
                return s;
            }
            close(s);
        }
        if (tries)
            sleep(1);
    }
    return -1;
}

int pf_accept(int l, int wait)          // the client: l itself, the board's way
{
    int r;
    socktimeout(l, !wait);              // 1: do not wait at all
    r = accept(l);
    socktimeout(l, 0);
    if (r >= 0)
        ioctl(l, SIOCSWTIMEO, 255);     // 80 s in which the client takes nothing: it is gone (else everybody waits for it)
    return r >= 0 ? r : errno == ETIMEDOUT ? -1 : -2;
}

int pf_ready(int c)                     // bytes have come, or the client has gone
{
    int s;
    if (sockavail(c) > 0)
        return 1;
    s = ioctl(c, 0, 0);                 // the socket's state: 0 open, 2 sending, 3 closed, 240 on: errors
    return s && s != 2;
}

void pf_nap(int n) { msleep(20 * n); }

int pf_recv(int c, char *buf, int n) { return read(c, buf, n); }

int pf_send(int c, const char *buf, int n)
{
    int k;
    int sent = 0;
    while (sent < n) {
        k = write(c, buf + sent, n - sent);
        if (k <= 0)
            return -1;
        sent += k;
    }
    return sent;
}

void pf_hangup(int c) { close(c); }

int pf_connect(const char *host, int port)      // through the M4 Board
{
    char a[4];
    int i = 0, n = 0, s;
    const char *p;
    for (p = host; *p && i < 4; p++)    // a.b.c.d, or a name for the name server
        if (*p >= '0' && *p <= '9')
            n = n * 10 + *p - '0';
        else if (*p == '.') {
            a[i++] = n;
            n = 0;
        } else
            break;
    if (*p || i != 3) {
        if (resolve(host, a) < 0)
            return -1;
    } else
        a[3] = n;
    s = socket(SOCK_STREAM);
    if (s < 0)
        return -1;
    if (connect(s, a, port) < 0) {
        close(s);
        return -1;
    }
    return s;
}

void pf_getpass(const char *prompt, char *buf, int size)        // shown as *
{
    ttymode(0, COOKED | 1 << TL_MASK);
    if (pf_getline(prompt, buf, size) < 0)
        buf[0] = 0;
    ttymode(0, COOKED);
}
