using System.Net;
using LinCPC.Web.Services;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Map;

/// <summary>The map cannot be had now: Message says why, for the person at the Amstrad (32 letters show).</summary>
public class MapFault(string why) : Exception(why);

/// <summary>
/// The vector tiles of OpenStreetMap, over https, and the store of them in Data/map. What their servers ask of
/// one that uses them (operations.osmfoundation.org/policies/vector): a User-Agent that says who it is and how
/// to reach them, tiles kept for a week at least and then asked for with If-Modified-Since, nothing fetched that
/// nobody looks at, an address that is a setting. A tile that is old is better than none when they do not answer.
/// They are asked through MapQueue, one thing in a second.
/// </summary>
public sealed class MapTiles : IDisposable
{
    public const int Deepest = 14;                      // the last zoom they have: nearer ones are drawn from it
    const int Head = 8;                                 // before the tile's bytes: its Last-Modified

    readonly MapOptions _o;
    readonly string _folder;
    readonly MapQueue _queue;
    readonly HttpClient _web;
    int _written;

    public MapTiles(IOptions<MapOptions> o, SiteFolders folders, IOptions<SiteOptions> site, MapQueue queue)
    {
        _o = o.Value;
        _folder = Path.Combine(folders.Root, "map");
        _queue = queue;
        _web = MapOptions.Client(_o, site.Value, queue.Out);
        Directory.CreateDirectory(_folder);
    }

    /// <summary>What a tile is called here and in the queue.</summary>
    public static string Name(int z, int x, int y) => $"{z}/{x}/{y}";

    /// <summary>
    /// The tile's bytes, from the store or from OpenStreetMap; none where there is no tile. One that has to be asked
    /// for stands in the queue when this returns (nothing is awaited before): so they stand there as they came.
    /// </summary>
    public async Task<byte[]> Get(string name)
    {
        string file = Path.Combine(_folder, name + ".mvt");
        try
        {
            return Good(file) ? (await File.ReadAllBytesAsync(file))[Head..] : await _queue.Ask(name, () => Fetch(name, file));
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or IOException or MapWait)
        {
            if (There(file))
                return (await File.ReadAllBytesAsync(file))[Head..];
            if (e is MapWait)
                throw;
            throw new MapFault("OpenStreetMap does not answer");
        }
    }

    static bool There(string file) => new FileInfo(file) is { Exists: true, Length: >= Head };

    /// <summary>It is there and need not be asked for.</summary>
    bool Good(string file) => There(file) && DateTime.UtcNow - File.GetLastWriteTimeUtc(file) < TimeSpan.FromDays(_o.Days);

    async Task<byte[]> Fetch(string name, string file)
    {
        byte[]? old = There(file) ? await File.ReadAllBytesAsync(file) : null;
        if (old != null && Good(file))                  // (it came between the look into the store and the queue)
            return old[Head..];
        string[] at = name.Split('/');
        using var q = new HttpRequestMessage(HttpMethod.Get, _o.Tiles.Replace("{z}", at[0]).Replace("{x}", at[1]).Replace("{y}", at[2]));
        long was = old == null ? 0 : BitConverter.ToInt64(old);
        if (was > 0)
            q.Headers.IfModifiedSince = new DateTime(was, DateTimeKind.Utc);
        using var r = await _web.SendAsync(q);
        if (r.StatusCode == HttpStatusCode.NotModified && old != null)
        {
            File.SetLastWriteTimeUtc(file, DateTime.UtcNow);
            return old[Head..];
        }
        byte[] tile = [];
        if (r.StatusCode is not (HttpStatusCode.NotFound or HttpStatusCode.NoContent))
            tile = await r.EnsureSuccessStatusCode().Content.ReadAsByteArrayAsync();
        byte[] all = [.. BitConverter.GetBytes(r.Content.Headers.LastModified?.UtcTicks ?? 0), .. tile];
        Directory.CreateDirectory(Path.GetDirectoryName(file)!);
        string tmp = file + ".new";
        await File.WriteAllBytesAsync(tmp, all);
        File.Move(tmp, file, overwrite: true);
        if (++_written % 200 == 0)                      // (the queue does one at a time)
            Tidy();
        return tile;
    }

    /// <summary>The store stays under its size: the ones asked of OpenStreetMap longest ago go.</summary>
    public void Tidy()
    {
        var files = new DirectoryInfo(_folder).GetFiles("*.mvt", SearchOption.AllDirectories);
        long all = files.Sum(f => f.Length), most = _o.CacheMb * 1024L * 1024;
        if (all <= most)
            return;
        foreach (var f in files.OrderBy(f => f.LastWriteTimeUtc))
        {
            if (all <= most * 9 / 10)
                break;
            try
            {
                all -= f.Length;
                f.Delete();
            }
            catch (IOException) { }                     // (it is being read)
        }
    }

    public void Dispose() => _web.Dispose();
}
