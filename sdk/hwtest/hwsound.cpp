// hwsound.cpp - the AY chip: a voice on each channel, together, the noise, and the bell
#define HW_ASK
#define HW_KEY
#include "hw.h"
#include <snd.h>

int main(int argc, char **argv)
{
    int i, a, b;
    begin(argc, argv, "sound", "the loudspeaker up, or headphones on");
    msleep(800);
    for (i = 0; i < 3; i++) {
        if (snd_tone(i, snd_pitch(4, i * 4), 30, 13) < 0) {
            badno("the sound");
            done(HW_BAD);
        }
        msleep(750);
    }
    for (i = 0; i < 3; i++)
        snd_tone(i, snd_pitch(4, i * 4), 45, 13);
    msleep(1100);
    a = yes("Three notes, each higher, then all three together?");
    if (a < 0) {
        snd_close();
        done(HW_MUTE);
    }
    snd_noise(0, 20, 40, 15);
    msleep(1000);
    snd_noise(1, 4, 40, 15);
    msleep(1000);
    snd_close();
    b = yes("Two bangs, a low one and a high one?");
    if (a == 0)
        bad("the three voices");
    if (b == 0)
        bad("the noise");
    done(b < 0 ? HW_MUTE : HW_OK);
    return 0;
}
