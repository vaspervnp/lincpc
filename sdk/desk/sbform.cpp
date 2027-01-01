// sbform.cpp - the designer of windows for SuperBASIC (plan item 249): a window is drawn with the mouse, and the lines
// of the program that make it are written by this
//
//      deskform [-e] [pid]             -e: the window that is in the clipboard; pid: the editor that is told (below)
//
//      on the PC:   tools/lcc.py sdk/desk/sbform.cpp -o DESKFORM -I build/desk --pages 32
//
// On the left are the things a window can hold; one is clicked, then the place in the picture where it goes. There it is
// moved with the mouse, or with the cursor keys, and made larger by its corner (SHIFT and the cursor keys). Under the
// picture are its text and the name that the program will know it by. Done puts the lines in the clipboard:
//
//      w = window("Greeting", 20, 40, 30, 46)
//      wlabel(w, 2, 4, "Your name:")
//      f1 = wfield(w, 13, 2, 15, "")
//
// and, for a new window, a loop that waits for its events, with a line for each thing that has any.
//
// The editor (sbedit.cpp: Run, Window) starts it with its own number: Done sends it a message, and it pastes the clipboard
// and has nothing to look for meanwhile (its memory lies under this program's: each look would change their places). It copies the lines of the window at its cursor first, and then this has -e: they are
// read back, if their places are numbers, and what is not understood (a remark, a line with a sum) is kept and comes out
// again after them, or before them if it stood there.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#define DESK_SIZE
#define DESK_DRAW
#include <desk.h>
#include <deskdraw.h>
#define U_BUF 256
#include "util.h"
#include "clip.h"
#define PX_BITS
#include "pix.h"
#include "font4.h"
#pragma behind letters font4

enum { LABEL = 1, BUTTON, FIELD, LIST, GRID, MENU, WINDOW };    // what a thing is; 1-6 are the tools' rows too
enum { NC = 10, NM = 4, TXT = 60, NAME = 12 };
enum { TH = 10, MH = 9, OX = 1, OY = 2 };       // the title's and the menus' lines; where the window is in the picture
enum { T_BACK, T_PAPER, T_INK, T_HEAD, T_PICK };

struct Thing {
    char kind, x, y, w, h;              // places as the program gives them; h: a list's and a grid's rows
    char name[NAME];
    char text[TXT + 2];                 // a menu's: "File|Open|Quit"
};
Thing g_t[1 + NC + NM];                 // the window, then the things in it, in order; its menus from g_t[11] on
int g_n, g_m;                           // how many things, how many menus
int g_sel, g_tool;                      // the one chosen; what the next click puts in, 0: nothing
int g_fresh;                            // it has just been put in: an empty text leaves it its own
int g_loop = 1, g_placed;               // the loop of events is written too; the window's place is the user's
int g_old, g_pre, g_ind;                // lines were read: what is before the window's (bytes), how far in it stands
char g_keep[20];                        // the file of the lines kept
int g_ed;                               // the editor

int g_win, g_tools, g_ftext, g_fname, g_say, g_done, g_l1, g_l2, g_ww, g_ch;
const char *g_word[8] = {"", "wlabel", "wbutton", "wfield", "wlist", "wgrid", "wmenu", "window"};
const char g_first[] = " tbflgmw";      // (names: b1, f1, l1, g1)

void say(const char *s) { ctl_text(g_win, g_say, s); }

Thing *menu(int k) { return g_t + 1 + NC + k; }

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int is_let(int c) { return low(c) >= 'a' && low(c) <= 'z' || c == '_'; }
int is_dig(int c) { return c >= '0' && c <= '9'; }

int same(const char *a, const char *b)  // whatever their case
{
    while (*a && low(*a) == low(*b))
        a++, b++;
    return low(*a) == low(*b);
}

int head(const char *s)                 // a menu's title: its length
{
    int n = 0;
    while (s[n] && s[n] != '|')
        n++;
    return n;
}

int lines(const Thing *t)               // its height
{
    return t->kind == LIST ? t->h * 9 + 2 : t->kind == GRID ? t->h * 7 : t->kind == LABEL ? 8 : 12;
}

int wide(const Thing *t)
{
    int n = strlen(t->text);
    return t->kind != LABEL ? t->w : n ? n : 1;
}

int top() { return OY + TH + (g_m ? MH : 0); }

// ---- the picture ---------------------------------------------------------------------------------
void letters(int x, int y, const char *s, int n, int t)         // at column x; the desktop's own, 4 x 8
{
    char g[8];
    for (; *s && n > 0; s++, n--, x++) {
        int c = *s;
        if (c < 33 || c > 126)
            continue;
        const char *f = (const char *)font4 + (c - 32) * 8;
        for (int k = 0; k < 8; k++)
            g[k] = f[k] & 0xF0;
        pix_bits(x << px_cs, y, g, 8, 1, px_mode == 2 ? 2 : 1, 1, t);
    }
}

void box(int x, int y, int w, int h, int t) { pix_rect(x << px_cs, y, ((x + w) << px_cs) - 1, y + h - 1, t); }
void edge(int x, int y, int w, int h, int t) { pix_frame(x << px_cs, y, ((x + w) << px_cs) - 1, y + h - 1, t); }

void thing(const Thing *t)
{
    int x = OX + t->x, y = top() + t->y, h = lines(t), n = strlen(t->text);
    if (t->kind == LABEL) {
        letters(x, y, n ? t->text : "...", g_t[0].w - t->x - 1, T_INK);
        return;
    }
    edge(x, y, t->w, h, t->kind == GRID ? T_BACK : T_INK);
    if (t->kind == BUTTON)
        letters(x + (n > t->w - 2 ? 1 : (t->w - n) / 2), y + 2, t->text, t->w - 1, T_INK);
    else if (t->kind == FIELD)
        letters(x + 1, y + 2, t->text, t->w - 3, T_INK);
    else if (t->kind == LIST)
        letters(x + 1, y + 2, "list", t->w - 2, T_INK);
    else
        letters(x, y, "grid", t->w, T_INK);
}

void place(const Thing *t, int *b)      // where it is in the picture: column, line, columns, lines
{
    b[0] = OX + t->x;
    b[1] = top() + t->y;
    b[2] = wide(t);
    b[3] = lines(t);
    if (t->kind == WINDOW) {
        b[0] = OX;
        b[1] = OY;
        b[2] = t->w;
        b[3] = t->h + top() - OY;
    } else if (t->kind == MENU) {
        b[0] = OX + 1;
        b[1] = OY + TH;
        for (Thing *m = menu(0); m < t; m++)
            b[0] += head(m->text) + 2;
        b[2] = head(t->text) + 2;
        b[3] = MH - 1;
    }
}

int sizes(const Thing *t) { return t->kind != LABEL && t->kind != MENU; }

void chosen()                           // a line around the one that is chosen, and its corner to hold
{
    int b[4];
    Thing *t = g_t + g_sel;
    place(t, b);
    int x0 = b[0] << px_cs, x1 = ((b[0] + b[2]) << px_cs) - 1, y1 = b[1] + b[3] - 1, c = px_mode == 2 ? 7 : 3;
    pix_frame(x0 - 1, b[1] - 1, x1 + 1, y1 + 1, T_PICK);
    if (sizes(t))
        pix_rect(x1 - c, y1 - 3, x1, y1, T_PICK);
}

void numbers()                          // under the tools: where it is, how large
{
    char r[12];
    Thing *t = g_t + g_sel;
    int v[4], n = t->kind == LABEL ? 2 : t->kind == MENU ? 0 : t->kind == LIST || t->kind == GRID || t->kind == WINDOW ? 4 : 3;
    v[0] = t->x;
    v[1] = t->y;
    v[2] = t->w;
    v[3] = t->h;
    for (int k = 0; k < 2; k++) {
        r[0] = 0;
        if (n > k * 2) {
            u_num(r, v[k * 2]);
            if (n > k * 2 + 1)
                strcat(u_num(strcat(r, k ? " x " : ", "), v[k * 2 + 1]), "");
        }
        if (!k && t->kind == WINDOW && !g_placed)
            strcpy(r, "middle");        // (of the screen: write_out)
        while (strlen(r) < 10)
            strcat(r, " ");
        grid_put(g_win, g_tools, 16 + k, 0, r);
    }
}

void draw()
{
    Thing *w = g_t;
    int b[4];
    place(w, b);
    pix_rect(0, 0, px_w - 1, px_h - 1, T_BACK);
    box(b[0], b[1], b[2], b[3], T_PAPER);
    box(b[0], b[1], b[2], TH - 1, T_HEAD);
    letters(b[0] + 2, b[1] + 1, w->text, w->w - (w->w >= 22 ? 16 : 13), px_mode == 2 ? T_PAPER : T_INK);
    for (int k = w->w >= 22 ? 12 : 9; k > 0; k -= 3)
        box(b[0] + b[2] - k, b[1] + 1, 2, 7, T_PAPER);
    edge(b[0], b[1], b[2], b[3], T_INK);
    box(b[0], b[1] + TH - 1, b[2], 1, T_INK);
    if (g_m) {
        int x = OX + 1;
        for (int k = 0; k < g_m; k++) {
            int n = head(menu(k)->text);
            letters(x + 1, OY + TH, menu(k)->text, n, T_INK);
            x += n + 2;
        }
        box(b[0], OY + TH + MH - 1, b[2], 1, T_INK);
    }
    for (int k = 1; k <= g_n; k++)
        thing(g_t + k);
    chosen();
    pix_show();
    numbers();
}

// ---- the things ----------------------------------------------------------------------------------
void fields()                           // the text and the name of the one that is chosen
{
    Thing *t = g_t + g_sel;
    char s[34];
    int n = strlen(t->text);
    memcpy(s, t->text, n > 32 ? 32 : n);
    s[n > 32 ? 32 : n] = 0;
    ctl_text(g_win, g_ftext, g_fresh ? "" : s);
    ctl_text(g_win, g_fname, t->name);
    win_keys(g_win, g_fresh ? g_ftext : 0);
    say(g_fresh ? t->kind == LIST || t->kind == GRID ? "RETURN: this is its name" : t->kind == MENU ? "Like File|Open, then RETURN" : "Type its text, then RETURN"
        : t->kind == MENU ? "A menu: DEL takes it away" : t->kind == WINDOW ? "The window: its corner sizes it" : "Drag it, or its corner; DEL");
}

void tool(int k)
{
    grid_mark(g_win, g_tools, k ? k * 2 : 0);
    g_tool = k;
}

void choose(int k, int fresh)
{
    g_sel = k;
    g_fresh = fresh;
    tool(0);
    fields();
}

int taken(const char *s, int but)       // the name is another one's
{
    for (int k = 0; k <= g_n; k++)
        if (k != but && g_t[k].name[0] && same(g_t[k].name, s))
            return 1;
    return 0;
}

void fit(Thing *t)                      // in the window, if it can be
{
    int w = g_t[0].w - 1 - wide(t), h = g_t[0].h - 1 - lines(t);
    if (t->x > w)
        t->x = w < 1 ? 1 : w;
    if (t->y > h)
        t->y = h < 0 ? 0 : h;
}

int put_in(int kind, int x, int y)      // a new one there: 1
{
    Thing *t;
    if (kind == MENU) {
        if (g_m == NM) {
            say("A window has four menus at most");
            return 0;
        }
        t = menu(g_m++);
        memset(t, 0, sizeof(Thing));
        strcpy(t->text, "Menu|Item");
    } else {
        if (g_n == NC) {
            say("A window has ten things at most");
            return 0;
        }
        t = g_t + ++g_n;
        memset(t, 0, sizeof(Thing));
        t->x = x < 1 ? 1 : x;
        t->y = y < 0 ? 0 : y;
        strcpy(t->text, kind == LABEL ? "Label" : kind == BUTTON ? "Button" : "");
        t->w = kind == BUTTON ? 10 : kind == GRID ? 20 : 16;
        t->h = kind == LIST ? 4 : kind == GRID ? 6 : 1;
        if (kind != LABEL)
            for (int k = 1; k < 20; k++) {
                t->name[0] = g_first[kind];
                t->name[1] = 0;
                u_num(t->name, k);
                if (!taken(t->name, g_n))
                    break;
            }
    }
    t->kind = kind;
    if (kind != MENU)
        fit(t);
    choose(t - g_t, 1);
    return 1;
}

void below()                            // the place under the lowest: for who has no mouse at hand
{
    int y = 2;
    for (int k = 1; k <= g_n; k++)
        if (g_t[k].y + lines(g_t + k) + 2 > y)
            y = g_t[k].y + lines(g_t + k) + 2;
    put_in(g_tool, 2, y);
}

void take_away()
{
    if (!g_sel)
        return;
    int last = g_sel > NC ? NC + g_m-- : g_n--;
    for (int k = g_sel; k < last; k++)
        g_t[k] = g_t[k + 1];
    choose(0, 0);
    draw();
}

int find(int x, int y)                  // what is at this column and line: its number, -1: nothing
{
    int b[4];
    for (int k = NC + g_m; k >= 0; k--) {
        if (k > g_n && k <= NC)
            continue;
        place(g_t + k, b);
        if (x >= b[0] && x < b[0] + b[2] && y >= b[1] && y < b[1] + b[3])
            return k;
    }
    return -1;
}

// ---- the mouse -----------------------------------------------------------------------------------
int g_hold, g_hx, g_hy;                 // 1: it is moved, 2: sized; where in it the pointer took it
int g_hb[4];                            // the frame that shows where it would be

void frame() { edge(g_hb[0], g_hb[1], g_hb[2], g_hb[3], -1); }

void down(int x, int y)                 // the button, at this column and line
{
    int b[4], k = find(x, y);
    if (g_tool) {
        y -= top();
        if (put_in(g_tool, x - OX, y < 0 ? 0 : y & 0xFE))
            draw();
        return;
    }
    if (k < 0)
        return;
    if (k != g_sel || g_fresh) {
        choose(k, 0);
        draw();
    }
    place(g_t + k, b);
    g_hold = sizes(g_t + k) && x == b[0] + b[2] - 1 && y >= b[1] + b[3] - 5 ? 2 : k && k <= NC ? 1 : 0;
    if (!g_hold)
        return;
    g_hx = x - b[0];
    g_hy = y - b[1];
    memcpy(g_hb, b, sizeof b);
    frame();
    pix_show();
}

void drag(int x, int y)
{
    int b[4], t = top();
    Thing *w = g_t;
    memcpy(b, g_hb, sizeof b);
    if (g_hold == 1) {
        b[0] = x - g_hx;
        b[1] = ((y - g_hy - t) & 0xFFFE) + t;
        if (b[0] + b[2] > OX + w->w) b[0] = OX + w->w - b[2];
        if (b[1] + b[3] > t + w->h) b[1] = t + w->h - b[3];
        if (b[0] < OX) b[0] = OX;
        if (b[1] < t) b[1] = t;
    } else {
        int least = g_sel ? 3 : 16, lh = g_sel ? 7 : t - OY + 10, mw = (px_w >> px_cs) - b[0], mh = px_h - b[1];
        if (g_sel && mw > OX + w->w - b[0]) mw = OX + w->w - b[0];
        b[2] = x - b[0] + 1;
        b[3] = y - b[1] + 2;
        if (b[2] > mw) b[2] = mw;
        if (b[3] > mh) b[3] = mh;
        if (b[2] < least) b[2] = least;
        if (b[3] < lh) b[3] = lh;
    }
    if (!memcmp(b, g_hb, sizeof b))
        return;
    frame();
    memcpy(g_hb, b, sizeof b);
    frame();
    pix_show();
}

void up()
{
    Thing *t = g_t + g_sel;
    if (!g_hold)
        return;
    if (g_hold == 1) {
        t->x = g_hb[0] - OX;
        t->y = g_hb[1] - top();
    } else {
        t->w = g_hb[2];
        int h = g_hb[3];
        if (t->kind == WINDOW)
            t->h = h - (top() - OY);
        else if (t->kind == LIST)
            t->h = h < 20 ? 1 : (h - 2) / 9 > 24 ? 24 : (h - 2) / 9;
        else if (t->kind == GRID)
            t->h = h / 7;
    }
    g_hold = 0;
    draw();
}

void nudge(int dx, int dy, int size)    // the cursor keys: by one; with SHIFT its size
{
    Thing *t = g_t + g_sel;
    int x = t->x + dx, y = t->y + dy, w = t->w + dx, h = t->h + dy;
    if (size) {
        if (!sizes(t) || w < 3 || w > 80 || h < 1 || h > 180 || t->kind == WINDOW && (w < 16 || h < 10) || t->kind == LIST && h > 24)
            return;
        t->w = w;
        if (t->kind != BUTTON && t->kind != FIELD)
            t->h = h;
    } else {
        if (t->kind == MENU || x < 0 || y < 0 || x > 79 || y > 180)
            return;
        t->x = x;
        t->y = y;
        if (!g_sel)
            g_placed = 1;
    }
    draw();
}

// ---- its text and its name -----------------------------------------------------------------------
int a_word(const char *s)               // it is one of SuperBASIC's (the editor's list of them)
{
    int fd = open("/usr/share/sb/help.txt", O_RDONLY, 0), n, k = strlen(s), at = 0, hit = 0;
    while (fd >= 0 && !hit && (n = read(fd, u_buf, U_BUF)) > 0)
        for (int i = 0; i < n && !hit; i++) {   // (at: how much of this line's word is as the name; -1: not it)
            int c = u_buf[i];
            if (c == '\n')
                at = 0;
            else if (at >= 0) {
                if (at == k)
                    hit = c == '\t';
                at = at < k && low(c) == low(s[at]) ? at + 1 : -1;
            }
        }
    if (fd >= 0)
        close(fd);
    return hit;
}

void named(const char *s)
{
    Thing *t = g_t + g_sel;
    int n = strlen(s), bad = n >= NAME || n && (!is_let(*s) || *s == '_');
    for (const char *p = s; *p; p++)
        if (!is_let(*p) && !is_dig(*p))
            bad = 1;
    if (t->kind == MENU) {
        say("A menu has no name");
        return;
    }
    if (bad || !n && t->kind != LABEL)
        say("Letters and digits, 11 at most");
    else if (n && taken(s, g_sel))
        say("Another one has that name");
    else if (n && a_word(s))
        say("That is a word of SuperBASIC");
    else {
        strcpy(t->name, s);
        win_keys(g_win, 0);
        say("Its name in the program");
    }
}

void texted(const char *s)
{
    Thing *t = g_t + g_sel;
    if (*s || !g_fresh) {
        int n = 0;
        for (; *s && n < TXT; s++)      // (a string of SuperBASIC has no " in it, and its letters are ASCII)
            if (!(*s & 128))
                t->text[n++] = *s == '"' ? '\'' : *s;
        t->text[n] = 0;
    }
    if (t->kind == BUTTON && t->w < strlen(t->text) + 2)
        t->w = strlen(t->text) + 2;
    if (t->kind != WINDOW && t->kind != MENU)
        fit(t);
    g_fresh = 0;
    fields();
    draw();
}

// ---- the lines -----------------------------------------------------------------------------------
int g_out;

void ln(const char *s)                  // one more, as far in as the window's line was
{
    char b[40];
    int k = g_ind > 32 ? 32 : g_ind;
    memset(b, ' ', k);
    write(g_out, b, k);
    write(g_out, s, strlen(s));
    write(g_out, "\n", 1);
}

void line_of(const Thing *t)
{
    char b[140];
    b[0] = 0;
    if (t->name[0] && t->kind != MENU)
        strcat(strcpy(b, t->name), " = ");
    strcat(b, g_word[t->kind]);
    strcat(b, t->kind == MENU ? " " : "(");
    if (t->kind == WINDOW)
        strcat(strcat(strcat(b, "\""), t->text), "\"");
    else
        strcat(b, g_t[0].name);
    if (t->kind != MENU) {
        u_num(strcat(b, ", "), t->x);
        u_num(strcat(b, ", "), t->y);
        if (t->kind != LABEL)
            u_num(strcat(b, ", "), t->w);
    }
    if (t->kind == WINDOW || t->kind == LIST || t->kind == GRID)
        u_num(strcat(b, ", "), t->h);
    else
        strcat(strcat(strcat(b, ", \""), t->text), "\"");
    if (t->kind != MENU)
        strcat(b, ")");
    ln(b);
}

void copy_kept(int fd, long n)          // n bytes of the lines kept (fewer, if there are not so many)
{
    int k;
    while (n > 0 && (k = read(fd, u_buf, n > U_BUF ? U_BUF : (int)n)) > 0) {
        write(g_out, u_buf, k);
        n -= k;
    }
}

int write_out()                         // all of it into the clipboard: 0, or -1
{
    char b[120];
    Thing *w = g_t;
    int kept = g_old ? open(g_keep, O_RDONLY, 0) : -1;
    g_out = clip_open(1);
    if (g_out < 0)
        return -1;
    if (kept >= 0)
        copy_kept(kept, g_pre);
    if (!g_placed) {                    // in the middle of the screen
        w->x = (80 - w->w) / 2;
        w->y = w->h < 160 ? (170 - w->h) / 2 : 0;
    }
    line_of(w);
    for (int k = 0; k < g_m; k++)
        line_of(menu(k));
    for (int k = 1; k <= g_n; k++)
        line_of(g_t + k);
    if (g_loop) {
        ln("repeat");
        ln("  e = event(-1)");
        for (int k = 1; k <= g_n; k++) {
            Thing *t = g_t + k;
            if (!t->name[0] || t->kind == LABEL)
                continue;
            strcpy(b, "  if e = ");
            strcat(b, t->kind == BUTTON ? "EV_CLICK" : t->kind == FIELD ? "EV_ENTER" : t->kind == LIST ? "EV_SELECT" : "EV_GRID");
            strcat(strcat(b, " and evctl = "), t->name);
            strcat(b, " then print ");
            if (t->kind == BUTTON) {
                strcat(b, "\"");
                int n = strlen(b);
                memcpy(b + n, t->text, 32);
                b[n + 32] = 0;
                strcat(b, "\"");
            } else
                strcat(b, t->kind == FIELD ? "evtext$" : t->kind == LIST ? "evkey" : "evkey; evcol");
            ln(b);
        }
        if (g_m)
            ln("  if e = EV_MENU then print evctl; evkey");
        ln("until e = EV_CLOSE");
        strcpy(b, "wclose ");
        ln(strcat(b, w->name));
    }
    if (kept >= 0) {
        copy_kept(kept, 20000);
        close(kept);
    }
    int bad = write(g_out, "", 0) < 0;
    close(g_out);
    return bad ? -1 : 0;
}

// ---- and back from them --------------------------------------------------------------------------
char *g_p;                              // where the line is read

void skip() { while (*g_p == ' ' || *g_p == '\t') g_p++; }

int word_of(char *to, int room)         // a name of the line's: its length, 0: none, or it is too long
{
    int n = 0;
    skip();
    while (is_let(*g_p) || n && is_dig(*g_p)) {
        if (n == room - 1)
            return 0;
        to[n++] = *g_p++;
    }
    to[n] = 0;
    return n;
}

int is(int c)                           // this sign is next, and is passed
{
    skip();
    if (*g_p != c)
        return 0;
    g_p++;
    return 1;
}

int number(char *to)                    // ", 12": only a plain one, to 255
{
    int v = 0, n = 0;
    if (!is(','))
        return 0;
    skip();
    while (is_dig(*g_p) && n++ < 3)
        v = v * 10 + *g_p++ - '0';
    *to = v;
    return n && v < 256;
}

int quoted(char *to)
{
    int n = 0;
    if (!is('"'))
        return 0;
    while (*g_p && *g_p != '"') {
        if (n == TXT)
            return 0;
        to[n++] = *g_p++;
    }
    to[n] = 0;
    return is('"');
}

int line_in(char *l)                    // one line of the clipboard: 1, it was the window's or one of its things'
{
    char name[NAME], w[NAME];
    Thing t;
    memset(&t, 0, sizeof t);
    g_p = l;
    skip();
    int in = g_p - l, k;
    if (!word_of(w, NAME))
        return 0;
    name[0] = 0;
    if (is('=')) {
        strcpy(name, w);
        if (!word_of(w, NAME))
            return 0;
    }
    for (k = LABEL; k <= WINDOW; k++)
        if (same(w, g_word[k]))
            break;
    if (k > WINDOW || (k == WINDOW) != !g_old)          // (things before a window, or a second window: kept)
        return 0;
    t.kind = k;
    strcpy(t.name, name);
    if (k == MENU ? name[0] != 0 : !is('('))
        return 0;
    if (k == WINDOW) {
        if (!name[0] || !quoted(t.text))
            return 0;
    } else if (!word_of(w, NAME) || !same(w, g_t[0].name))
        return 0;
    if (k != MENU && (!number(&t.x) || !number(&t.y) || k != LABEL && !number(&t.w)))
        return 0;
    if (k == WINDOW || k == LIST || k == GRID) {
        if (!number(&t.h) || !t.h)
            return 0;
    } else if (!is(',') || !quoted(t.text))
        return 0;
    if (k != MENU && !is(')'))
        return 0;
    skip();
    if (*g_p)                           // (more on the line: it stays as it is)
        return 0;
    if (k == WINDOW) {
        g_t[0] = t;
        g_old = g_placed = 1;
        g_ind = in;
        g_loop = 0;
    } else if (k == MENU) {
        if (g_m == NM)
            return 0;
        *menu(g_m++) = t;
    } else {
        if (g_n == NC)
            return 0;
        g_t[++g_n] = t;
    }
    return 1;
}

void blank()                            // a new window
{
    memset(g_t, 0, sizeof g_t);
    g_n = g_m = g_sel = g_old = g_placed = g_ind = g_pre = 0;
    g_loop = 1;
    Thing *w = g_t;
    w->kind = WINDOW;
    w->w = 36;
    w->h = 80;
    strcpy(w->name, "w");
    strcpy(w->text, "My window");
}

int read_in()                           // the window of the clipboard: 1
{
    char l[202];
    int in = clip_open(0), n = 0, k = 0, i = 0, len = 0, out;
    if (in < 0)
        return 0;
    blank();
    out = open(g_keep, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    for (;;) {
        if (i == k) {
            k = read(in, u_buf, U_BUF);
            i = 0;
            if (k <= 0) {
                if (!len)
                    break;
                u_buf[0] = '\n';        // (the last line has no end)
                k = 1;
            }
        }
        int c = u_buf[i++];
        if (c == '\r')
            continue;
        if (c != '\n' && len < 200) {
            l[len++] = c;
            continue;
        }
        l[len] = 0;
        if (c != '\n' || !line_in(l)) { // (a line too long for this: as it is, in pieces)
            l[len] = c;
            write(out, l, len + 1);
            n += len + 1;
            if (!g_old)
                g_pre = n;
        }
        len = 0;
    }
    close(in);
    close(out);
    if (!g_old)
        blank();
    return g_old;
}

// ---- the window ----------------------------------------------------------------------------------
void tiles()
{
    pix_mix(T_BACK, 1, 0, px_quarter);
    pix_ink(T_PAPER, 0);
    pix_ink(T_INK, 1);
    pix_ink(T_HEAD, px_mode == 2 ? 1 : 2);
    pix_ink(T_PICK, px_mode == 2 ? 1 : 3);
}

void layout()                           // wide: the tools at the left; on a desktop of 40 columns they are in the menu alone
{
    int narrow = g_ww < 70, x = narrow ? 1 : 13, y = narrow ? 116 : 144;
    ctl_place(g_win, g_tools, narrow ? 60 : 1, 3, 11, 18);
    canvas_view(g_win, px_ctl, x, 2, 0, 0, narrow ? 38 : 64, narrow ? 112 : 138);
    ctl_place(g_win, g_l1, 1, y + 2, 0, 0);
    ctl_place(g_win, g_ftext, 7, y, narrow ? 21 : 34, 0);
    ctl_place(g_win, g_l2, narrow ? 1 : 43, narrow ? y + 16 : y + 2, 0, 0);
    ctl_place(g_win, g_fname, narrow ? 7 : 50, narrow ? y + 14 : y, 14, 0);
    ctl_place(g_win, g_done, narrow ? 29 : 66, y, narrow ? 10 : 11, 0);
    ctl_place(g_win, g_say, 1, narrow ? y + 29 : y + 14, 0, 0);
}

const char g_inks[12] = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

int picture(int mode)
{
    if (pix_open(g_win, mode, mode == 0 ? 38 : 64, mode == 0 ? 112 : 138, g_inks) < 0)
        return -1;
    tiles();
    layout();
    if (!mode) {                        // (a new window that would not fit)
        if (g_t[0].w > 36 && !g_old) g_t[0].w = 36;
    }
    draw();
    return 0;
}

void tool_rows()
{
    const char *n[7] = {"Choose", "Label", "Button", "Field", "List", "Grid", "Menu"};
    for (int k = 0; k < 7; k++)
        grid_put(g_win, g_tools, k * 2, 1, n[k]);
}

int finish()                            // the lines are in the clipboard: 1, this ends
{
    if (write_out() < 0) {
        say("Cannot write in /tmp");
        return 0;
    }
    desk_msg[0] = 'e';                  // (EV_ENTER for the editor)
    desk_msg[1] = desk_msg[2] = 1;
    if (g_ed && desk_sys(6, desk_msg, 0, g_ed | 3 << 8) >= 0)
        return 1;
    say("Copied: CTRL+V in the editor");        // (it is alone, or the editor has gone)
    return 0;
}

void take_keys(struct DeskEvent *e)
{
    for (char *p = e->text; *p; p++) {
        int c = *p;
        if (c == 27 && p[1] == '[' && p[2] >= 'A' && p[2] <= 'D') {
            c = p[2];
            p += 2;
            nudge(c == 'C' ? 1 : c == 'D' ? -1 : 0, c == 'B' ? 1 : c == 'A' ? -1 : 0, e->ctl == 2);
        } else if (c == 127 || c == 8 || c == 4)
            take_away();
        else if (c == 9) {              // the next one
            int k = g_sel + 1;
            if (k > g_n && k <= NC)
                k = NC + 1;
            choose(k > NC + g_m ? 0 : k, 0);
            draw();
        } else if (c == 27 && g_tool) {
            tool(0);
            fields();
        } else if (c == 13 || c == 10) {
            if (g_tool) {
                below();
                draw();
            } else
                win_keys(g_win, g_ftext);
        }
    }
}

int main(int argc, char **argv)
{
    int old = 0;
    for (int k = 1; k < argc; k++)
        if (!strcmp(argv[k], "-e"))
            old = 1;
        else
            g_ed = atoi(argv[k]);
    if (desk_join(2) < 0) {
        printf("deskform: no desktop runs (startx)\n");
        return 1;
    }
    u_num(strcpy(g_keep, "/tmp/.fm"), getpid());
    blank();
    if (old)
        old = read_in() ? 1 : -1;
    int mode = pix_mode();
    g_win = win_new("Window designer", 1, 0, 78, 168);
    if (g_win < 0)
        return 1;
    g_ww = mode ? 78 : 40;
    win_adapt(g_win);
    win_menu(g_win, "Design|New|From the clipboard|The loop too|Window only|Quit");
    win_menu(g_win, "Put in|Label|Button|Field|List|Grid|Menu");
    g_tools = ctl_grid(g_win, 1, 3, 11, 18);
    g_l1 = ctl_label(g_win, 1, 146, "Text:");
    g_ftext = ctl_field(g_win, 7, 144, 34, "");
    g_l2 = ctl_label(g_win, 43, 146, "Name:");
    g_fname = ctl_field(g_win, 50, 144, 14, "");
    g_done = ctl_button(g_win, 66, 144, 11, g_ed ? "Done" : "Copy");
    g_say = ctl_label(g_win, 1, 158, "");
    if (picture(mode) < 0) {
        printf("deskform: no memory for the picture\n");
        win_close(g_win);
        desk_close();
        return 1;
    }
    tool_rows();
    choose(0, 0);
    if (old)
        say(old > 0 ? "The window of the lines chosen" : "No window in them: a new one");
    win_show(g_win);
    struct DeskEvent e;
    while (!px_quit) {
        if (px_new >= 0) {
            int m = px_new;
            px_new = -1;
            g_hold = 0;
            if (picture(m) < 0)
                break;
            tool_rows();
            continue;
        }
        if (pix_event(&e, -1) <= 0 || e.win != g_win)
            continue;
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_SIZE) {
            g_ww = e.ctl;
            layout();
            tool_rows();
            tool(g_tool);
            numbers();
        } else if (e.ctl == px_ctl && (e.kind == EV_GRID || e.kind == EV_DRAG || e.kind == EV_UP)) {
            int x = pix_x(&e) >> px_cs;
            if (e.kind == EV_GRID)
                down(x, e.key);
            else if (g_hold) {
                drag(x, e.key);
                if (e.kind == EV_UP)
                    up();
            }
        } else if (e.kind == EV_GRID && e.ctl == g_tools) {
            if (e.key < 14) {
                tool((e.key + 1) >> 1 > 6 ? 6 : (e.key + 1) >> 1);
                say(g_tool ? "Click where it goes" : "Click on a thing");
            }
        } else if (e.kind == EV_KEY)
            take_keys(&e);
        else if (e.kind == EV_ENTER) {
            if (e.ctl == g_fname)
                named(e.text);
            else
                texted(e.text);
        } else if (e.kind == EV_CLICK) {
            if (finish())
                break;
        } else if (e.kind == EV_MENU && e.ctl == 1) {
            tool(e.key + 1);
            say("Click where it goes, or RETURN");
            win_keys(g_win, 0);
        } else if (e.kind == EV_MENU) {
            if (e.key == 0) {
                blank();
                choose(0, 0);
                draw();
            } else if (e.key == 1) {
                int ok = read_in();
                choose(0, 0);
                draw();
                say(ok ? "The window of the lines chosen" : "No window in them: a new one");
            } else if (e.key == 4)
                break;
            else {
                g_loop = e.key == 2;
                say(g_loop ? "With a loop for its events" : "Only the window's lines");
            }
        }
    }
    unlink(g_keep);
    if (!px_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
