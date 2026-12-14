/* gfxcs.h - the C side of LinCPC.Graphics (LinCPC.Graphics.cs): what C# cannot say, a place
   inside an array (a frame of a sprite sheet). */
#include <gfx.h>

void gfxcs_blit(int at, char *src, int from, int w, int h)
{
    gfx_blit(at, src + from, w, h);
}

void gfxcs_blitm(int at, char *src, int from, int w, int h)
{
    gfx_blitm(at, src + from, w, h);
}

void gfxcs_save(int at, char *to, int from, int w, int h)
{
    gfx_save(at, to + from, w, h);
}

/* LinCPC.Graphics.Scene and Font: routines of the C library (sdk/lib/libc.asm) */
void gfx_scene(char *hdr, char *tiles, char *map, char *images, char *list, char *dirty, char *buf);
void gfx_glyphs(int at, char *hdr, char *font, char *text, int n, char *buf, int stride);

void gfxcs_scene(char *hdr, char *tiles, char *map, char *images, char *list, char *dirty, char *buf)
{
    gfx_scene(hdr, tiles, map, images, list, dirty, buf);
}

/* Keyboard.Read into 10 bytes (what is down) or 20 (and what was pressed): 1 if any of them is set */
int gfxcs_keys(char *keys, int n)
{
    char any = 0;
    gfx_keys(keys);
    if (n >= 20)
        gfx_press(keys + 10);
    else
        n = 10;
    while (n--)
        any |= *keys++;
    return any != 0;
}

void gfxcs_glyphs(int at, char *hdr, char *font, char *text, int from, int n, char *buf, int off, int stride)
{
    gfx_glyphs(at, hdr, font, text + from, n, buf + off, stride);
}

/* Rle.UnpackLine: one line of a run-length coded picture from src[at] into dst[to] (sdk/lib/libc.asm:
   gfx_unrle). Gives where the next line starts, -1 at the end of the picture, -2 if the line goes beyond
   src (n bytes) or dst (room). */
char *gfx_unrle(char *src, char *end, char *dst, int room);

int gfxcs_unrle(char *src, int at, int n, char *dst, int to, int room)
{
    char *r = gfx_unrle(src + at, src + n, dst + to, room);
    if (!r)
        return -1;
    if (r == (char *)1)
        return -2;
    return (int)(r - src);
}
