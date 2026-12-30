using LinCPC.Web.Chess;

// The lines of walk.cpp on the standard input: the site's board plays the same games, and says where it differs.
var board = new ChessBoard();
int lines = 0, wrong = 0;
var states = new SortedDictionary<string, int>();
string moves = "";
static string Name(int s) => $"{(char)('a' + (s & 7))}{(char)('1' + (s >> 3))}";
for (string? line; (line = Console.ReadLine()) != null; lines++)
{
    var part = line.Split('|');
    if (part[0] == "new")
        (board, moves) = (new ChessBoard(), "");
    else if (board.Move(part[0]))
        moves += " " + part[0];
    else
    {
        Console.WriteLine($"refused: {part[0]} after{moves}");
        return 1;
    }
    var want = part[1].Split(' ', StringSplitOptions.RemoveEmptyEntries).Select(m => m[..4]).Distinct().Order().ToList();
    var have = board.Moves().Select(m => Name(m.From) + Name(m.To)).Order().ToList();
    string state = board.State();
    states[state] = states.GetValueOrDefault(state) + 1;
    int with = int.Parse(part[3]), without = int.Parse(part[4]);
    bool three = state == ChessState.Three, ok = part[2] == state || part[2] == "play" && (three && without > 2 || state == ChessState.Long && board.Plies == ChessBoard.Longest);
    if (with > 2 && part[2] == "play" && !three)
        ok = false;
    if (part[1].Split(' ').Any(m => m.Length == 5) && (board.Move(part[1].Split(' ').First(m => m.Length == 5)[..4]) || board.Move(part[1].Split(' ').First(m => m.Length == 5)[..4] + "k")))
        ok = false;                             // (a pawn at the end becomes something, and not a king)
    if (ok && want.SequenceEqual(have))
        continue;
    if (++wrong < 5)
        Console.WriteLine($"after{moves}: {state} for {part[2]} {with} {without}; missing {string.Join(' ', want.Except(have))}, too many {string.Join(' ', have.Except(want))}");
}
Console.WriteLine($"{lines} positions, {wrong} wrong; " + string.Join(", ", states.Select(s => $"{s.Key} {s.Value}")));
return wrong == 0 ? 0 : 1;
