using System.Collections.Concurrent;
using System.Globalization;
using System.Text;
using System.Text.Json;
using LinCPC.Fetch;
using LinCPC.Web.Services;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.News;

public sealed class WeatherFault(string message) : Exception(message);

/// <summary>
/// The weather of Open-Meteo (open-meteo.com, CC BY 4.0) in a few lines for an Amstrad. Its free service is for sites that are no
/// business, with less than 10,000 requests a day (web/README.md): what was got serves for half an hour everybody within some
/// ten kilometres, a place that was found is kept for a month, and beyond Weather:PerDay nothing is asked any more that day.
/// They are told the place, to a tenth of a degree, and not who asked.
/// </summary>
public sealed class Weather : IDisposable
{
    static readonly TimeSpan Half = TimeSpan.FromMinutes(30), Month = TimeSpan.FromDays(30);
    const int Kept = 2000;

    sealed record Slot(DateTime At, Task<string> Text);

    readonly WeatherOptions _o;
    readonly HttpClient _web;
    readonly ILogger<Weather> _log;
    readonly ConcurrentDictionary<string, Slot> _slots = [];
    readonly Lock _lock = new();
    int _day, _asked;

    public Weather(IOptions<WeatherOptions> o, IOptions<SiteOptions> site, ILogger<Weather> log)
    {
        _o = o.Value;
        _log = log;
        _web = new HttpClient(new SocketsHttpHandler { ActivityHeadersPropagator = null, AutomaticDecompression = System.Net.DecompressionMethods.All, PooledConnectionLifetime = TimeSpan.FromMinutes(10) })
            { Timeout = TimeSpan.FromSeconds(12), MaxResponseContentBufferSize = 2 * 1024 * 1024 };
        _web.DefaultRequestHeaders.TryAddWithoutValidation("User-Agent", _o.Agent.Length > 0 ? _o.Agent : $"LinCPC-weather/1.0 (+{site.Value.Address})");
    }

    public bool Works => _o.Forecast.Length > 0;
    public bool Finds => _o.Search.Length > 0;

    /// <summary>Lines with TABs: now, sun, hour and day (docs/NEWS.md).</summary>
    public Task<string> At(double lat, double lon)
    {
        lat = Math.Round(lat, 1);
        lon = Math.Round(lon, 1);
        string q = string.Create(CultureInfo.InvariantCulture, $"{_o.Forecast}?latitude={lat:0.0}&longitude={lon:0.0}"
            + $"&current=temperature_2m,relative_humidity_2m,weather_code,wind_speed_10m,wind_direction_10m&hourly=temperature_2m,weather_code,precipitation_probability&forecast_hours=24"
            + $"&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,wind_speed_10m_max,sunrise,sunset&forecast_days=7&timezone=auto");
        return Keep(q, Half, Told);
    }

    /// <summary>Places of that name: "lat TAB lon TAB name, region, country" each.</summary>
    public Task<string> Find(string name)
    {
        name = string.Join(' ', name.Normalize().Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries));
        if (name.Length is < 2 or > 60)
            throw new WeatherFault("Which place?");
        string language = name.Any(c => c is >= '\u0370' and < '\u0400') ? "el" : "en";
        return Keep($"{_o.Search}?name={Uri.EscapeDataString(name.ToLowerInvariant())}&count=8&language={language}&format=json", Month, Places);
    }

    async Task<string> Keep(string url, TimeSpan time, Func<JsonElement, string> made)
    {
        Slot? slot;
        lock (_lock)
        {
            if (!_slots.TryGetValue(url, out slot) || DateTime.UtcNow - slot.At > time || slot.Text.IsFaulted)
            {
                int day = (int)(DateTime.UtcNow - DateTime.UnixEpoch).TotalDays;
                if (day != _day)
                    (_day, _asked) = (day, 0);
                if (++_asked > _o.PerDay)
                    throw new WeatherFault("Too many have asked today. Tomorrow again");
                if (_slots.Count > Kept)
                    foreach (var (k, _) in _slots.OrderBy(p => p.Value.At).Take(Kept / 4))
                        _slots.TryRemove(k, out _);
                _slots[url] = slot = new Slot(DateTime.UtcNow, Task.Run(() => Ask(url, made)));
            }
        }
        return await slot.Text;
    }

    async Task<string> Ask(string url, Func<JsonElement, string> made)
    {
        try
        {
            using var r = await _web.GetAsync(url);
            if (!r.IsSuccessStatusCode)
                throw new HttpRequestException($"status {(int)r.StatusCode}");
            using var j = JsonDocument.Parse(await r.Content.ReadAsByteArrayAsync());
            return made(j.RootElement);
        }
        catch (Exception e) when (e is HttpRequestException or TaskCanceledException or IOException or JsonException or InvalidOperationException or KeyNotFoundException or FormatException or IndexOutOfRangeException)
        {
            _log.LogWarning("The weather: {Why}", e.Message);
            throw new WeatherFault("The weather service does not answer");
        }
    }

    static string Places(JsonElement j)
    {
        var o = new StringBuilder();
        if (j.TryGetProperty("results", out var all))
            foreach (var p in all.EnumerateArray())
            {
                string? part(string n) => p.TryGetProperty(n, out var v) ? v.GetString() : null;
                var names = new[] { part("name"), part("admin1"), part("country") }.Where(s => !string.IsNullOrWhiteSpace(s)).Distinct();
                o.Append(string.Create(CultureInfo.InvariantCulture, $"{p.GetProperty("latitude").GetDouble():0.00}\t{p.GetProperty("longitude").GetDouble():0.00}\t"))
                    .Append(Letters.Of(string.Join(", ", names)).Replace('\t', ' ')).Append('\n');
            }
        return o.ToString();
    }

    static string Told(JsonElement j)
    {
        var o = new StringBuilder();
        static int n(JsonElement e) => e.ValueKind == JsonValueKind.Number ? (int)Math.Round(e.GetDouble(), MidpointRounding.AwayFromZero) : 0;
        var now = j.GetProperty("current");
        int code = n(now.GetProperty("weather_code"));
        o.Append($"now\t{n(now.GetProperty("temperature_2m"))}\t{code}\t{Words(code)}\t{n(now.GetProperty("relative_humidity_2m"))}\t{n(now.GetProperty("wind_speed_10m"))}\t{Wind(n(now.GetProperty("wind_direction_10m")))}\n");
        var d = j.GetProperty("daily");
        var h = j.GetProperty("hourly");
        o.Append($"sun\t{d.GetProperty("sunrise")[0].GetString()![11..16]}\t{d.GetProperty("sunset")[0].GetString()![11..16]}\n");
        for (int i = 0; i < h.GetProperty("time").GetArrayLength(); i += 3)
        {
            code = n(h.GetProperty("weather_code")[i]);
            o.Append($"hour\t{h.GetProperty("time")[i].GetString()![11..13]}\t{n(h.GetProperty("temperature_2m")[i])}\t{code}\t{n(h.GetProperty("precipitation_probability")[i])}\n");
        }
        for (int i = 0; i < d.GetProperty("time").GetArrayLength(); i++)
        {
            code = n(d.GetProperty("weather_code")[i]);
            string day = DateTime.Parse(d.GetProperty("time")[i].GetString()!, CultureInfo.InvariantCulture).ToString("ddd d/M", CultureInfo.InvariantCulture);
            o.Append($"day\t{day}\t{code}\t{Words(code)}\t{n(d.GetProperty("temperature_2m_min")[i])}\t{n(d.GetProperty("temperature_2m_max")[i])}\t{n(d.GetProperty("precipitation_probability_max")[i])}\t{n(d.GetProperty("wind_speed_10m_max")[i])}\n");
        }
        return o.ToString();
    }

    static string Wind(int degrees) => new[] { "N", "NE", "E", "SE", "S", "SW", "W", "NW" }[(degrees % 360 + 382) / 45 % 8];

    /// <summary>The codes of the World Meteorological Organization, those that Open-Meteo uses, in 12 letters at most.</summary>
    static string Words(int code) => code switch
    {
        0 => "Clear", 1 => "Mostly clear", 2 => "Some clouds", 3 => "Cloudy", 45 or 48 => "Fog", 51 or 53 or 55 => "Drizzle", 56 or 57 => "Icy drizzle",
        61 => "Light rain", 63 => "Rain", 65 => "Heavy rain", 66 or 67 => "Icy rain", 71 => "Light snow", 73 => "Snow", 75 => "Heavy snow", 77 => "Snow grains",
        80 or 81 => "Showers", 82 => "Downpours", 85 or 86 => "Snow showers", 95 => "Thunderstorm", 96 or 99 => "Hailstorm", _ => "?"
    };

    public void Dispose() => _web.Dispose();
}
