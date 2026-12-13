// LinCPC.Graphics.cs - a library of the SDK: the whole screen for a program of its own, in Mode 0,
// 1 or 2, for games (gamemodes.md, docs/GAMES.md). The C++ side is sdk/include/gfx.h.
//
//     using LinCPC.Graphics;
//
//     Screen.Open(0);                                 // Mode 0: 160 x 200, 16 pens
//     Screen.SetInk(1, Colour.BrightYellow);
//     for (;;)
//     {
//         if (Screen.Wait())                          // the next frame; true: the screen was lost, redraw
//             Redraw();
//         Keyboard.Read();
//         if (Keyboard.IsDown(Key.Esc)) break;
//         Screen.BlitMasked(Screen.At(x, y), Ship.Data, 0, Ship.W, Ship.H);
//     }
//     Screen.Close();
//
//     Screen      taking and giving back the screen, the pens, waiting for a frame, drawing
//     Keyboard    the keys that are down, as a game wants them
//     Colour      the CPC's 27 colours
//     Key         the keys, by the CPC's numbers
//
// A place on the screen is an offset, Screen.At(x, y), x in bytes (0-79) and y in lines (0-199).
// A byte holds 2 pixels in Mode 0, 4 in Mode 1, 8 in Mode 2. Sprites are byte arrays, from
// tools/mksprite.py (--cs): Name.Data, Name.W, Name.H, Name.Size (one frame).
using System;
using System.Runtime.InteropServices;

namespace LinCPC.Graphics
{
    // the firmware's colour numbers
    public enum Colour
    {
        Black, Blue, BrightBlue, Red, Magenta, Mauve, BrightRed, Purple, BrightMagenta, Green, Cyan,
        SkyBlue, Yellow, White, PastelBlue, Orange, Pink, PastelMagenta, BrightGreen, SeaGreen,
        BrightCyan, Lime, PastelGreen, PastelCyan, BrightYellow, PastelYellow, BrightWhite
    }

    // the CPC's key numbers (line * 8 + bit of the keyboard's matrix)
    public enum Key
    {
        Up = 0, Right = 1, Down = 2, Enter = 6, Left = 8, Copy = 9, Clr = 16, Return = 18, Shift = 21,
        Ctrl = 23, P = 27, D0 = 32, D9 = 33, O = 34, I = 35, L = 36, K = 37, M = 38, D8 = 40, D7 = 41,
        U = 42, Y = 43, H = 44, J = 45, N = 46, Space = 47, D6 = 48, D5 = 49, R = 50, T = 51, G = 52,
        F = 53, B = 54, V = 55, D4 = 56, D3 = 57, E = 58, W = 59, S = 60, D = 61, C = 62, X = 63,
        D1 = 64, D2 = 65, Esc = 66, Q = 67, Tab = 68, A = 69, CapsLock = 70, Z = 71, JoyUp = 72,
        JoyDown = 73, JoyLeft = 74, JoyRight = 75, Fire2 = 76, Fire1 = 77, Del = 79
    }

    public static class Screen
    {
        [DllImport("gfx.h")] static extern short gfx_open(short mode);
        [DllImport("gfx.h")] static extern short gfx_close();
        [DllImport("gfx.h")] static extern short gfx_inks(byte[] pens);
        [DllImport("gfx.h")] static extern short gfx_wait();
        [DllImport("gfx.h")] static extern short gfx_scroll(short offset);
        [DllImport("gfx.h")] static extern short gfx_state();
        [DllImport("gfx.h")] static extern void gfx_fill(short at, short value, short w, short h);
        [DllImport("gfx.h")] static extern void gfx_copy(short at, short from, short w, short h);
        [DllImport("gfx.h")] static extern void gfx_text(short mode, short at, string text, short pen, short paper);
        [DllImport("gfx.h")] static extern void gfx_plot(short mode, short x, short y, short pen);
        [DllImport("gfx.h")] static extern short gfx_pen(short mode, short pen);
        [DllImport("gfxcs.h")] static extern void gfxcs_blit(short at, byte[] src, short from, short w, short h);
        [DllImport("gfxcs.h")] static extern void gfxcs_blitm(short at, byte[] src, short from, short w, short h);
        [DllImport("gfxcs.h")] static extern void gfxcs_save(short at, byte[] to, short from, short w, short h);
        [DllImport("libc")] static extern short cs_errno();

        // what gfx_open sets: black, bright yellow, bright cyan, bright red, ..., a black border
        static byte[] pens = { 0, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 1, 16, 0 };

        // the mode the program has the screen in, -1 when it has not
        public static int Mode { get; private set; } = -1;

        // Takes the screen in Mode 0, 1 or 2: blank, the default pens. Only the program in the
        // foreground of the console on the screen may (not one started with &, not in a window).
        public static void Open(int mode)
        {
            if (mode < 0 || mode > 2)
                throw new ArgumentOutOfRangeException("mode", "Mode 0, 1 or 2.");
            if (gfx_open((short)mode) < 0)
            {
                int e = cs_errno();
                if (e == 16)
                    throw new InvalidOperationException("Another program has the screen.");
                throw new InvalidOperationException("Only the program in the foreground of the console on the screen can have it.");
            }
            Mode = mode;
            pens = new byte[] { 0, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 1, 16, 0 };
        }

        // gives it back: the console as it was (also when the program ends without this)
        public static void Close()
        {
            gfx_close();
            Mode = -1;
        }

        public static void SetInk(int pen, Colour colour)
        {
            pens[pen & 15] = (byte)colour;
            gfx_inks(pens);
        }

        public static void SetBorder(Colour colour)
        {
            pens[16] = (byte)colour;
            gfx_inks(pens);
        }

        // Sleeps until the next frame (a 50th of a second); while the user is on another console,
        // until they come back. True: the screen is blank again, in the program's mode and pens:
        // draw all of it.
        public static bool Wait() => gfx_wait() == 1;

        // true while the picture is on the screen (false while the user is on another console)
        public static bool Shown => gfx_state() == 0;

        // where the picture starts, 0-2047, even: hardware scrolling, by 2 bytes
        public static void Scroll(int offset) { gfx_scroll((short)offset); }

        public static int At(int x, int y) => ((y & 7) << 11) + (y >> 3) * 80 + x;

        // a byte all of whose pixels are that pen, for Fill
        public static byte Pen(int pen) => (byte)gfx_pen((short)Mode, (short)pen);

        // w bytes by h lines of data, from data[from], to the screen at `at`
        public static void Blit(int at, byte[] data, int from, int w, int h)
        {
            gfxcs_blit((short)at, data, (short)from, (short)w, (short)h);
        }

        // the same through a mask: pairs of bytes, the mask (1: keep the screen's bit) and the picture
        public static void BlitMasked(int at, byte[] data, int from, int w, int h)
        {
            gfxcs_blitm((short)at, data, (short)from, (short)w, (short)h);
        }

        // the screen to data[from]: what is under a sprite, to put back
        public static void Save(int at, byte[] data, int from, int w, int h)
        {
            gfxcs_save((short)at, data, (short)from, (short)w, (short)h);
        }

        public static void Fill(int at, byte value, int w, int h)
        {
            gfx_fill((short)at, value, (short)w, (short)h);
        }

        // screen to screen
        public static void Copy(int at, int from, int w, int h)
        {
            gfx_copy((short)at, (short)from, (short)w, (short)h);
        }

        // text in the system's font: a character is 4 bytes wide in Mode 0, 2 in Mode 1, 1 in Mode 2
        public static void Text(int at, string text, int pen, int paper)
        {
            gfx_text((short)Mode, (short)at, text, (short)pen, (short)paper);
        }

        // one pixel, x in pixels: slow, for what is no sprite
        public static void Plot(int x, int y, int pen)
        {
            gfx_plot((short)Mode, (short)x, (short)y, (short)pen);
        }
    }

    public static class Keyboard
    {
        [DllImport("gfx.h")] static extern short gfx_keys(byte[] matrix);

        static byte[] matrix = new byte[10];

        // what is down now (the 50 Hz scan's last look); IsDown then asks about one key
        public static void Read() { gfx_keys(matrix); }

        public static bool IsDown(Key key) => ((matrix[(int)key >> 3] >> ((int)key & 7)) & 1) != 0;
    }
}
