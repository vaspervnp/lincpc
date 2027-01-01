// pf_lincpc.cpp - sshd's platform on LinCPC: the M4 Board's sockets, a remote terminal of the
// system's (as telnetd has it), files, and the randomness of a machine that has no source of it.
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>

int g_pts = -1, g_pfd = -1, g_pid;

int pf_option(char **argv, int *i, int argc)
{
    return -1;
}

void pf_flush()
{
}

// the package's install (cpk runs "sshd --install"): a line in /etc/svctab, for
// "service sshd start", unless there is one
int pf_install()
{
    char b[1024];
    int n = pf_load("/etc/svctab", (unsigned char *)b, 1023), i, f;
    if (n < 0)
        n = 0;
    b[n] = 0;
    for (i = 0; i < n; i++)
        if ((i == 0 || b[i - 1] == '\n') && memcmp(b + i, "sshd:", 5) == 0)
            return 0;
    f = open("/etc/svctab", O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (f < 0)
        return -1;
    if (n && b[n - 1] != '\n')
        write(f, "\n", 1);
    write(f, "sshd:/usr/bin/sshd\n", 19);
    close(f);
    return 0;
}

// The M4 Board turns the socket that listens into the connection, so there is a new one for
// every client; the port is free again only a moment after a client has gone.
int pf_listen(int port)
{
    int s, tries = 10;
    while (tries--) {
        s = socket(SOCK_STREAM);
        if (s >= 0) {
            if (bind(s, port) == 0 && listen(s) == 0)
                return s;
            close(s);
        }
        if (tries)
            sleep(1);
    }
    return -1;
}

int pf_accept(int l)
{
    socktimeout(l, 0);
    if (accept(l) < 0)
        return -1;
    // A board may not say that the connection was reset (1984 does not): the bytes that waited are gone, and a read of them, or
    // a write that nobody takes, would never come back (item 240). So a read does not wait (pf_recv looks first), and a write
    // half a minute
    socktimeout(l, 1);
    ioctl(l, SIOCSWTIMEO, 94);
    return l;
}

int pf_recv(int c, unsigned char *buf, int n)
{
    int k = sockavail(c), s;
    if (k > 0) {
        if (k > n)
            k = n;
        if (k <= 0)
            return 0;
        k = read(c, (char *)buf, k);
        return k < 0 ? -1 : k;
    }
    s = ioctl(c, 0, 0);                 // the socket's state: 0 open, 2 sending, 3 closed, 240 on: errors
    return s < 0 || s == 3 || s >= 240 ? -1 : 0;
}

int pf_send(int c, unsigned char *buf, int n)
{
    int k;
    while (n > 0) {
        k = write(c, (char *)buf, n);
        if (k <= 0)
            return -1;
        buf += k;
        n -= k;
    }
    return 0;
}

void pf_hangup(int c)
{
    close(c);
}

void pf_nap()
{
    msleep(20);
}

void pf_yield()
{
    msleep(0);                          // (the kernel's yield)
}

long pf_ticks()
{
    return jiffies();
}

// A CPC has no source of randomness. What there is: when things happen (the jiffies), how far
// a loop gets before the next interrupt (the CPU against the 300 Hz of the gate array, which
// drift apart), how long the system has run, which process this is. It is stirred into the
// pool with SHA-256, with the seed file of the last time (sshd.cpp) underneath.
void pf_stir(unsigned char *pool)
{
    struct sha256 s;
    unsigned char b[24];
    long t;
    unsigned n;
    int i, sec;
    for (i = 0; i < 8; i++) {
        t = jiffies();
        n = 0;
        while (jiffies() == t)
            n++;
        b[2 * i] = n;
        b[2 * i + 1] = n >> 8;
    }
    t = jiffies();
    put32(b + 16, t);
    n = uptime(&sec);
    b[20] = n;
    b[21] = sec;
    b[22] = getpid();
    b[23] = n >> 8;
    sha256_init(&s);
    sha256_add(&s, pool, 32);
    sha256_add(&s, b, 24);
    sha256_done(&s, pool);
}

// a login on a remote terminal: getty there, with the uid, runs login -f, which starts the user's
// shell in their home (init does the same for a window's terminal)
int pf_shell(int uid)
{
    char dev[12], args[16], fds[4];
    g_pts = ptyopen();
    if (g_pts < 0)
        return -1;
    strcpy(dev, "/dev/pts");
    itoa(g_pts, dev + 8);
    g_pfd = open(dev, O_RDWR, 0);
    if (g_pfd < 0) {
        ptyclose(g_pts);
        return -1;
    }
    strcpy(args, dev + 5);
    strcat(args, " ");
    itoa(uid, args + strlen(args));
    fds[0] = fds[1] = fds[2] = 255;     // getty opens the terminal itself
    fds[3] = 1;                         // in a process group of its own
    g_pid = spawnfd("/sbin/getty", args, fds);
    if (g_pid < 0) {
        pf_shell_end();
        return -1;
    }
    return 0;
}

int pf_shell_out(unsigned char *buf, int n)
{
    int k = ptyread(g_pfd, (char *)buf, n);
    if (k > 0)
        return k;
    if (g_pid > 0 && waitpid(g_pid, WNOHANG) != 0) {
        g_pid = 0;
        return -1;
    }
    return 0;
}

void pf_shell_in(int c)
{
    ioctl(g_pfd, TIOCSTI, c);
}

void pf_shell_end()                     // what still runs on the terminal is hung up
{
    if (g_pfd >= 0)
        close(g_pfd);
    if (g_pts >= 0)
        ptyclose(g_pts);
    if (g_pid > 0)
        waitpid(g_pid, WNOHANG);
    g_pfd = g_pts = -1;
    g_pid = 0;
}

int pf_load(const char *path, unsigned char *buf, int n)
{
    int f = open(path, O_RDONLY, 0), k, got = 0;
    if (f < 0)
        return -1;
    while (got < n) {
        k = read(f, (char *)buf + got, n - got);
        if (k <= 0)
            break;
        got += k;
    }
    close(f);
    return got;
}

int pf_save(const char *path, unsigned char *buf, int n)
{
    int f, k;
    mkdir("/etc/ssh", 0700);            // (there already, most times)
    f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (f < 0)
        return -1;
    k = write(f, (char *)buf, n);
    close(f);
    chmod(path, 0600);
    return k == n ? 0 : -1;
}
