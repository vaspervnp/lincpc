// LinCPC.Audio.cs - a library of the SDK: sound from the CPC's AY chip, three channels (0, 1, 2 for
// A, B, C), with notes queued for each (docs/GAMES.md, section 5: Sound). The C++ side is sdk/include/snd.h.
//
//     using LinCPC.Audio;
//
//     Sound.Tone(0, Sound.Pitch(4, 9), 10, 12);      // A4 on channel A: 10 frames, volume 12
//     Sound.Noise(2, 20, 25, 15);                     // a crash on channel C
//
//     var tune = new byte[3 * Sound.NoteSize];       // a tune: notes one behind the other
//     Sound.SetNote(tune, 0, Sound.Pitch(4, 0), 0, 12, 0, 10, 0);
//     Sound.SetNote(tune, 1, Sound.Pitch(4, 4), 0, 12, 0, 10, 0);
//     Sound.SetNote(tune, 2, Sound.Pitch(4, 7), 0, 12, 2, 25, 0);
//     Sound.Play(1, tune);
//
// The system plays the notes in the background, 50 steps a second, and the program goes on at once.
// A channel's queue holds 8 notes: Play queues what fits and says how many that was; Busy says how
// many a channel still has. The sound is one program's at a time, from its first Play until Close
// or its end; while no program has it, Console.Beep() beeps (the terminal's bell).
using System;
using System.Runtime.InteropServices;

namespace LinCPC.Audio
{
    public static class Sound
    {
        [DllImport("snd.h")] static extern short snd_stop(short channels);
        [DllImport("snd.h")] static extern short snd_busy(short channel);
        [DllImport("snd.h")] static extern short snd_close();
        [DllImport("sndcs.h")] static extern short sndcs_play(short channel, byte[] notes, short from, short count);

        public const int NoteSize = 6;          // the bytes of a note
        public const int QueueLength = 8;       // the notes a channel's queue holds

        // the periods of the notes of octave 0, C0 to B0
        static int[] scale = { 3822, 3608, 3405, 3214, 3034, 2863, 2703, 2551, 2408, 2273, 2145, 2025 };

        // A note's tone period: octave 0-8 (4: middle C), semitone 0 (C) to 11 (B).
        public static int Pitch(int octave, int semitone) => (scale[semitone] + (1 << octave) / 2) >> octave;

        // the period of a tone of so many Hz (16 to 62500)
        public static int Period(int hz) => 62500 / hz;

        // Note number `index` of `notes`: the tone's period (0: none), the noise's (1-31, 0: none), the
        // volume 0-15, how fast it fades (0: not; n: a step quieter every n frames), its length in
        // frames (50ths of a second, 1-255), and a slide added to the period every frame (-128 to 127).
        public static void SetNote(byte[] notes, int index, int period, int noise, int volume, int fade, int frames, int slide)
        {
            int at = index * NoteSize;
            notes[at] = (byte)(period & 255);
            notes[at + 1] = (byte)(period >> 8);
            notes[at + 2] = (byte)noise;
            notes[at + 3] = (byte)((volume & 15) | (fade << 4));
            notes[at + 4] = (byte)frames;
            notes[at + 5] = (byte)(slide & 255);
        }

        // Queues the notes on a channel, as many as fit: how many that was.
        public static int Play(int channel, byte[] notes) => Play(channel, notes, 0, notes.Length / NoteSize);

        // the same from note `from`, `count` of them: a long tune, fed as the queue empties
        public static int Play(int channel, byte[] notes, int from, int count)
        {
            if (channel < 0 || channel > 2)
                throw new ArgumentOutOfRangeException("channel", "Channel 0, 1 or 2.");
            int n = sndcs_play((short)channel, notes, (short)from, (short)count);
            if (n < 0)
                throw new InvalidOperationException("Another program has the sound.");
            return n;
        }

        // one tone, queued
        public static int Tone(int channel, int period, int frames, int volume)
        {
            var note = new byte[NoteSize];
            SetNote(note, 0, period, 0, volume, 0, frames, 0);
            return Play(channel, note);
        }

        // a noise that fades: a bang, a crash
        public static int Noise(int channel, int noise, int frames, int volume)
        {
            var note = new byte[NoteSize];
            SetNote(note, 0, 0, noise, volume, frames / 16 + 1, frames, 0);
            return Play(channel, note);
        }

        // the notes a channel still has, the one it plays counted
        public static int Busy(int channel) => snd_busy((short)channel);

        // all channels, or those of the bits of `channels` (1: A, 2: B, 4: C): their notes dropped, silence
        public static void Stop() { snd_stop(7); }
        public static void Stop(int channels) { snd_stop((short)channels); }

        // silence, and the sound is free for other programs (also at the program's end)
        public static void Close() { snd_close(); }
    }
}
