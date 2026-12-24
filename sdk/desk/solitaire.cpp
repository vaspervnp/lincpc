// solitaire.cpp - Solitaire (Klondike) on the desktop (plan item 202)
//
//      desksol
//
//      on the PC:   tools/lcc.py sdk/desk/solitaire.cpp -o DESKSOL -I build/desk --pages 24
//
// Seven columns, the stock, the waste, four places for the suits from the ace up. A card, or the cards
// that lie on it, is taken with the button held, or by a click on it and one on where it goes; a second
// click on a card sends it to its suit. The cards are drawn in pixels (pix.h): in Mode 0 white on green
// with red suits, in Mode 1 in the desktop's four colours, in Mode 2 red suits are hollow.
//
// Keys: SPACE turns the next card, U takes back (as often as you like, 250 moves), F sends all that can
// go to the suits, N deals anew, ESC lets go of what is chosen.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define DESK_SIZE
#define DESK_SELECT
#define DESK_DRAW
#include <desk.h>
#include <deskdraw.h>
#include <gfx.h>
#define PX_BITS
#include "pix.h"

// ---- the cards: 0-51, the suit * 13 + the rank (0 the ace); suits: 0 spades, 1 hearts, 2 clubs, 3 diamonds
enum { STOCK, WASTE, SUITS, COLS = 6, NPILE = 13 };
char g_p[NPILE][52];                    // the piles, their bottom card first
int g_n[NPILE], g_hid[NPILE];           // so many cards; so many of them face down (columns)
int g_three;                            // the stock gives three at a time
int g_moves;
enum { UNDOS = 250 };
char g_u[UNDOS][4];                     // moves: from, to, how many, 1: a hidden card was turned up
int g_un;                               // so many

int g_win, g_vw;
int c_w, c_h = 34, c_gap, c_sx, c_top = 40;     // a card, the space between two, a bitmap's pixel, where the columns begin
enum { T_TABLE, T_CARD, T_BLACK, T_RED, T_BACK, T_LINE, T_EMPTY };
int g_sel = -1, g_at;                   // what is chosen: the pile, the card in it; -1 none
int g_fx, g_fy, g_fh, g_framed;         // the frame that follows the pointer

const char g_inks[12] = {GFX_BRIGHT_WHITE, GFX_BRIGHT_RED, GFX_GREEN, GFX_BLUE, GFX_SKY_BLUE, GFX_BRIGHT_GREEN,
                         GFX_WHITE, GFX_BLACK, GFX_BLACK, GFX_BLACK, GFX_BLACK, GFX_BLACK};
const char g_suit[4][8] = {
    {0x10, 0x38, 0x7C, 0xFE, 0xFE, 0x54, 0x10, 0x38},   // spades
    {0x6C, 0xFE, 0xFE, 0xFE, 0x7C, 0x38, 0x10, 0},      // hearts
    {0x38, 0x38, 0x10, 0xD6, 0xFE, 0xD6, 0x10, 0x38},   // clubs
    {0x10, 0x38, 0x7C, 0xFE, 0x7C, 0x38, 0x10, 0}       // diamonds
};
const char g_hollow[2][8] = {{0x6C, 0x92, 0x82, 0x82, 0x44, 0x28, 0x10, 0}, {0x10, 0x28, 0x44, 0x82, 0x44, 0x28, 0x10, 0}};
const char g_rank[13][7] = {
    {0x38, 0x6C, 0xC6, 0xC6, 0xFE, 0xC6, 0xC6}, {0x7C, 0xC6, 0x06, 0x1C, 0x70, 0xC0, 0xFE},
    {0x7C, 0xC6, 0x06, 0x3C, 0x06, 0xC6, 0x7C}, {0x1C, 0x3C, 0x6C, 0xCC, 0xFE, 0x0C, 0x0C},
    {0xFE, 0xC0, 0xFC, 0x06, 0x06, 0xC6, 0x7C}, {0x3C, 0x60, 0xC0, 0xFC, 0xC6, 0xC6, 0x7C},
    {0xFE, 0x06, 0x0C, 0x18, 0x30, 0x30, 0x30}, {0x7C, 0xC6, 0xC6, 0x7C, 0xC6, 0xC6, 0x7C},
    {0x7C, 0xC6, 0xC6, 0x7E, 0x06, 0x0C, 0x78}, {0xCE, 0xDB, 0xDB, 0xDB, 0xDB, 0xDB, 0xCE},
    {0x1E, 0x06, 0x06, 0x06, 0xC6, 0xC6, 0x7C}, {0x7C, 0xC6, 0xC6, 0xC6, 0xD6, 0xCC, 0x76},
    {0xC6, 0xCC, 0xD8, 0xF0, 0xD8, 0xCC, 0xC6}
};
const char g_weave[8] = {0x99, 0x3C, 0x66, 0xC3, 0xC3, 0x66, 0x3C, 0x99};

// ---- where they lie ------------------------------------------------------------------------------
int pile_x(int p)
{
    int k = p < 2 ? p : p < COLS ? p + 1 : p - COLS;
    return c_gap + k * (c_w + c_gap);
}

int step_of(int p)                      // the lines from a face-up card of a column to the next
{
    int up = g_n[p] - g_hid[p] - 1, room = px_h - c_top - c_h - g_hid[p] * 3 - 1;
    return up > 0 && up * 9 > room ? room / up : 9;
}

int card_y(int p, int k)
{
    if (p < COLS)
        return 2;
    return c_top + (k < g_hid[p] ? k * 3 : g_hid[p] * 3 + (k - g_hid[p]) * step_of(p));
}

int fan(int p, int k)                   // the waste shows up to three: how far right card k is
{
    if (p != WASTE || !g_three)
        return 0;
    int first = g_n[WASTE] > 3 ? g_n[WASTE] - 3 : 0;
    return k < first ? 0 : (k - first) * (c_w * 2 / 5);
}

// ---- drawing -------------------------------------------------------------------------------------
void tiles()
{
    if (px_mode == 0) {
        pix_ink(T_TABLE, 6);
        pix_ink(T_CARD, 4);
        pix_ink(T_BLACK, 1);
        pix_ink(T_RED, 5);
        pix_mix(T_BACK, 7, 8, g_weave);
        pix_ink(T_EMPTY, 9);
    } else if (px_mode == 1) {
        pix_ink(T_TABLE, 3);
        pix_ink(T_CARD, 0);
        pix_ink(T_BLACK, 1);
        pix_ink(T_RED, 2);
        pix_mix(T_BACK, 2, 0, g_weave);
        pix_mix(T_EMPTY, 3, 0, px_half);
    } else {
        pix_mix(T_TABLE, 1, 0, px_half);
        pix_ink(T_CARD, 0);
        pix_ink(T_BLACK, 1);
        pix_ink(T_RED, 1);
        pix_mix(T_BACK, 1, 0, g_weave);
        pix_ink(T_EMPTY, 0);
    }
    pix_ink(T_LINE, 1);
}

void suit(int x, int y, int s, int sx, int sy)
{
    pix_bits(x, y, px_mode == 2 && s & 1 ? g_hollow[s >> 1] : g_suit[s], 8, 1, sx, sy, s & 1 ? T_RED : T_BLACK);
}

// a card, h lines of it from the top (what the next one leaves of it); -1: its back, -2: an empty place
void draw_card(int x, int y, int c, int h)
{
    int x1 = x + c_w - 1, y1 = y + h - 1;
    if (c == -2) {
        pix_rect(x, y, x1, y1, T_EMPTY);
        pix_frame(x, y, x1, y1, T_LINE);
        return;
    }
    pix_rect(x, y, x1, y, T_LINE);
    pix_rect(x, y + 1, x, y1, T_LINE);
    pix_rect(x1, y + 1, x1, y1, T_LINE);
    if (h == c_h) {
        pix_rect(x, y1, x1, y1, T_LINE);
        y1--;
    }
    if (c < 0) {
        pix_rect(x + 1, y + 1, x1 - 1, y1, T_BACK);
        return;
    }
    pix_rect(x + 1, y + 1, x1 - 1, y1, T_CARD);
    if (h < 8)                          // (a column so long that its cards show little: the rank alone)
        pix_bits(x + 2 * c_sx, y + 1, g_rank[c % 13], h - 1, 1, c_sx, 1, c / 13 & 1 ? T_RED : T_BLACK);
    else {
        pix_bits(x + (px_mode ? 2 * c_sx : 1), y + 1, g_rank[c % 13], 7, 1, c_sx, 1, c / 13 & 1 ? T_RED : T_BLACK);
        suit(x + c_w - 9 * c_sx, y + 1, c / 13, c_sx, 1);
    }
    if (h == c_h)
        suit(x + (c_w - 16 * c_sx) / 2 + (px_mode ? 0 : 4), y + 13, c / 13, px_mode ? c_sx * 2 : 1, 2);
}

void draw_pile(int p)
{
    int x = pile_x(p), n = g_n[p];
    if (p < COLS) {
        int w = p == WASTE ? c_w + c_gap + c_w - 1 : c_w - 1;   // (the waste's fan reaches over the empty place)
        if (p == WASTE)
            pix_rect(x, 2, x + w, 2 + c_h - 1, T_TABLE);
        if (!n) {
            draw_card(x, 2, -2, c_h);
            if (p >= SUITS)
                suit(x + (c_w - 8 * c_sx) / 2, 15, p - SUITS, c_sx, 1);
        } else if (p == STOCK)
            draw_card(x, 2, -1, c_h);
        else if (p >= SUITS || !g_three)
            draw_card(x, 2, g_p[p][n - 1], c_h);
        else
            for (int k = n > 3 ? n - 3 : 0; k < n; k++)
                draw_card(x + fan(p, k), 2, g_p[p][k], c_h);
        return;
    }
    int y = c_top;
    if (!n) {
        draw_card(x, y, -2, c_h);
        y += c_h;
    }
    for (int k = 0; k < n; k++) {
        int next = k + 1 < n ? card_y(p, k + 1) : y + c_h;
        draw_card(x, y, k < g_hid[p] ? -1 : g_p[p][k], next - y);
        y = next;
    }
    pix_rect(x, y, x + c_w - 1, px_h - 1, T_TABLE);
}

void title()
{
    char t[26];
    strcpy(t, "Solitaire");
    if (g_moves) {
        char n[8];
        itoa(g_moves, n);
        strcat(t, " - ");
        strcat(t, n);
        strcat(t, g_moves == 1 ? " move" : " moves");
    }
    win_title(g_win, t);
}

void draw_all()
{
    pix_rect(0, 0, px_w - 1, px_h - 1, T_TABLE);
    for (int p = 0; p < NPILE; p++)
        draw_pile(p);
    pix_show();
}

int open_table(int mode)                // the picture for this mode
{
    c_w = mode == 0 ? 20 : mode == 1 ? 40 : 80;
    c_gap = mode == 0 ? 1 : mode == 1 ? 4 : 8;
    c_sx = mode == 2 ? 2 : 1;
    g_vw = mode == 0 ? 38 : 78;
    if (pix_open(g_win, mode, g_vw, 160, g_inks) < 0)
        return -1;
    canvas_view(g_win, px_ctl, 1, 1, 0, 0, g_vw, 160);
    tiles();
    draw_all();
    return 0;
}

// ---- the frame of what is chosen, or taken along -----------------------------------------------
void frame(int on)
{
    if (g_framed == on)
        return;
    g_framed = on;
    pix_frame(g_fx, g_fy, g_fx + c_w - 1, g_fy + g_fh - 1, -1);
    pix_frame(g_fx + 1, g_fy + 1, g_fx + c_w - 2, g_fy + g_fh - 2, -1);
}

void choose(int p, int k)
{
    frame(0);
    g_sel = p;
    g_at = k;
    if (p < 0)
        return;
    g_fx = pile_x(p) + fan(p, k);
    g_fy = card_y(p, k);
    g_fh = card_y(p, g_n[p] - 1) + c_h - g_fy;
    frame(1);
}

// ---- the game ------------------------------------------------------------------------------------
int goes(int c, int to)                 // may card c go on pile `to`?
{
    int n = g_n[to];
    if (to >= COLS) {
        if (!n)
            return c % 13 == 12;
        int t = g_p[to][n - 1];
        return (t / 13 & 1) != (c / 13 & 1) && t % 13 == c % 13 + 1;
    }
    return to >= SUITS && c / 13 == to - SUITS && c % 13 == n;
}

void shift(int from, int to, int n)     // the last n cards
{
    memcpy(g_p[to] + g_n[to], g_p[from] + g_n[from] - n, n);
    g_n[to] += n;
    g_n[from] -= n;
}

void note(int from, int to, int n, int turned)
{
    if (g_un == UNDOS) {
        memcpy(g_u[0], g_u[1], (UNDOS - 1) * 4);
        g_un--;
    }
    char *u = g_u[g_un++];
    u[0] = from;
    u[1] = to;
    u[2] = n;
    u[3] = turned;
    g_moves++;
}

void move(int from, int to, int n)      // a move of the player's, with what follows from it
{
    choose(-1, 0);
    shift(from, to, n);
    int turned = from >= COLS && g_n[from] && g_hid[from] == g_n[from];
    if (turned)
        g_hid[from]--;
    note(from, to, n, turned);
    draw_pile(from);
    draw_pile(to);
    pix_show();
}

void deal()                             // the next card of the stock, or the waste turned over
{
    choose(-1, 0);
    if (g_n[STOCK]) {
        int n = g_three ? 3 : 1;
        if (n > g_n[STOCK])
            n = g_n[STOCK];
        for (int k = 0; k < n; k++)
            shift(STOCK, WASTE, 1);
        note(STOCK, WASTE, n, 0);
    } else if (g_n[WASTE]) {
        int n = g_n[WASTE];
        while (g_n[WASTE])
            shift(WASTE, STOCK, 1);
        note(WASTE, STOCK, n, 0);
    } else
        return;
    draw_pile(STOCK);
    draw_pile(WASTE);
    pix_show();
    title();
}

void undo()
{
    choose(-1, 0);
    if (!g_un) {
        pix_show();
        return;
    }
    char *u = g_u[--g_un];
    int from = u[0], to = u[1], n = u[2];
    if (u[3])
        g_hid[from]++;
    if (from < 2 && to < 2)             // (the stock's: a card at a time, the last first)
        while (n--)
            shift(to, from, 1);
    else
        shift(to, from, n);
    g_moves--;
    draw_pile(from);
    draw_pile(to);
    pix_show();
    title();
}

int home(int p)                         // the last card of pile p to its suit, if it goes there
{
    int n = g_n[p];
    if (!n)
        return 0;
    int c = g_p[p][n - 1], to = SUITS + c / 13;
    if (!goes(c, to))
        return 0;
    move(p, to, 1);
    return 1;
}

int won()
{
    return g_n[SUITS] + g_n[SUITS + 1] + g_n[SUITS + 2] + g_n[SUITS + 3] == 52;
}

void finish()                           // all that can go to the suits
{
    int any = 1;
    while (any) {
        any = home(WASTE);
        for (int p = COLS; p < NPILE; p++)
            any |= home(p);
    }
    title();
}

void new_game()
{
    char d[52];
    for (int k = 0; k < 52; k++)
        d[k] = k;
    for (int k = 51; k > 0; k--) {
        int j = (rand() & 0x7FFF) % (k + 1), t = d[k];
        d[k] = d[j];
        d[j] = t;
    }
    memset(g_n, 0, sizeof g_n);
    memset(g_hid, 0, sizeof g_hid);
    char *q = d;
    for (int c = 0; c < 7; c++) {
        g_n[COLS + c] = c + 1;
        g_hid[COLS + c] = c;
        memcpy(g_p[COLS + c], q, c + 1);
        q += c + 1;
    }
    g_n[STOCK] = 24;
    memcpy(g_p[STOCK], q, 24);
    g_un = g_moves = 0;
    g_framed = 0;
    g_sel = -1;
}

// ---- the mouse -----------------------------------------------------------------------------------
int h_k;                                // the card under the pointer
int hit(int x, int y)                   // the pile under it, -1 none; h_k: which card (-1: its empty place)
{
    for (int p = NPILE - 1; p >= 0; p--) {
        int px = pile_x(p), n = g_n[p];
        if (p < COLS) {
            int f = n ? fan(p, n - 1) : 0;
            if (y < 2 || y >= 2 + c_h || x < px || x >= px + f + c_w)
                continue;
            h_k = n - 1;
            return p;
        }
        if (x < px || x >= px + c_w || y < c_top)
            continue;
        h_k = n - 1;
        if (n && y >= card_y(p, n - 1) + c_h)
            return p;
        while (h_k > 0 && y < card_y(p, h_k))
            h_k--;
        return p;
    }
    return -1;
}

int d_p = -1, d_k, d_x, d_y, d_ox, d_oy, d_far; // the button is held: on this card, from there; it moved

int drop(int to)                        // what is chosen goes there, if it may
{
    if (g_sel < 0 || to < 0 || to == g_sel)
        return 0;
    int n = g_n[g_sel] - g_at, c = g_p[g_sel][g_at];
    if ((to < COLS && n > 1) || !goes(c, to))
        return 0;
    move(g_sel, to, n);
    title();
    return 1;
}

void press(int x, int y)
{
    int p = hit(x, y);
    d_p = -1;
    d_far = 0;
    if (p == STOCK) {
        deal();
        return;
    }
    if (g_sel >= 0) {                   // something is chosen: does it go here?
        if (p == g_sel && h_k == g_at) {        // (the same card once more: to its suit)
            if (g_at != g_n[p] - 1 || p == WASTE + 1 || !home(p))
                choose(-1, 0);
            pix_show();
            title();
            return;
        }
        if (drop(p))
            return;
    }
    choose(-1, 0);
    if (p > STOCK && h_k >= 0 && (p < COLS || h_k >= g_hid[p])) {
        choose(p, h_k);
        d_p = p;
        d_k = h_k;
        d_x = x;
        d_y = y;
        d_ox = x - g_fx;
        d_oy = y - g_fy;
    }
    pix_show();
}

void drag(int x, int y)
{
    if (d_p < 0)
        return;
    if (!d_far && x - d_x < 4 * c_sx && d_x - x < 4 * c_sx && y - d_y < 4 && d_y - y < 4)
        return;
    d_far = 1;
    frame(0);
    g_fx = x - d_ox;
    g_fy = y - d_oy;
    if (g_fx < 0) g_fx = 0;
    if (g_fy < 0) g_fy = 0;
    if (g_fx > px_w - c_w) g_fx = px_w - c_w;
    if (g_fy > px_h - 10) g_fy = px_h - 10;
    frame(1);
    pix_show();
}

void release(int x, int y)
{
    if (d_p < 0 || !d_far) {            // (a click: the card stays chosen)
        d_p = -1;
        return;
    }
    d_p = -1;
    int mid = g_fx + c_w / 2, to = hit(mid, g_fy + 5);  // where the middle of the card's top is; else the pointer
    if (!drop(to) && !drop(hit(x, y))) {
        choose(-1, 0);
        pix_show();
    }
}

// ---- the window ----------------------------------------------------------------------------------
int again(const char *l1, const char *b1, const char *b2)       // 1: the first button
{
    int w = win_new("Solitaire", 100, 70, 32, 34), r = -1;
    if (w < 0)
        return 0;
    desk_nctl[w] = 0;
    ctl_label(w, 2, 5, l1);
    int a = ctl_button(w, 2, 18, strlen(b1) + 2, b1), b = ctl_button(w, 28 - strlen(b2), 18, strlen(b2) + 2, b2);
    win_show(w);
    struct DeskEvent e;
    while (r < 0) {
        if (pix_event(&e, -1) <= 0)
            return 0;
        if (e.win == w && (e.kind == EV_CLOSE || (e.kind == EV_CLICK && e.ctl == b)))
            r = 0;
        else if (e.win == w && e.kind == EV_CLICK && e.ctl == a)
            r = 1;
    }
    win_close(w);
    return r;
}

void play_new()
{
    new_game();
    title();
    draw_all();
}

int main(int argc, char **argv)
{
    if (desk_join(2) < 0) {
        printf("desksol: no desktop runs (startx)\n");
        return 1;
    }
    srand((unsigned)jiffies() + getpid());
    if (argc > 1)                       // (a game's number: for a test, or to play the same one again)
        srand(atoi(argv[1]));
    int mode = pix_mode();
    g_win = win_new("Solitaire", 0, 0, 80, 162);
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_select(g_win);
    win_menu(g_win, "Game|New|Undo|Finish|One card|Three cards|Quit");
    new_game();
    if (open_table(mode) < 0) {
        win_close(g_win);
        if (!px_quit)
            again("No memory for its picture", "OK", "Close");
        desk_close();
        return 1;
    }
    win_show(g_win);
    struct DeskEvent e;
    int over = 0;
    while (!px_quit) {
        if (px_new >= 0) {
            int m = px_new;
            px_new = -1;
            g_framed = 0;
            g_sel = d_p = -1;
            if (open_table(m) < 0)
                break;
        }
        if (won() && !over) {
            over = 1;
            if (again("You have won!", "Play again", "Look")) {
                play_new();
                over = 0;
            }
            continue;
        }
        if (pix_event(&e, -1) <= 0)
            break;
        if (e.win != g_win)
            continue;
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_GRID && e.ctl == px_ctl)
            press(pix_x(&e), e.key);
        else if (e.kind == EV_DRAG && e.ctl == px_ctl)
            drag(pix_x(&e), e.key);
        else if (e.kind == EV_UP && e.ctl == px_ctl) {
            drag(pix_x(&e), e.key);
            release(pix_x(&e), e.key);
        } else if (e.kind == EV_MENU) {
            if (e.key == 0 || e.key == 3 || e.key == 4) {
                if (e.key)
                    g_three = e.key == 4;
                play_new();
                over = 0;
            } else if (e.key == 1)
                undo();
            else if (e.key == 2)
                finish();
            else
                break;
        } else if (e.kind == EV_KEY)
            for (char *p = e.text; *p; p++) {   // (several, when they were typed fast)
                int c = *p | 32;
                if (p[0] == 27 && p[1] == '[')  // (a cursor key: it moves the pointer)
                    p += p[2] ? 2 : 1;
                else if (c == ' ')
                    deal();
                else if (c == 'u' || *p == 26)
                    undo();
                else if (c == 'f')
                    finish();
                else if (c == 'n') {
                    play_new();
                    over = 0;
                } else if (*p == 27) {
                    choose(-1, 0);
                    pix_show();
                }
            }
        if (!won())
            over = 0;
    }
    if (!px_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
