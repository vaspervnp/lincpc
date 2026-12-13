/* LinCPC SDK - snd.h: sound from the CPC's AY chip, three channels (A, B, C = 0, 1, 2).

   A program queues notes on a channel and goes on at once: the system plays them, 50 steps a
   second, in the background (docs/GAMES.md, section 5: Sound).

       char tune[3 * 6];
       snd_note(tune, snd_pitch(4, 0), 0, 12, 0, 10, 0);       // C4, volume 12, 10 frames
       snd_note(tune + 6, snd_pitch(4, 4), 0, 12, 0, 10, 0);   // E4
       snd_note(tune + 12, snd_pitch(4, 7), 0, 12, 2, 25, 0);  // G4, fading
       snd_play(0, tune, 3);
       snd_tone(1, 200, 5, 15);                                // a short beep on channel B

   A note is 6 bytes: the tone's period (0: no tone), the noise's period (1-31, 0: no noise),
   the volume (0-15) and how fast it fades (0: not; n: one step quieter every n frames), how
   many frames it lasts (50ths of a second), and a slide added to the period every frame (-128
   to 127: a sound that rises or falls). A channel's queue holds 8 notes; snd_play queues as
   many as there is room for and says how many that was.

   The sound is one program's at a time: the first snd_play makes it this program's, until
   snd_close or the program's end (EBUSY for another one meanwhile). While no program has it,
   the terminal's bell (BEL, character 7) beeps. Not in the programs of cc. */
#ifndef SND_H
#define SND_H

int snd_play(int channel, const char *notes, int count);   /* how many were queued, -1: EBUSY, EINVAL */
int snd_stop(int channels);             /* bits 0-2 (7: all): their notes are dropped, silence */
int snd_busy(int channel);              /* the notes it still has, the one playing counted */
int snd_close(void);                    /* silence; the sound is free for other programs */

/* the periods of the 12 notes of octave 0 (C0 to B0) */
int snd_scale[12] = {3822, 3608, 3405, 3214, 3034, 2863, 2703, 2551, 2408, 2273, 2145, 2025};

int snd_pitch(int octave, int semitone) /* a note's period: octave 0-8 (4: middle C), semitone 0 (C) to 11 (B) */
{
    return (snd_scale[semitone] + (1 << octave) / 2) >> octave;
}

int snd_period(int hz)                  /* the period of a tone of so many Hz (16 to 62500) */
{
    return (int)(62500L / hz);
}

void snd_note(char *note, int period, int noise, int volume, int fade, int frames, int slide)
{
    note[0] = period;
    note[1] = period >> 8;
    note[2] = noise;
    note[3] = (volume & 15) | (fade << 4);
    note[4] = frames;
    note[5] = slide;
}

int snd_tone(int channel, int period, int frames, int volume)  /* one tone, queued */
{
    char note[6];
    snd_note(note, period, 0, volume, 0, frames, 0);
    return snd_play(channel, note, 1);
}

int snd_noise(int channel, int noise, int frames, int volume)  /* a noise that fades: a bang, a crash */
{
    char note[6];
    snd_note(note, 0, noise, volume, frames / 16 + 1, frames, 0);
    return snd_play(channel, note, 1);
}

#endif
