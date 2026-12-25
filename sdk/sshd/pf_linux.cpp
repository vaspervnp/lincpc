// pf_linux.cpp - sshd's platform on Linux, for the tests against OpenSSH (tests/sshd.py):
//
//      sshd -p 2222 -1 -K dir -S shadow -W passwd [-s /bin/sh]
//
// -K: where the host key and the random seed are kept; -S and -W: files in the form of
// LinCPC's /etc/shadow and /etc/passwd (tools/mkpasswd.py makes the hashes); -s: the shell a
// login gets, on a pseudo-terminal whose output is left as LinCPC's is (LF alone, no OPOST).
#include <unistd.h>
#include <sched.h>
#include <fcntl.h>
#include <errno.h>
#include <signal.h>
#include <time.h>
#include <termios.h>
#include <pty.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <sys/stat.h>
#include <netinet/in.h>
#include <arpa/inet.h>

extern const char *g_key, *g_seed, *g_shadow, *g_passwd;
const char *g_sh = "/bin/sh";
char g_kpath[300], g_spath[300];
int g_pty = -1, g_kid;

int pf_option(char **argv, int *i, int argc)
{
    const char *o = argv[*i];
    if (*i + 1 >= argc)
        return -1;
    if (!strcmp(o, "-K")) {
        snprintf(g_kpath, 300, "%s/hostkey", argv[*i + 1]);
        snprintf(g_spath, 300, "%s/random_seed", argv[*i + 1]);
        g_key = g_kpath;
        g_seed = g_spath;
    } else if (!strcmp(o, "-S"))
        g_shadow = argv[*i + 1];
    else if (!strcmp(o, "-W"))
        g_passwd = argv[*i + 1];
    else if (!strcmp(o, "-s"))
        g_sh = argv[*i + 1];
    else
        return -1;
    (*i)++;
    return 0;
}

void pf_flush() { fflush(stdout); }

int pf_install() { return 0; }

int pf_listen(int port)
{
    struct sockaddr_in a;
    int s = socket(AF_INET, SOCK_STREAM, 0), one = 1;
    if (s < 0)
        return -1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (bind(s, (struct sockaddr *)&a, sizeof a) < 0 || listen(s, 1) < 0) {
        close(s);
        return -1;
    }
    return s;
}

int pf_accept(int l)                    // one at a time: the port closes while a client is served
{
    int c = accept(l, 0, 0);
    close(l);
    return c;
}

int pf_recv(int c, unsigned char *buf, int n)
{
    int k;
    if (n <= 0)
        return 0;
    k = recv(c, buf, n, MSG_DONTWAIT);
    if (k > 0)
        return k;
    if (k < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
        return 0;
    return -1;
}

int pf_send(int c, unsigned char *buf, int n)
{
    int k;
    while (n > 0) {
        k = send(c, buf, n, MSG_NOSIGNAL);
        if (k < 0 && errno == EINTR)
            continue;
        if (k <= 0)
            return -1;
        buf += k;
        n -= k;
    }
    return 0;
}

void pf_hangup(int c) { close(c); }

void pf_nap() { usleep(20000); }

void pf_yield() { sched_yield(); }

long pf_ticks()
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long)(t.tv_sec * 50 + t.tv_nsec / 20000000);
}

void pf_stir(unsigned char *pool)
{
    unsigned char b[32];
    int f = open("/dev/urandom", O_RDONLY), i;
    if (f >= 0) {
        if (read(f, b, 32) == 32)
            for (i = 0; i < 32; i++)
                pool[i] = pool[i] ^ b[i];
        close(f);
    }
}

int pf_shell(int uid)
{
    struct termios t;
    int fl;
    (void)uid;
    g_kid = forkpty(&g_pty, 0, 0, 0);
    if (g_kid < 0)
        return -1;
    if (g_kid == 0) {
        tcgetattr(0, &t);
        t.c_oflag &= ~OPOST;            // LF alone, as LinCPC's terminal gives it
        tcsetattr(0, TCSANOW, &t);
        setenv("TERM", "vt100", 1);
        setenv("PS1", "$ ", 1);
        execl(g_sh, g_sh, "-i", (char *)0);
        _exit(127);
    }
    fl = fcntl(g_pty, F_GETFL);
    fcntl(g_pty, F_SETFL, fl | O_NONBLOCK);
    return 0;
}

int pf_shell_out(unsigned char *buf, int n)
{
    int k = read(g_pty, buf, n), st;
    if (k > 0)
        return k;
    if (k < 0 && errno == EAGAIN) {
        if (waitpid(g_kid, &st, WNOHANG) == g_kid) {
            g_kid = 0;
            return -1;
        }
        return 0;
    }
    return -1;                          // (EIO: the shell has gone)
}

void pf_shell_in(int c)
{
    unsigned char b = c;
    if (write(g_pty, &b, 1) < 0) {
    }
}

void pf_shell_end()
{
    int st;
    if (g_pty >= 0)
        close(g_pty);
    g_pty = -1;
    if (g_kid > 0) {
        kill(g_kid, SIGHUP);
        waitpid(g_kid, &st, 0);
    }
    g_kid = 0;
}

int pf_load(const char *path, unsigned char *buf, int n)
{
    int f = open(path, O_RDONLY), k;
    if (f < 0)
        return -1;
    k = read(f, buf, n);
    close(f);
    return k;
}

int pf_save(const char *path, unsigned char *buf, int n)
{
    int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600), k;
    if (f < 0)
        return -1;
    k = write(f, buf, n);
    close(f);
    return k == n ? 0 : -1;
}
