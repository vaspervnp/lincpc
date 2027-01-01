// deskcomm.cpp - Community: the site of LinCPC in a window of the desktop (plan item 209)
//
//      deskcommunity
//
//      on the PC:   make community         (net.h wants the CRC's blob, build/desk/crcb.h)
//
// The list is a page of the site's works, the newest first, or the games with their best and a
// game's table. Show chooses which kind, Find by words; a click on a line shows what the work says
// of itself, Get brings it here (where, asks the desktop's own dialog) and opens it, Send sends a
// file after the window has said that it will be public. Log in asks for the code that the site
// gives in a browser on another machine. net.h speaks with the site; while it does so the pointer
// is an hourglass and the window waits. The grid is a styled one: its text is UTF-8.
#define U_BUF 512                       // (a child of the desktop may have 41 pages of memory: DESK has the others)
#pragma everypart status ctl_text ctl_label ctl_button win_new win_title desk_text desk_ctl cm_fail
#include "net.h"
#include <lincpc.h>
#include <desk.h>
#define FD_NOFILE
#include "../desk/filedlg.h"
#include "../desk/opener.h"

enum { ROWS = 15, COLS = 64, TITLE = 72, X_BY = 41, X_SIZE = 58, INFO = 3, R_INFO = ROWS + 1 };
struct Work {
    unsigned id;
    char kind;
    char by[17], file[15], size[7];
    char title[TITLE];
};
Work g_w[ROWS];
int g_n, g_more, g_page = 1, g_show;    // g_show: 0 all, 1-5 a kind, 6 the games, 7 a game's table
int g_sel = -1, g_game;
int g_win, g_list, g_status, g_bshow, g_bget, g_blog, g_quit;
char g_find[36];
char g_path[80];
char g_l[256];
int g_step;
const char *g_name[7] = {"Show: All", "Show: Programs", "Show: Pictures", "Show: Music", "Show: Source", "Show: Rooms", "Show: Scores"};
const char *g_kind[5] = {"prog", "pict", "song", "text", "room"};

void status(const char *s)
{
    char t[33];
    int n = strlen(s);
    if (n > 32)
        n = 32;
    memcpy(t, s, n);
    t[n] = 0;
    ctl_text(g_win, g_status, t);
}

// ---- text in UTF-8 -------------------------------------------------------------------------------
int cut(const char *s, int chars, int bytes)    // how many bytes of s are so many characters at most
{
    int n = 0;
    while (s[n] && chars) {
        int k = n + 1;
        while ((s[k] & 0xC0) == 0x80)
            k++;
        if (k > bytes)
            break;
        n = k;
        chars--;
    }
    return n;
}

void put(int grid, int r, int x, const char *s, int chars)      // s at a cell, so many characters at most
{
    char t[57];
    int n;
    while (chars > 0 && *s) {
        n = cut(s, chars, 56);
        if (!n)
            return;
        memcpy(t, s, n);
        t[n] = 0;
        grid_put(g_win, grid, r, x, t);
        for (int k = 0; k < n; k++)
            if ((s[k] & 0xC0) != 0x80) {
                x++;
                chars--;
            }
        s += n;
    }
}

int wrap(const char *s, int chars)      // where a line of that many characters ends, at a space if there is one
{
    int n = cut(s, chars, 250), k = n;
    if (!s[n])
        return n;
    while (k > 0 && s[k] != ' ')
        k--;
    return k ? k : n;
}

// ---- questions -----------------------------------------------------------------------------------
int wait(int w, struct DeskEvent *e)    // an event of window w: 0 when it is closed or the desktop ends
{
    for (;;) {
        if (desk_event(e, -1) <= 0) {
            g_quit = 1;
            return 0;
        }
        if (e->win == w)
            return e->kind != EV_CLOSE;
        if (e->kind == EV_CLOSE && e->win == g_win) {
            g_quit = 1;
            return 0;
        }
        win_show(w);                    // (the window behind was clicked: the question comes to the front)
    }
}

// a line typed into a window of its own: 1, or 0 when that is closed
int prompt(const char *title, const char *l1, const char *l2, char *to)
{
    struct DeskEvent e;
    int w = win_new(title, 20, 60, 38, 52), r;
    if (w < 0)
        return 0;
    desk_nctl[w] = 0;
    ctl_label(w, 2, 5, l1);
    ctl_label(w, 2, 14, l2);
    ctl_field(w, 2, 25, 34, to);
    ctl_label(w, 2, 42, "RETURN: go on");
    win_show(w);
    do
        r = wait(w, &e);
    while (r && e.kind != EV_ENTER);
    if (r)
        strcpy(to, e.text);
    if (!g_quit)
        win_close(w);
    return r;
}

int ask(const char *title, const char **line, int n, const char *yes, const char *no)
{
    struct DeskEvent e;
    int w = win_new(title, 20, 50, 38, 26 + 9 * n), r;
    if (w < 0)
        return 0;
    desk_nctl[w] = 0;
    for (int k = 0; k < n; k++)
        ctl_label(w, 2, 5 + 9 * k, line[k]);
    int b1 = ctl_button(w, 2, 9 + 9 * n, 14, yes), b2 = ctl_button(w, 22, 9 + 9 * n, 14, no);
    win_show(w);
    do
        r = wait(w, &e);
    while (r && !(e.kind == EV_CLICK && (e.ctl == b1 || e.ctl == b2)));
    if (!g_quit)
        win_close(w);
    return r && e.ctl == b1;
}

void cm_step(long done, long all)       // how far a file is
{
    char t[33];
    int k = done >> 11;
    if (k == g_step && done != all)     // (a message to the desktop every 2K)
        return;
    g_step = k;
    cm_num(t, done >> 10);
    strcat(t, "K");
    if (all > 0) {
        strcat(t, " of ");
        cm_num(t + strlen(t), all + 1023 >> 10);
        strcat(t, "K");
    }
    status(t);
}

// ---- what the window shows -----------------------------------------------------------------------
void who()
{
    ctl_text(g_win, g_blog, cm_user[0] ? "Log out" : "Log in");
    char t[48];
    strcpy(t, "Community");
    if (cm_user[0]) {
        strcat(t, " - ");
        strcat(t, cm_user);
    }
    t[25] = 0;
    win_title(g_win, t);
}

void show_list()
{
    grid_clear(g_win, g_list);
    grid_mark(g_win, g_list, -1);
    for (int r = 0; r < g_n; r++) {
        Work *w = &g_w[r];
        if (g_show < 6) {
            put(g_list, r, 0, g_kind[w->kind], 4);
            put(g_list, r, 6, w->title, 34);
        } else
            put(g_list, r, 2, w->title, 24);
        put(g_list, r, g_show < 6 ? X_BY : 28, w->by, 16);
        put(g_list, r, g_show < 6 ? X_SIZE : 46, w->size, 6);
        if (g_show == 6 && w->size[0])
            put(g_list, r, 53, w->file, 8);
    }
}

void figure(char *to, unsigned long n)  // 16384 -> "16K"
{
    strcpy(cm_num(to, n + 1023 >> 10), "K");
}

void load()                             // the page from the site, into the window
{
    char p[96];
    desk_busy(1);
    status("Asking the site...");
    g_n = g_more = 0;
    g_sel = -1;
    if (g_show < 6) {
        strcpy(p, "/api/works?page=");
        cm_num(p + 16, g_page);
        if (g_show) {
            strcat(p, "&kind=");
            strcat(p, cm_kinds[g_show - 1]);
        }
        if (g_find[0]) {
            strcat(p, "&q=");
            char *q = p + strlen(p);
            for (const char *s = g_find; *s && q < p + 90; s++)
                if ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z'))
                    *q++ = *s;
                else {
                    *q++ = '%';
                    cm_hex(q, (const unsigned char *)s, 1);
                    q += 2;
                }
            *q = 0;
        }
    } else {
        strcpy(p, "/api/scores");
        if (g_show == 7) {
            strcat(p, "/");
            strcat(p, cm_game[g_game]);
        }
    }
    int r = cm_get(p);
    while (r == 200 && cm_line(g_l, 256) >= 0) {
        char f[256];
        Work *w = &g_w[g_n];
        if (!strcmp(g_l, "end"))
            break;
        if (!strcmp(g_l, "more")) {
            g_more = 1;
            break;
        }
        if (g_n == ROWS)
            break;
        memset(w, 0, sizeof(Work));
        for (int k = 0; k < 6; k++) {
            strcpy(f, g_l);
            char *s = cm_field(f, k);
            if (g_show < 6) {
                if (k == 0)
                    w->id = atoi(s);
                else if (k == 1)
                    w->kind = *s == 'r' ? 4 : *s == 's' ? 3 : *s == 'm' ? 2 : s[1] == 'i' ? 1 : 0;
                else if (k == 2)
                    figure(w->size, atol(s));
                else if (k == 3)
                    memcpy(w->by, s, strlen(s) > 16 ? 16 : strlen(s));
                else if (k == 4)
                    memcpy(w->file, s, strlen(s) > 14 ? 14 : strlen(s));
                else
                    memcpy(w->title, s, cut(s, 60, TITLE - 1));
            } else if (g_show == 6) {   // id, name, unit, best, who
                if (k == 1)
                    memcpy(w->title, s, cut(s, 24, 24));
                else if (k == 3)
                    memcpy(w->size, s, strlen(s) > 6 ? 6 : strlen(s));
                else if (k == 2)
                    memcpy(w->file, s, strlen(s) > 8 ? 8 : strlen(s));
                else if (k == 4)
                    memcpy(w->by, s, strlen(s) > 16 ? 16 : strlen(s));
            } else {                    // points, who, when
                if (k == 0)
                    memcpy(w->size, s, strlen(s) > 6 ? 6 : strlen(s));
                else if (k == 1)
                    memcpy(w->by, s, strlen(s) > 16 ? 16 : strlen(s));
                else if (k == 2) {
                    cm_num(w->title, g_n + 1);
                    strcat(w->title, ".  ");
                    strcat(w->title, s);
                    w->title[24] = 0;
                }
            }
        }
        g_n++;
    }
    if (r == 200)
        http_close(&cm_h);
    show_list();
    desk_busy(0);
    if (r != 200)
        status(cm_say);
    else if (g_show == 6)
        status("Click a game: its table");
    else if (g_show == 7)
        status(g_n ? cm_game[g_game] : "Nobody has sent a score yet");
    else if (!g_n)
        status("Nothing was found");
    else {
        char t[33];
        strcpy(t, "Page ");
        u_num(t, g_page);
        strcat(t, g_more ? ", there is more" : ", the last");
        status(t);
    }
}

void choose(int r)                      // a line of the list
{
    if (r < 0 || r >= g_n)
        return;
    if (g_show == 6) {
        g_game = r;
        g_show = 7;
        load();
        return;
    }
    if (g_show == 7)
        return;
    g_sel = r;
    grid_mark(g_win, g_list, r);
    Work *w = &g_w[r];
    char p[40];
    desk_busy(1);
    memset(g_l, ' ', 56);
    g_l[56] = 0;
    for (int k = 0; k < INFO; k++) {
        grid_put(g_win, g_list, R_INFO + k, 0, g_l);
        grid_put(g_win, g_list, R_INFO + k, 56, g_l + 48);
    }
    strcpy(p, "/api/works/");
    cm_num(p + 11, w->id);
    if (cm_get(p) == 200) {
        cm_line(g_l, 256);
        cm_line(g_l, 256);              // "2026-12-25 TAB 12"
        char t[80];
        strcpy(t, w->file);
        strcat(t, ", ");
        g_l[10] = 0;
        strcat(t, g_l);
        strcat(t, ", fetched ");
        g_l[17] = 0;
        strcat(t, g_l + 11);
        strcat(t, " times");
        put(g_list, R_INFO, 0, t, COLS);
        int k = 1;
        while (k < INFO && cm_line(g_l, 256) >= 0)
            for (char *s = g_l; *s && k < INFO; k++) {
                int n = wrap(s, COLS);
                char c = s[n];
                s[n] = 0;
                put(g_list, R_INFO + k, 0, s, COLS);
                s[n] = c;
                s += n;
                while (*s == ' ')
                    s++;
            }
        http_close(&cm_h);
    } else
        status(cm_say);
    desk_busy(0);
}

// ---- what the buttons do ---------------------------------------------------------------------------
void login()
{
    const char *l[2];
    if (cm_user[0]) {
        l[0] = "The site forgets this machine.";
        l[1] = "Log out?";
        if (!ask("Community", l, 2, "Log out", "Stay"))
            return;
        desk_busy(1);
        status(cm_logout() == 200 ? "Logged out" : "Logged out here, not there");
        desk_busy(0);
        who();
        return;
    }
    char t[40], a[80];
    strcpy(a, cm_site + 7);
    strcat(a, "/mine");
    a[32] = 0;
    t[0] = 0;
    if (!prompt("Log in", "The code that the site gives at", a, t) || !t[0])
        return;
    desk_busy(1);
    status("Asking the site...");
    if (cm_login(t) < 0)
        status(cm_say);
    else
        status("Logged in");
    desk_busy(0);
    who();
}

void get()
{
    if (g_sel < 0) {
        status("Choose a work first");
        return;
    }
    Work *w = &g_w[g_sel];
    if (!cm_name(w->file)) {
        status("The site gives it no good name");
        return;
    }
    u_home(g_path);
    if (g_path[1])
        strcat(g_path, "/");
    strcat(g_path, w->file);
    const char *x = "*";
    for (const char *q = w->file; *q; q++)
        if (*q == '.' && q[1])
            x = q + 1;
    if (u_dialog(1, x, g_path) != 1)
        return;
    desk_busy(1);
    int r = cm_fetch(w->id, g_path, w->kind == 0);
    desk_busy(0);
    if (r < 0) {
        status(cm_say);
        return;
    }
    status("It is here");
    const char *l[3];
    l[0] = g_path;
    if (strlen(l[0]) > 32)
        l[0] = cm_base(g_path);
    if (w->kind) {
        l[1] = "is here.";
        if (ask("Community", l, 2, "Open it", "Close"))
            u_open(g_path);
    } else {
        l[1] = "is here. Nobody has looked at";
        l[2] = "what it does: be careful.";
        ask("Community", l, 3, "OK", "Close");
    }
}

void send()
{
    if (!cm_user[0]) {
        status("Log in first");
        return;
    }
    char title[40], text[40], as[33];
    g_path[0] = title[0] = text[0] = 0;
    if (u_dialog(0, "*", g_path) != 1)
        return;
    if (cm_may(g_path) < 0) {
        status(cm_say);
        return;
    }
    if (!prompt("Send", "Its title:", cm_base(g_path), title)
        || !prompt("Send", "What it is, in a few words", "(the site can take more later):", text))
        return;
    const char *l[5];
    strcpy(as, "with your name, ");
    strcat(as, cm_user);
    l[0] = cm_base(g_path);
    l[1] = "will be PUBLIC: everybody can";
    l[2] = "see it, fetch it and pass it on,";
    l[3] = as;
    l[4] = "Nothing personal, only your own.";
    if (!ask("Send it?", l, 5, "Send", "Do not"))
        return;
    desk_busy(1);
    int r = cm_send(g_path, cm_kind(cm_base(g_path)), title, text);
    desk_busy(0);
    if (r < 0) {
        status(cm_say);
        return;
    }
    g_page = 1;
    g_find[0] = 0;
    if (g_show >= 6) {
        g_show = 0;
        ctl_text(g_win, g_bshow, g_name[0]);
        ctl_text(g_win, g_bget, "Get");
    }
    load();
    status(r ? cm_say : "It is on the site");
}

void mine()                             // the games' best of this home
{
    const char *l[3];
    char t[33];
    int k = 0;
    if (!cm_user[0]) {
        status("Log in first");
        return;
    }
    for (int g = 0; g < CM_GAMES; g++)
        k += cm_score(g) != 0;
    if (!k) {
        status("The games have kept no score yet");
        return;
    }
    strcpy(t, "The best of ");
    u_num(t, k);
    strcat(t, k == 1 ? " game here goes" : " games here goes");
    l[0] = t;
    l[1] = "to the site. Everybody sees it,";
    l[2] = "with your name.";
    if (!ask("Scores", l, 3, "Send", "Do not"))
        return;
    desk_busy(1);
    k = cm_scores();
    desk_busy(0);
    if (k < 0) {
        status(cm_say);
        return;
    }
    http_close(&cm_h);
    g_show = 6;
    load();
    status("They are on the site");
}

int main()
{
    if (desk_join(2) < 0) {
        printf("deskcommunity: no desktop runs (startx)\n");
        return 1;
    }
    cm_init();
    g_win = win_new("Community", 4, 4, COLS + 2, 25 + 7 * (R_INFO + INFO) + 11);
    g_bshow = ctl_button(g_win, 1, 0, 16, g_name[0]);
    int find = ctl_button(g_win, 18, 0, 7, "Find");
    g_bget = ctl_button(g_win, 26, 0, 11, "Get");
    int put_ = ctl_button(g_win, 38, 0, 8, "Send");
    g_blog = ctl_button(g_win, 47, 0, 10, "Log in");
    int left = ctl_icon(g_win, 59, 2, ICON_LEFT), right = ctl_icon(g_win, 62, 2, ICON_RIGHT);
    g_list = ctl_sgrid(g_win, 1, 14, COLS, R_INFO + INFO);      // (two of the desktop's six)
    g_status = ctl_label(g_win, 1, 17 + 7 * (R_INFO + INFO), "");
    grid_cursor(g_win, g_list, -1, 0);
    win_show(g_win);
    who();
    load();
    struct DeskEvent e;
    while (!g_quit) {
        if (desk_event(&e, -1) <= 0 || e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_GRID && e.ctl == g_list)
            choose(e.key);
        else if (e.kind == EV_KEY && e.text[0] == 27 && e.text[1] == '[') {
            if (e.text[2] == 'A' && g_sel > 0)
                choose(g_sel - 1);
            else if (e.text[2] == 'B' && g_show < 6)
                choose(g_sel + 1);
        } else if (e.kind == EV_KEY && e.text[0] == '\n' && g_show < 6)
            get();
        else if (e.kind != EV_CLICK)
            continue;
        else if (e.ctl == g_bshow) {
            g_show = g_show >= 6 ? 0 : g_show + 1;
            g_page = 1;
            ctl_text(g_win, g_bshow, g_name[g_show]);
            ctl_text(g_win, g_bget, g_show == 6 ? "Send mine" : "Get");
            load();
        } else if (e.ctl == find) {
            if (prompt("Find", "Words of a title, a file,", "or somebody's name (none: all):", g_find)) {
                g_page = 1;
                if (g_show >= 6) {
                    g_show = 0;
                    ctl_text(g_win, g_bshow, g_name[0]);
                    ctl_text(g_win, g_bget, "Get");
                }
                load();
            }
        } else if (e.ctl == g_bget) {
            if (g_show >= 6)
                mine();
            else
                get();
        } else if (e.ctl == put_)
            send();
        else if (e.ctl == g_blog)
            login();
        else if (e.ctl == left && (g_page > 1 || g_show == 7)) {
            if (g_show == 7)
                g_show = 6;
            else
                g_page--;
            load();
        } else if (e.ctl == right && g_more && g_show < 6) {
            g_page++;
            load();
        }
    }
    if (!g_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
