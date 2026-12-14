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

void gfxcs_keys(char *keys)             /* Keyboard.Read into 20 bytes: what is down, what was pressed */
{
    gfx_keys(keys);
    gfx_press(keys + 10);
}

void gfxcs_glyphs(int at, char *hdr, char *font, char *text, int from, int n, char *buf, int off, int stride)
{
    gfx_glyphs(at, hdr, font, text + from, n, buf + off, stride);
}
