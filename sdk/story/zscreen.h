// zscreen.h - the screen and the keys of a story (sdk/story/story.cpp)
//
// A story has two windows: an upper one whose lines stand still (the status line, a menu, a quotation) and a lower one that
// scrolls. The console scrolls whole, so the upper lines are kept here (ub) and written again when a key is waited for, if
// they have changed or have moved: that is once a turn, not once a line.
#ifndef __LINCPC__
#define ioctl pc_ioctl
#endif
enum { MAXC = 80, MAXR = 32, HIST = 5, HLEN = 48 };
int cols = 80, rows = 25;               // the terminal's
int plain;                              // no terminal: the text of the lower window alone
int keys;                               // where the keys come from
char *ub;                               // the upper lines, g_ubrows of cols bytes each; bit 7: inverse
int g_ubrows;
char ud[MAXR];                          // which of them are to be written
int top;                                // how many they are, the status line of version 3 with them
int win, cy, cx;                        // the window that is written to; the upper one's cursor
int lr, lc;                             // the lower one's: row (of the screen) and column
int used;                               // its lines since the last key
char wb[172];                           // the word that is being written: bytes, and columns
int wn, wc, g_buf = 1;
int style;                              // 1: inverse
char hist[HIST][HLEN];                  // the last lines typed
int g_bad;
int g_eof;                              // the keys have ended
int g_log = -1;                         // the transcript (output stream 2)

void at(int r, int c)
{
    o_text("\x1b[");
    o_int(r + 1);
    o_text(";");
    o_int(c + 1);
    o_text("H");
}

void show_top()                         // the upper lines that have changed; the cursor back in the lower window
{
    int any = 0;
    for (int r = 0; r < top; r++) {
        if (!ud[r])
            continue;
        ud[r] = 0;
        any = 1;
        at(r, 0);
        char *p = ub + r * cols, *e = p + cols, *q;
        int inv = 0;
        char b[MAXC + 1];
        while (p < e) {
            if ((*p & 128) != inv) {
                inv ^= 128;
                o_text(inv ? "\x1b[7m" : "\x1b[0m");
            }
            for (q = b; p < e && (*p & 128) == inv; )
                *q++ = *p++ & 127;
            o_put(b, q - b);
        }
        if (inv)
            o_text("\x1b[0m");
    }
    if (any)
        at(lr, lc);
    if (any && style)
        o_text("\x1b[7m");
}

int key_in(int ticks)                   // a byte of the keyboard, waiting so many fiftieths (-1: for ever): -1 none, -2 no more
{
    char c;
    int r;
    if (ticks < 0) {
        ttymode(keys, 0);
        r = read(keys, &c, 1);
        return r == 1 ? c & 255 : -2;
    }
    ttymode(keys, 1 << TL_NDELAY);
    for (;;) {
        r = read(keys, &c, 1);
        if (r == 1)
            return c & 255;
        if (ticks <= 0)
            return -1;
        msleep(40);
        ticks -= 2;
    }
}

int key_of(int ticks)                   // a key as a story has it: 13, 8 (DEL), 129-132 the cursor keys; -1, -2 as above
{
    int c = key_in(ticks);
    if (c == 27 && !plain) {            // (in a window of the desktop a cursor key comes a byte at a time)
        c = key_in(10);
        if (c != '[')
            return 27;
        c = key_in(10);
        return c == 'A' ? 129 : c == 'B' ? 130 : c == 'D' ? 131 : c == 'C' ? 132 : 0;
    }
    if (c == 3 && !plain) {             // (CTRL+C: the end, at once)
        g_eof = 1;
        return -2;
    }
    if (c == 10)
        return 13;
    return c == 127 ? 8 : c;
}

void more()
{
    show_top();
    o_text("[MORE]");
    o_flush();
    if (key_of(-1) < -1)
        g_over = 1;
    o_text("\r      \r");
    used = 0;
}

void lnl()                              // the lower window's next line
{
    o_put("\n", 1);
    lc = 0;
    if (plain)
        return;
    if (lr < rows - 1)
        lr++;
    else
        memset(ud, 1, top);             // (all moved up, those too)
    if (++used >= rows - top - 1)
        more();
}

void wflush()                           // the word gathered, on this line or the next
{
    if (!wn)
        return;
    if (!plain && lc + wc > cols - 1)
        lnl();
    o_put(wb, wn);
    lc += wc;
    wn = wc = 0;
}

void lout(int c)                        // a character in the lower window: ASCII, 13
{
    if (c == 13) {
        wflush();
        lnl();
    } else if (c == ' ') {
        wflush();
        if (plain || lc < cols - 1) {
            o_put(" ", 1);
            lc++;
        }
    } else {
        wb[wn++] = c;
        if (++wc >= (plain ? 80 : cols - 1) || !g_buf)
            wflush();
    }
}

void lutf(int c)                        // a Greek letter or the like there: its two bytes, one column
{
    wb[wn++] = 0xC0 | c >> 6;
    wb[wn++] = 0x80 | c & 63;
    if (++wc >= 79 || !g_buf)
        wflush();
}

void uout(int c)                        // in the upper window
{
    if (c == 13) {
        cy++;
        cx = 0;
        return;
    }
    if (cy < top && cx < cols && cy >= 0 && cx >= 0 && !plain) {
        ub[cy * cols + cx] = c | (style & 1 ? 128 : 0);
        ud[cy] = 1;
    }
    cx++;
}

void blank_top(int from, int to)
{
    if (to > from && !plain) {
        memset(ub + from * cols, ' ', (to - from) * cols);
        memset(ud + from, 1, to - from);
    }
}

void set_style(int s)
{
    wflush();
    if (s == style)
        return;
    style = s;
    if (!plain && !win)
        o_text(s ? "\x1b[7m" : "\x1b[0m");
}

void split(int n)                       // the upper window has n lines (the status line not counted)
{
    n += g_ver == 3;
    if (n > rows - 1)
        n = rows - 1;
    if (n > g_ubrows)
        n = g_ubrows;
    if (plain)
        return;
    wflush();
    if (n < top)
        show_top();                     // (a quotation: written in lines that the window gives up at once; it stays to be read)
    else {
        blank_top(top, n);
        if (g_ver > 3)                  // (what stands there stays until something is written over it)
            memset(ud + top, 0, n - top);
    }
    top = n;
    if (lr < top) {
        lr = top;
        lc = 0;
        at(lr, lc);
    }
    if (cy >= top)
        cy = cx = 0;
}

void clear()                            // all of it
{
    wflush();
    used = 0;
    if (plain)
        return;
    o_text("\x1b[0m\x1b[2J");
    blank_top(0, top);
    lr = top;
    lc = 0;
    at(lr, lc);
    if (style)
        o_text("\x1b[7m");
}

void erase(int w)
{
    if (w == -1) {
        split(0);
        win = 0;
    }
    if (w == 1) {
        blank_top(0, top);
        cy = cx = 0;
    } else
        clear();
}

void screen_open()
{
    char info[64];
    int tty = ioctl(1, TIOCGTTY, 0);
    plain = !isatty(1);
    if (!plain) {
        keys = open("/dev/tty", O_RDONLY, 0);
        if (keys < 0)
            keys = 0;
        if (tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0 && info[2] > 4 && info[1] > 20) {
            cols = info[1] > MAXC ? MAXC : info[1];
            rows = info[2];
        }
    }
}

void screen_close()
{
    if (style)
        set_style(0);
    wflush();
    show_top();
    if (!plain) {                       // (the desktop takes the screen back behind a program)
        if (!g_eof) {
            o_text(lc ? "\n[A key ends it]" : "[A key ends it]");
            o_flush();
            key_of(-1);
        }
        o_text("\n");
    }
    o_flush();
    if (!plain)
        ttymode(keys, COOKED);
    if (g_log >= 0)
        close(g_log);
}

// ---- a line of the player's -----------------------------------------------------------------------
int timer();                            // zmachine.h: the story's routine that is called meanwhile: 1, it wants no more of it
int ends(int c);                        // this key ends a line too (version 5)

void rub(int n)                         // the last n letters away
{
    for (; n > 0; n--) {
        o_text("\b \b");
        lc--;
    }
}

int line_in(char *b, int max, int n, int ticks)         // into b, which has n letters already; the key that ended it, 0: the timer, -2: no more
{
    int c, h = -1, room = cols - 1 - lc + n, left = ticks;
    wflush();
    show_top();
    o_flush();
    used = 0;
    if (!plain && max > room)
        max = room;                     // (one line of the screen)
    for (;;) {
        c = key_of(ticks ? left < 5 ? left : 5 : -1);
        if (c == -1) {                  // (time has passed)
            left -= 5;
            if (left <= 0) {
                left = ticks;
                if (timer())
                    return 0;
                show_top();
                o_flush();
            }
            continue;
        }
        if (c == -2) {
            if (!n || g_eof)
                return -2;
            g_eof = 1;
            c = 13;                     // (a file's last line, with no end)
        }
        if (c == 13) {
            b[n] = 0;
            if (plain) {
                o_put(b, n);
                o_put("\n", 1);
            } else {
                lnl();
                used = 0;
                if (n && n < HLEN && strcmp(b, hist[0])) {
                    memmove(hist[1], hist[0], (HIST - 1) * HLEN);
                    strcpy(hist[0], b);
                }
            }
            return 13;
        }
        if (ends(c)) {
            b[n] = 0;
            return c;
        }
        if (c == 8 && n) {
            n--;
            if (!plain)
                rub(1);
        } else if (c == 21) {           // (CTRL+U: all of it)
            rub(n);
            n = 0;
        } else if (c == 129 || c == 130) {      // the lines before
            int k = h + (c == 129 ? 1 : -1);
            if (k >= HIST || k >= 0 && !hist[k][0] || k < -1)
                continue;
            rub(n);
            h = k;
            strcpy(b, k < 0 ? "" : hist[k]);
            n = strlen(b);
            if (n > max)
                n = max;
            o_put(b, n);
            lc += n;
        } else if (c >= 32 && c < 127 && n < max) {
            b[n++] = c;
            if (!plain) {
                char t[2];
                t[0] = c;
                o_put(t, 1);
                lc++;
            }
        }
        o_flush();
    }
}
