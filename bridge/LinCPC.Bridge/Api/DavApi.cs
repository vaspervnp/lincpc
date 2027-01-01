using System.Text;
using LinCPC.Bridge.Dav;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Api;

/// <summary>
/// The calendar and the contacts, for the command davsync (plan item 257). POST /api/dav/calendar?id=ID&amp;last=NUMBER with the
/// file in the body: a line "NUMBER HERE THERE GONE", a line with a remark, which may be empty, and the file as it is to be. The number is
/// what the next time is asked with.
/// </summary>
public static class DavApi
{
    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapDav(this WebApplication app)
    {
        var g = app.MapGroup("/api/dav").ForOwn();
        foreach (string what in (string[])["calendar", "contacts"])
            g.MapPost("/" + what, async (Sync sync, string? id, string? last, int? sure, HttpContext c, ILogger<Sync> log) =>
            {
                if (id is not { Length: >= 8 and <= 40 })
                    return Say("Whose is it?", 400);
                using var r = new StreamReader(c.Request.Body, Encoding.UTF8);
                string file = await r.ReadToEndAsync(c.RequestAborted);
                try
                {
                    var d = await sync.Go(what == "calendar", id, last ?? "", file, sure == 1, c.RequestAborted);
                    return Results.Text($"{d.Number} {d.Here} {d.There} {d.Gone}\n{Letters.Of(d.Note)}\n{d.New}", "text/plain", Encoding.UTF8);
                }
                catch (DavFault e)
                {
                    return Say(Letters.Of(e.Message), 502);
                }
                catch (Exception e) when (e is HttpRequestException or IOException or UriFormatException or UnauthorizedAccessException)
                {
                    log.LogWarning("{What}: {Message}", what, e.Message);
                    return Say("The server of the calendar broke off", 502);
                }
            });
    }
}
