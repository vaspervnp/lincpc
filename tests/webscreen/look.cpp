// look.cpp - webscreen's scan (scan.asm) in LinCPC without a network, for tests/webscreen.py: what would go to the page
// goes into a file, twice: all of the screen, then what has changed since; and how long a look takes
#define WEBSCREEN_TEST
#include "../../sdk/webscreen/webscreen.cpp"

int g_fd;

int look(int all)                       // bytes written
{
    int at, k, n = 0;
    char head[4];
    Screen s;
    pf_screen(&s);
    for (at = 0; at < PIECES; ) {
        k = pieces(&at, 999, all);
        head[0] = k;
        head[1] = k >> 8;
        head[2] = s.mode;
        head[3] = scrolled();
        write(g_fd, head, 4);
        for (int i = 0; i < k; i += 256)
            write(g_fd, g_msg + 5 + i, k - i < 256 ? k - i : 256);
        n += k;
    }
    head[0] = head[1] = 255;
    write(g_fd, head, 4);
    return n;
}

int main(int argc, char **argv)
{
    long t;
    int i, n;
    g_buf = (char *)malloc(BUF);
    g_body = g_buf;
    if (gfx_sys(GFX_LOOK, g_line, 0, 0) < 0)
        return 1;
    memcpy(g_at, g_line, sizeof g_at);
    scan_begin();
    g_sums = (char *)malloc(2 * PIECES);
    g_msg = (char *)malloc(ROOM + 8);
    g_fd = open(argv[1], O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (argc > 2)                       // (so many seconds to bring another screen on)
        sleep(atoi(argv[2]));
    n = look(1);
    t = jiffies();
    for (i = 0; i < 10; i++) {
        int at = 0;
        while (at < PIECES)
            pieces(&at, 999, 0);
    }
    t = jiffies() - t;
    printf("all of it: %d bytes; ten looks: %d jiffies\n", n, (int)t);
    n = look(0);
    printf("what has changed: %d bytes\n", n);
    close(g_fd);
    return 0;
}
