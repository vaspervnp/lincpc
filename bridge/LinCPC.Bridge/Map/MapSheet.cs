namespace LinCPC.Bridge.Map;

/// <summary>
/// The map as an Amstrad shows it. A sheet is a square of 512 x 512 of the map's pixels, one vector tile (or, nearer
/// than their last zoom, a part of one): 512 lines of 128 bytes, the bytes of the CPC's screen in its Mode 0, 1 or 2.
/// A byte is four of the map's pixels in every mode: two of Mode 0, four of Mode 1, eight of Mode 2.
///
/// The pens are the desktop's: 0 paper, 1 black, 2 orange, 3 blue in Mode 1; 0 and 1 in Mode 2; in Mode 0 those four
/// and twelve that sdk/desk/map.cpp sets (Inks). What three colours cannot say is said by dots, which join from sheet
/// to sheet because their pattern of 8 x 8 begins at the same place in each. A name stays inside its sheet.
/// </summary>
public sealed class MapSheet
{
    public const int Columns = 128, Lines = 512;

    enum Pen { Paper, Black, Orange, Blue, White, Sea, Park, Wood, Grey, Red, Yellow, Shore, City }     // from White on: Mode 0's

    /// <summary>The firmware's colours of pens 4 to 15 in Mode 0, as map.cpp has them.</summary>
    public static readonly byte[] Inks = [26, 14, 22, 19, 13, 6, 24, 2, 3, 0, 0, 0];

    // patterns, 8 pixels a row
    static readonly byte[] Full = [255], Half = [0x55, 0xAA], ThreeOfFour = [0x77, 0xDD], OneOfFour = [0x88, 0x22],
                           OneOfEight = [0x88, 0, 0x22, 0], OneOf16 = [0x80, 0, 0x08, 0], OneOf32 = [0x80, 0, 0, 0, 0x08, 0, 0, 0];

    readonly int _mode, _z, _w;
    readonly double _sx, _sy, _ox, _oy;                 // from a layer's part of one to pixels
    readonly byte[] _p;                                 // a pen each
    readonly bool[] _taken;                             // names stand here
    readonly Dictionary<string, Layer> _layers;

    MapSheet(int mode, int z, int x, int y, byte[] tile)
    {
        _mode = mode;
        _z = z;
        _w = mode == 2 ? 1024 : mode == 1 ? 512 : 256;
        _p = new byte[_w * Lines];
        _taken = new bool[_w * Lines];
        int nearer = Math.Max(0, z - 1 - MapTiles.Deepest), part = (1 << nearer) - 1;
        _sx = (double)_w * (1 << nearer);
        _sy = (double)Lines * (1 << nearer);
        _ox = (double)(x & part) * _w;
        _oy = (double)(y & part) * Lines;
        _layers = new();
        foreach (var l in VectorTile.Read(tile))
            _layers[l.Name] = l;
    }

    /// <summary>The sheet x, y of zoom z (1 and up; the world is 256 x 256 pixels in zoom 0), from its vector tile.</summary>
    public static byte[] Draw(int mode, int z, int x, int y, byte[] tile)
    {
        var s = new MapSheet(mode, z, x, y, tile);
        s.All();
        return s.Pack();
    }

    /// <summary>The vector tile that a sheet is drawn from.</summary>
    public static (int Z, int X, int Y) Tile(int z, int x, int y)
    {
        int nearer = Math.Max(0, z - 1 - MapTiles.Deepest);
        return (z - 1 - nearer, x >> nearer, y >> nearer);
    }

    IEnumerable<Feature> Of(string layer) => _layers.TryGetValue(layer, out var l) ? l.Features : [];

    void All()
    {
        Land();
        Water();
        Buildings();
        Borders();
        Streets();
        Names();
    }

    // ---- areas -----------------------------------------------------------------------------------
    (double X, double Y) At((int X, int Y) p, int extent) => (p.X * _sx / extent - _ox, p.Y * _sy / extent - _oy);

    /// <summary>Which pixels have their middle in the polygon (rings: even and odd), given run by run.</summary>
    void Fill(Feature f, int extent, Action<int, int, int> run)
    {
        var cross = new List<double>?[Lines];
        foreach (var ring in f.Parts)
            for (int k = 0; k + 1 < ring.Length; k++)
            {
                var (x0, y0) = At(ring[k], extent);
                var (x1, y1) = At(ring[k + 1], extent);
                if (y0 > y1)
                    (x0, y0, x1, y1) = (x1, y1, x0, y0);
                int from = (int)Math.Max(0, Math.Ceiling(y0 - .5)), to = (int)Math.Min(Lines, Math.Ceiling(y1 - .5));
                for (int y = from; y < to; y++)
                    (cross[y] ??= []).Add(x0 + (y + .5 - y0) * (x1 - x0) / (y1 - y0));
            }
        for (int y = 0; y < Lines; y++)
            if (cross[y] is { } c)
            {
                c.Sort();
                for (int k = 0; k + 1 < c.Count; k += 2)
                {
                    int a = (int)Math.Clamp(Math.Ceiling(c[k] - .5), 0, _w), b = (int)Math.Clamp(Math.Ceiling(c[k + 1] - .5), 0, _w);
                    if (a < b)
                        run(y, a, b);
                }
            }
    }

    static bool On(byte[] pattern, int x, int y) => (pattern[y % pattern.Length] << (x & 7) & 128) != 0;

    void Paint(Feature f, int extent, Pen pen, byte[] pattern) => Fill(f, extent, (y, a, b) =>
    {
        for (int x = a; x < b; x++)
            if (On(pattern, x, y))
                _p[y * _w + x] = (byte)pen;
    });

    void Paint(string layer, Func<string, (Pen, byte[])?> how)
    {
        if (_layers.TryGetValue(layer, out var l))
            foreach (var f in l.Features)
                if (f.Type == 3 && how(f.Kind) is { } h)
                    Paint(f, l.Extent, h.Item1, h.Item2);
    }

    void Land() => Paint("land", kind =>
    {
        switch (kind)
        {
            case "forest" or "wood" or "orchard":
                return _mode == 0 ? (Pen.Wood, Full) : _z >= 11 ? (Pen.Black, OneOf16) : null;
            case "park" or "garden" or "grass" or "grassland" or "meadow" or "golf_course" or "recreation_ground" or "village_green"
                or "playground" or "cemetery" or "grave_yard" or "scrub" or "heath":
                return _mode == 0 ? (Pen.Park, Full) : _z >= 14 && kind is "park" or "garden" or "cemetery" ? (Pen.Black, OneOf32) : null;
            case "residential" or "commercial" or "retail" or "industrial":
                return _z > 14 ? null : _mode == 0 ? (Pen.White, Full) : _mode == 1 ? (Pen.Orange, OneOfEight) : (Pen.Black, OneOf16);
        }
        return null;
    });

    void Water()
    {
        var wet = new bool[_w * Lines];
        foreach (string layer in new[] { "ocean", "water_polygons" })
            if (_layers.TryGetValue(layer, out var l))
                foreach (var f in l.Features)
                    if (f.Type == 3)
                        Fill(f, l.Extent, (y, a, b) => Array.Fill(wet, true, y * _w + a, b - a));
        for (int y = 0, i = 0; y < Lines; y++)
            for (int x = 0; x < _w; x++, i++)
            {
                if (!wet[i])
                    continue;
                bool shore = x > 0 && !wet[i - 1] || x + 1 < _w && !wet[i + 1] || y > 0 && !wet[i - _w] || y + 1 < Lines && !wet[i + _w];
                _p[i] = (byte)(_mode == 0 ? shore ? Pen.Shore : Pen.Sea
                    : _mode == 1 ? shore || On(ThreeOfFour, x, y) ? Pen.Blue : Pen.Paper
                    : shore || On(OneOfFour, x, y) ? Pen.Black : Pen.Paper);
            }
        var pen = _mode == 0 ? Pen.Shore : _mode == 1 ? Pen.Blue : Pen.Black;
        Lines_("water_lines", f => f.True("tunnel") ? 0 : f.Kind is "river" or "canal" ? _z >= 15 ? 2 : _z >= 10 ? 1 : 0 : _z >= 15 ? 1 : 0, pen,
               f => _mode == 2 ? (3, 3) : f.Kind is "river" or "canal" ? (1, 0) : (3, 1));
        Paint("pier_polygons", _ => (Pen.Paper, Full));
        Lines_("pier_lines", _ => _z >= 14 ? 1 : 0, Pen.Black, _ => (1, 0));
    }

    void Buildings()
    {
        if (_z < 16)
            return;
        Paint("buildings", _ => _mode == 0 ? (Pen.Grey, Full) : _mode == 1 ? (Pen.Orange, Half) : (Pen.Black, OneOfFour));
        if (_z >= 17 && _mode != 0)
            Lines_("buildings", _ => 1, _mode == 1 ? Pen.Orange : Pen.Black, _ => (1, 0), thin: true);
    }

    // ---- lines -----------------------------------------------------------------------------------
    /// <summary>A brush of so many of the map's pixels: how many across and down in this mode.</summary>
    (int W, int H) Brush(int wide) => (_mode == 2 ? wide * 2 : _mode == 1 ? wide : (wide + 1) / 2, wide);

    /// <summary>The lines of a layer; wide 0: not this one; dash: so many pixels on, so many off.</summary>
    void Lines_(string layer, Func<Feature, int> wide, Pen pen, Func<Feature, (int, int)> dash, bool thin = false)
    {
        if (_layers.TryGetValue(layer, out var l))
            foreach (var f in l.Features)
                if (f.Type >= 2 && wide(f) is > 0 and var w)
                    Stroke(f, l.Extent, thin ? (1, 1) : Brush(w), (0, 0), pen, dash(f));
    }

    void Stroke(Feature f, int extent, (int W, int H) brush, (int X, int Y) inside, Pen pen, (int On, int Off) dash)
    {
        int left = (brush.W + 2 * inside.X - 1) / 2 - inside.X, up = (brush.H + 2 * inside.Y - 1) / 2 - inside.Y, step = 0;
        int all = Math.Max(1, dash.On + dash.Off);
        foreach (var line in f.Parts)
            for (int k = 0; k + 1 < line.Length; k++)
            {
                var a = At(line[k], extent);
                var b = At(line[k + 1], extent);
                if (!Clip(ref a, ref b))
                    continue;
                int x = (int)Math.Floor(a.X), y = (int)Math.Floor(a.Y), x1 = (int)Math.Floor(b.X), y1 = (int)Math.Floor(b.Y);
                int dx = Math.Abs(x1 - x), dy = Math.Abs(y1 - y), sx = x1 > x ? 1 : -1, sy = y1 > y ? 1 : -1, n = Math.Max(dx, dy), e = n / 2;
                for (int i = 0; i <= n; i++)
                {
                    if (step % all < dash.On)
                        Box(x - left, y - up, brush.W, brush.H, pen);
                    if (i == n)
                        break;                          // (the next piece begins here)
                    step++;
                    if (dx >= dy)
                    {
                        x += sx;
                        if ((e -= dy) < 0) { e += dx; y += sy; }
                    }
                    else
                    {
                        y += sy;
                        if ((e -= dx) < 0) { e += dy; x += sx; }
                    }
                }
            }
    }

    /// <summary>Leaves of a piece what is near the sheet; false: nothing.</summary>
    bool Clip(ref (double X, double Y) a, ref (double X, double Y) b, double near = 24)
    {
        double t0 = 0, t1 = 1, dx = b.X - a.X, dy = b.Y - a.Y;
        foreach (var (p, q) in new[] { (-dx, a.X + near), (dx, _w + near - a.X), (-dy, a.Y + near), (dy, Lines + near - a.Y) })
        {
            if (p == 0)
            {
                if (q < 0)
                    return false;
                continue;
            }
            double t = q / p;
            if (p < 0)
                t0 = Math.Max(t0, t);
            else
                t1 = Math.Min(t1, t);
        }
        if (t0 > t1)
            return false;
        (a, b) = (t0 > 0 ? (a.X + t0 * dx, a.Y + t0 * dy) : a, t1 < 1 ? (a.X + t1 * dx, a.Y + t1 * dy) : b);
        return true;
    }

    void Box(int x, int y, int w, int h, Pen pen)
    {
        int x0 = Math.Max(0, x), x1 = Math.Min(_w, x + w);
        for (int j = Math.Max(0, y); j < Math.Min(Lines, y + h); j++)
            for (int i = x0; i < x1; i++)
                _p[j * _w + i] = (byte)pen;
    }

    void Borders()
    {
        if (_layers.TryGetValue("boundaries", out var l))
            foreach (var f in l.Features)
                if (!f.True("maritime") && (f.Number("admin_level") <= 2 || _z is >= 7 and <= 12))
                    Stroke(f, l.Extent, Brush(1), (0, 0), Pen.Black, f.Number("admin_level") <= 2 ? (_mode == 2 ? (8, 4) : (4, 2)) : (_mode == 2 ? (2, 6) : (1, 3)));
    }

    /// <summary>How a street is drawn at this zoom: its rank, its width with its edges, whether it has black edges, its colour.</summary>
    (int Rank, int Wide, bool Edged, Pen Pen, int On, int Off)? Look(Feature f)
    {
        int z = _z;
        bool four = _mode == 1, sixteen = _mode == 0;
        if (f.True("rail") || f.Kind is "rail" or "light_rail" or "subway" or "tram" or "narrow_gauge" or "monorail" or "funicular")
            return f.True("tunnel") || f.Text("service") != "" && z < 16 || z < (f.Kind == "rail" ? 10 : 14) ? null : (4, 1, false, Pen.Black, 5, 2);
        if (f.Kind is "runway" or "taxiway")
            return z < 11 ? null : (1, f.Kind == "runway" ? z >= 14 ? 5 : 2 : 1, false, sixteen ? Pen.Grey : Pen.Black, 1, 0);
        int rank = f.Kind switch
        {
            "motorway" => 13, "trunk" => 12, "primary" => 11, "secondary" => 10, "tertiary" => 9,
            "residential" or "unclassified" or "living_street" or "pedestrian" or "busway" => 8, "service" => 3, "track" => 2,
            "footway" or "path" or "steps" or "cycleway" or "bridleway" => 0, _ => -1
        };
        if (rank < 0)
            return null;
        if (rank < 4)
        {
            if (z < (rank == 0 ? 16 : 15) || rank == 0 && f.True("tunnel"))
                return null;
            return rank == 3 && z >= 18 ? (3, 3, true, Pen.Paper, 1, 0)
                : (rank, 1, false, sixteen && rank < 3 ? Pen.Red : Pen.Black, rank == 3 && z >= 17 ? 1 : rank == 0 ? 1 : 3, rank == 3 && z >= 17 ? 0 : rank == 0 ? 2 : 2);
        }
        int[] wide = rank switch                        // at zoom 5, 6 ... 19
        {
            13 => [1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 5, 6, 8, 10],
            12 => [1, 1, 1, 1, 1, 2, 2, 3, 3, 3, 4, 5, 6, 8, 10],
            11 => [0, 0, 0, 1, 1, 1, 2, 2, 3, 3, 3, 4, 5, 7, 9],
            10 => [0, 0, 0, 0, 0, 1, 1, 1, 2, 2, 3, 4, 5, 7, 9],
            9 => [0, 0, 0, 0, 0, 0, 0, 1, 1, 2, 2, 3, 4, 6, 8],
            _ => [0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 3, 5, 7],
        };
        int w = z < 5 ? 0 : wide[Math.Min(z, 19) - 5];
        if (w == 0)
            return null;
        if (f.True("link") && w > 1)
            w = Math.Max(1, w - 1);
        if (rank == 8)
            return (8, w, w >= 3 && !sixteen, w >= 3 ? sixteen ? Pen.White : Pen.Paper : sixteen ? Pen.Grey : Pen.Black, 1, 0);
        if (sixteen)
            return (rank, w, false, rank >= 12 ? Pen.Red : rank == 11 ? Pen.Orange : rank == 10 ? Pen.Yellow : z >= 15 ? Pen.Yellow : Pen.Grey, 1, 0);
        bool edged = w >= 3;
        return (rank, w, edged, four ? Pen.Orange : edged ? Pen.Paper : Pen.Black, 1, 0);
    }

    void Streets()
    {
        if (!_layers.TryGetValue("streets", out var l))
            return;
        var all = new List<(Feature F, int Rank, int Wide, bool Edged, Pen Pen, int On, int Off)>();
        foreach (var f in l.Features)
            if (f.Type == 2 && Look(f) is { } k)
                all.Add((f, k.Rank, k.Wide, k.Edged, k.Pen, k.On, k.Off));
        var sorted = all.OrderBy(s => s.Rank).ToList();
        foreach (var s in sorted.Where(s => !s.Edged))
            Stroke(s.F, l.Extent, Brush(s.Wide), (0, 0), s.Pen, (s.On * (_mode == 2 ? 2 : 1), s.Off * (_mode == 2 ? 2 : 1)));
        foreach (var s in sorted.Where(s => s.Edged))
            Stroke(s.F, l.Extent, Brush(s.Wide), (0, 0), Pen.Black, (1, 0));
        foreach (var s in sorted.Where(s => s.Edged))
            Stroke(s.F, l.Extent, Brush(s.Wide - 2), (_mode == 2 ? 2 : 1, 1), s.Pen, (1, 0));
    }

    // ---- names -----------------------------------------------------------------------------------
    /// <summary>Kind 0: small letters, 1: the city's, 2: small ones in the water's colour.</summary>
    void Write(int x, int y, string s, int kind)
    {
        bool large = _mode == 2 || kind == 1 && _mode == 1, turned = kind == 1 && _mode == 2;
        byte[] font = large ? MapFonts.Large : MapFonts.Small;
        int cell = large ? 8 : 4, bits = large ? 7 : 3;
        var ink = turned ? Pen.Paper : kind == 1 && _mode == 0 ? Pen.City : kind == 2 && _mode == 1 ? Pen.Blue : kind == 2 && _mode == 0 ? Pen.Shore : Pen.Black;
        if (turned)
            Box(x - 3, y, s.Length * cell + 4, 8, Pen.Black);
        for (int pass = turned ? 1 : 0; pass < 2; pass++)       // the paper around the letters, then they
            for (int k = 0; k < s.Length; k++)
            {
                int g = MapText.Glyph(s[k]);
                for (int r = 0; r < 8 && g >= 0; r++)
                    for (int b = 0; b < bits; b++)
                        if ((font[g * 8 + r] >> (bits - 1 - b) & 1) != 0)
                        {
                            if (pass == 1)
                                Box(x + k * cell + b, y + r, 1, 1, ink);
                            else
                                Box(x + k * cell + b - (_mode == 2 ? 2 : 1), y + r - 1, _mode == 2 ? 5 : 3, 3, Pen.Paper);
                        }
            }
    }

    bool Free(int x, int y, int w, int h, int around)
    {
        if (x < 1 || y < 1 || x + w > _w - 1 || y + h > Lines - 1)
            return false;
        for (int j = Math.Max(0, y - around); j < Math.Min(Lines, y + h + around); j++)
            for (int i = Math.Max(0, x - around * 2); i < Math.Min(_w, x + w + around * 2); i++)
                if (_taken[j * _w + i])
                    return false;
        for (int j = y; j < y + h; j++)
            Array.Fill(_taken, true, j * _w + x, w);
        return true;
    }

    /// <summary>A name at a point, in one of the places tried; dot: beside a mark that shows the point.</summary>
    bool Name(double px, double py, string s, int kind, bool dot)
    {
        if (s.Length == 0 || px < 0 || py < 0 || px >= _w || py >= Lines)
            return false;
        string[] lines = MapText.Lines(s, dot ? 24 : 14);
        int cell = _mode == 2 || kind == 1 && _mode == 1 ? 8 : 4, w = lines.Max(l => l.Length) * cell, h = lines.Length * 8, x = (int)px, y = (int)py;
        int mark = _mode == 2 ? 4 : _mode == 1 ? 2 : 1;
        (int, int)[] places = dot
            ? [(x + mark + 2, y - 4), (x - mark - 1 - w, y - 4), (x - w / 2, y - h - 2), (x - w / 2, y + 3)]
            : [(x - w / 2, y - h / 2), (x - w / 2, y - h / 2 - 5), (x - w / 2, y - h / 2 + 5)];
        foreach (var (a, b) in places)
        {
            int at = dot ? a : Math.Clamp(a, 1, Math.Max(1, _w - 1 - w)), top = dot ? b : Math.Clamp(b, 1, Math.Max(1, Lines - 1 - h));
            if (!Free(at, top, w, h, 2))
                continue;
            if (dot)
            {
                Box(x - mark, y - 2, 2 * mark + 1, 5, Pen.Paper);
                Box(x - mark + 1, y - 1, 2 * mark - 1, 3, Pen.Black);
            }
            for (int k = 0; k < lines.Length; k++)
                Write(at + (w - lines[k].Length * cell) / 2, top + 8 * k, lines[k], kind);
            return true;
        }
        return false;
    }

    void Names()
    {
        if (_layers.TryGetValue("boundary_labels", out var l) && _z <= 6)
            foreach (var f in l.Features.Where(f => f.Number("admin_level") <= 2).OrderByDescending(f => f.Number("way_area")).Take(_z < 3 ? 12 : 60))
                Name(l, f, MapText.Plain(MapText.Of(f).ToUpperInvariant()) ?? "", _z >= 5 ? 1 : 0, false);
        if (_layers.TryGetValue("place_labels", out l))
        {
            var some = new List<(int Rank, double People, int Kind, Feature F)>();
            foreach (var f in l.Features)
            {
                double people = f.Number("population");
                (int rank, int from) = f.Kind switch
                {
                    "capital" => (0, 5), "state_capital" => (1, 6), "city" => (2, 6), "town" => (3, 9), "island" => (4, 10), "village" => (5, 12),
                    "suburb" => (6, 13), "hamlet" => (7, 13), "quarter" or "neighbourhood" => (8, 14), "locality" => (9, 15), "farm" or "isolated_dwelling" => (9, 16),
                    _ => (9, 99)
                };
                if (_z >= from)
                    some.Add((rank, people, rank <= 2 && _z >= 7 ? 1 : 0, f));
            }
            foreach (var (rank, _, kind, f) in some.OrderBy(p => p.Rank).ThenByDescending(p => p.People))
                Name(l, f, MapText.Of(f), kind, _z <= 11 && rank != 4);
        }
        if (_layers.TryGetValue("water_polygons_labels", out l) && _z >= 9)
            foreach (var f in l.Features.OrderByDescending(f => f.Number("way_area")))
                if (f.Number("way_area") / Math.Pow(156543.0 / (1 << _z), 2) > 1500)     // (so many pixels at the equator)
                    Name(l, f, MapText.Of(f), 2, false);
        if (_z >= 16)
            StreetNames();
    }

    void Name(Layer l, Feature f, string s, int kind, bool dot)
    {
        if (f.Parts.Count > 0)
        {
            var (x, y) = At(f.Parts[0][0], l.Extent);
            Name(x, y, s, kind, dot);
        }
    }

    /// <summary>Each street's name once in a sheet, on the longest piece of it, where it finds room.</summary>
    void StreetNames()
    {
        if (!_layers.TryGetValue("street_labels", out var l))
            return;
        var best = new Dictionary<string, (int Rank, double Long, List<(double X, double Y)> Line)>();
        void Keep(string s, int rank, double len, List<(double X, double Y)> line)
        {
            if (len > 0 && (!best.TryGetValue(s, out var was) || len > was.Long))
                best[s] = (rank, len, line);
        }
        foreach (var f in l.Features)
        {
            int rank = f.Kind.Replace("_link", "") switch
            {
                "motorway" or "trunk" or "primary" => 0, "secondary" => 1, "tertiary" => 2, "residential" or "unclassified" or "living_street" or "pedestrian" => 3,
                _ => 9
            };
            if (rank == 9 || rank == 3 && _z < 17)
                continue;
            string s = MapText.Of(f);
            if (s.Length == 0)
                continue;
            foreach (var part in f.Parts)
            {
                var line = new List<(double X, double Y)>();
                double len = 0;
                for (int k = 0; k + 1 < part.Length; k++)       // (the pieces of it that lie in this sheet)
                {
                    var (p, end) = (At(part[k], l.Extent), At(part[k + 1], l.Extent));
                    var (from, to) = (p, end);
                    if (!Clip(ref from, ref to, 0))
                        continue;
                    if (line.Count == 0 || from != p)
                    {
                        Keep(s, rank, len, line);
                        (line, len) = ([from], 0);
                    }
                    line.Add(to);
                    len += Far(from, to);
                }
                Keep(s, rank, len, line);
            }
        }
        foreach (var (s, b) in best.OrderBy(b => b.Value.Rank).ThenByDescending(b => b.Value.Long))
            if (b.Long * 3 >= s.Length * 4)             // (not a long name on a bit of a street)
                foreach (double at in new[] { .5, .33, .67 })
                {
                    double left = b.Long * at;
                    int k = 0;
                    while (k + 2 < b.Line.Count && left > Far(b.Line[k], b.Line[k + 1]))
                        left -= Far(b.Line[k], b.Line[k++ + 1]);
                    double t = left / Math.Max(1e-9, Far(b.Line[k], b.Line[k + 1]));
                    if (Name(b.Line[k].X + t * (b.Line[k + 1].X - b.Line[k].X), b.Line[k].Y + t * (b.Line[k + 1].Y - b.Line[k].Y), s, 0, false))
                        break;
                }
    }

    /// <summary>In the map's pixels.</summary>
    double Far((double X, double Y) a, (double X, double Y) b)
    {
        double dx = (a.X - b.X) * Lines / _w, dy = a.Y - b.Y;
        return Math.Sqrt(dx * dx + dy * dy);
    }

    // ---- the CPC's bytes -------------------------------------------------------------------------
    byte[] Pack()
    {
        var o = new byte[Columns * Lines];
        int each = _w / Columns;
        for (int i = 0, k = 0; i < o.Length; i++, k += each)
        {
            int b = 0;
            for (int n = 0; n < each; n++)
            {
                int p = _p[k + n];
                b |= _mode switch
                {
                    2 => (p & 1) << (7 - n),
                    1 => (p & 1) << (7 - n) | (p >> 1 & 1) << (3 - n),
                    _ => (p & 1) << (7 - n) | (p >> 1 & 1) << (3 - n) | (p >> 2 & 1) << (5 - n) | (p >> 3 & 1) << (1 - n)
                };
            }
            o[i] = (byte)b;
        }
        return o;
    }
}
