using System.Text;
using LinCPC.Fetch;
using LinCPC.Web.News;

namespace LinCPC.Web.Api;

/// <summary>
/// News and the weather for an Amstrad, as lines of text with TABs over plain http (docs/NEWS.md). An error is a line of English with
/// a status of 4xx or 5xx. The feeds are those that the keeper of the site has chosen: whatever address one likes is read by the
/// bridge on one's own PC (bridge/).
/// </summary>
public static class NewsApi
{
    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapNews(this WebApplication app)
    {
        var news = app.MapGroup("/api/news");

        news.MapGet("/", (Feeds feeds) => Say(string.Concat(feeds.Chosen.Select((f, i) => $"{i + 1}\t{f.Name}\n")) + "end"));

        news.MapGet("/{id:int}/{key?}", async (int id, string? key, Feeds feeds, HttpContext c) =>
        {
            if (id < 1 || id > feeds.Chosen.Count)
                return Say("There is no such feed", 404);
            var (text, status) = await feeds.Told(feeds.Chosen[id - 1].At, key, c.RequestAborted);
            return Say(text, status);
        });

        var weather = app.MapGroup("/api/weather");

        weather.MapGet("/find", async (string? q, Weather w) => await Told(w.Finds, () => w.Find(q ?? "")));

        weather.MapGet("/{lat:double}/{lon:double}", async (double lat, double lon, Weather w) =>
            Math.Abs(lat) > 90 || Math.Abs(lon) > 180 ? Say("There is no such place", 400) : await Told(w.Works, () => w.At(lat, lon)));
    }

    static async Task<IResult> Told(bool on, Func<Task<string>> ask)
    {
        if (!on)
            return Say("This site has no weather", 404);
        try
        {
            return Say(await ask() + "end");
        }
        catch (WeatherFault e)
        {
            return Say(e.Message, 502);
        }
    }
}
