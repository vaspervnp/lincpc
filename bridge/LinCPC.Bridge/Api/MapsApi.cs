using System.Text;
using LinCPC.Bridge.Map;

namespace LinCPC.Bridge.Api;

/// <summary>
/// The map of OpenStreetMap for an Amstrad, over plain http (docs/MAPS.md): the bytes of its screen, and places
/// found by their names. An error is a line of English with a status of 4xx or 5xx; 503 is none, but the queue
/// (MapQueue): ask again in three seconds.
/// </summary>
public static class MapsApi
{
    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    static IResult No(MapFault e, int status, HttpResponse r)
    {
        if (e is not MapWait)
            return Say(e.Message, status);
        r.Headers.RetryAfter = "3";
        return Say(e.Message, 503);
    }

    public static void MapMaps(this WebApplication app)
    {
        var api = app.MapGroup("/api/map");

        api.MapGet("/{mode:int}/{z:int}/{x:long}/{y:long}/{w:int}x{h:int}", async (int mode, int z, long x, long y, int w, int h, int? first, Maps maps, HttpResponse r) =>
        {
            if (mode is < 0 or > 2 || z is < Maps.First or > Maps.Last || w is < 1 or > 80 || h is < 1 or > 200 || Math.Abs(x) > 1L << 40 || Math.Abs(y) > 1L << 40)
                return Say("there is no such part of the map", 400);
            try
            {
                byte[] o = await maps.Part(mode, z, x, y, w, h);
                if (first is > 0 && first < h)          // from this line on, then those above it: what the window shows comes first
                    o = [.. o[(first.Value * w)..], .. o[..(first.Value * w)]];
                return Results.Bytes(o, "application/octet-stream");
            }
            catch (MapFault e)
            {
                return No(e, 502, r);
            }
        });

        // x, y, z: where the map stands (column and line at zoom 19, its zoom): places near there come first
        api.MapGet("/find", async (string? q, long? x, long? y, int? z, MapFinder finder, HttpResponse r) =>
        {
            try
            {
                (double, double, double, double)? near = null;
                if (x is >= 0 and < 1L << 25 && y is >= 0 and < 1L << 27 && z is >= 8 and <= Maps.Last)
                {
                    double half = Math.Max(256 << (19 - z.Value), 40_000);      // (some 10 km around at least)
                    var (n, w) = MapFinder.Degrees(x.Value * 4 - half, y.Value - half);
                    var (s, e) = MapFinder.Degrees(x.Value * 4 + half, y.Value + half);
                    near = (w, n, e, s);
                }
                var o = new StringBuilder();
                foreach (var p in await finder.Find(q ?? "", near))
                    o.Append($"{p.X}\t{p.Y}\t{p.Zoom}\t{p.Kind}\t{p.Name}\n");
                return Say(o + "end");
            }
            catch (MapFault e)
            {
                return No(e, finder.Works ? 502 : 501, r);
            }
        });
    }
}
