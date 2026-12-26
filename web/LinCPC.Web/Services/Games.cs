namespace LinCPC.Web.Services;

/// <summary>The games whose scores the site keeps. LessIsBetter: a time.</summary>
public record Game(string Id, string Name, string Unit, bool LessIsBetter = false, int Most = 65535);

public static class Games
{
    // The names are those of sdk/community/games.h, which knows where each game keeps its best.
    public static readonly Game[] All =
    [
        new("vrouves", "Let's Go for Vrouves", "points"),
        new("snake", "Snake", "points"),
        new("blocks", "Blocks", "points", Most: 999999),
        new("bricks", "Bricks", "points", Most: 999999),
        new("boxes", "Boxes", "rooms", Most: 24),
        new("mines-9x9", "Mines, small", "seconds", LessIsBetter: true, Most: 9999),
        new("mines-16x16", "Mines, middle", "seconds", LessIsBetter: true, Most: 9999),
        new("mines-30x16", "Mines, large", "seconds", LessIsBetter: true, Most: 9999),
    ];

    public static Game? Find(string? id) => All.FirstOrDefault(g => g.Id == id);
}
