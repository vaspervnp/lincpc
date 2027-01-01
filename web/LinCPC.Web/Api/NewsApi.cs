using System.Text;
using LinCPC.Web.Data;
using LinCPC.Web.News;
using LinCPC.Web.Reader;
using LinCPC.Web.Services;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Api;

/// <summary>
/// News and the weather for an Amstrad, as lines of text with TABs over plain http (docs/NEWS.md). An error is a line of English with
/// a status of 4xx or 5xx. The feeds of the site are everybody's; another one, by its address, is for people with an account: "p" is
/// the pass of theirs (ReaderPass), since to fetch it is to fetch a page.
/// </summary>
public static class NewsApi
{
    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapNews(this WebApplication app)
    {
        var news = app.MapGroup("/api/news");

        news.MapGet("/", (Feeds feeds) => Say(string.Concat(feeds.Chosen.Select((f, i) => $"{i + 1}\t{f.Name}\n")) + "end"));

        news.MapGet("/{id:int}/{key?}", async (int id, string? key, Feeds feeds, HttpContext c) =>
            id < 1 || id > feeds.Chosen.Count ? Say("There is no such feed", 404) : await One(feeds, feeds.Chosen[id - 1].At, key, c.RequestAborted));

        news.MapGet("/at/{key?}", async (string? key, string? u, string? p, Feeds feeds, ReaderPass passes, Db db, IOptions<ReaderOptions> o, HttpContext c) =>
        {
            var pass = o.Value.On ? passes.Find(p, c.Connection.RemoteIpAddress) : null;
            if (pass == null || !await db.Users.AnyAsync(x => x.Id == pass.User && !x.Blocked))
                return Say("pass", 401);
            if (!passes.Count(pass))
                return Say("Too many in this minute. Wait a little", 429);
            Uri? at;
            if (key != null)                // (its keys begin with the number of the feed: the address is too long to be sent each time)
            {
                if (key.Length != 16 || (at = feeds.Of(key[..8])) == null)
                    return Say("Load the feed again", 404);
            }
            else if (!Uri.TryCreate(u?.Contains("://") == true ? u : "https://" + u, UriKind.Absolute, out at) || at.Scheme is not ("http" or "https"))
                return Say("That is no address", 400);
            await pass.AtOnce.WaitAsync(c.RequestAborted);
            try
            {
                return await One(feeds, at, key?[8..], c.RequestAborted, Feeds.Number(at));
            }
            finally
            {
                pass.AtOnce.Release();
            }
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

    /// <summary>key null: "TITLE", then "KEY TAB MINUTES TAB TITLE" for each thing, -1 minutes when it does not say when; else that thing.</summary>
    static async Task<IResult> One(Feeds feeds, Uri at, string? key, CancellationToken stop, string number = "")
    {
        Feed f;
        try
        {
            f = await feeds.Get(at, stop);
        }
        catch (PageFault e)
        {
            return Say(e.Message, 502);
        }
        static long Ago(Item i) => i.When is { } w ? Math.Max(0, (long)(DateTimeOffset.UtcNow - w).TotalMinutes) : -1;
        if (key == null)
            return Say(f.Title + "\n" + string.Concat(f.Items.Select(i => $"{number}{i.Key}\t{Ago(i)}\t{i.Title}\n")) + "end");
        return f.Items.FirstOrDefault(i => i.Key == key) is { } it ? Say($"{it.Title}\n{Ago(it)}\t{it.Link}\n{it.Text}") : Say("It is not in the feed any more", 404);
    }
}
