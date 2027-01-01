using System.Text;

namespace LinCPC.Bridge.Map;

/// <summary>A thing on the map: a point, lines, or a polygon's rings, in the units of its layer's Extent.</summary>
public sealed class Feature
{
    public int Type;                                    // 1 points, 2 lines, 3 polygons
    public List<(int X, int Y)[]> Parts = [];
    public Dictionary<string, object> Tags = [];

    public string Text(string key) => Tags.TryGetValue(key, out var v) && v is string s ? s : "";
    public double Number(string key) => Tags.TryGetValue(key, out var v) && v is double d ? d : 0;
    public bool True(string key) => Tags.TryGetValue(key, out var v) && v is true;
    public string Kind => Text("kind");
}

public sealed record Layer(string Name, int Extent, List<Feature> Features);

/// <summary>
/// A vector tile (the Mapbox Vector Tile specification 2.1, protocol buffers) in the few parts of it that a map
/// needs. What is damaged ends in an InvalidDataException.
/// </summary>
public static class VectorTile
{
    ref struct Reader(ReadOnlySpan<byte> bytes)
    {
        readonly ReadOnlySpan<byte> _b = bytes;
        int _at;
        public ulong Value;                             // of a number
        public ReadOnlySpan<byte> Bytes;                // of a text, a message, packed numbers

        public bool More => _at < _b.Length;

        public ulong Varint()
        {
            ulong r = 0;
            for (int s = 0; s < 64; s += 7)
            {
                if (_at >= _b.Length)
                    break;
                byte c = _b[_at++];
                r |= (ulong)(c & 127) << s;
                if (c < 128)
                    return r;
            }
            throw new InvalidDataException("a vector tile ends in the middle of a number");
        }

        /// <summary>The next field's number; its value is in Value or Bytes. 0 at the end.</summary>
        public int Next()
        {
            if (!More)
                return 0;
            ulong key = Varint();
            int n;
            switch ((int)(key & 7))
            {
                case 0: Value = Varint(); return (int)(key >> 3);
                case 1: n = 8; break;
                case 5: n = 4; break;
                case 2: n = (int)Math.Min(Varint(), int.MaxValue); break;
                default: throw new InvalidDataException("a vector tile has a field of no known type");
            }
            if (n > _b.Length - _at)
                throw new InvalidDataException("a vector tile is shorter than it says");
            Bytes = _b.Slice(_at, n);
            _at += n;
            return (int)(key >> 3);
        }
    }

    public static List<Layer> Read(ReadOnlySpan<byte> tile)
    {
        var layers = new List<Layer>();
        var r = new Reader(tile);
        for (int f; (f = r.Next()) != 0;)
            if (f == 3)
                layers.Add(ReadLayer(r.Bytes));
        return layers;
    }

    static Layer ReadLayer(ReadOnlySpan<byte> b)
    {
        string name = "";
        int extent = 4096;
        var keys = new List<string>();
        var values = new List<object>();
        var r = new Reader(b);
        for (int f; (f = r.Next()) != 0;)               // (the keys and values lie behind the features that use them)
            switch (f)
            {
                case 1: name = Encoding.UTF8.GetString(r.Bytes); break;
                case 3: keys.Add(Encoding.UTF8.GetString(r.Bytes)); break;
                case 4: values.Add(ReadValue(r.Bytes)); break;
                case 5: extent = (int)Math.Clamp(r.Value, 1, 1 << 20); break;
            }
        var features = new List<Feature>();
        r = new Reader(b);
        for (int f; (f = r.Next()) != 0;)
            if (f == 2)
                features.Add(ReadFeature(r.Bytes, keys, values));
        return new Layer(name, extent, features);
    }

    static object ReadValue(ReadOnlySpan<byte> b)
    {
        object v = "";
        var r = new Reader(b);
        for (int f; (f = r.Next()) != 0;)
            v = f switch
            {
                1 => Encoding.UTF8.GetString(r.Bytes),
                2 => (double)BitConverter.ToSingle(r.Bytes),
                3 => BitConverter.ToDouble(r.Bytes),
                4 or 5 => (double)(long)r.Value,
                6 => (double)((long)(r.Value >> 1) ^ -(long)(r.Value & 1)),
                7 => r.Value != 0,
                _ => v
            };
        return v;
    }

    static Feature ReadFeature(ReadOnlySpan<byte> b, List<string> keys, List<object> values)
    {
        var o = new Feature();
        var r = new Reader(b);
        for (int f; (f = r.Next()) != 0;)
            if (f == 2)
            {
                var t = new Reader(r.Bytes);
                while (t.More)
                {
                    ulong k = t.Varint(), v = t.Varint();
                    if (k < (ulong)keys.Count && v < (ulong)values.Count)
                        o.Tags[keys[(int)k]] = values[(int)v];
                }
            }
            else if (f == 3)
                o.Type = (int)r.Value;
            else if (f == 4)
                ReadGeometry(r.Bytes, o);
        return o;
    }

    static void ReadGeometry(ReadOnlySpan<byte> b, Feature o)
    {
        var r = new Reader(b);
        var part = new List<(int, int)>();
        int x = 0, y = 0;
        void Done()
        {
            if (part.Count > 0)
                o.Parts.Add([.. part]);
            part.Clear();
        }
        while (r.More)
        {
            ulong c = r.Varint();
            int what = (int)(c & 7);
            if (what == 7)
            {
                if (part.Count > 0)
                    part.Add(part[0]);
                continue;
            }
            for (ulong n = c >> 3; n > 0; n--)
            {
                ulong dx = r.Varint(), dy = r.Varint();
                x += (int)(dx >> 1) ^ -(int)(dx & 1);
                y += (int)(dy >> 1) ^ -(int)(dy & 1);
                if (what == 1)
                    Done();
                part.Add((x, y));
            }
        }
        Done();
    }
}
