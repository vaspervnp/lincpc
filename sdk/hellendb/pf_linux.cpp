// pf_linux.cpp - HellenDB on Linux: the system underneath
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <time.h>
#include <signal.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <netdb.h>
#include <termios.h>
#include "hdb.h"

#define PF_DATA "hdbdata"               // where the databases are when nothing else is said

int pf_open(const char *path, int how)
{
    if (how == PF_CREATE)
        return open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    return open(path, how == PF_RDWR ? O_RDWR : O_RDONLY);
}

int pf_read(int fd, char *buf, int n) { return read(fd, buf, n); }
int pf_write(int fd, const char *buf, int n) { return write(fd, buf, n); }
int pf_seek(int fd, unsigned pos) { return lseek(fd, pos, SEEK_SET) < 0 ? -1 : 0; }
void pf_close(int fd) { close(fd); }

int pf_size(const char *path, unsigned *size)
{
    struct stat st;
    if (stat(path, &st) < 0)
        return -1;
    *size = st.st_size > 0xFFFF ? 0xFFFF : st.st_size;
    return 0;
}

int pf_isdir(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

int pf_mkdir(const char *path) { return mkdir(path, 0755); }
int pf_rmdir(const char *path) { return rmdir(path); }
int pf_unlink(const char *path) { return unlink(path); }
int pf_rename(const char *path, const char *to) { return rename(path, to); }
void pf_tmp(char *path) { sprintf(path, "/tmp/.hdb%d", (int)getpid()); }

static DIR *pf_dirs[4];

int pf_opendir(const char *path)
{
    int i;
    for (i = 0; i < 4; i++)
        if (!pf_dirs[i]) {
            pf_dirs[i] = opendir(path);
            return pf_dirs[i] ? i : -1;
        }
    return -1;
}

int pf_readdir(int d, char *name)
{
    struct dirent *e;
    while ((e = readdir(pf_dirs[d])) != 0)
        if (strcmp(e->d_name, ".") != 0 && strcmp(e->d_name, "..") != 0 && strlen(e->d_name) <= 15) {
            strcpy(name, e->d_name);
            return 1;
        }
    return 0;
}

void pf_closedir(int d)
{
    closedir(pf_dirs[d]);
    pf_dirs[d] = 0;
}

int pf_getline(const char *prompt, char *buf, int size)
{
    int n;
    fputs(prompt, stdout);
    fflush(stdout);
    if (!fgets(buf, size, stdin))
        return -1;
    n = strlen(buf);
    if (n && buf[n - 1] == '\n')
        buf[--n] = 0;
    return n;
}

int pf_isatty(void) { return isatty(0); }
unsigned pf_stack(void) { return 30000; }   // (megabytes, in truth)

unsigned pf_random(void)
{
    static int seeded;
    if (!seeded) {
        srand(time(0) ^ getpid());
        seeded = 1;
    }
    return rand() & 0xFFFF;
}

int pf_listen(int port, int patient)
{
    struct sockaddr_in a;
    int one = 1;
    int s;
    signal(SIGPIPE, SIG_IGN);
    s = socket(AF_INET, SOCK_STREAM, 0);
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    memset(&a, 0, sizeof(a));
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(INADDR_ANY);
    a.sin_port = htons(port);
    if (bind(s, (struct sockaddr *)&a, sizeof(a)) < 0 || listen(s, 4) < 0) {
        close(s);
        return -1;
    }
    return s;
}

int pf_accept(int l, int wait)          // here the socket that listens goes on listening
{
    struct pollfd p;
    int one = 1;
    int c;
    fflush(stdout);
    p.fd = l;
    p.events = POLLIN;
    if (poll(&p, 1, wait ? -1 : 0) <= 0)
        return -1;
    c = accept(l, 0, 0);
    if (c < 0)
        return -2;
    setsockopt(c, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));
    return c;
}

int pf_ready(int c)
{
    struct pollfd p;
    p.fd = c;
    p.events = POLLIN;
    return poll(&p, 1, 0) > 0;
}

void pf_nap(int n) { usleep(20000 * n); }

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

int pf_connect(const char *host, int port)
{
    struct addrinfo want, *got, *a;
    char sport[8];
    int s = -1;
    signal(SIGPIPE, SIG_IGN);
    memset(&want, 0, sizeof(want));
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    snprintf(sport, sizeof(sport), "%d", port);
    if (getaddrinfo(host, sport, &want, &got) != 0)
        return -1;
    for (a = got; a; a = a->ai_next) {
        s = socket(a->ai_family, a->ai_socktype, 0);
        if (s >= 0 && connect(s, a->ai_addr, a->ai_addrlen) == 0)
            break;
        if (s >= 0)
            close(s);
        s = -1;
    }
    freeaddrinfo(got);
    return s;
}

void pf_getpass(const char *prompt, char *buf, int size)
{
    struct termios t, quiet;
    int tty = isatty(0) && tcgetattr(0, &t) == 0;
    if (tty) {
        quiet = t;
        quiet.c_lflag &= ~ECHO;
        tcsetattr(0, TCSANOW, &quiet);
    }
    if (pf_getline(prompt, buf, size) < 0)
        buf[0] = 0;
    if (tty) {
        tcsetattr(0, TCSANOW, &t);
        puts("");
    }
}
