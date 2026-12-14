// more.cpp - a screen at a time (plan item 57)
//
//      ps | more               what a command writes
//      more FILE ...           files, one after the other
//
// When a screen is full, "-- more --" waits for a key on the terminal (/dev/tty, since the
// input may be a pipe): SPACE a screen more, RETURN a line more, q or ESC no more. When the
// output is not a terminal (more ... > file), everything goes through as it is.
//
//      tools/lcc.py sdk/examples/more.cpp -o MORE
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

enum { RAW = 0 };

int g_rows, g_cols = 80;                // the terminal's size (0 rows: not a terminal, no pages)
int g_used, g_page;                     // lines written, and where the screen is full
int g_col;                              // the column of the line being written
int g_keys = -1;                        // /dev/tty, for the keys
char g_out[128];
int g_n;

void flush()
{
    if (g_n)
        write(1, g_out, g_n);
    g_n = 0;
}

void out(char c)
{
    g_out[g_n++] = c;
    if (g_n == sizeof g_out)
        flush();
}

void say(const char *s)
{
    while (*s)
        out(*s++);
}

// a key: SPACE a page, RETURN a line, q / ESC / CTRL+C: 0, stop
int ask()
{
    char c = 0;
    flush();
    say("-- more: SPACE a page, RETURN a line, q stop --");
    flush();
    ttymode(g_keys, RAW);
    if (read(g_keys, &c, 1) != 1)
        c = 'q';
    ttymode(g_keys, COOKED);
    say("\r                                               \r");
    if (c == 'q' || c == 'Q' || c == 27 || c == 3)
        return 0;
    g_page = g_used + (c == '\r' || c == '\n' ? 1 : g_rows);
    return 1;
}

// a character to the screen; 0 when the reader has had enough
int put(char c)
{
    if (g_rows && g_used >= g_page && !ask())
        return 0;
    out(c);
    if (c == '\n' || c == '\r') {
        if (c == '\n') {
            g_used++;
            g_col = 0;
        } else
            g_col = 0;
        return 1;
    }
    if (c == '\t')
        g_col = (g_col | 7) + 1;
    else if ((unsigned char)c >= 32 && ((unsigned char)c < 0x80 || (unsigned char)c >= 0xC0))
        g_col++;                        // (the bytes after the first of a UTF-8 character take no column)
    if (g_col >= g_cols) {              // the terminal goes on in the next line
        g_used++;
        g_col = 0;
    }
    return 1;
}

int show(int fd)                        // 0: the reader stopped
{
    char buf[256];
    int n, i;
    while ((n = read(fd, buf, sizeof buf)) > 0)
        for (i = 0; i < n; i++)
            if (!put(buf[i]))
                return 0;
    return 1;
}

int main(int argc, char **argv)
{
    char info[64];
    int tty, k, fd, bad = 0;
    if (isatty(1)) {
        g_keys = open("/dev/tty", O_RDONLY, 0);
        tty = ioctl(1, TIOCGTTY, 0);
        if (g_keys >= 0 && tty >= 0 && sysinfo(SI_TERM, tty, info) >= 0 && info[2] > 2) {
            g_rows = info[2] - 1;       // (the last row for the question)
            if (info[1] > 20)
                g_cols = info[1];
        }
    }
    g_page = g_rows;
    if (argc < 2)
        show(0);
    else
        for (k = 1; k < argc; k++) {
            fd = open(argv[k], O_RDONLY, 0);
            if (fd < 0) {
                flush();
                write(2, "more: ", 6);
                write(2, argv[k], strlen(argv[k]));
                write(2, ": cannot open it\n", 17);
                bad = 1;
                continue;
            }
            k = show(fd) ? k : argc;
            close(fd);
        }
    flush();
    return bad;
}
