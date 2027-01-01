/* boxes.cpp - push the boxes home: a puzzle in Mode 0 (plan item 224; gfx.h, docs/GAMES.md).

       tools/lcc.py sdk/games/boxes.cpp -o BOXES --pages 11 --small

       boxes [-l ROOM] [FILE.box]

   Every box has to stand on one of the marked places. A box can be pushed, never pulled, and only
   one at a time. The cursor keys, W A S D or the joystick walk; U takes a step back (240 of them
   are remembered), R begins the room again, N and B go to the next and to the one before, as far as
   you have come; ESC ends the game. ~/.boxes remembers how far that is. With a file it is the file's
   rooms (boxes/board.h says how they are written; boxedit makes them), and all of them are open.

   The rooms are sdk/games/boxes/rooms.h, made by make.py beside it, which has solved every one of
   them: the number behind PUSH is the fewest there can be. The pictures are tiles.png, made into
   tiles.h by tools/mksprite.py. */
#include "boxes/board.h"
#include "boxes/rooms.h"

unsigned come;                          /* the rooms that may be entered */
int all = ROOMS;                        /* rooms there are */
const char *g_file, *g_wrong;           /* the file they come from; what keeps this one from being played */

void enter()
{
    g_wrong = 0;
    if (g_file) {
        if (file_room(g_file, room) < 0)
            g_wrong = "IT IS GONE";
        else
            g_wrong = file_build();
    } else {
        fewest_ = fewest[room];
        build(rooms[room]);
    }
}

void redraw()
{
    int i;
    gfx_fill(gfx_at(0, 0), 0, 80, 200);
    top_line[0] = 0;
    numbers();
    for (i = 0; i < ALL; i++)
        if (ground[i] != T_NOTHING)
            tile(i);
    if (g_wrong)
        p_text(0, 192, g_wrong, 6);
    else
        p_text(0, 192, g_file && g_name[0] ? g_name : "U BACK R AGAIN N B", 2);
}

int done()                              /* a room is finished: 1 to go on, 0 to stop */
{
    int i;
    for (i = 0; i < 5; i++)
        p_note(0, snd_pitch(5, i * 3), 12, 0, 6, 0);
    if (!g_file && room + 2 > come && come < ROOMS) {
        come = room + 2;
        p_save(&come, 1);
    }
    p_text(0, 192, room + 1 < all ? "    WELL DONE       " : "    THAT WAS ALL    ", 6);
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
    int solved = 0, i;
    for (i = 1; i < argc; i++)
        if (argv[i][0] != '-' && argv[i - 1][0] != '-')
            g_file = argv[i];
    if (g_file) {
        file_room(g_file, 0);
        all = f_n;
        if (!all) {
            printf("boxes: %s has no rooms (boxedit makes them)\n", g_file);
            return 1;
        }
    }
    if (gfx_open(0) < 0) {
        printf("boxes: the screen is not to be had (run it on a console, not with &)\n");
        return 1;
    }
    gfx_inks(pens);
    if (g_file)
        come = all;
    else {
        p_home(".boxes");
        p_load(&come, 1);
        if (come < 1 || come > ROOMS)
            come = 1;
    }
    room = p_option(argc, argv, 'l', g_file ? 1 : come) - 1;
    if (room < 0 || room >= all)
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
        if (hit(KEY_R, KEY_R, KEY_R)) {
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
        } else if (!g_wrong)
            steps();
        if (!to_go && !g_wrong) {
            solved++;
            if (!done())
                break;
            if (room + 1 < all)
                room++;
            enter();
            redraw();
        }
    }
    gfx_close();
    if (g_file)
        printf("boxes: room %d of %d, %d solved\n", room + 1, all, solved);
    else
        printf("boxes: room %d, %d solved; you may enter %u of %d\n", room + 1, solved, come, ROOMS);
    return 0;
}
