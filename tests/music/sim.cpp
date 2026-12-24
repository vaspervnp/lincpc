// sim.cpp SONG FRAMES [LATE [EFFECT]] - sdk/include/music.h on the PC, over a model of the system's note
// queues (src/low/snd.asm, src/k2/snd.asm): the chip after each frame, a line of nine numbers, for each
// channel the period (0: no tone), the noise's period (0: none), the volume. LATE: at frame 100 the
// program does nothing for so many frames. EFFECT: at that frame an effect on channel C.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

long g_now = 1000;
long jiffies(void) { return g_now; }
#include <music.h>

struct Note { int per, noise, vol, step, frames, slide; };
struct Chan { Note q[8]; int n; Note p; int count, left; } g_c[3];

int snd_play(int ch, const char *b, int n)
{
    int k = 0;
    for (; k < n && g_c[ch].n < 8; k++, b += 6) {
        Note &t = g_c[ch].q[g_c[ch].n++];
        t.per = b[0] | b[1] << 8;
        t.noise = b[2];
        t.vol = b[3] & 15;
        t.step = b[3] >> 4;
        t.frames = b[4] ? b[4] : 1;
        t.slide = (signed char)b[5];
    }
    return k;
}

int snd_stop(int m)
{
    for (int k = 0; k < 3; k++)
        if (m >> k & 1)
            g_c[k].n = g_c[k].left = 0;
    return 0;
}
int snd_busy(int ch) { return g_c[ch].n + (g_c[ch].left > 0); }
int snd_close(void) { return snd_stop(7); }

void tick()                             // a 50th: what the chip has, then every channel a frame on
{
    for (int k = 0; k < 3; k++) {
        Chan &c = g_c[k];
        if (!c.left && c.n) {
            c.p = c.q[0];
            memmove(c.q, c.q + 1, 7 * sizeof(Note));
            c.n--;
            c.count = c.p.step;
            c.left = c.p.frames;
        }
        printf("%d %d %d ", c.left ? c.p.per : 0, c.left ? c.p.noise : 0, c.left ? c.p.vol : 0);
        if (c.left) {
            c.left--;
            if (c.p.slide) {
                c.p.per += c.p.slide;
                if (c.p.per < 1) c.p.per = 1;
                if (c.p.per > 4095) c.p.per = 4095;
            }
            if (c.p.step && !--c.count) {
                c.count = c.p.step;
                if (c.p.vol) c.p.vol--;
            }
        }
    }
    printf("\n");
    g_now++;
}

int main(int argc, char **argv)
{
    static char song[70000], bang[12];
    FILE *f = fopen(argv[1], "rb");
    fread(song, 1, sizeof song, f);
    int frames = atoi(argv[2]), late = argc > 3 ? atoi(argv[3]) : 0, fx = argc > 4 ? atoi(argv[4]) : -1, more = 1;
    if (mus_open(song) < 0)
        return 1;
    mus_start(0, 0);
    for (int k = 0; k < frames && (more || k < 10); k++) {
        if (k == fx) {
            snd_note(bang, 300, 7, 15, 0, 10, 20);
            snd_note(bang + 6, 0, 20, 10, 2, 15, 0);
            mus_effect(2, bang, 2);
        }
        if (!(late && k >= 100 && k < 100 + late))
            more = mus_poll();
        tick();
    }
    fprintf(stderr, "%d\n", mus_where());
    return 0;
}
