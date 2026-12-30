// hwkeys.cpp - every key of the keyboard, and the joystick
#include "hw.h"
#define GFX_NO_PLOT
#include <gfx.h>

const char *g_names =
    "up right down f9 f6 f3 Enter f. left Copy f7 f8 f5 f1 f2 f0 Clr [ Retrn ] f4 Shift \\ Ctrl "
    "^ - @ P ; : / . 0 9 O I L K M , 8 7 U Y H J N Space 6 5 R T G F B V 4 3 E W S D C X "
    "1 2 Esc Q Tab A Caps Z joy-U joy-D joy-L joy-R fire2 fire1 . Del ";
char g_word[8];
char g_seen[80];

const char *word_of(int k)              // the name of key k
{
    const char *p = g_names;
    int i = 0;
    while (k--) {
        while (*p++ != ' ')
            ;
    }
    while (*p != ' ')
        g_word[i++] = *p++;
    g_word[i] = 0;
    return g_word;
}

int place(int k)
{
    return gfx_at((k & 7) * 10, 40 + (k >> 3) * 12);
}

int joy(int k)
{
    return k >= 72 && k < 79;
}

int main(int argc, char **argv)
{
    char keys[10], pens[17];
    int k, left = 73, sticks = 0, idle = 0, any = 0;
    begin(argc, argv, "keys", "press every key once, and move the joystick");
    msleep(1200);
    if (gfx_open(1) < 0) {
        badno("the screen in Mode 1");
        done(HW_BAD);
    }
    memset(pens, 0, 17);
    pens[1] = GFX_BRIGHT_WHITE;
    pens[2] = GFX_BRIGHT_YELLOW;
    pens[3] = GFX_GREEN;
    gfx_inks(pens);
    gfx_text(1, gfx_at(0, 0), "Press every key once, and move the", 1, 0);
    gfx_text(1, gfx_at(0, 10), "joystick. What was seen turns green.", 1, 0);
    gfx_text(1, gfx_at(0, 180), "It ends by itself 15 seconds after", 1, 0);
    gfx_text(1, gfx_at(0, 190), "the last new one.", 1, 0);
    for (k = 0; k < 80; k++)
        if (k != 78)
            gfx_text(1, place(k), word_of(k), 2, 0);
    while (left && idle < (any ? 750 : 2000)) {
        gfx_wait();
        gfx_press(keys);
        idle++;
        for (k = 0; k < 10; k++)
            if (keys[k])
                break;
        if (k == 10)
            continue;
        for (k = k << 3; k < 80; k++)
            if (gfx_key(keys, k) && !g_seen[k] && k != 78) {
                g_seen[k] = 1;
                any = 1;
                idle = 0;
                if (joy(k))
                    sticks++;
                else
                    left--;
                gfx_text(1, place(k), word_of(k), 3, 0);
            }
    }
    gfx_close();
    scr("\n");
    if (!any)
        done(HW_MUTE);
    if (left) {
        say("  keys not seen:");
        for (k = 0; k < 80; k++)
            if (!g_seen[k] && !joy(k)) {
                say(" ");
                say(word_of(k));
            }
        say("\n");
    } else
        say("  all 73 keys\n");
    say("  the joystick: ");
    num(sticks);
    say(" of its 6 contacts\n");
    done(left ? HW_MUTE : HW_OK);
    return 0;
}
