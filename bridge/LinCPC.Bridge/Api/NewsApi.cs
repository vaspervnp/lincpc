using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Api;

/// <summary>A feed of one's own for the program News, whatever its address (docs/NEWS.md): to fetch it is to fetch a page. The
/// feeds that are for everybody, and the weather, are the site's.</summary>
public static class NewsApi
{
    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapNews(this WebApplication app)
        => app.MapGet("/api/news/at/{key?}", async (string? key, string? u, Feeds feeds, HttpContext c) =>
        {
            Uri? at;
            if (key != null)                // (its keys begin with the number of the feed: the address is too long to be sent each time)
            {
                if (key.Length != 16 || (at = feeds.Of(key[..8])) == null)
                    return Say("Load the feed again", 404);
            }
            else if (!Uri.TryCreate(u?.Contains("://") == true ? u : "https://" + u, UriKind.Absolute, out at) || at.Scheme is not ("http" or "https"))
                return Say("That is no address", 400);
            var (text, status) = await feeds.Told(at, key?[8..], c.RequestAborted, Feeds.Number(at));
            return Say(text, status);
        });
}
