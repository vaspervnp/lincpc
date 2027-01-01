// discs.cpp - Discs: a floppy into a file and back, and an empty one (plan item 234)
//
//      deskdisc
//
//      on the PC:   tools/lcc.py sdk/desk/discs.cpp -o DESKDSK --pages 16
//
// dsk (sdk/dsk) does it, without a console; what it says goes into a file of /tmp, whose end is shown while it works.
// Before a disc is written, the buttons turn into Go on and Cancel.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#define U_BUF 256
#include "util.h"
#define FD_NOFILE
#include "filedlg.h"

enum { NONE, TOFILE, TODISC, EMPTY, SYSTEM };
int g_win, g_drive, g_b[4], g_say, g_say2, g_bar;
int g_unit, g_ask, g_pid;               // the drive; what waits for Go on; dsk, while it runs
char g_file[64], g_log[16], g_arg[100];

void say(const char *a, const char *b)
{
    ctl_text(g_win, g_say, a);
    ctl_text(g_win, g_say2, b);
}

void buttons()
{
    ctl_text(g_win, g_b[0], g_ask ? "Go on" : "Disc to file");
    ctl_text(g_win, g_b[1], g_ask ? "Cancel" : "File to disc");
    ctl_text(g_win, g_b[2], g_ask ? "" : "Empty DATA disc");
    ctl_text(g_win, g_b[3], g_ask ? "" : "Empty SYSTEM disc");
}

void drive()
{
    ctl_text(g_win, g_drive, g_unit ? "Drive: B" : "Drive: A");
}

void tail(int over)                     // the end of what dsk wrote: a line, without what \r wrote over
{
    char line[80], t[14];
    int fd = open(g_log, O_RDONLY, 0), n = 0, k, i, tr;
    struct stat st;
    if (fd < 0)
        return;
    if (!stat(g_log, &st) && st.st_size > 200)
        lseek(fd, st.st_size - 200);
    while ((k = read(fd, u_buf + n, 200 - n)) > 0)
        n += k;
    close(fd);
    while (n && (u_buf[n - 1] == '\n' || u_buf[n - 1] == ' '))
        n--;
    u_buf[n] = 0;
    for (i = n; i && u_buf[i - 1] != '\n' && u_buf[i - 1] != '\r'; i--)
        ;
    if (n - i > 78)
        i = n - 78;
    strcpy(line, u_buf + i);
    if (!over) {
        if (memcmp(line, "Track ", 6))
            return;
        tr = atoi(line + 6);
        strcpy(t, "Track ");
        u_num(t, tr);
        ctl_text(g_win, g_say, t);
        for (i = 0; i < 28; i++)        // (so far of 40 tracks)
            line[i] = i * 10 < tr * 7 ? '#' : '.';
        line[28] = 0;
        ctl_text(g_win, g_say2, line);
        return;
    }
    for (i = strlen(line) > 32 ? 32 : strlen(line); i && line[i] && line[i] != ' '; i--)
        ;                               // on two lines, 32 letters each
    if (strlen(line) <= 32)
        say(line, "");
    else {
        line[i ? i : 32] = 0;
        say(line, line + (i ? i + 1 : 33));
    }
}

void tool(const char *name)             // mount or umount, if there is anything to do for it
{
    char f[4];
    int pid, nul = open("/dev/null", O_RDWR, 0);
    f[0] = f[1] = f[2] = nul;
    f[3] = 0;
    pid = spawnfd(name, "/media/fd0", f);
    close(nul);
    if (pid > 0)
        waitpid(pid, 0);
}

void go(int what)
{
    char fds[4];
    int log;
    if (!g_unit)
        tool("/bin/umount");
    strcpy(g_arg, what == TOFILE ? "read " : what == TODISC ? "write -y " : what == EMPTY ? "format -y " : "format -s -y ");
    if (g_unit)
        strcat(g_arg, "-b ");
    if (what == TOFILE || what == TODISC) {
        strcat(g_arg, "\"");
        strcat(g_arg, g_file);
        strcat(g_arg, "\"");
    }
    log = open(g_log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    fds[0] = 255;
    fds[1] = fds[2] = log;
    fds[3] = 0;
    say("The disc starts ...", "");
    g_pid = log < 0 ? -1 : spawnfd("/usr/bin/dsk", g_arg, fds);
    if (log >= 0)
        close(log);
    if (g_pid <= 0) {
        g_pid = 0;
        say("dsk is not there", "");
    }
}

void choose(int what)                   // a button
{
    if (g_pid) {
        return;
    }
    if (what == TOFILE || what == TODISC) {
        if (!g_file[0])
            strcpy(g_file, "/mnt");
        if (u_dialog(what == TOFILE, "dsk", g_file) <= 0)
            return;
    }
    if (what == TOFILE) {
        go(what);
        return;
    }
    g_ask = what;
    buttons();
    say("All that is on the disc goes,", g_unit ? "in drive B. Go on?" : "in drive A. Go on?");
}

int main(int argc, char **argv)
{
    struct DeskEvent e;
    int i, k;
    if (desk_open() < 0) {
        printf("deskdisc: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_log, "/tmp/.dd");
    u_num(g_log, getpid());
    g_win = win_new("Discs", 18, 30, 40, 82);
    if (g_win < 0)
        return 1;
    g_drive = ctl_button(g_win, 1, 3, 12, "Drive: A");
    g_b[0] = ctl_button(g_win, 1, 17, 17, "Disc to file");
    g_b[1] = ctl_button(g_win, 20, 17, 17, "File to disc");
    g_b[2] = ctl_button(g_win, 1, 31, 17, "Empty DATA disc");
    g_b[3] = ctl_button(g_win, 20, 31, 17, "Empty SYSTEM disc");
    g_say = ctl_label(g_win, 1, 48, "A disc is 191K: name a file on");
    g_say2 = ctl_label(g_win, 1, 57, "the SD card, /mnt");
    win_show(g_win);
    for (;;) {
        i = desk_event(&e, g_pid ? 20 : -1);
        if (i < 0)
            break;
        if (g_pid && waitpid(g_pid, WNOHANG) == g_pid) {
            g_pid = 0;
            tail(1);
            unlink(g_log);
        } else if (g_pid)
            tail(0);
        if (!i || e.kind == EV_NONE)
            continue;
        if (e.kind == EV_QUIT)
            break;
        if (e.kind == EV_CLOSE) {
            if (!g_pid)
                break;
            continue;                   // (the drive would go on turning)
        }
        if (e.kind != EV_CLICK || g_pid)
            continue;
        for (k = 0; k < 4 && e.ctl != g_b[k]; k++)
            ;
        if (g_ask) {
            if (k > 1)
                continue;
            i = g_ask;
            g_ask = 0;
            buttons();
            say("", "");
            if (!k)
                go(i);
        } else if (e.ctl == g_drive) {
            g_unit = !g_unit;
            drive();
        } else if (k < 4)
            choose(k + 1);
    }
    win_close(g_win);
    desk_close();
    return 0;
}
