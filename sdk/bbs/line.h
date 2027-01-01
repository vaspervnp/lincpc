// line.h - the line to a caller (plan item 259): a telnet connection, or a terminal of ours
//
// Text goes out with put: in UTF-8 as it is, or for a terminal that has only ASCII with Greek in Latin letters; a page at a
// time. What the other side says of itself (telnet's IAC) is taken out of what it types.
#ifndef BBS_LINE_H
#define BBS_LINE_H

#ifdef __LINCPC__
#pragma everypart say title yes item code
#endif

enum { L_OUT = 250 };
int l_net;                              // telnet; else a terminal of this machine's
int l_ansi, l_utf8 = 1, l_rows = 24, l_cols = 80;
int l_gone;                             // the line is down
int l_binary;                           // the other side sends its bytes as they are (telnet's option 0)
int l_row;                              // lines since the last stop
int l_skip;                             // the rest of this is not to be seen
long l_end;                             // the tick at which the call is over, 0: never
char l_out[L_OUT + 4], l_in[250];
int l_on, l_ix, l_n;
int l_st, l_verb;                       // where we are in an IAC
int l_wait;                             // our terminal waits for a key

void flush()
{
    char *p = l_out;
    int k;
    while (l_on && !l_gone) {
        k = write(1, p, l_on);
        if (k <= 0)
            l_gone = 1;
        else {
            p += k;
            l_on -= k;
        }
    }
    l_on = 0;
}

void raw(int c)                         // a byte as it is
{
    if (l_on >= L_OUT)
        flush();
    l_out[l_on++] = c;
    if (l_net && (c & 255) == 255)
        l_out[l_on++] = c;
}

void option(int verb, int what)
{
    if (l_on >= L_OUT - 2)
        flush();
    l_out[l_on++] = 255;
    l_out[l_on++] = verb;
    l_out[l_on++] = what;
}

int l_read(int ticks)                   // a byte of the line: -1 none has come in that time, -2 there is no line
{
    if (l_ix < l_n)
        return l_in[l_ix++] & 255;
    l_ix = l_n = 0;
    if (l_gone)
        return -2;
    if (l_net) {
        socktimeout(0, ticks > 0 ? ticks : 1);
        l_n = read(0, l_in, sizeof l_in);
        if (l_n <= 0) {
            if (l_n == 0 || errno != ETIMEDOUT)
                l_gone = 1;
            l_n = 0;
            return l_gone ? -2 : -1;
        }
        return l_in[l_ix++] & 255;
    }
#ifdef __LINCPC__
    if (l_wait != (ticks >= 500)) {     // (a long wait sleeps until a key: looking again and again slows the other lines)
        l_wait = ticks >= 500;
        ttymode(0, l_wait ? 0 : 1 << TL_NDELAY);
    }
#endif
    for (;;) {
        l_n = read(0, l_in, sizeof l_in);
        if (l_n > 0)
            return l_in[l_ix++] & 255;
        l_n = 0;
        if (ticks <= 0)
            return -1;
        msleep(40);
        ticks -= 2;
    }
}

int byte(int ticks)                     // the same, telnet's own taken out
{
    int c;
    for (;;) {
        c = l_read(ticks);
        if (c < 0 || !l_net)
            return c;
        switch (l_st) {
        case 0:
            if (c != 255)
                return c;
            l_st = 1;
            break;
        case 1:
            l_st = 0;
            if (c == 255)
                return c;
            if (c == 250)
                l_st = 3;
            else if (c > 250) {
                l_verb = c;
                l_st = 2;
            }
            break;
        case 2:
            l_st = 0;
            if (c == 0)                 // binary: what it does with its own
                l_binary = l_verb == 251;
            else if (l_verb == 251 && c != 3)           // WILL: no, thank you; DO: we do not (but 1 and 3, which were ours)
                option(254, c);
            else if (l_verb == 253 && c != 1 && c != 3)
                option(252, c);
            break;
        case 3:
            if (c == 255)
                l_st = 4;
            break;
        case 4:
            l_st = c == 240 ? 0 : 3;
            break;
        }
    }
}

int some(char *to, int n, int ticks)    // n bytes of the line, or as many as come: how many (a file's blocks: what has come at once)
{
    int k = 0, c, m;
    while (k < n) {
        if (!l_st && l_ix < l_n) {
            m = l_n - l_ix;
            if (m > n - k)
                m = n - k;
            char *p = l_net ? (char *)memchr(l_in + l_ix, 255, m) : 0;
            if (p)
                m = p - (l_in + l_ix);
            if (m) {
                memcpy(to + k, l_in + l_ix, m);
                k += m;
                l_ix += m;
                continue;
            }
        }
        c = byte(ticks);
        if (c < 0)
            break;
        to[k++] = c;
    }
    return k;
}

void raws(const char *s, int n)         // n bytes as they are
{
    for (; n; n--)
        raw(*s++);
}

// ---- text goes out -----------------------------------------------------------------------------------------------
// a letter that is not of ASCII, for who has only that: Greek as it is written with Latin letters
const char *l_cap = "A\0B\0G\0D\0E\0Z\0H\0TH\0I\0K\0L\0M\0N\0KS\0O\0P\0R\0S\0S\0T\0Y\0F\0X\0PS\0W\0";

void latin(unsigned u)
{
    const char *p = l_cap;
    int low = 0, k;
    if (u >= 0x3AC && u <= 0x3AF)       // with accents
        u = u == 0x3AC ? 0x3B1 : u == 0x3AD ? 0x3B5 : u == 0x3AE ? 0x3B7 : 0x3B9;
    else if (u >= 0x386 && u <= 0x38F)
        u = u == 0x386 ? 0x391 : u == 0x388 ? 0x395 : u == 0x389 ? 0x397 : u == 0x38A ? 0x399 : u == 0x38C ? 0x39F : u == 0x38E ? 0x3A5 : 0x3A9;
    else if (u == 0x3CC) u = 0x3BF;
    else if (u == 0x3CD || u == 0x3CB || u == 0x3B0) u = 0x3C5;
    else if (u == 0x3CE) u = 0x3C9;
    else if (u == 0x3CA || u == 0x390) u = 0x3B9;
    if (u >= 0x3B1 && u <= 0x3C9) {
        low = 32;
        u -= 32;
    }
    if (u < 0x391 || u > 0x3A9) {
        raw(u == 0xA0 ? ' ' : '?');
        return;
    }
    for (k = u - 0x391; k; k--)
        p += strlen(p) + 1;
    for (; *p; p++)
        raw(*p + low);
}

int key();

void more()                             // a page is full
{
    int c;
    l_row = 0;
    if (l_skip)
        return;
    raw('-'); raw('-');
    raw(' ');
    for (const char *s = "RETURN goes on, Q stops"; *s; s++)
        raw(*s);
    c = key();
    raw(13);
    for (int k = 0; k < 30; k++)
        raw(' ');
    raw(13);
    if (c == 'q' || c == 'Q' || c == 3)
        l_skip = 1;
}

void put(const char *s)
{
    unsigned u;
    int c;
    for (; *s && !l_gone && !l_skip; s++) {
        c = *s & 255;
        if (c == '\n') {
            raw(13);
            raw(10);
            if (++l_row >= l_rows - 1)
                more();
        } else if (c < 128 || l_utf8)
            raw(c);
        else if (c >= 0xC0) {
            u = c >= 0xE0 ? c & 15 : c & 31;
            while ((s[1] & 0xC0) == 0x80)
                u = u << 6 | (*++s & 63);
            latin(u);
        }
    }
}

char l_msg[170], l_tit[62];

void say_() { put(l_msg); }

void say(const char *s)                 // a text of the program's own (it stays with the code that says it)
{
    strcpy(l_msg, s);
    say_();
}

void num(long n)
{
    char t[12];
    int k = 11;
    t[k] = 0;
    do {
        t[--k] = '0' + (int)(n % 10);
        n /= 10;
    } while (n);
    put(t + k);
}

int wide(const char *s)                 // its columns
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void column(const char *s, int n)       // s, and blanks up to column n of it
{
    put(s);
    for (n -= wide(s); n > 0; n--)
        say(" ");
}

void code(const char *s)                // ESC [ and s, for who has that
{
    if (!l_ansi)
        return;
    raw(27);
    raw('[');
    for (; *s; s++)
        raw(*s);
}

void clear()
{
    l_row = l_skip = 0;
    if (l_ansi) {
        code("2J");
        code("H");
    } else
        say("\n");
}

void title_()
{
    clear();
    code("7m");
    say(" ");
    put(l_tit);
    say(" ");
    code("m");
    say("\n\n");
}

void title(const char *s)
{
    strcpy(l_tit, s);
    title_();
}

// ---- and what is typed -------------------------------------------------------------------------------------------
enum { IDLE = 15000 };                  // five minutes

int key()                               // the next one: a byte; CR for RETURN, 8 for DEL; 0: the line is down
{
    int c, left = IDLE;
    flush();
    for (;;) {
        c = byte(500);
        if (c == -2)
            return 0;
        if (c == -1) {
            left -= 500;
            if (left <= 0 || (l_end && jiffies() > l_end)) {
                l_skip = 0;
                say(left <= 0 ? "\n\nAre you still there? We end the call.\n" : "\n\nYour time is over for today. Until next time!\n");
                flush();
                l_gone = 1;
                return 0;
            }
            continue;
        }
        if (c == 0 || c == 10)          // (telnet's RETURN is CR NUL or CR LF)
            continue;
        return c == 127 ? 8 : c;
    }
}

int choice()                            // a key as a small letter, and it is shown
{
    char t[2];
    int c = key();
    l_skip = l_row = 0;
    if (c >= 'A' && c <= 'Z')
        c += 32;
    t[0] = c > ' ' && c < 127 ? c : 0;
    t[1] = 0;
    put(t);
    say("\n");
    return c;
}

int line_of(char *to, int max, int secret)      // a line, max bytes with its 0; what stands in to is there already. -1: the line is down
{
    int n, c, k;
    l_skip = l_row = 0;
    if (secret)
        to[0] = 0;
    put(to);
    n = strlen(to);
    while ((c = key()) != 13) {
        if (!c)
            return -1;
        if (c == 8) {
            if (!n)
                continue;
            do
                n--;
            while (n && (to[n] & 0xC0) == 0x80);
            raw(8); raw(' '); raw(8);
        } else if (c == 21) {           // CTRL+U: all of it
            for (k = secret ? n : 0, to[n] = 0, k = secret ? n : wide(to); k; k--) {
                raw(8); raw(' '); raw(8);
            }
            n = 0;
        } else if (c >= 32 && n < max - 1 && (c < 0xC0 || n < max - 3)) {
            if (c >= 128 && !l_utf8)
                continue;
            to[n++] = c;
            raw(secret ? '*' : c);
        }
    }
    to[n] = 0;
    say("\n");
    l_row = 0;
    return n;
}

int yes_(int dflt)
{
    int c;
    say(dflt ? " (Y/n) " : " (y/N) ");
    c = choice();
    return c == 'y' || (c == 13 && dflt);
}

int yes(const char *what, int dflt)
{
    say(what);
    return yes_(dflt);
}

void hold()                             // until a key
{
    if (l_gone)
        return;
    l_skip = 0;
    say("\nRETURN goes on.");
    key();
    say("\n");
}

int answers()                           // ESC [ 6 n: does the terminal know ANSI's codes? (it says where its cursor is)
{
    int c, n = 0;
    raw(13);
    raw(27); raw('['); raw('6'); raw('n');
    flush();
    while ((c = byte(n ? 25 : 100)) >= 0 && n < 12) {
        n++;
        if (c == 'R') {
            raw(13);
            return 1;
        }
    }
    raw(13);
    for (c = 0; c < 6; c++)             // (what it may have shown of that)
        raw(' ');
    raw(13);
    return 0;
}
#endif
