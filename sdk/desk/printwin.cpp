// printwin.cpp - Print: a file to the printer or into a PDF, and what waits to be printed (plan item 233)
//
//      desklp [FILE [NAME]]            NAME: what it is called on the paper; a file .prN of /tmp is an editor's, and
//                                      goes when this ends
//
//      on the PC:   tools/lcc.py sdk/desk/printwin.cpp -o DESKLP --pages 18
//
// lpr (sdk/print) does it. Which printer it is: the button Printer opens a second window for ~/.lprc.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <errno.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#define FD_NOFILE
#include "filedlg.h"
#include "../print/conf.h"
#include "../print/job.h"

enum { JOBS = 8 };
int g_win, g_what, g_to, g_say, g_copies, g_size, g_list, g_b[5];
int g_set, g_sto, g_stype, g_spaper;    // the printer's window
char g_file[64], g_name[40], g_log[16], g_arg[200];
int g_small, g_quit;
int g_job[JOBS], g_nj, g_sel;           // the jobs of the list; the one chosen (0 none)
unsigned g_sum;                         // of what the list shows

void say(const char *s)
{
    ctl_text(g_win, g_say, s);
}

void where()                            // which printer, and what is printed
{
    char t[64];
    strcpy(t, "To: ");
    strcat(t, strcmp(p_to, "port") ? p_to : "the printer port");
    t[22] = 0;
    strcat(t, " (");
    strcat(t, t_name[p_type]);
    strcat(t, ")");
    ctl_text(g_win, g_to, t);
}

void what()
{
    char t[48];
    strcpy(t, "File: ");
    strcat(t, g_name[0] ? g_name : "none yet");
    t[32] = 0;
    ctl_text(g_win, g_what, t);
}

int ends(const char *s, const char *with)
{
    int n = strlen(s), k = strlen(with);
    return n >= k && !strcmp(s + n - k, with);
}

int choose()                            // a file: 1 there is one
{
    char p[64], *q;
    strcpy(p, g_file);
    if (u_dialog(0, "*", p) <= 0)
        return 0;
    strcpy(g_file, p);
    strcpy(g_name, "");
    for (q = p + strlen(p); q > p && q[-1] != '/'; q--)
        ;
    if (strlen(q) < 40)
        strcpy(g_name, q);
    what();
    return 1;
}

void arg(const char *a, int q)
{
    if (g_arg[0])
        strcat(g_arg, " ");
    if (q) strcat(g_arg, "\"");
    strcat(g_arg, a);
    if (q) strcat(g_arg, "\"");
}

// lpr with g_arg: 1 it went well; else what it says is shown
int does()
{
    char fds[4];
    struct DeskEvent e;
    int st = 1, pid, n = 0, k, log = open(g_log, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    desk_busy(1);
    say("...");
    fds[0] = 255;
    fds[1] = fds[2] = log;
    fds[3] = 0;
    pid = log < 0 ? -1 : spawnfd("/usr/bin/lpr", g_arg, fds);
    if (pid > 0)
        while (waitpid(pid, WNOHANG) == 0)
            if (desk_event(&e, 10) < 0) {
                g_quit = 1;
                break;
            }
    if (log >= 0)
        close(log);
    desk_busy(0);
    if (pid < 0) {
        say("lpr is not there");
        return 0;
    }
    log = open(g_log, O_RDONLY, 0);
    if (log >= 0) {
        n = read(log, u_buf, 200);
        close(log);
    }
    unlink(g_log);
    if (n > 0) {
        u_buf[n] = 0;
        for (k = 0; u_buf[k] && u_buf[k] != '\n'; k++)
            ;
        u_buf[k] = 0;
        k = memcmp(u_buf, "lpr: ", 5) ? 0 : 5;
        u_buf[k + 32] = 0;
        say(u_buf + k);
        st = 0;
    }
    return st;
}

void print(int pdf)
{
    char p[64];
    int n;
    if (!g_file[0] && !choose())
        return;
    g_arg[0] = 0;
    if (pdf) {                          // beside the file, or in the home directory, under its name
        if (memcmp(g_file, "/tmp/.pr", 8)) {
            strcpy(p, g_file);
            for (n = strlen(p); n > 1 && p[n - 1] != '/'; n--)
                ;
            p[n > 1 ? n - 1 : 1] = 0;
        } else
            u_home(p);
        n = strlen(g_name);
        while (n > 0 && g_name[n - 1] != '.')
            n--;
        if (!n)
            n = strlen(g_name) + 1;
        if (strlen(p) + n + 5 < 58) {
            if (p[1])
                strcat(p, "/");
            char *q = p + strlen(p);
            memcpy(q, g_name, n - 1);
            strcpy(q + n - 1, ".pdf");
        }
        if (u_dialog(1, "pdf", p) <= 0)
            return;
        arg("-o", 0);
        arg(p, 1);
    } else if (g_copies > 1) {
        arg("-n ", 0);
        u_num(g_arg, g_copies);
    }
    arg(g_small ? "-pc" : "-p", 0);
    arg("-T", 0);
    arg(g_name[0] ? g_name : "text", 1);
    arg(g_file, 1);
    if (does())
        say(pdf ? "The PDF is made" : "On its way to the printer");
}

// ---- what waits -------------------------------------------------------------------------------------------
int alive(int pid)
{
    char p[20];
    struct stat st;
    strcpy(p, "/proc/");
    u_num(p, pid);
    return pid > 0 && !stat(p, &st);
}

void jobs(int all)                      // the list as it is now; all: also if nothing has changed
{
    char name[16], path[24], h[JOBS][J_HEAD], t[40];
    int d = opendir("/tmp"), fd, n = 0, k;
    unsigned sum = 1;
    while (d >= 0 && n < JOBS && readdir(d, name) > 0) {
        if (memcmp(name, ".lp", 3) || name[3] < '0' || name[3] > '9')
            continue;
        strcpy(path, "/tmp/");
        strcat(path, name);
        fd = open(path, O_RDONLY, 0);
        if (fd < 0)
            continue;
        if (read(fd, h[n], J_HEAD) == J_HEAD) {
            g_job[n] = atoi(name + 3);
            if (!alive(h[n][J_PID] | h[n][J_PID + 1] << 8))
                h[n][J_STATE] = 9;
            sum = sum * 31 + g_job[n] * 8 + h[n][J_STATE];
            n++;
        }
        close(fd);
    }
    if (d >= 0)
        close(d);
    if (sum == g_sum && !all)
        return;
    g_sum = sum;
    g_nj = n;
    g_sel = 0;
    list_clear(g_win, g_list);
    if (!n)
        list_add(g_win, g_list, "Nothing waits");
    for (k = 0; k < n; k++) {
        h[k][J_TITLE + 10] = 0;
        fd = h[k][J_STATE];
        strcpy(t, fd == JS_PRINT ? "prints" : fd == JS_BUSY ? "not ready" : fd == JS_NET ? "no answer" : fd == 9 ? "stopped" : "waits");
        strcat(t, ": ");
        strcat(t, h[k] + J_TITLE);
        list_add(g_win, g_list, t);
    }
}

void take()                             // a job away
{
    int k;
    if (!g_nj)
        return;
    k = g_sel ? g_sel - 1 : 0;
    g_arg[0] = 0;
    arg("-k ", 0);
    u_num(g_arg, g_job[k]);
    if (does())
        say("Taken away");
    jobs(1);
}

// ---- the printer ---------------------------------------------------------------------------------------------
void set_open()
{
    if (g_set)
        return;
    g_set = win_new("Printer", 24, 40, 40, 62);
    if (g_set < 0) {
        g_set = 0;
        return;
    }
    ctl_label(g_set, 1, 3, "Port, or its address:");
    g_sto = ctl_field(g_set, 1, 12, 34, p_to);
    ctl_label(g_set, 1, 26, "It is:");
    g_stype = ctl_button(g_set, 9, 25, 9, t_name[p_type]);
    ctl_label(g_set, 20, 26, "Paper:");
    g_spaper = ctl_button(g_set, 28, 25, 9, p_letter ? "letter" : "a4");
    ctl_label(g_set, 1, 40, "RETURN in the line keeps it");
    win_show(g_set);
}

void set_keep()                         // ~/.lprc
{
    char p[64];
    int fd;
    conf_own(p);
    fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        say("~/.lprc cannot be written");
        return;
    }
    strcpy(g_arg, "printer ");
    strcat(g_arg, p_to);
    strcat(g_arg, "\ntype ");
    strcat(g_arg, t_name[p_type]);
    strcat(g_arg, p_letter ? "\npaper letter\n" : "\npaper a4\n");
    write(fd, g_arg, strlen(g_arg));
    close(fd);
    where();
}

void set_event(struct DeskEvent *e)
{
    if (e->kind == EV_CLOSE) {
        win_close(g_set);
        g_set = 0;
    } else if (e->kind == EV_ENTER) {
        strcpy(p_to, "port");
        if (e->text[0] && strlen(e->text) < 32 && !strchr(e->text, ' '))
            strcpy(p_to, e->text);
        set_keep();
        win_close(g_set);
        g_set = 0;
    } else if (e->kind == EV_CLICK) {
        if (e->ctl == g_stype) {
            p_type = (p_type + 1) % NTYPES;
            ctl_text(g_set, g_stype, t_name[p_type]);
        } else if (e->ctl == g_spaper) {
            p_letter = !p_letter;
            ctl_text(g_set, g_spaper, p_letter ? "letter" : "a4");
        }
        set_keep();
    }
}

void copies()
{
    char t[16];
    strcpy(t, "Copies: ");
    u_num(t, g_copies);
    ctl_text(g_win, g_b[3], t);
}

int main(int argc, char **argv)
{
    struct DeskEvent e;
    int i, n;
    if (desk_open() < 0) {
        printf("desklp: no desktop runs (startx)\n");
        return 1;
    }
    conf_all();
    g_copies = 1;
    if (argc > 1 && strlen(argv[1]) < 64) {
        strcpy(g_file, argv[1]);
        for (n = strlen(g_file); n > 0 && g_file[n - 1] != '/'; n--)
            ;
        if (strlen(argc > 2 ? argv[2] : g_file + n) < 40)
            strcpy(g_name, argc > 2 ? argv[2] : g_file + n);
        if (argc < 3 && !memcmp(g_file, "/tmp/.pr", 8))
            strcpy(g_name, "text");
    }
    strcpy(g_log, "/tmp/.dl");
    u_num(g_log, getpid());
    g_win = win_new("Print", 16, 24, 40, 108);
    if (g_win < 0)
        return 1;
    g_what = ctl_label(g_win, 1, 3, "");
    g_to = ctl_label(g_win, 1, 12, "");
    g_b[0] = ctl_button(g_win, 1, 23, 9, "Print");
    g_b[1] = ctl_button(g_win, 11, 23, 8, "PDF");
    g_b[2] = ctl_button(g_win, 26, 23, 11, "Printer");
    g_b[3] = ctl_button(g_win, 1, 38, 13, "Copies: 1");
    g_size = ctl_button(g_win, 16, 38, 21, "Letters: 80 a line");
    g_say = ctl_label(g_win, 1, 52, "");
    g_list = ctl_list(g_win, 1, 61, 27, 4);
    g_b[4] = ctl_button(g_win, 30, 61, 7, "Away");
    what();
    where();
    jobs(1);
    win_show(g_win);
    while (!g_quit) {
        i = desk_event(&e, 100);
        if (i < 0)
            break;
        if (!i || e.kind == EV_NONE) {
            jobs(0);
            continue;
        }
        if (e.kind == EV_QUIT)
            break;
        if (g_set && e.win == g_set) {
            set_event(&e);
            continue;
        }
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SELECT)
            g_sel = e.key + 1;
        if (e.kind != EV_CLICK)
            continue;
        if (e.ctl == g_b[0] || e.ctl == g_b[1]) {
            print(e.ctl == g_b[1]);
            jobs(1);
        } else if (e.ctl == g_b[2])
            set_open();
        else if (e.ctl == g_b[3]) {
            g_copies = g_copies % 9 + 1;
            copies();
        } else if (e.ctl == g_size) {
            g_small = !g_small;
            ctl_text(g_win, g_size, g_small ? "Letters: 132 a line" : "Letters: 80 a line");
        } else if (e.ctl == g_b[4])
            take();
    }
    if (!memcmp(g_file, "/tmp/.pr", 8))
        unlink(g_file);
    if (g_set)
        win_close(g_set);
    win_close(g_win);
    desk_close();
    return 0;
}
