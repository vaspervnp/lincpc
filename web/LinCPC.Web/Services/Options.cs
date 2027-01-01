namespace LinCPC.Web.Services;

/// <summary>"Site" in the settings (web/README.md has what each is for).</summary>
public class SiteOptions
{
    public string Address { get; set; } = "http://localhost:5080";  // as the links in the mails have it
    public string Data { get; set; } = "App_Data";                  // the database, the works, the keys, mails not sent
    public string Files { get; set; } = "";                         // what "make site" made: files.json, the discs, repo/
    public string GitHub { get; set; } = "https://github.com/vaspervnp/lincpc";
    public string[] Admins { get; set; } = [];                      // the mail addresses of the administrators
    public bool Https { get; set; }                                 // browsers are sent to https (never /api and /repo)
}

/// <summary>"Mail" in the settings. Without a Host a mail is written into Data/mail instead.</summary>
public class MailOptions
{
    public string Host { get; set; } = "";
    public int Port { get; set; } = 25;
    public bool Tls { get; set; }
    public string User { get; set; } = "";
    public string Password { get; set; } = "";
    public string From { get; set; } = "";
}

/// <summary>"Map" in the settings: where the maps come from (web/README.md has the rules of those who give them).</summary>
public class MapOptions
{
    public string Tiles { get; set; } = "https://vector.openstreetmap.org/shortbread_v1/{z}/{x}/{y}.mvt";
    public string Search { get; set; } = "";                        // a Nominatim's address up to "/search": without it places are not searched
    public string Contact { get; set; } = "";                       // a mail address for them, if something is wrong
    public string Agent { get; set; } = "";                         // the whole User-Agent, instead of the one made of Address and Contact
    public int Pause { get; set; } = 1000;                          // milliseconds from one request to the next, of all there are (MapQueue)
    public int Days { get; set; } = 7;                              // so long a tile is taken from the store without asking
    public int CacheMb { get; set; } = 500;

    /// <summary>What asks their servers: it says whose it is and where to complain. connected: a new connection stands.</summary>
    public static HttpClient Client(MapOptions o, SiteOptions site, Action connected)
    {
        var web = new HttpClient(new SocketsHttpHandler
        {
            AutomaticDecompression = System.Net.DecompressionMethods.All,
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
        web.DefaultRequestHeaders.TryAddWithoutValidation("User-Agent", o.Agent.Length > 0 ? o.Agent : $"LinCPC-maps/1.0 (+{site.Address}{contact})");
        return web;
    }
}

/// <summary>"Reader" in the settings: pages and pictures of the web for Amstrads whose users have an account.</summary>
public class ReaderOptions
{
    public bool On { get; set; } = true;
    public int PerMinute { get; set; } = 60;                        // pages and pictures together, for one person
    public string Agent { get; set; } = "";                         // the whole User-Agent, instead of the one made of Address
    public string Languages { get; set; } = "el,en;q=0.8";          // what the pages are asked for in
    public string Browser { get; set; } = "";                       // a Chromium's program, for pages that JavaScript makes: "" none
    public int Tabs { get; set; } = 4;                              // so many people have a page open in it at once
    public int TabMinutes { get; set; } = 10;                       // and so long after they did something in it last
    public string[] Also { get; set; } = [];                        // "host:port" of this machine or its network that may be read all the same
    public bool Anywhere { get; set; }                              // the tests': also addresses of this machine and its network
}

/// <summary>"News" in the settings: the feeds that everybody at an Amstrad finds here (web/README.md).</summary>
public class NewsOptions
{
    public string[] Feeds { get; set; } = [];                       // "Name https://...": a name, a blank, the address
    public int Minutes { get; set; } = 20;                          // so long what was fetched serves everybody
}

/// <summary>"Weather" in the settings: the addresses of Open-Meteo, or of one's own; "" for none.</summary>
public class WeatherOptions
{
    public string Forecast { get; set; } = "https://api.open-meteo.com/v1/forecast";
    public string Search { get; set; } = "https://geocoding-api.open-meteo.com/v1/search";
    public int PerDay { get; set; } = 9000;                         // requests in a day: the free service wants less than 10,000
    public string Agent { get; set; } = "";                         // the whole User-Agent, instead of the one made of Site:Address
}

public static class Limits
{
    public const int FileSize = 1024 * 1024;            // a work: four sides of a 3-inch disc and a bit
    public const int WorksEach = 200;
    public const long BytesEach = 40L * 1024 * 1024;
    public const int WorksADay = 40;                    // sent by one person in 24 hours
    public const int DevicesEach = 10;
    public static readonly TimeSpan Code = TimeSpan.FromMinutes(10);
}
