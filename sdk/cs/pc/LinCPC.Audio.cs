// LinCPC.Audio.cs on the PC (plan item 49): the same Sound class as sdk/cs/lib/LinCPC.Audio.cs. The
// notes go into the same queues of 8, and a tick 50 times a second does what the kernel's snd_tick does
// (src/low/snd.asm: the next note, the slide, the fade); a simple AY makes the three channels' square
// waves and noise from that, 44100 samples a second, through the system's sound (AudioOut.cs: PulseAudio
// on Linux, winmm on Windows, AudioQueue on macOS). Where it cannot be opened the notes are kept and timed
// all the same, silently.
using System;
using System.Runtime.InteropServices;
using System.Threading;

namespace LinCPC.Audio
{
    public static class Sound
    {
        public const int NoteSize = 6;
        public const int QueueLength = 8;

        static int[] scale = { 3822, 3608, 3405, 3214, 3034, 2863, 2703, 2551, 2408, 2273, 2145, 2025 };

        public static int Pitch(int octave, int semitone) => (scale[semitone] + (1 << octave) / 2) >> octave;

        public static int Period(int hz) => 62500 / hz;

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

        public static int Play(int channel, byte[] notes) => Play(channel, notes, 0, notes.Length / NoteSize);

        public static int Play(int channel, byte[] notes, int from, int count)
        {
            if (channel < 0 || channel > 2)
                throw new ArgumentOutOfRangeException("channel", "Channel 0, 1 or 2.");
            Ay.Start();
            int n = 0;
            lock (Ay.Lock)
                for (; n < count && Ay.Queued[channel] < QueueLength; n++)
                {
                    int slot = (Ay.Head[channel] + Ay.Queued[channel]) & (QueueLength - 1);
                    Array.Copy(notes, (from + n) * NoteSize, Ay.Queue[channel], slot * NoteSize, NoteSize);
                    Ay.Queued[channel]++;
                }
            return n;
        }

        public static int Tone(int channel, int period, int frames, int volume)
        {
            var note = new byte[NoteSize];
            SetNote(note, 0, period, 0, volume, 0, frames, 0);
            return Play(channel, note);
        }

        public static int Noise(int channel, int noise, int frames, int volume)
        {
            var note = new byte[NoteSize];
            SetNote(note, 0, 0, noise, volume, frames / 16 + 1, frames, 0);
            return Play(channel, note);
        }

        public static int Busy(int channel)
        {
            lock (Ay.Lock)
                return Ay.Queued[channel] + (Ay.Ch[channel].Frames != 0 ? 1 : 0);
        }

        public static void Stop() { Stop(7); }

        public static void Stop(int channels)
        {
            lock (Ay.Lock)
                for (int c = 0; c < 3; c++)
                    if ((channels >> c & 1) != 0)
                    {
                        Ay.Queued[c] = 0;
                        Ay.Ch[c].Frames = 0;
                    }
        }

        public static void Close() { Stop(7); }
    }

    // the three channels' state as snd_ch keeps it, the queues, and the chip
    static class Ay
    {
        public struct Channel
        {
            public int Period, Noise, Volume, Fade, FadeLeft, Frames, Slide;
        }

        public static readonly object Lock = new object();
        public static readonly Channel[] Ch = new Channel[3];
        public static readonly byte[][] Queue = { new byte[48], new byte[48], new byte[48] };
        public static readonly int[] Head = new int[3], Queued = new int[3];

        static bool started;
        const int Rate = 44100, PerFrame = Rate / 50;

        public static void Start()
        {
            if (started)
                return;
            started = true;
            var t = new Thread(Run) { IsBackground = true, Name = "AY" };
            t.Start();
        }

        // snd_tick: a silent channel takes its next note; the chip gets the state; every channel a frame on
        static void Tick()
        {
            for (int c = 0; c < 3; c++)
                if (Ch[c].Frames == 0 && Queued[c] > 0)
                {
                    var q = Queue[c];
                    int at = Head[c] * 6;
                    Head[c] = (Head[c] + 1) & 7;
                    Queued[c]--;
                    Ch[c].Period = q[at] | q[at + 1] << 8;
                    Ch[c].Noise = q[at + 2];
                    Ch[c].Volume = q[at + 3] & 15;
                    Ch[c].Fade = Ch[c].FadeLeft = q[at + 3] >> 4;
                    Ch[c].Slide = (sbyte)q[at + 5];
                    Ch[c].Frames = q[at + 4] == 0 ? 1 : q[at + 4];
                }
            for (int c = 0; c < 3; c++)
            {
                outPeriod[c] = Ch[c].Period;
                outNoise[c] = Ch[c].Noise;
                outVol[c] = Ch[c].Frames != 0 ? Ch[c].Volume : 0;
            }
            for (int c = 0; c < 3; c++)                 // snd_step
            {
                if (Ch[c].Frames == 0)
                    continue;
                Ch[c].Frames--;
                if (Ch[c].Slide != 0)
                {
                    int p = Ch[c].Period + Ch[c].Slide;
                    if ((p & 0xF000) != 0 || p < 0)
                        p = Ch[c].Slide < 0 ? 1 : 0xFFF;
                    if (p == 0)
                        p = 1;
                    Ch[c].Period = p;
                }
                if (Ch[c].Fade != 0 && --Ch[c].FadeLeft == 0)
                {
                    Ch[c].FadeLeft = Ch[c].Fade;
                    if (Ch[c].Volume > 0)
                        Ch[c].Volume--;
                }
            }
        }

        static readonly int[] outPeriod = new int[3], outNoise = new int[3], outVol = new int[3];
        static readonly double[] phase = new double[3];
        static double noisePhase;
        static int lfsr = 1, noiseBit = 1;
        // the AY's volumes: about 3 dB a step
        static readonly double[] level = new double[16];

        static void Mix(short[] pcm)
        {
            for (int v = 1; v < 16; v++)
                level[v] = Math.Pow(2, (v - 15) / 2.0) / 3;
            int np = 0;
            for (int c = 0; c < 3; c++)
                if (outNoise[c] != 0 && outVol[c] != 0)
                    np = outNoise[c];
            for (int i = 0; i < pcm.Length; i++)
            {
                if (np != 0)
                {
                    noisePhase += 62500.0 / np / Rate;
                    while (noisePhase >= 1)
                    {
                        noisePhase -= 1;
                        noiseBit = lfsr & 1;
                        lfsr = (lfsr >> 1) | (((lfsr ^ (lfsr >> 3)) & 1) << 16);
                    }
                }
                double s = 0;
                for (int c = 0; c < 3; c++)
                {
                    if (outVol[c] == 0)
                        continue;
                    int bit = 1;
                    if (outPeriod[c] != 0)
                    {
                        phase[c] += 62500.0 / outPeriod[c] / Rate;
                        phase[c] -= Math.Floor(phase[c]);
                        bit = phase[c] < 0.5 ? 1 : 0;
                    }
                    if (outNoise[c] != 0)
                        bit &= noiseBit;
                    if (outPeriod[c] == 0 && outNoise[c] == 0)
                        bit = 0;
                    s += bit * level[outVol[c]];
                }
                pcm[i] = (short)(s * 20000);
            }
        }

        static void Run()
        {
            var output = AudioOut.Open(Rate);        // AudioOut.cs: PulseAudio, winmm, AudioQueue, a WAV file
            var pcm = new short[PerFrame];
            for (;;)
            {
                lock (Lock)
                    Tick();
                Mix(pcm);
                output.Write(pcm);                  // (blocks until there is room: the pace)
            }
        }
    }
}
