using LinCPC.Bridge.Files;
using LinCPC.Bridge.Reader;

namespace LinCPC.Bridge.Desk;

/// <summary>
/// What an Amstrad sees of the PC's screen (plan item 258): a part of it, as large as it is near, in the bytes of the CPC's screen in
/// one of its modes; and what of that has changed since the last time, as pieces that LinCPC puts there with one call each.
/// The shades are a pattern that stands still: what does not change on the PC does not change here either.
/// </summary>
public sealed class View
{
    public const int Lines = 200;
    static readonly int[] Across = [0, 1600, 1280, 960, 640, 480, 320];     // so many of the PC's pixels side by side; 0: all
    static readonly int[] Bayer = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5];
    readonly int _w, _h;
    readonly byte[] _shown = new byte[80 * Lines], _now = new byte[80 * Lines];
    byte[] _inks = new byte[16];
    byte[] _near = [];                                      // of each colour, 4 bits of red, green and blue: the pens
    bool _all = true, _newInks = true, _choose = true;

    public int Mode { get; private set; } = 2;
    public int Zoom { get; private set; }
    public int X { get; private set; }
    public int Y { get; private set; }
    (double X, double Y, double W, double H) _part;

    public View(int w, int h)
    {
        (_w, _h) = (w, h);
        (X, Y) = (w / 2, h / 2);
        Place(true);
    }

    int Wide => Mode == 0 ? 160 : Mode == 1 ? 320 : 640;

    /// <summary>The part that is seen: with the pointer in it, moved no more than it must be.</summary>
    void Place(bool middle)
    {
        double w = Across[Zoom] == 0 ? 0 : Math.Min(Across[Zoom], _w), h;        // (the CPC's screen is 320 to 200)
        if (w == 0)
            w = Math.Max(_w, _h / .625);                    // all of it, whatever its shape
        h = w * .625;
        double x = middle ? X - w / 2 : _part.X, y = middle ? Y - h / 2 : _part.Y, edge = w / 16;
        if (X < x + edge) x = X - edge;
        if (X > x + w - edge) x = X - w + edge;
        if (Y < y + edge) y = Y - edge;
        if (Y > y + h - edge) y = Y - h + edge;
        x = w >= _w ? (_w - w) / 2 : Math.Clamp(x, 0, _w - w);
        y = h >= _h ? (_h - h) / 2 : Math.Clamp(y, 0, _h - h);
        _part = (x, y, w, h);
    }

    /// <summary>The mouse has gone so many steps, each a dot of Mode 1.</summary>
    public void Go(int dx, int dy)
    {
        double k = _part.W / 320;
        X = Math.Clamp(X + (int)Math.Round(dx * k), 0, _w - 1);
        Y = Math.Clamp(Y + (int)Math.Round(dy * k), 0, _h - 1);
        Place(false);
    }

    public void Nearer(int by)
    {
        int z = Zoom;
        do
            z += by;
        while (z > 0 && z < Across.Length && Across[z] >= _w);
        if (z < 0 || z >= Across.Length)
            return;
        Zoom = z;
        Place(true);
    }

    public void Turn(int mode)
    {
        Mode = mode;
        _all = _choose = true;
    }

    /// <summary>The colours that serve best what is seen just now.</summary>
    public void Colours() => _choose = true;

    /// <summary>The Amstrad's screen is empty: all of it again.</summary>
    public void Again() => _all = _newInks = true;

    // ---- a picture of it ------------------------------------------------------------------------------------
    float[] Scaled(byte[] pc)                               // the part, Wide x 200 dots, red, green, blue: each dot the middle of what it covers
    {
        int w = Wide;
        var o = new float[w * Lines * 3];
        var from = new int[w + 1];
        for (int i = 0; i <= w; i++)
            from[i] = (int)Math.Floor(_part.X + _part.W * i / w);
        for (int y = 0; y < Lines; y++)
        {
            int y0 = (int)Math.Floor(_part.Y + _part.H * y / Lines), y1 = Math.Max(y0 + 1, (int)Math.Floor(_part.Y + _part.H * (y + 1) / Lines));
            if (y1 <= 0 || y0 >= _h)
                continue;
            (y0, y1) = (Math.Max(0, y0), Math.Min(_h, y1));
            for (int x = 0; x < w; x++)
            {
                int x0 = Math.Max(0, from[x]), x1 = Math.Min(_w, Math.Max(from[x] + 1, from[x + 1]));
                if (x1 <= x0)
                    continue;
                int r = 0, g = 0, b = 0;
                for (int yy = y0; yy < y1; yy++)
                    for (int at = (yy * _w + x0) * 4, end = (yy * _w + x1) * 4; at < end; at += 4)
                    {
                        b += pc[at];
                        g += pc[at + 1];
                        r += pc[at + 2];
                    }
                float n = (y1 - y0) * (x1 - x0);
                int k = 3 * (y * w + x);
                (o[k], o[k + 1], o[k + 2]) = (r / n, g / n, b / n);
            }
        }
        return o;
    }

    void Pens(float[] p)                                    // their colours, and which is the nearest of 4,096
    {
        int n = Mode == 0 ? 16 : Mode == 1 ? 4 : 2;
        int[] c = Mode == 2 ? [0, 26] : [.. ScreenPicture.Choose(p, n, [0, 26])];
        Array.Sort(c);
        _inks = new byte[16];
        for (int i = 0; i < 16; i++)
            _inks[i] = (byte)c[i < n ? i : 0];
        _near = new byte[4096];
        for (int v = 0; v < 4096; v++)
        {
            float r = (v >> 8) * 17, g = (v >> 4 & 15) * 17, b = (v & 15) * 17, low = float.MaxValue;
            for (int i = 0; i < n; i++)
            {
                var q = CpcPicture.Colour(c[i]);
                float d = .3f * (r - q.Red) * (r - q.Red) + .55f * (g - q.Green) * (g - q.Green) + .15f * (b - q.Blue) * (b - q.Blue);
                if (d < low)
                    (low, _near[v]) = (d, (byte)i);
            }
        }
        (_choose, _newInks, _all) = (false, true, true);
    }

    void Draw(byte[] pc)
    {
        var p = Scaled(pc);
        if (_choose)
            Pens(p);
        int w = Wide, each = w / 80;
        float gap = Mode == 0 ? 50 : Mode == 1 ? 90 : 150;
        var grey = new float[w * Lines];
        for (int i = 0; i < grey.Length; i++)
            grey[i] = .3f * p[3 * i] + .59f * p[3 * i + 1] + .11f * p[3 * i + 2];
        Array.Clear(_now);
        for (int y = 0; y < Lines; y++)
            for (int x = 0; x < w; x++)
            {
                int i = 3 * (y * w + x);
                int g = y * w + x;
                float v = grey[g];                          // (at the edge of something, a letter's above all, a pattern is only dust)
                bool edge = x > 0 && Math.Abs(v - grey[g - 1]) > 40 || x < w - 1 && Math.Abs(v - grey[g + 1]) > 40 || y > 0 && Math.Abs(v - grey[g - w]) > 40 || y < Lines - 1 && Math.Abs(v - grey[g + w]) > 40;
                float t = edge ? Paper(grey, w, x, y) > 127 ? -48 : 48 : gap * ((Bayer[(y & 3) * 4 + (x & 3)] + .5f) / 16 - .5f);
                int pen;
                if (Mode == 2)
                    pen = v + t > 127 ? 1 : 0;
                else
                {
                    static int Four(float v) => (int)Math.Clamp(v / 17 + .5f, 0, 15);
                    pen = _near[Four(p[i] + t) << 8 | Four(p[i + 1] + t) << 4 | Four(p[i + 2] + t)];
                }
                int k = x % each;
                _now[y * 80 + x / each] |= (byte)(Mode switch
                {
                    2 => pen << 7 - k,
                    1 => (pen & 1) << 7 - k | (pen >> 1) << 3 - k,
                    _ => ((pen & 1) << 7 | (pen & 2) << 2 | (pen & 4) << 3 | (pen & 8) >> 2) >> k
                });
            }
        Pointer();
    }

    /// <summary>How light it is round about: thin strokes, half grey when there are two of the PC's lines to one, are to be seen on it.</summary>
    static float Paper(float[] grey, int w, int x, int y)
    {
        float sum = 0;
        int n = 0;
        for (int yy = Math.Max(0, y - 2); yy <= Math.Min(Lines - 1, y + 2); yy++)
            for (int xx = Math.Max(0, x - 4); xx <= Math.Min(w - 1, x + 4); xx += 2, n++)
                sum += grey[yy * w + xx];
        return sum / n;
    }

    static readonly string[] Arrow = ["#", "##", "#.#", "#..#", "#...#", "#....#", "#...###", "#.##", "##.#", "#..#", "...#"];

    void Pointer()                                          // (the PC's own is in no picture of its screen)
    {
        int px = (int)((X - _part.X) * 320 / _part.W), py = (int)((Y - _part.Y) * Lines / _part.H), each = Wide / 80;
        int dark = Array.IndexOf(_inks, (byte)0), light = Array.IndexOf(_inks, (byte)26);
        for (int r = 0; r < Arrow.Length; r++)
            for (int k = 0; k < Arrow[r].Length; k++)
            {
                int pen = Arrow[r][k] == '#' ? dark : light, y = py + r;
                if (y >= Lines || r == 10 && k < 3)
                    continue;
                for (int x = (px + k) * Wide / 320, end = Math.Max(x + 1, (px + k + 1) * Wide / 320); x < end && x < Wide; x++)
                {
                    int n = x % each;
                    byte mask = (byte)((Mode == 2 ? 0x80 : Mode == 1 ? 0x88 : 0xAA) >> n);
                    byte bits = Mode switch { 2 => (byte)(pen * 255), 1 => (byte)((pen & 1) * 0xF0 | (pen >> 1) * 0x0F), _ => (byte)((pen & 1) * 0xC0 | (pen >> 1 & 1) * 0x0C | (pen >> 2 & 1) * 0x30 | (pen >> 3) * 0x03) };
                    _now[y * 80 + x / each] = (byte)(_now[y * 80 + x / each] & ~mask | bits & mask);
                }
            }
    }

    // ---- what has changed ---------------------------------------------------------------------------------------
    // Pieces: 'I' and 16 colours; 'M', the mode, and the colours: the screen is empty then; 'R' at (2, as gfx_at has it), bytes across,
    // lines, and the bytes, line by line; 'P' the same, packed: 1 to 127 so many bytes as they are, 128 + n the next one n times;
    // 'F' at, a byte, across, lines: that byte all over.
    public const int Largest = 1200;                        // bytes of a piece

    public List<byte[]> Frame(byte[] pc)
    {
        Draw(pc);
        var o = new List<byte[]>();
        if (_all)
        {
            o.Add([(byte)'M', (byte)Mode, .. _inks]);
            Array.Clear(_shown);
        }
        else if (_newInks)
            o.Add([(byte)'I', .. _inks]);
        _all = _newInks = false;
        for (int y = 0; y < Lines; y += 8)                  // rows of eight lines, in them the columns that are others
            for (int x = 0; x < 80;)
            {
                if (!Other(x, y))
                {
                    x++;
                    continue;
                }
                int end = x + 1, still = 0;
                for (int k = x + 1; k < 80 && still < 4; k++)
                    if (Other(k, y))
                        (end, still) = (k + 1, 0);
                    else
                        still++;
                Piece(x, y, end - x, o);
                x = end;
            }
        return o;
    }

    bool Other(int x, int y)
    {
        for (int k = 0; k < 8; k++)
            if (_now[(y + k) * 80 + x] != _shown[(y + k) * 80 + x])
                return true;
        return false;
    }

    void Piece(int x, int y, int w, List<byte[]> o)
    {
        int top = 0, h = 8;                                 // (only the lines that are others)
        bool Same(int k) => _now.AsSpan((y + k) * 80 + x, w).SequenceEqual(_shown.AsSpan((y + k) * 80 + x, w));
        while (Same(top))
            top++;
        while (Same(h - 1))
            h--;
        h -= top;
        y += top;
        var b = new byte[w * h];
        for (int k = 0; k < h; k++)
        {
            _now.AsSpan((y + k) * 80 + x, w).CopyTo(b.AsSpan(k * w));
            _now.AsSpan((y + k) * 80 + x, w).CopyTo(_shown.AsSpan((y + k) * 80 + x));
        }
        int at = ((y & 7) << 11) + (y >> 3) * 80 + x;
        if (b.All(v => v == b[0]))
        {
            o.Add([(byte)'F', (byte)at, (byte)(at >> 8), b[0], (byte)w, (byte)h]);
            return;
        }
        var p = Packed(b);
        o.Add(p.Count < b.Length * 3 / 4 ? [(byte)'P', (byte)at, (byte)(at >> 8), (byte)w, (byte)h, .. p] : [(byte)'R', (byte)at, (byte)(at >> 8), (byte)w, (byte)h, .. b]);
    }

    static List<byte> Packed(byte[] b)
    {
        var o = new List<byte>();
        for (int i = 0, from = 0; i <= b.Length;)
        {
            int n = 1;
            while (i < b.Length && i + n < b.Length && n < 127 && b[i + n] == b[i])
                n++;
            if (i == b.Length || n > 5)                     // (each run costs LinCPC a call: a short one is not worth it)
            {
                for (; from < i; from += 127)
                {
                    int k = Math.Min(127, i - from);
                    o.Add((byte)k);
                    o.AddRange(b.AsSpan(from, k));
                }
                if (i == b.Length)
                    break;
                o.Add((byte)(128 + n));
                o.Add(b[i]);
                i += n;
                from = i;
            }
            else
                i++;
        }
        return o;
    }
}
