/* board.h - a room of boxes on the screen: its squares, a step, a step back, and the rooms of a file
   (sdk/games/boxes.cpp plays them, sdk/games/boxedit.cpp makes them; plan items 224, 239).

   A file of rooms (.box) is text, as Sokoban's players write it: # a wall, $ a box, . a goal, * a box
   on one, @ the player, + the player on a goal, a space the floor; an empty line between two rooms.
   Lines before a room that begin with ; are its name ("; The cellar") and the fewest pushes that
   somebody has done it with ("; pushes 21"). A room has at most 20 squares across and 11 down: larger
   ones are passed over. */
#ifndef BOARD_H
#define BOARD_H
#include "../play.h"
#include "tiles.h"

enum { MW = 20, MH = 11, TOP = 16, MEMORY = 240, ALL = MW * MH };
enum { T_FLOOR, T_WALL, T_GOAL, T_BOX, T_HOME, T_MAN, T_NOTHING };

char pens[17] = { 0, 2, 14, 15, 24, 6, 26, 16, 18, 3, GFX_PASTEL_YELLOW, 0, 0, 0, 0, 0, GFX_BLACK };
int step[4] = { -MW, MW, -1, 1 };       /* up, down, left, right */

char ground[ALL];                       /* T_FLOOR, T_WALL, T_GOAL or T_NOTHING */
char box[ALL];                          /* one stands there */
char back[MEMORY];                      /* the last steps: the direction, +4 a box was pushed */
int nback, first_back;
int man, to_go, moves, pushes, room;    /* man -1: there is none; room: 0 on */
int fewest_;                            /* the pushes to be reached, 0: nobody knows */
char top_line[22], g_name[21];          /* the room's name */
char g_rows[(MW + 1) * MH + 1];         /* its text, / behind each row but the last */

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
    char t[24], *p;
    strcpy(t, "ROOM ");
    p = p_num(t + 5, room + 1, 2);
    strcpy(p, "  PUSH ");
    p = p_num(p + 7, pushes, 3);
    if (fewest_ && fewest_ < 100) {
        *p++ = '/';
        p = p_num(p, fewest_, 2);
    } else
        strcpy(p, "   ");
    p_line(top_line, 0, t, 10);
}

void build(const char *p)               /* the room is built, in the middle of the screen: _ is nothing */
{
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
    man = -1;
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

/* What is wrong with the room: 20 letters, or 0. What the player can come to is floor, the rest nothing: whoever draws a room
   draws its walls alone */
char w_text[21];

const char *wrong()
{
    int a, k, d, more, boxes = 0, goals = 0;
    if (man < 0)
        return "NO PLAYER YET";
    to_go = 0;
    for (a = 0; a < ALL; a++) {
        to_go += box[a] && ground[a] != T_GOAL;
        boxes += box[a];
        goals += ground[a] == T_GOAL;
        back[a] = 0;
    }
    if (!boxes)
        return "NO BOXES YET";
    if (boxes != goals) {
        p_num(w_text, boxes, 2);
        strcat(w_text, " BOXES,");
        p_num(w_text + 9, goals, 2);
        strcat(w_text, " GOALS");
        return w_text[0] == ' ' ? w_text + 1 : w_text;
    }
    back[man] = 1;
    do {
        more = 0;
        for (a = 0; a < ALL; a++) {
            if (back[a] != 1)
                continue;
            back[a] = 2;
            k = a % MW;
            if (!k || k == MW - 1 || a < MW || a >= ALL - MW)
                return "A WALL IS OPEN";
            for (d = 0; d < 4; d++)
                if (!back[a + step[d]] && ground[a + step[d]] != T_WALL) {
                    back[a + step[d]] = 1;
                    more = 1;
                }
        }
    } while (more);
    for (a = 0; a < ALL; a++)
        if (back[a]) {
            if (ground[a] == T_NOTHING)
                ground[a] = T_FLOOR;
        } else if (box[a] || ground[a] == T_GOAL)
            return "OUT OF REACH";
        else if (ground[a] == T_FLOOR)
            ground[a] = T_NOTHING;
    return to_go ? 0 : "IT IS DONE ALREADY";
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

int direction()                         /* the way that a key which is down asks for, -1: none */
{
    return !p_isdown ? -1 : down(KEY_UP, KEY_W, KEY_JOY_UP) ? 0 : down(KEY_DOWN, KEY_S, KEY_JOY_DOWN) ? 1
        : down(KEY_LEFT, KEY_A, KEY_JOY_LEFT) ? 2 : down(KEY_RIGHT, KEY_D, KEY_JOY_RIGHT) ? 3 : -1;
}

int held, was_way;

void steps()                            /* a frame of the game: a step, or one taken back */
{
    int d = direction();
    if (d != was_way)
        held = 0;
    was_way = d;
    if (again(&held, d >= 0, 14, 5))
        walk(d);
    else if (hit(KEY_U, KEY_DEL, KEY_FIRE2))
        undo();
}

/* ---- a file of rooms ---- */

unsigned f_from, f_to, f_size;          /* where the room is in the file, with the lines before it */
int f_n;                                /* the rooms that there are */

void row_end(char *l, int n, int *w)    /* a line of a room: its spaces at the end away; the widest */
{
    while (n && l[n - 1] == ' ')
        n--;
    l[n] = 0;
    if (n > *w)
        *w = n;
}

/* Room k of the file into g_rows, g_name and fewest_, and the rooms counted into f_n: 0, or -1: the file cannot be read,
   or has no room k (f_from and f_to are its end then) */
int file_room(const char *path, int k)
{
    char b[128], l[84];
    int fd = open(path, O_RDONLY, 0), n = 0, i = 0, len = 0, c, w = 0, h = 0, at = 0, few = 0, found = -1, row, j;
    unsigned pos = 0, line = 0, begin = 0;
    char name[21];
    f_n = 0;
    g_rows[0] = g_name[0] = name[0] = 0;
    fewest_ = 0;
    if (fd < 0)
        return -1;
    for (;;) {
        if (i == n) {
            n = read(fd, b, 128);
            i = 0;
        }
        c = n > 0 ? b[i++] : -1;
        if (c >= 0)
            pos++;
        if (c >= 0 && c != '\n') {
            if (c != '\r' && len < 83)
                l[len++] = c;
            continue;
        }
        l[len] = 0;                     /* a line is there. Is it one of a room? */
        row = 0;
        for (j = 0; j < len; j++)
            if (l[j] == '#')
                row = 1;
            else if (!strchr("@$.*+ _-", l[j])) {
                row = 0;
                break;
            }
        if (j < len)
            row = 0;
        if (row) {
            if (!h)
                at = 0;
            for (j = 0; j < len; j++)
                if (l[j] == '_' || l[j] == '-')
                    l[j] = ' ';
            row_end(l, len, &w);
            if (f_n == k && found < 0 && w <= MW && h < MH) {
                if (at)
                    g_rows[at++] = '/';
                strcpy(g_rows + at, l);
                at = strlen(g_rows);
            }
            h++;
        } else if (h) {                 /* the room is whole */
            if (w <= MW && h <= MH) {
                if (f_n == k) {
                    found = 0;
                    f_from = begin;
                    f_to = c < 0 && !len ? pos : line;
                    strcpy(g_name, name);
                    fewest_ = few;
                }
                f_n++;
            } else if (found < 0)
                g_rows[0] = 0;
            begin = line;
            h = w = few = at = 0;
            name[0] = 0;
        }
        if (l[0] == ';') {
            for (j = 1; l[j] == ' '; j++)
                ;
            if (!memcmp(l + j, "pushes ", 7))
                few = atoi(l + j + 7);
            else if (!name[0] && l[j]) {
                l[j + 20] = 0;
                strcpy(name, l + j);
            }
        }
        len = 0;
        line = pos;
        if (c < 0) {
            if (!h)
                break;
        }
    }
    close(fd);
    f_size = pos;
    if (found < 0)
        f_from = f_to = pos;
    return found;
}

/* The room as it was read, built: what is wrong with it, or 0 */
const char *file_build()
{
    char *p;
    for (p = g_rows; *p; p++)           /* (outside or floor: wrong() finds that out) */
        if (*p == ' ')
            *p = '_';
    build(g_rows);
    return wrong();
}
#endif
