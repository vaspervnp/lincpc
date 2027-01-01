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
