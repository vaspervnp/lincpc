using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Shell;

/// <summary>
/// A terminal as the programs of a Linux expect it (TERM=xterm), kept here, since a terminal of LinCPC has no more than the cursor's
/// place, erasing and inverse video (plan item 255). What another machine writes goes in (Write), what the Amstrad's screen has to
/// be told to look the same comes out (Frame): the cells that changed since the last time, in the few sequences it knows. So
/// what flew past is never sent, and a program that draws much costs the Amstrad little.
/// </summary>
public sealed class Screen
{
    const ushort Inverse = 0x8000;                          // of a cell; its other bits are a letter of LinCPC's (Letters)
    readonly int _w, _h;
    ushort[] _now, _other;                                  // the cells; those of the screen that programs such as vi borrow
    readonly ushort[] _shown;                               // what the Amstrad has
    int _x, _y, _top, _bottom, _scrolled;
    int _shownX = -1, _shownY = -1;
    bool _wrap, _auto = true, _insert, _reverse, _background, _hidden, _shownHidden, _alternate, _origin, _lines0, _lines1, _second, _all = true, _shownInverse;
    (int X, int Y, bool Reverse, bool Background, bool Lines0, bool Lines1, bool Second, bool Origin) _saved, _savedOther;
    readonly bool[] _tabs;
    readonly Decoder _utf8 = Encoding.UTF8.GetDecoder();
    enum S { Text, Escape, Csi, Osc, OscEscape, Charset0, Charset1, Skip }
    S _state;
    readonly List<int> _p = [];
    bool _some;                                             // (a number has begun)
    char _mark;                                             // ? > ! in front of them, or a blank behind
    char _last = ' ';
    char _high;                                             // the first half of a letter beyond U+FFFF

    /// <summary>What the terminal answers by itself: where the cursor is, what it is.</summary>
    public Action<string> Answer { get; set; } = _ => { };

    /// <summary>The cursor keys are wanted as ESC O A, not ESC [ A.</summary>
    public bool KeysO { get; private set; }

    public Screen(int columns, int rows)
    {
        (_w, _h) = (columns, rows);
        (_now, _other, _shown) = (new ushort[_w * _h], new ushort[_w * _h], new ushort[_w * _h]);
        Array.Fill(_now, ' ');
        Array.Fill(_other, ' ');
        _tabs = new bool[_w];
        Reset();
    }

    void Reset()
    {
        Array.Fill(_now, ' ');
        (_x, _y, _top, _bottom) = (0, 0, 0, _h - 1);
        _wrap = _insert = _reverse = _background = _hidden = _alternate = _origin = _lines0 = _lines1 = _second = KeysO = false;
        _auto = true;
        _saved = _savedOther = default;
        for (int i = 0; i < _w; i++)
            _tabs[i] = i % 8 == 0;
    }

    // ---- what comes -----------------------------------------------------------------------------------------
    public void Write(ReadOnlySpan<byte> bytes)
    {
        Span<char> c = stackalloc char[1024];
        while (bytes.Length > 0)
        {
            int k = Math.Min(bytes.Length, 1000), n = _utf8.GetChars(bytes[..k], c, false);
            bytes = bytes[k..];
            for (int i = 0; i < n; i++)
                One(c[i]);
        }
    }

    void One(char c)
    {
        switch (_state)
        {
            case S.Osc or S.Skip:                           // a title, and the like: to its end
                if (c == 7 || c == 0x9C)
                    _state = S.Text;
                else if (c == 27)
                    _state = S.OscEscape;
                return;
            case S.OscEscape:
                _state = c == '\\' ? S.Text : S.Osc;
                return;
        }
        if (c < 32)
        {
            Control(c);
            return;
        }
        if (c == 127)
            return;
        switch (_state)
        {
            case S.Text: Put(c); break;
            case S.Escape: Escape(c); break;
            case S.Csi: Csi(c); break;
            case S.Charset0: _lines0 = c == '0'; _state = S.Text; break;
            case S.Charset1: _lines1 = c == '0'; _state = S.Text; break;
        }
    }

    void Control(char c)
    {
        switch ((int)c)
        {
            case 8: if (_x > 0) _x--; _wrap = false; break;
            case 9: do _x++; while (_x < _w - 1 && !_tabs[_x]); _x = Math.Min(_x, _w - 1); _wrap = false; break;
            case 10 or 11 or 12: Down(); break;
            case 13: _x = 0; _wrap = false; break;
            case 14: _second = true; break;
            case 15: _second = false; break;
            case 24 or 26: _state = S.Text; break;
            case 27: _state = S.Escape; break;
        }
    }

    /// <summary>A letter in the one place that it has: a cell. Lines and blocks of Unicode are made of ASCII.</summary>
    char Cell(char c)
    {
        if (c < 127)
            return c;
        if (c is >= '\u0386' and <= '\u03CE')
            return Letters.Of(c.ToString()) is { Length: > 0 } g ? g[0] : ' ';
        if (c is >= '\u2500' and <= '\u257F')
            return c is '\u2500' or '\u2501' or '\u2550' or (>= '\u2504' and <= '\u2505') or (>= '\u2508' and <= '\u2509') or (>= '\u254C' and <= '\u254D') or '\u2574' or '\u2576' or '\u2578' or '\u257A' or '\u257C' or '\u257E' ? '-'
                : c is '\u2502' or '\u2503' or '\u2551' or (>= '\u2506' and <= '\u2507') or (>= '\u250A' and <= '\u250B') or (>= '\u254E' and <= '\u254F') or '\u2575' or '\u2577' or '\u2579' or '\u257B' or '\u257D' or '\u257F' ? '|'
                : c == '\u2571' ? '/' : c == '\u2572' ? '\\' : c == '\u2573' ? 'X' : '+';
        if (c is >= '\u2580' and <= '\u259F')
            return c is '\u2591' ? '.' : c is '\u2592' or '\u2593' ? ':' : c == '\u2581' ? '_' : '#';
        if (c is >= '\u2800' and <= '\u28FF')               // (Braille: programs draw curves and wheels with it)
            return c == '\u2800' ? ' ' : (c & 0xFF) < 8 ? '\'' : '.';
        string s = Letters.Of(c.ToString());
        return s.Length > 0 && s[0] is >= ' ' and (< (char)127 or >= '\u0386') ? s[0] : '?';
    }

    static int Wide(int c)                                  // cells that a letter takes elsewhere: a screen would go out of step
        => c < 0x300 ? 1 : c is >= 0x300 and < 0x370 or >= 0x200B and <= 0x200F or >= 0xFE00 and <= 0xFE0F or 0xFEFF ? 0
            : c is >= 0x1100 and < 0x1160 or >= 0x2E80 and < 0xA4D0 or >= 0xAC00 and < 0xD7A4 or >= 0xF900 and < 0xFB00 or >= 0xFE30 and < 0xFE70 or >= 0xFF00 and < 0xFF61 or >= 0x1F300 and < 0x1FB00 or >= 0x20000 ? 2 : 1;

    void Put(char c)
    {
        int code = c, cells;
        if (char.IsHighSurrogate(c))
        {
            _high = c;
            return;
        }
        if (char.IsLowSurrogate(c))
        {
            code = char.IsHighSurrogate(_high) ? char.ConvertToUtf32(_high, c) : 0xFFFD;
            _high = '\0';
        }
        cells = Wide(code);
        if (cells == 0)
            return;
        char to;
        if ((_second ? _lines1 : _lines0) && c is >= '`' and <= '~')
            to = c switch { 'q' or 'o' or 'p' or 'r' or 's' => '-', 'x' => '|', 'a' => ':', '~' => '*', '`' => '*', 'f' => 'o', 'g' => '+', 'y' => '<', 'z' => '>', 'h' or '0' => '#', '{' => 'p', '|' => '=', '}' => 'L', _ => '+' };
        else
            to = code > 0xFFFF ? '*' : Cell(c);
        for (int i = 0; i < cells; i++)
            Put1(i == 0 ? to : ' ');
        _last = c;
    }

    void Put1(char c)
    {
        if (_wrap && _auto)
        {
            _x = 0;
            Down();
        }
        _wrap = false;
        int at = _y * _w + _x;
        if (_insert)
            Array.Copy(_now, at, _now, at + 1, _w - 1 - _x);
        _now[at] = (ushort)(c | (_reverse != _background ? Inverse : 0));
        if (_x < _w - 1)
            _x++;
        else
            _wrap = true;
    }

    void Down()
    {
        _wrap = false;
        if (_y == _bottom)
            Scroll(_top, 1);
        else if (_y < _h - 1)
            _y++;
    }

    ushort Blank => (ushort)(' ' | (_background ? Inverse : 0));

    /// <summary>The lines from top to the region's end go up by n (down, if it is less than 0).</summary>
    void Scroll(int top, int n)
    {
        int lines = _bottom - top + 1, k = Math.Min(Math.Abs(n), lines);
        if (n > 0)
        {
            Array.Copy(_now, (top + k) * _w, _now, top * _w, (lines - k) * _w);
            Array.Fill(_now, Blank, (_bottom + 1 - k) * _w, k * _w);
            if (top == 0 && _bottom == _h - 1)
                _scrolled += k;
        }
        else
        {
            Array.Copy(_now, top * _w, _now, (top + k) * _w, (lines - k) * _w);
            Array.Fill(_now, Blank, top * _w, k * _w);
        }
    }

    void Escape(char c)
    {
        _state = S.Text;
        switch (c)
        {
            case '[': _state = S.Csi; _p.Clear(); _some = false; _mark = '\0'; break;
            case ']': _state = S.Osc; break;
            case 'P' or '^' or '_' or 'X': _state = S.Skip; break;
            case '(': _state = S.Charset0; break;
            case ')': _state = S.Charset1; break;
            case '*' or '+' or '#' or '%' or ' ': _state = S.Charset1; break;       // (and one letter more)
            case '7': Save(ref _saved); break;
            case '8': Restore(_saved); break;
            case 'D': Down(); break;
            case 'E': _x = 0; Down(); break;
            case 'M':
                _wrap = false;
                if (_y == _top)
                    Scroll(_top, -1);
                else if (_y > 0)
                    _y--;
                break;
            case 'H': _tabs[_x] = true; break;
            case 'c': Reset(); break;
        }
    }

    void Save(ref (int, int, bool, bool, bool, bool, bool, bool) to) => to = (_x, _y, _reverse, _background, _lines0, _lines1, _second, _origin);

    void Restore((int, int, bool, bool, bool, bool, bool, bool) from)
    {
        (_x, _y, _reverse, _background, _lines0, _lines1, _second, _origin) = from;
        _wrap = false;
    }

    void Csi(char c)
    {
        if (c is >= '0' and <= '9')
        {
            if (!_some)
                _p.Add(0);
            _some = true;
            _p[^1] = Math.Min(_p[^1] * 10 + c - '0', 99999);
            return;
        }
        if (c is ';' or ':')
        {
            if (!_some)
                _p.Add(0);
            _some = false;
            return;
        }
        if (c is >= '<' and <= '?' or >= ' ' and <= '/')
        {
            _mark = c;
            return;
        }
        _state = S.Text;
        int P(int i, int usual) => i < _p.Count && _p[i] > 0 ? _p[i] : usual;
        int n = P(0, 1), at = _y * _w + _x;
        if (_mark == '?' && c is 'h' or 'l')
        {
            foreach (int p in _p)
                Mode(p, c == 'h');
            return;
        }
        if (_mark == '>' && c == 'c')
            Answer("\x1b[>0;10;0c");
        if (_mark == '!' && c == 'p')
            Reset();
        if (_mark != '\0' && !(_mark == '?' && c is 'J' or 'K'))
            return;
        if (c is not ('m' or 'n' or 'b' or 'h' or 'l' or 'c'))
            _wrap = false;
        switch (c)
        {
            case 'A': _y = Math.Max(_y - n, _y >= _top ? _top : 0); break;
            case 'B' or 'e': _y = Math.Min(_y + n, _y <= _bottom ? _bottom : _h - 1); break;
            case 'C' or 'a': _x = Math.Min(_x + n, _w - 1); break;
            case 'D': _x = Math.Max(_x - n, 0); break;
            case 'E': _x = 0; _y = Math.Min(_y + n, _bottom); break;
            case 'F': _x = 0; _y = Math.Max(_y - n, _top); break;
            case 'G' or '`': _x = Math.Min(n, _w) - 1; break;
            case 'd': To(_x, n - 1); break;
            case 'H' or 'f': To(P(1, 1) - 1, n - 1); break;
            case 'I': for (; n > 0 && _x < _w - 1; n--) Control((char)9); break;
            case 'Z': for (; n > 0 && _x > 0; n--) do _x--; while (_x > 0 && !_tabs[_x]); break;
            case 'J':
                switch (P(0, 0))
                {
                    case 0: Array.Fill(_now, Blank, at, _w * _h - at); break;
                    case 1: Array.Fill(_now, Blank, 0, at + 1); break;
                    default: Array.Fill(_now, Blank); break;
                }
                break;
            case 'K':
                switch (P(0, 0))
                {
                    case 0: Array.Fill(_now, Blank, at, _w - _x); break;
                    case 1: Array.Fill(_now, Blank, at - _x, _x + 1); break;
                    default: Array.Fill(_now, Blank, at - _x, _w); break;
                }
                break;
            case 'L': if (_y >= _top && _y <= _bottom) { Scroll(_y, -n); _x = 0; } break;
            case 'M': if (_y >= _top && _y <= _bottom) { int before = _scrolled; Scroll(_y, n); if (_y != 0) _scrolled = before; _x = 0; } break;
            case '@':
                n = Math.Min(n, _w - _x);
                Array.Copy(_now, at, _now, at + n, _w - _x - n);
                Array.Fill(_now, Blank, at, n);
                break;
            case 'P':
                n = Math.Min(n, _w - _x);
                Array.Copy(_now, at + n, _now, at, _w - _x - n);
                Array.Fill(_now, Blank, at + _w - _x - n, n);
                break;
            case 'X': Array.Fill(_now, Blank, at, Math.Min(n, _w - _x)); break;
            case 'S': Scroll(_top, n); break;
            case 'T': Scroll(_top, -n); break;
            case 'b': for (n = Math.Min(n, _w * _h); n > 0; n--) Put(_last); break;
            case 'g': if (P(0, 0) == 3) Array.Clear(_tabs); else if (P(0, 0) == 0) _tabs[_x] = false; break;
            case 'r':
                int top = n - 1, bottom = Math.Min(P(1, _h), _h) - 1;
                if (top < bottom)
                {
                    (_top, _bottom) = (top, bottom);
                    To(0, 0);
                }
                break;
            case 'h' or 'l': if (_p.Contains(4)) _insert = c == 'h'; break;
            case 's': Save(ref _saved); break;
            case 'u': Restore(_saved); break;
            case 'c': Answer("\x1b[?1;2c"); break;
            case 'n':
                if (P(0, 0) == 6)
                    Answer($"\x1b[{_y + 1 - (_origin ? _top : 0)};{_x + 1}R");
                else if (P(0, 0) == 5)
                    Answer("\x1b[0n");
                break;
            case 'm': Style(); break;
        }
    }

    void To(int x, int y)
    {
        _x = Math.Clamp(x, 0, _w - 1);
        _y = _origin ? Math.Clamp(y + _top, _top, _bottom) : Math.Clamp(y, 0, _h - 1);
    }

    /// <summary>Of the colours one thing is kept: that the ground is light, which the Amstrad shows as inverse video.</summary>
    void Style()
    {
        if (_p.Count == 0)
            _p.Add(0);
        for (int i = 0; i < _p.Count; i++)
        {
            int p = _p[i];
            switch (p)
            {
                case 0: _reverse = _background = false; break;
                case 7: _reverse = true; break;
                case 27: _reverse = false; break;
                case 49 or 40 or 44 or (>= 100 and <= 100): _background = false; break;             // (black and blue: what panels have all over)
                case >= 41 and <= 47 or >= 101 and <= 107: _background = true; break;
                case 38 or 48:
                    int kind = i + 1 < _p.Count ? _p[i + 1] : 0;
                    if (p == 48)
                        _background = kind == 5 ? i + 2 < _p.Count && Light(_p[i + 2]) : kind == 2 && i + 4 < _p.Count && .3 * _p[i + 2] + .59 * _p[i + 3] + .11 * _p[i + 4] > 90;
                    i += kind == 5 ? 2 : kind == 2 ? 4 : 0;
                    break;
            }
        }

        static bool Light(int c)                            // of the 256
            => c < 16 ? c is not (0 or 4 or 8) : c > 231 ? c > 239 : .3 * ((c - 16) / 36) + .59 * ((c - 16) / 6 % 6) + .11 * ((c - 16) % 6) > 1.8;
    }

    void Mode(int p, bool on)
    {
        switch (p)
        {
            case 1: KeysO = on; break;
            case 6: _origin = on; To(0, 0); break;
            case 7: _auto = on; break;
            case 25: _hidden = !on; break;
            case 47 or 1047 or 1049:
                if (on == _alternate)
                    break;
                if (p == 1049 && on)
                    Save(ref _savedOther);
                {
                    (_now, _other) = (_other, _now);
                    _alternate = on;
                    _scrolled = 0;
                    if (on)
                        Array.Fill(_now, (ushort)' ');
                }
                if (p == 1049 && !on)
                    Restore(_savedOther);
                break;
            case 1048: if (on) Save(ref _savedOther); else Restore(_savedOther); break;
        }
    }

    // ---- what goes --------------------------------------------------------------------------------------------
    /// <summary>All of it once more: the Amstrad's screen was written on by somebody else.</summary>
    public void Again() => _all = true;

    /// <summary>What the Amstrad's screen is to be told, nothing if it is as it should be. Its last cell, at the right below, stays as it is:
    /// a letter there would move the screen up.</summary>
    public string Frame()
    {
        var o = new StringBuilder();
        int x = _shownX, y = _shownY;                       // where its cursor is, -1: nobody knows
        bool inverse = _shownInverse;
        void Move(int tx, int ty)
        {
            if (x == tx && y == ty)
                return;
            if (ty == y && tx == 0)
                o.Append('\r');
            else if (tx == 0 && ty == y + 1 && y >= 0)
                o.Append("\r\n");
            else
                o.Append($"\x1b[{ty + 1};{tx + 1}H");
            (x, y) = (tx, ty);
        }
        void Turn(bool on)
        {
            if (inverse != on)
                o.Append(on ? "\x1b[7m" : "\x1b[m");
            inverse = on;
        }

        if (_all)
        {
            o.Append("\x1b[m\x1b[2J\x1b[H");
            Array.Fill(_shown, (ushort)' ');
            (x, y, inverse, _all, _shownHidden) = (0, 0, false, false, !_hidden);
            _scrolled = 0;
        }
        if (_scrolled > 0 && _scrolled < _h && Moves(_scrolled))
        {
            Turn(false);
            Move(0, _h - 1);
            o.Append('\n', _scrolled);
            Array.Copy(_shown, _scrolled * _w, _shown, 0, (_h - _scrolled) * _w);
            Array.Fill(_shown, (ushort)' ', (_h - _scrolled) * _w, _scrolled * _w);
            (x, y) = (0, _h - 1);
        }
        _scrolled = 0;

        for (int r = 0; r < _h; r++)
        {
            int at = r * _w, last = _w - 1, end = r == _h - 1 ? _w - 1 : _w;
            while (last >= 0 && _now[at + last] == ' ')
                last--;                                     // (from last + 1 on it is blank)
            for (int i = 0; i < end; i++)
            {
                if (_now[at + i] == _shown[at + i])
                    continue;
                if (i > last)
                {
                    int differ = 0;
                    for (int k = i; k < _w; k++)
                        if (_shown[at + k] != ' ')
                            differ++;
                    if (differ > 3 || i + differ == _w)
                    {
                        Turn(false);
                        Move(i, r);
                        o.Append("\x1b[K");
                        Array.Fill(_shown, (ushort)' ', at + i, _w - i);
                        break;
                    }
                }
                int from = i;                               // (a few cells that stay cost less than a jump over them)
                if (y == r && x < i && i - x <= 4 && x >= 0 && Enumerable.Range(x, i - x).All(k => (_now[at + k] & Inverse) != 0 == inverse && _now[at + k] < 127))
                    from = x;
                Move(from, r);
                for (int k = from; k <= i; k++)
                {
                    ushort c = _now[at + k];
                    Turn((c & Inverse) != 0);
                    o.Append((char)(c & ~Inverse));
                    _shown[at + k] = c;
                }
                x = i + 1;
                if (x == _w)
                    (x, y) = (0, r + 1);                    // (its cursor goes on by itself)
            }
        }
        if (_hidden != _shownHidden)
            o.Append(_hidden ? "\x1b[?25l" : "\x1b[?25h");
        _shownHidden = _hidden;
        if (!_hidden)
        {
            Turn(false);
            Move(_x, _y);
        }
        (_shownX, _shownY, _shownInverse) = (x, y, inverse);
        return o.ToString();
    }

    /// <summary>Is it worth moving the Amstrad's lines up, or is there hardly one that would be found again?</summary>
    bool Moves(int n)
    {
        int same = 0, still = 0;
        for (int r = 0; r < _h - n; r++)
        {
            var now = _now.AsSpan(r * _w, _w);
            if (now.SequenceEqual(_shown.AsSpan((r + n) * _w, _w)))
                same++;
            if (now.SequenceEqual(_shown.AsSpan(r * _w, _w)))
                still++;
        }
        return same > still;
    }

    /// <summary>The screen as text, for the tests.</summary>
    public string Text(bool shown = false)
    {
        var s = new StringBuilder();
        for (int r = 0; r < _h; r++)
        {
            for (int i = 0; i < _w; i++)
                s.Append((char)((shown ? _shown : _now)[r * _w + i] & ~Inverse));
            s.Append('\n');
        }
        return s.ToString();
    }
}
