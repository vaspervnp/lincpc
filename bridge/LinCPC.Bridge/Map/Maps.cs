namespace LinCPC.Bridge.Map;

/// <summary>Any rectangle of the map, put together from sheets; the last ones drawn are kept in memory.</summary>
public sealed class Maps(MapTiles tiles, MapQueue queue, ILogger<Maps> log)
{
    public const int First = 1, Last = 19;              // the zooms
    const int Kept = 256;                               // sheets of 64K

    sealed class Drawn(string tile, Task<byte[]> sheet)
    {
        public readonly string Tile = tile;
        public readonly Task<byte[]> Sheet = sheet;
        public readonly DateTime Born = DateTime.UtcNow;
        public long Used;
    }

    readonly Dictionary<(int, int, int, int), Drawn> _sheets = [];
    readonly Lock _lock = new();
    long _clock;

    /// <summary>
    /// w bytes by h lines of the mode's screen from column x (a byte, four of the map's pixels) and line y on; the
    /// world is 64 columns by 256 lines in zoom 0 and twice that in each zoom after it. It goes round from east to
    /// west; above and below it there is paper.
    /// </summary>
    public async Task<byte[]> Part(int mode, int z, long x, long y, int w, int h)
    {
        var o = new byte[w * h];
        long round = 64L << z, down = 256L << z;
        var parts = new List<(long X, long Y, int At, int W, Drawn Sheet, int From, int N)>();
        for (int i = 0; i < w;)
        {
            long c = ((x + i) % round + round) % round;
            int n = (int)Math.Min(w - i, MapSheet.Columns - c % MapSheet.Columns);
            for (long j = Math.Max(0, -y); j < h && y + j < down;)
            {
                int m = (int)Math.Min(h - j, MapSheet.Lines - (y + j) % MapSheet.Lines);
                parts.Add((c, y + j, i, n, Sheet(mode, z, (int)(c / MapSheet.Columns), (int)((y + j) / MapSheet.Lines)), (int)j, m));
                j += m;
            }
            i += n;
        }
        byte[][] sheets = await queue.Soon(Task.WhenAll(parts.Select(p => p.Sheet.Sheet)), [.. parts.Where(p => !p.Sheet.Sheet.IsCompleted).Select(p => p.Sheet.Tile)]);
        foreach (var (p, s) in parts.Zip(sheets))
            for (int k = 0; k < p.N; k++)
                Array.Copy(s, ((p.Y % MapSheet.Lines) + k) * MapSheet.Columns + p.X % MapSheet.Columns, o, (p.From + k) * w + p.At, p.W);
        return o;
    }

    Drawn Sheet(int mode, int z, int x, int y)
    {
        lock (_lock)
        {
            if (!_sheets.TryGetValue((mode, z, x, y), out var d) || d.Sheet.IsFaulted || DateTime.UtcNow - d.Born > TimeSpan.FromDays(1))
            {
                if (_sheets.Count >= Kept)
                    foreach (var old in _sheets.OrderBy(s => s.Value.Used).Take(Kept / 4).ToList())
                        _sheets.Remove(old.Key);
                var (tz, tx, ty) = MapSheet.Tile(z, x, y);
                string tile = MapTiles.Name(tz, tx, ty);
                _sheets[(mode, z, x, y)] = d = new Drawn(tile, Make(mode, z, x, y, tile));
            }
            else if (!d.Sheet.IsCompleted)
                queue.Want(d.Tile);
            d.Used = ++_clock;
            return d;
        }
    }

    async Task<byte[]> Make(int mode, int z, int x, int y, string tile)
    {
        // (the tile has its place in the queue at once, and nothing is drawn while the sheets are locked)
        byte[] data = await tiles.Get(tile).ConfigureAwait(ConfigureAwaitOptions.ForceYielding);
        try
        {
            return MapSheet.Draw(mode, z, x, y, data);
        }
        catch (Exception e) when (e is InvalidDataException or ArgumentException or OverflowException or IndexOutOfRangeException)
        {
            log.LogError(e, "the map tile {Name} cannot be read", tile);
            throw new MapFault("OpenStreetMap sent no map");
        }
    }
}
