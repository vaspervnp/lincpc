using LinCPC.Fetch;
using SkiaSharp;

namespace LinCPC.Bridge.Reader;

/// <summary>
/// Which part of a picture somebody wants to see: Z times twice as near as all of it, around X, Y, both in 1024ths of its
/// width. Web says it and keeps nothing of how it is worked out: behind the picture's lines stands what is shown, Z,
/// the middle, and how much of the picture that is across and down.
/// </summary>
public sealed record Look(int Z, int X, int Y)
{
    public const int Lines = 133;                           // that a window of Web has for a picture
    public static readonly Look All = new(0, 512, 0);

    /// <summary>w, h: the picture's; first: the lines of it that are seen first (a page is longer). Scale: dots of the CPC for one of its.</summary>
    public (double X, double Y, double W, double H, double Scale, byte[] Tail) Part(double w, double h, double first, int columns, int mode)
    {
        double across = columns * (mode == 0 ? 8 : 4), all = Math.Min(1, Math.Min(across / w, Lines / first)), unit = w / 1024;
        int z = Math.Clamp(Z, 0, 8);
        while (z > 0 && all * (1 << z) > 4)                 // (its dots are large squares by then)
            z--;
        double s = all * (1 << z), pw = Math.Min(w, across / s), ph = Math.Min(h, Lines / s);
        double x = Math.Clamp(X * unit - pw / 2, 0, w - pw), y = Math.Clamp(Y * unit - ph / 2, 0, h - ph);
        var tail = new byte[9];
        tail[0] = (byte)z;
        double[] v = [(x + pw / 2) / unit, (y + ph / 2) / unit, pw / unit, ph / unit];
        for (int i = 0; i < 4; i++)
            BitConverter.TryWriteBytes(tail.AsSpan(1 + 2 * i), (short)Math.Clamp(Math.Round(v[i]), 0, 32000));
        return (x, y, pw, ph, s, tail);
    }
}

/// <summary>
/// A picture of the web (PNG, JPEG, WebP, GIF ...) in the bytes of the CPC's screen, as Web keeps one for the desktop
/// (sdk/desk/gifpic.cpp makes the same of a GIF there): 'L', then 'P', '0' or '2' for Modes 1, 0 and 2, the bytes of a
/// line, the lines; in Mode 0 the colours of pens 4 to 15; and the lines. Smaller to fit, never larger; what is missing
/// in pens is spread over the neighbours (Floyd and Steinberg).
/// </summary>
public static class CpcPicture
{
    internal const int MostPixels = 60_000_000;

    /// <summary>
    /// columns: the page's, four pixels of Mode 1 each (of Mode 0 on a desktop in that). inks: the colours of the desktop's
    /// pens 0 to 3. look: the part of it that is wanted; tail: what is known of that already, for a picture that was made for it.
    /// </summary>
    public static byte[] Make(byte[] file, int mode, int columns, int[] inks, Look? look = null, byte[]? tail = null)
    {
        columns = Math.Clamp(columns, 8, 80);
        using var data = SKData.CreateCopy(file);
        using var codec = SKCodec.Create(data) ?? throw new PageFault("No picture that can be shown.");
        var info = codec.Info;
        if ((long)info.Width * info.Height > MostPixels || info.Width < 1 || info.Height < 1)
            throw new PageFault("The picture is too large.");
        bool turned = codec.EncodedOrigin is SKEncodedOrigin.LeftTop or SKEncodedOrigin.RightTop or SKEncodedOrigin.RightBottom or SKEncodedOrigin.LeftBottom;
        double w = turned ? info.Height : info.Width, h = turned ? info.Width : info.Height;
        double done = mode == 1 ? 1 : 0.5;                  // (what comes with a tail is as large as it will be, or twice: LiveTab.Picture)
        var (px, py, pw, ph, less, found) = tail != null ? (0, 0, Math.Min(w, columns * (mode == 0 ? 8 : 4) / done), Math.Min(h, Look.Lines / done), done, tail)
            : (look ?? Look.All).Part(w, h, h, columns, mode);
        int high = Math.Max(1, (int)Math.Round(ph * less));
        double wide = Math.Max(1, pw * less);
        int across = Math.Max(1, (int)Math.Round(mode == 0 ? wide / 2 : mode == 2 ? wide * 2 : wide));

        var scaled = codec.GetScaledDimensions((float)Math.Min(1, less * 2));      // (a JPEG is read smaller at once)
        using var whole = new SKBitmap(new SKImageInfo(scaled.Width, scaled.Height, SKColorType.Rgba8888, SKAlphaType.Premul));
        if (codec.GetPixels(whole.Info, whole.GetPixels()) is not (SKCodecResult.Success or SKCodecResult.IncompleteInput or SKCodecResult.ErrorInInput))
            throw new PageFault("The picture is damaged.");
        (double, double)? range = null;
        using var small = new SKBitmap(new SKImageInfo(across, high, SKColorType.Rgba8888, SKAlphaType.Premul));
        using (var c = new SKCanvas(small))
        using (var image = SKImage.FromBitmap(whole))
        {
            // what is transparent is the paper: its colour, or by light the step that pen 0 stands for
            byte grey = (byte)(inks.Take(mode == 2 ? 2 : 4).Count(i => i < inks[0]) * 255 / (mode == 2 ? 1 : 3));
            c.Clear(mode == 0 ? Colour(inks[0]) : new SKColor(grey, grey, grey));
            c.Scale((float)(across / pw), (float)(high / ph));
            c.Translate((float)-px, (float)-py);
            Turn(c, codec.EncodedOrigin, (float)w, (float)h);
            float iw = turned ? (float)h : (float)w, ih = turned ? (float)w : (float)h;
            c.DrawImage(image, SKRect.Create(iw, ih), new SKSamplingOptions(SKFilterMode.Linear, SKMipmapMode.Linear));
            if (found[0] > 0 && tail == null && mode != 0)      // (nearer, it is as light as it was: the range is the whole picture's)
            {
                using var all = new SKBitmap(new SKImageInfo(100, 100, SKColorType.Rgba8888, SKAlphaType.Premul));
                using var a = new SKCanvas(all);
                a.Clear(new SKColor(grey, grey, grey));
                a.DrawImage(image, SKRect.Create(100, 100), new SKSamplingOptions(SKFilterMode.Linear, SKMipmapMode.Linear));
                range = Range(Lights(all.Pixels));
            }
        }
        var pixels = small.Pixels;
        byte[] made = mode == 0 ? Sixteen(pixels, across, high, inks) : Light(pixels, across, high, inks, mode == 2, range);
        return look != null || tail != null ? [.. made, .. found] : made;
    }

    internal static void Turn(SKCanvas c, SKEncodedOrigin o, float w, float h)       // as the camera was held
    {
        switch (o)
        {
            case SKEncodedOrigin.TopRight: c.Translate(w, 0); c.Scale(-1, 1); break;
            case SKEncodedOrigin.BottomRight: c.Translate(w, h); c.RotateDegrees(180); break;
            case SKEncodedOrigin.BottomLeft: c.Translate(0, h); c.Scale(1, -1); break;
            case SKEncodedOrigin.LeftTop: c.RotateDegrees(90); c.Scale(1, -1); break;
            case SKEncodedOrigin.RightTop: c.Translate(w, 0); c.RotateDegrees(90); break;
            case SKEncodedOrigin.RightBottom: c.Translate(w, h); c.RotateDegrees(90); c.Scale(-1, 1); break;
            case SKEncodedOrigin.LeftBottom: c.Translate(0, h); c.RotateDegrees(-90); break;
        }
    }

    static byte Level(int n) => n == 0 ? (byte)0 : n == 1 ? (byte)128 : (byte)255;

    internal static SKColor Colour(int c) => new(Level(c / 3 % 3), Level(c / 9), Level(c % 3));    // (green 9, red 3, blue 1)

    // ---- Modes 1 and 2: by light. The pens stand for even steps of it, as gifpic has them; the picture's own range
    // of light is spread over them
    static double[] Lights(SKColor[] p) => [.. p.Select(c => (c.Red * 0.30 + c.Green * 0.59 + c.Blue * 0.11) / 255)];

    static (double Lo, double Hi) Range(double[] light)
    {
        double[] sorted = [.. light];
        Array.Sort(sorted);
        return (sorted[sorted.Length / 100], sorted[sorted.Length - 1 - sorted.Length / 100]);
    }

    static byte[] Light(SKColor[] p, int w, int h, int[] inks, bool two, (double, double)? range)
    {
        double[] light = Lights(p);
        var (lo, hi) = range ?? Range(light);
        if (hi - lo > 0.12)
            for (int i = 0; i < light.Length; i++)
                light[i] = Math.Clamp((light[i] - lo) / (hi - lo), 0, 1);
        int n = two ? 2 : 4;
        var order = Enumerable.Range(0, n).OrderBy(i => inks[i]).ToArray();        // (a colour's number is its place by light)
        int each = two ? 8 : 4, wb = (w + each - 1) / each;
        var o = new byte[4 + wb * h];
        (o[0], o[1], o[2], o[3]) = ((byte)'L', (byte)(two ? '2' : 'P'), (byte)wb, (byte)h);
        for (int y = 0; y < h; y++)
            for (int k = 0; k < wb * each; k++)
            {
                int x = (y & 1) == 0 ? k : wb * each - 1 - k, pen = 0;              // (to and fro: no worms)
                if (x < w)
                {
                    double v = light[y * w + x];
                    int step = (int)Math.Clamp(Math.Round(v * (n - 1)), 0, n - 1);
                    Spread(light, w, h, x, y, v - (double)step / (n - 1), (y & 1) == 0 ? 1 : -1);
                    pen = order[step];
                }
                int bit = x & (each - 1);
                o[4 + y * wb + x / each] |= (byte)(two ? pen << (7 - bit) : (pen & 1) << (7 - bit) | (pen >> 1) << (3 - bit));
            }
        return o;
    }

    static void Spread(double[] a, int w, int h, int x, int y, double e, int d)
    {
        void To(int xx, int yy, double part)
        {
            if (xx >= 0 && xx < w && yy < h)
                a[yy * w + xx] += e * part;
        }
        To(x + d, y, 7 / 16.0);
        To(x - d, y + 1, 3 / 16.0);
        To(x, y + 1, 5 / 16.0);
        To(x + d, y + 1, 1 / 16.0);
    }

    // ---- Mode 0: the desktop's four pens and twelve more of the CPC's 27 colours, those that serve this picture best
    static byte[] Sixteen(SKColor[] p, int w, int h, int[] inks)
    {
        double[][] all = [.. Enumerable.Range(0, 27).Select(c => Colour(c)).Select(c => new double[] { c.Red, c.Green, c.Blue })];
        var count = new int[27];
        double[] r = [.. p.Select(c => (double)c.Red)], g = [.. p.Select(c => (double)c.Green)], b = [.. p.Select(c => (double)c.Blue)];
        Go(r, g, b, w, h, Enumerable.Range(0, 27).ToArray(), all, (_, _, c) => count[c]++);
        var pens = inks.Take(4).Select(c => Math.Clamp(c, 0, 26)).ToList();
        foreach (int c in Enumerable.Range(0, 27).Where(c => count[c] > 0 && !pens.Contains(c)).OrderByDescending(c => count[c]).Take(12).ToList())
            pens.Add(c);
        int used = pens.Count;
        while (pens.Count < 16)
            pens.Add(0);
        int wb = (w + 3) / 4 * 2;                              // (two bytes a column: four pixels of Mode 0)
        var o = new byte[16 + wb * h];
        (o[0], o[1], o[2], o[3]) = ((byte)'L', (byte)'0', (byte)wb, (byte)h);
        for (int i = 4; i < 16; i++)
            o[i] = (byte)pens[i];
        (r, g, b) = ([.. p.Select(c => (double)c.Red)], [.. p.Select(c => (double)c.Green)], [.. p.Select(c => (double)c.Blue)]);
        Go(r, g, b, w, h, [.. pens.Take(used)], all, (x, y, pen) =>
        {
            int v = (pen & 1) << 7 | (pen & 2) << 2 | (pen & 4) << 3 | (pen & 8) >> 2;
            o[16 + y * wb + x / 2] |= (byte)(v >> (x & 1));
        });
        return o;
    }

    /// <summary>Each pixel the nearest of those colours, what is wrong with it spread; put gets its place among them.</summary>
    static void Go(double[] r, double[] g, double[] b, int w, int h, int[] colours, double[][] all, Action<int, int, int> put)
    {
        for (int y = 0; y < h; y++)
            for (int k = 0; k < w; k++)
            {
                int d = (y & 1) == 0 ? 1 : -1, x = d > 0 ? k : w - 1 - k, i = y * w + x, best = 0;
                double near = double.MaxValue;
                double rr = Math.Clamp(r[i], -40, 295), gg = Math.Clamp(g[i], -40, 295), bb = Math.Clamp(b[i], -40, 295);
                for (int c = 0; c < colours.Length; c++)
                {
                    var q = all[colours[c]];
                    double dr = rr - q[0], dg = gg - q[1], db = bb - q[2], v = 0.30 * dr * dr + 0.55 * dg * dg + 0.15 * db * db;
                    if (v < near)
                        (near, best) = (v, c);
                }
                var z = all[colours[best]];
                Spread(r, w, h, x, y, (rr - z[0]) * 0.9, d);
                Spread(g, w, h, x, y, (gg - z[1]) * 0.9, d);
                Spread(b, w, h, x, y, (bb - z[2]) * 0.9, d);
                put(x, y, best);
            }
    }
}
