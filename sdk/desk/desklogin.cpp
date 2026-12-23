// desklogin.cpp - the desktop's login at boot (plan item 185)
//
//      desklogin               root's: `desk -k` starts it at boot when /etc/deskboot is there
//      desklogin -s uid        itself, for a session: it becomes that user and is startx
//
//      on the PC:   tools/lcc.py sdk/desk/desklogin.cpp -o DESKLOGIN --pages 20
//
// With "Desktop at boot" on in Settings (the file /etc/deskboot: root's to make), the first
// console does not wait at its "login:" line after a boot: this program takes the console from
// the login that waits there (nobody is logged in on it; with a session on it, it leaves it
// alone), and asks for a user's name and password on the screen itself, in the desktop's
// colours, with the mouse and the keys. It is no window of `desk`: nobody is logged in yet, and
// a desktop run by root before that would be root's for whoever sits there.
//
// The right name and password: the desktop starts as that user (what login does before it
// starts a shell: the terminal is the user's, the groups, the directory; then startx), and when
// the user leaves it, the question is on the screen again. Cancel (or ESC) ends this program:
// the console has no process then, and init puts its "login:" line there, as on every console.
// The other consoles are as ever.
//
// The accounts' rules are login's (docs/USAGE.md, section 7): a wrong password takes two
// seconds and a line of /var/log/auth.log; LOGIN_RETRIES wrong ones in a row for a user (not
// root) lock the account (usermod -L: the count is this program's, not the one login keeps in
// /etc/shadow); a password past its days is not accepted here: login, on the console, asks
// for the new one.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <gfx.h>
#include "pwcheck.h"

enum { WX = 10, WY = 40, WW = 60, WH = 118 };   // the window: bytes across (a letter is two), lines down
enum { FX = WX + 4, FW = 52, NAME_Y = WY + 30, PASS_Y = WY + 60, MSG_Y = WY + 78, BTN_Y = WY + 94 };
enum { OKX = WX + 6, CANX = WX + 34, BW = 20 };
enum { SHOWN = 23 };                    // letters of a field that show (and the cursor after them)

char g_name[24], g_pass[32];
int g_focus;                            // 0: the name, 1: the password
int g_px = 160, g_py = 166;             // the pointer, in pixels: under the window at first
int g_p0, g_p1, g_p2;                   // a byte of each pen
char g_last[24];                        // whose password was wrong last, and how many times in a row
int g_fails;
char g_under[4 * 10];                   // the screen under it
int g_shown;
char g_ptr[4 * 10 * 2];                 // its sprite: mask and picture, 4 bytes by 10 lines
char g_msg[40];

const char *g_arrow[10] = {
    "X.......",
    "XX......",
    "XoX.....",
    "XooX....",
    "XoooX...",
    "XooooX..",
    "XoooooX.",
    "XooXXXXX",
    "XoX.....",
    "XX......",
};

void ptr_make()                         // the arrow: black around the paper's colour, the rest the screen's
{
    for (int y = 0; y < 10; y++)
        for (int b = 0; b < 4; b++) {
            int mask = 0, pic = 0;
            for (int i = 0; i < 4; i++) {
                int c = b < 2 ? g_arrow[y][b * 4 + i] : '.';
                if (c == '.')
                    mask |= gfx_bit(1, i, 3);
                else
                    pic |= gfx_bit(1, i, c == 'X' ? 1 : 0);
            }
            g_ptr[(y * 4 + b) * 2] = mask;
            g_ptr[(y * 4 + b) * 2 + 1] = pic;
        }
}

int ptr_at()                            // where its sprite goes: inside the screen
{
    int x = g_px >> 2, y = g_py;
    if (x > 76)
        x = 76;
    if (y > 190)
        y = 190;
    return gfx_at(x, y);
}

void ptr_hide()
{
    if (g_shown)
        gfx_blit(ptr_at(), g_under, 4, 10);
    g_shown = 0;
}

void ptr_show()
{
    if (g_shown)
        return;
    gfx_save(ptr_at(), g_under, 4, 10);
    gfx_blitm(ptr_at(), g_ptr, 4, 10);
    g_shown = 1;
}

// Text in the system's font, in Mode 1: a letter is two bytes wide. gfx_text takes 60 ms a
// letter (a call for every pixel); here half a row of a letter is a byte looked up, and a text
// goes to the screen in one piece. k: which pens (g_tab).
char g_tab[3][16];                      // half a row's four pixels as a byte: 0 ink on paper, 1 ink on a bar, 2 paper on ink
char g_tx[8 * 80];

void tab_make(char *tab, int pen, int paper)
{
    for (int n = 0; n < 16; n++) {
        int b = 0;
        for (int i = 0; i < 4; i++)
            b |= gfx_bit(1, i, (n & (8 >> i)) ? pen : paper);
        tab[n] = b;
    }
}

void text_at(int at, const char *s, int k)
{
    char *tab = g_tab[k], *to;
    const char *glyph;
    int n = strlen(s), w, row, i, bits;
    if (n > 40)
        n = 40;
    w = 2 * n;
    for (i = 0; i < n; i++) {
        glyph = (const char *)(0x3C00 + (s[i] & 127) * 8);
        to = g_tx + 2 * i;
        for (row = 0; row < 8; row++) {
            bits = glyph[row] & 255;
            to[0] = tab[bits >> 4];
            to[1] = tab[bits & 15];
            to += w;
        }
    }
    if (n)
        gfx_blit(at, g_tx, w, 8);
}

void text(int x, int y, const char *s, int k)
{
    text_at(gfx_at(x, y), s, k);
}

int cell(int which, int k)              // where letter k of a field is
{
    return gfx_at(FX + 2 + 2 * k, (which ? PASS_Y : NAME_Y) + 2);
}

void cursor(int which, int on)          // a field's cursor, after its text: there, or not
{
    int n = strlen(which ? g_pass : g_name);
    gfx_fill(cell(which, n > SHOWN ? SHOWN : n), on ? g_p2 : g_p0, 2, 8);
}

void field(int which)                   // a field: its frame, its text (stars for the password), the cursor
{
    char t[28];
    const char *s = which ? g_pass : g_name;
    int y = which ? PASS_Y : NAME_Y, n = strlen(s), k = 0;
    gfx_fill(gfx_at(FX, y), g_p1, FW, 12);
    gfx_fill(gfx_at(FX + 1, y + 1), g_p0, FW - 2, 10);
    for (int i = 0; i < n && i < SHOWN; i++)
        t[k++] = which ? '*' : s[i];
    t[k] = 0;
    text(FX + 2, y + 2, t, 0);
    if (g_focus == which)
        cursor(which, 1);
}

void focus(int which)                   // the keys go to that field
{
    if (which == g_focus)
        return;
    cursor(g_focus, 0);
    g_focus = which;
    cursor(g_focus, 1);
}

// A key of a field. Only what changes is drawn: a letter of the system's font takes 10 ms, a
// field of them more than the keys of somebody who types leave.
void typed(int c)
{
    char *s = g_focus ? g_pass : g_name, t[2];
    int n = strlen(s), max = g_focus ? 31 : SHOWN;
    if (c == 127 || c == 8) {
        if (!n)
            return;
        s[n - 1] = 0;
        if (n - 1 < SHOWN) {
            gfx_fill(cell(g_focus, n - 1), g_p0, 4, 8);
            cursor(g_focus, 1);
        }
    } else if (c >= 32 && c < 127 && n < max) {
        s[n] = c;
        s[n + 1] = 0;
        if (n < SHOWN) {
            t[0] = g_focus ? '*' : c;
            t[1] = 0;
            text_at(cell(g_focus, n), t, 0);
            cursor(g_focus, 1);
        }
    }
}

void button(int x, const char *s)       // 20 bytes: ten letters, the text in their middle
{
    int n = strlen(s);
    gfx_fill(gfx_at(x, BTN_Y), g_p1, BW, 14);
    gfx_fill(gfx_at(x + 1, BTN_Y + 1), g_p2, BW - 2, 12);
    text(x + (BW - 2 * n) / 2, BTN_Y + 3, s, 1);
}

void message(const char *s)             // (26 letters at most)
{
    if (s != g_msg)
        strcpy(g_msg, s);
    ptr_hide();
    gfx_fill(gfx_at(FX, MSG_Y), g_p0, FW, 8);
    text(FX, MSG_Y, g_msg, 0);
    ptr_show();
}

void draw()                             // all of it
{
    char pens[17] = {GFX_PASTEL_YELLOW, GFX_BLACK, GFX_ORANGE, GFX_BRIGHT_BLUE, 0, 0, 0, 0,
                     0, 0, 0, 0, 0, 0, 0, 0, GFX_BLACK};
    gfx_inks(pens);
    g_shown = 0;
    gfx_fill(0, g_p1, 80, 200);
    gfx_fill(gfx_at(WX, WY), g_p0, WW, WH);
    gfx_fill(gfx_at(WX, WY), g_p2, WW, 12);
    text(WX + 2, WY + 2, "LinCPC", 1);
    text(WX + 36, WY + 2, "the desktop", 1);
    text(FX, NAME_Y - 10, "User name", 0);
    text(FX, PASS_Y - 10, "Password", 0);
    field(0);
    field(1);
    button(OKX, "Log in");
    button(CANX, "Cancel");
    text(4, 190, "TAB next  RETURN log in  ESC console", 2);
    message(g_msg);
}

void put2(char *p, int v)               // two digits
{
    p[0] = '0' + v / 10 % 10;
    p[1] = '0' + v % 10;
}

// a line of /var/log/auth.log, as login writes them: dd/MM/yyyy HH:MM:SS what name [uid 0]
void authlog(const char *what, const char *name)
{
    char l[120];
    struct lc_time t;
    int fd = open("/var/log/auth.log", O_WRONLY | O_APPEND | O_CREAT, 0640);
    if (fd < 0)
        return;
    if (gettime(&t) < 0)
        memset(&t, 0, sizeof t);
    strcpy(l, "00/00/0000 00:00:00 ");
    put2(l, t.day & 255);
    put2(l + 3, t.month & 255);
    put2(l + 6, t.year / 100);
    put2(l + 8, t.year % 100);
    put2(l + 11, t.hour & 255);
    put2(l + 14, t.minute & 255);
    put2(l + 17, t.second & 255);
    strcat(l, what);
    strcat(l, name);
    strcat(l, " [uid 0]\n");
    write(fd, l, strlen(l));
    close(fd);
}

// A wrong password: logged; LOGIN_RETRIES of them in a row for a user lock the account, as
// login does it (never root's: who reaches a login could lock the administrator out).
void failed(const char *name)
{
    char args[40];
    authlog("desklogin: FAILED LOGIN for ", name);
    if (strcmp(name, g_last)) {
        strcpy(g_last, name);
        g_fails = 0;
    }
    int max = pw_def("LOGIN_RETRIES", 5);
    if (++g_fails < max || max <= 0 || !strcmp(name, "root") || !pw_open(name))
        return;
    strcpy(args, "-L ");
    strcat(args, name);
    int pid = spawn("/sbin/usermod", args), st;
    if (pid > 0)
        while (wait(&st) != pid)
            ;
    authlog("desklogin: too many failed logins, LOCKED ", name);
    g_fails = 0;
}

// The question: the user's number when the name and the password were right, -1 for Cancel.
int greet()
{
    int m[3];
    char c;
    g_name[0] = g_pass[0] = 0;
    g_focus = 0;
    strcpy(g_msg, "");
    ttymode(0, 1 << TL_NDELAY);         // the keys, without waiting for them
    draw();
    for (;;) {
        if (gfx_wait())                 // (the user was on another console: the screen is blank again)
            draw();
        int go = 0, keys = 0;
        if (gfx_mouse(m) >= 0 && (m[0] || m[1] || (m[2] & 0x100))) {
            ptr_hide();
            g_px += m[0];
            g_py -= m[1];
            if (g_px < 0) g_px = 0;
            if (g_px > 319) g_px = 319;
            if (g_py < 0) g_py = 0;
            if (g_py > 199) g_py = 199;
            if (m[2] & 0x100) {         // a click: a field, a button
                int x = g_px >> 2, y = g_py;
                if (x >= FX && x < FX + FW && y >= NAME_Y && y < NAME_Y + 12)
                    focus(0);
                else if (x >= FX && x < FX + FW && y >= PASS_Y && y < PASS_Y + 12)
                    focus(1);
                else if (y >= BTN_Y && y < BTN_Y + 14 && x >= OKX && x < OKX + BW)
                    go = 1;
                else if (y >= BTN_Y && y < BTN_Y + 14 && x >= CANX && x < CANX + BW)
                    return -1;
            }
            ptr_show();
        }
        while (read(0, &c, 1) > 0) {
            if (!keys++)
                ptr_hide();
            if (c == 27) {              // ESC: Cancel; ESC [ and a letter is a cursor key: nothing
                if (read(0, &c, 1) <= 0)
                    return -1;
                while (read(0, &c, 1) > 0 && (c < 'A' || c == '['))
                    ;
            } else if (c == 9)
                focus(!g_focus);
            else if (c == 13 || c == 10) {
                if (g_focus)
                    go = 1;
                else
                    focus(1);
            } else
                typed(c);
        }
        if (keys)
            ptr_show();
        if (go) {
            message("Checking ...");
            int uid = pw_user(g_name, g_pass);
            memset(g_pass, 0, sizeof g_pass);
            if (uid >= 0 && !pw_expired(g_name)) {
                g_fails = 0;
                g_last[0] = 0;
                authlog("desklogin: session opened for ", g_name);
                return uid;
            }
            if (uid < 0)
                failed(g_name);
            g_focus = 1;
            ptr_hide();
            field(0);
            field(1);
            ptr_show();
            message(uid < 0 ? "Wrong name or password" : "Expired: use the console");
            msleep(2000);
            while (read(0, &c, 1) > 0)  // (what was typed meanwhile)
                ;
        }
    }
}

int my_pgid()                           // this process's group: the screen is given to the terminal's foreground
{
    char b[64];
    int me = getpid();
    for (int slot = 0; slot < 24; slot++)
        if (sysinfo(SI_PROC, slot, b) >= 0 && b[0] && (b[1] & 255) == me)
            return b[3] & 255;
    return me;
}

// The session: this process becomes the user, as login does it, and is startx.
int session(int uid)
{
    char line[128], *f[7], num[8], name[32];
    int four[4];
    four[0] = four[1] = four[2] = four[3] = -1;
    itoa(uid, num);
    if (getuid() != 0 || !pw_line("/etc/passwd", 2, num, line, sizeof line, f))
        return 1;
    int gid = atoi(f[3]), n = 0;
    strcpy(name, f[0]);
    char home[64];
    home[0] = 0;
    if (strlen(f[5]) < 63)
        strcpy(home, f[5]);
    int fd = open("/etc/group", O_RDONLY, 0);           // its other groups: those that name it
    if (fd >= 0) {
        int len = read(fd, pw_file, 1023), i = 0, u = strlen(name);
        close(fd);
        pw_file[len > 0 ? len : 0] = 0;
        while (pw_file[i] && n < 4) {
            char *l = pw_file + i, *e = strchr(l, '\n'), *p = l, *g = 0;
            int colons = 0;
            if (e)
                *e = 0;
            for (; *p && colons < 3; p++)
                if (*p == ':' && ++colons == 2)
                    g = p + 1;
            while (g && *p) {           // the members, between commas
                int k = 0;
                while (p[k] && p[k] != ',' && p[k] != '\r')
                    k++;
                if (k == u && !memcmp(p, name, u)) {
                    four[n++] = atoi(g);
                    break;
                }
                p += k;
                if (*p)
                    p++;
            }
            if (!e)
                break;
            i = e + 1 - pw_file;
        }
    }
    ioctl(0, TIOCSPGRP, my_pgid());     // (the screen is its group's: the desktop is of it)
    ttylogin(0, uid, 1);
    struct stat st;
    if (home[0] && stat(home, &st) < 0 && mkdir(home, 0700) == 0)       // (a home that is not there yet)
        chown(home, uid, gid);
    if (setgroups(four) < 0 || setgid(gid) < 0 || setuid(uid) < 0 || getuid() != uid)
        return 1;                       // (never on as root by accident)
    if (!home[0] || chdir(home) < 0)
        chdir("/");
    exec("/usr/bin/startx", "");
    return 1;
}

int main(int argc, char **argv)
{
    char b[64], fds[4];
    if (argc > 2 && !strcmp(argv[1], "-s"))
        return session(atoi(argv[2]));
    if (getuid() != 0) {
        printf("desklogin: root's, at boot (Settings: Desktop at boot)\n");
        return 1;
    }
    int k = sysinfo(SI_MEM, 0, b) < 0 ? 0 : (b[0] & 255) | (b[1] & 255) << 8;
    if (k < 1024 && !(argc > 1 && !strcmp(argv[1], "-f")))
        return 0;                       // (no desktop on this machine: the console's login as ever)
    if (sysinfo(SI_TERM, 0, b) < 0 || b[30])
        return 0;                       // (somebody is logged in on the first console: theirs)
    int fd = open("/dev/tty1", O_RDWR, 0);
    if (fd < 0)
        return 1;
    while (fd < 2)                      // (it was started with no descriptors: 0, 1 and 2 are the console)
        fd = open("/dev/tty1", O_RDWR, 0);
    if (vtctl(5, 0) < 0)                // the first console is this process's terminal
        return 1;
    int me = getpid();
    for (int slot = 0; slot < 24; slot++)       // the login that waits there goes: nothing of it is lost
        if (sysinfo(SI_PROC, slot, b) >= 0 && b[0] && b[0] != 5 && b[24] == 0 && (b[1] & 255) != me)
            kill(b[1] & 255, SIGKILL);
    msleep(200);
    g_p0 = gfx_pen(1, 0);
    g_p1 = gfx_pen(1, 1);
    g_p2 = gfx_pen(1, 2);
    tab_make(g_tab[0], 1, 0);
    tab_make(g_tab[1], 1, 2);
    tab_make(g_tab[2], 0, 1);
    ptr_make();
    for (;;) {
        ioctl(0, TIOCSPGRP, my_pgid());
        while (gfx_open(1) < 0)         // (the screen shows another console: when it shows this one)
            msleep(500);
        int uid = greet();
        gfx_close();
        if (uid < 0)
            break;
        char args[16];
        strcpy(args, "-s ");
        itoa(uid, args + 3);
        fds[0] = 0;
        fds[1] = 1;
        fds[2] = 2;
        fds[3] = 1;                     // (a process group of its own)
        int pid = spawnfd("/usr/bin/desklogin", args, fds), st = 0;
        if (pid > 0)
            while (wait(&st) != pid)
                ;
        ttylogin(0, 0, 0);              // the session is over: the console is nobody's again
    }
    ttymode(0, COOKED);
    return 0;                           // (the console has no process now: init starts its login)
}
