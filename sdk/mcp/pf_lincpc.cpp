// pf_lincpc.cpp - mcpd on LinCPC: the M4 Board's sockets, the screen and the keys through the kernel's requests
// GFX_LOOK to GFX_PUSH (src/k2/gfxmore.asm), files.
//
// What GFX_LOOK gives are addresses: LOW, the kernel's first 16K, is in every program's sight, so what
// the kernel knows of the screen and the terminals is read where it lies. What is in a bank (the screen itself, a
// console's characters) comes 80 bytes at a time by GFX_READ.

#include "look.h"
static const char *g_tools = "/usr/share/mcp/tools.json";

int pf_option(char **argv, int *i, int argc) { return -1; }

int pf_start()
{
    char b[2 * L_N];                    // (the stack: the kernel writes to private memory only)
    if (geteuid()) {
        puts("mcpd: only root may run it");
        return -1;
    }
    if (gfx_sys(GFX_LOOK, b, 0, 0) < 0) {
        puts("mcpd: it needs base 0.9.9 and a RAM expansion");
        return -1;
    }
    memcpy(g_at, b, sizeof b);
    memset(b, 0, sizeof b);             // (a key that an mcpd held when it was ended is let go)
    pf_key(b, 255, 0);
    return 0;
}

int pf_install()                        // a line in /etc/svctab, unless there is one
{
    char *b = g_body;
    int n = pf_load("/etc/svctab", b, BODY), i, f;
    if (n < 0)
        n = 0;
    b[n] = 0;
    for (i = 0; i < n; i++)
        if ((i == 0 || b[i - 1] == '\n') && memcmp(b + i, "mcp:", 4) == 0)
            return 0;
    f = open("/etc/svctab", O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (f < 0)
        return -1;
    if (n && b[n - 1] != '\n')
        write(f, "\n", 1);
    write(f, "mcp:/usr/bin/mcpd\n", 18);
    close(f);
    return 0;
}

// ---- the network ----
// The board makes the socket that listens the connection, so there is a new one for every
// client; the port may be free only a moment after the last one has gone (patient).
int pf_listen(int port, int patient)
{
    int s, tries = patient ? 10 : 1;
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

int pf_take(int l)
{
    socktimeout(l, 1);                  // (not at all: the board goes on waiting for the client by itself)
    if (accept(l) < 0)
        return errno == ETIMEDOUT ? -1 : -2;
    socktimeout(l, 500);                // ten seconds without a byte, and the client is given up
    ioctl(l, SIOCSWTIMEO, 31);
    return l;
}

int pf_recv(int c, char *buf, int n) { return read(c, buf, n); }

int pf_send(int c, const char *buf, int n)
{
    int k;
    while (n > 0) {
        k = write(c, buf, n);
        if (k <= 0)
            return -1;
        buf += k;
        n -= k;
    }
    return 0;
}

void pf_hangup(int c) { close(c); }
void pf_nap(int n) { msleep(20 * n); }
void pf_sleep(int ms)
{
    while (ms > 0) {
        msleep(ms > 200 ? 200 : ms);
        ms -= 200;
        watch();
    }
}

// ---- files ----
int pf_load(const char *path, char *buf, int n)
{
    int f = open(path, O_RDONLY, 0), k, got = 0;
    if (f < 0)
        return -1;
    while (got < n) {
        k = read(f, buf + got, n - got);
        if (k <= 0)
            break;
        got += k;
    }
    close(f);
    return got;
}

int pf_save(const char *path, const char *text)
{
    int f = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600), n = strlen(text), k;
    if (f < 0)
        return -1;
    k = write(f, text, n);
    close(f);
    chmod(path, 0600);
    return k == n ? 0 : -1;
}

static int g_tfd = -1;
int tools_read(char *b, int n, int at)
{
    if (!at) {
        if (g_tfd >= 0)
            close(g_tfd);
        g_tfd = open(g_tools, O_RDONLY, 0);
    }
    if (g_tfd < 0)
        return 0;
    n = read(g_tfd, b, n);
    if (n <= 0) {
        close(g_tfd);
        g_tfd = -1;
    }
    return n;
}

// A CPC has no source of randomness. What there is: when things happen, how far a loop gets before the next
// tick, the clock, how long the system has run (sshd's way, pf_lincpc.cpp there).
static u32 g_noise;
u16 pf_noise()
{
    struct lc_time t;
    int i, s;
    u16 n;
    long j;
    if (!g_noise) {
        gettime(&t);
        g_noise = t.second * 251 + t.minute * 59 + t.hour + getpid() * 7;
        g_noise = g_noise * 69069 + uptime(&s) + s * 60;
    }
    for (i = 0; i < 2; i++) {
        j = jiffies();
        for (n = 0; jiffies() == j; n++)
            ;
        g_noise = (g_noise ^ n) * 69069 + (u16)j + 1;
        g_noise ^= g_noise >> 13;
    }
    return g_noise >> 16;
}

#include "look.cpp"
