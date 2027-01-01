// calwatch.cpp - tells what the calendar says is to be told (plan item 205)
//
//      calwatch                    started with the desktop: /usr/share/desk/auto/calendar
//
//      on the PC:   tools/lcc.py sdk/desk/calwatch.cpp -o CALWATCH --pages 16
//
// It sleeps from minute to minute. The file (cal.h) is read only when it has changed, or when something is
// due: what is kept of it is the minute of the next thing to tell. Then a window comes to the front with
// what it is, and a sound; it waits for OK, or comes again in ten minutes. ~/.calendar.told has the
// minute up to which all was told: what fell due while the machine was off, a day at most, is told at the
// next start. It ends with the desktop. Once an hour it starts davsync (plan item 257), for a user who has used that.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#define U_BUF 256
#include "cal.h"
#include "jingle.h"

enum { LINES = 5, WIDE = 40 };
char g_path[80], g_told[84], g_people[80], g_dav[80];
long g_last, g_next;                    // all is told up to this minute (since 1980); the next one
long g_seen;                            // the minute at the last look
unsigned g_key[6];                      // the file's size, time and date when it was read, and the contacts'
char g_line[LINES][WIDE + 14];          // what is to be told now
char g_put[LINES][WIDE + 14];           // what was put off
int g_nput;
int g_n, g_boss;                        // so many; the process that started this one

long now()
{
    struct lc_time t;
    gettime(&t);
    if (t.year < 1980 || t.year > 2068)
        return 0;
    return (long)ca_day(t.year, t.month, t.day) * 1440 + t.hour * 60 + t.minute;
}

int parent()                            // 0: it has ended
{
    char b[64];
    for (int k = 0; k < 24; k++)
        if (sysinfo(SI_PROC, k, b) >= 0 && b[0] && b[0] != 5 && b[1] == getpid())
            return b[2];
    return 0;
}

// What is to be told of an entry after `from`, and up to `to`: into g_line. After `to`: the first of all is g_next.
void due(struct CalItem *e, long from, long to)
{
    if (e->warn == CA_NONE)
        return;
    int min = e->min == CA_ALL ? CA_NINE : e->min;
    int day = (int)((from + e->warn) / 1440), end = (int)((to + 1440 + e->warn) / 1440);
    for (; day <= end; day++) {
        ca_date(day);
        if (!ca_on(e, day))
            continue;
        long at = (long)day * 1440 + min - e->warn;
        if (at <= from)
            continue;
        if (at > to) {
            if (at < g_next)
                g_next = at;
            break;
        }
        if (at <= g_seen && at + e->warn < to)      // (written down for a time that was over already)
            continue;
        if (g_n == LINES)
            break;
        char *t = g_line[g_n++];
        t[0] = 0;
        if (day != (int)(to / 1440)) {              // (another day than today: its date)
            u_num(t, ca_d);
            strcat(t, "/");
            u_num(t, ca_m);
            strcat(t, " ");
        }
        if (e->min != CA_ALL) {
            int l = strlen(t);
            ca_two(t + l, min / 60);
            t[l + 2] = ':';
            ca_two(t + l + 3, min % 60);
            t[l + 5] = ' ';
            t[l + 6] = 0;
        }
        if (e->rep == 'b') {
            strcat(t, "Birthday: ");
            ca_years(e, ca_y);
        }
        strcat(t, e->text);
    }
}

void look(long from, long to)           // all the entries, and the birthdays
{
    char line[PE_LINE];
    CalItem e;
    g_n = 0;
    g_next = to + 1440;                 // (looked at again in a day, in any case)
    if (pe_open(g_path) >= 0)
        while (pe_line(line))
            if (ca_line(line, &e))
                due(&e, from, to);
    if (pe_open(g_people) >= 0)
        while (pe_line(line))
            if (ca_birth(line, &e))
                due(&e, from, to);
}

int changed(const char *path, unsigned *key)
{
    struct stat st;
    if (stat(path, &st) < 0)
        memset(&st, 0, sizeof st);
    if (st.st_size == key[0] && st.st_time == key[1] && st.st_date == key[2])
        return 0;
    key[0] = st.st_size;
    key[1] = st.st_time;
    key[2] = st.st_date;
    return 1;
}

void told(long at)                      // all up to there is told
{
    char t[14];
    int k = 13;
    long v = at;
    g_last = at;
    t[13] = 0;
    while (v && k) {
        t[--k] = '0' + (int)(v % 10);
        v /= 10;
    }
    int fd = open(g_told, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) {
        write(fd, t + k, 13 - k);
        close(fd);
    }
}

long told_before()                      // what the file says, 0: nothing
{
    char t[14];
    long v = 0;
    int fd = open(g_told, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, t, 13);
    if (fd >= 0)
        close(fd);
    for (int k = 0; k < n && t[k] >= '0' && t[k] <= '9'; k++)
        v = v * 10 + t[k] - '0';
    return v;
}

int tell()                              // the window: 1 it is done with, 0 again in ten minutes, -1 the desktop ends
{
    struct DeskEvent e;
    int r = 1;
    if (desk_open() < 0)
        return -1;
    int w = win_new("Reminder", 24, 50, WIDE, 32 + g_n * 10);
    if (w < 0) {
        desk_close();
        return 0;
    }
    ctl_icon(w, 2, 5, ICON_CALENDAR);
    for (int k = 0; k < g_n; k++) {
        char *t = g_line[k];            // (a label has 32 characters)
        int n = strlen(t);
        if (n > 31)
            n = 31;
        while (n && (t[n] & 0xC0) == 0x80)
            n--;
        t[n] = 0;
        ctl_label(w, 5, 5 + k * 10, t);
    }
    int ok = ctl_button(w, 2, 10 + g_n * 10, 8, "OK");
    int later = ctl_button(w, 13, 10 + g_n * 10, 25, "Again in 10 minutes");
    win_show(w);
    jingle_play(1);
    int plays = 1;
    for (;;) {
        int got = desk_event(&e, plays ? 10 : -1);
        if (plays && jingle_over()) {
            snd_close();
            plays = 0;
        }
        if (got < 0) {
            r = -1;
            break;
        }
        if (!got || (e.kind != EV_CLOSE && e.kind != EV_CLICK && (e.kind != EV_KEY || e.key != 13)))
            continue;
        if (e.kind == EV_CLICK && e.ctl == later)
            r = 0;
        break;
    }
    if (plays) {
        snd_stop(7);
        snd_close();
    }
    if (r >= 0)
        win_close(w);
    desk_close();
    return r;
}

int main()
{
    struct lc_time t;
    struct stat st;
    char fds[4];
    int sync = 3, child = 0;            // the first time some minutes after the start
    long again = 0;                     // the minute at which what was put off comes again
    ca_people(g_people);
    ca_path(g_path);
    strcpy(g_dav, g_path);
    strcpy(g_dav + strlen(g_dav) - 9, ".davsync");
    strcpy(g_told, g_path);
    strcat(g_told, ".told");
    g_boss = parent();
    long m = now();
    g_last = told_before();
    if (!g_last || g_last > m)
        g_last = m;
    else if (g_last < m - 1440)
        g_last = m - 1440;
    g_seen = g_last;
    g_next = 0;                         // (the file is read at once)
    for (;;) {
        m = now();
        if (changed(g_path, g_key) | changed(g_people, g_key + 3))
            g_next = 0;
        if (m < g_last - 1440)          // (the clock was set back)
            g_last = m;
        g_n = 0;
        if (m >= g_next) {
            look(g_last, m);
            if (g_n)
                told(m);
            else
                g_last = m;
        }
        g_seen = m;
        if (again && m >= again) {
            for (int k = 0; k < g_nput && g_n < LINES; k++)
                strcpy(g_line[g_n++], g_put[k]);
            again = 0;
        }
        if (g_n) {
            int r = tell();
            if (r < 0)
                break;
            if (!r) {
                memcpy((char *)g_put, (char *)g_line, sizeof g_put);
                g_nput = g_n;
                again = now() + 10;
            }
            continue;
        }
        if (child > 0 && waitpid(child, WNOHANG))
            child = 0;
        if (!--sync) {                  // once an hour: the same as the server's, for who has used davsync
            sync = 60;
            if (!child && stat(g_dav, &st) == 0 && st.st_size) {
                int fd = open("/dev/null", O_RDWR, 0);
                fds[0] = fds[1] = fds[2] = fd;
                fds[3] = 0;
                child = spawnfd("/usr/bin/davsync", "-q", fds);
                close(fd);
            }
        }
        gettime(&t);
        for (int left = 60 - t.second; left > 0; left -= 20) {     // to the next minute, and is the desktop there?
            sleep(left > 20 ? 20 : left);
            if (parent() != g_boss)
                return 0;
        }
    }
    return 0;
}
