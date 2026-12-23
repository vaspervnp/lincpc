// screen.cpp - the terminal: what is written, where, and the keys.
//
// What is written is collected and goes out in pieces; a key is read with
// the terminal handing over every key as it is pressed. Only the escape
// sequences that LinCPC's terminal knows are used (the cursor to a place,
// inverse video, the rest of the line cleared, the screen cleared, the
// cursor shown or hidden), and a telnet client knows them too.
#include "code.h"

char obuf[256];
int on;
int cols = 80, rows = 24;

void oflush()
{
    if (on)
        write(1, obuf, on);
    on = 0;
}

void outc(int c)
{
    if (on == 256)
        oflush();
    obuf[on++] = c;
}

void out(const char *s)                 // (a text of less than 256 characters)
{
    int n = strlen(s);
    if (on + n > 256)
        oflush();
    memcpy(obuf + on, s, n);
    on += n;
}

void outn(const char *p, int n)         // text of a file: what is not a character is shown as ?
{
    int i, c;
    while (n > 0) {
        if (on == 256)
            oflush();
        i = 256 - on;
        if (i > n)
            i = n;
        memcpy(obuf + on, p, i);
        p += i;
        n -= i;
        for (; i > 0; i--) {
            c = obuf[on];
            if (c < 32 || c == 127)
                obuf[on] = '?';
            on++;
        }
    }
}

void outnum(unsigned v)
{
    char d[6];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (i)
        outc(d[--i]);
}

void spaces(int n)
{
    while (n > 0) {
        if (on == 256)
            oflush();
        obuf[on++] = ' ';
        n--;
    }
}

void outpad(const char *s, int width)   // a text, cut or filled with blanks to `width`
{
    int n = strlen(s);
    if (n > width)
        n = width;
    outn(s, n);
    spaces(width - n);
}

static void two(int v)                  // a number below 100 without a division: a Z80 has none
{
    int tens = 0;
    while (v >= 10) {
        v -= 10;
        tens++;
    }
    if (tens)
        outc('0' + tens);
    outc('0' + v);
}

void at(int row, int col)               // rows and columns are counted from 0 here
{
    int hundreds = 0;
    outc(27);
    outc('[');
    two(row + 1);
    outc(';');
    col++;
    while (col >= 100) {
        col -= 100;
        hundreds++;
    }
    if (hundreds) {
        outc('0' + hundreds);
        if (col < 10)
            outc('0');
    }
    two(col);
    outc('H');
}

void inverse(int yes)
{
    outc(27);
    outc('[');
    outc(yes ? '7' : '0');
    outc('m');
}

void eol()                              // blanks from the cursor to the end of the line
{
    outc(27);
    outc('[');
    outc('0');
    outc('K');
}

void cursor(int yes)
{
    outc(27);
    outc('[');
    outc('?');
    outc('2');
    outc('5');
    outc(yes ? 'h' : 'l');
}

void clear()
{
    inverse(0);
    outc(27);
    outc('[');
    outc('2');
    outc('J');
}

// The next key. A cursor key comes as ESC [ and a letter, and on a PC's
// keyboard (a telnet client) more keys come as ESC [ number ~. What follows
// an ESC is there already, or it was the ESC key itself.
int pending = -1;                       // a key that came right behind an ESC

int key()
{
    char c;
    int k = K_ESC, n = 0, got;
    oflush();
    if (pending >= 0) {
        k = pending;
        pending = -1;
        return k;
    }
    if (read(0, &c, 1) <= 0)
        return -1;                      // nobody is typing any more
    if (c != 27)
        return c;
    pf_tty(2);
    got = pf_next(&c);                  // (the rest of a cursor key may come a moment later: pf_next)
    if (got && c != '[' && c != 'O')
        pending = c;                    // ESC and then a key: both count
    else if (got && pf_next(&c)) {
        while (c >= '0' && c <= '9') {
            n = n * 10 + (c - '0');
            if (!pf_next(&c))
                c = '~';                // (the CPC's CLR key is ESC [ 3 and nothing more)
        }
        if (c == 'A')
            k = K_UP;
        else if (c == 'B')
            k = K_DOWN;
        else if (c == 'C')
            k = K_RIGHT;
        else if (c == 'D')
            k = K_LEFT;
        else if (c == 'H' || n == 1 || n == 7)
            k = K_HOME;
        else if (c == 'F' || n == 4 || n == 8)
            k = K_END;
        else if (n == 3)
            k = K_DEL;
        else if (n == 5)
            k = K_PGUP;
        else if (n == 6)
            k = K_PGDN;
        else
            k = K_NONE;
    }
    pf_tty(1);
    return k;
}
