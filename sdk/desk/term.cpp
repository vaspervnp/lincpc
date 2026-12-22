// term.cpp - Terminal: a shell in a window of the desktop (desktop.md, plan item 87)
//
//      deskterm [program [arguments]]      (the start menu runs it; the user's shell when none)
//
//      on the PC:   tools/lcc.py sdk/desk/term.cpp -o DESKTERM --pages 14
//
// The shell runs on a remote terminal of this user's (ptyopen: a pts with no screen of its own,
// 80x24, the kind telnetd serves). What programs write to it is read here (ptyread) and drawn
// in an 80x24 grid of the window, with the ANSI sequences the consoles understand (cursor
// positioning and movement, erase display and line, inverse video, save and restore, reset);
// the keys typed in the window are typed into it (TIOCSTI). Only the rows that changed go to the
// desktop, and a scroll goes as one message (grid_scroll), however many lines it moved.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#define DESK_SIZE                       // (EV_SIZE and ctl_place: the window's size is the user's)
#include <desk.h>

enum { W = 80, H = 24 };
char g_scr[H][W];                       // what the terminal shows: bit 7 inverse
char *g_rp[H];                          // its rows, top to bottom (a scroll turns these round)
char g_d0[H], g_d1[H];                  // the columns of each row changed since the last flush
int g_cx, g_cy, g_sx, g_sy;             // the cursor; the one ESC 7 saved
int g_attr, g_esc, g_p1, g_p2, g_priv, g_show = 1;
int g_scrolls;                          // rows scrolled since the last flush
int g_win, g_grid;
char *g_row;                            // g_rp[g_rowy]
int g_rowy = -1;

void dirty(int y, int x0, int x1)       // columns x0 to x1 of row y
{
    if (x0 < g_d0[y]) g_d0[y] = x0;
    if (x1 > g_d1[y]) g_d1[y] = x1;
}

void clean()
{
    for (int y = 0; y < H; y++) {
        g_d0[y] = W;
        g_d1[y] = 0;
    }
}

void blank(int y, int x0, int x1)       // spaces from x0 to x1 - 1
{
    if (x0 >= x1)
        return;
    memset(g_rp[y] + x0, ' ', x1 - x0);
    dirty(y, x0, x1 - 1);
}

void scroll_up()
{
    char *top = g_rp[0];                // (it moved 1840 bytes a line)
    for (int y = 0; y < H - 1; y++)
        g_rp[y] = g_rp[y + 1];
    g_rp[H - 1] = top;
    g_rowy = -1;
    memmove(g_d0, g_d0 + 1, H - 1);
    memmove(g_d1, g_d1 + 1, H - 1);
    memset(top, ' ', W);
    g_d0[H - 1] = W;
    g_d1[H - 1] = 0;
    g_scrolls++;
}

void newline()
{
    g_cx = 0;
    if (g_cy < H - 1)
        g_cy++;
    else
        scroll_up();
}

void put(int c)                         // one byte written to the terminal
{
    if (g_esc == 1) {                   // after ESC
        g_esc = 0;
        if (c == '[') {
            g_esc = 2;
            g_p1 = g_p2 = g_priv = 0;
        } else if (c == 'c') {
            for (int y = 0; y < H; y++)
                blank(y, 0, W);
            g_cx = g_cy = g_attr = 0;
        } else if (c == '7') {
            g_sx = g_cx;
            g_sy = g_cy;
        } else if (c == '8') {
            g_cx = g_sx;
            g_cy = g_sy;
        }
        return;
    }
    if (g_esc >= 2) {                   // CSI: parameters, then the final character
        if (c == '?') {
            g_priv = 1;
            return;
        }
        if (c == ';') {
            g_esc = 3;
            return;
        }
        if (c >= '0' && c <= '9') {
            if (g_esc == 2)
                g_p1 = g_p1 * 10 + c - '0';
            else
                g_p2 = g_p2 * 10 + c - '0';
            return;
        }
        g_esc = 0;
        int n = g_p1 ? g_p1 : 1;
        if (c == 'H' || c == 'f') {
            g_cy = g_p1 ? g_p1 - 1 : 0;
            g_cx = g_p2 ? g_p2 - 1 : 0;
            if (g_cy >= H) g_cy = H - 1;
            if (g_cx >= W) g_cx = W - 1;
        } else if (c == 'A')
            g_cy = g_cy > n ? g_cy - n : 0;
        else if (c == 'B')
            g_cy = g_cy + n < H ? g_cy + n : H - 1;
        else if (c == 'C')
            g_cx = g_cx + n < W ? g_cx + n : W - 1;
        else if (c == 'D')
            g_cx = g_cx > n ? g_cx - n : 0;
        else if (c == 'J') {
            if (g_p1 >= 2) {
                for (int y = 0; y < H; y++)
                    blank(y, 0, W);
                g_cx = g_cy = 0;
            } else {
                blank(g_cy, g_cx, W);
                for (int y = g_cy + 1; y < H; y++)
                    blank(y, 0, W);
            }
        } else if (c == 'K')
            blank(g_cy, g_p1 == 2 ? 0 : g_cx, W);
        else if (c == 'm') {
            int a = g_p2 ? g_p2 : g_p1;
            if (g_p1 == 7 || g_p2 == 7)
                g_attr = 0x80;
            else if (a == 0 || a == 27)
                g_attr = 0;
        } else if (c == 's') {
            g_sx = g_cx;
            g_sy = g_cy;
        } else if (c == 'u') {
            g_cx = g_sx;
            g_cy = g_sy;
        } else if ((c == 'h' || c == 'l') && g_priv && g_p1 == 25)
            g_show = c == 'h';
        return;
    }
    if (c >= 32 && c < 127) {
        if (g_cy != g_rowy) {           // (g_scr[y][x] multiplies y by 80, at every character)
            g_rowy = g_cy;
            g_row = g_rp[g_cy];
        }
        g_row[g_cx] = c | g_attr;
        if (g_cx < g_d0[g_cy]) g_d0[g_cy] = g_cx;
        if (g_cx > g_d1[g_cy]) g_d1[g_cy] = g_cx;
        if (++g_cx >= W)
            newline();
    } else if (c == 10)
        newline();
    else if (c == 13)
        g_cx = 0;
    else if (c == 8) {
        if (g_cx)
            g_cx--;
        else if (g_cy) {
            g_cy--;
            g_cx = W - 1;
        }
    } else if (c == 9) {
        g_cx = (g_cx & ~7) + 8;
        if (g_cx >= W)
            g_cx = W - 1;
    } else if (c == 27)
        g_esc = 1;
}

int g_ocx = -1, g_ocy = -1;

// The terminal is 80x24 whatever the window (a remote terminal of the kernel has that size). A
// window the user made smaller (plan item 172) shows a part of it, g_vw columns by g_vh rows from
// column g_vx, row g_vy, and the part follows the cursor: the prompt and what is typed stay in
// sight, as do the last lines of what a program writes.
int g_vw = W, g_vh = H, g_vx, g_vy;
int g_all;                              // every row of the part goes to the desktop again

void flush()                            // what changed, to the desktop
{
    int vx = g_vx, vy = g_vy;
    if (g_cy < vy) vy = g_cy;
    if (g_cy >= vy + g_vh) vy = g_cy - g_vh + 1;
    if (g_cx < g_vw)                    // (from the left whenever the cursor is in sight there; a
        vx = 0;                         // longer line: eight columns ahead of it, not a step a key)
    else if (g_cx < vx || g_cx >= vx + g_vw) {
        vx = g_cx - g_vw + 9;
        if (vx > W - g_vw) vx = W - g_vw;
    }
    if (vx != g_vx || vy != g_vy) {     // the part moved: all of it
        g_vx = vx;
        g_vy = vy;
        g_all = 1;
    }
    if (g_scrolls) {                    // (the rows moved up: the grid's too, when it shows the
        if (!g_all && g_vy + g_vh == H) // terminal's last rows and stayed there)
            grid_scroll(g_win, g_grid, g_scrolls < g_vh ? g_scrolls : g_vh);
        else
            g_all = 1;
        g_scrolls = 0;
    }
    char t[57];
    for (int r = 0; r < g_vh; r++) {
        int y = g_vy + r, x0 = g_d0[y], x1 = g_d1[y];
        if (g_all) {
            x0 = 0;
            x1 = W - 1;
        }
        if (x0 < g_vx) x0 = g_vx;
        if (x1 > g_vx + g_vw - 1) x1 = g_vx + g_vw - 1;
        for (int x = x0; x <= x1; x += 56) {
            int n = x1 - x + 1;
            if (n > 56)
                n = 56;
            memcpy(t, g_rp[y] + x, n);
            t[n] = 0;
            grid_put(g_win, g_grid, r, x - g_vx, t);
        }
    }
    clean();
    int cy = g_show ? g_cy - g_vy : -1;
    if (g_all || cy != g_ocy || g_cx - g_vx != g_ocx) {
        grid_cursor(g_win, g_grid, cy, g_cx - g_vx);
        g_ocy = cy;
        g_ocx = g_cx - g_vx;
    }
    g_all = 0;
}

void size(int w, int h)                 // EV_SIZE: the grid as wide as the window, the rows that fit
{
    g_vw = w > W ? W : w;
    g_vh = (h - 1) / 7;
    if (g_vh > H) g_vh = H;
    if (g_vh < 2) g_vh = 2;
    ctl_place(g_win, g_grid, 0, 0, g_vw, g_vh);
    if (g_vx + g_vw > W) g_vx = W - g_vw;       // (larger again: from further left, further up)
    if (g_vy + g_vh > H) g_vy = H - g_vh;
    g_all = 1;                          // (a grid placed is empty)
    flush();
}

int main(int argc, char **argv)
{
    if (desk_join(2) < 0) {
        printf("deskterm: no desktop runs (startx)\n");
        return 1;
    }
    int pts = ptyopen();
    if (pts < 0) {
        printf("deskterm: no terminal is free\n");
        desk_close();
        return 1;
    }
    char dev[12];
    strcpy(dev, "/dev/pts0");
    dev[8] = '0' + pts;
    int fd = open(dev, O_RDWR, 0);
    char prog[48], args[100];
    strcpy(prog, "/bin/sh");
    args[0] = 0;
    if (argc > 1 && argv[1][0] == '@') {
        // deskterm @file: the program and its arguments are the file's first line (a message to
        // the desktop, which starts this for another program, holds some sixty characters; a
        // file's name alone can be longer). The file is removed.
        int f = open(argv[1] + 1, O_RDONLY, 0), n = 0;
        if (f >= 0) {
            n = read(f, args, 99);
            close(f);
            unlink(argv[1] + 1);
        }
        args[n > 0 ? n : 0] = 0;
        char *e = strchr(args, '\n');
        if (e)
            *e = 0;
        e = strchr(args, ' ');
        if (e)
            *e++ = 0;
        if (args[0] && strlen(args) < 48) {
            strcpy(prog, args);
            if (e)
                memmove(args, e, strlen(e) + 1);
            else
                args[0] = 0;
        } else
            args[0] = 0;
    } else if (argc > 1 && strlen(argv[1]) < 48) {
        strcpy(prog, argv[1]);
        for (int i = 2; i < argc; i++)
            if (strlen(args) + strlen(argv[i]) < 98) {
                if (args[0])
                    strcat(args, " ");
                strcat(args, argv[i]);
            }
    }
    char fds[4];
    fds[0] = fds[1] = fds[2] = fd;
    fds[3] = 1;                         // a process group of its own
    // The program is of this window's terminal, and so is what it starts: a process has its
    // parent's terminal, and this program's is the desktop's console. Closing the window hangs
    // up the terminal's processes (ptyclose), and those were none: the shell lived on, reading
    // a terminal that the next Terminal window was given again, and the two shells shared its
    // keys ("sh: sll: command not found" for ls: found by the user, 2026-12-22). So this program
    // is of that terminal while it starts the other, and of its own again after.
    int mine = ioctl(0, TIOCGTTY, 0), its = fd < 0 ? -1 : ioctl(fd, TIOCGTTY, 0);
    if (its >= 0)
        vtctl(5, its);
    int pid = fd < 0 ? -1 : spawnfd(prog, args, fds);
    if (its >= 0) {
        if (mine >= 0)
            vtctl(5, mine);
        else
            vtctl(4, 0);
    }
    if (pid < 0) {
        printf("deskterm: %s does not start\n", prog);
        ptyclose(pts);
        desk_close();
        return 1;
    }
    memset(g_scr, ' ', W * H);
    for (int y = 0; y < H; y++)
        g_rp[y] = g_scr[y];
    clean();
    g_win = win_new("Terminal", 0, 0, W, H * 7 + 1);
    win_adapt(g_win);                  // (it lays its window out for its size: plan item 174)
    g_grid = ctl_grid(g_win, 0, 0, W, H);
    win_show(g_win);
    struct DeskEvent e;
    char buf[256];
    int quiet = 0, held = 0;            // held: bytes of output not yet shown
    long since = 0, last = 0;           // since when, and when the last of it came
    for (;;) {
        // (quiet for a while: it looks five times a second, not twenty-five, for what programs
        // write without a key: each turn of this loop, and of the desktop, costs the others)
        int k = desk_event(&e, quiet > 2 ? (quiet > 40 ? 10 : 2) : quiet);
        if (k < 0)
            break;
        if (k > 0 && e.kind == EV_CLOSE)
            break;
        if (k > 0 && e.kind == EV_SIZE)
            size(e.ctl, e.key);
        if (k > 0 && e.kind == EV_KEY)
            for (char *p = e.text; *p; p++)
                ioctl(fd, TIOCSTI, *p & 255);
        int got = 0;
        for (int i = 0; i < 6; i++) {   // (then the keys again, and the screen)
            int n = ptyread(fd, buf, 255);
            if (n <= 0)
                break;
            for (int j = 0; j < n;) {
                int c = buf[j] & 255;
                if (g_esc || c < 32 || c >= 127 || g_attr || g_cy != g_rowy) {
                    put(c);
                    j++;
                    continue;
                }
                // most of it: plain characters of a line, copied as a run (a character at a
                // time cost half a millisecond)
                int room = W - 1 - g_cx;
                int e = j + (room > 0 ? memrun(buf + j, n - j < room ? n - j : room, 32, 126) : 1);
                if (room <= 0) {
                    put(c);
                    j++;
                    continue;
                }
                memcpy(g_row + g_cx, buf + j, e - j);
                if (g_cx < g_d0[g_cy]) g_d0[g_cy] = g_cx;
                g_cx += e - j;
                if (g_cx - 1 > g_d1[g_cy]) g_d1[g_cy] = g_cx - 1;
                j = e;
            }
            got += n;
        }
        // While output streams in, what changed goes to the desktop five times a second: lines
        // and scrolls taken together. When it has stopped (a turn, then a jiffy, without any:
        // the program writing it may only be waiting for its turn), or a key comes, at once.
        quiet = got || k > 0 ? 0 : quiet + 1;
        if (got) {
            if (!held)
                since = jiffies();
            held += got;
            if (held > 30000)
                held = 30000;
        }
        // A little output (a key's echo, a prompt) is shown as before, after a turn and a jiffy
        // without more. Much of it (a file listed) comes in bursts of what the terminal's ring
        // holds, some four lines, with pauses while the program waits for its turn: shown at each
        // pause, 60 lines were thirteen scrolls and every row drawn twice (plan item 131). So a
        // stream waits for a longer pause, and is shown once a second meanwhile.
        // (Over a thousand bytes: the pauses are the desktop's own, drawing the last screenful
        // while the program waits; only half a second without more ends the stream.)
        if (got)
            last = jiffies();
        if (held && (k > 0 || (held < 1000 ? quiet >= (held < 160 ? 2 : 6) : jiffies() - last >= 25)
                     || jiffies() - since >= 50)) {
            flush();
            held = 0;
        }
        if (!got && waitpid(pid, WNOHANG) != 0)
            break;                      // the shell has ended
    }
    close(fd);
    ptyclose(pts);                      // (what it left running is hung up)
    waitpid(pid, WNOHANG);
    win_close(g_win);
    desk_close();
    return 0;
}
