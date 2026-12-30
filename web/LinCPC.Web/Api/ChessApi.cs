using System.Text;
using LinCPC.Web.Chess;
using LinCPC.Web.Data;
using LinCPC.Web.Services;

namespace LinCPC.Web.Api;

/// <summary>Chess between two Amstrads (docs/COMMUNITY.md, "Chess"): signed requests with a line of text, and a GET that waits.</summary>
public static class ChessApi
{
    const int Waits = 14;                                       // seconds: an Amstrad gives up after twenty without a byte

    static IResult Say(string text, int status = 200) => Results.Text(text.EndsWith('\n') ? text : text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapChess(this WebApplication app)
    {
        void Post(string path, Func<AppUser, string[], ChessTable, Task<(string? Text, string? Error)>> answer)
            => app.MapPost("/api/chess/" + path, async (HttpRequest q, Devices devices, ChessTable table) =>
            {
                using var m = new MemoryStream();
                await q.Body.CopyToAsync(m);
                var (user, _, error) = await devices.Who(q, m.ToArray());
                if (error != null)
                    return Say(error, error.StartsWith("count ") ? 409 : 401);
                if (m.Length > 80)
                    return Say("that is no request", 400);
                var (text, no) = await answer(user!, Encoding.ASCII.GetString(m.ToArray()).Split([' ', '\n'], StringSplitOptions.RemoveEmptyEntries), table);
                return no == null ? Say(text!) : Say(no, 400);
            });

        static int Id(string[] w) => w.Length > 0 && int.TryParse(w[0], out int id) ? id : -1;
        static (string?, string?) Game((ChessGame? Game, string? Error) r, AppUser me) => (r.Game == null ? null : ChessTable.Text(r.Game, me.Id), r.Error);

        Post("list", async (me, _, table) => (await table.List(me), null));
        Post("new", async (me, w, table) => Game(await table.Offer(me, w.FirstOrDefault() is "w" ? 'w' : w.FirstOrDefault() is "b" ? 'b' : '-', w.ElementAtOrDefault(1)), me));
        Post("join", async (me, w, table) => Game(await table.Join(me, Id(w)), me));
        Post("open", async (me, w, table) => await table.Find(Id(w)) is { } g && ChessTable.Has(g, me.Id) ? (ChessTable.Text(g, me.Id), null) : (null, "you have no such game"));
        Post("move", async (me, w, table) => w.Length == 3 && int.TryParse(w[1], out int ply) ? Game(await table.Move(me, Id(w), ply, w[2]), me) : (null, "ID PLY MOVE is wanted"));
        Post("end", async (me, w, table) => w is [_, "resign" or "draw" or "cancel"] ? Game(await table.End(me, Id(w), w[1]), me) : (null, "ID resign, draw or cancel is wanted"));

        // ---- whoever waits for the other's move: no signature (each one would be a file written there), but the game's key
        app.MapGet("/api/chess/watch/{id:int}/{key}/{version:int}", async (int id, string key, int version, IServiceScopeFactory scopes, ChessBell bell, HttpContext c) =>
        {
            var end = DateTime.UtcNow.AddSeconds(Waits);
            for (;;)
            {
                var rung = bell.Next(id);                       // (before it is looked at: nothing is missed)
                await using (var scope = scopes.CreateAsyncScope())
                {
                    var g = await scope.ServiceProvider.GetRequiredService<ChessTable>().Find(id);
                    string? me = g == null ? null : g.WhiteKey == key ? g.WhiteId : g.BlackKey == key ? g.BlackId : null;
                    if (me == null)
                        return Say("there is no such game", 404);
                    if (g!.Version != version)
                        return Say(ChessTable.Text(g, me));
                }
                var left = end - DateTime.UtcNow;
                if (left <= TimeSpan.Zero)
                    return Say("nothing new");
                await Task.WhenAny(rung, Task.Delay(left, c.RequestAborted));
                c.RequestAborted.ThrowIfCancellationRequested();
            }
        });
    }
}
