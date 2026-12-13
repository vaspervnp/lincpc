/* comet.cpp - catch the stars that fall, dodge the rocks: a game in Mode 0, the whole screen
   (gfx.h; docs/GAMES.md). The same game in C# is comet.cs.

       tools/lcc.py sdk/examples/comet.cpp -o COMET --pages 8

   The keys: the cursor keys, Z and X, or the joystick move the ship; ESC ends the game; SPACE
   or fire starts another after the last ship. With sound (snd.h): a star chirps, a rock crashes,
   and a game begins and ends with a few notes. A star
   is 10 points; a rock costs one of the three ships. The more points, the faster they fall and
   the more of them there are.

   The pictures are sdk/examples/comet/items.png and ship.png, made into the arrays of items.h and
   ship.h by tools/mksprite.py (Makefile: sprites). The screen is black, so a sprite needs no mask:
   it is drawn whole with gfx_blit, and what it leaves behind as it moves is blanked with gfx_fill. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <gfx.h>
#include <snd.h>
#include "comet/items.h"
#include "comet/ship.h"

#define TOP 16                          /* the score is above it */
#define SHIP_Y 188                      /* the ship's top line */
#define MOST 6                          /* items at once */
#define STAR 0                          /* the frames of items.png */
#define ROCK 1

char pens[17] = {GFX_BLACK, GFX_BRIGHT_YELLOW, GFX_BRIGHT_CYAN, GFX_BRIGHT_RED, GFX_BRIGHT_WHITE,
                 GFX_ORANGE, GFX_PASTEL_BLUE, GFX_MAUVE, 0, 0, 0, 0, 0, 0, 0, 0, GFX_BLACK};
char keys[10];
int ix[MOST], iy[MOST], kind[MOST];     /* the items: x in bytes, y in lines */
int shipx, score, best, lives, speed, count;

void put_item(int i)
{
    if (iy[i] >= TOP)
        gfx_blit(gfx_at(ix[i], iy[i]), items + kind[i] * ITEMS_SIZE, ITEMS_W, ITEMS_H);
}

void new_item(int i)
{
    ix[i] = rand() % (80 - ITEMS_W);
    iy[i] = TOP - ITEMS_H - rand() % 80;        /* above the field: they come one by one */
    kind[i] = rand() % 3 == 0 ? ROCK : STAR;
}

void digits(char *to, int n)            /* 5 digits */
{
    int i;
    for (i = 4; i >= 0; i--) {
        to[i] = '0' + n % 10;
        n = n / 10;
    }
}

void put_score()                        /* "00120 ^^   00300": the score, the ships left, the best */
{
    char line[18];
    int i;
    strcpy(line, "00000       00000");
    digits(line, score);
    for (i = 0; i < lives; i++)
        line[6 + i] = '^';
    digits(line + 12, best);
    gfx_text(0, gfx_at(0, 0), line, 1, 0);
}

void redraw()                           /* all of it: at the start, and when the screen was lost */
{
    int i;
    gfx_fill(gfx_at(0, 0), 0, 80, 200);
    put_score();
    gfx_fill(gfx_at(0, TOP - 4), gfx_pen(0, 6), 80, 1);
    for (i = 0; i < count; i++)
        put_item(i);
    gfx_blit(gfx_at(shipx, SHIP_Y), ship, SHIP_W, SHIP_H);
}

char tune[4 * 6];                       /* the jingle and the tune of the end */

void jingle(int down)                   /* C5 E5 G5 at the start; down: G4 E4 C4 C3 at the end */
{
    int i, n = down ? 4 : 3;
    int up[3] = {0, 4, 7};
    for (i = 0; i < n; i++) {
        if (down)
            snd_note(tune + i * 6, snd_pitch(i == 3 ? 3 : 4, i == 3 ? 0 : up[2 - i]), 0, 12, i == 3 ? 3 : 0,
                     i == 3 ? 40 : 12, 0);
        else
            snd_note(tune + i * 6, snd_pitch(5, up[i]), 0, 11, 0, 6, 0);
    }
    snd_stop(1);
    snd_play(0, tune, n);
}

void chirp()                            /* a star: a tone that rises */
{
    char n[6];
    snd_note(n, 180, 0, 13, 1, 10, -12);
    snd_stop(1);
    snd_play(0, n, 1);
}

void crash()                            /* a rock: a noise, and a tone that falls */
{
    char n[6];
    snd_noise(2, 24, 30, 15);
    snd_note(n, 500, 0, 13, 2, 20, 25);
    snd_play(1, n, 1);
}

void hit_border(int colour)             /* the border flashes for a moment */
{
    pens[16] = colour;
    gfx_inks(pens);
}

int pressed(int a, int b, int c)
{
    return gfx_key(keys, a) || gfx_key(keys, b) || gfx_key(keys, c);
}

/* one game; 0 when the player has had enough (ESC) */
int play()
{
    int i, flash = 0, step;
    score = 0;
    lives = 3;
    speed = 1;
    count = 3;
    shipx = 36;
    for (i = 0; i < MOST; i++)
        new_item(i);
    redraw();
    jingle(0);
    while (lives > 0) {
        if (gfx_wait())
            redraw();
        if (flash && --flash == 0)
            hit_border(GFX_BLACK);
        gfx_keys(keys);
        if (gfx_key(keys, KEY_ESC))
            return 0;
        step = 0;
        if (pressed(KEY_LEFT, KEY_Z, KEY_JOY_LEFT) && shipx > 0)
            step = -1;
        if (pressed(KEY_RIGHT, KEY_X, KEY_JOY_RIGHT) && shipx < 80 - SHIP_W)
            step = 1;
        if (step) {                     /* blank the column it leaves, draw it one byte on */
            gfx_fill(gfx_at(step > 0 ? shipx : shipx + SHIP_W - 1, SHIP_Y), 0, 1, SHIP_H);
            shipx = shipx + step;
            gfx_blit(gfx_at(shipx, SHIP_Y), ship, SHIP_W, SHIP_H);
        }
        for (i = 0; i < count; i++) {
            if (iy[i] >= TOP)           /* blank the lines it leaves */
                gfx_fill(gfx_at(ix[i], iy[i]), 0, ITEMS_W, speed);
            iy[i] = iy[i] + speed;
            if (iy[i] + ITEMS_H > SHIP_Y + 2 && ix[i] + ITEMS_W > shipx + 1 && ix[i] < shipx + SHIP_W - 1) {
                gfx_fill(gfx_at(ix[i], iy[i]), 0, ITEMS_W, ITEMS_H);
                if (kind[i] == STAR) {
                    score = score + 10;
                    if (score > best)
                        best = score;
                    speed = 1 + score / 150;
                    if (speed > 4)
                        speed = 4;
                    count = 3 + score / 100;
                    if (count > MOST)
                        count = MOST;
                    hit_border(GFX_BRIGHT_YELLOW);
                    chirp();
                } else {
                    lives--;
                    hit_border(GFX_BRIGHT_RED);
                    crash();
                }
                flash = 3;
                put_score();
                gfx_blit(gfx_at(shipx, SHIP_Y), ship, SHIP_W, SHIP_H);
                new_item(i);
            } else if (iy[i] + ITEMS_H > 200) {
                gfx_fill(gfx_at(ix[i], iy[i]), 0, ITEMS_W, 200 - iy[i]);
                new_item(i);
            } else
                put_item(i);
        }
    }
    hit_border(GFX_BLACK);
    jingle(1);
    gfx_text(0, gfx_at(20, 80), "GAME OVER", 3, 0);
    gfx_text(0, gfx_at(0, 120), "SPACE:again ESC:end", 4, 0);
    for (;;) {
        if (gfx_wait()) {
            put_score();
            gfx_text(0, gfx_at(20, 80), "GAME OVER", 3, 0);
            gfx_text(0, gfx_at(0, 120), "SPACE:again ESC:end", 4, 0);
        }
        gfx_keys(keys);
        if (gfx_key(keys, KEY_SPACE) || gfx_key(keys, KEY_FIRE1) || gfx_key(keys, KEY_FIRE2))
            return 1;
        if (gfx_key(keys, KEY_ESC))
            return 0;
    }
}

int main()
{
    if (gfx_open(0) < 0) {
        printf("comet: the screen is not to be had (run it on a console, not with &)\n");
        return 1;
    }
    gfx_inks(pens);
    srand(getpid() * 31 + 7);
    while (play())
        ;
    gfx_close();
    printf("comet: %d points at best\n", best);
    return 0;
}
