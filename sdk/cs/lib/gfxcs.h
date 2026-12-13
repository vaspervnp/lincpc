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
