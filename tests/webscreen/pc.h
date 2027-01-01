/* pc.h - webscreen (sdk/webscreen) on the PC, for tests/webscreen.py: a screen out of a file (WEBSCREEN_RAM: what is
   shown, whether a program draws, the mode, the scroll in two bytes, 17 inks, 16384 bytes), and what is typed, pressed
   and moved written to another (WEBSCREEN_LOG) */
#include "../webshare/pc.h"
#include "../../sdk/mcp/screen.h"
static unsigned char g_f[22 + 16384];
#define g_ram (g_f + 22)
static int scrolled() { return g_f[3] | g_f[4] << 8; }
static void note(const char *what, int a, int b, int c)
{
    FILE *f = fopen(getenv("WEBSCREEN_LOG"), "a");
    fprintf(f, "%s %d %d %d\n", what, a, b, c);
    fclose(f);
}
static void pf_screen(Screen *s)
{
    FILE *f = fopen(getenv("WEBSCREEN_RAM"), "rb");
    if (f) {
        if (fread(g_f, 1, sizeof g_f, f) != sizeof g_f)
            note("short", 0, 0, 0);
        fclose(f);
    }
    s->shown = g_f[0];
    s->drawn = g_f[1];
    s->mode = g_f[2];
    memcpy(s->ink, g_f + 5, 17);
}
static int pf_type(int c) { note("type", c, 0, 0); return 0; }
static void pf_key(const char *down, int key, int mods)
{
    int bits = 0, i, last = 0;
    for (i = 0; i < 80; i++)
        if (down[i >> 3] >> (i & 7) & 1) {
            bits++;
            last = i;
        }
    note("key", key, mods, bits * 100 + last);
}
static int pf_pointer(int *x, int *y) { *x = *y = 0; return g_f[1] ? 1 : 0; }
static int pf_mouse(int dx, int dy, int buttons) { note("mouse", dx, dy, buttons); return 0; }
static long jiffies() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 200 + t.tv_nsec / 5000000; }   /* (four times as fast) */
#define geteuid() 0
