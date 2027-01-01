// look.cpp - the screen, the keys and the mouse through the kernel's requests: for mcpd (pf_lincpc.cpp) and
// for webscreen (sdk/webscreen). look.h has the addresses; g_at is filled when the program starts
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
