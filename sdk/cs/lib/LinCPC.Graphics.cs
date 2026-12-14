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
//     Scene       a map of tiles with sprites over it, drawn where it changed, without flicker
//     Font        text in a font of the program's own, on the screen or into memory
//     Rle         pictures in run-length coded lines, a line at a time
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

        static int checks;

        // Wait without the sleep for the next frame, for a loop that takes longer than a frame anyway:
        // true when the screen was lost and is back (draw all of it); while the user is on another
        // console it sleeps until they come back, as Wait does. (Every 16th time it is Wait: so a
        // switch away and back between two calls is not missed, at the cost of a frame now and then.)
        public static bool Check()
        {
            if (gfx_state() != 0 || (++checks & 15) == 0)
                return gfx_wait() == 1;
            return false;
        }

        // true while the picture is on the screen (false while the user is on another console)
        public static bool Shown => gfx_state() == 0;

        // where the picture starts, 0-2047, even: hardware scrolling, by 2 bytes
        public static void Scroll(int offset) { gfx_scroll((short)offset); }

        public static int At(int x, int y)
        {
            int col = (byte)x, line = (byte)y;      // (0-79 and 0-199: as bytes it is worked out in 16 bits)
            return ((line & 7) << 11) + (line >> 3) * 80 + col;
        }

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

        // the bits of a byte that pixel n of it (0: the leftmost) has in the mode the screen is in
        public static int PixelBits(int n) => Mode == 0 ? (n == 0 ? 0xAA : 0x55) : Mode == 1 ? 0x88 >> n : 0x80 >> n;
    }

    // A map of tiles with sprites over it, drawn without flicker (docs/GAMES.md, section 7). The
    // program moves its sprites with Put and changes tiles in Map; Flush then puts on the screen only
    // the cells where something changed: the cells under where each sprite was and where it is now,
    // and those given to Touch. Each row of such cells is composed off the screen first, the tiles
    // and then every sprite over them, in the order of their numbers (the last on top), and written
    // in one go, so nothing is seen half drawn. Sprites are the bytes of the screen's mode with pen 0
    // not drawn (tools/mksprite.py --no-mask). The work is done by the C library (scene_flush).
    public class Scene
    {
        [DllImport("gfxcs.h")] static extern void gfxcs_scene(byte[] hdr, byte[] tiles, byte[] map, byte[] images, byte[] list, byte[] dirty, byte[] buf);

        readonly byte[] hdr = new byte[16 + 256];
        readonly byte[] list, dirty, buf;

        // The sprites themselves, 8 bytes each: x, y, image (255: none); the other five are the scene's.
        // What Put and Hide change; a game with many sprites sets them here, without a call for each.
        public byte[] Sprites => list;
        readonly byte[] tiles, images;

        // The tile number of each cell, a row after the other: change one, then Touch it.
        public readonly byte[] Map;
        public readonly int Columns, Rows, TileWidth, TileHeight;

        // x, y: where the map is on the screen (bytes, lines); columns x rows tiles of tileWidth bytes
        // by tileHeight lines, each tileWidth * tileHeight bytes of `tiles`; map: a tile number for each
        // cell. images: the sprites' pictures: for each, its place in `images` (2 bytes), its width in
        // bytes and its height in lines, then the pictures themselves. sprites: how many there may be.
        // Open the screen first: the scene takes the mode it is in.
        public Scene(int x, int y, int columns, int rows, int tileWidth, int tileHeight, byte[] tiles, byte[] map,
                     byte[] images, int sprites)
        {
            if (Screen.Mode < 0)
                throw new InvalidOperationException("Open the screen first.");
            if (columns < 1 || rows < 1 || x + columns * tileWidth > 80 || y + rows * tileHeight > 200
                || sprites < 0 || sprites > 255 || map.Length < columns * rows)
                throw new ArgumentOutOfRangeException("columns", "The map does not fit on the screen.");
            Columns = columns;
            Rows = rows;
            TileWidth = tileWidth;
            TileHeight = tileHeight;
            this.tiles = tiles;
            this.images = images;
            Map = map;
            hdr[0] = (byte)x;
            hdr[1] = (byte)y;
            hdr[2] = (byte)columns;
            hdr[3] = (byte)rows;
            hdr[4] = (byte)tileWidth;
            hdr[5] = (byte)tileHeight;
            hdr[6] = (byte)sprites;
            int ppb = Screen.Mode == 0 ? 2 : Screen.Mode == 1 ? 4 : 8;
            for (int b = 0; b < 256; b++)           // a pixel of pen 0 leaves the screen's pixel
            {
                int keep = 0;
                for (int n = 0; n < ppb; n++)
                {
                    int bits = Screen.PixelBits(n);
                    if ((b & bits) == 0)
                        keep |= bits;
                }
                hdr[16 + b] = (byte)keep;
            }
            list = new byte[sprites * 8];
            for (int i = 0; i < sprites; i++)
            {
                list[i * 8 + 2] = 255;
                list[i * 8 + 6] = 255;
            }
            dirty = new byte[columns * rows];
            buf = new byte[columns * tileWidth * tileHeight];
            TouchAll();
        }

        // Sprite n shows image `image` at x (bytes), y (lines) of the map.
        public void Put(int n, int x, int y, int image)
        {
            int at = n * 8;
            list[at] = (byte)x;
            list[at + 1] = (byte)y;
            list[at + 2] = (byte)image;
        }

        // Sprite n shows nothing.
        public void Hide(int n) { list[n * 8 + 2] = 255; }

        // The cell is drawn again at the next Flush (its tile changed, say).
        public void Touch(int column, int row) { dirty[row * Columns + column] = 1; }

        // All of it: when the screen was lost (Screen.Wait), or at the start.
        public void TouchAll()
        {
            Array.Fill(dirty, (byte)1);             // (a memset on the CPC)
        }

        // Rows the program draws itself for a while (a message over the map): Flush leaves them alone,
        // and draws what changed there when they are uncovered (Cover(0, 0)).
        public void Cover(int row, int rows)
        {
            hdr[7] = (byte)row;
            hdr[8] = (byte)rows;
        }

        // What changed since the last Flush, on the screen.
        public void Flush() { gfxcs_scene(hdr, tiles, Map, images, list, dirty, buf); }
    }

    // A font of glyphs one byte wide at most (a row a byte, the leftmost pixel in bit 7), written in
    // two pens of the screen's mode (docs/GAMES.md, section 7). Text is glyph numbers.
    public class Font
    {
        [DllImport("gfxcs.h")] static extern void gfxcs_glyphs(short at, byte[] hdr, byte[] glyphs, byte[] text, short from, short n, byte[] buf, short off, short stride);

        readonly byte[] hdr = new byte[4 + 256];
        readonly byte[] glyphs, buf;
        public readonly int Height, Width;

        // glyphs: height bytes each; width: the pixels of a glyph on the screen (a whole number of bytes
        // of the mode: 2, 4, 6 or 8 in Mode 0). Open the screen first.
        public Font(byte[] glyphs, int height, int width)
        {
            if (Screen.Mode < 0)
                throw new InvalidOperationException("Open the screen first.");
            int ppb = Screen.Mode == 0 ? 2 : Screen.Mode == 1 ? 4 : 8;
            if (width < ppb || width > 8 || width % ppb != 0 || height < 1)
                throw new ArgumentOutOfRangeException("width", "A glyph is whole bytes of the screen wide.");
            this.glyphs = glyphs;
            Height = height;
            Width = width / ppb;
            hdr[0] = (byte)height;
            hdr[1] = (byte)Width;
            hdr[2] = (byte)ppb;
            buf = new byte[80 * height];
            SetPens(1, 0);
        }

        int inkNow = -1, paperNow = -1;
        readonly byte[] pixelBits = new byte[8];

        // The pens of the glyphs' pixels and of the rest.
        public void SetPens(int ink, int paper)
        {
            if (ink == inkNow && paper == paperNow)
                return;                             // (a game sets them before every text)
            inkNow = ink;
            paperNow = paper;
            int ppb = hdr[2] == 2 ? 2 : hdr[2] == 4 ? 4 : 8, patterns = 1 << ppb;
            int i = Screen.Pen(ink), p = Screen.Pen(paper);
            byte[] bits = pixelBits;                // (the masks once: no call of the library a bit)
            for (int n = 0; n < ppb; n++)
                bits[n] = (byte)Screen.PixelBits(n);
            for (int pattern = 0; pattern < patterns; pattern++)
            {
                int b = 0;
                for (int n = 0, m = patterns >> 1; n < ppb; n++, m >>= 1)
                    b |= (pattern & m) != 0 ? i & bits[n] : p & bits[n];
                hdr[4 + pattern] = (byte)b;
            }
        }

        // count glyphs of text, from text[from], at x (bytes), y (lines): count * Width bytes wide.
        public void Write(int x, int y, byte[] text, int from, int count)
        {
            if (count <= 0)
                return;
            if (count > 80)
                count = 80;
            int n = (byte)count, w = (byte)Width, at = (byte)x;     // (worked out in 16 bits)
            if (n * w + at > 80)
                count = (80 - at) / w;
            gfxcs_glyphs((short)Screen.At(x, y), hdr, glyphs, text, (short)from, (short)count, buf, 0, 0);
        }

        // The same into memory: the glyphs' lines into `into` from `offset`, a line every `stride` bytes
        // (a picture of a program's own: tiles, a sprite).
        public void Render(byte[] into, int offset, int stride, byte[] text, int from, int count)
        {
            if (count <= 0)
                return;
            if (offset < 0 || stride < count * Width || offset + (Height - 1) * stride + count * Width > into.Length)
                throw new ArgumentOutOfRangeException("offset", "The text does not fit there.");
            gfxcs_glyphs(-1, hdr, glyphs, text, (short)from, (short)count, into, (short)offset, (short)stride);
        }
    }

    // Pictures in run-length coded lines (VrouvesCPC's art, tools/vrouves.py): a byte 1-127 is that many
    // bytes as they are, 129-255 the next byte (n - 128) times, 128 the end of a line, 0 the end of the
    // picture. UnpackLine gives where the next line starts, or -1 at the end of the picture.
    public static class Rle
    {
        [DllImport("gfxcs.h")] static extern short gfxcs_unrle(byte[] src, short at, short n, byte[] dst, short to, short room);

        public static int UnpackLine(byte[] data, int at, byte[] line, int to)
        {
            if (at < 0 || at >= data.Length || to < 0 || to > line.Length)
                throw new ArgumentOutOfRangeException("at");
            int n = data.Length > 32767 ? 32767 : data.Length, room = line.Length - to;
            int r = gfxcs_unrle(data, (short)at, (short)n, line, (short)to, (short)(room > 32767 ? 32767 : room));
            if (r == -2)
                throw new ArgumentException("The line does not fit, or the data ends inside it.");
            return r;
        }
    }

    public static class Keyboard
    {
        [DllImport("gfx.h")] static extern short gfx_keys(byte[] matrix);
        [DllImport("gfxcs.h")] static extern short gfxcs_keys(byte[] keys, short n);

        static byte[] matrix = new byte[10];

        // what is down now (the 50 Hz scan's last look); IsDown then asks about one key
        public static void Read() { gfx_keys(matrix); }

        // The same into the program's own bytes, a bit a key: key k is down when bit k & 7 of
        // keys[k >> 3] is 1 (or it went down since the last look: a short press between two looks
        // counts). A game that asks about many keys every frame tests them there, without a call for
        // each. With 20 bytes, the second ten are the keys that went down since the last look: a
        // second press, not a key held down.
        // into 10 bytes (what is down) or 20 (and what was pressed since the last look): true if any key is
        // down or was pressed (a game need look no further when none is)
        public static bool Read(byte[] keys)
        {
            if (keys.Length < 10)
                throw new ArgumentException("Ten bytes for the keys, or twenty.", "keys");
            return gfxcs_keys(keys, (short)(keys.Length >= 20 ? 20 : 10)) != 0;
        }

        public static bool IsDown(Key key) => ((matrix[(int)key >> 3] >> ((int)key & 7)) & 1) != 0;
    }
}
