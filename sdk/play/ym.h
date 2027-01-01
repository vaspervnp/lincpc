// ym.h - .ym files: what an AY or YM chip was told 50 times a second, as Leonard's ST-Sound has them (ymopen.cpp, plan item 238)
//
// YM3! and YM3b have the fourteen registers alone, a column each; YM5! and YM6! before them the numbers of frames and of the
// chip's clock, drums, the names; sixteen columns, or frame after frame. Nearly all of them come packed by LHA (lzh.h).
// The Atari's chip runs at 2 MHz and the Spectrum's at 1.77: chip.asm makes the periods those of the Amstrad's 1 MHz.
#ifndef PLAY_YM_H
#define PLAY_YM_H
#include "store.h"

enum { YM_HEAD, YM_DRUMS, YM_NAMES, YM_COLS, YM_LOOP, YM_FRAMES, YM_DONE };
int ym_state, ym_n;                     // where it is, and how many bytes of that there were
char ym_h[34];                          // the first bytes
int ym_v;                               // 3, 5, 6
int ym_cols;                            // columns: 14 or 16
int ym_col;
unsigned ym_k;                          // the frame of the column
int ym_drums;
long ym_skip;
long ym_size;                           // the file's bytes as they were
const char *ym_why;                     // it cannot be played, since

unsigned ym_word(const char *p) { return (unsigned)(p[0] & 255) << 8 | (p[1] & 255); }

void ym_ready()                         // the numbers are known: the columns come
{
    if (g_song.frames > ST_MOST)
        g_song.frames = ST_MOST;
    if (g_song.loop >= g_song.frames)
        g_song.loop = 0;
    ym_col = ym_k = 0;
    if (st_open() < 0)
        ym_why = "there is no memory";
}

unsigned ym_all;                        // the frames there are in the file

int ym_begin()                          // the first bytes are there: 0, or -1
{
    long v;
    ym_v = ym_h[2] - '0';
    g_song.clock = 1;
    g_song.hz = 50;
    g_song.loop = 0;
    if (!memcmp(ym_h, "YM3", 3) || !memcmp(ym_h, "YM2!", 4)) {
        ym_cols = 14;
        v = (ym_size - (ym_h[3] == 'b' ? 8 : 4)) / 14;
        ym_all = v > 65000 ? 65000 : v;
        g_song.frames = ym_all;
        ym_state = YM_COLS;
        ym_ready();
        return 0;
    }
    if (memcmp(ym_h, "YM5!LeOnArD!", 12) && memcmp(ym_h, "YM6!LeOnArD!", 12)) {
        ym_why = memcmp(ym_h, "YM", 2) ? "it is no song" : "a kind of .ym that is not known here";
        return -1;
    }
    if (ym_h[12] || ym_h[13]) {
        ym_why = "it is too long";
        return -1;
    }
    ym_all = ym_word(ym_h + 14);
    g_song.frames = ym_all;
    ym_cols = 16;
    ym_drums = ym_word(ym_h + 20);
    v = (long)ym_word(ym_h + 22) << 8 | (ym_h[24] & 255);       // (the clock / 256)
    g_song.clock = v > 7000 ? 1 : v < 4500 ? 0 : 2;            // 2 MHz; 1 MHz; 1.7734 MHz, the Spectrum's, and 1.75
    g_song.hz = ym_word(ym_h + 26);
    if (g_song.hz < 50 || g_song.hz > 400)
        g_song.hz = 50;
    g_song.loop = ym_word(ym_h + 30);
    ym_skip = ym_word(ym_h + 32);       // (more of the head, which nobody uses)
    ym_state = YM_DRUMS;
    ym_n = 4;                           // (the bytes of a drum's length: none to read before the first)
    return 0;
}

int ym_take(const char *p, int n)       // the next bytes of the file: not 0: enough
{
    int k;
    while (n > 0) {
        if (ym_state == YM_HEAD) {
            k = ym_n < 4 ? 4 : ym_h[2] < '5' ? 4 : 34;
            if (ym_n < k) {
                ym_h[ym_n++] = *p++;
                n--;
                continue;
            }
            if (ym_begin() < 0 || ym_why)
                return 1;
        } else if (ym_state == YM_DRUMS) {
            if (ym_skip) {
                k = ym_skip < n ? (int)ym_skip : n;
                ym_skip -= k;
                p += k;
                n -= k;
            } else if (!ym_drums) {
                ym_state = YM_NAMES;
                ym_n = ym_col = 0;
            } else {                    // a drum: four bytes, how long it is, and it
                if (ym_n == 4)
                    ym_n = 0;
                ym_h[ym_n++] = *p++;
                n--;
                if (ym_n == 4) {
                    ym_skip = (long)ym_word(ym_h) << 16 | ym_word(ym_h + 2);
                    ym_drums--;
                }
            }
        } else if (ym_state == YM_NAMES) {
            char c = *p++, *to = ym_col ? g_song.by : g_song.name;
            n--;                        // (the name, who made it, and a comment, which is passed over)
            if (c && ym_n < 47 && ym_col < 2)
                to[ym_n++] = c < 32 ? ' ' : c;
            if (!c) {
                ym_n = 0;
                if (++ym_col == 3) {
                    ym_state = ym_h[19] & 1 ? YM_COLS : YM_FRAMES;
                    ym_ready();
                }
            }
        } else if (ym_state == YM_COLS) {
            unsigned all = ym_all - ym_k;
            k = all < (unsigned)n ? (int)all : n;
            if (ym_col < ST_REGS && ym_k < g_song.frames)
                st_values(p, g_song.frames - ym_k < (unsigned)k ? (int)(g_song.frames - ym_k) : k);
            ym_k += k;
            p += k;
            n -= k;
            if (ym_k == ym_all) {
                ym_k = 0;
                if (ym_col < ST_REGS)
                    st_out();
                if (++ym_col == ST_REGS || st_full) {
                    ym_n = 0;
                    ym_state = ym_h[3] == 'b' && !st_full ? YM_LOOP : YM_DONE;
                    if (ym_state == YM_DONE)
                        return 1;       // (two more columns, and "End!": nobody needs them)
                }
            }
        } else if (ym_state == YM_LOOP) {       // YM3b: four bytes, the frame that it goes round to
            ym_h[4 + ym_n++] = *p++;
            n--;
            if (ym_n == 4) {
                g_song.loop = ym_word(ym_h + 6);
                if (g_song.loop >= g_song.frames)
                    g_song.loop = 0;
                ym_state = YM_DONE;
                return 1;
            }
        } else {
            if (ym_state == YM_FRAMES)
                ym_why = "its registers are not in columns";
            return 1;
        }
    }
    return 0;
}
#endif
