using System.Text;
using LinCPC.Bridge.Reader;
using LinCPC.Fetch;
using SkiaSharp;

namespace LinCPC.Bridge.Files;

/// <summary>
/// A photograph of the PC as a whole screen of the CPC, with the colours that serve it best: a .scr file as Paint and scrview have
/// them (an AMSDOS header, the screen's 16K, and the mode and the colours in bytes that no line uses). As sdk/webshare/photo.js does
/// in a browser.
/// </summary>
public static class ScreenPicture
{
    const int High = 200;
    static readonly int[] Wide = [160, 320, 640], Many = [16, 4, 2];
    static readonly float[][] All = [.. Enumerable.Range(0, 27).Select(c => CpcPicture.Colour(c)).Select(c => new float[] { c.Red, c.Green, c.Blue })];

    static float Light(float r, float g, float b) => .3f * r + .59f * g + .11f * b;

    static float Far(float r, float g, float b, float[] c) => .3f * (r - c[0]) * (r - c[0]) + .55f * (g - c[1]) * (g - c[1]) + .15f * (b - c[2]) * (b - c[2]);

    public static byte[] Make(byte[] file, int mode, string name)
    {
        int w = Wide[mode];
        float[] p = Dots(file, w);
        int[] set = [.. Choose(p, Many[mode])];
        if (mode != 0)
            Array.Sort(set);
        return Scr(Spread(p, w, set), mode, set, name);
    }

    /// <summary>The picture in the middle of the screen, as large as fits, black around it; its light spread over all there is.</summary>
    static float[] Dots(byte[] file, int w)
    {
        using var data = SKData.CreateCopy(file);
        using var codec = SKCodec.Create(data) ?? throw new FileFault("No picture that can be shown");
        var info = codec.Info;
        if (info.Width < 1 || info.Height < 1 || (long)info.Width * info.Height > CpcPicture.MostPixels)
            throw new FileFault("The picture is too large");
        bool turned = codec.EncodedOrigin >= SKEncodedOrigin.LeftTop;
        double iw = turned ? info.Height : info.Width, ih = turned ? info.Width : info.Height, s = Math.Min(320 / iw, High / ih), tw = iw * s, th = ih * s, px = (320 - tw) / 2, py = (High - th) / 2;
        var scaled = codec.GetScaledDimensions((float)Math.Min(1, s * 4));
        using var whole = new SKBitmap(new SKImageInfo(scaled.Width, scaled.Height, SKColorType.Rgba8888, SKAlphaType.Premul));
        if (codec.GetPixels(whole.Info, whole.GetPixels()) is not (SKCodecResult.Success or SKCodecResult.IncompleteInput or SKCodecResult.ErrorInInput))
            throw new FileFault("The picture is damaged");
        using var screen = new SKBitmap(new SKImageInfo(w, High, SKColorType.Rgba8888, SKAlphaType.Premul));
        using (var c = new SKCanvas(screen))
        using (var image = SKImage.FromBitmap(whole))
        using (var white = new SKPaint { Color = SKColors.White })
        {
            c.Clear(SKColors.Black);
            c.Scale(w / 320f, 1);
            c.Translate((float)px, (float)py);
            c.Scale((float)s);
            c.ClipRect(SKRect.Create((float)iw, (float)ih));
            c.DrawRect(SKRect.Create((float)iw, (float)ih), white);
            CpcPicture.Turn(c, codec.EncodedOrigin, (float)iw, (float)ih);
            c.DrawImage(image, SKRect.Create(info.Width, info.Height), new SKSamplingOptions(SKFilterMode.Linear, SKMipmapMode.Linear));
        }
        var q = screen.Pixels;
        var p = new float[w * High * 3];
        var inside = new bool[w * High];
        var light = new List<float>();
        for (int i = 0; i < q.Length; i++)
        {
            (p[3 * i], p[3 * i + 1], p[3 * i + 2]) = (q[i].Red, q[i].Green, q[i].Blue);
            double x = i % w * 320.0 / w, y = i / w;
            inside[i] = x >= px && x < px + tw && y >= py && y < py + th;
            if (inside[i] && i % 7 == 0)
                light.Add(Light(q[i].Red, q[i].Green, q[i].Blue));
        }
        light.Sort();
        float lo = light.Count > 0 ? light[light.Count / 100] : 0, hi = light.Count > 0 ? light[light.Count - 1 - light.Count / 100] : 255;
        if (hi - lo < 30)
            (lo, hi) = (0, 255);
        for (int i = 0; i < q.Length; i++)
            if (inside[i])
            {
                float g = Light(p[3 * i], p[3 * i + 1], p[3 * i + 2]);
                for (int k = 3 * i; k < 3 * i + 3; k++)
                    p[k] = Math.Clamp((g + (p[k] - g) * 1.2f - (lo + hi) / 2) * 255 / (hi - lo) + 127.5f, 0, 255);
            }
        return p;
    }

    /// <summary>The n of the 27 colours that serve the picture best. A dot can be one of them or a mixture of two, the worse the farther
    /// they are from each other.</summary>
    internal static List<int> Choose(float[] p, int n, int[]? keep = null)
    {
        int m = Math.Min(1500, p.Length / 3);
        double step = p.Length / 3.0 / m;
        var pair = new float[27 * 27][];
        for (int a = 0; a < 27; a++)
            for (int b = 0; b <= a; b++)
            {
                float[] x = All[a], y = All[b], d = [y[0] - x[0], y[1] - x[1], y[2] - x[2]];
                float l = .3f * d[0] * d[0] + .55f * d[1] * d[1] + .15f * d[2] * d[2];
                var e = new float[m];
                for (int i = 0; i < m; i++)
                {
                    int k = 3 * (int)(i * step);
                    float q0 = p[k], q1 = p[k + 1], q2 = p[k + 2];
                    float t = l > 0 ? Math.Clamp((.3f * d[0] * (q0 - x[0]) + .55f * d[1] * (q1 - x[1]) + .15f * d[2] * (q2 - x[2])) / l, 0, 1) : 0;
                    float[] z = [x[0] + t * d[0], x[1] + t * d[1], x[2] + t * d[2]];
                    float v = Light(q0 - z[0], q1 - z[1], q2 - z[2]);
                    e[i] = Far(q0, q1, q2, z) + 2 * v * v + .25f * l * t * (1 - t);     // (light counts twice: a picture is known by it)
                }
                pair[a * 27 + b] = pair[b * 27 + a] = e;
            }
        var has = new List<int>(keep ?? []);                // (those are among them whatever comes of it)
        int fixed_ = has.Count;
        double Add()                                        // the one that helps most, and what is then left
        {
            var o = new float[m];
            Array.Fill(o, 1e9f);
            for (int i = 0; i < has.Count; i++)
                for (int j = 0; j <= i; j++)
                    Least(o, pair[has[i] * 27 + has[j]]);
            int win = 0;
            double low = double.MaxValue;
            for (int c = 0; c < 27; c++)
                if (!has.Contains(c))
                {
                    var v = (float[])o.Clone();
                    Least(v, pair[c * 27 + c]);
                    foreach (int b in has)
                        Least(v, pair[c * 27 + b]);
                    double s = v.Sum(z => (double)z);
                    if (s < low)
                        (low, win) = (s, c);
                }
            has.Add(win);
            return low;
        }
        double sum = double.MaxValue;
        while (has.Count < n)
            sum = Add();
        for (int round = 0; round < 3; round++)             // each once more, now that the others are there
        {
            double was = sum;
            for (int i = fixed_; i < has.Count; i++)
            {
                int c = has[i];
                has.RemoveAt(i);
                double s = Add();
                if (s >= sum)
                    has[^1] = c;
                else
                    sum = s;
                int z = has[^1];
                has.RemoveAt(has.Count - 1);
                has.Insert(i, z);
            }
            if (sum >= was)
                break;
        }
        return has;

        static void Least(float[] o, float[] e)
        {
            for (int i = 0; i < o.Length; i++)
                o[i] = Math.Min(o[i], e[i]);
        }
    }

    /// <summary>The pen of each dot, what is wrong with it given to its neighbours, to and fro.</summary>
    static byte[] Spread(float[] p, int w, int[] set)
    {
        var o = new byte[w * High];
        for (int y = 0; y < High; y++)
            for (int k = 0; k < w; k++)
            {
                int s = (y & 1) == 0 ? 1 : -1, x = s > 0 ? k : w - 1 - k, i = 3 * (y * w + x), pen = 0;
                float r = Math.Clamp(p[i], -40, 295), g = Math.Clamp(p[i + 1], -40, 295), b = Math.Clamp(p[i + 2], -40, 295), low = float.MaxValue;
                for (int c = 0; c < set.Length; c++)
                {
                    float d = Far(r, g, b, All[set[c]]);
                    if (d < low)
                        (low, pen) = (d, c);
                }
                o[y * w + x] = (byte)pen;
                var q = All[set[pen]];
                To(x + s, y, .4f);
                To(x - s, y + 1, .17f);
                To(x, y + 1, .28f);
                To(x + s, y + 1, .06f);

                void To(int xx, int yy, float part)
                {
                    if (xx < 0 || xx >= w || yy >= High)
                        return;
                    int j = 3 * (yy * w + xx);
                    p[j] += (r - q[0]) * part;
                    p[j + 1] += (g - q[1]) * part;
                    p[j + 2] += (b - q[2]) * part;
                }
            }
        return o;
    }

    static byte[] Scr(byte[] dots, int mode, int[] set, string name)
    {
        var f = new byte[128 + 16384];
        string stem = Path.GetFileNameWithoutExtension(name).ToUpperInvariant();
        Encoding.ASCII.GetBytes(stem[..Math.Min(8, stem.Length)].PadRight(8) + "SCR", f.AsSpan(1));
        (f[18], f[22], f[25], f[65]) = (2, 0xC0, 0x40, 0x40);
        int sum = 0, w = Wide[mode], each = w / 80;
        for (int i = 0; i < 67; i++)
            sum += f[i];
        (f[67], f[68]) = ((byte)sum, (byte)(sum >> 8));
        for (int y = 0; y < High; y++)
            for (int x = 0; x < w; x++)
            {
                int v = dots[y * w + x], k = x % each;
                f[128 + (y & 7) * 2048 + (y >> 3) * 80 + x / each] |= (byte)(mode switch
                {
                    2 => v << 7 - k,
                    1 => (v & 1) << 7 - k | (v >> 1) << 3 - k,
                    _ => ((v & 1) << 7 | (v & 2) << 2 | (v & 4) << 3 | (v & 8) >> 2) >> k
                });
            }
        f[128 + 2000] = (byte)mode;
        for (int i = 0; i < 16; i++)
            f[2129 + i] = (byte)(i < set.Length ? set[i] : 0);
        "LCP"u8.CopyTo(f.AsSpan(2145));
        return f;
    }
}
