// hwmouse.cpp - the SYMBiFACE II's mouse: two ways, two buttons
#include "hw.h"
#define GFX_NO_PLOT
#include <gfx.h>

int main(int argc, char **argv)
{
    int m[3], right = 0, up = 0, buttons = 0, n, shown = -1;
    long end;
    char pens[17], b[64];
    begin(argc, argv, "mouse", "the SYMBiFACE II's mouse");
    sysinfo(SI_HW, 0, b);
    if (!b[2]) {
        say("  none here\n");
        done(HW_SKIP);
    }
    if (gfx_open(1) < 0) {
        badno("the screen in Mode 1");
        done(HW_BAD);
    }
    memset(pens, 0, 17);
    pens[1] = GFX_BRIGHT_WHITE;
    pens[2] = GFX_BRIGHT_YELLOW;
    gfx_inks(pens);
    gfx_text(1, gfx_at(0, 40), "Move the mouse to the right,", 1, 0);
    gfx_text(1, gfx_at(0, 52), "then away from you, then press its", 1, 0);
    gfx_text(1, gfx_at(0, 64), "left and its right button.", 1, 0);
    gfx_mouse(m);
    for (end = jiffies() + 40 * HZ; jiffies() < end && (right < 80 || up < 80 || buttons != 3);) {
        gfx_wait();
        gfx_mouse(m);
        right += m[0];
        up += m[1];
        if (right < 0)
            right = 0;
        if (up < 0)
            up = 0;
        buttons |= (m[2] | m[2] >> 8) & 3;
        n = (right < 80) | (up < 80) << 1 | buttons << 2;
        if (n == shown)
            continue;
        shown = n;
        gfx_text(1, gfx_at(0, 90), right < 80 ? "right  " : "       ", 2, 0);
        gfx_text(1, gfx_at(14, 90), up < 80 ? "away  " : "      ", 2, 0);
        gfx_text(1, gfx_at(26, 90), buttons & 1 ? "     " : "left ", 2, 0);
        gfx_text(1, gfx_at(36, 90), buttons & 2 ? "      " : "right ", 2, 0);
    }
    gfx_close();
    if (right >= 80 && up >= 80 && buttons == 3)
        say("  both ways and both buttons\n");
    else {
        say("  not seen:");
        say(right < 80 ? " right" : "");
        say(up < 80 ? " away" : "");
        say(buttons & 1 ? "" : " left-button");
        say(buttons & 2 ? "" : " right-button");
        say("\n");
    }
    if (right < 80 && up < 80 && !buttons)
        done(HW_MUTE);
    if (right < 80 || up < 80 || buttons != 3)
        h_bad++;
    done(HW_OK);
    return 0;
}
