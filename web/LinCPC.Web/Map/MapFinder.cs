using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using LinCPC.Web.Services;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Map;

/// <summary>A place that was found: column and line at zoom 19, the zoom that shows it, what it is, its name.</summary>
public sealed record Place(long X, long Y, int Zoom, string Kind, string Name);

/// <summary>
/// Places by their names, from a Nominatim. There is none until the keeper of the site sets Map:Search, because the
/// public one of OpenStreetMap wants whoever uses it to have decided so and to answer for it (web/README.md has its
/// rules). They are kept here for all of them who search: one request in a second for the whole site, the tiles of the
/// map among them (MapQueue), never before somebody asked for just that, every answer kept for a month, a User-Agent
/// that says whose it is. Who asked is not passed on.
/// </summary>
public sealed class MapFinder(IOptions<MapOptions> o, SiteFolders folders, IOptions<SiteOptions> site, MapQueue queue) : IDisposable
{
    const int Most = 8, MostKept = 5000;
    static readonly TimeSpan Keep = TimeSpan.FromDays(30);

    readonly string _folder = Path.Combine(folders.Root, "map", "find");
    readonly HttpClient _web = MapOptions.Client(o.Value, site.Value, queue.Out);
    int _written;

    public bool Works => o.Value.Search.Length > 0;

    /// <summary>What is found, the likeliest first; near: a rectangle (west, north, east, south) whose places come before others,
    /// made larger to tenths of a degree: they are not told more, and who looks at the same town finds the answer in the store.</summary>
    public async Task<List<Place>> Find(string text, (double W, double N, double E, double S)? near)
    {
        if (!Works)
            throw new MapFault("This site has no search set up");
        text = string.Join(' ', text.Normalize().Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries));
        if (text.Length is 0 or > 100)
            throw new MapFault("What is to be found?");
        string box = near is { } b ? string.Create(CultureInfo.InvariantCulture, $"{Math.Floor(b.W * 10) / 10:0.#},{Math.Ceiling(b.N * 10) / 10:0.#},{Math.Ceiling(b.E * 10) / 10:0.#},{Math.Floor(b.S * 10) / 10:0.#}") : "";
        string name = Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(text.ToUpperInvariant() + "\n" + box)))[..32];
        string file = Path.Combine(_folder, name + ".json");
        if (File.Exists(file) && DateTime.UtcNow - File.GetLastWriteTimeUtc(file) < Keep)
            return Read(await File.ReadAllBytesAsync(file));
        name = "find/" + name;                          // (the log does not say what was looked for)
        try
        {
            return Read(await queue.Soon(queue.Ask(name, () => Fetch(text, box, file)), name));
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or IOException || Broken(e))
        {
            throw new MapFault("The search does not answer");
        }
    }

    static bool Broken(Exception e) => e is JsonException or InvalidOperationException or KeyNotFoundException or FormatException;

    async Task<byte[]> Fetch(string text, string box, string file)
    {
        string q = $"{o.Value.Search}?format=jsonv2&limit={Most}&accept-language=el,en&q={Uri.EscapeDataString(text)}" + (box.Length > 0 ? "&viewbox=" + box : "");
        byte[] json = await _web.GetByteArrayAsync(q);
        try
        {
            Read(json);                                 // (what cannot be read is not kept)
        }
        catch (Exception e) when (Broken(e))
        {
            throw new JsonException("no list of places: " + e.Message);
        }
        Directory.CreateDirectory(_folder);
        await File.WriteAllBytesAsync(file, json);
        Tidy();
        return json;
    }

    /// <summary>Answers of more than a month go, and the oldest when there are too many. (The queue does one at a time.)</summary>
    void Tidy()
    {
        if (++_written % 50 != 1)
            return;
        int k = 0;
        foreach (var f in new DirectoryInfo(_folder).GetFiles("*.json").OrderByDescending(f => f.LastWriteTimeUtc))
            if (++k > MostKept || DateTime.UtcNow - f.LastWriteTimeUtc > Keep)
                f.Delete();
    }

    static double Number(JsonElement e) => e.ValueKind == JsonValueKind.Number ? e.GetDouble() : double.Parse(e.GetString() ?? "", CultureInfo.InvariantCulture);

    static List<Place> Read(byte[] json)
    {
        var o = new List<Place>();
        using var d = JsonDocument.Parse(json);
        foreach (var e in d.RootElement.EnumerateArray())
        {
            double lat = Number(e.GetProperty("lat")), lon = Number(e.GetProperty("lon"));
            int zoom = 17;
            if (e.TryGetProperty("boundingbox", out var b) && b.GetArrayLength() == 4)
            {                                           // south, north, west, east: all of it in 240 x 130 pixels
                var (x0, y0) = Pixel(Number(b[1]), Number(b[2]));
                var (x1, y1) = Pixel(Number(b[0]), Number(b[3]));
                for (zoom = Maps.Last; zoom > 3 && ((x1 - x0) / Math.Pow(2, 19 - zoom) > 240 || (y1 - y0) / Math.Pow(2, 19 - zoom) > 130); zoom--)
                    ;
                zoom = Math.Min(zoom, 17);
            }
            var (x, y) = Pixel(lat, lon);
            string kind = (e.TryGetProperty("addresstype", out var k) ? k.GetString() : null) ?? "place";
            string name = Shown((e.TryGetProperty("display_name", out var n) ? n.GetString() : null) ?? "");
            o.Add(new Place((long)x / 4, (long)y, zoom, kind.Replace('_', ' '), name));
        }
        return o;
    }

    /// <summary>In the letters LinCPC has, without the parts of the address that are not in them.</summary>
    static string Shown(string name) =>
        string.Join(", ", name.Split(", ").Select(MapText.Plain).Where(s => !string.IsNullOrEmpty(s))) is { Length: > 0 } s ? s : "?";

    /// <summary>The map's pixel at zoom 19.</summary>
    public static (double X, double Y) Pixel(double lat, double lon)
    {
        double all = 256.0 * (1 << 19), r = Math.Clamp(lat, -85.05, 85.05) * Math.PI / 180;
        return ((lon + 180) / 360 * all, (1 - Math.Asinh(Math.Tan(r)) / Math.PI) / 2 * all);
    }

    public static (double Lat, double Lon) Degrees(double x, double y)
    {
        double all = 256.0 * (1 << 19);
        return (Math.Atan(Math.Sinh(Math.PI * (1 - 2 * y / all))) * 180 / Math.PI, x / all * 360 - 180);
    }

    public void Dispose() => _web.Dispose();
}
