// LinCPC.Graphics.cs on the PC (plan item 49): the same classes as sdk/cs/lib/LinCPC.Graphics.cs, drawing
// into the screen's 16K (Cpc.cs) the way the CPC's routines do: gfx_blit and the others of
// src/low/ulib.asm, gfx_scene and gfx_glyphs of sdk/lib/libc.asm, gfx_text and gfx_plot of gfx.h. The
// window (Window.cs) shows those bytes. On the PC the screen is never lost: Wait and Check say false.
using System;
using LinCPC.Pc;

namespace LinCPC.Graphics
{
    public enum Colour
    {
        Black, Blue, BrightBlue, Red, Magenta, Mauve, BrightRed, Purple, BrightMagenta, Green, Cyan,
        SkyBlue, Yellow, White, PastelBlue, Orange, Pink, PastelMagenta, BrightGreen, SeaGreen,
        BrightCyan, Lime, PastelGreen, PastelCyan, BrightYellow, PastelYellow, BrightWhite
    }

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
        static readonly byte[] defaults = { 0, 24, 20, 6, 26, 0, 2, 8, 10, 12, 14, 16, 18, 22, 1, 16, 0 };

        public static int Mode { get; private set; } = -1;

        public static void Open(int mode)
        {
            if (mode < 0 || mode > 2)
                throw new ArgumentOutOfRangeException("mode", "Mode 0, 1 or 2.");
            Cpc.Start();
            lock (Cpc.Lock)
            {
                Array.Clear(Cpc.Ram, 0, Cpc.Ram.Length);
                Array.Copy(defaults, Cpc.Pens, 17);
                Cpc.Offset = 0;
                Cpc.Mode = mode;
                Array.Clear(Cpc.Hit, 0, 10);        // (gfx_open drains the presses)
                Keyboard.Drain();
            }
            Mode = mode;
        }

        public static void Close()
        {
            Cpc.Mode = -1;
            Mode = -1;
        }

        public static void SetInk(int pen, Colour colour) { Cpc.Pens[pen & 15] = (byte)colour; }
        public static void SetBorder(Colour colour) { Cpc.Pens[16] = (byte)colour; }

        public static bool Wait()
        {
            Cpc.WaitFrame();
            return false;
        }

        static int checks;

        public static bool Check()
        {
            if ((++checks & 15) == 0)
                Cpc.WaitFrame();
            else
                Cpc.Tick();
            return false;
        }

        public static bool Shown => true;

        public static void Scroll(int offset) { Cpc.Offset = offset & 0x7FE; }

        public static int At(int x, int y)
        {
            int col = (byte)x, line = (byte)y;
            return ((line & 7) << 11) + (line >> 3) * 80 + col;
        }

        static int Bit(int mode, int n, int pen)        // gfx_bit
        {
            int b = 0;
            if (mode == 1)
            {
                if ((pen & 1) != 0) b |= 128 >> n;
                if ((pen & 2) != 0) b |= 8 >> n;
            }
            else if (mode == 0)
            {
                if ((pen & 1) != 0) b |= 128 >> n;
                if ((pen & 2) != 0) b |= 8 >> n;
                if ((pen & 4) != 0) b |= 32 >> n;
                if ((pen & 8) != 0) b |= 2 >> n;
            }
            else if ((pen & 1) != 0)
                b = 128 >> n;
            return b;
        }

        internal static int PenByte(int mode, int pen)  // gfx_pen
        {
            int b = 0, n = mode == 0 ? 2 : mode == 1 ? 4 : 8;
            for (int i = 0; i < n; i++)
                b |= Bit(mode, i, pen);
            return b;
        }

        public static byte Pen(int pen) => (byte)PenByte((short)Mode, (short)pen);

        // the routines of src/low/ulib.asm: lines at `at`, each the next pixel line of the screen
        internal static void Lines(int at, int w, int h, Action<int, int> line)
        {
            if (Mode < 0)
                return;
            int a = Cpc.Addr((short)at & 0xFFFF);
            w &= 255;
            h &= 255;
            if (h == 0)
                h = 256;
            for (int l = 0; l < h; l++)
            {
                line(a, l);
                a = Cpc.Down1(a);
            }
        }

        public static void Blit(int at, byte[] data, int from, int w, int h)
        {
            int ww = w & 255;
            Lines(at, w, h, (a, l) =>
            {
                for (int i = 0; i < ww; i++)
                    Cpc.Poke(a + i & 0xFFFF, data[from + l * ww + i]);
            });
        }

        public static void BlitMasked(int at, byte[] data, int from, int w, int h)
        {
            int ww = w & 255;
            Lines(at, w, h, (a, l) =>
            {
                for (int i = 0; i < ww; i++)
                {
                    int s = from + (l * ww + i) * 2, d = a + i & 0xFFFF;
                    Cpc.Poke(d, (byte)(Cpc.Peek(d) & data[s] | data[s + 1]));
                }
            });
        }

        public static void Save(int at, byte[] data, int from, int w, int h)
        {
            int ww = w & 255;
            Lines(at, w, h, (a, l) =>
            {
                for (int i = 0; i < ww; i++)
                    data[from + l * ww + i] = Cpc.Peek(a + i & 0xFFFF);
            });
        }

        public static void Fill(int at, byte value, int w, int h)
        {
            int ww = w & 255;
            Lines(at, w, h, (a, l) =>
            {
                for (int i = 0; i < ww; i++)
                    Cpc.Poke(a + i & 0xFFFF, value);
            });
        }

        public static void Copy(int at, int from, int w, int h)
        {
            if (Mode < 0)
                return;
            int ww = w & 255, hh = h & 255, d = Cpc.Addr((short)at & 0xFFFF), s = Cpc.Addr((short)from & 0xFFFF);
            for (int l = 0; l < hh; l++)
            {
                for (int i = 0; i < ww; i++)
                    Cpc.Poke(d + i & 0xFFFF, Cpc.Peek(s + i & 0xFFFF));
                d = Cpc.Down1(d);
                s = Cpc.Down1(s);
            }
        }

        // gfx_text: the system's 8x8 font (on the PC the ASCII of Press Start 2P: Font8.cs)
        public static void Text(int at, string text, int pen, int paper)
        {
            int mode = Mode, w = mode == 0 ? 4 : mode == 1 ? 2 : 1, ppb = 8 / w;
            var cell = new byte[32];
            foreach (char ch in text)
            {
                int c = ch & 255;
                if (c > 127)
                    c = '?';
                for (int row = 0; row < 8; row++)
                {
                    int bits = Font8.Glyph(c, row);
                    for (int col = 0; col < w; col++)
                    {
                        int b = 0;
                        for (int i = 0; i < ppb; i++)
                            b |= Bit(mode, i, (bits & (128 >> (col * ppb + i))) != 0 ? pen : paper);
                        cell[row * w + col] = (byte)b;
                    }
                }
                Blit(at, cell, 0, w, 8);
                at += w;
            }
        }

        public static void Plot(int x, int y, int pen)
        {
            int mode = Mode, n = mode == 0 ? 2 : mode == 1 ? 4 : 8;
            int at = At(x / n, y);
            var b = new byte[1];
            Save(at, b, 0, 1, 1);
            b[0] = (byte)(b[0] & ~Bit(mode, x % n, 15) | Bit(mode, x % n, pen));
            Blit(at, b, 0, 1, 1);
        }

        public static int PixelBits(int n) => Mode == 0 ? (n == 0 ? 0xAA : 0x55) : Mode == 1 ? 0x88 >> n : 0x80 >> n;
    }

    // gfx_scene of sdk/lib/libc.asm, step by step (its 8-bit sums kept 8-bit)
    public class Scene
    {
        readonly byte[] hdr = new byte[16 + 256];
        readonly byte[] list, dirty, buf;

        public byte[] Sprites => list;
        readonly byte[] tiles, images;

        public readonly byte[] Map;
        public readonly int Columns, Rows, TileWidth, TileHeight;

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
            for (int b = 0; b < 256; b++)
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

        public void Put(int n, int x, int y, int image)
        {
            int at = n * 8;
            list[at] = (byte)x;
            list[at + 1] = (byte)y;
            list[at + 2] = (byte)image;
        }

        public void Hide(int n) { list[n * 8 + 2] = 255; }

        public void Touch(int column, int row) { dirty[row * Columns + column] = 1; }

        public void TouchAll()
        {
            Array.Fill(dirty, (byte)1);             // (a memset on the CPC)
        }

        public void Cover(int row, int rows)
        {
            hdr[7] = (byte)row;
            hdr[8] = (byte)rows;
        }

        int Cols => hdr[2];
        int RowsN => hdr[3];
        int TW => hdr[4];
        int TH => hdr[5];

        public void Flush()
        {
            int n = hdr[6];
            for (int i = 0; i < n; i++)                 // what moved: where it was and where it is
            {
                int s = i * 8;
                if (list[s] != list[s + 4] || list[s + 1] != list[s + 5] || list[s + 2] != list[s + 6])
                {
                    Mark(list[s + 6], list[s + 4], list[s + 5]);
                    Mark(list[s + 2], list[s], list[s + 1]);
                    list[s + 4] = list[s];
                    list[s + 5] = list[s + 1];
                    list[s + 6] = list[s + 2];
                }
            }
            for (int row = 0; row < RowsN; row++)
            {
                int r = row - hdr[7];
                if (r >= 0 && r < hdr[8])
                    continue;                           // covered by the program
                int col = 0;
                while (col < Cols)
                {
                    int d = row * Cols + col;
                    if (dirty[d] == 0)
                    {
                        col++;
                        continue;
                    }
                    int c0 = col, cells = 0;
                    while (col < Cols && dirty[row * Cols + col] != 0)
                    {
                        dirty[row * Cols + col] = 0;
                        col++;
                        cells++;
                    }
                    Region(row, c0, cells);
                }
            }
        }

        // the cells under image `image` at x, y (__scmark)
        void Mark(int image, int x, int y)
        {
            if (image == 255)
                return;
            int w = images[image * 4 + 2], h = images[image * 4 + 3];
            if (w == 0 || h == 0)
                return;
            int x1 = x + w - 1 & 255, y1 = y + h - 1 & 255;
            int col0 = x / TW, col1 = x1 / TW;
            if (col1 >= Cols)
                col1 = Cols - 1;
            if (col0 >= Cols)
                return;
            int row0 = y / TH, row1 = y1 / TH;
            if (row1 >= RowsN)
                row1 = RowsN - 1;
            if (row0 >= RowsN)
                return;
            for (int r = row0; ; r++)
            {
                for (int c = col0, k = (col1 - col0 + 1) & 255; ; c++)      // (the asm's count: 8 bits, at least once)
                {
                    dirty[r * Cols + c] = 1;
                    if (--k == 0)
                        break;
                }
                if (r >= row1)
                    break;
            }
        }

        // a run of `cells` cells of a row: the tiles, the sprites over them, then the screen (__screg)
        void Region(int row, int c0, int cells)
        {
            int W = cells * TW & 255, tw = TW, th = TH;
            for (int t = 0; t < cells; t++)
            {
                int tile = Map[row * Cols + c0 + t];
                int src = tile * tw * th;
                for (int l = 0; l < th; l++)
                    Array.Copy(tiles, src + l * tw, buf, t * tw + l * W, tw);
            }
            int rx = c0 * tw & 255, ry = row * th & 255;
            int n = hdr[6];
            for (int i = 0; i < n; i++)
                if (list[i * 8 + 2] != 255)
                    Sprite(i * 8, rx, ry, W);
            int x = hdr[0] + (c0 * tw & 255) & 255, y = ry + hdr[1] & 255;
            Screen.Blit(Screen.At(x, y), buf, 0, W, th);
        }

        void Sprite(int s, int rx, int ry, int W)
        {
            int image = list[s + 2], th = TH;
            int sx = list[s], sy = list[s + 1];
            int off = images[image * 4] | images[image * 4 + 1] << 8;
            int w = images[image * 4 + 2], h = images[image * 4 + 3];
            int bottom = ry + th & 255;
            if (sy >= bottom)
                return;
            int yend = sy + h & 255;
            if (yend <= ry)
                return;
            int xr = rx + W & 255, xend = sx + w & 255;
            if (xend <= rx || sx >= xr)
                return;
            int x0 = Math.Max(sx, rx), x1 = Math.Min(xend, xr), xn = x1 - x0 & 255;
            int y0 = Math.Max(sy, ry), y1 = Math.Min(yend, bottom), yn = y1 - y0 & 255;
            int src = off + (y0 - sy & 255) * w + (x0 - sx & 255);
            int dst = (y0 - ry & 255) * W + (x0 - rx & 255);
            for (int l = 0; l < yn; l++)
            {
                for (int b = 0; b < xn; b++)
                {
                    int v = images[src + b];
                    if (v != 0)
                        buf[dst + b] = (byte)(buf[dst + b] & hdr[16 + v] | v);
                }
                src += w;
                dst += W;
            }
        }
    }

    // gfx_glyphs of sdk/lib/libc.asm
    public class Font
    {
        readonly byte[] hdr = new byte[4 + 256];
        readonly byte[] glyphs, buf;
        public readonly int Height, Width;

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

        public void SetPens(int ink, int paper)
        {
            if (ink == inkNow && paper == paperNow)
                return;
            inkNow = ink;
            paperNow = paper;
            int ppb = hdr[2], patterns = 1 << ppb;
            int i = Screen.Pen(ink), p = Screen.Pen(paper);
            for (int pattern = 0; pattern < patterns; pattern++)
            {
                int b = 0;
                for (int n = 0; n < ppb; n++)
                {
                    int bits = Screen.PixelBits(n) & 255;
                    b |= ((pattern >> (ppb - 1 - n)) & 1) != 0 ? i & bits : p & bits;
                }
                hdr[4 + pattern] = (byte)b;
            }
        }

        public void Write(int x, int y, byte[] text, int from, int count)
        {
            if (count <= 0)
                return;
            if (count > 80)
                count = 80;
            int n = (byte)count, w = (byte)Width, at = (byte)x;
            if (n * w + at > 80)
                count = (80 - at) / w;
            Glyphs(Screen.At(x, y), text, from, count, buf, 0, 0);
        }

        public void Render(byte[] into, int offset, int stride, byte[] text, int from, int count)
        {
            if (count <= 0)
                return;
            if (offset < 0 || stride < count * Width || offset + (Height - 1) * stride + count * Width > into.Length)
                throw new ArgumentOutOfRangeException("offset", "The text does not fit there.");
            Glyphs(-1, text, from, count, into, offset, stride);
        }

        void Glyphs(int at, byte[] text, int from, int count, byte[] into, int off, int stride)
        {
            int h = hdr[0], w = hdr[1], ppb = hdr[2], n = count & 255;
            if (at != -1)
                stride = n * w;
            for (int g = 0; g < n; g++)
            {
                int rows = text[from + g] * h;
                for (int r = 0; r < h; r++)
                {
                    int c = glyphs[rows + r], d = off + g * w + r * stride;
                    for (int k = 0; k < w; k++)
                    {
                        int pattern = 0;
                        for (int b = 0; b < ppb; b++)
                        {
                            pattern = pattern << 1 | (c >> 7 & 1);
                            c = c << 1 & 255;
                        }
                        into[d + k] = hdr[4 + pattern];
                    }
                }
            }
            if (at != -1 && n > 0)
                Screen.Blit(at, into, off, stride, h);
        }
    }

    // Pictures in run-length coded lines (VrouvesCPC's art, tools/vrouves.py): a byte 1-127 is that many
    // bytes as they are, 129-255 the next byte (n - 128) times, 128 the end of a line, 0 the end of the
    // picture. UnpackLine gives where the next line starts, or -1 at the end of the picture.
    public static class Rle
    {
        public static int UnpackLine(byte[] data, int at, byte[] line, int to)
        {
            if (at < 0 || at >= data.Length || to < 0 || to > line.Length)
                throw new ArgumentOutOfRangeException("at");
            while (at < data.Length)
            {
                int c = data[at++];
                if (c == 0)
                    return -1;
                if (c == 128)
                    return at;
                if (c < 128)
                {
                    if (to + c > line.Length || at + c > data.Length)
                        break;
                    Array.Copy(data, at, line, to, c);
                    at += c;
                }
                else
                {
                    c -= 128;
                    if (to + c > line.Length || at >= data.Length)
                        break;
                    Array.Fill(line, data[at++], to, c);
                }
                to += c;
            }
            throw new ArgumentException("The line does not fit, or the data ends inside it.");
        }
    }

    public static class Keyboard
    {
        static byte[] matrix = new byte[10];
        static readonly byte[] sincePress = new byte[10];

        internal static void Drain() { Array.Clear(sincePress, 0, 10); }

        // what is down (GFX_KEYS); the presses since the last look are kept apart (GFX_PRESS)
        static void Keys(byte[] into)
        {
            lock (Cpc.Lock)
                for (int i = 0; i < 10; i++)
                {
                    into[i] = Cpc.Down[i];
                    sincePress[i] |= Cpc.Hit[i];
                    Cpc.Hit[i] = 0;
                }
        }

        public static void Read() { Keys(matrix); }

        public static bool Read(byte[] keys)
        {
            if (keys.Length < 10)
                throw new ArgumentException("Ten bytes for the keys, or twenty.", "keys");
            Keys(keys);
            int n = 10, any = 0;
            if (keys.Length >= 20)
            {
                n = 20;
                for (int i = 0; i < 10; i++)
                {
                    keys[10 + i] = sincePress[i];
                    sincePress[i] = 0;
                }
            }
            for (int i = 0; i < n; i++)
                any |= keys[i];
            return any != 0;
        }

        public static bool IsDown(Key key) => ((matrix[(int)key >> 3] >> ((int)key & 7)) & 1) != 0;
    }
}
