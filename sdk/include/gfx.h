/* LinCPC SDK - gfx.h: the whole screen for a program of its own, in Mode 0, 1 or 2 (games).

   The program in the foreground of the console on the screen takes it, draws, and gives it
   back; LinCPC is in Mode 2 again with the console's text as it was, also when the program
   fails or the user switches consoles (gamemodes.md, docs/GAMES.md).

       char pens[17] = {GFX_BLACK, GFX_BRIGHT_YELLOW, GFX_BRIGHT_CYAN, GFX_BRIGHT_RED, ...};
       gfx_open(1);                                // Mode 1: 320 x 200, 4 pens
       gfx_inks(pens);
       gfx_text(1, gfx_at(0, 0), "SCORE 120", 3, 0);
       for (;;) {
           if (gfx_wait())                         // the next frame; 1: the screen was lost, redraw
               redraw();
           gfx_keys(keys);
           if (gfx_key(keys, KEY_ESC)) break;
           gfx_blitm(gfx_at(x, y), ship, 4, 16);   // a sprite: 4 bytes wide, 16 lines
       }
       gfx_close();

   The screen is 80 bytes wide and 200 lines high in every mode: a byte holds 2 pixels in Mode 0
   (16 pens), 4 in Mode 1 (4 pens), 8 in Mode 2 (2 pens). A place on it is an offset, gfx_at(x, y)
   with x in bytes and y in lines. Sprites for gfx_blitm are pairs of bytes, the mask (1: keep the
   screen's bit) and the picture; tools/mksprite.py makes them from a PNG.
   A line is at most 80 bytes wide. Not in the programs of cc. */
#ifndef GFX_H
#define GFX_H

int gfx_open(int mode);                 /* 0, or -1: ENOTTY (not in the foreground of the console on the
                                           screen), EBUSY (another program holds it), EINVAL */
int gfx_close(void);
int gfx_inks(const char *pens);         /* 17 colours 0-26 (GFX_BLACK ...): pens 0-15, then the border */
int gfx_wait(void);                     /* sleep until the next frame (a 50th of a second); while the user is
                                           on another console, until he comes back. 1: the screen is blank
                                           again (it was lost): draw it all */
int gfx_press(char *keys);              /* 10 bytes: a bit for each key that went down since the last call,
                                           however short (a press, a second one, not a key held down) */
int gfx_keys(char *matrix);             /* 10 bytes: a bit for each key that is down (gfx_key) */
int gfx_scroll(int offset);             /* where the picture starts, 0-2047, even: hardware scrolling */
int gfx_state(void);                    /* 0 the picture is shown, 1 the user is elsewhere, 2 not this program's */
int gfx_mouse(int *m);                  /* the mouse since the last call: m[0] counts across (+ right), m[1] up,
                                           m[2] the buttons now (1 left, 2 right), and in its high byte every
                                           button that was down since the last call (a click between two looks) */
void gfx_blit(int at, const char *src, int w, int h);  /* w bytes by h lines from src to the screen */
void gfx_blitm(int at, const char *src, int w, int h); /* the same through a mask: pairs of bytes */
void gfx_save(int at, char *to, int w, int h);          /* the screen to memory: what is under a sprite */
void gfx_fill(int at, int byte, int w, int h);          /* a rectangle of one byte (gfx_pen gives it) */
void gfx_copy(int at, int from, int w, int h);          /* screen to screen */

enum {                                  /* the 27 colours (the firmware's numbers) */
    GFX_BLACK, GFX_BLUE, GFX_BRIGHT_BLUE, GFX_RED, GFX_MAGENTA, GFX_MAUVE, GFX_BRIGHT_RED, GFX_PURPLE,
    GFX_BRIGHT_MAGENTA, GFX_GREEN, GFX_CYAN, GFX_SKY_BLUE, GFX_YELLOW, GFX_WHITE, GFX_PASTEL_BLUE,
    GFX_ORANGE, GFX_PINK, GFX_PASTEL_MAGENTA, GFX_BRIGHT_GREEN, GFX_SEA_GREEN, GFX_BRIGHT_CYAN, GFX_LIME,
    GFX_PASTEL_GREEN, GFX_PASTEL_CYAN, GFX_BRIGHT_YELLOW, GFX_PASTEL_YELLOW, GFX_BRIGHT_WHITE
};

enum {                                  /* keys for gfx_key: the CPC's key numbers */
    KEY_UP = 0, KEY_RIGHT = 1, KEY_DOWN = 2, KEY_ENTER = 6, KEY_LEFT = 8, KEY_COPY = 9, KEY_CLR = 16,
    KEY_RETURN = 18, KEY_SHIFT = 21, KEY_CTRL = 23, KEY_P = 27, KEY_0 = 32, KEY_9 = 33, KEY_O = 34,
    KEY_I = 35, KEY_L = 36, KEY_K = 37, KEY_M = 38, KEY_8 = 40, KEY_7 = 41, KEY_U = 42, KEY_Y = 43,
    KEY_H = 44, KEY_J = 45, KEY_N = 46, KEY_SPACE = 47, KEY_6 = 48, KEY_5 = 49, KEY_R = 50, KEY_T = 51,
    KEY_G = 52, KEY_F = 53, KEY_B = 54, KEY_V = 55, KEY_4 = 56, KEY_3 = 57, KEY_E = 58, KEY_W = 59,
    KEY_S = 60, KEY_D = 61, KEY_C = 62, KEY_X = 63, KEY_1 = 64, KEY_2 = 65, KEY_ESC = 66, KEY_Q = 67,
    KEY_TAB = 68, KEY_A = 69, KEY_CAPS = 70, KEY_Z = 71, KEY_JOY_UP = 72, KEY_JOY_DOWN = 73,
    KEY_JOY_LEFT = 74, KEY_JOY_RIGHT = 75, KEY_FIRE2 = 76, KEY_FIRE1 = 77, KEY_DEL = 79
};

int gfx_at(int x, int y)                /* the offset of byte x (0-79) of line y (0-199) */
{
    return ((y & 7) << 11) + (y >> 3) * 80 + x;
}

int gfx_key(const char *matrix, int key)        /* is that key down? (after gfx_keys) */
{
    return (matrix[key >> 3] >> (key & 7)) & 1;
}

int gfx_bit(int mode, int n, int pen)   /* the bits of pixel n of a byte (0 first) in that pen */
{
    int b = 0;
    if (mode == 1) {
        if (pen & 1)
            b = b | (128 >> n);
        if (pen & 2)
            b = b | (8 >> n);
    } else if (mode == 0) {
        if (pen & 1)
            b = b | (128 >> n);
        if (pen & 2)
            b = b | (8 >> n);
        if (pen & 4)
            b = b | (32 >> n);
        if (pen & 8)
            b = b | (2 >> n);
    } else if (pen & 1)
        b = 128 >> n;
    return b;
}

int gfx_pen(int mode, int pen)          /* a byte all of whose pixels are that pen */
{
    int i, b = 0, n = mode == 0 ? 2 : mode == 1 ? 4 : 8;
    for (i = 0; i < n; i++)
        b = b | gfx_bit(mode, i, pen);
    return b;
}

#ifndef GFX_NO_PLOT                     /* (a program short of room says so) */
void gfx_plot(int mode, int x, int y, int pen)  /* one pixel: x in pixels (slow; for what is no sprite) */
{
    char b[1];
    int n = mode == 0 ? 2 : mode == 1 ? 4 : 8;
    int at = gfx_at(x / n, y);
    gfx_save(at, b, 1, 1);
    b[0] = (b[0] & ~gfx_bit(mode, x % n, 15)) | gfx_bit(mode, x % n, pen);
    gfx_blit(at, b, 1, 1);
}
#endif

/* text in the system's 8x8 font: at = gfx_at(x, y), a character is 4 bytes wide in Mode 0, 2 in
   Mode 1, 1 in Mode 2 (20, 40 or 80 to a line); pen on paper */
void gfx_text(int mode, int at, const char *s, int pen, int paper)
{
    char cell[32];
    const char *glyph;
    int w = mode == 0 ? 4 : mode == 1 ? 2 : 1;
    int ppb = 8 / w;
    int row, col, i, c, bits, b;
    for (; *s; s++) {
        c = *s & 255;
        if (c > 127)
            c = '?';
        glyph = (const char *)(0x3C00 + c * 8);
        for (row = 0; row < 8; row++) {
            bits = glyph[row] & 255;
            for (col = 0; col < w; col++) {
                b = 0;
                for (i = 0; i < ppb; i++)
                    b = b | gfx_bit(mode, i, (bits & (128 >> (col * ppb + i))) ? pen : paper);
                cell[row * w + col] = b;
            }
        }
        gfx_blit(at, cell, w, 8);
        at = at + w;
    }
}

#endif
