/* boxes.cpp - push the boxes home: a puzzle in Mode 0 (plan item 224; gfx.h, docs/GAMES.md).

       tools/lcc.py sdk/games/boxes.cpp -o BOXES --pages 9

       boxes [-l ROOM]

   Every box has to stand on one of the marked places. A box can be pushed, never pulled, and only
   one at a time. The cursor keys, W A S D or the joystick walk; U takes a step back (240 of them
   are remembered), R begins the room again, N and B go to the next and to the one before, as far as
   you have come; ESC ends the game. ~/.boxes remembers how far that is.

   The rooms are sdk/games/boxes/rooms.h, made by make.py beside it, which has solved every one of
   them: the number behind PUSH is the fewest there can be. The pictures are tiles.png, made into
   tiles.h by tools/mksprite.py. */
#include "play.h"
#include "boxes/tiles.h"
#include "boxes/rooms.h"

enum { MW = 20, MH = 11, TOP = 16, MEMORY = 240 };
enum { T_FLOOR, T_WALL, T_GOAL, T_BOX, T_HOME, T_MAN, T_NOTHING };

char pens[17] = { 0, 2, 14, 15, 24, 6, 26, 16, 18, 3, GFX_PASTEL_YELLOW, 0, 0, 0, 0, 0, GFX_BLACK };
int step[4] = { -MW, MW, -1, 1 };       /* up, down, left, right */

char ground[MW * MH];                   /* T_FLOOR, T_WALL, T_GOAL or T_NOTHING */
char box[MW * MH];                      /* one stands there */
char back[MEMORY];                      /* the last steps: the direction, +4 a box was pushed */
int nback, first_back;
int man, to_go, moves, pushes, room;    /* room: 0 on */
unsigned come;                          /* the rooms that may be entered */
char top_line[22];

void tile(int a)                        /* place a as it is */
{
    int t = box[a] ? (ground[a] == T_GOAL ? T_HOME : T_BOX) : a == man ? T_MAN : ground[a];
    int x = a % MW, y = a / MW;
    if (t == T_NOTHING)
        gfx_fill(gfx_at(x * 4, TOP + y * 16), 0, 4, 16);
    else
        gfx_blit(gfx_at(x * 4, TOP + y * 16), tiles + t * TILES_SIZE, TILES_W, TILES_H);
}

void numbers()                          /* "ROOM  1  PUSH   3/21" */
{
    char t[22], *p;
    strcpy(t, "ROOM ");
    p = p_num(t + 5, room + 1, 2);
    strcpy(p, "  PUSH ");
    p = p_num(p + 7, pushes, 3);
    *p++ = '/';
    p = p_num(p, fewest[room], 2);
    p_line(top_line, 0, t, 10);
}

void enter()                            /* the room is built, in the middle of the screen */
{
    const char *p = rooms[room];
    int w = 0, h = 1, x, y, i;
    for (x = i = 0; p[i]; i++)
        if (p[i] == '/') {
            h++;
            x = 0;
        } else if (++x > w)
            w = x;
    memset(ground, T_NOTHING, sizeof ground);
    memset(box, 0, sizeof box);
    to_go = moves = pushes = nback = first_back = 0;
    y = (MH - h) / 2 * MW + (MW - w) / 2;
    for (x = y; *p; p++) {
        if (*p == '/') {
            y += MW;
            x = y;
            continue;
        }
        if (*p != '_') {
            ground[x] = *p == '#' ? T_WALL : *p == '.' || *p == '*' || *p == '+' ? T_GOAL : T_FLOOR;
            box[x] = *p == '$' || *p == '*';
            if (*p == '@' || *p == '+')
                man = x;
            to_go += *p == '$';
        }
        x++;
    }
}

void redraw()
{
    int i;
    gfx_fill(gfx_at(0, 0), 0, 80, 200);
    top_line[0] = 0;
    numbers();
    for (i = 0; i < MW * MH; i++)
        if (ground[i] != T_NOTHING)
            tile(i);
    p_text(0, 192, "U BACK R AGAIN N B", 2);
}

void shift(int from, int to)            /* a box goes from one place to another */
{
    box[from] = 0;
    box[to] = 1;
    to_go += (ground[from] == T_GOAL) - (ground[to] == T_GOAL);
}

void walk(int d)
{
    int to = man + step[d], beyond = to + step[d], old = man, pushed = 0;
    if (ground[to] == T_WALL)
        return;
    if (box[to]) {
        if (ground[beyond] == T_WALL || box[beyond]) {
            p_note(1, 900, 9, 3, 3, 0);
            return;
        }
        shift(to, beyond);
        pushed = 4;
        pushes++;
        p_note(1, ground[beyond] == T_GOAL ? 200 : 600, 10, 3, 4, 0);
    }
    man = to;
    moves++;
    back[(first_back + nback) % MEMORY] = d + pushed;
    if (nback < MEMORY)
        nback++;
    else
        first_back = (first_back + 1) % MEMORY;
    tile(old);
    tile(man);
    if (pushed) {
        tile(beyond);
        numbers();
    }
}

void undo()
{
    int d, old = man, there;
    if (!nback)
        return;
    d = back[(first_back + --nback) % MEMORY];
    there = man + step[d & 3];
    man -= step[d & 3];
    moves--;
    if (d & 4) {
        shift(there, old);
        pushes--;
        tile(there);
        numbers();
    }
    tile(old);
    tile(man);
}

int done()                              /* a room is finished: 1 to go on, 0 to stop */
{
    int i;
    for (i = 0; i < 5; i++)
        p_note(0, snd_pitch(5, i * 3), 12, 0, 6, 0);
    if (room + 2 > come && come < ROOMS) {
        come = room + 2;
        p_save(&come, 1);
    }
    p_text(4, 192, room + 1 < ROOMS ? "WELL DONE     " : "THAT WAS ALL  ", 6);
    for (;;) {
        if (gfx_wait())
            redraw();
        p_keys();
        if (hit(KEY_ESC, KEY_Q, KEY_ESC))
            return 0;
        if (hit(KEY_SPACE, KEY_RETURN, KEY_FIRE1) || hit(KEY_N, KEY_FIRE2, KEY_ENTER))
            return 1;
    }
}

int main(int argc, char **argv)
{
    int held = 0, d, was = -1, solved = 0;
    if (gfx_open(0) < 0) {
        printf("boxes: the screen is not to be had (run it on a console, not with &)\n");
        return 1;
    }
    gfx_inks(pens);
    p_home(".boxes");
    p_load(&come, 1);
    if (come < 1 || come > ROOMS)
        come = 1;
    room = p_option(argc, argv, 'l', come) - 1;
    if (room < 0 || room >= ROOMS)
        room = 0;
    if (room >= come)                   /* (whoever asks for a room may have it) */
        come = room + 1;
    enter();
    redraw();
    p_keys();
    for (;;) {
        if (gfx_wait())
            redraw();
        p_keys();
        if (hit(KEY_ESC, KEY_Q, KEY_ESC))
            break;
        d = !p_isdown ? -1 : down(KEY_UP, KEY_W, KEY_JOY_UP) ? 0 : down(KEY_DOWN, KEY_S, KEY_JOY_DOWN) ? 1
            : down(KEY_LEFT, KEY_A, KEY_JOY_LEFT) ? 2 : down(KEY_RIGHT, KEY_D, KEY_JOY_RIGHT) ? 3 : -1;
        if (d != was)
            held = 0;
        was = d;
        if (again(&held, d >= 0, 14, 5))
            walk(d);
        else if (hit(KEY_U, KEY_DEL, KEY_FIRE2))
            undo();
        else if (hit(KEY_R, KEY_R, KEY_R)) {
            enter();
            redraw();
        } else if (hit(KEY_N, KEY_N, KEY_N) && room + 1 < come) {
            room++;
            enter();
            redraw();
        } else if (hit(KEY_B, KEY_B, KEY_B) && room) {
            room--;
            enter();
            redraw();
        }
        if (!to_go) {
            solved++;
            if (!done())
                break;
            if (room + 1 < ROOMS)
                room++;
            enter();
            redraw();
        }
    }
    gfx_close();
    printf("boxes: room %d, %d solved; you may enter %u of %d\n", room + 1, solved, come, ROOMS);
    return 0;
}
