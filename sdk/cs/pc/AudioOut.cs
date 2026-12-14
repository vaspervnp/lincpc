// AudioOut.cs - where LinCPC.Audio's samples go on the PC (plan item 49): the system's own sound, with no
// package to install. Each output takes a frame of samples (16 bits, mono, 44100 a second) and blocks
// until it has room for it, which is what paces the AY's 50 frames a second.
//
//      Linux       PulseAudio (libpulse-simple; under WSLg too)
//      Windows     winmm's waveOut, four buffers of a frame
//      macOS       AudioToolbox's AudioQueue, three buffers of a frame
//      LINCPC_AUDIO=wav:FILE   a WAV file instead, on any of them (tests); =none: silent
//
// When the system's sound cannot be opened, the frames are timed by the clock, in silence.
using System;
using System.Collections.Concurrent;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;

namespace LinCPC.Audio
{
    interface IAudioOut
    {
        bool Open(int rate);
        void Write(short[] pcm);                // blocks until there is room
    }

    static class AudioOut
    {
        public static IAudioOut Open(int rate)
        {
            string how = System.Environment.GetEnvironmentVariable("LINCPC_AUDIO") ?? "";
            IAudioOut o;
            if (how.StartsWith("wav:"))
                o = new WavOut(how.Substring(4));
            else if (how == "none")
                o = new ClockOut();
            else if (OperatingSystem.IsWindows())
                o = new WinMmOut();
            else if (OperatingSystem.IsMacOS())
                o = new AudioQueueOut();
            else
                o = new PulseOut();
            try
            {
                if (o.Open(rate))
                    return o;
            }
            catch (Exception)                   // (no such library, no such function)
            {
            }
            var c = new ClockOut();
            c.Open(rate);
            return c;
        }
    }

    // silence, at the pace of the clock
    class ClockOut : IAudioOut
    {
        readonly System.Diagnostics.Stopwatch clock = System.Diagnostics.Stopwatch.StartNew();
        long samples;
        int rate;

        public bool Open(int rate)
        {
            this.rate = rate;
            return true;
        }

        public void Write(short[] pcm)
        {
            samples += pcm.Length;
            long wait = samples * 1000 / rate - clock.ElapsedMilliseconds;
            if (wait > 0)
                Thread.Sleep((int)wait);
        }
    }

    // a WAV file: what was played, for a test to look at (paced by the clock as well)
    class WavOut : IAudioOut
    {
        readonly string path;
        System.IO.FileStream f;
        readonly ClockOut pace = new ClockOut();
        long bytes;

        public WavOut(string path) { this.path = path; }

        public bool Open(int rate)
        {
            f = new System.IO.FileStream(path, FileMode.Create, FileAccess.Write);   // (the PC's path, not under the root)
            var h = new byte[44];
            void Put(int at, int v, int n) { for (int i = 0; i < n; i++) h[at + i] = (byte)(v >> 8 * i); }
            "RIFF"u8.CopyTo(h);
            "WAVEfmt "u8.CopyTo(h.AsSpan(8));
            Put(16, 16, 4);                     // the format: PCM, mono, 16 bits
            Put(20, 1, 2);
            Put(22, 1, 2);
            Put(24, rate, 4);
            Put(28, rate * 2, 4);
            Put(32, 2, 2);
            Put(34, 16, 2);
            "data"u8.CopyTo(h.AsSpan(36));
            f.Write(h, 0, 44);
            pace.Open(rate);
            return true;
        }

        public void Write(short[] pcm)
        {
            var b = new byte[pcm.Length * 2];
            Buffer.BlockCopy(pcm, 0, b, 0, b.Length);
            f.Write(b, 0, b.Length);
            bytes += b.Length;
            long end = f.Position;              // the sizes in the header, as far as it got
            f.Seek(4, SeekOrigin.Begin);
            f.Write(BitConverter.GetBytes((int)(36 + bytes)), 0, 4);
            f.Seek(40, SeekOrigin.Begin);
            f.Write(BitConverter.GetBytes((int)bytes), 0, 4);
            f.Seek(end, SeekOrigin.Begin);
            f.Flush();
            pace.Write(pcm);
        }
    }

    // Linux: PulseAudio's simple API, whose write blocks
    class PulseOut : IAudioOut
    {
        [StructLayout(LayoutKind.Sequential)]
        struct SampleSpec { public int Format; public uint Rate; public byte Channels; }

        [DllImport("libpulse-simple.so.0")]
        static extern IntPtr pa_simple_new(string server, string name, int dir, string dev, string stream,
                                           ref SampleSpec ss, IntPtr map, IntPtr attr, out int error);
        [DllImport("libpulse-simple.so.0")]
        static extern int pa_simple_write(IntPtr s, short[] data, UIntPtr bytes, out int error);

        IntPtr pa;

        public bool Open(int rate)
        {
            var ss = new SampleSpec { Format = 3, Rate = (uint)rate, Channels = 1 };   // S16LE
            pa = pa_simple_new(null, "LinCPC", 1, null, "AY", ref ss, IntPtr.Zero, IntPtr.Zero, out int err);
            return pa != IntPtr.Zero;
        }

        public void Write(short[] pcm) { pa_simple_write(pa, pcm, (UIntPtr)(pcm.Length * 2), out int e); }
    }

    // Windows: waveOut, a ring of buffers; a buffer is free again when the driver marks it done
    class WinMmOut : IAudioOut
    {
        [StructLayout(LayoutKind.Sequential)]
        struct WaveFormatEx
        {
            public ushort wFormatTag, nChannels;
            public uint nSamplesPerSec, nAvgBytesPerSec;
            public ushort nBlockAlign, wBitsPerSample, cbSize;
        }

        [StructLayout(LayoutKind.Sequential)]
        struct WaveHdr
        {
            public IntPtr lpData;
            public uint dwBufferLength, dwBytesRecorded;
            public IntPtr dwUser;
            public uint dwFlags, dwLoops;
            public IntPtr lpNext, reserved;
        }

        [DllImport("winmm.dll")] static extern int waveOutOpen(out IntPtr h, uint device, ref WaveFormatEx fmt,
                                                               IntPtr callback, IntPtr instance, uint flags);
        [DllImport("winmm.dll")] static extern int waveOutPrepareHeader(IntPtr h, IntPtr hdr, uint size);
        [DllImport("winmm.dll")] static extern int waveOutWrite(IntPtr h, IntPtr hdr, uint size);

        const uint WaveMapper = 0xFFFFFFFF, WhdrDone = 1;
        const int N = 4;
        IntPtr wave;
        readonly IntPtr[] hdr = new IntPtr[N];
        int next;
        static readonly uint HdrSize = (uint)Marshal.SizeOf<WaveHdr>();
        static readonly int FlagsAt = (int)Marshal.OffsetOf<WaveHdr>("dwFlags");

        public bool Open(int rate)
        {
            var fmt = new WaveFormatEx
            {
                wFormatTag = 1, nChannels = 1, nSamplesPerSec = (uint)rate, nAvgBytesPerSec = (uint)rate * 2,
                nBlockAlign = 2, wBitsPerSample = 16, cbSize = 0
            };
            if (waveOutOpen(out wave, WaveMapper, ref fmt, IntPtr.Zero, IntPtr.Zero, 0) != 0)
                return false;
            int bytes = rate / 50 * 2;
            for (int i = 0; i < N; i++)
            {
                var h = new WaveHdr { lpData = Marshal.AllocHGlobal(bytes), dwBufferLength = (uint)bytes };
                hdr[i] = Marshal.AllocHGlobal((int)HdrSize);
                Marshal.StructureToPtr(h, hdr[i], false);
                if (waveOutPrepareHeader(wave, hdr[i], HdrSize) != 0)
                    return false;               // (prepared once; done: free for the first frames)
                Marshal.WriteInt32(hdr[i], FlagsAt, Marshal.ReadInt32(hdr[i], FlagsAt) | (int)WhdrDone);
            }
            return true;
        }

        public void Write(short[] pcm)
        {
            IntPtr h = hdr[next];
            while ((Marshal.ReadInt32(h, FlagsAt) & WhdrDone) == 0)
                Thread.Sleep(2);                // the driver still plays it
            var w = Marshal.PtrToStructure<WaveHdr>(h);
            int n = Math.Min(pcm.Length, (int)w.dwBufferLength / 2);
            Marshal.Copy(pcm, 0, w.lpData, n);
            Marshal.WriteInt32(h, FlagsAt, Marshal.ReadInt32(h, FlagsAt) & ~(int)WhdrDone);
            waveOutWrite(wave, h, HdrSize);
            next = (next + 1) % N;
        }
    }

    // macOS: an AudioQueue with its own thread (no run loop); its callback gives a played buffer back
    class AudioQueueOut : IAudioOut
    {
        const string Lib = "/System/Library/Frameworks/AudioToolbox.framework/AudioToolbox";

        [StructLayout(LayoutKind.Sequential)]
        struct StreamFormat
        {
            public double mSampleRate;
            public uint mFormatID, mFormatFlags, mBytesPerPacket, mFramesPerPacket, mBytesPerFrame,
                        mChannelsPerFrame, mBitsPerChannel, mReserved;
        }

        [UnmanagedFunctionPointer(CallingConvention.Cdecl)]
        delegate void Played(IntPtr user, IntPtr queue, IntPtr buffer);

        [DllImport(Lib)] static extern int AudioQueueNewOutput(ref StreamFormat fmt, Played callback, IntPtr user,
                                                               IntPtr runLoop, IntPtr runLoopMode, uint flags, out IntPtr queue);
        [DllImport(Lib)] static extern int AudioQueueAllocateBuffer(IntPtr queue, uint bytes, out IntPtr buffer);
        [DllImport(Lib)] static extern int AudioQueueEnqueueBuffer(IntPtr queue, IntPtr buffer, uint packets, IntPtr descs);
        [DllImport(Lib)] static extern int AudioQueueStart(IntPtr queue, IntPtr when);

        // AudioQueueBuffer: mAudioDataBytesCapacity (4, then 4 of padding), mAudioData, mAudioDataByteSize
        const int DataAt = 8, SizeAt = 16;
        const int N = 3;
        IntPtr queue;
        Played played;                          // (kept, so the delegate the queue calls stays alive)
        readonly BlockingCollection<IntPtr> free = new BlockingCollection<IntPtr>();
        int queued;
        bool running;

        public bool Open(int rate)
        {
            var fmt = new StreamFormat
            {
                mSampleRate = rate, mFormatID = 0x6C70636D,             // 'lpcm'
                mFormatFlags = 4 | 8,                                   // signed integer, packed
                mBytesPerPacket = 2, mFramesPerPacket = 1, mBytesPerFrame = 2, mChannelsPerFrame = 1, mBitsPerChannel = 16
            };
            played = (user, q, buffer) => free.Add(buffer);
            if (AudioQueueNewOutput(ref fmt, played, IntPtr.Zero, IntPtr.Zero, IntPtr.Zero, 0, out queue) != 0)
                return false;
            for (int i = 0; i < N; i++)
            {
                if (AudioQueueAllocateBuffer(queue, (uint)(rate / 50 * 2), out IntPtr b) != 0)
                    return false;
                free.Add(b);
            }
            return true;
        }

        public void Write(short[] pcm)
        {
            IntPtr b = free.Take();             // blocks while all are queued
            Marshal.Copy(pcm, 0, Marshal.ReadIntPtr(b, DataAt), pcm.Length);
            Marshal.WriteInt32(b, SizeAt, pcm.Length * 2);
            AudioQueueEnqueueBuffer(queue, b, 0, IntPtr.Zero);
            if (!running && ++queued == N)      // started once there is something in every buffer
            {
                running = true;
                AudioQueueStart(queue, IntPtr.Zero);
            }
        }
    }
}
