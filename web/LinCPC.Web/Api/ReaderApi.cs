using System.Text;
using LinCPC.Web.Data;
using LinCPC.Web.Live;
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
        app.MapGet("/api/web/{**rest}", async (HttpContext c, ReaderPass passes, PageAddress addresses, PageFetch fetch, PageText text, LiveTabs tabs, IMemoryCache cache, Db db, IOptions<ReaderOptions> o) =>
        {
            long begun = Environment.TickCount64;
            var part = c.Request.Headers["Pass"].ToString().Split(' ', StringSplitOptions.RemoveEmptyEntries);
            var pass = o.Value.On ? passes.Find(part.FirstOrDefault(), c.Connection.RemoteIpAddress) : null;
            if (pass == null || !await db.Users.AnyAsync(u => u.Id == pass.User && !u.Blocked))
                return Say("pass", 401);
            if (!passes.Count(pass))
                return Page("Too many", "<p>Too many pages in this minute. Wait a little, then load it again (r).", 429);
            string raw = c.Features.Get<IHttpRequestFeature>()!.RawTarget;
            int[] n = [.. part.Skip(1).Select(s => int.TryParse(s, out int v) ? v : 0)];
            if (LiveAddress.Read(raw) is { } wish)
                return await Done(wish);
            if (addresses.Read(raw, out string why) is not { } want)
                return Page("No such page", "<p>" + PageText.Safe(why), 404);
            await pass.AtOnce.WaitAsync(c.RequestAborted);
            try
            {
                return want.Picture ? await Picture(want.At, null) : want.Live ? await Open(want.At) : await One(want);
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

            (int Mode, int Columns, int[] Inks) Screen()
                => (n.Length > 0 && n[0] is 0 or 2 ? n[0] : 1, n.Length > 1 ? n[1] : 56, n.Length > 5 && n[2..6].All(i => i is >= 0 and < 27) ? n[2..6] : [25, 0, 15, 2]);

            Look? Wanted() => n.Length > 8 ? new Look(n[6], n[7], n[8]) : null;       // (Web since 2.9: nearer, and where)

            async Task<IResult> Picture(Uri at, Fetched? f)
            {
                var (mode, columns, inks) = Screen();
                var look = Wanted();
                string key = $"i {mode} {columns} {string.Join(',', inks)} {look} {at.AbsoluteUri}", file = "f " + at.AbsoluteUri;
                if (!cache.TryGetValue(key, out byte[]? made))
                {
                    if (f == null && !cache.TryGetValue(file, out f))       // (who goes nearer asks for the same picture again and again)
                    {
                        f = await fetch.Get(at, true, c.RequestAborted);
                        cache.Set(file, f, new MemoryCacheEntryOptions { Size = f.Body.Length + 300, SlidingExpiration = TimeSpan.FromMinutes(5) });
                    }
                    made = await Task.Run(() => CpcPicture.Make(f!.Body, mode, columns, inks, look));
                    cache.Set(key, made, new MemoryCacheEntryOptions { Size = made.Length + 300, SlidingExpiration = TimeSpan.FromMinutes(20) });
                }
                return Results.Bytes(made!, "image/x-cpc");
            }

            async Task<IResult> One(Wanted want)
            {
                string key = $"p {(want.Whole ? 'W' : 't')} {want.At.AbsoluteUri}";
                if (want.Part == 1 || !cache.TryGetValue(key, out SimplePage? page))        // (the first part: anew, "load again")
                {
                    var f = await fetch.Get(want.At, false, c.RequestAborted);
                    if (f.Type.StartsWith("image/", StringComparison.OrdinalIgnoreCase))
                        return await Picture(want.At, f);
                    if (f.Type.Length > 0 && !f.Type.StartsWith("text/", StringComparison.OrdinalIgnoreCase) && !f.Type.Contains("html", StringComparison.OrdinalIgnoreCase)
                        && !f.Type.Contains("xml", StringComparison.OrdinalIgnoreCase) && !f.Type.StartsWith("application/json", StringComparison.OrdinalIgnoreCase))
                        throw new PageFault($"It is no page but a file: {f.Type.Split(';')[0]}, {(f.Body.Length + 1023) / 1024}K.");
                    if (f.Type.StartsWith("application/json", StringComparison.OrdinalIgnoreCase) || f.Type.StartsWith("text/", StringComparison.OrdinalIgnoreCase)
                        && !f.Type.StartsWith("text/html", StringComparison.OrdinalIgnoreCase) && !f.Type.Contains("xml"))
                        f = f with { Type = "text/plain" };
                    page = await text.Make(f, want.Whole);
                    if (page.Empty && page.Scripts && tabs.On && Environment.TickCount64 - begun < 9000)
                        try                             // (nothing to read without its programs: with them, then)
                        {
                            return await Open(page.At);
                        }
                        catch (PageFault)
                        {
                        }
                    cache.Set(key, page, new MemoryCacheEntryOptions { Size = page.Parts.Sum(p => p.Length) * 2 + 1000, SlidingExpiration = TimeSpan.FromMinutes(20) });
                }
                int k = Math.Clamp(want.Part, 1, page!.Parts.Count);
                var s = new StringBuilder();
                if (k > 1)
                    s.Append($"<p>Part {k} of {page.Parts.Count}\n");
                s.Append(page.Parts[k - 1]).Append("<hr>\n<p>");
                if (page.Scripts && tabs.On && k == page.Parts.Count)
                    s.Append($"<a href=\"{PageText.Safe(addresses.Make(page.At, live: true))}\">With its programs</a> ");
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

            // ---- pages that are open in the site's browser: an Amstrad waits half a minute, so all is done before that
            async Task<IResult> Use(LiveTab t, Func<CancellationToken, Task<IResult>> what)
            {
                using var limit = CancellationTokenSource.CreateLinkedTokenSource(c.RequestAborted);
                limit.CancelAfter(TimeSpan.FromMilliseconds(Math.Max(1000, 26_000 - (Environment.TickCount64 - begun))));
                bool mine = false;
                try
                {
                    await t.One.WaitAsync(limit.Token);
                    mine = true;
                    return await what(limit.Token);
                }
                catch (Exception e) when (e is OperationCanceledException or IOException or BrowserFault or InvalidOperationException)
                {
                    if (mine)
                        await tabs.Close(t);                    // (its programs do not come to an end, or the browser is gone)
                    if (e is not OperationCanceledException)
                        c.RequestServices.GetRequiredService<ILogger<LiveTab>>().LogError("{What}", e.Message.Split('\n')[0]);
                    throw new PageFault(e is OperationCanceledException ? "It took too long." : "The site's browser could not do it.");
                }
                finally
                {
                    if (mine)
                        t.One.Release();
                }
            }

            async Task<IResult> Open(Uri at)
            {
                if (!tabs.On)
                    throw new PageFault("This site has no browser for the programs of pages.");
                using var limit = CancellationTokenSource.CreateLinkedTokenSource(c.RequestAborted);
                limit.CancelAfter(20_000);
                LiveTab t;
                try
                {
                    t = await tabs.Of(pass.User, limit.Token);
                }
                catch (Exception e) when (e is OperationCanceledException or IOException or BrowserFault)
                {
                    throw new PageFault("The site's browser does not answer.");
                }
                return await Use(t, async stop =>
                {
                    string host = t.At.Host;
                    var s = await t.Go(at, stop);
                    if (t.At.Host != host)
                        t.Whole = false;
                    return await Show(t, s, t.At.Host == host && (t.Followed || t.Page?.At != t.At) ? t.Page : null, stop);
                });
            }

            async Task<IResult> Show(LiveTab t, Sight s, SimplePage? before, CancellationToken stop, bool again = false)
            {
                t.Serial++;
                t.Page = await text.Make(s, t, t.Whole, before, again);
                int k = t.Page.First;
                return Stand(t, k > 0 ? k : again ? t.Shown : 1, t.Said(), t.Opened(), k > 0 ? 1 : again ? 2 : 0);
            }

            // stay: Web is to go on where the page is marked (1: PageText.Make), or where it asked for more of it (2)
            IResult Stand(LiveTab t, int k, List<string> said, List<Uri> opened, int stay = 0)
            {
                var page = t.Page!;
                t.Shown = k = Math.Clamp(k, 1, page.Parts.Count);
                var s = new StringBuilder();
                string to(string what, int part = 1) => PageText.Safe(LiveAddress.Make(t, what + t.Serial, part));
                foreach (string one in said)
                    s.Append($"<p>** {PageText.Safe(PageText.Letters(one.Length > 600 ? one[..600] : one))}\n");
                foreach (var u in opened)
                    s.Append($"<p>** It opens another page: <a href=\"{PageText.Safe(addresses.Make(u, live: u.Host == t.At.Host))}\">{PageText.Safe(PageText.Letters(u.Host + u.AbsolutePath is var x && x.Length > 60 ? x[..60] : x))}</a>\n");
                string body = page.Parts[k - 1];
                int at = Math.Max(body.IndexOf("<stay>", StringComparison.Ordinal), body.IndexOf("<here>", StringComparison.Ordinal));
                if (stay != 1 || s.Length > 0)
                    body = body.Replace("<stay>", "").Replace("<here>", "");
                if (stay == 1 && s.Length > 0 && at > 0)        // (what the page said stands at that place, not far above it)
                {
                    body = body.Insert(body.LastIndexOf('\n', at - 1) + 1, "<here>" + s);
                    s.Clear();
                }
                string more = stay == 2 && s.Length == 0 ? "<stay>" : "";
                if (k > 1)
                    s.Append($"<p>Part {k} of {page.Parts.Count}. <a href=\"{to("v", k - 1)}\">What stands above</a>\n");
                s.Append(body).Append("<hr>\n<p>");
                if (k < page.Parts.Count)
                    s.Append($"<a href=\"{to("v", k + 1)}\">Next part</a> ({k} of {page.Parts.Count}) ");
                else if (t.Below && !t.OnlyPart)
                {
                    s.Append($"{more}<a href=\"{to("d")}\">Is there more?</a> ");
                    more = "";
                }
                if (page.LeftOut)
                    s.Append($"<a href=\"{to("w")}\">With its menus</a> ");
                else if (page.Whole)
                    s.Append($"<a href=\"{to("t")}\">Its text alone</a> ");
                s.Append($"{more}<a href=\"{to("a")}\">{(t.OnlyPart ? "All of the page" : "Look again")}</a> <a href=\"{PageText.Safe(LiveAddress.Make(t, "p" + t.Serial, picture: true))}\">How it looks</a>\n");
                return Page(page.Title.Length > 0 ? page.Title : page.At.Host, s.ToString(), page.Status);
            }

            async Task<IResult> Done(LiveWish w)
            {
                var t = tabs.Find(w.Tab, pass.User);
                if (t?.Page == null)
                {
                    if (w.Picture)
                        return Say("That page is closed.", 404);
                    string again = tabs.On && tabs.Was(w.Tab) is { } was ? $"<p><a href=\"{PageText.Safe(addresses.Make(was, live: true))}\">Open it again</a>\n" : "";
                    return Page("Closed", $"<h1>This page is closed</h1>\n<p>The site keeps a page with its programs open for {o.Value.TabMinutes} minutes after you did something in it.\n{again}", 404);
                }
                try
                {
                    return await Use(t, async stop =>
                    {
                        if (w.Picture)
                        {
                            var (mode, columns, inks) = Screen();
                            var (png, tail) = await t.Picture(w.What == "c" ? w.N : 0, Wanted() ?? Look.All, columns, mode, stop);
                            byte[] made = await Task.Run(() => CpcPicture.Make(png, mode, columns, inks, tail: tail));
                            return Results.Bytes(Wanted() == null ? made[..^tail.Length] : made, "image/x-cpc");
                        }
                        if (w.What == "p")
                            return Page(t.Page.Title, $"<h1>{PageText.Safe(t.Page.Title)}</h1>\n<p><img src=\"{PageText.Safe(LiveAddress.Make(t, "p" + t.Serial, picture: true))}\" alt=\"The page as it looks\">\n");
                        if (w.What == "o" && w.Option < 0)
                        {
                            if (await t.Options(w.N, stop) is not var (name, all))
                                return Page("Gone", "<p>That list is not in the page any more. Go back, and load the page again (r).", 404);
                            var parts = PageText.Choices(name, all.Select(x => (LiveAddress.Make(t, $"o{w.N}-{x.At}"), x.Text, x.On)));
                            int k = Math.Clamp(w.Part, 1, parts.Count);
                            string next = k < parts.Count ? $"<p><a href=\"{PageText.Safe(LiveAddress.Make(t, "o" + w.N, k + 1))}\">Next part</a> ({k} of {parts.Count})\n" : "";
                            return Page("Choose", parts[k - 1] + next);
                        }
                        // something that is done: once, however often its address is asked for
                        string wish = $"{w.What}{w.N}-{w.Option}?{w.Query}";
                        if (w.What == "v" || !t.First(wish))
                            return Stand(t, w.What == "v" ? w.Part : t.Shown, t.Said(), t.Opened());
                        var before = t.Page;
                        bool part;
                        switch (w.What)
                        {
                            case "":
                                return await Show(t, await t.Press(w.N, stop), before, stop);
                            case "o":
                                return await Show(t, await t.Choose(w.N, w.Option, stop), before, stop);
                            case "d":
                                return await Show(t, await t.Down(stop), before, stop, true);
                            case "a":
                                part = t.OnlyPart;
                                return await Show(t, await t.Again(stop), part ? null : before, stop, true);
                            case "w" or "t":
                                t.Whole = w.What == "w";
                                return await Show(t, await t.Now(stop), null, stop);
                            case "f":
                                // Web sends the field that was typed into; before 2.9 all of the form: those that stand as they stood are not meant
                                var sent = LiveAddress.Fields(w.Query);
                                var meant = sent.Count == 1 ? sent : [.. sent.Where(f => !t.Page.Fields.TryGetValue(f.N, out var v) || v != f.Value.Trim())];
                                part = t.OnlyPart;
                                var filled = await t.Fill(meant, stop);
                                return await Show(t, filled, part || t.OnlyPart ? null : before, stop);
                            default:
                                return Page("No such page", "<p>That is no address.", 404);
                        }
                    });
                }
                catch (PageFault e)
                {
                    return w.Picture ? Say(e.Message, 502) : Page(t.At.Host, $"<h1>{PageText.Safe(t.At.Host)}</h1>\n<p>{PageText.Safe(e.Message)}\n<p><a href=\"{PageText.Safe(addresses.Make(t.At, live: true))}\">Open it again</a>\n", 502);
                }
            }
        });
    }
}
