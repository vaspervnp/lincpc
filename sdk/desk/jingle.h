/* jingle.h - the sounds of the desktop's start (plan item 180)

   The one that ~/.deskrc names, "sound N" (1 to NJINGLE; 0, or no such line: none), is heard
   while the desktop loads: startx runs "desksettings -s" for it. Settings has a button that
   chooses it, and plays what is chosen.
   A tune is some notes on channel A and some on channel B, queued at once (a channel's queue
   holds 8) and played by the system: snd.h. The program that queued it gives the sound back
   when it is over (jingle_over, then snd_close): the sound is one program's at a time. */
#ifndef DESK_JINGLE_H
#define DESK_JINGLE_H
#include <snd.h>

enum { NJINGLE = 4 };
const char *jingle_name[NJINGLE + 1] = {"none", "Chime", "Fanfare", "Rise", "Beeps"};

/* For each tune: how many notes channel A has, the notes, how many channel B has, its notes. A
   note is three bytes: octave * 16 + semitone (C is 0; 255: a rest), how many frames it lasts
   (50 a second), volume * 16 + how fast it fades (0: not; n: a step quieter every n frames). */
const unsigned char jingle_notes[] = {
    /* Chime: a bell's arpeggio in C */
    4, 0x50, 8, 0xD3, 0x54, 8, 0xD3, 0x57, 8, 0xD3, 0x60, 44, 0xD4,
    1, 0x40, 64, 0x96,
    /* Fanfare: three short, one long, and up */
    6, 0x47, 6, 0xD2, 0x47, 6, 0xD2, 0x47, 6, 0xD2, 0x50, 18, 0xD6, 0x54, 6, 0xD2, 0x57, 36, 0xD4,
    4, 0x40, 18, 0x90, 0x44, 18, 0x90, 0x47, 6, 0x90, 0x40, 36, 0x94,
    /* Rise: up the five notes, over a low one */
    8, 0x40, 4, 0xC0, 0x42, 4, 0xC0, 0x44, 4, 0xC0, 0x47, 4, 0xC0, 0x49, 4, 0xC0, 0x50, 4, 0xC0,
       0x52, 4, 0xC0, 0x54, 36, 0xD4,
    1, 0x37, 60, 0x88,
    /* Beeps: two short ones and a higher one */
    5, 0x59, 5, 0xD0, 255, 3, 0, 0x59, 5, 0xD0, 255, 3, 0, 0x64, 14, 0xD3,
    0,
};

void jingle_play(int n)                 /* tune n, 1 to NJINGLE: queued, and the system plays it */
{
    const unsigned char *p = jingle_notes;
    char q[8 * 6];
    if (n < 1 || n > NJINGLE)
        return;
    for (int t = 1; t <= n; t++)
        for (int ch = 0; ch < 2; ch++) {
            int k = *p++;
            if (t == n) {
                for (int i = 0; i < k; i++) {
                    int v = p[3 * i];
                    snd_note(q + 6 * i, v == 255 ? 0 : snd_pitch(v >> 4, v & 15), 0, p[3 * i + 2] >> 4,
                             p[3 * i + 2] & 15, p[3 * i + 1], 0);
                }
                if (k)
                    snd_play(ch, q, k);
            }
            p += 3 * k;
        }
}

int jingle_over(void)                   /* 1: nothing of it is left to play */
{
    return !snd_busy(0) && !snd_busy(1);
}

#endif
