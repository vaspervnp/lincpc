using System.Globalization;
using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Dav;

/// <summary>
/// A line of LinCPC's calendar: "2026-12-24 18:30 w 15 Dentist" (sdk/desk/cal.h). Minute 1440: all of the day; Warn -1: it is not
/// told; Rep: - once, d, w, m, y.
/// </summary>
public sealed record Entry(DateOnly Day, int Minute, char Rep, int Warn, string Text)
{
    public const int AllDay = 1440, Nine = 540, Longest = 33;

    public static Entry? Read(string l)
    {
        if (l.Length < 21 || l[0] == '#' || l[10] != ' ' || l[16] != ' ' || l[18] != ' ' || !DateOnly.TryParseExact(l[..10], "yyyy-MM-dd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var day))
            return null;
        int minute = AllDay, at = l.IndexOf(' ', 19);
        if (l[11] != '-' && !(TimeOnly.TryParseExact(l[11..16], "HH:mm", CultureInfo.InvariantCulture, DateTimeStyles.None, out var t) && (minute = t.Hour * 60 + t.Minute) >= 0) || at < 0)
            return null;
        return new Entry(day, minute, "dwmy".Contains(l[17]) ? l[17] : '-', l[19] == '-' ? -1 : int.TryParse(l[19..at], out int w) ? w : -1, l[(at + 1)..].TrimEnd());
    }

    public override string ToString()
        => $"{Day:yyyy-MM-dd} {(Minute == AllDay ? "--:--" : $"{Minute / 60:00}:{Minute % 60:00}")} {Rep} {(Warn < 0 ? "-" : Warn.ToString())} {Text}";

    /// <summary>Text as the line has room for: 33 bytes of the letters that LinCPC has.</summary>
    public static string Short(string s)
    {
        s = Letters.Of(s.ReplaceLineEndings(" ")).Trim();
        var o = new StringBuilder();
        int n = 0;
        foreach (char c in s)
        {
            n += c < 128 ? 1 : 2;
            if (n > Longest)
                break;
            o.Append(c);
        }
        return o.Length > 0 ? o.ToString().TrimEnd() : "(no title)";
    }
}

/// <summary>An event of a CalDAV server, and what LinCPC's calendar says of it (plan item 257).</summary>
public sealed class Event
{
    readonly Lines _l;
    readonly int _from, _to;                                // between the BEGIN and the END of the first VEVENT that is no exception
    readonly bool _changed;                                 // single days of it are otherwise
    static readonly TimeZoneInfo Here = TimeZoneInfo.Local;

    Event(Lines l, int from, int to, bool changed) => (_l, _from, _to, _changed) = (l, from, to, changed);

    public static Event? Read(string ics)
    {
        var l = new Lines(ics);
        int from = -1, to = -1;
        bool changed = false;
        for (int i = 0; i < l.All.Count; i++)
        {
            if (!l.All[i].Equals("BEGIN:VEVENT", StringComparison.OrdinalIgnoreCase))
                continue;
            int end = l.All.FindIndex(i, s => s.Equals("END:VEVENT", StringComparison.OrdinalIgnoreCase));
            if (end < 0)
                break;
            if (l.Find(i + 1, end, "RECURRENCE-ID") >= 0)
                changed = true;
            else if (from < 0)
                (from, to) = (i + 1, end);
            i = end;
        }
        return from < 0 ? null : new Event(l, from, to, changed);
    }

    (string Params, string Value)? Get(string name)
    {
        int i = _l.Find(_from, _to, name);
        if (i < 0)
            return null;
        var (_, p, v) = Lines.Part(_l.All[i]);
        return (p, v);
    }

    public string Uid => Get("UID")?.Value ?? "";

    public string Title => Lines.Plain(Get("SUMMARY")?.Value ?? "");

    public bool Gone => (Get("STATUS")?.Value ?? "").Equals("CANCELLED", StringComparison.OrdinalIgnoreCase);

    static TimeZoneInfo? Zone(string? id)
    {
        if (id == null)
            return null;
        try
        {
            return TimeZoneInfo.FindSystemTimeZoneById(id);
        }
        catch (Exception e) when (e is TimeZoneNotFoundException or InvalidTimeZoneException)
        {
            return null;
        }
    }

    /// <summary>A DATE or a DATE-TIME as it is on the clock here; All: a day without a time.</summary>
    static (DateTime At, bool All)? When(string ps, string v)
    {
        v = v.Trim();
        if (v.Length == 8 && DateTime.TryParseExact(v, "yyyyMMdd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var d))
            return (d, true);
        bool utc = v.EndsWith('Z');
        if (!DateTime.TryParseExact(v.TrimEnd('Z'), "yyyyMMdd'T'HHmmss", CultureInfo.InvariantCulture, DateTimeStyles.None, out d))
            return null;
        if (utc)
            d = TimeZoneInfo.ConvertTimeFromUtc(d, Here);
        else if (Zone(Lines.Param(ps, "TZID")) is { } z && !z.HasSameRules(Here) && !z.IsInvalidTime(d))
            d = TimeZoneInfo.ConvertTime(d, z, Here);
        return (d, false);
    }

    /// <summary>"-P1DT2H30M" in minutes; null: it is none.</summary>
    static int? Span(string v)
    {
        int i = 0, sign = 1, n = 0, sum = 0;
        v = v.Trim().ToUpperInvariant();
        if (v.Length > 0 && v[0] is '-' or '+')
            sign = v[i++] == '-' ? -1 : 1;
        if (i >= v.Length || v[i++] != 'P')
            return null;
        for (; i < v.Length; i++)
            switch (v[i])
            {
                case >= '0' and <= '9': n = Math.Min(n * 10 + v[i] - '0', 100000); break;
                case 'W': sum += n * 10080; n = 0; break;
                case 'D': sum += n * 1440; n = 0; break;
                case 'H': sum += n * 60; n = 0; break;
                case 'M': sum += n; n = 0; break;
                case 'S': n = 0; break;
                case 'T': break;
                default: return null;
            }
        return sign * sum;
    }

    /// <summary>Minutes before it that it is told of, by its first alarm; -1: none.</summary>
    int Warn(bool all)
    {
        for (int i = _from; i < _to; i++)
            if (_l.All[i].Equals("BEGIN:VALARM", StringComparison.OrdinalIgnoreCase))
                for (; i < _to && !_l.All[i].Equals("END:VALARM", StringComparison.OrdinalIgnoreCase); i++)
                {
                    var (n, p, v) = Lines.Part(_l.All[i]);
                    if (n == "TRIGGER" && !"END".Equals(Lines.Param(p, "RELATED"), StringComparison.OrdinalIgnoreCase) && Span(v) is { } at)
                        return Math.Clamp(all ? Entry.Nine - at : -at, 0, 9999);      // (one of a whole day is told at nine, here)
                }
        return -1;
    }

    // ---- what LinCPC's calendar has of it
    /// <summary>One line that it can change, or several that say when it is, which it cannot (Fixed): what comes again in a way that the
    /// calendar there does not know, its days from `first` to `last`, ten at most.</summary>
    public (List<Entry> Of, bool Fixed) Entries(DateOnly first, DateOnly last)
    {
        if (Gone || Get("DTSTART") is not { } s || When(s.Params, s.Value) is not { } start)
            return ([], true);
        var day = DateOnly.FromDateTime(start.At);
        int minute = start.All ? Entry.AllDay : start.At.Hour * 60 + start.At.Minute, warn = Warn(start.All);
        string text = Entry.Short(Title);
        if (day.Year is < 1980 or > 2068)
            return ([], true);
        var rule = Get("RRULE")?.Value;
        if (rule == null)
            return (day < first || day > last ? [] : [new Entry(day, minute, '-', warn, text)], false);
        var r = new Rule(rule, day, DaysOut());
        if (!_changed && r.Plain is { } rep)
            return ([new Entry(day, minute, rep, warn, text)], false);
        return ([.. r.Days(first, last).Take(10).Select(d => new Entry(d, minute, '-', warn, text))], true);
    }

    HashSet<DateOnly> DaysOut()
    {
        var o = new HashSet<DateOnly>();
        for (int i = _from; i < _to; i++)
            if (Lines.Part(_l.All[i]) is ("EXDATE", var p, var v))
                foreach (string d in v.Split(','))
                    if (When(p, d) is { } w)
                        o.Add(DateOnly.FromDateTime(w.At));
        return o;
    }

    // ---- what LinCPC has changed
    static string Stamp(DateTime d) => d.ToString("yyyyMMdd'T'HHmmss", CultureInfo.InvariantCulture);

    static string Now => Stamp(DateTime.UtcNow) + "Z";

    static string Start(Entry e, string name, int more = 0)
    {
        if (e.Minute == Entry.AllDay)
            return $"{name};VALUE=DATE:{e.Day.AddDays(more):yyyyMMdd}";
        var at = e.Day.ToDateTime(TimeOnly.MinValue).AddMinutes(e.Minute + more);
        // (what comes again goes by the clock of whoever looks: a zone would want its table beside it)
        return e.Rep != '-' || Here.IsInvalidTime(at) ? $"{name}:{Stamp(at)}" : $"{name}:{Stamp(TimeZoneInfo.ConvertTimeToUtc(at, Here))}Z";
    }

    static string? Again(char rep) => rep switch { 'd' => "RRULE:FREQ=DAILY", 'w' => "RRULE:FREQ=WEEKLY", 'm' => "RRULE:FREQ=MONTHLY", 'y' => "RRULE:FREQ=YEARLY", _ => null };

    static IEnumerable<string> Alarm(Entry e)
    {
        if (e.Warn < 0)
            return [];
        int before = e.Minute == Entry.AllDay ? e.Warn - Entry.Nine : e.Warn;
        return ["BEGIN:VALARM", "ACTION:DISPLAY", "DESCRIPTION:" + Lines.Quoted(e.Text), $"TRIGGER:{(before > 0 ? "-" : "")}PT{Math.Abs(before)}M", "END:VALARM"];
    }

    public static string New(Entry e, string uid)
    {
        var l = new List<string> { "BEGIN:VCALENDAR", "VERSION:2.0", "PRODID:-//LinCPC//Bridge//EN", "BEGIN:VEVENT", "UID:" + uid, "DTSTAMP:" + Now, Start(e, "DTSTART"), Start(e, "DTEND", e.Minute == Entry.AllDay ? 1 : 60), "SUMMARY:" + Lines.Quoted(e.Text) };
        if (Again(e.Rep) is { } r)
            l.Add(r);
        l.AddRange(Alarm(e));
        l.AddRange(["END:VEVENT", "END:VCALENDAR"]);
        return string.Concat(l.Select(s => new Lines(s).ToString()));
    }

    /// <summary>The event with what is another in `to` than in `was`; all else of it stays.</summary>
    public string With(Entry was, Entry to)
    {
        int end = _to;
        if (to.Text != was.Text)
            _l.Set(_from, ref end, "SUMMARY", "SUMMARY:" + Lines.Quoted(to.Text));
        if (to.Day != was.Day || to.Minute != was.Minute || to.Rep != was.Rep)
        {
            int long_ = to.Minute == Entry.AllDay ? 1 : 60;
            if (Get("DTSTART") is { } s && When(s.Params, s.Value) is { } a && a.All == (to.Minute == Entry.AllDay))
            {
                if (Get("DTEND") is { } f && When(f.Params, f.Value) is { } b)
                    long_ = Math.Max(a.All ? 1 : 0, (int)(a.All ? (b.At - a.At).TotalDays : (b.At - a.At).TotalMinutes));
                else if (Get("DURATION") is { } d && Span(d.Value) is { } n)
                    long_ = a.All ? Math.Max(1, n / 1440) : Math.Max(0, n);
            }
            _l.Set(_from, ref end, "DTSTART", Start(to, "DTSTART"));
            _l.Set(_from, ref end, "DURATION", null);
            _l.Set(_from, ref end, "DTEND", Start(to, "DTEND", long_));
        }
        if (to.Rep != was.Rep)
            _l.Set(_from, ref end, "RRULE", Again(to.Rep));
        if (to.Warn != was.Warn)
        {
            for (int i = _from; i < end; i++)
                if (_l.All[i].Equals("BEGIN:VALARM", StringComparison.OrdinalIgnoreCase))
                {
                    int n = _l.All.FindIndex(i, s => s.Equals("END:VALARM", StringComparison.OrdinalIgnoreCase)) - i + 1;
                    _l.All.RemoveRange(i, n);
                    end -= n;
                    i--;
                }
            _l.All.InsertRange(end, Alarm(to));
            end += Alarm(to).Count();
        }
        _l.Set(_from, ref end, "DTSTAMP", "DTSTAMP:" + Now);
        _l.Set(_from, ref end, "LAST-MODIFIED", "LAST-MODIFIED:" + Now);
        int q = _l.Find(_from, end, "SEQUENCE");
        if (q >= 0 && int.TryParse(Lines.Part(_l.All[q]).Value, out int seq))
            _l.All[q] = "SEQUENCE:" + (seq + 1);
        return _l.ToString();
    }
}

/// <summary>When something comes again (RRULE): as LinCPC's calendar knows it, or its days one by one.</summary>
public sealed class Rule
{
    readonly Dictionary<string, string> _r = [];
    readonly DateOnly _start;
    readonly HashSet<DateOnly> _out;
    readonly int _every, _count;
    readonly DateOnly? _until;
    readonly List<(int Nth, DayOfWeek Day)> _days = [];
    readonly List<int> _dates, _months, _pos;

    public Rule(string rule, DateOnly start, HashSet<DateOnly> without)
    {
        (_start, _out) = (start, without);
        foreach (string p in rule.ToUpperInvariant().Split(';'))
            if (p.IndexOf('=') is > 0 and var i)
                _r[p[..i]] = p[(i + 1)..].Trim();
        _every = Math.Max(1, _r.TryGetValue("INTERVAL", out var v) && int.TryParse(v, out int n) ? n : 1);
        _count = _r.TryGetValue("COUNT", out v) && int.TryParse(v, out n) ? n : 0;
        if (_r.TryGetValue("UNTIL", out v) && v.Length >= 8 && DateOnly.TryParseExact(v[..8], "yyyyMMdd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var u))
            _until = u;
        string[] names = ["SU", "MO", "TU", "WE", "TH", "FR", "SA"];
        foreach (string d in _r.GetValueOrDefault("BYDAY", "").Split(',', StringSplitOptions.RemoveEmptyEntries))
            if (d.Length >= 2 && Array.IndexOf(names, d[^2..]) is >= 0 and var k)
                _days.Add((int.TryParse(d[..^2], out n) ? n : 0, (DayOfWeek)k));
        List<int> Numbers(string name) => [.. _r.GetValueOrDefault(name, "").Split(',').Select(s => int.TryParse(s, out int x) ? x : 0).Where(x => x != 0)];
        (_dates, _months, _pos) = (Numbers("BYMONTHDAY"), Numbers("BYMONTH"), Numbers("BYSETPOS"));
    }

    string Freq => _r.GetValueOrDefault("FREQ", "");

    /// <summary>d, w, m, y: LinCPC's calendar says the same; null: it has no word for it.</summary>
    public char? Plain => _every > 1 || _count > 0 || _until != null || _out.Count > 0 || _pos.Count > 0 ? null : Freq switch
    {
        "DAILY" when _days.Count == 0 && _dates.Count == 0 && _months.Count == 0 => 'd',
        "WEEKLY" when (_days.Count == 0 || _days.Count == 1 && _days[0].Day == _start.DayOfWeek) && _months.Count == 0 => 'w',
        "MONTHLY" when _days.Count == 0 && (_dates.Count == 0 || _dates.Count == 1 && _dates[0] == _start.Day) && _months.Count == 0 => 'm',
        "YEARLY" when _days.Count == 0 && (_dates.Count == 0 || _dates.Count == 1 && _dates[0] == _start.Day) && (_months.Count == 0 || _months.Count == 1 && _months[0] == _start.Month) => 'y',
        _ => null
    };

    static DateOnly Monday(DateOnly d) => d.AddDays(-(((int)d.DayOfWeek + 6) % 7));

    bool On(DateOnly d)
    {
        int last = DateTime.DaysInMonth(d.Year, d.Month);
        if (_months.Count > 0 && !_months.Contains(d.Month))
            return false;
        bool date = _dates.Count == 0 || _dates.Contains(d.Day) || _dates.Contains(d.Day - last - 1);
        bool InMonth() => _days.Count == 0 || _days.Any(x => x.Day == d.DayOfWeek && (x.Nth == 0 || x.Nth == (d.Day - 1) / 7 + 1 || x.Nth == -((last - d.Day) / 7 + 1)));
        switch (Freq)
        {
            case "DAILY":
                return (d.DayNumber - _start.DayNumber) % _every == 0 && date && (_days.Count == 0 || _days.Any(x => x.Day == d.DayOfWeek));
            case "WEEKLY":
                return (Monday(d).DayNumber - Monday(_start).DayNumber) / 7 % _every == 0 && (_days.Count == 0 ? d.DayOfWeek == _start.DayOfWeek : _days.Any(x => x.Day == d.DayOfWeek));
            case "MONTHLY":
                return ((d.Year - _start.Year) * 12 + d.Month - _start.Month) % _every == 0 && date && InMonth() && (_dates.Count > 0 || _days.Count > 0 || d.Day == _start.Day);
            case "YEARLY":
                return (d.Year - _start.Year) % _every == 0 && (_months.Count > 0 || d.Month == _start.Month) && date && InMonth() && (_dates.Count > 0 || _days.Count > 0 || d.Day == _start.Day);
            default:
                return d == _start;
        }
    }

    public IEnumerable<DateOnly> Days(DateOnly first, DateOnly last)
    {
        int n = 0;
        var end = _until is { } u && u < last ? u : last;
        foreach (var d in Candidates(end))
        {
            if (_count > 0 && ++n > _count)
                yield break;
            if (d >= first && !_out.Contains(d))
                yield return d;
        }
    }

    IEnumerable<DateOnly> Candidates(DateOnly end)
    {
        if (_pos.Count == 0)
        {
            for (var d = _start; d <= end; d = d.AddDays(1))
                if (On(d))
                    yield return d;
            yield break;
        }
        for (var m = new DateOnly(_start.Year, _start.Month, 1); m <= end; m = m.AddMonths(1))      // (the last Friday, the first working day: of a month)
        {
            var all = Enumerable.Range(0, DateTime.DaysInMonth(m.Year, m.Month)).Select(m.AddDays).Where(On).ToList();
            foreach (var d in _pos.Select(p => p > 0 ? p - 1 : all.Count + p).Where(i => i >= 0 && i < all.Count).Order().Select(i => all[i]).Distinct())
                if (d >= _start && d <= end)
                    yield return d;
        }
    }
}
