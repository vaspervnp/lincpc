// weather.cpp - Weather: now, the next hours and a week, from Open-Meteo through the site of LinCPC (plan item 237)
//
//      deskwthr
//
//      on the PC:   tools/lcc.py sdk/desk/weather.cpp -o DESKWTHR --pages 26
//
// The site asks open-meteo.com and gives lines with TABs (docs/NEWS.md). The place is in ~/.weather: "37.98 23.73 C Athens,
// Attica, Greece" (C or F: the degrees). Another name typed looks for places; a click or RETURN takes one.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "sitefile.h"
#include "keys.h"

enum { COLS = 60, ROWS = 18, TMAX = 1500, NPLACE = 8, WEEK = 9, BAR = 27, BARS = 24 };
char g_text[TMAX + 1];                  // what the site said
char g_name[64], g_lat[10], g_lon[10];
int g_f;                                // the degrees are Fahrenheit's
int g_list = -1;                        // places are shown, this one chosen
int g_nplace;
char *g_place[NPLACE];
char g_line[40];                        // what is typed
char g_file[24], g_conf[80];
int g_win, g_grid, g_say[2], g_field, g_b[3];
char g_st[COLS];
char g_t[2 * COLS + 8];

void say(const char *s)
{
    char t[32];
    for (int k = 0; k < 2; k++) {       // (a label holds 31 characters)
        int n = 0;
        while (s[n] && n < 31 - 15 * k) {
            t[n] = s[n];
            n++;
        }
        t[n] = 0;
        s += n;
        ctl_text(g_win, g_say[k], t);
    }
}

int cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void put_row(int r)                     // g_t as row r in the styles of g_st, which are plain again then
{
    char *p = g_t, c;
    int col = cells(g_t), n = strlen(g_t), k;
    while (col++ < COLS)
        g_t[n++] = ' ';
    g_t[n] = 0;
    for (col = 0; *p; ) {
        for (n = k = 0; p[n] && (n < 54 || (p[n] & 0xC0) == 0x80); n++)
            k += (p[n] & 0xC0) != 0x80;
        c = p[n];
        p[n] = 0;
        grid_put(g_win, g_grid, r, col, p);
        p[n] = c;
        p += n;
        col += k;
    }
    grid_style(g_win, g_grid, r, 0, g_st, COLS);
    memset(g_st, GA_PLAIN, COLS);
    g_t[0] = 0;
}

void upto(int col)                      // blanks in g_t up to that column
{
    int n = cells(g_t), l = strlen(g_t);
    while (n++ < col)
        g_t[l++] = ' ';
    g_t[l] = 0;
}

void right(int col, int v)              // the number, its last digit before that column
{
    char b[8];
    itoa(v, b);
    upto(col - strlen(b));
    strcat(g_t, b);
}

int degrees(const char *s)
{
    int v = atoi(s);
    if (!g_f)
        return v;
    v = v * 18 + (v < 0 ? -5 : 5);      // (to the nearest)
    return v / 10 + 32;
}

char *cut(char **p)                     // the next part of a line, up to its TAB or its end: *p is behind it
{
    char *s = *p, *q = s;
    while (*q && *q != '\t' && *q != '\n')
        q++;
    *p = q + (*q == '\t');
    if (*q == '\t')
        *q = 0;
    return s;
}

// The lines are taken apart where they stand: the text is read from the file each time
int taken()
{
    int fd = open(g_file, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, g_text, TMAX);
    if (fd >= 0)
        close(fd);
    g_text[n > 0 ? n : 0] = 0;
    return n;
}

void strncut(char *s, int n)            // at most n of its letters
{
    if ((int)strlen(s) > n)
        s[n] = 0;
}

void show_weather()
{
    char *p, *e, *f[8];
    int n, day = 0, hour = 0, r, lo = 999, hi = -999, a, b, k;
    grid_clear(g_win, g_grid);
    strcpy(g_t, " ");
    strcat(g_t, g_name);
    memset(g_st, GA_HEAD, COLS);
    put_row(0);
    taken();
    for (p = g_text; *p; p++)           // the coldest and the warmest of the week: the bars' ends
        if ((p == g_text || p[-1] == '\n') && !memcmp(p, "day\t", 4)) {
            for (e = p, n = 0; n < 4; e++)
                n += *e == '\t';
            a = atoi(e);
            while (*e++ != '\t')
                ;
            b = atoi(e);
            if (a < lo) lo = a;
            if (b > hi) hi = b;
        }
    if (hi <= lo)
        hi = lo + 1;
    char t1[COLS + 1], t2[COLS + 1], t3[COLS + 1];
    for (p = g_text; *p; p = e) {
        e = strchr(p, '\n');
        if (!e)
            break;
        *e++ = 0;
        for (n = 0; n < 8; n++)
            f[n] = cut(&p);
        if (!strcmp(f[0], "now")) {
            strcpy(g_t, " Now ");
            right(9, degrees(f[1]));
            strcat(g_t, g_f ? " F  " : " C  ");
            strcat(g_t, f[3]);
            memset(g_st + 5, GA_CODE, 6);
            upto(30);
            strcat(g_t, "wind ");
            strcat(g_t, f[5]);
            strcat(g_t, " km/h ");
            strcat(g_t, f[6]);
            upto(48);
            strcat(g_t, "humid. ");
            strcat(g_t, f[4]);
            strcat(g_t, "%");
            put_row(2);
        } else if (!strcmp(f[0], "sun")) {
            strcpy(g_t, " Sun  ");
            strcat(g_t, f[1]);
            strcat(g_t, " to ");
            strcat(g_t, f[2]);
            put_row(3);
        } else if (!strcmp(f[0], "hour") && hour < 8) {
            if (!hour) {
                strcpy(t1, "       ");
                strcpy(t2, "       ");
                strcpy(t3, " Rain  ");
            }
            k = 7 + 6 * hour++;
            strcpy(g_t, t1);            // its hour, its degrees, how likely rain is
            upto(k + 1);
            strcat(g_t, f[1]);
            strcat(g_t, ":00");
            strcpy(t1, g_t);
            strcpy(g_t, t2);
            right(k + 5, degrees(f[2]));
            strcpy(t2, g_t);
            strcpy(g_t, t3);
            right(k + 4, atoi(f[4]));
            strcat(g_t, "%");
            strcpy(t3, g_t);
            if (hour == 8 || e[0] != 'h') {
                strcpy(g_t, t1);
                memset(g_st, GA_STRONG, COLS);
                put_row(5);
                strcpy(g_t, t2);
                put_row(6);
                strcpy(g_t, t3);
                put_row(7);
            }
        } else if (!strcmp(f[0], "day") && day < ROWS - WEEK) {
            r = WEEK + day++;
            strcpy(g_t, " ");
            strcat(g_t, f[1]);
            memset(g_st, GA_STRONG, 10);
            upto(11);
            strncut(f[3], 12);
            strcat(g_t, f[3]);
            a = atoi(f[4]);
            b = atoi(f[5]);
            right(BAR - 1, degrees(f[4]));
            n = (b - a) * BARS / (hi - lo);
            memset(g_st + BAR + (a - lo) * BARS / (hi - lo), GA_CODE, n < 1 ? 1 : n);
            upto(BAR + BARS + 1);
            right(BAR + BARS + 3, degrees(f[5]));
            right(COLS - 2, atoi(f[6]));
            strcat(g_t, "%");
            put_row(r);
        }
    }
    strcpy(g_t, " Weather: Open-Meteo.com, CC BY 4.0");
    memset(g_st, GA_EM, COLS);
    put_row(ROWS - 1);
}

void keep()                             // the place, for the next time
{
    int fd = open(g_conf, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return;
    strcpy(u_buf, g_lat);
    strcat(u_buf, " ");
    strcat(u_buf, g_lon);
    strcat(u_buf, g_f ? " F " : " C ");
    strcat(u_buf, g_name);
    strcat(u_buf, "\n");
    write(fd, u_buf, strlen(u_buf));
    close(fd);
}

char *word(char **p, char *to, int size)
{
    int n = 0;
    while (**p > ' ') {
        if (n < size - 1)
            to[n++] = **p;
        ++*p;
    }
    to[n] = 0;
    if (**p == ' ')
        ++*p;
    return to;
}

void kept()
{
    char u[4], *p = u_buf;
    int fd = open(g_conf, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, u_buf, U_BUF);
    if (fd >= 0)
        close(fd);
    u_buf[n > 0 ? n : 0] = 0;
    word(&p, g_lat, sizeof g_lat);
    word(&p, g_lon, sizeof g_lon);
    g_f = word(&p, u, sizeof u)[0] == 'F';
    for (n = 0; p[n] >= ' ' && n < 62; n++)
        g_name[n] = p[n];
    g_name[n] = 0;
}

void load()                             // the weather of the place
{
    g_list = -1;
    grid_mark(g_win, g_grid, -1);
    if (!g_lat[0]) {
        say("Type a place's name, RETURN");
        return;
    }
    desk_busy(1);
    say("Asking the site...");
    sf_path("/api/weather/");
    strcat(sf_url, g_lat);
    strcat(sf_url, "/");
    strcat(sf_url, g_lon);
    if (sf_get(g_file) == 200) {
        show_weather();
        say("Another place: type its name");
    }
    desk_busy(0);
}

void field()
{
    ctl_text(g_win, g_field, g_line);
}

void find()                             // places of the name that was typed
{
    char *p, *e, *q;
    if (!g_line[0])
        return;
    desk_busy(1);
    say("Asking the site...");
    sf_path("/api/weather/find?q=");
    sf_put(g_line);
    if (sf_get(g_file) == 200) {
        grid_clear(g_win, g_grid);
        taken();
        g_nplace = 0;
        for (p = g_text; (e = strchr(p, '\n')) != 0 && memcmp(p, "end", 3) && g_nplace < NPLACE; p = e) {
            *e++ = 0;
            g_place[g_nplace] = p;
            for (q = p; *q && *q != '\t'; q++)
                ;
            for (q++; *q && *q != '\t'; q++)
                ;
            strcpy(g_t, " ");
            strcat(g_t, *q ? q + 1 : "?");
            put_row(1 + 2 * g_nplace++);
        }
        g_list = 0;
        if (g_nplace) {
            grid_mark(g_win, g_grid, 1);
            say("RETURN or a click: that one");
        } else {
            g_list = -1;
            say("No place of that name");
        }
    }
    desk_busy(0);
}

void take(int k)
{
    char *p = g_place[k], *s;
    s = cut(&p);
    strncut(s, 9);
    strcpy(g_lat, s);
    s = cut(&p);
    strncut(s, 9);
    strcpy(g_lon, s);
    s = p;
    if (strlen(s) > 62) {
        s[62] = 0;
        for (k = 62; k && (s[k - 1] & 0xC0) == 0x80; k--)
            ;
        if (s[k - 1] & 0x80)
            s[k - 1] = 0;
    }
    strcpy(g_name, s);
    g_line[0] = 0;
    field();
    keep();
    load();
}

void key(int c)
{
    int n = strlen(g_line);
    if (c == 13) {
        if (g_list >= 0)
            take(g_list);
        else if (g_line[0])
            find();
        else
            load();
        return;
    }
    if (c >= 256) {
        n = g_list + (c == K_UP ? -1 : c == K_DOWN);
        if (g_list >= 0 && n >= 0 && n < g_nplace) {
            g_list = n;
            grid_mark(g_win, g_grid, 1 + 2 * n);
        }
        return;
    }
    if (c == 27) {
        g_line[0] = 0;
        field();
        if (g_list >= 0)
            load();
        return;
    }
    if (c == 127 || c == 8) {
        while (n > 1 && (g_line[n - 1] & 0xC0) == 0x80)
            n--;
        if (n)
            g_line[n - 1] = 0;
    } else if (c >= ' ' && n < 32 - (c >= 0xC0)) {
        g_line[n] = c;
        g_line[n + 1] = 0;
    }
    if (g_list >= 0) {                  // (another name)
        g_list = -1;
        grid_mark(g_win, g_grid, -1);
    }
    field();
}

int main()
{
    struct DeskEvent e;
    if (desk_open() < 0) {
        printf("deskwthr: no desktop runs (startx)\n");
        return 1;
    }
    strcpy(g_file, "/tmp/dw");
    itoa(getpid(), g_file + 7);
    u_home(g_conf);
    if (strcmp(g_conf, "/"))
        strcat(g_conf, "/");
    strcat(g_conf, ".weather");
    sf_begin();
    kept();
    g_win = win_new("Weather", 7, 8, COLS + 2, 14 + ROWS * 7 + 14);
    if (g_win < 0)
        return 1;
    ctl_label(g_win, 1, 3, "Place:");
    g_field = ctl_field(g_win, 8, 0, 34, "");
    g_b[0] = ctl_button(g_win, COLS - 16, 0, 8, "Find");
    g_b[1] = ctl_button(g_win, COLS - 7, 0, 8, "C / F");
    g_grid = ctl_sgrid(g_win, 1, 14, COLS, ROWS);
    g_say[0] = ctl_label(g_win, 1, 17 + ROWS * 7, "");
    g_say[1] = ctl_label(g_win, 32, 17 + ROWS * 7, "");
    g_b[2] = ctl_button(g_win, COLS - 11, 15 + ROWS * 7, 12, "Once more");
    memset(g_st, GA_PLAIN, COLS);
    win_show(g_win);
    load();
    for (;;) {
        int got = desk_event(&e, k_wait());
        if (got < 0 || (got && e.kind == EV_CLOSE))
            break;
        if (!got) {
            k_alone();
            continue;
        }
        if (e.kind == EV_CLICK) {
            if (e.ctl == g_b[0])
                find();
            else if (e.ctl == g_b[1]) {
                g_f = !g_f;
                if (g_lat[0]) {
                    keep();
                    load();             // (the file may hold places by now)
                }
            } else if (e.ctl == g_b[2])
                load();
        } else if (e.kind == EV_ENTER) {        // (the field had the keys, after a click on it)
            strcpy(g_line, e.text);
            win_keys(g_win, 0);
            find();
        } else if (e.kind == EV_GRID && g_list >= 0) {
            if ((e.key & 1) && e.key / 2 < g_nplace)
                take(e.key / 2);
        } else if (e.kind == EV_KEY)
            k_text(e.text);
    }
    unlink(g_file);
    win_close(g_win);
    desk_close();
    return 0;
}
