// chess.h - the rules of chess, and a player (chess.cpp, tests/chess; plan item 206)
//
// The board is 16 x 8 bytes, of which the left half is the board: a square is a rank * 16 + a file, a1 is 0,
// h8 0x77, and a step over the edge shows in the bits 0x88. A piece is 1 to 6 (pawn to king), + 8 for black.
//
// ch_new and ch_set give a position; ch_gen lists the moves of the side to move (which may leave its king
// in check: ch_make says so), ch_make and ch_back do and undo. ch_think looks for a move: alpha-beta, a
// ply deeper each time, captures to their end, until the time is over; ch_ask, the program's own,
// is called on the way and may end it.
//
// On the CPC ch_hit, ch_gen, ch_make, ch_back and ch_quiet are chess.asm's, and so are the board and
// what belongs to it; ch_open puts that in its place first of all. Here they are in C++ as well: the PC
// has them, and tests/chess.py has both play the same moves.
#ifndef DESK_CHESS_H
#define DESK_CHESS_H
#include <string.h>

enum { PAWN = 1, KNIGHT, BISHOP, ROOK, QUEEN, KING, BLACK = 8, OFF = 0x88, NOSQ = 0x80 };
enum { M_DOUBLE = 1, M_EP, M_CASTLE, M_PROMO };         // a move's kind; M_PROMO + 0 to 3: to knight, bishop, rook, queen
#ifdef NETCHESS                         // (netchess.cpp: the rules alone, no player)
enum { CH_MOVES = 240, CH_PLY = 3, CH_MATE = 10000 };
#else
enum { CH_MOVES = 400, CH_PLY = 24, CH_MATE = 10000 };
#endif

struct Move {
    unsigned char from, to, kind, score;
};
struct Back {                           // what a move cannot give back
    unsigned char took, cr, ep, fifty;
    int score, men;
};

#ifdef __LINCPC__
#include "chessb.h"                     // (tools/mkblob.py, of chess.asm; -I build/desk)
int desk_call(int address, int a, int b, int c, int d, int e);
int ch_a;                               // where it is
#define ch_b ((unsigned char *)ch_a)
#define ch_side (*(unsigned char *)(ch_a + 786))
#define ch_cr (*(unsigned char *)(ch_a + 787))
#define ch_ep (*(unsigned char *)(ch_a + 788))
#define ch_fifty (*(unsigned char *)(ch_a + 789))
#define ch_ply (*(unsigned char *)(ch_a + 790))
#define ch_end (*(unsigned char *)(ch_a + 791))
#define ch_k ((unsigned char *)(ch_a + 792))
#define ch_score (*(int *)(ch_a + 802))
#define ch_men (*(int *)(ch_a + 804))
#define ch_mp (*(Move **)(ch_a + 806))
#define ch_lim (*(Move **)(ch_a + 808))
#define ch_up (*(Back **)(ch_a + 810))
#define ch_nodes (*(long *)(ch_a + 812))
Move ch_m[CH_MOVES];                    // the moves, ply after ply
Back ch_u[CH_PLY];                      // what each cannot give back

void ch_open()
{
    char *p = (char *)((int)chess_code + 255 & 0xFF00), *h = p - 1;
    if (p != (char *)chess_code)
        memmove(p, (char *)chess_code, chess_size);
    for (int i = 0; i < chess_nrel; i++) {
        int k = chess_gap[i];
        h += k ? k : 255;
        if (k)
            *(unsigned *)h += (unsigned)p;
    }
    ch_a = (int)p;
}

int ch_hit(int sq, int by) { return desk_call(ch_a + 768, sq, by, 0, 0, 0); }
void ch_gen(int caps) { desk_call(ch_a + 771, caps, 0, 0, 0, 0); }
int ch_make(const Move *m) { return desk_call(ch_a + 774, (int)m, 0, 0, 0, 0); }
void ch_back(const Move *m) { desk_call(ch_a + 777, (int)m, 0, 0, 0, 0); }
Move *ch_pick(Move *m) { return (Move *)desk_call(ch_a + 780, (int)m, 0, 0, 0, 0); }
int ch_quiet(int alpha, int beta) { return desk_call(ch_a + 783, alpha, beta, 0, 0, 0); }
#else
unsigned char ch_b[128];                // the board
int ch_side;                            // to move: 0 white, 8 black
int ch_cr;                              // may still castle: 1 K, 2 Q, 4 k, 8 q
int ch_ep;                              // the square a pawn passed over just now, or NOSQ
int ch_fifty;                           // moves since the last capture or pawn's move
unsigned char ch_k[16];                 // [0] and [8]: where the kings are
int ch_score;                           // the pieces' worth and places, white's less black's
int ch_men;                             // what there is besides pawns and kings, both sides'
Move ch_m[CH_MOVES];                    // the moves, ply after ply
Move *ch_mp;                            // where the next ones go
Back ch_u[CH_PLY], *ch_up;
Move *ch_lim;
int ch_ply;
long ch_nodes;
void ch_open() {}
#endif

const int ch_worth[7] = {0, 100, 320, 330, 500, 900, 0};
#ifndef __LINCPC__                      // (its char has no sign; chess.asm has these)
const signed char ch_step[] = {         // pawns have none; each piece's steps, ended by 0
    0, 14, 18, 31, 33, -14, -18, -31, -33, 0, 15, 17, -15, -17, 0, 1, -1, 16, -16, 0, 1, -1, 16, -16, 15, 17, -15, -17, 0};
const unsigned char ch_steps[7] = {0, 0, 1, 10, 15, 20, 20};   // where they begin in it

// the worth of a place, for white, from a1 on (black's from a8 on); the king's twice: while there are
// pieces about, and in the endgame
const signed char ch_place[7 * 64] = {
    0, 0, 0, 0, 0, 0, 0, 0, 5, 8, 6, -14, -14, 10, 10, 5, 4, 0, -4, 4, 4, -10, -4, 4, 0, 0, 6, 22, 22, 2, 0, 0,
    5, 5, 10, 26, 26, 10, 5, 5, 12, 12, 22, 32, 32, 22, 12, 12, 50, 50, 50, 50, 50, 50, 50, 50, 0, 0, 0, 0, 0, 0, 0, 0,
    -50, -34, -28, -26, -26, -28, -34, -50, -36, -18, 0, 4, 4, 0, -18, -36, -28, 4, 12, 14, 14, 12, 4, -28, -26, 0, 14, 20, 20, 14, 0, -26,
    -26, 4, 16, 22, 22, 16, 4, -26, -28, 2, 14, 18, 18, 14, 2, -28, -38, -18, 0, 2, 2, 0, -18, -38, -50, -38, -28, -28, -28, -28, -38, -50,
    -18, -10, -12, -10, -10, -12, -10, -18, -8, 8, 2, 2, 2, 2, 8, -8, -8, 8, 10, 8, 8, 10, 8, -8, -8, 2, 12, 12, 12, 12, 2, -8,
    -8, 6, 6, 12, 12, 6, 6, -8, -8, 2, 6, 10, 10, 6, 2, -8, -10, 0, 0, 0, 0, 0, 0, -10, -18, -10, -10, -10, -10, -10, -10, -18,
    -2, 0, 4, 10, 10, 6, 0, -2, -6, 0, 0, 2, 2, 0, 0, -6, -6, 0, 0, 0, 0, 0, 0, -6, -6, 0, 0, 0, 0, 0, 0, -6,
    -6, 0, 0, 0, 0, 0, 0, -6, -4, 0, 0, 0, 0, 0, 0, -4, 8, 14, 14, 14, 14, 14, 14, 8, 2, 4, 4, 6, 6, 4, 4, 2,
    -18, -10, -8, 0, -4, -8, -10, -18, -10, 0, 4, 2, 2, 0, 0, -10, -10, 4, 4, 4, 4, 4, 0, -10, -2, 0, 4, 6, 6, 4, 0, -4,
    -4, 0, 4, 6, 6, 4, 0, -4, -8, 0, 6, 6, 6, 6, 0, -8, -8, 0, 2, 2, 2, 2, 0, -8, -16, -8, -8, -4, -4, -8, -8, -16,
    18, 28, 12, -6, 0, 6, 34, 20, 14, 12, -6, -16, -16, -8, 14, 16, -12, -20, -24, -30, -30, -24, -20, -12, -24, -32, -34, -44, -44, -34, -32, -24,
    -34, -42, -44, -54, -54, -44, -42, -34, -34, -44, -46, -56, -56, -46, -44, -34, -36, -46, -48, -58, -58, -48, -46, -36, -38, -48, -50, -60, -60, -50, -48, -38,
    -50, -34, -26, -22, -22, -26, -34, -50, -30, -16, -4, 0, 0, -4, -16, -30, -22, -4, 16, 24, 24, 16, -4, -22, -20, -2, 24, 34, 34, 24, -2, -20,
    -20, 0, 26, 36, 36, 26, 0, -20, -18, 6, 22, 28, 28, 22, 6, -18, -26, -6, 4, 8, 8, 4, -6, -26, -48, -32, -22, -18, -18, -22, -32, -48};

int ch_at(int p, int sq)                // the worth of piece p on that square, as its own side sees it
{
    int k = (p & 7) - 1;
    if (p & 8)
        sq ^= 0x70;
    if (k == 5 && ch_men < 2600)
        k = 6;
    return ch_worth[p & 7] + ch_place[k * 64 + ((sq >> 1 & 0x38) | (sq & 7))];
}
#else
int ch_at(int p, int sq)
{
    int k = (p & 7) - 1;
    if (p & 8)
        sq ^= 0x70;
    if (k == 5 && ch_men < 2600)
        k = 6;
    return ch_worth[p & 7] + ch_b[256 + (k >> 2) * 256 + (k >> 1 & 1) * 128 + (k & 1) * 8 + sq] - 64;
}
#endif

void ch_root()                          // the position that is on the board now is the first one
{
    ch_ply = 0;
    ch_mp = ch_m;
    ch_lim = ch_m + CH_MOVES - 110;
    ch_up = ch_u;
}

void ch_clear()                         // an empty board
{
    for (int s = 0; s < 128; s++)
        if (!(s & OFF))
            ch_b[s] = 0;
}

void ch_count()                         // ch_score, ch_men, ch_k from the board
{
    int s, p;
    ch_men = ch_score = 0;
    ch_k[0] = ch_k[8] = NOSQ;
    for (s = 0; s < 128; s++)
        if (!(s & OFF) && (p = ch_b[s]) != 0) {
            if ((p & 7) == KING)
                ch_k[p & 8] = s;
            else if ((p & 7) > PAWN)
                ch_men += ch_worth[p & 7];
        }
#ifdef __LINCPC__
    ch_end = ch_men < 2600;
#endif
    for (s = 0; s < 128; s++)
        if (!(s & OFF) && (p = ch_b[s]) != 0)
            ch_score += p & 8 ? -ch_at(p, s) : ch_at(p, s);
}

const unsigned char ch_row[8] = {ROOK, KNIGHT, BISHOP, QUEEN, KING, BISHOP, KNIGHT, ROOK};

void ch_new()
{
    ch_clear();
    for (int f = 0; f < 8; f++) {
        ch_b[f] = ch_row[f];
        ch_b[16 + f] = PAWN;
        ch_b[96 + f] = PAWN | BLACK;
        ch_b[112 + f] = ch_row[f] | BLACK;
    }
    ch_side = ch_fifty = 0;
    ch_cr = 15;
    ch_ep = NOSQ;
    ch_root();
    ch_count();
}

#ifndef __LINCPC__
// ---- is a square attacked? ---------------------------------------------------------------------
int ch_hit(int sq, int by)              // by the side `by` (0 or 8)
{
    int s, p, d;
    const signed char *q;
    s = sq + (by ? 15 : -17);           // its pawns stand a rank before it, as they go
    if (!(s & OFF) && ch_b[s] == (PAWN | by))
        return 1;
    s = sq + (by ? 17 : -15);
    if (!(s & OFF) && ch_b[s] == (PAWN | by))
        return 1;
    for (q = ch_step + 1; (d = *q) != 0; q++) {
        s = sq + d;
        if (!(s & OFF) && ch_b[s] == (KNIGHT | by))
            return 1;
    }
    for (q = ch_step + 20; (d = *q) != 0; q++) {
        int line = d == 1 || d == -1 || d == 16 || d == -16 ? ROOK : BISHOP, n = 0;
        for (s = sq + d; !(s & OFF); s += d) {
            n++;
            p = ch_b[s];
            if (!p)
                continue;
            if ((p & 8) == by) {
                p &= 7;
                if (p == QUEEN || p == line || (p == KING && n == 1))
                    return 1;
            }
            break;
        }
    }
    return 0;
}

// ---- the moves ---------------------------------------------------------------------------------
void ch_add(int from, int to, int kind)
{
    if (ch_mp < ch_m + CH_MOVES) {
        ch_mp->from = from;
        ch_mp->to = to;
        ch_mp->kind = kind;
        // captures first, the best for the least, and a pawn that becomes a queen; then by what the
        // piece's place gains (1 to 111)
        int v = ch_b[to] & 7, a = ch_b[from] & 7;
        ch_mp->score = v ? 128 + v * 8 - a : kind == M_EP ? 135 : kind == M_PROMO + 3 ? 170
                       : 56 + ((ch_at(ch_b[from], to) - ch_at(ch_b[from], from)) >> 1);
        ch_mp++;
    }
}

void ch_pawn(int from, int to, int kind)
{
    int r = to >> 4;
    if (r == 0 || r == 7)
        for (int k = 3; k >= 0; k--)
            ch_add(from, to, M_PROMO + k);
    else
        ch_add(from, to, kind);
}

void ch_gen(int caps)                   // the moves of the side to move, from ch_mp on; caps: captures and queens only
{
    int side = ch_side, s, p, t, d;
    const signed char *q;
    for (s = 0; s < 120; s++) {
        if (s & OFF) {
            s += 7;
            continue;
        }
        p = ch_b[s];
        if (!p || (p & 8) != side)
            continue;
        p &= 7;
        if (p == PAWN) {
            d = side ? -16 : 16;
            t = s + d;
            if (!ch_b[t] && (!caps || (t >> 4) % 7 == 0)) {
                if (caps)
                    ch_add(s, t, M_PROMO + 3);
                else
                    ch_pawn(s, t, 0);
                if (!caps && s >> 4 == (side ? 6 : 1) && !ch_b[t + d])
                    ch_add(s, t + d, M_DOUBLE);
            }
            for (int e = -1; e < 2; e += 2) {
                int c = t + e;
                if (c & OFF)
                    continue;
                if (ch_b[c] && (ch_b[c] & 8) != side)
                    ch_pawn(s, c, 0);
                else if (c == ch_ep)
                    ch_add(s, c, M_EP);
            }
            continue;
        }
        for (q = ch_step + ch_steps[p]; (d = *q) != 0; q++)
            for (t = s + d; !(t & OFF); t += d) {
                if (ch_b[t]) {
                    if ((ch_b[t] & 8) != side)
                        ch_add(s, t, 0);
                    break;
                }
                if (!caps)
                    ch_add(s, t, 0);
                if (p == KNIGHT || p == KING)
                    break;
            }
        if (p == KING && !caps && ch_cr & (side ? 12 : 3)) {
            int o = 8 - side;
            if (ch_cr & (side ? 4 : 1) && !ch_b[s + 1] && !ch_b[s + 2] && !ch_hit(s, o) && !ch_hit(s + 1, o))
                ch_add(s, s + 2, M_CASTLE);
            if (ch_cr & (side ? 8 : 2) && !ch_b[s - 1] && !ch_b[s - 2] && !ch_b[s - 3] && !ch_hit(s, o) && !ch_hit(s - 1, o))
                ch_add(s, s - 2, M_CASTLE);
        }
    }
}

void ch_put(int p, int sq)              // a piece comes, or goes: the board is the caller's
{
    if (p & 8)
        ch_score -= ch_at(p, sq);
    else
        ch_score += ch_at(p, sq);
}

void ch_away(int p, int sq)
{
    if (p & 8)
        ch_score += ch_at(p, sq);
    else
        ch_score -= ch_at(p, sq);
}

int ch_gone(int s)                      // the rights to castle that go when something leaves or takes this square
{
    return s == 4 ? 3 : s == 0 ? 2 : s == 7 ? 1 : s == 0x74 ? 12 : s == 0x70 ? 8 : s == 0x77 ? 4 : 0;
}

void ch_back(const Move *m);

int ch_make(const Move *m)              // 1: done; 0: the king would be in check, all is as it was
{
    Back *u = &ch_u[ch_ply];
    int from = m->from, to = m->to, kind = m->kind, side = ch_side, p = ch_b[from], v = ch_b[to];
    u->cr = ch_cr;
    u->ep = ch_ep;
    u->fifty = ch_fifty;
    u->score = ch_score;
    u->men = ch_men;
    u->took = v;
    ch_ep = NOSQ;
    ch_fifty++;
    ch_away(p, from);
    if (v) {
        ch_away(v, to);
        if ((v & 7) > PAWN)
            ch_men -= ch_worth[v & 7];
        ch_fifty = 0;
    }
    ch_b[from] = 0;
    if ((p & 7) == PAWN) {
        ch_fifty = 0;
        if (kind == M_DOUBLE)
            ch_ep = (from + to) >> 1;
        else if (kind == M_EP) {
            int c = side ? to + 16 : to - 16;
            u->took = ch_b[c];
            ch_away(ch_b[c], c);
            ch_b[c] = 0;
        } else if (kind >= M_PROMO) {
            p = (kind - M_PROMO + KNIGHT) | side;
            ch_men += ch_worth[p & 7];
        }
    } else if ((p & 7) == KING) {
        ch_k[side] = to;
        if (kind == M_CASTLE) {
            int a = to > from ? to + 1 : to - 2, b = to > from ? to - 1 : to + 1;
            ch_away(ch_b[a], a);
            ch_b[b] = ch_b[a];
            ch_b[a] = 0;
            ch_put(ch_b[b], b);
        }
    }
    ch_b[to] = p;
    ch_put(p, to);
    if (ch_cr)
        ch_cr &= ~(ch_gone(from) | ch_gone(to));
    ch_ply++;
    ch_side = 8 - side;
    if (!ch_hit(ch_k[side], ch_side))
        return 1;
    ch_back(m);
    return 0;
}

void ch_back(const Move *m)             // the last move undone
{
    Back *u = &ch_u[--ch_ply];
    int from = m->from, to = m->to, kind = m->kind, side = 8 - ch_side, p = ch_b[to];
    ch_side = side;
    ch_cr = u->cr;
    ch_ep = u->ep;
    ch_fifty = u->fifty;
    ch_score = u->score;
    ch_men = u->men;
    if (kind >= M_PROMO)
        p = PAWN | side;
    ch_b[from] = p;
    ch_b[to] = u->took;
    if (kind == M_EP) {
        ch_b[to] = 0;
        ch_b[side ? to + 16 : to - 16] = u->took;
    } else if ((p & 7) == KING) {
        ch_k[side] = from;
        if (kind == M_CASTLE) {
            int a = to > from ? to + 1 : to - 2, b = to > from ? to - 1 : to + 1;
            ch_b[a] = ch_b[b];
            ch_b[b] = 0;
        }
    }
}

Move *ch_pick(Move *from)               // the best of the moves from here on: it comes first
{
    Move *b = from, *m, t;
    int v = from->score;
    for (m = from + 1; m < ch_mp; m++)
        if (m->score > v) {
            v = m->score;
            b = m;
        }
    t = *from;
    *from = *b;
    *b = t;
    return from;
}

int ch_quiet(int alpha, int beta)       // the captures to their end
{
    Move *m = ch_mp, *first = ch_mp;
    int v = ch_side ? -ch_score : ch_score, base = v;
    ch_nodes++;
    if (v >= beta || ch_ply >= CH_PLY - 2)
        return v;
    if (v > alpha)
        alpha = v;
    ch_gen(1);
    for (; m < ch_mp; m++) {
        ch_pick(m);
        // (what it wins would not reach alpha: nor would those after it)
        if (base + ch_worth[ch_b[m->to] & 7] + (m->kind ? 900 : 200) <= alpha)
            break;
        if (!ch_make(m))
            continue;
        v = -ch_quiet(-beta, -alpha);
        ch_back(m);
        if (v > alpha) {
            alpha = v;
            if (v >= beta)
                break;
        }
    }
    ch_mp = first;
    return alpha;
}
#endif

int ch_check()                          // is the side to move in check?
{
    return ch_hit(ch_k[ch_side], 8 - ch_side);
}

int ch_legal()                          // the moves of the side to move into ch_m, those that may be made: how many
{
    Move *k = ch_m, *m = ch_m;
    ch_root();
    ch_gen(0);
    for (; m < ch_mp; m++)
        if (ch_make(m)) {
            ch_back(m);
            k->from = m->from;
            k->to = m->to;
            k->kind = m->kind;
            k->score = m->score;
            k++;
        }
    ch_mp = ch_m;
    return k - ch_m;
}

int ch_bare()                           // nobody can win any more: no pawn, and a knight or a bishop at most
{
    if (ch_men > 330)
        return 0;
    for (int s = 0; s < 120; s++)
        if (!(s & OFF) && (ch_b[s] & 7) == PAWN)
            return 0;
    return 1;
}

unsigned ch_sum()                       // a number for the position (two that are alike have the same one)
{
    unsigned a = ch_side + ch_cr * 16 + ch_ep, b = 1;
    for (int s = 0; s < 120; s++) {
        if (s & OFF) {
            s += 7;
            continue;
        }
        a += ch_b[s] + 1;
        b = b * 31 + a;
    }
    return b;
}

#ifndef NETCHESS
// ---- the player ----------------------------------------------------------------------------------
int ch_ask();                           // the program's: called every few positions; 1: enough
int ch_stop, ch_depth;                  // ch_depth: the ply that is looked at now
Move ch_best;                           // the move found
int ch_value;                           // what it is worth, for the side that makes it
Move ch_kill[CH_PLY];                   // at each ply a quiet move that was good enough
int ch_look;                            // positions until ch_ask is called

int ch_search(int depth, int alpha, int beta)
{
    Move *m = ch_mp, *first = ch_mp, *kill = &ch_kill[ch_ply];
    int v, any = 0, check = ch_check();
    if (ch_fifty >= 100)
        return 0;
    if (check && ch_ply < 10)
        depth++;
    if (depth <= 0)
        return ch_quiet(alpha, beta);
    ch_nodes++;
    if (--ch_look <= 0) {
        ch_look = 4;
        ch_stop |= ch_ask();
    }
    if (ch_ply >= CH_PLY - 2)
        return ch_side ? -ch_score : ch_score;
    ch_gen(0);
    for (Move *k = m; k < ch_mp; k++)
        if (k->from == kill->from && k->to == kill->to && k->score < 120)
            k->score = 120;
    for (; m < ch_mp && !ch_stop; m++) {
        ch_pick(m);
        if (!ch_make(m))
            continue;
        any = 1;
        v = -ch_search(depth - 1, -beta, -alpha);
        ch_back(m);
        if (v > alpha) {
            alpha = v;
            if (v >= beta) {
                if (m->score <= 120) {
                    kill->from = m->from;
                    kill->to = m->to;
                }
                break;
            }
        }
    }
    ch_mp = first;
    if (!any && !ch_stop)
        return check ? ch_ply - CH_MATE : 0;
    return alpha;
}

// A move for the side to move, looking as many plies ahead as `deepest` or until ch_ask says that it is enough:
// 0, or -1: it has none. ch_sums(s): the position with that sum has been on the board twice (it is a draw).
int ch_sums(unsigned s);
int ch_dice;                            // the program's: any number

int ch_think(int deepest)
{
    int n = ch_legal(), k, alpha, v;
    if (!n)
        return -1;
    Move *end = ch_m + n;
    memset((char *)ch_kill, 0, sizeof ch_kill);
    ch_stop = 0;
    ch_nodes = 0;
    ch_look = 4;
    memcpy((char *)&ch_best, (char *)ch_m, sizeof(Move));
    if (n == 1)
        return 0;
    for (ch_depth = 1; ch_depth <= deepest && !ch_stop; ch_depth++) {
        int best = 0;
        alpha = -CH_MATE - 1;
        for (k = 0; k < n; k++) {
            Move *m = &ch_m[k];
            ch_mp = end;
            ch_make(m);
            v = ch_bare() || ch_sums(ch_sum()) ? 0 : -ch_search(ch_depth - 1, -CH_MATE - 1, -alpha);
            if (ch_depth == 1)          // (moves alike are not always chosen in the same order)
                v += (ch_dice = ch_dice * 25173 + 13849) >> 13 & 3;
            ch_back(m);
            if (ch_stop)
                break;
            if (v > alpha) {
                alpha = v;
                best = k;
                memcpy((char *)&ch_best, (char *)m, sizeof(Move));
                ch_value = v;
            }
        }
        if (best) {                     // the best one is looked at first, a ply deeper
            Move t;
            memcpy((char *)&t, (char *)&ch_m[best], sizeof(Move));
            for (k = best; k > 0; k--)
                memcpy((char *)&ch_m[k], (char *)&ch_m[k - 1], sizeof(Move));
            memcpy((char *)ch_m, (char *)&t, sizeof(Move));
        }
        if (ch_value > CH_MATE - 50 || ch_value < 50 - CH_MATE)
            break;                      // (mate: nothing to look for)
    }
    ch_mp = ch_m;
    return 0;
}
#endif
#endif
