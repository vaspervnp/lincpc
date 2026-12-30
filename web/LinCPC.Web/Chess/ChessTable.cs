using System.Collections.Concurrent;
using System.Security.Cryptography;
using System.Text;
using LinCPC.Web.Data;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Chess;

/// <summary>Those who wait for the other's move: they are told when a game has changed.</summary>
public sealed class ChessBell
{
    readonly ConcurrentDictionary<int, TaskCompletionSource> _all = new();

    public Task Next(int game) => _all.GetOrAdd(game, _ => new(TaskCreationOptions.RunContinuationsAsynchronously)).Task;

    public void Ring(int game)
    {
        if (_all.TryRemove(game, out var t))
            t.TrySetResult();
    }
}

/// <summary>Games of chess between two people with accounts, each at an Amstrad (docs/COMMUNITY.md, "Chess").</summary>
public sealed class ChessTable(Db db, ChessBell bell)
{
    public const int OffersEach = 3, GamesEach = 20;
    static readonly TimeSpan OfferLasts = TimeSpan.FromDays(7), MoveWithin = TimeSpan.FromDays(30), KeptFor = TimeSpan.FromDays(60);

    IQueryable<ChessGame> All => db.ChessGames.Include(g => g.White).Include(g => g.Black);

    static string Key() => RandomNumberGenerator.GetString("abcdefghjkmnpqrstuvwxyz23456789", 16);

    public static bool Has(ChessGame g, string user) => g.WhiteId == user || g.BlackId == user;

    /// <summary>What is too old goes; a game in which nobody has moved for a month is lost for the one whose turn it was.</summary>
    async Task Sweep()
    {
        var now = DateTime.UtcNow;
        DateTime offer = now - OfferLasts, move = now - MoveWithin, end = now - KeptFor;
        await db.ChessGames.Where(g => g.State == ChessState.Offer && g.Changed < offer || g.State != ChessState.Offer && g.State != ChessState.Play && g.Changed < end).ExecuteDeleteAsync();
        await db.ChessGames.Where(g => g.State == ChessState.Play && g.Changed < move)
            .ExecuteUpdateAsync(s => s.SetProperty(g => g.State, ChessState.Late).SetProperty(g => g.Version, g => g.Version + 1).SetProperty(g => g.Changed, now));
    }

    /// <summary>Lines "KIND TAB id TAB colour TAB name TAB plies TAB state": my games, what I offer, what is offered to me or to all.
    /// What waits for me comes first, what is over last: an Amstrad shows twelve of them.</summary>
    public async Task<string> List(AppUser me)
    {
        await Sweep();
        string name = me.UserName!.ToUpperInvariant();
        var mine = await All.Where(g => g.WhiteId == me.Id || g.BlackId == me.Id).OrderByDescending(g => g.Changed).Take(40).ToListAsync();
        var lines = mine.Select(g => (Rank: g.State == ChessState.Play ? Turn(g) == me.Id ? 0 : 2 : g.State == ChessState.Offer ? 3 : 5,
            Text: Line(g.State == ChessState.Offer ? "mine" : "game", g, me.Id))).ToList();
        var others = await All.Where(g => g.State == ChessState.Offer && g.WhiteId != me.Id && g.BlackId != me.Id && (g.For == null || g.For == name))
            .Where(g => (g.White == null || !g.White.Blocked) && (g.Black == null || !g.Black.Blocked)).OrderBy(g => g.For == null).ThenBy(g => g.Created).Take(20).ToListAsync();
        lines.AddRange(others.Select(g => (g.For != null ? 1 : 4, Line(g.For != null ? "asked" : "open", g, null))));
        return string.Concat(lines.OrderBy(l => l.Rank).Take(24).Select(l => l.Text)) + "end\n";
    }

    public static string? Turn(ChessGame g) => (g.Plies & 1) == 0 ? g.WhiteId : g.BlackId;

    static string Line(string kind, ChessGame g, string? me)    // (the colour: that of the one who reads it)
    {
        bool white = me != null ? g.WhiteId == me : g.WhiteId == null;
        var other = me == null ? g.White ?? g.Black : white ? g.Black : g.White;
        return $"{kind}\t{g.Id}\t{(white ? 'w' : 'b')}\t{other?.UserName ?? (g.For == null ? "-" : g.For.ToLowerInvariant())}\t{g.Plies}\t{g.State}\n";
    }

    /// <summary>The whole game for one of its players: a line about it, its moves in lines of twelve, "end".</summary>
    public static string Text(ChessGame g, string me)
    {
        bool white = g.WhiteId == me;
        var s = new StringBuilder($"{g.Id}\t{(white ? 'w' : 'b')}\t{(white ? g.Black : g.White)?.UserName ?? "-"}\t{g.State}\t"
                                  + $"{(g.DrawBy == null ? '-' : g.DrawBy == me ? 'm' : 'y')}\t{g.Version}\t{(white ? g.WhiteKey : g.BlackKey)}\t{g.Plies}\n");
        foreach (var line in g.Moves.Split(' ', StringSplitOptions.RemoveEmptyEntries).Chunk(12))
            s.Append(string.Join(' ', line)).Append('\n');
        return s.Append("end\n").ToString();
    }

    public Task<ChessGame?> Find(int id) => All.FirstOrDefaultAsync(g => g.Id == id);

    public async Task<(ChessGame? Game, string? Error)> Offer(AppUser me, char colour, string? forWhom)
    {
        await Sweep();
        if (await db.ChessGames.CountAsync(g => g.State == ChessState.Offer && (g.WhiteId == me.Id || g.BlackId == me.Id)) >= OffersEach)
            return (null, $"you offer {OffersEach} games already");
        if (await db.ChessGames.CountAsync(g => g.State == ChessState.Play && (g.WhiteId == me.Id || g.BlackId == me.Id)) >= GamesEach)
            return (null, $"you play {GamesEach} games already");
        if (forWhom != null)
        {
            forWhom = forWhom.ToUpperInvariant();
            if (forWhom == me.UserName!.ToUpperInvariant())
                return (null, "that is you");
            if (!await db.Users.AnyAsync(u => u.NormalizedUserName == forWhom && !u.Blocked))
                return (null, "there is nobody of that name");
        }
        bool white = colour == 'w' || colour != 'b' && RandomNumberGenerator.GetInt32(2) == 0;
        var now = DateTime.UtcNow;
        var g = new ChessGame { WhiteId = white ? me.Id : null, BlackId = white ? null : me.Id, For = forWhom, State = ChessState.Offer, WhiteKey = Key(), BlackKey = Key(), Created = now, Changed = now };
        db.ChessGames.Add(g);
        await db.SaveChangesAsync();
        return (g, null);
    }

    public async Task<(ChessGame? Game, string? Error)> Join(AppUser me, int id)
    {
        if (await Find(id) is not { State: ChessState.Offer } g || g.For != null && g.For != me.UserName!.ToUpperInvariant())
            return (null, "that game is not offered any more");
        if (Has(g, me.Id))
            return (null, "it is your own: somebody else has to take it");
        var now = DateTime.UtcNow;
        bool white = g.WhiteId == null;                         // (one statement: two who come at once do not both get it)
        int n = await db.ChessGames.Where(x => x.Id == id && x.State == ChessState.Offer).ExecuteUpdateAsync(s => (white
            ? s.SetProperty(x => x.WhiteId, me.Id) : s.SetProperty(x => x.BlackId, me.Id))
            .SetProperty(x => x.State, ChessState.Play).SetProperty(x => x.Version, x => x.Version + 1).SetProperty(x => x.Changed, now));
        if (n != 1)
            return (null, "somebody else was faster");
        return (await Again(g), null);
    }

    /// <summary>A move of mine: ply is how many there were before it, so that one which was sent twice is made once.</summary>
    public async Task<(ChessGame? Game, string? Error)> Move(AppUser me, int id, int ply, string move)
    {
        if (await Find(id) is not { } g || !Has(g, me.Id))
            return (null, "you have no such game");
        if (ply == g.Plies - 1 && g.Moves.EndsWith(" " + move) && Turn(g) != me.Id)
            return (g, null);                                   // (its answer was lost on the way)
        if (g.State != ChessState.Play)
            return (null, "that game is over");
        if (ply != g.Plies || Turn(g) != me.Id)
            return (null, "it is not your turn");
        var board = ChessBoard.Of(g.Moves);
        if (!board.Move(move))
            return (null, "that is no move here");
        string moves = g.Moves + " " + move, state = board.State();
        var now = DateTime.UtcNow;
        int n = await db.ChessGames.Where(x => x.Id == id && x.Version == g.Version).ExecuteUpdateAsync(s => s.SetProperty(x => x.Moves, moves).SetProperty(x => x.Plies, ply + 1)
            .SetProperty(x => x.State, state).SetProperty(x => x.DrawBy, x => x.DrawBy == me.Id ? me.Id : null).SetProperty(x => x.Version, x => x.Version + 1).SetProperty(x => x.Changed, now));
        return n == 1 ? (await Again(g), null) : (null, "it is not your turn");
    }

    /// <summary>"resign", "draw" (offered, or the other's offer taken), "cancel" (an offer of a game).</summary>
    public async Task<(ChessGame? Game, string? Error)> End(AppUser me, int id, string how)
    {
        if (await Find(id) is not { } g || !Has(g, me.Id))
            return (null, "you have no such game");
        if (how == "cancel")
            return await db.ChessGames.Where(x => x.Id == id && x.State == ChessState.Offer).ExecuteDeleteAsync() == 1 ? (g, null) : (null, "that game has begun");
        if (g.State != ChessState.Play)
            return (null, "that game is over");
        string state = how == "resign" ? ChessState.Given : g.DrawBy != null && g.DrawBy != me.Id ? ChessState.Agreed : ChessState.Play;
        var now = DateTime.UtcNow;
        int n = await db.ChessGames.Where(x => x.Id == id && x.Version == g.Version).ExecuteUpdateAsync(s => s.SetProperty(x => x.State, state).SetProperty(x => x.DrawBy, me.Id)
            .SetProperty(x => x.Version, x => x.Version + 1).SetProperty(x => x.Changed, now));
        return n == 1 ? (await Again(g), null) : (null, "the other was faster: look again");
    }

    async Task<ChessGame> Again(ChessGame g)                    // as it is now; and who waits for it hears
    {
        db.ChangeTracker.Clear();
        g = (await Find(g.Id))!;
        bell.Ring(g.Id);
        return g;
    }
}
