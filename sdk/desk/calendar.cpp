// calendar.cpp - Calendar: a month, and what is written for its days (plan item 205)
//
//      deskcal [file]              the user's own is ~/.calendar
//
//      on the PC:   tools/lcc.py sdk/desk/calendar.cpp -o DESKCAL --pages 41
//
// The month above, the day that is chosen below it. A line typed is an entry for that day: "18:30
// Dentist", or without a time for the whole day. A click on an entry has it in the field, to be written
// anew; the buttons say how it comes again and how long before it is told. The telling is
// calwatch's, which starts with the desktop and reads the same file (cal.h). The birthdays of the user's
// contacts show too; they are written in Contacts (plan item 236).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#define U_BUF 512
#include "cal.h"
#include "keys.h"
#include "syncer.h"

enum { NMAX = 120, COLS = 36, DAYS = 8, ROWS = 8 + DAYS, CUT = 26, BMAX = 8, BROOM = 1100 };
CalItem g_e[NMAX + BMAX];              // (the last: the birthdays of the day that is chosen)
char *g_birth;                          // all of them: month, day, year (2), the name with its 0
int g_nbirth;                           // so many bytes
int g_n;                                // so many entries
int g_seen[NMAX + BMAX], g_nseen;              // those of the day that is chosen, in the order of their times
int g_top;                              // the first of them that shows
int g_day, g_today;                     // the day that is chosen; today
int g_y, g_m;                           // the month that shows
int g_cho = -1;                         // the entry that is chosen (its place in g_e)
int g_edit;                             // it is in the field: RETURN writes it anew
char g_mark[32];                        // the days of the month that have something
char g_line[36];                        // what is being typed (the field shows it; the cursor keys choose days)
char g_path[80];
int g_win, g_grid, g_head, g_field, g_b[6];
int g_lost;                             // the file could not be written

const char *g_mon[12] = {"January", "February", "March", "April", "May", "June", "July", "August", "September",
                         "October", "November", "December"};
const char *g_dow[7] = {"Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday"};
const char g_reps[6] = "-dwmy";
const char *g_repn[5] = {"no", "day", "week", "month", "year"};
enum { NWARN = 7 };
const int g_warn[NWARN] = {-1, 0, 5, 15, 30, 60, 1440};
const char *g_warnn[NWARN] = {"no", "then", "5 min", "15 min", "30 min", "1 hour", "1 day"};

int now_day()
{
    struct lc_time t;
    gettime(&t);
    return t.year < 1980 || t.year > 2068 ? 0 : ca_day(t.year, t.month, t.day);
}

// ---- the file -----------------------------------------------------------------------------------
void load()
{
    char line[80];
    sy_other(g_path);
    int fd = open(g_path, O_RDONLY, 0), n, k = 0;
    g_n = 0;
    while (fd >= 0 && (n = read(fd, u_buf, U_BUF)) > 0)
        for (int i = 0; i < n; i++)
            if (u_buf[i] != '\n') {
                if (k < 79 && u_buf[i] != '\r')
                    line[k++] = u_buf[i];
            } else {
                line[k] = 0;
                k = 0;
                if (g_n < NMAX && line[0] != '#' && ca_line(line, &g_e[g_n]))
                    g_n++;
            }
    if (fd >= 0)
        close(fd);
}

void births()                           // the birthdays out of the contacts
{
    char line[PE_LINE], *p;
    CalItem e;
    g_nbirth = 0;
    ca_people(line);
    if (pe_open(line) < 0)
        return;
    while (pe_line(line))
        if (ca_birth(line, &e) && g_nbirth + (int)strlen(e.text) + 5 <= BROOM) {
            p = g_birth + g_nbirth;
            ca_date(e.day);
            p[0] = ca_m;
            p[1] = ca_d;
            *(int *)(p + 2) = e.born;
            strcpy(p + 4, e.text);
            g_nbirth += strlen(e.text) + 5;
        }
}

void w_line(int fd, const CalItem *e)
{
    char t[80];
    ca_date(e->day);
    itoa(ca_y, t);
    t[4] = t[7] = '-';
    ca_two(t + 5, ca_m);
    ca_two(t + 8, ca_d);
    t[10] = ' ';
    if (e->min == CA_ALL)
        memcpy(t + 11, "--:--", 5);
    else {
        ca_two(t + 11, e->min / 60);
        t[13] = ':';
        ca_two(t + 14, e->min % 60);
    }
    t[16] = ' ';
    t[17] = e->rep;
    t[18] = ' ';
    if (e->warn == CA_NONE)
        strcpy(t + 19, "-");
    else
        itoa(e->warn, t + 19);
    strcat(t, " ");
    strcat(t, e->text);
    strcat(t, "\n");
    int n = strlen(t);
    if (write(fd, t, n) != n)
        g_lost = 1;
}

void store()                            // the lines with a # first, then the entries, in the order of their days
{
    char tmp[84], line[80];
    int n, k = 0;
    strcpy(tmp, g_path);
    strcat(tmp, "~");
    g_lost = 0;
    int out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600), in = open(g_path, O_RDONLY, 0);
    if (out < 0)
        g_lost = 1;
    while (out >= 0 && in >= 0 && (n = read(in, u_buf, U_BUF)) > 0)
        for (int i = 0; i < n; i++) {
            if (k < 79)
                line[k++] = u_buf[i];
            if (u_buf[i] == '\n') {
                if (line[0] == '#')
                    write(out, line, k);
                k = 0;
            }
        }
    if (in >= 0)
        close(in);
    for (int i = 0; out >= 0 && i < g_n; i++)
        w_line(out, &g_e[i]);
    if (out >= 0 && close(out) < 0)
        g_lost = 1;
    if (g_lost)
        unlink(tmp);
    else {
        unlink(g_path);
        rename(tmp, g_path);
    }
    sy_other(g_path);
}

// ---- what shows ----------------------------------------------------------------------------------
int cells(const char *s)                // so many columns: a letter of UTF-8 is one
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void draw_month()
{
    char t[COLS + 2], st[COLS];
    strcpy(t, g_mon[g_m - 1]);
    strcat(t, " ");
    u_num(t, g_y);
    while (strlen(t) < 15)
        strcat(t, " ");
    ctl_text(g_win, g_head, t);
    int d = 1 - ca_week(ca_day(g_y, g_m, 1)), last = ca_days(g_y, g_m), first = ca_day(g_y, g_m, 1);
    for (int r = 1; r < 7; r++) {
        memset(t, ' ', COLS);
        t[COLS] = 0;
        memset(st, GA_PLAIN, COLS);
        for (int c = 0; c < 7; c++, d++)
            if (d >= 1 && d <= last) {
                char *p = t + c * 5;
                if (d > 9)
                    p[1] = '0' + d / 10;
                p[2] = '0' + d % 10;
                if (g_mark[d])
                    p[3] = '*';
                if (first + d - 1 == g_today) {
                    p[0] = '[';
                    p[4] = ']';
                }
                if (first + d - 1 == g_day)
                    memset(st + c * 5, GA_CODE, 5);
            }
        grid_put(g_win, g_grid, r, 0, t);
        grid_style(g_win, g_grid, r, 0, st, COLS);
    }
}

void draw_day()                         // its name, and its entries
{
    char t[80], st[COLS];
    ca_date(g_day);
    strcpy(t, " ");
    strcat(t, g_dow[ca_week(g_day)]);
    strcat(t, " ");
    u_num(t, ca_d);
    strcat(t, " ");
    strcat(t, g_mon[ca_m - 1]);
    int k = strlen(t);
    while (k < COLS)
        t[k++] = ' ';
    t[COLS] = 0;
    if (g_top)
        t[COLS - 5] = '^';              // (more above, more below)
    if (g_top + DAYS < g_nseen)
        t[COLS - 3] = 'v';
    grid_put(g_win, g_grid, 7, 0, t);
    memset(st, GA_HEAD, COLS);
    grid_style(g_win, g_grid, 7, 0, st, COLS);
    for (int r = 0; r < DAYS; r++) {
        int inv = 0;
        t[0] = 0;
        if (g_top + r < g_nseen) {
            CalItem *e = &g_e[g_seen[g_top + r]];
            inv = g_seen[g_top + r] == g_cho;
            strcpy(t, "      ");
            if (e->min != CA_ALL) {
                ca_two(t, e->min / 60);
                t[2] = ':';
                ca_two(t + 3, e->min % 60);
            }
            if (e->rep == 'b')
                memcpy(t, "B-day", 5);
            char *p = t + 6;
            int n = 0;
            for (const char *q = e->text; *q && (n < CUT || (*q & 0xC0) == 0x80); q++) {
                n += (*q & 0xC0) != 0x80;
                *p++ = *q;
            }
            while (n++ < CUT)
                *p++ = ' ';
            *p++ = ' ';
            *p++ = e->rep == '-' ? ' ' : e->rep == 'b' ? 'y' : e->rep;
            *p++ = e->warn == CA_NONE ? ' ' : '!';
            *p = 0;
        } else if (!r && !g_nseen)
            strcpy(t, "      Nothing. Type: 18:30 Dentist");
        for (k = cells(t); k < COLS; k++)
            strcat(t, " ");
        if (strlen(t) > 56) {           // (a message holds 56 bytes)
            int at = 34;
            while ((t[at] & 0xC0) == 0x80)
                at--;
            char c = t[at];
            t[at] = 0;
            k = cells(t);
            t[at] = c;
            grid_put(g_win, g_grid, 8 + r, k, t + at);
            t[at] = 0;
        }
        grid_put(g_win, g_grid, 8 + r, 0, t);
        memset(st, *t == 'B' ? GA_EM : GA_STRONG, 5);
        grid_style(g_win, g_grid, 8 + r, 0, st, 5);
        if (inv)
            k = r;
        else
            k = -1;
        if (inv)
            grid_mark(g_win, g_grid, 8 + r);
    }
    int shows = 0;
    for (k = g_top; k < g_nseen && k < g_top + DAYS; k++)
        shows |= g_seen[k] == g_cho;
    if (!shows)
        grid_mark(g_win, g_grid, -1);
}

void draw_buttons()
{
    char t[24];
    CalItem *e = g_cho < 0 ? 0 : &g_e[g_cho];
    int k = 0;
    if (e)
        while (k < 4 && g_reps[k] != e->rep)    // (a birthday: the last, every year)
            k++;
    strcpy(t, "Again: ");
    ctl_text(g_win, g_b[3], strcat(t, e ? g_repn[k] : "no"));
    if (e)
        for (k = 0; k < NWARN - 1 && g_warn[k] != e->warn; k++)
            ;
    strcpy(t, "Tell: ");
    ctl_text(g_win, g_b[4], strcat(t, e ? g_warnn[k] : "no"));
}

void field(const char *s)
{
    int n = strlen(s);
    if (n > 32)
        n = 32;
    memmove(g_line, s, n);
    g_line[n] = 0;
    ctl_text(g_win, g_field, g_line);
}

void typing(int c)                      // a key for the line
{
    int n = strlen(g_line);
    if (c == 127 || c == 8) {
        while (n > 1 && (g_line[n - 1] & 0xC0) == 0x80)     // (a letter of UTF-8 whole)
            n--;
        if (n)
            g_line[n - 1] = 0;
    } else if (c >= 32 && n < 32 - (c >= 0xC0)) {
        g_line[n] = c;
        g_line[n + 1] = 0;
    }
}

void look()                             // which entries the day has, which days of the month have some
{
    int k, d, first = ca_day(g_y, g_m, 1), last = ca_days(g_y, g_m);
    memset(g_mark, 0, 32);
    for (d = 1; d <= last; d++) {
        ca_y = g_y;
        ca_m = g_m;
        ca_d = d;
        for (k = 0; k < g_n && !g_mark[d]; k++)
            g_mark[d] = ca_on(&g_e[k], first + d - 1);
    }
    ca_date(g_day);
    g_nseen = 0;
    for (char *p = g_birth; p < g_birth + g_nbirth; p += strlen(p + 4) + 5) {
        d = p[1] > last ? last : p[1];          // (the 29th of February: the 28th)
        if (p[0] != g_m || *(int *)(p + 2) > g_y)
            continue;
        g_mark[d] = 1;
        if (d == ca_d && g_nseen < BMAX) {
            CalItem *e = &g_e[NMAX + g_nseen];
            g_seen[g_nseen] = NMAX + g_nseen;
            g_nseen++;
            e->min = CA_ALL;
            e->rep = 'b';
            e->warn = 0;
            e->born = *(int *)(p + 2);
            strcpy(e->text, p + 4);
            ca_years(e, g_y);
        }
    }
    for (k = 0; k < g_n; k++)
        if (ca_on(&g_e[k], g_day)) {    // (the whole day's first)
            int at = g_nseen++, m = g_e[k].min == CA_ALL ? -1 : g_e[k].min;
            while (at > 0 && (g_e[g_seen[at - 1]].min == CA_ALL ? -1 : g_e[g_seen[at - 1]].min) > m) {
                g_seen[at] = g_seen[at - 1];
                at--;
            }
            g_seen[at] = k;
        }
    if (g_top >= g_nseen)
        g_top = 0;
}

void choose(int k, int edit)            // entry k (-1: none); edit: it goes into the field
{
    char t[48];
    int was = g_edit;
    g_cho = k;
    g_edit = edit && k >= 0 && k < NMAX;
    t[0] = 0;
    if (g_edit) {
        if (g_e[k].min != CA_ALL) {
            ca_two(t, g_e[k].min / 60);
            t[2] = ':';
            ca_two(t + 3, g_e[k].min % 60);
            strcpy(t + 5, " ");
        }
        strcat(t, g_e[k].text);
    }
    if (g_edit || was || k < 0)
        field(t);
    draw_day();
    draw_buttons();
}

void to_day(int n)
{
    if (n < 0 || n > 32500)
        return;
    int y = g_y, m = g_m;
    g_day = n;
    ca_date(n);
    g_y = ca_y;
    g_m = ca_m;
    g_top = 0;
    look();
    draw_month();
    choose(-1, 0);
}

void month(int by)
{
    int y = g_y, m = g_m + by;
    if (m < 1) {
        m = 12;
        y--;
    } else if (m > 12) {
        m = 1;
        y++;
    }
    if (y < 1980 || y > 2068)
        return;
    ca_date(g_day);
    to_day(ca_day(y, m, ca_d > ca_days(y, m) ? ca_days(y, m) : ca_d));
}

void kept()                             // something has changed: into the file, and shown
{
    store();
    look();
    draw_month();
    if (g_lost)
        win_title(g_win, "Calendar - cannot write");
}

int insert(CalItem *e)                  // where it goes among the others: in the order of their days
{
    int k = g_n++;
    while (k > 0 && (g_e[k - 1].day > e->day || (g_e[k - 1].day == e->day && g_e[k - 1].min > e->min))) {
        memcpy((char *)&g_e[k], (char *)&g_e[k - 1], sizeof(CalItem));
        k--;
    }
    memcpy((char *)&g_e[k], (char *)e, sizeof(CalItem));
    return k;
}

void removed(int k)
{
    g_n--;
    for (; k < g_n; k++)
        memcpy((char *)&g_e[k], (char *)&g_e[k + 1], sizeof(CalItem));
}

int another()                           // the file was written by somebody else (davsync): it is read again, and shown
{
    if (!sy_other(g_path))
        return 0;
    load();
    births();
    to_day(g_day);
    return 1;
}

void typed(const char *s)               // RETURN in the field: an entry more, or the chosen one anew
{
    CalItem e;
    int k = g_cho, edit = g_edit;
    while (*s == ' ')
        s++;
    if (*s && another() && edit) {
        field("Changed meanwhile: once more");
        return;
    }
    if (g_edit)
        memcpy((char *)&e, (char *)&g_e[k], sizeof(CalItem));
    else {
        if (g_n == NMAX) {
            field("It is full");
            return;
        }
        e.day = g_day;
        e.rep = '-';
        e.warn = CA_NONE;
        e.min = -1;
    }
    int all = e.min == CA_ALL, m = strlen(s) > 3 ? ca_time(s) : -1;
    if (m >= 0) {
        s = strchr(s, ':') + 3;
        while (*s == ' ')
            s++;
        if (!g_edit)
            e.warn = 15;                // (one with a time is told, unless the user says no)
    }
    e.min = m < 0 ? CA_ALL : m;
    if (!*s)
        return;
    int n = strlen(s);
    if (n > CA_TEXT - 1)
        n = CA_TEXT - 1;
    memset(e.text, 0, CA_TEXT);
    memcpy(e.text, s, n);
    while (n && (e.text[n - 1] & 0xC0) == 0x80 && (s[n] & 0xC0) == 0x80)       // (cut inside a letter)
        e.text[--n] = 0;
    if (g_edit)
        removed(k);
    k = insert(&e);
    kept();
    g_edit = 1;                         // (so that the field is emptied)
    choose(k, 0);
}

void act(int k)                         // 3 Again, 4 Tell, 5 Delete
{
    if (g_cho < 0) {
        field("");
        if (g_nseen)
            choose(g_seen[0], 1);
        return;
    }
    if (g_cho >= NMAX) {
        win_title(g_win, "Birthdays: in Contacts");
        return;
    }
    if (another()) {
        field("Changed meanwhile: once more");
        return;
    }
    CalItem *e = &g_e[g_cho];
    int i = 0;
    if (k == 3) {
        while (i < 4 && g_reps[i] != e->rep)
            i++;
        e->rep = g_reps[(i + 1) % 5];
    } else if (k == 4) {
        while (i < NWARN - 1 && g_warn[i] != e->warn)
            i++;
        e->warn = g_warn[(i + 1) % NWARN];
    } else {
        removed(g_cho);
        kept();
        g_edit = 1;
        choose(-1, 0);
        return;
    }
    kept();
    draw_day();
    draw_buttons();
}

void scrolled(int by)
{
    int top = g_top + by;
    if (top + DAYS > g_nseen) top = g_nseen - DAYS;
    if (top < 0) top = 0;
    if (top != g_top) {
        g_top = top;
        draw_day();
    }
}

void watch()                            // calwatch, if it does not run (it starts with the desktop, but the
{                                       // package came while this one was there)
    char b[64];
    for (int k = 0; k < 24; k++)
        if (sysinfo(SI_PROC, k, b) >= 0 && b[0] && b[0] != 5 && !memcmp(b + 52, "calwatch", 8))
            return;
    desk_run("!/usr/bin/calwatch");
}

void key(int c)
{
    if (c >= 256)
        to_day(g_day + (c == K_UP ? -7 : c == K_DOWN ? 7 : c == K_RIGHT ? 1 : c == K_LEFT ? -1 : 0));
    else if (c == 13) {
        strcpy(u_buf, g_line);
        typed(u_buf);
    } else if (c == 27)
        choose(-1, 0);
    else {
        typing(c);
        ctl_text(g_win, g_field, g_line);
    }
}

void synchronize()                      // with a server's, by the bridge (davsync): what it says stands in the field
{
    char t[82];
    choose(-1, 0);
    ctl_text(g_win, g_field, "The server is asked ...");
    if (sy_run("calendar", t, 80)) {
        load();
        births();
        to_day(g_day);
        watch();
    }
    t[COLS - 1] = 0;
    ctl_text(g_win, g_field, t);
    strcpy(g_line, "");
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskcal: no desktop runs (startx)\n");
        return 1;
    }
    if (argc > 1 && strlen(argv[1]) < 78)
        strcpy(g_path, argv[1]);
    else
        ca_path(g_path);
    g_birth = (char *)malloc(BROOM);
    load();
    births();
    g_win = win_new("Calendar", 20, 2, COLS + 2, 14 + ROWS * 7 + 31);
    if (g_win < 0)
        return 1;
    win_menu(g_win, "Calendar|Synchronize|Quit");
    g_b[0] = ctl_button(g_win, 1, 1, 3, "<");
    g_b[1] = ctl_button(g_win, 5, 1, 3, ">");
    g_head = ctl_label(g_win, 10, 3, "");
    g_b[2] = ctl_button(g_win, COLS - 6, 1, 7, "Today");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);         // (its text is UTF-8: Greek)
    g_field = ctl_field(g_win, 1, 15 + ROWS * 7, COLS, "");
    g_b[3] = ctl_button(g_win, 1, 29 + ROWS * 7, 14, "Again: no");
    g_b[4] = ctl_button(g_win, 16, 29 + ROWS * 7, 12, "Tell: no");
    g_b[5] = ctl_button(g_win, COLS - 7, 29 + ROWS * 7, 8, "Delete");
    grid_put(g_win, g_grid, 0, 0, " Mo   Tu   We   Th   Fr   Sa   Su   ");
    g_today = now_day();
    to_day(g_today);
    win_show(g_win);
    watch();
    struct DeskEvent e;
    for (;;) {
        int got = desk_event(&e, k_wait());
        if (got < 0 || (got && (e.kind == EV_CLOSE || (e.kind == EV_MENU && e.key))))
            break;
        if (!got) {
            k_alone();
            continue;
        }
        if (e.kind == EV_MENU)
            synchronize();
        else if (e.kind == EV_CLICK) {
            if (e.ctl == g_b[0])
                month(-1);
            else if (e.ctl == g_b[1])
                month(1);
            else if (e.ctl == g_b[2]) {
                g_today = now_day();
                births();               // (Contacts may have written some meanwhile)
                to_day(g_today);
            } else
                for (int k = 3; k < 6; k++)
                    if (e.ctl == g_b[k])
                        act(k);
        } else if (e.kind == EV_ENTER) {        // (the field had the keys, after a click on it)
            strcpy(u_buf, e.text);
            win_keys(g_win, 0);
            typed(u_buf);
        } else if (e.kind == EV_GRID) {
            int r = e.key;
            if (r >= 1 && r < 7) {
                int d = (r - 1) * 7 + e.col / 5 + 1 - ca_week(ca_day(g_y, g_m, 1));
                if (e.col < 35 && d >= 1 && d <= ca_days(g_y, g_m))
                    to_day(ca_day(g_y, g_m, d));
            } else if (r == 7)
                scrolled(e.col < COLS - 4 ? -DAYS + 1 : DAYS - 1);
            else if (r > 7 && g_top + r - 8 < g_nseen) {
                choose(g_seen[g_top + r - 8], 1);
            } else
                choose(-1, 0);
        } else if (e.kind == EV_KEY)
            k_text(e.text);
    }
    win_close(g_win);
    desk_close();
    return 0;
}
