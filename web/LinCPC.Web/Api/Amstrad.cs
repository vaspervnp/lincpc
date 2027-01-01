using System.Text;
using LinCPC.Web.Data;
using LinCPC.Web.Services;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Api;

/// <summary>
/// What the program Community asks for, over plain http: lines of text, their fields parted by tabs.
/// An error is a line of English with a status of 4xx. docs/COMMUNITY.md describes all of it.
/// </summary>
public static class Amstrad
{
    const int Page = 15;                                // works in a list: what a screen of the CPC holds

    static IResult Say(string text, int status = 200) => Results.Text(text.EndsWith('\n') ? text : text + "\n", "text/plain", Encoding.UTF8, status);

    static string Kinds(Kind k) => k.ToString().ToLowerInvariant();

    static Kind? KindOf(string? s) => s switch
    {
        "program" => Kind.Program, "picture" => Kind.Picture, "music" => Kind.Music, "source" => Kind.Source, "room" => Kind.Room, _ => null
    };

    static string Flat(string s) => s.Replace('\t', ' ').Replace('\n', ' ');

    static async Task<byte[]> Body(HttpRequest q)
    {
        using var m = new MemoryStream();
        await q.Body.CopyToAsync(m);
        return m.ToArray();
    }

    /// <summary>A signed request: its body and who sent it, or the answer that says why not.</summary>
    static async Task<(byte[] Body, AppUser User, Device Device, IResult? No)> Signed(HttpRequest q, Devices devices)
    {
        byte[] body = await Body(q);
        var (user, device, error) = await devices.Who(q, body);
        return error == null ? (body, user!, device!, null)
            : (body, null!, null!, Say(error, error.StartsWith("count ") ? 409 : 401));
    }

    public static void MapAmstrad(this WebApplication app)
    {
        var api = app.MapGroup("/api");

        api.MapGet("/works", async (string? kind, string? q, string? user, int? page, WorkStore store) =>
        {
            if (kind is { Length: > 0 } and not "all" && KindOf(kind) == null)
                return Say("the kinds are program, picture, music, source, room", 400);
            var all = store.Find(KindOf(kind), q);
            if (!string.IsNullOrEmpty(user))
                all = all.Where(w => w.User.NormalizedUserName == user.ToUpperInvariant());
            int at = Math.Clamp(page ?? 1, 1, 100000);
            var some = await all.Skip((at - 1) * Page).Take(Page + 1).ToListAsync();
            var s = new StringBuilder();
            foreach (var w in some.Take(Page))
                s.Append($"{w.Id}\t{Kinds(w.Kind)}\t{w.Size}\t{w.User.UserName}\t{w.FileName}\t{Flat(w.Title)}\n");
            s.Append(some.Count > Page ? "more\n" : "end\n");
            return Say(s.ToString());
        });

        api.MapGet("/works/{id:int}", async (int id, WorkStore store) =>
        {
            var w = await store.Seen.FirstOrDefaultAsync(x => x.Id == id);
            return w == null ? Say("there is no such work", 404)
                : Say($"{w.Id}\t{Kinds(w.Kind)}\t{w.Size}\t{w.User.UserName}\t{w.FileName}\t{Flat(w.Title)}\n"
                      + $"{w.Changed:yyyy-MM-dd}\t{w.Downloads}\n{w.Description}\n");
        });

        api.MapGet("/works/{id:int}/file", async (int id, WorkStore store) =>
        {
            var w = await store.Seen.FirstOrDefaultAsync(x => x.Id == id);
            if (w == null)
                return Say("there is no such work", 404);
            await store.Counted(w);
            return Results.Bytes(await store.Bytes(w), "application/octet-stream");
        });

        api.MapGet("/scores", async (Db db) =>
        {
            var s = new StringBuilder();
            foreach (var g in Games.All)
            {
                var best = await Scores(db, g).FirstOrDefaultAsync();
                s.Append($"{g.Id}\t{g.Name}\t{g.Unit}\t{best?.Points}\t{best?.User.UserName}\n");
            }
            return Say(s.ToString());
        });

        api.MapGet("/scores/{game}", async (string game, Db db) =>
        {
            if (Games.Find(game) is not { } g)
                return Say("the site keeps no scores of that game", 404);
            var s = new StringBuilder();
            foreach (var x in await Scores(db, g).Take(20).ToListAsync())
                s.Append($"{x.Points}\t{x.User.UserName}\t{x.When:yyyy-MM-dd}\n");
            return Say(s.ToString());
        });

        // ---- the login: "lookup name-of-the-machine" -> "id nonce user proof"
        api.MapPost("/login", async (HttpRequest q, Devices devices) =>
        {
            var part = Encoding.ASCII.GetString(await Body(q)).Trim().Split(' ', 2);
            if (part[0].Length != 16 || part[0].Any(c => !char.IsAsciiHexDigitLower(c)))
                return Say("that is no login", 400);
            string name = new([.. (part.Length > 1 ? part[1] : "").Where(c => c is > ' ' and < (char)127).Take(24)]);
            var (answer, error) = await devices.Login(part[0], name.Length > 0 ? name : "lincpc");
            return error == null ? Say(answer!) : Say(error, 403);
        });

        // ---- signed: who am I, and what is mine
        api.MapPost("/me", async (HttpRequest q, Devices devices, Db db) =>
        {
            var (_, user, device, no) = await Signed(q, devices);
            if (no != null)
                return no;
            int works = await db.Works.CountAsync(w => w.UserId == user.Id), scores = await db.Scores.CountAsync(x => x.UserId == user.Id);
            return Say($"{user.UserName}\t{device.Name}\t{works}\t{scores}\n");
        });

        api.MapPost("/logout", async (HttpRequest q, Devices devices, Db db) =>
        {
            var (_, _, device, no) = await Signed(q, devices);
            if (no != null)
                return no;
            await db.Devices.Where(d => d.Id == device.Id).ExecuteDeleteAsync();
            return Say("logged out");
        });

        // ---- signed: a work. The body is a line "kind TAB file TAB title TAB description", and the file
        api.MapPost("/works", async (HttpRequest q, Devices devices, WorkStore store) =>
        {
            var (body, user, _, no) = await Signed(q, devices);
            if (no != null)
                return no;
            int end = Array.IndexOf(body, (byte)'\n');
            if (end is < 0 or > 2000)
                return Say("that is no work", 400);
            var part = Encoding.UTF8.GetString(body, 0, end).Split('\t');
            if (part.Length != 4 || KindOf(part[0]) is not { } kind)
                return Say("the kinds are program, picture, music, source, room", 400);
            if (WorkRules.Line(part[2], 60) is not { } title || WorkRules.Line(part[3], 400) is not { } text)
                return Say("a title has at most 60 characters, a description 400", 400);
            var (work, anew, error) = await store.Put(user, kind, part[1], title, text, body.AsMemory(end + 1));
            return error != null ? Say(error, 400) : Say($"{(anew ? "changed" : "new")} {work!.Id}");
        });

        api.MapPost("/works/{id:int}/remove", async (int id, HttpRequest q, Devices devices, Db db, WorkStore store) =>
        {
            var (_, user, _, no) = await Signed(q, devices);
            if (no != null)
                return no;
            var w = await db.Works.FirstOrDefaultAsync(x => x.Id == id && x.UserId == user.Id);
            if (w == null)
                return Say("you have no such work", 404);
            await store.Remove(w);
            return Say("removed");
        });

        // ---- signed: scores, lines of "game number" -> "game TAB rank TAB of how many TAB the best kept"
        api.MapPost("/scores", async (HttpRequest q, Devices devices, Db db) =>
        {
            var (body, user, _, no) = await Signed(q, devices);
            if (no != null)
                return no;
            var s = new StringBuilder();
            foreach (string line in Encoding.ASCII.GetString(body).Split('\n', StringSplitOptions.RemoveEmptyEntries).Take(40))
            {
                var part = line.Split(' ');
                if (part.Length != 2 || Games.Find(part[0]) is not { } g || !int.TryParse(part[1], out int points)
                    || points < 1 || points > g.Most)
                    return Say("no score: " + new string([.. line.Where(c => c is >= ' ' and < (char)127).Take(40)]), 400);
                var mine = await db.Scores.FirstOrDefaultAsync(x => x.Game == g.Id && x.UserId == user.Id);
                if (mine == null)
                    db.Scores.Add(mine = new Score { Game = g.Id, UserId = user.Id, Points = points, When = DateTime.UtcNow });
                else if (g.LessIsBetter ? points < mine.Points : points > mine.Points)
                    (mine.Points, mine.When) = (points, DateTime.UtcNow);
                await db.SaveChangesAsync();
                var all = db.Scores.Where(x => x.Game == g.Id && !x.User.Blocked);
                int rank = 1 + await all.CountAsync(x => g.LessIsBetter ? x.Points < mine.Points : x.Points > mine.Points);
                s.Append($"{g.Id}\t{rank}\t{await all.CountAsync()}\t{mine.Points}\n");
            }
            return Say(s.ToString());
        });
    }

    public static IQueryable<Score> Scores(Db db, Game g)
    {
        var all = db.Scores.Include(x => x.User).Where(x => x.Game == g.Id && !x.User.Blocked);
        return g.LessIsBetter ? all.OrderBy(x => x.Points).ThenBy(x => x.When) : all.OrderByDescending(x => x.Points).ThenBy(x => x.When);
    }
}
