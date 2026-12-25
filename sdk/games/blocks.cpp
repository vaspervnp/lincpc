/* blocks.cpp - the pieces that fall: a game in Mode 0, the whole screen (plan item 224; gfx.h,
   docs/GAMES.md).

       tools/lcc.py sdk/games/blocks.cpp -o BLOCKS --pages 9

       blocks [-l LEVEL] [-s SEED]          the level to start at (1 to 9); the same pieces again

   Seven pieces of four squares fall into a well ten squares wide. A row that is full goes, and what
   is above it comes down. The cursor keys, Z and X, or the joystick move the piece; cursor up or A
   turns it, cursor down brings it down faster, SPACE or fire drops it. P waits, ESC ends the game.
   A row is 40 points, two at once 100, three 300, four 1200, times the level; ten rows are a level,
   and with every level the pieces fall faster. The best score is kept in ~/.blocks.

   The pieces come out of a bag that holds each of the seven once, so none stays away for long. What
   is on the screen is kept beside what should be there (seen[] and well[]), and only the squares
   that differ are drawn: a row that goes costs as much as it changes. */
#include "play.h"

enum { W = 10, H = 20, X0 = 3, Y0 = 12, CW = 3, CH = 9 };       /* the well: where it is, a square in bytes and lines */
enum { P_WHITE = 8, P_GREY = 9, P_TEXT = 10, EMPTY = 0 };

char pens[17] = { GFX_BLACK, GFX_BRIGHT_CYAN, GFX_BRIGHT_YELLOW, GFX_BRIGHT_MAGENTA, GFX_BRIGHT_GREEN, GFX_BRIGHT_RED,
                  GFX_SKY_BLUE, GFX_ORANGE, GFX_BRIGHT_WHITE, GFX_BLUE, GFX_PASTEL_YELLOW, 0, 0, 0, 0, 0, GFX_BLACK };
/* the pieces I O T S Z J L, each in its four turns: 16 squares, the top row in the high bits */
unsigned shape[28] = {
    0x0F00, 0x2222, 0x00F0, 0x4444,  0x6600, 0x6600, 0x6600, 0x6600,  0x4E00, 0x4640, 0x0E40, 0x4C40,
    0x6C00, 0x4620, 0x06C0, 0x8C40,  0xC600, 0x2640, 0x0C60, 0x4C80,  0x8E00, 0x6440, 0x0E20, 0x44C0,
    0x2E00, 0x4460, 0x0E80, 0xC440 };
char pace[10] = { 40, 32, 26, 21, 17, 13, 10, 8, 6, 4 };        /* frames a row, by level */
unsigned gain[5] = { 0, 4, 10, 30, 120 };       /* tens of points */

char well[W * H], seen[W * H];
char cell[8 * CW * CH];                 /* the squares: none, and one in each colour */
char bag[7];
int left_in_bag;
int kind, turn, px, py, next;           /* the piece that falls, and the one after it */
unsigned score, best;                   /* tens of points */
int lines, level, first_level;

void squares()                          /* cell[]: light above and on the left, dark below and on the right */
{
    int k, x, y, pen;
    char *p = cell;
    for (k = 0; k < 8; k++)
        for (y = 0; y < CH; y++)
            for (x = 0; x < CW * 2; x += 2) {
                pen = k;
                *p++ = k == 0 ? 0 : (gfx_bit(0, 0, y == CH - 1 ? 0 : y == 0 || x == 0 ? P_WHITE : pen)
                                     | gfx_bit(0, 1, y == CH - 1 || x == CW * 2 - 2 ? 0 : y == 0 ? P_WHITE : pen));
            }
}

void put(int x, int y, int k)           /* square k at x, y of the screen's squares */
{
    gfx_blit(gfx_at(X0 + x * CW, Y0 + y * CH), cell + k * (CW * CH), CW, CH);
}

void show()                             /* what differs from what is on the screen */
{
    int x, y, i = 0;
    for (y = 0; y < H; y++)
        for (x = 0; x < W; x++, i++)
            if (well[i] != seen[i]) {
                seen[i] = well[i];
                put(x, y, well[i]);
            }
}

/* The piece's squares: with put_it 0, does it fit there? 1: into the well; 2: out of it */
int piece(int k, int t, int x, int y, int put_it)
{
    unsigned m = shape[k * 4 + t];
    int cx, row;
    char what = put_it == 1 ? k + 1 : EMPTY;
    char *p = well + y * W;
    for (; m; y++, p += W, m = m << 4) {
        row = m >> 12;
        for (cx = x; row; cx++, row = (row << 1) & 15)
            if (row & 8) {
                if (!put_it) {
                    if (cx < 0 || cx >= W || y >= H || (y >= 0 && p[cx]))
                        return 0;
                } else if (y >= 0)
                    p[cx] = what;
            }
    }
    return 1;
}

void draw_piece()                       /* where it is now, and gone from where it was: only the four rows around it */
{
    int x, y, i, last = py + 5;
    y = py - 2;
    if (y < 0)
        y = 0;
    if (last > H)
        last = H;
    for (; y < last; y++)
        for (x = 0, i = y * W; x < W; x++, i++)
            if (well[i] != seen[i]) {
                seen[i] = well[i];
                put(x, y, well[i]);
            }
}

int from_bag()
{
    int i, k;
    if (!left_in_bag) {
        for (i = 0; i < 7; i++)
            bag[i] = i;
        left_in_bag = 7;
    }
    i = (rand() >> 4) % left_in_bag;
    k = bag[i];
    bag[i] = bag[--left_in_bag];
    return k;
}

void show_next()
{
    unsigned m = shape[next * 4];
    int i;
    gfx_fill(gfx_at(52, 36), 0, 4 * CW, 2 * CH);
    for (i = 0; i < 8; i++, m = m << 1)
        if (m & 0x8000)
            gfx_blit(gfx_at(52 + (i & 3) * CW, 36 + (i >> 2) * CH), cell + (next + 1) * (CW * CH), CW, CH);
}

void numbers()
{
    char t[8];
    p_num(t, score, 5);
    t[5] = '0';
    t[6] = 0;
    p_text(13, 76, t, P_WHITE);
    p_num(t, best, 5);
    t[5] = '0';
    t[6] = 0;
    p_text(13, 104, t, P_WHITE);
    p_num(t, lines, 3);
    p_text(16, 128, t, P_WHITE);
    p_num(t, level, 3);
    p_text(16, 144, t, P_WHITE);
}

void redraw()                           /* all of it: at the start, and when the screen was lost */
{
    int y;
    gfx_fill(gfx_at(0, 0), 0, 80, 200);
    for (y = 0; y < 2; y++)
        gfx_fill(gfx_at(X0 - 2 + y * (W * CW + 3), Y0 - 4), gfx_pen(0, P_GREY), 1, H * CH + 8);
    gfx_fill(gfx_at(X0 - 2, Y0 + H * CH + 2), gfx_pen(0, P_GREY), W * CW + 4, 3);
    p_text(11, 0, "BLOCKS", 2);
    p_text(11, 20, "NEXT", P_TEXT);
    p_text(11, 66, "SCORE", P_TEXT);
    p_text(11, 94, "BEST", P_TEXT);
    p_text(11, 128, "ROWS", P_TEXT);
    p_text(11, 144, "LEVEL", P_TEXT);
    p_text(10, 168, "P  WAIT", 6);
    p_text(10, 180, "ESC END", 6);
    memset(seen, EMPTY, sizeof seen);
    show();
    show_next();
    numbers();
}

void landed()                           /* full rows go, those above come down; points */
{
    int y, x, n = 0, to;
    char full[H];
    memset(full, 0, H);
    for (y = py < 0 ? 0 : py; y < H && y < py + 4; y++) {       /* (only where the piece lies) */
        for (x = 0; x < W && well[y * W + x]; x++)
            ;
        full[y] = x == W;
        n += full[y];
    }
    if (!n) {
        p_note(1, 900, 11, 3, 4, 0);
        return;
    }
    for (x = 0; x < 6; x++) {           /* they flash */
        for (y = 0; y < H; y++)
            if (full[y])
                gfx_fill(gfx_at(X0, Y0 + y * CH), x & 1 ? 0 : gfx_pen(0, P_WHITE), W * CW, CH - 1);
        gfx_wait();
        gfx_wait();
    }
    for (y = to = H - 1; y >= 0; y--)
        if (full[y])
            memset(seen + y * W, 8, W);         /* (nothing that well[] could hold: drawn anew) */
    for (y = H - 1; y >= 0; y--)
        if (!full[y]) {
            if (y != to)
                memcpy(well + to * W, well + y * W, W);
            to--;
        }
    memset(well, EMPTY, (to + 1) * W);
    show();
    for (x = 0; x < n; x++)
        p_note(0, snd_pitch(5, x * 4), 12, 1, 5, 0);
    score += gain[n] * level;
    if (score > best)
        best = score;
    lines += n;
    to = first_level + lines / 10;
    if (to > 10)
        to = 10;
    if (to > level) {
        level = to;
        p_note(0, snd_pitch(6, 0), 13, 1, 12, 0);
    }
    numbers();
}

int wait_for_player(const char *what, int column)       /* P, or the end: 1 to go on, 0 to stop */
{
    p_text(column, 90, what, P_WHITE);
    for (;;) {
        if (gfx_wait()) {
            redraw();
            p_text(column, 90, what, P_WHITE);
        }
        p_keys();
        if (hit(KEY_ESC, KEY_Q, KEY_ESC))
            return 0;
        if (hit(KEY_P, KEY_SPACE, KEY_FIRE1))
            return 1;
    }
}

int move(int x, int y, int t)           /* the piece there, if it fits: it is out of the well meanwhile */
{
    piece(kind, turn, px, py, 2);
    int ok = piece(kind, t, x, y, 0);
    if (ok) {
        px = x;
        py = y;
        turn = t;
    }
    piece(kind, turn, px, py, 1);
    return ok;
}

int play()                              /* one game; 0 when the player has had enough */
{
    int wait, held_x = 0, held_y = 0, k, i, dir;
    int aside[5] = { 0, 1, -1, 2, -2 };
    memset(well, EMPTY, sizeof well);
    score = lines = left_in_bag = 0;
    level = first_level;
    next = from_bag();
    redraw();
    p_keys();
    for (;;) {
        kind = next;
        next = from_bag();
        show_next();
        turn = 0;
        px = 3;
        py = kind == 0 ? -1 : 0;
        if (!piece(kind, turn, px, py, 0)) {
            piece(kind, turn, px, py, 1);
            show();
            return 1;
        }
        piece(kind, turn, px, py, 1);
        draw_piece();
        wait = pace[level - 1];
        for (;;) {
            if (gfx_wait())
                redraw();
            p_keys();
            if (hit(KEY_ESC, KEY_Q, KEY_ESC))
                return 0;
            if (hit(KEY_P, KEY_P, KEY_P)) {
                if (!wait_for_player(" WAIT ", 2))
                    return 0;
                memset(seen, 8, sizeof seen);
                show();
                p_keys();
            }
            k = 0;
            dir = down(KEY_RIGHT, KEY_X, KEY_JOY_RIGHT) - down(KEY_LEFT, KEY_Z, KEY_JOY_LEFT);
            if (again(&held_x, dir != 0, 9, 2))
                k = move(px + dir, py, turn);
            if (hit(KEY_UP, KEY_A, KEY_JOY_UP) || hit(KEY_FIRE2, KEY_RETURN, KEY_FIRE2))
                for (i = 0; i < 5; i++) {       /* where it is, or a step aside */
                    if (move(px + aside[i], py, (turn + 1) & 3)) {
                        k = 1;
                        p_note(1, 300, 9, 3, 3, 0);
                        break;
                    }
                }
            if (hit(KEY_SPACE, KEY_FIRE1, KEY_SPACE)) {
                piece(kind, turn, px, py, 2);
                while (piece(kind, turn, px, py + 1, 0))
                    py++;
                piece(kind, turn, px, py, 1);
                show();
                break;
            }
            if (again(&held_y, down(KEY_DOWN, KEY_JOY_DOWN, KEY_DOWN), 2, 2) || --wait <= 0) {
                wait = pace[level - 1];
                if (!move(px, py + 1, turn)) {
                    if (k)
                        draw_piece();
                    break;
                }
                k = 1;
            }
            if (k)
                draw_piece();
        }
        landed();
    }
}

int main(int argc, char **argv)
{
    unsigned kept;
    first_level = p_option(argc, argv, 'l', 1);
    if (first_level < 1 || first_level > 9)
        first_level = 1;
    if (gfx_open(0) < 0) {
        printf("blocks: the screen is not to be had (run it on a console, not with &)\n");
        return 1;
    }
    gfx_inks(pens);
    srand(p_option(argc, argv, 's', getpid() * 31 + jiffies()));
    squares();
    p_home(".blocks");
    p_load(&best, 1);
    kept = best;
    while (play()) {
        p_note(0, 400, 13, 1, 25, 30);
        if (!wait_for_player("GAME OVER", 1))
            break;
    }
    if (best > kept)
        p_save(&best, 1);
    gfx_close();
    printf("blocks: %u0 points, %d rows; best %u0\n", score, lines, best);
    return 0;
}
