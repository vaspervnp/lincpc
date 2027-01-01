using System.Collections.Concurrent;
using System.Security.Cryptography;
using System.Text;
using System.Text.Json;
using Microsoft.Extensions.Options;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Dav;

/// <summary>What was done, for the person at the Amstrad; New: the file it has from now on.</summary>
public sealed record Done(string New, string Number, int Here, int There, int Gone, string Note);

/// <summary>
/// The calendar and the contacts of LinCPC and those of a server made the same (plan item 257). The Amstrad sends its file and gets
/// the one that it has from then on, with a number that it says the next time. How things stood then is kept here: so a line that
/// is missing was deleted, and one that is new was written. Of each user of each Amstrad the last eight such states are kept: one
/// that was switched off before it had saved comes back with an older file and that one's number, and nothing is taken for deleted.
/// When both sides have changed the same thing the server's is taken.
/// </summary>
public sealed class Sync(Settings o, Folders folders, IOptions<FetchOptions> fetch, ILogger<Sync> log)
{
    const int MostEntries = 110, MostPeople = 150, MostLetters = 5000;       // (Calendar holds 120, Contacts 160 and 5,400 letters)

    /// <summary>A thing of the server and the line, or the lines, that the Amstrad has of it. Fixed: it cannot change them.</summary>
    sealed record Known(string At, string Etag, List<string> Lines, bool Fixed);

    /// <summary>How things stood when a file was given out, by that file's number.</summary>
    sealed record State(string Number, List<Known> All);

    const int States = 8;
    readonly SemaphoreSlim _one = new(1);
    readonly ConcurrentDictionary<bool, Uri> _where = new();

    string Keep(bool calendar, string id) => Path.Combine(folders.Keep, $"dav-{(calendar ? "calendar" : "contacts")}-{Convert.ToHexStringLower(SHA256.HashData(Encoding.UTF8.GetBytes(id + "|" + (calendar ? o.Calendar + o.CalendarName : o.Contacts))))[..20]}.json");

    static List<State> Read(string file)
    {
        try
        {
            return File.Exists(file) ? JsonSerializer.Deserialize<List<State>>(File.ReadAllText(file)) ?? [] : [];
        }
        catch (JsonException)
        {
            return [];
        }
    }

    static void Write(string file, List<State> all)
    {
        Directory.CreateDirectory(Path.GetDirectoryName(file)!);
        string part = file + ".new";
        File.WriteAllText(part, JsonSerializer.Serialize(all));
        if (!OperatingSystem.IsWindows())
            File.SetUnixFileMode(part, UnixFileMode.UserRead | UnixFileMode.UserWrite);
        File.Move(part, file, true);
    }

    static string? Same(string l, bool calendar) => calendar ? Entry.Read(l)?.ToString() : Person.Read(l)?.ToString();

    static (List<string> Lines, bool Fixed) Of(Item i, bool calendar)
    {
        var today = DateOnly.FromDateTime(DateTime.Now);
        if (calendar)
        {
            var (e, f) = Event.Read(i.Data)?.Entries(today.AddDays(-31), today.AddDays(400)) ?? ([], true);
            return ([.. e.Select(x => x.ToString())], f);
        }
        return Card.Read(i.Data) is { Group: false } c && c.Of is { Name.Length: > 0 } p ? ([p.ToString()], false) : ([], true);
    }

    /// <summary>How much a line that is new looks like one that is missing: changed then, not deleted and written. 0: not at all.</summary>
    static int Like(string a, string b, bool calendar)
    {
        if (calendar)
        {
            if (Entry.Read(a) is not { } x || Entry.Read(b) is not { } y)
                return 0;
            return x.Text == y.Text ? 3 + (x.Day == y.Day ? 1 : 0) : x.Day == y.Day && x.Minute == y.Minute ? 2 : x.Day == y.Day && Word(x.Text, y.Text) ? 1 : 0;
        }
        if (Person.Read(a) is not { } p || Person.Read(b) is not { } q)
            return 0;
        return p.Name == q.Name ? 3 : p.Mail.Length > 0 && p.Mail == q.Mail ? 2 : p.Phone.Length > 0 && p.Phone == q.Phone || Word(p.Name, q.Name) ? 1 : 0;
    }

    static bool Word(string a, string b)                    // they have a word in common
        => a.ToLowerInvariant().Split(' ').Where(w => w.Length > 2).Intersect(b.ToLowerInvariant().Split(' ')).Any();

    /// <summary>file: what the Amstrad has; id: whose it is, a number that it made up once; last: the number of the file that it was given
    /// the last time; sure: many missing ones are to be deleted.</summary>
    public async Task<Done> Go(bool calendar, string id, string last, string file, bool sure, CancellationToken stop)
    {
        string where = calendar ? o.Calendar : o.Contacts;
        if (where.Length == 0)
            throw new DavFault(calendar ? "The bridge has no calendar (--calendar)" : "The bridge has no contacts (--contacts)");
        await _one.WaitAsync(stop);
        try
        {
            using var dav = new DavClient(o.DavUser, o.DavPassword(), fetch.Value.Agent);
            if (!_where.TryGetValue(calendar, out var at))
                _where[calendar] = at = await dav.Collection(new Uri(where), calendar, calendar ? o.CalendarName : "", stop);
            var all = await dav.Read(at, calendar, stop);
            string keep = Keep(calendar, id);
            var states = Read(keep);
            var known0 = states.Find(s => s.Number == last);
            var before = known0?.All;
            var remarks = new List<string>();
            var ours = new List<string>();
            foreach (string l in file.Split('\n').Select(l => l.TrimEnd('\r')))
                if (l.StartsWith('#'))
                    remarks.Add(l);
                else if (Same(l, calendar) is { } s)
                    ours.Add(s);

            // ---- what has happened here since the last time
            var left = new List<string>(ours);
            var gone = new List<(Known K, string Line)>();
            var now = new Dictionary<string, Known>();
            var there = all.ToDictionary(i => i.At.AbsoluteUri);
            foreach (var k in before ?? [])
                foreach (string l in k.Lines)
                    if (!left.Remove(l) && !k.Fixed)
                        gone.Add((k, l));
            var changed = new List<(Known K, string Was, string To)>();
            foreach (int want in new[] { 4, 3, 2, 1 })
                foreach (var g in gone.ToList())
                    if (left.Find(l => Like(g.Line, l, calendar) == want) is { } to)
                    {
                        changed.Add((g.K, g.Line, to));
                        left.Remove(to);
                        gone.Remove(g);
                    }
            int had = before?.Where(k => !k.Fixed).Sum(k => k.Lines.Count) ?? 0, missing = gone.Count(g => there.ContainsKey(g.K.At));
            if (!sure && (missing > 5 && missing * 2 > had || missing > 2 && missing == had))       // (a file that got lost, or another disc)
                throw new DavFault($"{missing} of {had} are missing here: if they are to be deleted at the server too, davsync -d");

            int sent = 0, lost = 0, unsure = 0;
            var away = new HashSet<string>();
            foreach (var (k, _) in gone)                    // deleted here
                if (there.TryGetValue(k.At, out var i))
                {
                    if (i.Etag == k.Etag && await dav.Delete(i.At, i.Etag, stop))
                    {
                        there.Remove(k.At);
                        lost++;
                    }
                    else
                        unsure++;                           // (it has changed there: it stays, and comes back)
                }
            foreach (var (k, was, to) in changed)
            {
                if (!there.TryGetValue(k.At, out var i))
                {
                    left.Add(to);                           // (deleted there, and changed here: a new one)
                    continue;
                }
                if (Of(i, calendar).Lines.Contains(to))
                    continue;                               // (done the last time, and its answer was lost)
                if (i.Etag != k.Etag)
                {
                    unsure++;
                    continue;
                }
                string data = calendar ? Event.Read(i.Data)!.With(Entry.Read(was)!, Entry.Read(to)!) : Card.Read(i.Data)!.With(Person.Read(was)!, Person.Read(to)!);
                if (await dav.Put(i.At, i.Etag, data, calendar, stop))
                    sent++;
                else
                    unsure++;
                away.Add(k.At);
            }
            var known = there.Values.SelectMany(i => Of(i, calendar).Lines).ToList();
            foreach (string l in left)                      // written here, unless the server has the same already
            {
                if (known.Remove(l))
                    continue;
                string uid = Guid.NewGuid().ToString();
                string data = calendar ? Event.New(Entry.Read(l)!, uid) : Card.New(Person.Read(l)!, uid);
                if (await dav.Put(new Uri(at.AbsoluteUri.TrimEnd('/') + "/" + uid + (calendar ? ".ics" : ".vcf")), null, data, calendar, stop))
                    sent++;
            }

            // ---- and how it is at the server now: read again if something of it was written (its marks are others then)
            if (sent + lost > 0)
                all = await dav.Read(at, calendar, stop);
            var mine = (before ?? []).SelectMany(k => k.Lines).Concat(ours).ToHashSet();
            var things = all.Select(i => (I: i, L: Of(i, calendar))).Where(x => x.L.Lines.Count > 0).ToList();
            var today = DateOnly.FromDateTime(DateTime.Now);
            // (what the Amstrad has stays, if there is not room for all; then the nearest days, or by the name)
            var order = things.OrderByDescending(x => x.L.Lines.Any(mine.Contains)).ThenBy(x => calendar ? Far(Entry.Read(x.L.Lines[0])!) : 0).ThenBy(x => x.L.Lines[0], StringComparer.CurrentCultureIgnoreCase);
            var lines = new List<string>();
            var state = new List<Known>();
            int letters = remarks.Sum(r => Encoding.UTF8.GetByteCount(r) + 1), out_ = 0;
            foreach (var (i, l) in order)
            {
                int n = l.Lines.Sum(s => Encoding.UTF8.GetByteCount(s) + 1);
                if (lines.Count + l.Lines.Count > (calendar ? MostEntries : MostPeople) || !calendar && letters + n > MostLetters)
                {
                    out_ += l.Lines.Count;
                    continue;
                }
                letters += n;
                lines.AddRange(l.Lines);
                state.Add(new Known(i.At.AbsoluteUri, i.Etag, l.Lines, l.Fixed));
            }
            int come = lines.Count;
            foreach (string l in ours)
                if (lines.Contains(l))
                    come--;
            lines.Sort(calendar ? StringComparer.Ordinal : StringComparer.CurrentCultureIgnoreCase);
            string number = RandomNumberGenerator.GetHexString(12, true);
            states.RemoveAll(s => s == known0);
            states.Insert(0, new State(number, state));
            if (known0 != null)                             // (it is the one that the Amstrad has, until it has written the new one)
                states.Insert(1, known0);
            Write(keep, states[..Math.Min(states.Count, States)]);
            log.LogInformation("{What}: {Here} to an Amstrad, {There} from it, {Gone} deleted", calendar ? "Calendar" : "Contacts", Math.Max(0, come), sent, lost);
            string note = (unsure > 0 ? $"{unsure} changed on both sides: the server's were taken. " : "") + (out_ > 0 ? $"{out_} more there have no room here." : "");
            return new Done(string.Concat(remarks.Concat(lines).Select(l => l + "\n")), number, Math.Max(0, come), sent, lost, note.Trim());

            int Far(Entry e) => e.Rep != '-' ? -1 : e.Day >= today ? e.Day.DayNumber - today.DayNumber : 1000 + today.DayNumber - e.Day.DayNumber;
        }
        finally
        {
            _one.Release();
        }
    }
}
