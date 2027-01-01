using LinCPC.Fetch;

namespace LinCPC.Bridge;

// Each has its values from Settings. An environment variable such as Map__Pause or Reader__Also__0 goes before that (the tests').

/// <summary>Where the maps come from (bridge/README.md has the rules of those who give them).</summary>
public class MapOptions
{
    public string Tiles { get; set; } = "https://vector.openstreetmap.org/shortbread_v1/{z}/{x}/{y}.mvt";
    public string Search { get; set; } = "";                        // a Nominatim's address up to "/search": without it places are not searched
    public string Contact { get; set; } = "";                       // a mail address for them, if something is wrong
    public string Agent { get; set; } = "";                         // the whole User-Agent, instead of the one made of Contact
    public int Pause { get; set; } = 1000;                          // milliseconds from one request to the next, of all there are (MapQueue)
    public int Days { get; set; } = 7;                              // so long a tile is taken from the store without asking
    public int CacheMb { get; set; } = 500;

    /// <summary>What asks their servers: it says whose it is and where to complain. connected: a new connection stands.</summary>
    public static HttpClient Client(MapOptions o, Action connected)
    {
        var web = new HttpClient(new SocketsHttpHandler
        {
            AutomaticDecompression = System.Net.DecompressionMethods.All,
            ActivityHeadersPropagator = null,                       // (no traceparent: a number that nobody there needs)
            PooledConnectionLifetime = TimeSpan.FromMinutes(10),
            PlaintextStreamFilter = (c, _) =>
            {
                connected();
                return ValueTask.FromResult(c.PlaintextStream);
            }
        })
        {
            Timeout = TimeSpan.FromSeconds(10),                     // (the others in the queue wait meanwhile)
            DefaultRequestVersion = System.Net.HttpVersion.Version20,
            DefaultVersionPolicy = HttpVersionPolicy.RequestVersionOrLower,
            MaxResponseContentBufferSize = 8 * 1024 * 1024
        };
        string contact = o.Contact.Length > 0 ? "; " + o.Contact : "";
        web.DefaultRequestHeaders.TryAddWithoutValidation("User-Agent", o.Agent.Length > 0 ? o.Agent : $"LinCPC-bridge/{Settings.Version} (+{Settings.Home}{contact})");
        return web;
    }
}

/// <summary>Pages and pictures of the web: PageFetch has the rest of it.</summary>
public class ReaderOptions : FetchOptions
{
    public int PerMinute { get; set; } = 200;                       // pages and pictures together, for one Amstrad
    public string Browser { get; set; } = "";                       // a Chromium's program, for pages that JavaScript makes: "" none
    public int Tabs { get; set; } = 4;                              // so many Amstrads have a page open in it at once
    public int TabMinutes { get; set; } = 10;                       // and so long after something was done in it last
}

/// <summary>Where the bridge writes: the maps it keeps. All of it can be thrown away.</summary>
public sealed class Folders(string root)
{
    public string Root { get; } = root;

    /// <summary>What is not to be thrown away: the code of this PC (Key). Beside the settings, or with --data there too.</summary>
    public string Keep { get; } = root == Usual() ? Settled() : root;

    static string Settled()
    {
        if (OperatingSystem.IsWindows())
            return Usual();
        string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        return OperatingSystem.IsMacOS() ? Path.Combine(home, "Library", "Application Support", "lincpc-bridge")
            : Path.Combine(Environment.GetEnvironmentVariable("XDG_CONFIG_HOME") is { Length: > 0 } c ? c : Path.Combine(home, ".config"), "lincpc-bridge");
    }

    /// <summary>The usual place: of this user, or of the service.</summary>
    public static string Usual()
    {
        if (OperatingSystem.IsWindows())
            return Path.Combine(Environment.GetFolderPath(Environment.UserInteractive ? Environment.SpecialFolder.LocalApplicationData : Environment.SpecialFolder.CommonApplicationData), "LinCPC Bridge");
        string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        if (OperatingSystem.IsMacOS())
            return Path.Combine(home, "Library", "Caches", "lincpc-bridge");
        return Path.Combine(Environment.GetEnvironmentVariable("XDG_CACHE_HOME") is { Length: > 0 } c ? c : Path.Combine(home, ".cache"), "lincpc-bridge");
    }
}
