/* bricks.cpp - a ball, a bat and a wall of bricks: a game in Mode 0 (plan item 224; gfx.h,
   docs/GAMES.md).

       tools/lcc.py sdk/games/bricks.cpp -o BRICKS --pages 9

       bricks [-l WALL] [-s SEED]

   The bat goes with the cursor keys, Z and X, the joystick or the mouse; SPACE, fire or a button of
   the mouse sends the ball off. Where the ball meets the bat says where it goes. Silver bricks want
   two hits. Some bricks let something fall: W a wider bat, S a slower ball, B two balls more, L one
   life more, if the bat catches it. P waits, ESC ends the game. Eight walls, then the first again, faster.
   The best score is kept in ~/.bricks.

   What moves is drawn over what is there: the piece of the screen under it is kept (gfx_save), and
   put back when it moves on. A ball's place is in sixteenths of a pixel. */
#include "play.h"

enum { COLS = 12, ROWS = 8, BX = 4, BY = 28, BW = 6, BH = 9 };  /* the wall: in bytes and lines */
enum { LEFT = 4, RIGHT = 156, TOP = 14, BAT_Y = 186, BAT_H = 6 };       /* the field, in pixels and lines */
enum { SIZE = 4, SIZE_Y = 7, BALLS = 3 };       /* a ball: pixels, lines */
enum { P_WHITE = 9, P_SILVER = 8, P_WALL = 10, P_TEXT = 11 };

char pens[17] = { GFX_BLACK, GFX_BRIGHT_RED, GFX_ORANGE, GFX_BRIGHT_YELLOW, GFX_BRIGHT_GREEN, GFX_BRIGHT_CYAN,
                  GFX_SKY_BLUE, GFX_BRIGHT_MAGENTA, GFX_WHITE, GFX_BRIGHT_WHITE, GFX_BLUE, GFX_PASTEL_YELLOW,
                  0, 0, 0, 0, GFX_BLACK };
/* the walls: a letter is a colour (1 to 7), # silver */
const char *walls[8] = {
    "............" "111111111111" "222222222222" "333333333333" "444444444444" "555555555555" "............" "............",
    "............" "1.1.1.1.1.1." ".2.2.2.2.2.2" "3.3.3.3.3.3." ".4.4.4.4.4.4" "5.5.5.5.5.5." ".6.6.6.6.6.6" "............",
    ".....11....." "....1221...." "...123321..." "..12344321.." ".1234554321." "############" "............" "............",
    "77........77" "6677....7766" "556677776655" "445566665544" "..44555544.." "....4444...." "##..####..##" "............",
    "111111111111" "1..........1" "1.33333333.1" "1.3......3.1" "1.3.####.3.1" "1.33333333.1" "1..........1" "111111111111",
    "#.1.#.1.#.1." "2222.22.2222" "............" "333333333333" "............" "4444.44.4444" ".5.#.5.#.5.#" "............",
    "..77....77.." ".7777..7777." "777777777777" "777777777777" ".7777777777." "...777777..." "....7777...." ".....##.....",
    "############" "123456712345" "234567123456" "345671234567" "456712345671" "567123456712" "............" "############" };
int slope[10] = { -30, -24, -17, -11, -5, 5, 11, 17, 24, 30 };  /* across, by where the bat is met */

char wall[COLS * ROWS];
char brick[9 * BW * BH];
char ball_pic[2 * 3 * SIZE_Y * 2];      /* for an even and an odd pixel, through a mask */
char bat_pic[18 * BAT_H];
char gift_pic[4 * 4 * 9];
int x16[BALLS], y16[BALLS], vx[BALLS], vy[BALLS];       /* the balls: place and speed in sixteenths */
int is_in[BALLS], stuck;                /* there is one; it lies on the bat */
int at[BALLS];                          /* where on the screen it is drawn, -1 not */
char under[BALLS][3 * SIZE_Y];
int gift, gift_x, gift_y, gift_at;      /* what falls: 0 nothing, 1 W, 2 S, 3 B, 4 L */
char gift_under[4 * 9];
int bat, wide, bat_shown, wide_shown;   /* in bytes */
int bricks, lives, level, speed, hits, wait_wide;
int gone[2], ngone;                     /* bricks hit in this frame */
unsigned score, best;                   /* tens of points */
char top_line[22];                      /* the first line, as it is on the screen */

int byte2(int a, int b)                 /* a byte of the screen: two pens */
{
    return gfx_bit(0, 0, a) | gfx_bit(0, 1, b);
}

void pictures()
{
    int k, x, y, i, sh, on;
    char *p = brick;
    char round[7];
    for (k = 0; k < 9; k++)
        for (y = 0; y < BH; y++)
            for (x = 0; x < BW; x++)
                *p++ = k == 0 || y == BH - 1 ? 0 : y == 0 ? byte2(P_WHITE, x == BW - 1 ? 0 : P_WHITE)
                       : byte2(x == 0 ? P_WHITE : k, x == BW - 1 ? 0 : k);
    round[0] = round[6] = 0x6;          /* the ball's lines: which of its four pixels */
    for (y = 1; y < 6; y++)
        round[y] = 0xF;
    p = ball_pic;
    for (sh = 0; sh < 2; sh++)
        for (y = 0; y < SIZE_Y; y++)
            for (x = 0; x < 3; x++) {
                int mask = 0, pic = 0;
                for (i = 0; i < 2; i++) {
                    k = x * 2 + i - sh;
                    on = k >= 0 && k < 4 && (round[y] & (8 >> k));
                    if (on)
                        pic |= gfx_bit(0, i, P_WHITE);
                    else
                        mask |= gfx_bit(0, i, 15);
                }
                *p++ = mask;
                *p++ = pic;
            }
    p = gift_pic;
    for (k = 0; k < 4; k++)
        for (y = 0; y < 9; y++) {
            const char *g = (const char *)(0x3C00 + "WSBL"[k] * 8);
            int b = y == 0 ? 0 : g[y - 1];
            for (x = 0; x < 4; x++, b = b << 2)
                *p++ = byte2(b & 128 ? 0 : 3 + k, b & 64 ? 0 : 3 + k);
        }
}

void draw_brick(int i)
{
    gfx_blit(gfx_at(BX + i % COLS * BW, BY + i / COLS * BH), brick + wall[i] * (BW * BH), BW, BH);
}

void draw_bat()                         /* what of the old one shows is blanked */
{
    int a, b;
    if (bat_shown >= 0) {
        a = bat_shown;
        b = bat_shown + wide_shown;
        if (a < bat)
            gfx_fill(gfx_at(a, BAT_Y), 0, (b < bat ? b : bat) - a, BAT_H);
        a = bat + wide;
        if (b > a)
            gfx_fill(gfx_at(bat_shown > a ? bat_shown : a, BAT_Y), 0, b - (bat_shown > a ? bat_shown : a), BAT_H);
    }
    gfx_blit(gfx_at(bat, BAT_Y), bat_pic, wide, BAT_H);
    bat_shown = bat;
    wide_shown = wide;
}

void bat_size(int w)
{
    int x, y;
    char *p = bat_pic;
    wide = w;
    if (bat > 78 - wide)
        bat = 78 - wide;
    for (y = 0; y < BAT_H; y++)
        for (x = 0; x < wide; x++)
            *p++ = x == 0 || x == wide - 1 ? byte2(x || (y && y < BAT_H - 1) ? 1 : 0, !x || (y && y < BAT_H - 1) ? 1 : 0)
                   : byte2(y < 2 ? P_WHITE : 6, y < 2 ? P_WHITE : 6);
}

void numbers()                          /* "00120  oo  1  00300" */
{
    char t[22];
    int i;
    strcpy(t, "                    ");
    p_num(t, score, 5);
    t[5] = '0';
    for (i = 0; i < 5; i++)
        t[6 + i] = i < lives - 1 ? 'o' : ' ';
    t[11] = '0' + level / 10;
    t[12] = '0' + level % 10;
    t[13] = ' ';
    p_num(t + 14, best, 5);
    t[19] = '0';
    t[20] = 0;
    p_line(top_line, 0, t, P_TEXT);
}

void lift()                             /* balls and gift off the screen: what was under them */
{
    int i;
    for (i = BALLS - 1; i >= 0; i--)
        if (at[i] >= 0) {
            gfx_blit(at[i], under[i], 3, SIZE_Y);
            at[i] = -1;
        }
    if (gift_at >= 0)
        gfx_blit(gift_at, gift_under, 4, 9);
    gift_at = -1;
}

void lay()                              /* and on it, where they are now */
{
    int i, x;
    if (gift) {
        gift_at = gfx_at(gift_x, gift_y);
        gfx_save(gift_at, gift_under, 4, 9);
        gfx_blit(gift_at, gift_pic + (gift - 1) * 36, 4, 9);
    }
    for (i = 0; i < BALLS; i++)
        if (is_in[i]) {
            x = (unsigned)x16[i] >> 4;
            at[i] = gfx_at((unsigned)x >> 1, (unsigned)y16[i] >> 4);
            gfx_save(at[i], under[i], 3, SIZE_Y);
            gfx_blitm(at[i], ball_pic + (x & 1) * (3 * SIZE_Y * 2), 3, SIZE_Y);
        }
}

void redraw()
{
    int i;
    gfx_fill(gfx_at(0, 0), 0, 80, 200);
    top_line[0] = 0;
    numbers();
    gfx_fill(gfx_at(0, TOP - 4), gfx_pen(0, P_WALL), 80, 4);
    gfx_fill(gfx_at(0, TOP), gfx_pen(0, P_WALL), 2, 200 - TOP);
    gfx_fill(gfx_at(78, TOP), gfx_pen(0, P_WALL), 2, 200 - TOP);
    for (i = 0; i < COLS * ROWS; i++)
        if (wall[i])
            draw_brick(i);
    for (i = 0; i < BALLS; i++)
        at[i] = -1;
    gift_at = bat_shown = -1;
    draw_bat();
    lay();
}

void new_wall()
{
    const char *p = walls[(level - 1) & 7];
    int i, c;
    bricks = 0;
    for (i = 0; i < COLS * ROWS; i++) {
        c = p[i];
        wall[i] = c == '.' ? 0 : c == '#' ? 8 : c - '0';
        bricks += wall[i] != 0;
    }
}

void on_bat()                           /* one ball, on the bat */
{
    int i;
    for (i = 0; i < BALLS; i++)
        is_in[i] = 0;
    is_in[0] = stuck = 1;
    gift = hits = 0;
    speed = 24 + (level > 8 ? 6 : 0) + level;
}

int touch(int x, int y)                 /* a brick at that pixel? It is hit */
{
    int i, c;
    if (y < BY || y >= BY + ROWS * BH)
        return 0;
    x = (x >> 1) - BX;
    y = y - BY;
    if (x < 0 || x >= COLS * BW)
        return 0;
    i = y / BH * COLS + x / BW;
    c = wall[i];
    if (!c)
        return 0;
    if (ngone < 2 && (ngone == 0 || gone[0] != i)) {
        gone[ngone++] = i;
        wall[i] = c == 8 ? 7 : 0;
        score += c == 8 ? 2 : c;
        if (!wall[i]) {
            bricks--;
            if (!gift && (rand() >> 4) % 7 == 0) {
                gift = 1 + (rand() >> 4) % 13 / 4;
                gift_x = BX + i % COLS * BW + 1;
                gift_y = BY + i / COLS * BH;
            }
        }
        if (score > best)
            best = score;
    }
    return 1;
}

void fly(int i)                         /* a ball one frame on */
{
    int x, y, nx, ny, edge, d;
    x = (unsigned)x16[i] >> 4;          /* (never under 0: unsigned is quicker) */
    y = (unsigned)y16[i] >> 4;
    nx = x16[i] + vx[i];                /* across first, then up or down */
    edge = ((unsigned)nx >> 4) + (vx[i] > 0 ? SIZE - 1 : 0);
    if (edge < LEFT || edge >= RIGHT) {
        vx[i] = -vx[i];
        nx = x16[i];
        p_note(1, 500, 8, 3, 2, 0);
    } else if (edge != x + (vx[i] > 0 ? SIZE - 1 : 0) && (touch(edge, y + 1) || touch(edge, y + SIZE_Y - 2))) {
        vx[i] = -vx[i];
        nx = x16[i];
    }
    x16[i] = nx;
    x = (unsigned)nx >> 4;
    ny = y16[i] + vy[i];
    edge = ((unsigned)ny >> 4) + (vy[i] > 0 ? SIZE_Y - 1 : 0);
    if (edge < TOP) {
        vy[i] = -vy[i];
        ny = y16[i];
        p_note(1, 500, 8, 3, 2, 0);
    } else if (touch(x + 1, edge) || touch(x + SIZE - 2, edge)) {
        vy[i] = -vy[i];
        ny = y16[i];
    } else if (vy[i] > 0 && edge >= BAT_Y && y + SIZE_Y - 1 < BAT_Y + 3 && x + SIZE > bat * 2 && x < (bat + wide) * 2) {
        d = (x + SIZE / 2 - bat * 2) * 10 / (wide * 2);
        vx[i] = slope[d < 0 ? 0 : d > 9 ? 9 : d];
        vy[i] = -speed;
        ny = (BAT_Y - SIZE_Y) << 4;
        if (++hits % 8 == 0 && speed < 46)
            speed += 2;
        p_note(1, 250, 10, 3, 3, 0);
    } else if (edge > 198) {
        is_in[i] = 0;
        return;
    }
    y16[i] = ny;
}

void caught()                           /* the gift is on the bat */
{
    int i, n;
    if (gift == 1) {
        bat_size(16);
        wait_wide = 1200;
    } else if (gift == 2) {
        speed = 22;
        for (i = 0; i < BALLS; i++)
            vy[i] = vy[i] < 0 ? -22 : 22;
    } else if (gift == 3) {
        for (n = 0; n < BALLS && !is_in[n]; n++)
            ;
        for (i = 0; i < BALLS; i++)
            if (!is_in[i]) {
                is_in[i] = 1;
                x16[i] = x16[n];
                y16[i] = y16[n];
                vx[i] = slope[(rand() >> 4) % 10];
                vy[i] = -speed;
            }
    } else if (lives < 6)
        lives++;
    score += 5;
    gift = 0;
    p_note(0, 200, 12, 1, 10, -8);
}

int wait_for_player(const char *what)   /* 1 to go on, 0 to stop */
{
    p_text(10 - strlen(what) / 2, 120, what, P_WHITE);
    for (;;) {
        if (gfx_wait()) {
            redraw();
            p_text(10 - strlen(what) / 2, 120, what, P_WHITE);
        }
        p_keys();
        if (hit(KEY_ESC, KEY_Q, KEY_ESC))
            return 0;
        if (hit(KEY_P, KEY_SPACE, KEY_FIRE1) || hit(KEY_FIRE2, KEY_RETURN, KEY_FIRE2)) {
            gfx_fill(gfx_at(8, 120), 0, 64, 8);
            return 1;
        }
    }
}

int play(int first)                     /* one game; 0 when the player has had enough */
{
    int m[3], i, x, n, last_buttons = 0, still = 0, held = 0;
    unsigned shown;
    score = 0;
    lives = 3;
    level = first;
    bat = 34;
    bat_size(11);
    new_wall();
    on_bat();
    redraw();
    gfx_mouse(m);
    p_keys();
    shown = score;
    for (;;) {
        if (gfx_wait())
            redraw();
        p_keys();
        if (p_isnew) {
            if (hit(KEY_ESC, KEY_Q, KEY_ESC))
                return 0;
            if (hit(KEY_P, KEY_P, KEY_P)) {
                if (!wait_for_player("WAIT"))
                    return 0;
                redraw();
            }
        }
        x = bat;
        i = !p_isdown ? 0 : down(KEY_RIGHT, KEY_X, KEY_JOY_RIGHT) - down(KEY_LEFT, KEY_Z, KEY_JOY_LEFT);
        if (i) {                        /* slowly at first, to aim; faster the longer the key is held */
            held++;
            x += held < 6 ? i : held < 16 ? i * 2 : i * 3;
        } else
            held = 0;
        if (gfx_mouse(m) < 0)
            m[0] = m[2] = 0;
        if (m[0]) {
            still += m[0];              /* (counts that make no whole byte wait) */
            x += still / 3;
            still = still % 3;
        }
        if (x < 2)
            x = 2;
        if (x > 78 - wide)
            x = 78 - wide;
        bat = x;
        if (wait_wide && --wait_wide == 0)
            bat_size(11);
        ngone = 0;
        if (stuck) {
            x16[0] = (bat * 2 + wide - SIZE / 2) << 4;
            y16[0] = (BAT_Y - SIZE_Y) << 4;
            if (hit(KEY_SPACE, KEY_FIRE1, KEY_UP) || hit(KEY_FIRE2, KEY_RETURN, KEY_JOY_UP) || (m[2] && !last_buttons)) {
                stuck = 0;
                vx[0] = slope[3 + (rand() >> 4) % 4];
                vy[0] = -speed;
                p_note(1, 250, 10, 3, 3, 0);
            }
        } else
            for (i = 0; i < BALLS; i++)
                if (is_in[i])
                    fly(i);
        last_buttons = m[2];
        if (gift) {
            gift_y++;
            if (gift_y + 9 > BAT_Y && gift_y < BAT_Y + BAT_H && gift_x + 4 > bat && gift_x < bat + wide)
                caught();
            else if (gift_y > 190)
                gift = 0;
        }
        lift();                         /* the drawing, all at once */
        for (i = 0; i < ngone; i++)
            draw_brick(gone[i]);
        if (bat != bat_shown || wide != wide_shown)
            draw_bat();
        for (n = i = 0; i < BALLS; i++)
            n += is_in[i];
        if (n && bricks) {
            lay();
            if (ngone)
                p_note(0, 180 + (gone[0] / COLS) * 20, 12, 3, 4, 0);
            if (score != shown) {
                numbers();
                shown = score;
            }
            continue;
        }
        if (!bricks) {                  /* the wall is gone: the next one */
            for (i = 0; i < 4; i++)
                p_note(0, snd_pitch(5, i * 4), 12, 0, 6, 0);
            level++;
            score += 50;
            if (score > best)
                best = score;
            new_wall();
        } else {
            p_note(0, 500, 13, 1, 20, 25);
            lives--;
            numbers();
            if (!lives)
                return 1;
        }
        bat_size(11);
        wait_wide = 0;
        on_bat();
        if (score != shown) {           /* (after a wall that is gone) */
            shown = score;
            redraw();
        } else
            draw_bat();
    }
}

int main(int argc, char **argv)
{
    unsigned kept;
    int first = p_option(argc, argv, 'l', 1);
    if (first < 1 || first > 8)
        first = 1;
    if (gfx_open(0) < 0) {
        printf("bricks: the screen is not to be had (run it on a console, not with &)\n");
        return 1;
    }
    gfx_inks(pens);
    srand(p_option(argc, argv, 's', getpid() * 31 + jiffies()));
    pictures();
    p_home(".bricks");
    p_load(&best, 1);
    kept = best;
    while (play(first) && wait_for_player("GAME OVER"))
        ;
    if (best > kept)
        p_save(&best, 1);
    gfx_close();
    printf("bricks: %u0 points, wall %d; best %u0\n", score, level, best);
    return 0;
}
