// Cpc.cs - LinCPC's C# on the PC (plan item 49): what stands in for the CPC under .NET 10.
//
// A program written for LinCPC (using LinCPC, LinCPC.Graphics, LinCPC.Audio) builds on the PC with these
// files in place of sdk/cs/lib (tools/pccs.py makes the project): its screen is a window at twice the
// CPC's size, its sound a simple AY, and the paths it names are under a folder that stands for the
// CPC's root (Files.cs).
//
// The screen is kept as the CPC keeps it: 16K of bytes in the CRTC's order (Screen.At), the mode, the
// 17 pens and the scroll offset; the drawing routines write those bytes exactly as the kernel's and
// the C library's do (sdk/lib/libc.asm, src/low/ulib.asm), and the window shows them 50 times a second.
// So what a program draws is the same, byte for byte, as on the CPC (tests/pccs.py compares the two).
//
// Environment: LINCPC_ROOT (the root folder, default ./cpcroot), LINCPC_SCALE (2: the window's size,
// 1 to 4), LINCPC_HEADLESS=1 (no window: for tests), LINCPC_KEYS (keys for a test: "frame:key+",
// "frame:key-", separated by spaces, key numbers as in LinCPC.Graphics.Key), LINCPC_DUMP (a file: the
// screen's 16K, the mode and the pens, written when the program ends), LINCPC_FRAMES (end the program
// after that many frames: tests).
using System;
using System.Diagnostics;
using System.IO;
using System.Threading;

namespace LinCPC.Pc
{
    public static class Cpc
    {
        public static readonly byte[] Ram = new byte[0x4000];   // the screen, at the CPC's #C000
        public static int Mode = -1;                             // -1: the program has no screen
        public static int Offset;                                // the scroll offset (0-2047, even)
        public static readonly byte[] Pens = new byte[17];       // firmware colours of pens 0-15 and the border
        public static readonly byte[] Down = new byte[10];       // the keyboard matrix: a bit a key that is down
        public static readonly byte[] Hit = new byte[10];        // keys that went down since the last look
        public static int Frame;                                 // frames since the start (50 a second)
        public static readonly object Lock = new object();

        static readonly Stopwatch clock = Stopwatch.StartNew();
        static long nextFrame;
        static bool started, headless;
        static int endAt = -1;
        static string[] script = new string[0];
        static int scriptAt;

        static Cpc()
        {
            headless = System.Environment.GetEnvironmentVariable("LINCPC_HEADLESS") == "1";
            string keys = System.Environment.GetEnvironmentVariable("LINCPC_KEYS");
            if (!string.IsNullOrEmpty(keys))
                script = keys.Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (int.TryParse(System.Environment.GetEnvironmentVariable("LINCPC_FRAMES"), out int f))
                endAt = f;
            AppDomain.CurrentDomain.ProcessExit += (s, e) => Dump();
        }

        // the window, the first time the screen is taken
        public static void Start()
        {
            if (started)
                return;
            started = true;
            nextFrame = clock.ElapsedTicks;
            if (!headless)
                Window.Open();
        }

        // what the program does at the frames of a test's key script; the end, when it says so
        static void Scripted()
        {
            while (scriptAt < script.Length)
            {
                string[] p = script[scriptAt].Split(':');
                if (int.Parse(p[0]) > Frame)
                    break;
                string k = p[1];
                int key = int.Parse(k.Substring(0, k.Length - 1));
                SetKey(key, k[k.Length - 1] == '+');
                scriptAt++;
            }
            if (endAt >= 0 && Frame >= endAt)
            {
                Dump();
                System.Environment.Exit(0);
            }
        }

        // Sleeps until the next 50th of a second.
        public static void WaitFrame()
        {
            long period = Stopwatch.Frequency / 50;
            long now = clock.ElapsedTicks;
            if (headless)
                nextFrame = now;                    // (a test runs as fast as it can)
            else
            {
                if (nextFrame < now - period)
                    nextFrame = now;                // late: no catching up
                nextFrame += period;
                long wait = nextFrame - clock.ElapsedTicks;
                if (wait > 0)
                    Thread.Sleep((int)(wait * 1000 / Stopwatch.Frequency));
            }
            Frame++;
            Scripted();
        }

        // The frames counted for a program that does not wait (Check): one per 20 ms of the clock.
        public static void Tick()
        {
            if (headless)
            {
                Frame++;
                Scripted();
                return;
            }
            int f = (int)(clock.ElapsedMilliseconds / 20);
            while (Frame < f)
            {
                Frame++;
                Scripted();
            }
        }

        public static void SetKey(int key, bool down)
        {
            if (key < 0 || key >= 80)
                return;
            lock (Lock)
            {
                int bit = 1 << (key & 7);
                if (down)
                {
                    if ((Down[key >> 3] & bit) == 0)
                        Hit[key >> 3] |= (byte)bit;
                    Down[key >> 3] |= (byte)bit;
                }
                else
                    Down[key >> 3] &= (byte)~bit;
            }
        }

        // ---- the screen's bytes, in the order of the C library and the kernel ----

        // the address (as at #C000) of offset `at`: what ugx_lines starts from
        public static int Addr(int at) => (0xC000 + at) & 0xFFFF;

        // the next pixel line: +#800, or +80-#3800 at the end of a character row (ugx_down)
        public static int Down1(int a)
        {
            int hi = (a >> 8) + 8 & 255, lo = a & 255;
            if ((hi & 0x38) == 0)
            {
                lo += 80;
                hi = hi + 0xC0 + (lo >> 8) & 255;
                lo &= 255;
            }
            return hi << 8 | lo;
        }

        public static byte Peek(int a) => Ram[a - 0xC000 & 0x3FFF];
        public static void Poke(int a, byte v) { Ram[a - 0xC000 & 0x3FFF] = v; }

        // ---- the colours: the firmware's 27, green, red and blue each 0, half or full ----
        public static uint Rgb(int colour)
        {
            int g = colour / 9 % 3, r = colour / 3 % 3, b = colour % 3;
            int[] lv = { 0, 0x80, 0xFF };
            return 0xFF000000u | (uint)(lv[r] << 16 | lv[g] << 8 | lv[b]);
        }

        // the pen of pixel n of byte v in the mode
        public static int PenOf(int mode, int v, int n)
        {
            if (mode == 2)
                return v >> (7 - n) & 1;
            if (mode == 1)
                return (v >> (7 - n) & 1) | (v >> (3 - n) & 1) << 1;
            return (v >> (7 - n) & 1) | (v >> (3 - n) & 1) << 1 | (v >> (5 - n) & 1) << 2 | (v >> (1 - n) & 1) << 3;
        }

        // The picture as the CRTC shows it: 640 x 200 pixels (a Mode 2 pixel each), ARGB.
        public static void Render(uint[] px)
        {
            int mode = Mode < 0 ? 2 : Mode, ppb = mode == 0 ? 2 : mode == 1 ? 4 : 8, wide = 8 / ppb;
            uint[] ink = new uint[16];
            for (int i = 0; i < 16; i++)
                ink[i] = Rgb(Pens[i]);
            for (int y = 0; y < 200; y++)
            {
                int row = y >> 3, line = y & 7;
                for (int x = 0; x < 80; x++)
                {
                    int v = Ram[(Offset + row * 80 + x & 0x7FF) | line << 11];
                    int o = y * 640 + x * 8;
                    for (int n = 0; n < ppb; n++)
                    {
                        uint c = Mode < 0 ? 0xFF000000u : ink[PenOf(mode, v, n)];
                        for (int k = 0; k < wide; k++)
                            px[o++] = c;
                    }
                }
            }
        }

        // the screen and its state into LINCPC_DUMP, for a test: 16K, the mode, the offset (2), the pens
        static bool dumped;
        public static void Dump()
        {
            string path = System.Environment.GetEnvironmentVariable("LINCPC_DUMP");
            if (string.IsNullOrEmpty(path) || dumped)
                return;
            dumped = true;
            var b = new byte[0x4000 + 3 + 17];
            Array.Copy(Ram, b, 0x4000);
            b[0x4000] = (byte)Mode;
            b[0x4001] = (byte)Offset;
            b[0x4002] = (byte)(Offset >> 8);
            Array.Copy(Pens, 0, b, 0x4003, 17);
            System.IO.File.WriteAllBytes(path, b);
        }
    }
}
