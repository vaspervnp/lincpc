// scr.h - CPC screens in files (.scr) and the colours they bring (paint.cpp, scrview.cpp; plan items 199, 200)
//
// The file: the 16384 bytes of the screen's memory, behind an AMSDOS header or not. In the bytes that
// no line of the screen uses, from SCR_SPARE on: the mode, the colours of the 16 pens, "LCP".
#ifndef DESK_SCR_H
#define DESK_SCR_H
#include <gfx.h>
#include "util.h"

enum { SCR_SPARE = 2000 };              // a screen's 2048 bytes hold 25 lines of 80: 48 are left
#define SCR_TMP "/tmp/.paint.scr"       // Paint's picture for the whole screen (scrview), and back

// the colours a picture starts with: pens 0 to 3 are the desktop's own, which Settings has; 4 to 15
// (Mode 0's) whites, reds, yellows, greens, blues
const char scr_ink0[12] = {GFX_BRIGHT_WHITE, GFX_WHITE, GFX_BRIGHT_RED, GFX_RED, GFX_PINK, GFX_BRIGHT_YELLOW,
                           GFX_YELLOW, GFX_GREEN, GFX_BRIGHT_GREEN, GFX_SKY_BLUE, GFX_BLUE, GFX_MAGENTA};

const char *scr_colour[27] = {"Black", "Blue", "Bright blue", "Red", "Magenta", "Mauve", "Bright red",
    "Purple", "Br. magenta", "Green", "Cyan", "Sky blue", "Yellow", "White", "Pastel blue", "Orange",
    "Pink", "Pastel mag.", "Br. green", "Sea green", "Bright cyan", "Lime", "Pastel green",
    "Pastel cyan", "Br. yellow", "Pastel yel.", "Bright white"};

void scr_desk(char *ink)                // the desktop's four, from ~/.deskrc
{
    char p[64];
    ink[0] = GFX_PASTEL_YELLOW;
    ink[1] = GFX_BLACK;
    ink[2] = GFX_ORANGE;
    ink[3] = GFX_BRIGHT_BLUE;
    u_home(p);
    strcat(p, "/.deskrc");
    int fd = open(p, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, u_buf, 200);
    if (fd >= 0)
        close(fd);
    u_buf[n > 0 ? n : 0] = 0;
    if (memcmp(u_buf, "pens ", 5))
        return;
    const char *q = u_buf + 5;
    for (int k = 0; k < 4 && *q >= '0' && *q <= '9'; k++) {
        ink[k] = atoi(q);
        while (*q >= '0' && *q <= '9')
            q++;
        while (*q == ' ')
            q++;
    }
}

int scr_at;                             // where the screen begins in the file that scr_open opened

// a screen file: its descriptor at the first byte of the screen, or -1; the mode it says and its
// pens' colours in ink, *mode -1 when it says none
int scr_open(const char *path, int *mode, char *ink)
{
    int fd = open(path, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, u_buf, 128), sum = 0;
    if (n < 128) {
        if (fd >= 0)
            close(fd);
        return -1;
    }
    for (int k = 0; k < 67; k++)
        sum += u_buf[k];
    scr_at = sum && *(int *)(u_buf + 67) == sum ? 128 : 0;      // (an AMSDOS header)
    *mode = -1;
    if (lseek(fd, scr_at + 16000) < 0 || read(fd, u_buf, 1) != 1) {     // (no whole screen)
        close(fd);
        return -1;
    }
    lseek(fd, scr_at + SCR_SPARE);
    if (read(fd, u_buf, 20) == 20 && !memcmp(u_buf + 17, "LCP", 3) && u_buf[0] < 3) {
        *mode = u_buf[0];
        memcpy(ink, u_buf + 1, 16);
    }
    lseek(fd, scr_at);
    return fd;
}
#endif
