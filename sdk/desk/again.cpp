// again.cpp - what was open when the desktop ended opens again with it (plan item 261)
//
//      deskagain                   started with the desktop: /usr/share/desk/auto/again. It opens what ~/.reopen says, then looks on
//      deskagain -w                only looks on (Screen starts it so, when one wants this from now on)
//
//      on the PC:   tools/lcc.py sdk/desk/again.cpp -o DESKAGAIN --pages 18
//
// It does nothing, and ends at once, without "reopen 1" in ~/.deskrc. Else it looks every ten seconds which of the desktop's own
// programs run, and when that has been the same twice and is not what ~/.reopen says, writes it there: so the file is right when
// the machine is switched off without a word. A program that shows a file tells (filedlg.h: u_mine) which, in /tmp/.session.
// ~/.reopen is gone while it is being opened: should that be what stops the machine, the next start is without it.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "rc.h"

#define LOG "/tmp/.session"
enum { MOST = 8, TICKS = 10000 };
struct Shows { int pid; char file[66]; };
struct Shows g_s[MOST];                 // who shows which file
struct Known { char name[10], path[14]; };      // a process's name has eight letters: the program's
struct Known g_k[MOST];
int g_ns, g_nk, g_boss;
long g_read;                            // so much of the log is read
char g_list[70];
char g_now[640], g_last[640], g_kept[640];

const char *g_not = "desklogi\0desksave\0deskagai\0deskopen\0desklook\0deskset\0desksett\0";       // these come and go by themselves

int parent(int pid)
{
    char b[64];
    for (int k = 0; k < 24; k++)
        if (sysinfo(SI_PROC, k, b) >= 0 && b[0] && b[0] != 5 && b[1] == pid)
            return b[2];
    return 0;
}

void file_of(char *l)                   // "PID /a/file"
{
    int pid = atoi(l), k;
    char *p = strchr(l, ' ');
    if (!p || strlen(p + 1) > 65)
        return;
    for (k = 0; k < g_ns && g_s[k].pid != pid; k++)
        ;
    if (k == MOST)
        return;
    if (k == g_ns)
        g_ns++;
    g_s[k].pid = pid;
    strcpy(g_s[k].file, p + 1);
}

void log_()                             // what the programs have said since the last look
{
    char l[80];
    int fd = open(LOG, O_RDONLY, 0), n, k = 0, i;
    if (fd < 0)
        return;
    lseek(fd, g_read);
    while ((n = read(fd, u_buf, 256)) > 0)
        for (i = 0; i < n; i++) {
            if (u_buf[i] != '\n') {
                if (k < 79)
                    l[k++] = u_buf[i];
                continue;
            }
            l[k] = 0;
            g_read += k + 1;
            k = 0;
            file_of(l);
        }
    close(fd);
    if (g_read > 2000) {
        close(open(LOG, O_WRONLY | O_TRUNC, 0));
        g_read = 0;
    }
}

const char *program(const char *name)   // /usr/bin/..., whose first eight letters those are; "" there is none
{
    char e[20];
    struct stat st;
    int k, d;
    for (k = 0; k < g_nk; k++)
        if (!strcmp(g_k[k].name, name))
            return g_k[k].path;
    if (g_nk == MOST)
        g_nk = 0;
    k = g_nk++;
    strcpy(g_k[k].name, name);
    strcpy(g_k[k].path, name);
    strcpy(e, "/usr/bin/");
    strcat(e, name);
    if (stat(e, &st) == 0)
        return name;
    g_k[k].path[0] = 0;
    d = opendir("/usr/bin");
    while (d >= 0 && readdir(d, e))
        if (!memcmp(e, name, 8) && strlen(e) < 14 && !strchr(e, '.')) {
            strcpy(g_k[k].path, e);
            break;
        }
    if (d >= 0)
        close(d);
    return g_k[k].path;
}

int known(const char *name)             // a program of the desktop, which one opens
{
    const char *p;
    for (p = g_not; *p; p += strlen(p) + 1)
        if (!strcmp(p, name))
            return 0;
    return !memcmp(name, "desk", 4) && strcmp(name, "desk") || !strcmp(name, "workbenc") || !strcmp(name, "calculat") || !strcmp(name, "sbhelp") || !strcmp(name, "netchess");
}

void look()                             // what is open, into g_now
{
    char b[65];
    const char *p;
    int slot, k, n = 0;
    log_();
    g_now[0] = 0;
    for (k = 0; k < g_ns; k++)
        if (!parent(g_s[k].pid)) {      // (it has ended)
            memcpy((char *)&g_s[k], (char *)&g_s[--g_ns], sizeof g_s[0]);
            k--;
        }
    for (slot = 0; slot < 24 && n < MOST; slot++) {
        if (sysinfo(SI_PROC, slot, b) < 0 || !b[0] || b[0] == 5)
            continue;
        b[60] = 0;
        for (k = 0; k < g_ns && g_s[k].pid != b[1]; k++)
            ;
        if (!known(b + 52) || (b[2] != g_boss && k == g_ns))
            continue;
        p = program(b + 52);
        if (!*p || strlen(g_now) > 540)
            continue;
        strcat(g_now, "/usr/bin/");
        strcat(g_now, p);
        if (k < g_ns && g_s[k].file[0]) {
            strcat(g_now, " ");
            strcat(g_now, g_s[k].file);
        }
        strcat(g_now, "\n");
        n++;
    }
}

void open_again()
{
    char *p, *e;
    int fd = open(g_list, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, g_kept, 639);
    if (fd >= 0)
        close(fd);
    g_kept[n > 0 ? n : 0] = 0;
    unlink(g_list);
    for (p = g_kept; *p; p = e + 1) {
        e = strchr(p, '\n');
        if (!e)
            break;
        *e = 0;
        if (strlen(p) < 61)             // (what a message holds)
            desk_run(p);
        msleep(2500);
    }
    g_kept[0] = 0;
}

int main(int argc, char **argv)
{
    char b[64];
    int fd, n, k;
    if (!rc_get("reopen", 0) || desk_open() < 0)
        return 0;
    g_boss = parent(getpid());
    for (n = k = 0; k < 24; k++)        // one is enough
        n += sysinfo(SI_PROC, k, b) >= 0 && b[0] && b[0] != 5 && !memcmp(b + 52, "deskagai", 8);
    if (n > 1)
        return 0;
    close(open(LOG, O_WRONLY | O_CREAT | O_TRUNC, 0666));
    u_home(g_list);
    strcat(g_list, strcmp(g_list, "/") ? "/.reopen" : ".reopen");
    if (argc < 2)
        open_again();
    for (;;) {
        msleep(TICKS);
        if (parent(getpid()) != g_boss || !g_boss)
            break;
        look();
        if (!strcmp(g_now, g_last) && strcmp(g_now, g_kept)) {
            if (!rc_get("reopen", 0))
                break;
            strcpy(g_kept, g_now);
            fd = open(g_list, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            if (fd >= 0) {
                write(fd, g_kept, strlen(g_kept));
                close(fd);
            }
        }
        strcpy(g_last, g_now);
    }
    unlink(LOG);
    return 0;
}
