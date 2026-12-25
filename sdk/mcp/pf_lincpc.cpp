// pf_lincpc.cpp - mcpd on LinCPC: the M4 Board's sockets, the screen and the keys through the kernel's requests
// GFX_LOOK to GFX_PUSH (src/k2/gfxmore.asm), files.
//
// What GFX_LOOK gives are addresses: LOW, the kernel's first 16K, is in every program's sight, so what
// the kernel knows of the screen and the terminals is read where it lies. What is in a bank (the screen itself, a
// console's characters) comes 80 bytes at a time by GFX_READ.

enum { L_SHOWN, L_SCREEN, L_TERMS, L_LANG, L_KEYS, L_MOUSE, L_COUNTS, L_SEEN, L_N };
static u16 g_at[L_N];
enum { T_FLAGS = 0, T_H = 2, T_X = 5, T_Y = 6, T_BUF = 8, T_IQH = 14, T_IQT = 15, T_BIDX = 31 };        // a terminal (defs.asm)
static const char *g_tools = "/usr/share/mcp/tools.json";

static int peek(int what, int at) { return *(char *)(g_at[what] + at); }
static u16 peek2(int what, int at) { return *(u16 *)(g_at[what] + at); }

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

// ---- the screen ----
static void bank(u16 page, u16 at, char *to)    // 80 bytes; page: a bank's number x 256 (0: the screen's, 1: kernel bank 1)
{
    gfx_sys(GFX_READ, to, page + (at >> 8), at & 255);
}

static int g_scroll, g_scrbank;

void pf_screen(Screen *s)
{
    s->shown = peek(L_SHOWN, 0);
    s->drawn = peek(L_SCREEN, 7);
    s->mode = 2;
    memset(s->ink, 0x54, 17);
    s->ink[1] = 0x4B;                   // (the consoles': white on black)
    g_scroll = peek2(L_SCREEN, 0);
    g_scrbank = peek(L_SCREEN, 3);
    if (s->drawn) {
        s->mode = peek(L_SCREEN, 10);
        g_scroll = peek2(L_SCREEN, 11);
        memcpy(s->ink, (char *)(g_at[L_SCREEN] + 13), 17);
    }
}

void pf_line(int y, char *to)
{
    char b[80];
    u16 row = (y >> 3) * 80 + g_scroll & 0x7FF, line = (y & 7) << 11;
    if (!g_scrbank) {                   // (the screen in base RAM page 3: no kernel with GFX_LOOK has it there)
        memset(to, 0, 80);
        return;
    }
    bank(0, line + row, to);
    if (row > 2048 - 80) {              // a scrolled screen goes on at the start of its 2K
        bank(0, line, b);
        row = 2048 - row;
        memcpy(to + row, b, 80 - row);
    }
}

static char *g_term;                    // the terminal that is read,
static u16 g_tpage, g_tat;              // where its characters are,
static int g_ring;                      // and which of their rows is the first
static u16 g_cps[40];                   // code points of the languages' glyphs, from number
static int g_cpfrom = -1;               // g_cpfrom on

int pf_text(int tty, int *x, int *y)
{
    char b[80];
    g_term = (char *)(g_at[L_TERMS] + 32 * tty);
    if (!(g_term[T_FLAGS] & 1))
        return -1;
    g_tpage = g_term[T_BIDX] << 8;
    g_tat = *(u16 *)(g_term + T_BUF) - 0x4000;
    bank(g_tpage, g_tat + 127, b);
    g_ring = b[0];
    *x = g_term[T_X];
    *y = g_term[T_Y];
    g_cpfrom = -1;
    return 0;
}

static u16 glyph(int n)                 // the character of glyph n of the language module (src/lang/kmod.asm)
{
    char b[80];
    u16 page = peek2(L_LANG, 4), base = peek2(L_LANG, 1), at;
    if (!peek(L_LANG, 0))
        return '?';
    if (g_cpfrom < 0 || n < g_cpfrom || n >= g_cpfrom + 40) {
        g_cpfrom = n;
        at = 19;                        // how many there are, and where their code points are
        bank(page, at, b);
        at = *(u16 *)(b + 2) - base + 2 * n;
        bank(page, at, b);
        memcpy(g_cps, b, 80);
    }
    return g_cps[n - g_cpfrom];
}

void pf_row(int row, u16 *to)
{
    char *b = g_body + 160, *x = b + 80;        // (`to` is in front of them)
    int i, h = g_term[T_H];
    u16 at;
    row += g_ring;
    if (row >= h)
        row -= h;
    at = g_tat + 128 + row * 80;
    bank(g_tpage, at, b);
    memset(x, 0, 80);
    if (peek(L_LANG, 3))                // second bytes: which of them are no ASCII
        bank(g_tpage, at + h * 80, x);
    for (i = 0; i < 80; i++) {
        to[i] = b[i] & 127;
        if (x[i])
            to[i] = glyph((x[i] - 1 << 7) + to[i]);
    }
}

// ---- the keyboard ----
static char *keys_term()                // the terminal that gets the keys, or 0
{
    int t = peek(L_SHOWN, 3);
    return t == 255 ? 0 : (char *)(g_at[L_TERMS] + 32 * t);
}

static int waiting(char *t)             // characters in its queue
{
    return t[T_IQH] - t[T_IQT] & 63;
}

// until nothing runs but this program, for so many jiffies at most: what was typed or clicked has had its effect.
// (a program that waits for the disc or for the time to pass counts as one that does not run)
void pf_settle(int most)
{
    char p[64];
    int i, still = 0, me = getpid();
    long end = jiffies() + most;
    while (still < 2 && jiffies() < end) {
        msleep(40);
        watch();
        still++;
        for (i = 0; i < 24; i++)
            if (sysinfo(SI_PROC, i, p) >= 0 && (p[0] == 1 || p[0] == 2) && p[1] != me) {
                still = 0;
                break;
            }
    }
}

static int g_burst;                     // characters since the last wait

int pf_type(int c)
{
    char *t = keys_term();
    int drawn = peek(L_SCREEN, 7), room = drawn ? 1 : 40, i, n, last = 99;
    if (!t)
        return -1;
    // a shell takes what the queue holds. The desktop passes the keys on to a window's program, and
    // drops them when more than ten wait for it: so it gets eight, and the next ones when all is still
    if (!drawn || ++g_burst == 9) {
        g_burst = 1;
        for (i = 0; (n = waiting(t)) >= room; i++) {
            if (n != last) {
                last = n;
                i = 0;
            } else if (i == 250)
                return 1;
            msleep(20);
        }
        if (drawn)
            pf_settle(100);
    }
    return gfx_sys(GFX_TYPE, 0, 0, c);
}

void pf_typed()
{
    char *t = keys_term();
    int i;
    for (i = 0; i < 100 && (peek(L_KEYS, 0) != peek(L_KEYS, 1) || t && waiting(t)); i++)
        msleep(20);
}

void pf_key(const char *down, int key, int mods) { gfx_sys(GFX_PUSH, down, mods, key); }

int pf_keyseen()
{
    char b[80];
    bank(0x100, g_at[L_SEEN] - 0x4000, b);
    return b[0];
}

// ---- the mouse ----
static int counts(int what)             // 0: counts that the program has not taken yet, 1: buttons it has not
{
    char b[80];
    bank(0x100, g_at[L_COUNTS] - 0x4000, b);
    return what ? b[5] : b[0] | b[1] | b[2] | b[3];
}

int pf_pointer(int *x, int *y)
{
    if (peek(L_SCREEN, 7))
        return 1;
    if (!peek(L_MOUSE, 6))
        return 0;
    *x = peek(L_MOUSE, 8);
    *y = peek(L_MOUSE, 9);
    return 2;
}

static int step(int d) { return d > 100 ? 100 : d < -100 ? -100 : d; }

int pf_mouse(int dx, int dy, int buttons)
{
    int moved = dx || dy, sx, sy, i;
    do {
        sx = step(dx);
        sy = step(dy);
        dx -= sx;
        dy -= sy;
        gfx_sys(GFX_POINT, (char *)sx, -sy, buttons);
        for (i = 0; i < 50 && peek(L_MOUSE, 0); i++)    // (the next tick takes them, as the mouse's own)
            msleep(20);
    } while (dx || dy);
    if (!moved || !peek(L_SCREEN, 7))
        return 0;
    for (i = 0; i < 200; i++) {
        if (!counts(0))
            return 0;
        msleep(20);
    }
    return -1;
}

int pf_released()
{
    int i;
    for (i = 0; i < 200 && peek(L_SCREEN, 7); i++) {
        if (!counts(1))
            return 0;
        msleep(20);
    }
    return 0;
}
