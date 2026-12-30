namespace LinCPC.Web.Chess;

/// <summary>How a game stands. The words are the ones that an Amstrad gets.</summary>
public static class ChessState
{
    public const string Offer = "offer", Play = "play", Mate = "mate", Stale = "stale", Three = "three", Fifty = "fifty", Bare = "bare",
        Given = "given", Agreed = "agreed", Late = "late", Long = "long";
}

/// <summary>
/// A board and the rules of chess, so that neither of two players has to trust the other's machine. Moves are
/// written by their squares, e2e4, castling as the king's (e1g1), a pawn that becomes something with its letter,
/// e7e8q. The game ends as in LinCPC's own program (sdk/desk/chess.h): mate, stalemate, a position for the third
/// time, fifty moves of each, nothing left to win with; and after 218 moves of both, which is what a CPC keeps.
/// </summary>
public sealed class ChessBoard
{
    public const int Longest = 218;

    readonly char[] _b = "RNBQKBNRPPPPPPPP................................pppppppprnbqkbnr".ToCharArray();       // from a1
    readonly Dictionary<string, int> _seen = [];
    bool _K = true, _Q = true, _k = true, _q = true;            // who may still castle, and where to
    int _ep = -1, _quiet;                                       // the square behind a pawn that went two; moves without a pawn or a taking

    public bool White { get; private set; } = true;             // to move
    public int Plies { get; private set; }

    public ChessBoard() => _seen[Position()] = 1;

    /// <summary>The board after those moves. They are ones that this class has taken before.</summary>
    public static ChessBoard Of(string moves)
    {
        var b = new ChessBoard();
        foreach (string m in moves.Split(' ', StringSplitOptions.RemoveEmptyEntries))
            if (!b.Move(m))
                throw new InvalidOperationException("no such move: " + m);
        return b;
    }

    static bool IsWhite(char p) => p is >= 'A' and <= 'Z';
    bool Mine(char p) => p != '.' && IsWhite(p) == White;

    string Position() => new string(_b) + (White ? 'w' : 'b') + (_K ? 'K' : '-') + (_Q ? 'Q' : '-') + (_k ? 'k' : '-') + (_q ? 'q' : '-') + (CanTakeEp() ? _ep : -1);

    bool CanTakeEp()                                            // (it makes another position only if a pawn stands beside it)
    {
        if (_ep < 0)
            return false;
        int rank = White ? _ep - 8 : _ep + 8, f = _ep & 7;
        char p = White ? 'P' : 'p';
        return f > 0 && _b[rank - 1] == p || f < 7 && _b[rank + 1] == p;
    }

    /// <summary>Makes the move, if the rules allow it.</summary>
    public bool Move(string m)
    {
        if (m.Length is < 4 or > 5 || Square(m[0], m[1]) is not (>= 0 and var from) || Square(m[2], m[3]) is not (>= 0 and var to))
            return false;
        char becomes = m.Length == 5 ? m[4] : '\0';
        if (becomes != '\0' && !"nbrq".Contains(becomes) || !Moves().Any(x => x.From == from && x.To == to))
            return false;
        bool last = (_b[from] | 32) == 'p' && (to < 8 || to >= 56);
        if (last != (becomes != '\0'))
            return false;
        bool counts = (_b[from] | 32) == 'p' || _b[to] != '.';
        Make(from, to, becomes);
        Plies++;
        if (counts)
        {
            _quiet = 0;
            _seen.Clear();
        }
        else
            _quiet++;
        string now = Position();
        _seen[now] = _seen.GetValueOrDefault(now) + 1;
        return true;
    }

    /// <summary>How it stands for the one to move.</summary>
    public string State()
    {
        if (!Moves().Any())
            return Attacked(King(White), !White) ? ChessState.Mate : ChessState.Stale;
        var men = _b.Where(p => p != '.' && (p | 32) != 'k').Select(p => (char)(p | 32)).ToList();
        if (men.Count == 0 || men.Count == 1 && men[0] is ('n' or 'b'))
            return ChessState.Bare;
        return _quiet >= 100 ? ChessState.Fifty : _seen[Position()] > 2 ? ChessState.Three : Plies >= Longest ? ChessState.Long : ChessState.Play;
    }

    static int Square(char f, char r) => f is >= 'a' and <= 'h' && r is >= '1' and <= '8' ? f - 'a' + (r - '1') * 8 : -1;

    int King(bool white) => Array.IndexOf(_b, white ? 'K' : 'k');

    void Make(int from, int to, char becomes)
    {
        char p = _b[from];
        if ((p | 32) == 'p' && to == _ep)
            _b[White ? to - 8 : to + 8] = '.';
        if ((p | 32) == 'k' && Math.Abs(to - from) == 2)
        {
            int rook = to > from ? from + 3 : from - 4;
            _b[(from + to) / 2] = _b[rook];
            _b[rook] = '.';
        }
        _ep = (p | 32) == 'p' && Math.Abs(to - from) == 16 ? (from + to) / 2 : -1;
        _b[to] = becomes == '\0' ? p : White ? char.ToUpperInvariant(becomes) : becomes;
        _b[from] = '.';
        foreach (int s in new[] { from, to })
        {
            _K &= s is not (4 or 7);
            _Q &= s is not (4 or 0);
            _k &= s is not (60 or 63);
            _q &= s is not (60 or 56);
        }
        White = !White;
    }

    static readonly (int F, int R)[] Straight = [(1, 0), (-1, 0), (0, 1), (0, -1)], Across = [(1, 1), (1, -1), (-1, 1), (-1, -1)],
        Jumps = [(1, 2), (2, 1), (-1, 2), (-2, 1), (1, -2), (2, -1), (-1, -2), (-2, -1)];

    static int Step(int s, int f, int r) => (s & 7) + f is >= 0 and < 8 && (s >> 3) + r is >= 0 and < 8 ? s + f + 8 * r : -1;

    bool Attacked(int s, bool byWhite)
    {
        bool Is(int at, char p) => at >= 0 && _b[at] == (byWhite ? p : (char)(p | 32));
        int back = byWhite ? -1 : 1;
        if (Is(Step(s, -1, back), 'P') || Is(Step(s, 1, back), 'P') || Jumps.Any(j => Is(Step(s, j.F, j.R), 'N'))
            || Straight.Concat(Across).Any(d => Is(Step(s, d.F, d.R), 'K')))
            return true;
        bool Along((int F, int R)[] ways, char p)
        {
            foreach (var (f, r) in ways)
                for (int at = Step(s, f, r); at >= 0; at = Step(at, f, r))
                    if (_b[at] != '.')
                    {
                        if (Is(at, p) || Is(at, 'Q'))
                            return true;
                        break;
                    }
            return false;
        }
        return Along(Straight, 'R') || Along(Across, 'B');
    }

    /// <summary>The moves that the rules allow, a pawn's to the last rank once.</summary>
    public IEnumerable<(int From, int To)> Moves()
    {
        foreach (var (from, to) in Steps().ToList())
        {
            char p = _b[from], taken = _b[to], beside = '.';
            int ep = (p | 32) == 'p' && to == _ep ? White ? to - 8 : to + 8 : -1;
            if (ep >= 0)
                (beside, _b[ep]) = (_b[ep], '.');
            (_b[to], _b[from]) = (p, '.');
            bool good = !Attacked(King(White), !White);
            (_b[from], _b[to]) = (p, taken);
            if (ep >= 0)
                _b[ep] = beside;
            if (good)
                yield return (from, to);
        }
    }

    IEnumerable<(int From, int To)> Steps()                     // which may leave the king in check
    {
        for (int s = 0; s < 64; s++)
        {
            char p = _b[s];
            if (!Mine(p))
                continue;
            switch (p | 32)
            {
                case 'p':
                    int on = White ? 1 : -1, one = Step(s, 0, on);
                    if (one >= 0 && _b[one] == '.')
                    {
                        yield return (s, one);
                        if (s >> 3 == (White ? 1 : 6) && _b[Step(one, 0, on)] == '.')
                            yield return (s, Step(one, 0, on));
                    }
                    foreach (int f in new[] { -1, 1 })
                        if (Step(s, f, on) is >= 0 and var t && (_b[t] != '.' ? !Mine(_b[t]) : t == _ep))
                            yield return (s, t);
                    break;
                case 'n':
                    foreach (var (f, r) in Jumps)
                        if (Step(s, f, r) is >= 0 and var t && !Mine(_b[t]))
                            yield return (s, t);
                    break;
                case 'k':
                    foreach (var (f, r) in Straight.Concat(Across))
                        if (Step(s, f, r) is >= 0 and var t && !Mine(_b[t]))
                            yield return (s, t);
                    if ((White ? _K : _k) && _b[s + 1] == '.' && _b[s + 2] == '.' && !Attacked(s, !White) && !Attacked(s + 1, !White))
                        yield return (s, s + 2);
                    if ((White ? _Q : _q) && _b[s - 1] == '.' && _b[s - 2] == '.' && _b[s - 3] == '.' && !Attacked(s, !White) && !Attacked(s - 1, !White))
                        yield return (s, s - 2);
                    break;
                default:
                    foreach (var (f, r) in (p | 32) == 'r' ? Straight : (p | 32) == 'b' ? Across : [.. Straight, .. Across])
                        for (int t = Step(s, f, r); t >= 0; t = Step(t, f, r))
                        {
                            if (Mine(_b[t]))
                                break;
                            yield return (s, t);
                            if (_b[t] != '.')
                                break;
                        }
                    break;
            }
        }
    }
}
