// chess.cpp - Chess on the desktop: against the program, or two players (plan item 206)
//
//      deskchess
//
//      on the PC:   tools/lcc.py sdk/desk/chess.cpp -o DESKCHES -I build/desk --pages 41
//
// A man is moved by dragging it, or with a click on it and one where it goes (the places it may go to
// have a mark), or by its squares typed: e2e4. The rules are chess.h's, all of them: castling, taking in
// passing, a pawn that becomes what one likes; mate, stalemate, a position for the third time, fifty
// moves, and what nobody can win any more end the game. Level: how long the program thinks; it thinks
// while the desktop goes on, and Now makes it move at once. The game is kept in ~/.chess when the window
// closes, and is there the next time. The board is drawn in pixels (pix.h) in all three modes.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#define DESK_SIZE
#define DESK_DRAW
#define DESK_SELECT
#include <desk.h>
#include <deskdraw.h>
#include <gfx.h>
#define U_BUF 256
#include "util.h"
#define PX_TILES 9
#define PX_MEN
#include "pix.h"
#include "chess.h"
#include "men.h"

enum { GAME = 220, LINES = 13, WIDE = 16 };
int g_h[GAME];                          // the moves of the game: from | to << 7 (without the 0x88 bits' gaps: pack)
int g_n;                                // so many
unsigned g_sum[GAME + 1];               // the position after each (ch_sum)
int g_me;                               // the user's side: 0 white, 8 black, 16: two players
int g_level;                            // 0 to 4
int g_flip;                             // black is below
int g_names = -1;                       // the names of files and ranks are drawn: as g_flip was
int g_over;                             // the game has ended: OV_...
enum { OV_NO, OV_MATE, OV_STALE, OV_THREE, OV_FIFTY, OV_BARE, OV_GIVEN, OV_AGREED, OV_LATE, OV_LONG };
#ifdef NETCHESS                         // (netchess.cpp takes this file in: the board without the player)
const char *g_ends[10] = {"", "Checkmate", "Stalemate", "Draw: 3 times", "Draw: 50 moves", "Draw", "Resigned", "Draw agreed",
                          "A month's pause", "Draw: too long"};
void tell(const char *why);
#else
const char *g_ends[7] = {"", "Checkmate", "Stalemate", "Draw: 3 times", "Draw: 50 moves", "Draw", "Resigned"};
#endif
const char *g_levels[5] = {"at once", "2 moves", "5 seconds", "20 seconds", "1 minute"};
const int g_secs[5] = {0, 0, 5, 20, 60};
int g_sel = NOSQ;                       // the man that is chosen
int g_from = NOSQ, g_to = NOSQ;         // the last move
Move g_leg[64];                         // where the chosen man may go
int g_nleg;
char g_typed[6];

int g_win, g_grid, g_st, g_lv, g_b[4];
int g_thinks, g_now, g_drop, g_quit;    // it thinks; Now was pressed; what it thinks about is over
struct DeskEvent g_pend;                // what came meanwhile and waits
long g_until;                           // when it has thought long enough (jiffies)
int sq_w;                               // a square is so many pixels across

enum { T_LIGHT, T_DARK, T_BLACK, T_WHITE, T_CHOSEN, T_LAST, T_MARK, T_PAPER, T_INK };
const char g_inks[12] = {GFX_BRIGHT_WHITE, GFX_YELLOW, GFX_GREEN, GFX_SKY_BLUE, GFX_BRIGHT_YELLOW, GFX_WHITE,
                         GFX_BLACK, GFX_BLACK, GFX_BLACK, GFX_BLACK, GFX_BLACK, GFX_BLACK};

void say(const char *s)
{
    char t[20];
    int n = strlen(s);
    if (n > 16)
        n = 16;
    memcpy(t, s, n);
    while (n < 16)
        t[n++] = ' ';
    t[n] = 0;
    ctl_text(g_win, g_st, t);
}

// ---- the board -----------------------------------------------------------------------------------
void setup()                            // the tiles and the measures of the mode
{
    sq_w = px_mode == 0 ? 10 : px_mode == 1 ? 20 : 40;
    char *nib = (char *)px_b + PX_NIB;  // (four pixels of a man, as the bits of a byte of the mode: b_man)
    for (int k = 0; k < 16; k++)
        nib[k] = px_mode == 1 ? k << 4 | k
                 : px_mode == 0 ? (k & 12 ? 0xAA : 0) | (k & 3 ? 0x55 : 0)
                 : (k & 8 ? 0xC0 : 0) | (k & 4 ? 0x30 : 0) | (k & 2 ? 0x0C : 0) | (k & 1 ? 3 : 0);
    if (px_mode == 0) {
        pix_ink(T_LIGHT, 5);
        pix_ink(T_DARK, 6);
        pix_ink(T_WHITE, 4);
        pix_ink(T_CHOSEN, 7);
        pix_ink(T_LAST, 8);
        pix_ink(T_MARK, 8);
    } else if (px_mode == 1) {
        pix_ink(T_LIGHT, 0);
        pix_ink(T_DARK, 2);
        pix_ink(T_WHITE, 0);
        pix_ink(T_CHOSEN, 3);
        pix_ink(T_LAST, 3);
        pix_ink(T_MARK, 3);
    } else {
        pix_ink(T_LIGHT, 0);
        pix_mix(T_DARK, 1, 0, px_quarter);
        pix_ink(T_WHITE, 0);
        pix_mix(T_CHOSEN, 1, 0, px_half);
        pix_ink(T_LAST, 1);
        pix_ink(T_MARK, 1);
    }
    pix_ink(T_BLACK, 1);
    pix_ink(T_PAPER, 0);
    pix_ink(T_INK, 1);
}

int left(int sq)                        // the pixel where a square begins
{
    int f = sq & 7;
    return 8 + (g_flip ? 7 - f : f) * sq_w;
}

int top(int sq)
{
    int r = sq >> 4;
    return (g_flip ? r : 7 - r) * 20;
}

// A square with what is on it: a man is 16 of its 20 pixels, from the third on (paint.asm's b_man: put
// together in C, a byte of five by twenty lines at a time, a man took 29 ms, now 8)
void square(int sq)
{
    int x = left(sq), y = top(sq), p = ch_b[sq];
    pix_rect(x, y, x + sq_w - 1, y + 19, sq == g_sel ? T_CHOSEN : ((sq >> 4) + sq) & 1 ? T_LIGHT : T_DARK);
    if (p) {
        int k = ((p & 7) - 1) * 16, at = y + 2 | 16 << 8, c = x >> (px_mode == 0 ? 1 : px_mode + 1);
        desk_call(px_b + PX_MAN, (int)px_st, at, c, (int)(men_s + k), px_tile[T_BLACK][0]);
        desk_call(px_b + PX_MAN, (int)px_st, at, c, (int)((p & 8 ? men_x : men_f) + k), px_tile[T_WHITE][0]);
    }
    if (sq == g_from || sq == g_to)
        pix_frame(x, y, x + sq_w - 1, y + 19, T_LAST);
    for (int k = 0; k < g_nleg; k++)
        if (g_leg[k].to == sq) {        // it may go there
            int w = sq_w >> 3;
            pix_rect(x + (sq_w >> 1) - w, y + 8, x + (sq_w >> 1) + w - 1, y + 11, T_MARK);
            break;
        }
}

void board()                            // all of it, with the names of its files and ranks
{
    int sx = px_mode == 2 ? 2 : 1;
    char t[2];
    t[1] = 0;
    int names = g_names != g_flip;      // (as they are, when the board alone is another)
    g_names = g_flip;
    if (names) {
        pix_rect(0, 0, 7, px_h - 1, T_PAPER);
        pix_rect(8, 160, px_w - 1, px_h - 1, T_PAPER);
    }
    for (int k = 0; k < 8 && names; k++) {
        t[0] = '1' + (g_flip ? k : 7 - k);
        pix_text(0, k * 20 + 6, t, 1, T_INK);
        t[0] = 'a' + (g_flip ? 7 - k : k);
        pix_text(8 + k * sq_w + (sq_w - 8 * sx) / 2, 160, t, sx, T_INK);
    }
    for (int s = 0; s < 120; s++)
        if (!(s & OFF))
            square(s);
    pix_show();
}

// ---- the game ------------------------------------------------------------------------------------
int pack(const Move *m)                 // a move in 15 bits: the squares without their holes, the kind
{
    return (m->from >> 1 & 0x38 | m->from & 7) | (m->to >> 1 & 0x38 | m->to & 7) << 6 | m->kind << 12;
}

void unpack(int v, Move *m)
{
    m->from = (v & 0x38) << 1 | v & 7;
    v >>= 6;
    m->to = (v & 0x38) << 1 | v & 7;
    m->kind = v >> 6 & 7;
    m->score = 0;
}

int ch_sums(unsigned s)                 // the player asks: has the position been there twice?
{
    int n = 0;
    for (int k = g_n - ch_fifty; k <= g_n; k++)
        if (k >= 0 && g_sum[k] == s)
            n++;
    return n > 1;
}

const char g_let[8] = " PNBRQK";

// The move as it is written: Nf3, exd5, Rad1, e8Q, O-O, with + or # (before it is made)
void name(const Move *m, char *t)
{
    int p = ch_b[m->from] & 7, n;
    if (m->kind == M_CASTLE)
        strcpy(t, m->to > m->from ? "O-O" : "O-O-O");
    else {
        if (p != PAWN)
            *t++ = g_let[p];
        else if ((m->from ^ m->to) & 7)
            *t++ = 'a' + (m->from & 7);
        if (p != PAWN && p != KING) {   // another of its kind that may go there, too?
            int file = 0, rank = 0, any = 0;
            n = ch_legal();
            for (int k = 0; k < n; k++)
                if (ch_m[k].to == m->to && ch_m[k].from != m->from && (ch_b[ch_m[k].from] & 7) == p) {
                    any = 1;
                    file |= !((ch_m[k].from ^ m->from) & 7);
                    rank |= !((ch_m[k].from ^ m->from) & 0x70);
                }
            if (any && (!file || rank))
                *t++ = 'a' + (m->from & 7);
            if (file)
                *t++ = '1' + (m->from >> 4);
        }
        if (ch_b[m->to] || m->kind == M_EP)
            *t++ = 'x';
        *t++ = 'a' + (m->to & 7);
        *t++ = '1' + (m->to >> 4);
        if (m->kind >= M_PROMO)
            *t++ = g_let[m->kind - M_PROMO + KNIGHT];
        *t = 0;
    }
    ch_root();
    if (ch_make(m)) {
        int c = ch_check();
        n = c ? ch_legal() : 1;         // (its list is the first one again: nothing of it is kept)
        ch_root();
        ch_up++;                        // (one move is done: to undo)
        ch_ply = 1;
        ch_back(m);
        if (c)
            strcat(t, n ? "+" : "#");
    }
}

char g_txt[LINES][WIDE + 1];            // the list of the moves, its last lines
int g_first;                            // the number of the first line's move, less 1

void lines()                            // on to the screen
{
    for (int r = 0; r < LINES; r++)
        grid_put(g_win, g_grid, r, 0, g_txt[r]);
}

void note(const char *t, int ply)       // a move more: its name, and which one it is
{
    int r = (ply >> 1) - g_first;
    if (r >= LINES) {
        memmove(g_txt[0], g_txt[1], (LINES - 1) * (WIDE + 1));
        g_first++;
        r--;
        memset(g_txt[r], ' ', WIDE);
    }
    char *l = g_txt[r];
    int n = (ply >> 1) + 1, k = strlen(t);
    if (!(ply & 1)) {
        l[1] = '0' + n % 10;
        if (n > 9)
            l[0] = '0' + n / 10 % 10;
    }
    memcpy(l + (ply & 1 ? 10 : 3), t, k > 6 ? 6 : k);
}

void blank()
{
    for (int r = 0; r < LINES; r++) {
        memset(g_txt[r], ' ', WIDE);
        g_txt[r][WIDE] = 0;
    }
    g_first = 0;
}

int ended()                             // does the game end here? g_over
{
    int n = ch_legal(), same = 0;
    g_over = OV_NO;
    if (!n)
        g_over = ch_check() ? OV_MATE : OV_STALE;
    else if (ch_bare())
        g_over = OV_BARE;
    else if (ch_fifty >= 100)
        g_over = OV_FIFTY;
    else {
        for (int k = 0; k <= g_n; k++)
            same += g_sum[k] == g_sum[g_n];
        if (same > 2)
            g_over = OV_THREE;
    }
    return g_over;
}

#ifdef NETCHESS
int g_id;                               // the game (0: none)
char g_vs[18];                          // who the other is
char g_offer, g_draw;                   // nobody has come yet; a draw is offered: 'm' by me, 'y' by the other
int g_unsent;                           // my last move is not there yet

void strncpy_(char *to, const char *s, int size)
{
    int n = strlen(s);
    if (n > size - 1)
        n = size - 1;
    memcpy(to, s, n);
    to[n] = 0;
}

void state()                            // whose turn it is, or how it ended; who the other is
{
    char t[24];
    int mine = g_me == ch_side;
    if (!g_id) {
        say("No game");
        strcpy(t, "Game, Games...");
    } else {
        say(g_offer ? "Nobody yet" : g_over ? g_ends[g_over] : g_unsent ? "Not sent yet" : g_draw == 'y' ? "A draw? (Play)"
            : mine ? ch_check() ? "Check! You move" : "Your move" : g_draw == 'm' ? "Draw offered" : "The other moves");
        strcpy(t, g_over ? "" : "vs ");
        if (g_over == OV_MATE || g_over == OV_LATE)
            strcpy(t, mine ? "You lose" : "You win");
        else if (g_over == OV_GIVEN)
            strcpy(t, g_draw == 'm' ? "You lose" : "You win");
        else if (g_over)
            strcpy(t, "Nobody wins");
        else
            strncpy_(t + 3, g_vs, 14);
    }
    while (strlen(t) < 16)
        strcat(t, " ");
    ctl_text(g_win, g_lv, t);
}
#else
void state()                            // who is to move, or how it ended
{
    if (g_over) {
        char t[20];
        strcpy(t, g_ends[g_over]);
        say(t);
        strcpy(t, g_over == OV_MATE || g_over == OV_GIVEN ? ch_side ? "White wins" : "Black wins" : "Nobody wins");
        while (strlen(t) < 16)
            strcat(t, " ");
        ctl_text(g_win, g_lv, t);
        return;
    }
    say(ch_check() ? ch_side ? "Black: check!" : "White: check!" : ch_side ? "Black to move" : "White to move");
    char t[24];
    if (g_me == 16)
        strcpy(t, "Two players     ");
    else {
        strcpy(t, "Level: ");
        strcat(t, g_level < 2 ? g_level ? "2 moves" : "at once" : g_level == 2 ? "5 sec." : g_level == 3 ? "20 sec." : "1 min.");
        while (strlen(t) < 16)
            strcat(t, " ");
    }
    ctl_text(g_win, g_lv, t);
}

#endif

void do_move(const Move *m)             // in the game: made, written down (nothing is drawn)
{
    char t[12];
    name(m, t);
    note(t, g_n);
    ch_root();
    g_h[g_n++] = pack(m);
    ch_make(m);
    ch_root();
    ch_count();                         // (the kings' places in the endgame)
    g_sum[g_n] = ch_sum();
    g_from = m->from;
    g_to = m->to;
}

void play(const Move *m)                // a move on the board, and what changed on the screen
{
    int a = g_from, b = g_to, from = m->from, to = m->to, kind = m->kind, s = g_sel;
    Move c;
    c.from = from;
    c.to = to;
    c.kind = kind;
    c.score = 0;
    int n = g_nleg;
    char was[64];
    for (int k = 0; k < n; k++)
        was[k] = g_leg[k].to;
    g_sel = NOSQ;
    g_nleg = 0;
    do_move(&c);
    for (int k = 0; k < n; k++)
        if (was[k] != to && (!k || was[k] != was[k - 1]))
            square(was[k]);
    if (a != NOSQ) {
        square(a);
        square(b);
    }
    if (s != NOSQ && s != from)
        square(s);
    square(from);
    square(to);
    if (kind == M_CASTLE) {
        square(to > from ? to + 1 : to - 2);
        square(to > from ? to - 1 : to + 1);
    } else if (kind == M_EP)
        square(from & 0x70 | to & 7);
    pix_show();
    lines();
    ended();
    state();
}

void again(int n)                       // the game from its beginning, up to move n
{
    Move m;
    g_n = 0;
    g_sel = g_from = g_to = NOSQ;
    g_nleg = g_typed[0] = 0;
    blank();
    ch_new();
    g_sum[0] = ch_sum();
    for (int k = 0; k < n; k++) {
        unpack(g_h[k], &m);
        do_move(&m);
    }
    ended();
}

void show_all()
{
    board();
    lines();
    state();
}

// ---- the user's moves ------------------------------------------------------------------------------
void choose(int sq)                     // the man on sq (or none), and where it may go
{
    int old = g_sel, n = g_nleg;
    char was[64];
    for (int k = 0; k < n; k++)
        was[k] = g_leg[k].to;
    g_sel = sq;
    g_nleg = 0;
    if (sq != NOSQ) {
        int k = ch_legal();
        for (int i = 0; i < k; i++)
            if (ch_m[i].from == sq && g_nleg < 64)
                memcpy((char *)&g_leg[g_nleg++], (char *)&ch_m[i], sizeof(Move));
    }
    for (int k = 0; k < n; k++)
        if (!k || was[k] != was[k - 1])
            square(was[k]);
    if (old != NOSQ)
        square(old);
    if (sq != NOSQ) {
        square(sq);
        for (int k = 0; k < g_nleg; k++)
            if (!k || g_leg[k].to != g_leg[k - 1].to)
                square(g_leg[k].to);
    }
    pix_show();
}

int becomes()                           // what a pawn becomes: M_PROMO + 0 to 3
{
    const char *t[4] = {"Knight", "Bishop", "Rook", "Queen"};
    int b[4], w = win_new("The pawn becomes", 26, 60, 38, 26), r = 3;
    struct DeskEvent e;
    if (w < 0)
        return M_PROMO + 3;
    for (int k = 0; k < 4; k++)
        b[k] = ctl_button(w, 1 + (3 - k) * 9, 6, 8, t[k]);
    win_show(w);
    while (pix_event(&e, -1) > 0 && !px_quit)
        if (e.win == w && e.kind == EV_CLICK) {
            for (int k = 0; k < 4; k++)
                if (e.ctl == b[k])
                    r = k;
            break;
        } else if (e.win == w && e.kind == EV_CLOSE)
            break;
    if (!px_quit)
        win_close(w);
    return M_PROMO + r;
}

int to_there(int sq)                    // the chosen man goes to sq, if it may: 1
{
    for (int k = 0; k < g_nleg; k++)
        if (g_leg[k].to == sq) {
            Move m;
            memcpy((char *)&m, (char *)&g_leg[k], sizeof(Move));
            if (m.kind >= M_PROMO)
                m.kind = becomes();
            if (!px_quit)
                play(&m);
            return 1;
        }
    return 0;
}

int mine()                              // is it the user's turn?
{
#ifdef NETCHESS
    if (!g_id || g_offer || g_unsent)
        return 0;
#endif
    return !g_over && !g_thinks && (g_me == 16 || g_me == ch_side);
}

int under(const struct DeskEvent *e)    // the square under the pointer, NOSQ
{
    int x = pix_x(e) - 8, y = e->key;
    if (x < 0 || x >= 8 * sq_w || y >= 160)
        return NOSQ;
    x = x / sq_w;
    y = y / 20;
    return (g_flip ? y : 7 - y) * 16 + (g_flip ? 7 - x : x);
}

void typed(int c)                       // the squares of a move: e2e4
{
    int n = strlen(g_typed);
    c |= 32;
    if (c == 127 || c == 40) {          // (DEL)
        if (n)
            g_typed[n - 1] = 0;
    } else if (n & 1 ? c >= '1' && c <= '8' : c >= 'a' && c <= 'h') {
        g_typed[n] = c;
        g_typed[n + 1] = 0;
        if (n == 1)
            choose(ch_b[(g_typed[1] - '1') * 16 + g_typed[0] - 'a'] ? (g_typed[1] - '1') * 16 + g_typed[0] - 'a' : NOSQ);
        else if (n == 3) {
            int to = (g_typed[3] - '1') * 16 + g_typed[2] - 'a';
            g_typed[0] = 0;
            if (!to_there(to)) {
                choose(NOSQ);
                say("Not a move");
            }
            return;
        }
    }
    say(g_typed[0] ? g_typed : ch_side ? "Black to move" : "White to move");
}

#ifndef NETCHESS
// ---- the program's ---------------------------------------------------------------------------------
int square_of(int c)                    // of a character of the book (tools/mkmen.py)
{
    int k = c >= 'a' ? c - 'a' + 26 : c >= 'A' ? c - 'A' : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : 63;
    return (k & 0x38) << 1 | k & 7;
}

int from_book(Move *m)                  // the next move of a line that the game has followed so far
{
    int fit[BOOK], n = 0;
    for (int b = 0; b < BOOK; b++) {
        const char *p = book[b];
        int k = 0;
        for (; k < g_n && p[0]; k++, p += 2) {
            Move h;
            unpack(g_h[k], &h);
            if (square_of(p[0]) != h.from || square_of(p[1]) != h.to)
                break;
        }
        if (k == g_n && p[0])
            fit[n++] = b;
    }
    if (!n)
        return 0;
    const char *p = book[fit[(unsigned)rand() % n]] + g_n * 2;
    int from = square_of(p[0]), to = square_of(p[1]);
    n = ch_legal();
    for (int k = 0; k < n; k++)
        if (ch_m[k].from == from && ch_m[k].to == to) {
            memcpy((char *)m, (char *)&ch_m[k], sizeof(Move));
            return 1;
        }
    return 0;
}

int ch_ask()                            // while it thinks: has the user something to say? is it time?
{
    struct DeskEvent e;
    int got = pix_event(&e, 0);
    if (got < 0) {
        g_drop = 1;
        return 1;
    }
    if (px_new >= 0)
        return 1;
    if (got > 0 && e.win == g_win) {
        if (e.kind == EV_CLICK && e.ctl == g_b[0])
            return 1;                   // (Now)
        if (e.kind == EV_CLOSE || e.kind == EV_MENU || e.kind == EV_CLICK) {
            memcpy((char *)&g_pend, (char *)&e, sizeof e);
            g_drop = 1;
            return 1;
        }
    }
    return g_until && jiffies() - g_until >= 0;
}

void think(int hint)                    // the program moves; hint: it says what it would do
{
    Move m;
    if (g_over || g_n >= GAME - 1)
        return;
    g_thinks = 1;
    g_drop = 0;
    say(hint ? "A moment..." : "It thinks...");
    if (!from_book(&m)) {
        int l = hint && g_level < 1 ? 1 : g_level;
        ch_dice = rand();
        g_until = g_secs[l] ? jiffies() + g_secs[l] * 50 : 0;
        ch_think(l == 0 ? 1 : l == 1 ? 2 : 12);
        memcpy((char *)&m, (char *)&ch_best, sizeof(Move));
    }
    g_thinks = 0;
    ch_root();
    if (g_drop || px_new >= 0)          // (another mode in the middle of it: it begins again)
        return;
    if (hint) {
        char t[12];
        name(&m, t);
        ch_root();
        state();
        say(t);
        choose(m.from);
        return;
    }
    play(&m);
}

// ---- what is kept ----------------------------------------------------------------------------------
void path(char *p)
{
    u_home(p);
    if (strcmp(p, "/"))
        strcat(p, "/");
    strcat(p, ".chess");
}

void keep()                             // the game as it is, in the home directory
{
    char p[64];
    int head[4], fd;
    path(p);
    fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return;
    head[0] = 0x4843;                   // "CH"
    head[1] = g_me | g_level << 8;
    head[2] = g_over == OV_GIVEN ? 0 : g_n;
    head[3] = g_flip;
    write(fd, head, 8);
    write(fd, g_h, head[2] * 2);
    close(fd);
}

void kept()
{
    char p[64];
    int head[4], fd;
    path(p);
    head[0] = 0;
    fd = open(p, O_RDONLY, 0);
    int n = 0;
    if (fd >= 0 && read(fd, head, 8) == 8 && head[0] == 0x4843 && head[2] >= 0 && head[2] < GAME
        && read(fd, g_h, head[2] * 2) == head[2] * 2) {
        g_me = head[1] & 255;
        g_level = head[1] >> 8;
        n = head[2];
        g_flip = head[3];
    }
    if (fd >= 0)
        close(fd);
    again(n);
    if (g_over)
        again(0);
}

#endif

// ---- the window ------------------------------------------------------------------------------------
int make(int mode)                      // the picture and what lies beside it, for this mode: 0, or -1
{
    int c = mode == 0 ? 22 : mode == 1 ? 42 : 41, x = mode == 0 ? 23 : c + 2;
    if (pix_open(g_win, mode, c, 168, g_inks) < 0)
        return -1;
    canvas_view(g_win, px_ctl, 1, 1, 0, 0, c, 168);
    g_names = -1;
    setup();
    ctl_place(g_win, g_st, x, 2, 0, 0);
    ctl_place(g_win, g_lv, x, 11, 0, 0);
    ctl_place(g_win, g_grid, x, 22, WIDE, LINES);
#ifdef NETCHESS
    ctl_place(g_win, g_b[0], x, 117, 7, 0);
    ctl_place(g_win, g_b[1], x + 8, 117, 6, 0);
#else
    ctl_place(g_win, g_b[0], x, 117, 5, 0);
    ctl_place(g_win, g_b[1], x + 6, 117, 6, 0);
    ctl_place(g_win, g_b[2], x, 131, 6, 0);
    ctl_place(g_win, g_b[3], x + 7, 131, 6, 0);
#endif
    show_all();
    return 0;
}

#ifndef NETCHESS
int menu(int m, int k)                  // 1: the program ends
{
    if (m == 1) {
        g_level = k;
        state();
        return 0;
    }
    if (k < 3) {                        // a new game: white, black, two players
        g_me = k == 2 ? 16 : k * 8;
        g_flip = k == 1;
        again(0);
        show_all();
    } else if (k == 3) {
        if (!g_over && g_n) {
            g_over = OV_GIVEN;
            state();
        }
    } else
        return 1;
    return 0;
}

int main(int argc, char **argv)
{
    if (desk_join(2) < 0) {
        printf("deskchess: no desktop runs (startx)\n");
        return 1;
    }
    srand((unsigned)jiffies() + getpid());
    if (argc > 1)                       // (a number: the same game again, for a test)
        srand(atoi(argv[1]));
    ch_open();
    g_level = 2;
    kept();
    int mode = pix_mode();
    g_win = win_new("Chess", mode == 0 ? 0 : 8, 0, 60, 170);    // (40 columns of it on a desktop in Mode 0)
    if (g_win < 0)
        return 1;
    win_adapt(g_win);
    win_menu(g_win, "Game|New: I am white|New: I am black|Two players|Resign|Quit");
    win_menu(g_win, "Level|At once|2 moves ahead|5 seconds|20 seconds|1 minute");
    win_select(g_win);
    g_st = ctl_label(g_win, 43, 2, "");
    g_lv = ctl_label(g_win, 43, 11, "");
    g_grid = ctl_grid(g_win, 43, 22, WIDE, LINES);
    g_b[0] = ctl_button(g_win, 43, 117, 5, "Now");
    g_b[1] = ctl_button(g_win, 49, 117, 6, "Hint");
    g_b[2] = ctl_button(g_win, 43, 131, 6, "Undo");
    g_b[3] = ctl_button(g_win, 50, 131, 6, "Turn");
    if (make(mode) < 0) {
        printf("deskchess: no memory for the board\n");
        return 1;
    }
    win_show(g_win);
    struct DeskEvent e;
    int down = NOSQ, wait = 0;
    g_pend.kind = EV_NONE;
    while (!px_quit) {
        if (px_new >= 0) {              // the desktop is in another mode: the board anew
            int m = px_new;
            px_new = -1;
            if (make(m) < 0)
                break;
            continue;
        }
        if (g_pend.kind != EV_NONE) {
            memcpy((char *)&e, (char *)&g_pend, sizeof e);
            g_pend.kind = EV_NONE;
        } else {
            if (!g_over && g_me != 16 && g_me != ch_side && !wait) {
                think(0);
                if (g_drop && g_pend.kind == EV_CLICK)  // (it was stopped for Undo or Turn: it goes on after them)
                    ;
                continue;
            }
            if (pix_event(&e, -1) < 0)
                break;
        }
        if (e.win != g_win)
            continue;
        if (e.kind == EV_CLOSE)
            break;
        if (e.kind == EV_MENU) {
            wait = 0;
            if (menu(e.ctl, e.key))
                break;
        } else if (e.kind == EV_CLICK) {
            if (e.ctl == g_b[0])        // Now: the program moves, for the user as well
                think(0);
            else if (e.ctl == g_b[1] && mine())
                think(1);
            else if (e.ctl == g_b[2] && g_n) {  // the user's last move and the answer to it
                int n = g_n - 1;
                if (g_me != 16 && n && (n & 1 ? 8 : 0) != g_me)
                    n--;
                wait = 0;
                again(n);
                show_all();
            } else if (e.ctl == g_b[3]) {
                g_flip = !g_flip;
                board();
            }
        } else if (e.kind == EV_GRID && e.ctl == px_ctl && mine()) {
            int sq = under(&e);
            down = NOSQ;
            if (sq == NOSQ)
                choose(NOSQ);
            else if (g_sel != NOSQ && to_there(sq))
                ;
            else if (ch_b[sq] && (ch_b[sq] & 8) == ch_side) {
                choose(sq == g_sel ? NOSQ : sq);
                down = g_sel;
            } else if (g_sel != NOSQ)
                choose(NOSQ);
        } else if (e.kind == EV_UP && e.ctl == px_ctl) {
            int sq = under(&e);         // (taken along with the button held)
            if (down != NOSQ && sq != down && sq != NOSQ && mine() && !to_there(sq))
                choose(NOSQ);
            down = NOSQ;
        } else if (e.kind == EV_KEY && mine())
            for (char *p = e.text; *p; p++)
                if (*p == 27) {
                    if (p[1] == '[' && p[2])
                        p += 2;
                    else {
                        g_typed[0] = 0;
                        choose(NOSQ);
                    }
                } else
                    typed(*p);
    }
    keep();
    if (!px_quit)
        win_close(g_win);
    desk_close();
    return 0;
}
#endif
