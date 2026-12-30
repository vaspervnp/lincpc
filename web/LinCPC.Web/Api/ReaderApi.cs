using System.Text;
using LinCPC.Web.Data;
using LinCPC.Web.Reader;
using LinCPC.Web.Services;
using Microsoft.AspNetCore.Http.Features;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.Caching.Memory;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Api;

/// <summary>
/// The web for an Amstrad whose user has an account here (docs/DESKTOP.md, "Through the site"): pages, https ones too,
/// made simple, and pictures in the bytes of its screen, over plain http.
/// </summary>
public static class ReaderApi
{
    static IResult Page(string title, string html, int status = 200)
        => Results.Text($"<title>{PageText.Safe(PageText.Letters(title))}</title>\n{html}", "text/html", Encoding.UTF8, status);

    static IResult Say(string text, int status) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapReader(this WebApplication app)
    {
        // ---- a pass, for a signed request
        app.MapPost("/api/web/pass", async (HttpRequest q, Devices devices, ReaderPass passes, IOptions<ReaderOptions> o) =>
        {
            if (!o.Value.On)
                return Say("this site does not fetch pages", 404);
            using var m = new MemoryStream();
            await q.Body.CopyToAsync(m);
            var (user, _, error) = await devices.Who(q, m.ToArray());
            return error == null ? Say(passes.New(user!.Id, q.HttpContext.Connection.RemoteIpAddress), 200)
                : Say(error, error.StartsWith("count ") ? 409 : 401);
        });

        // ---- "Pass: PASS MODE COLUMNS INK INK INK INK": who, and how a picture is wanted
        app.MapGet("/api/web/{**rest}", async (HttpContext c, ReaderPass passes, PageAddress addresses, PageFetch fetch, PageText text, IMemoryCache cache, Db db, IOptions<ReaderOptions> o) =>
        {
            var part = c.Request.Headers["Pass"].ToString().Split(' ', StringSplitOptions.RemoveEmptyEntries);
            var pass = o.Value.On ? passes.Find(part.FirstOrDefault(), c.Connection.RemoteIpAddress) : null;
            if (pass == null || !await db.Users.AnyAsync(u => u.Id == pass.User && !u.Blocked))
                return Say("pass", 401);
            if (!passes.Count(pass))
                return Page("Too many", "<p>Too many pages in this minute. Wait a little, then load it again (r).", 429);
            string raw = c.Features.Get<IHttpRequestFeature>()!.RawTarget;
            if (addresses.Read(raw, out string why) is not { } want)
                return Page("No such page", "<p>" + PageText.Safe(why), 404);
            await pass.AtOnce.WaitAsync(c.RequestAborted);
            try
            {
                int[] n = [.. part.Skip(1).Select(s => int.TryParse(s, out int v) ? v : 0)];
                return want.Picture ? await Picture(want.At, null, n) : await One(want, n);
            }
            catch (PageFault e)
            {
                return want.Picture ? Say(e.Message, 502)
                    : Page(want.At.Host, $"<h1>{PageText.Safe(want.At.Host)}</h1>\n<p>{PageText.Safe(e.Message)}\n<p>{PageText.Safe(want.At.AbsoluteUri)}\n", 502);
            }
            finally
            {
                pass.AtOnce.Release();
            }

            async Task<IResult> Picture(Uri at, Fetched? f, int[] n)
            {
                int mode = n.Length > 0 && n[0] is 0 or 2 ? n[0] : 1, columns = n.Length > 1 ? n[1] : 56;
                int[] inks = n.Length > 5 && n[2..6].All(i => i is >= 0 and < 27) ? n[2..6] : [25, 0, 15, 2];
                string key = $"i {mode} {columns} {string.Join(',', inks)} {at.AbsoluteUri}";
                if (!cache.TryGetValue(key, out byte[]? made))
                {
                    f ??= await fetch.Get(at, true, c.RequestAborted);
                    made = await Task.Run(() => CpcPicture.Make(f.Body, mode, columns, inks));
                    cache.Set(key, made, new MemoryCacheEntryOptions { Size = made.Length + 300, SlidingExpiration = TimeSpan.FromMinutes(20) });
                }
                return Results.Bytes(made!, "image/x-cpc");
            }

            async Task<IResult> One(Wanted want, int[] n)
            {
                string key = $"p {(want.Whole ? 'W' : 't')} {want.At.AbsoluteUri}";
                if (want.Part == 1 || !cache.TryGetValue(key, out SimplePage? page))        // (the first part: anew, "load again")
                {
                    var f = await fetch.Get(want.At, false, c.RequestAborted);
                    if (f.Type.StartsWith("image/", StringComparison.OrdinalIgnoreCase))
                        return await Picture(want.At, f, n);
                    if (f.Type.Length > 0 && !f.Type.StartsWith("text/", StringComparison.OrdinalIgnoreCase) && !f.Type.Contains("html", StringComparison.OrdinalIgnoreCase)
                        && !f.Type.Contains("xml", StringComparison.OrdinalIgnoreCase) && !f.Type.StartsWith("application/json", StringComparison.OrdinalIgnoreCase))
                        throw new PageFault($"It is no page but a file: {f.Type.Split(';')[0]}, {(f.Body.Length + 1023) / 1024}K.");
                    if (f.Type.StartsWith("application/json", StringComparison.OrdinalIgnoreCase) || f.Type.StartsWith("text/", StringComparison.OrdinalIgnoreCase)
                        && !f.Type.StartsWith("text/html", StringComparison.OrdinalIgnoreCase) && !f.Type.Contains("xml"))
                        f = f with { Type = "text/plain" };
                    page = await text.Make(f, want.Whole);
                    cache.Set(key, page, new MemoryCacheEntryOptions { Size = page.Parts.Sum(p => p.Length) * 2 + 1000, SlidingExpiration = TimeSpan.FromMinutes(20) });
                }
                int k = Math.Clamp(want.Part, 1, page!.Parts.Count);
                var s = new StringBuilder();
                if (k > 1)
                    s.Append($"<p>Part {k} of {page.Parts.Count}\n");
                s.Append(page.Parts[k - 1]).Append("<hr>\n<p>");
                string at(bool whole, int part) => PageText.Safe(addresses.Make(want.At, whole, part));
                if (k < page.Parts.Count)
                    s.Append($"<a href=\"{at(want.Whole, k + 1)}\">Next part</a> ({k} of {page.Parts.Count}) ");
                if (k > 1)
                    s.Append($"<a href=\"{at(want.Whole, k - 1)}\">Part before</a> ");
                if (page.LeftOut)
                    s.Append($"<a href=\"{at(true, 1)}\">With its menus</a>");
                else if (want.Whole)
                    s.Append($"<a href=\"{at(false, 1)}\">Its text alone</a>");
                return Page(page.Title.Length > 0 ? page.Title : page.At.Host, s.Append('\n').ToString(), page.Status);
            }
        });
    }
}
