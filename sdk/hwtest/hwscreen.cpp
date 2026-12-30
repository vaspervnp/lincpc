// hwscreen.cpp - the screen in Modes 0 and 1: the 27 colours, and the picture moved by the CRTC
#include "hw.h"
#define GFX_NO_PLOT
#include <gfx.h>

const char *g_q = "Y yes   N no";
char g_k[10];

int answer(int moves)                   // 1 yes, 0 no, -1 nobody (a minute); the picture may move meanwhile
{
    int at = 0, r = -1, n;
    gfx_press(g_k);
    for (n = 0; n < 3000 && r < 0; n++) {
        gfx_wait();
        if (moves)
            gfx_scroll(at = (at + 2) & 2047);
        gfx_press(g_k);
        if (gfx_key(g_k, KEY_Y))
            r = 1;
        if (gfx_key(g_k, KEY_N))
            r = 0;
        if (gfx_key(g_k, KEY_SPACE))
            break;
    }
    if (moves)
        gfx_scroll(0);
    return r;
}

void bars(int first)                    // sixteen bars, five bytes each, colours first and up
{
    char pens[17];
    int i;
    for (i = 0; i < 16; i++)
        pens[i] = first + i;
    pens[0] = 0;
    pens[15] = 26;
    pens[16] = 0;
    gfx_inks(pens);
    for (i = 0; i < 16; i++)
        gfx_fill(gfx_at(i * 5, 0), gfx_pen(0, i), 5, 136);
}

void result(const char *what, int r)
{
    say("  ");
    say(what);
    say(r < 0 ? ": -\n" : r ? ": right\n" : ": WRONG\n");
    if (r == 0)
        h_bad++;
}

int main(int argc, char **argv)
{
    char pens[17];
    int a, b, c, d, i;
    begin(argc, argv, "screen", "colours and movement: look, and answer with Y or N");
    msleep(1500);
    if (gfx_open(0) < 0) {
        badno("the screen in Mode 0");
        done(HW_BAD);
    }
    bars(0);
    gfx_text(0, gfx_at(0, 144), "Black, white, and", 15, 0);
    gfx_text(0, gfx_at(0, 154), "14 colours between?", 15, 0);
    gfx_text(0, gfx_at(0, 172), g_q, 15, 0);
    a = answer(0);
    bars(11);
    b = a < 0 ? -1 : answer(0);
    gfx_close();
    if (gfx_open(1) < 0) {
        badno("the screen in Mode 1");
        done(HW_BAD);
    }
    memset(pens, 0, 17);
    pens[1] = GFX_BRIGHT_WHITE;
    pens[2] = GFX_BRIGHT_RED;
    pens[3] = GFX_BRIGHT_BLUE;
    gfx_inks(pens);
    for (i = 0; i < 4; i++)
        gfx_fill(gfx_at(i * 20, 0), gfx_pen(1, i), 20, 80);
    gfx_text(1, gfx_at(0, 100), "Black, white, red, blue?", 1, 0);
    gfx_text(1, gfx_at(0, 172), g_q, 1, 0);
    c = a < 0 ? -1 : answer(0);
    gfx_text(1, gfx_at(0, 100), "Does it move evenly to the left,", 1, 0);
    gfx_text(1, gfx_at(0, 110), "without jumps or torn lines?", 1, 0);
    d = c < 0 ? -1 : answer(1);
    gfx_close();
    scr("\n");
    result("colours 0 to 14, Mode 0", a);
    result("colours 11 to 26, Mode 0", b);
    result("four colours, Mode 1", c);
    result("the picture moved by the CRTC", d);
    done(d < 0 ? HW_MUTE : HW_OK);
    return 0;
}
