using System.Globalization;
using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Dav;

/// <summary>A line of LinCPC's contacts: name, address, telephone, birthday, note, with TABs between them (sdk/desk/people.h).</summary>
public sealed record Person(string Name, string Mail, string Phone, string Born, string Note)
{
    public static Person? Read(string l)
    {
        if (l.Trim().Length == 0 || l[0] == '#')
            return null;
        var p = l.Split('\t');
        string At(int i) => i < p.Length ? p[i].Trim() : "";
        return new Person(At(0), At(1), At(2), At(3), At(4));
    }

    public override string ToString() => string.Join('\t', Name, Mail, Phone, Born, Note).TrimEnd('\t');

    public static string Short(string s, int most)
    {
        var o = new StringBuilder();
        int n = 0;
        foreach (char c in Letters.Of(s.ReplaceLineEndings(" ").Replace('\t', ' ')).Trim())
        {
            n += c < 128 ? 1 : 2;
            if (n > most)
                break;
            o.Append(c);
        }
        return o.ToString().Trim();
    }
}

/// <summary>A person of a CardDAV server (plan item 257).</summary>
public sealed class Card
{
    readonly Lines _l;
    readonly int _from, _to;

    Card(Lines l, int from, int to) => (_l, _from, _to) = (l, from, to);

    public static Card? Read(string vcf)
    {
        var l = new Lines(vcf);
        int from = l.All.FindIndex(s => s.Equals("BEGIN:VCARD", StringComparison.OrdinalIgnoreCase)), to = l.All.FindIndex(s => s.Equals("END:VCARD", StringComparison.OrdinalIgnoreCase));
        return from < 0 || to < from ? null : new Card(l, from + 1, to);
    }

    string Get(string name)
    {
        int i = _l.Find(_from, _to, name);
        return i < 0 ? "" : Lines.Plain(Lines.Part(_l.All[i]).Value).Trim();
    }

    /// <summary>A list of addresses is a card too in some places: not a person.</summary>
    public bool Group => (Get("KIND") + Get("X-ADDRESSBOOKSERVER-KIND")).Contains("group", StringComparison.OrdinalIgnoreCase);

    public Person Of
    {
        get
        {
            string name = Get("FN");
            if (name.Length == 0)
                name = string.Join(' ', Get("N").Split(';').Reverse().Where(s => s.Length > 0));
            string phone = Get("TEL");
            if (phone.StartsWith("tel:", StringComparison.OrdinalIgnoreCase))
                phone = phone[4..];
            string mail = Get("EMAIL");                     // (as much as Contacts takes of each: sdk/desk/contacts.cpp; half an address is none)
            return new Person(Person.Short(name, 40), mail.Length < 64 ? Person.Short(mail, 63) : "", Person.Short(phone, 24), Birthday(Get("BDAY")), Person.Short(Get("NOTE"), 58));
        }
    }

    static string Birthday(string v)                        // 1980-05-17, 19800517, 1980-05-17T00:00:00Z, --0517, --05-17
    {
        v = v.Split('T')[0];
        string d = string.Concat(v.Where(char.IsAsciiDigit));
        if (v.StartsWith("--") && d.Length == 4)
            return $"{d[..2]}-{d[2..]}";
        if (d.Length != 8 || !DateOnly.TryParseExact(d, "yyyyMMdd", CultureInfo.InvariantCulture, DateTimeStyles.None, out var day))
            return "";
        return day.Year is 1604 or < 1850 ? day.ToString("MM-dd", CultureInfo.InvariantCulture) : day.ToString("yyyy-MM-dd", CultureInfo.InvariantCulture);      // (1604: how Apple says that it does not know)
    }

    static string Names(string name)
    {
        int i = name.LastIndexOf(' ');
        return "N:" + (i < 0 ? Lines.Quoted(name) + ";;;;" : Lines.Quoted(name[(i + 1)..]) + ";" + Lines.Quoted(name[..i]) + ";;;");
    }

    static string? Born(string b) => b.Length == 0 ? null : b.Length == 5 ? "BDAY:--" + b.Replace("-", "") : "BDAY:" + b.Replace("-", "");

    public static string New(Person p, string uid)
    {
        var l = new List<string?> { "BEGIN:VCARD", "VERSION:3.0", "PRODID:-//LinCPC//Bridge//EN", "UID:" + uid, "FN:" + Lines.Quoted(p.Name), Names(p.Name), p.Mail.Length > 0 ? "EMAIL;TYPE=INTERNET:" + p.Mail : null,
            p.Phone.Length > 0 ? "TEL;TYPE=VOICE:" + p.Phone : null, Born(p.Born), p.Note.Length > 0 ? "NOTE:" + Lines.Quoted(p.Note) : null, "REV:" + DateTime.UtcNow.ToString("yyyyMMdd'T'HHmmss'Z'", CultureInfo.InvariantCulture), "END:VCARD" };
        return string.Concat(l.OfType<string>().Select(s => new Lines(s).ToString()));
    }

    /// <summary>The card with what is another in `to` than in `was`: the first address, the first telephone; all else of it stays.</summary>
    public string With(Person was, Person to)
    {
        int end = _to;
        void Put(string name, string a, string b, string line, bool keep)
        {
            if (a == b)
                return;
            int i = _l.Find(_from, end, name);
            if (i >= 0 && keep && b.Length > 0)             // (its TYPE, its group)
                line = _l.All[i][..^Lines.Part(_l.All[i]).Value.Length]
                       + (Lines.Part(_l.All[i]).Value.StartsWith("tel:", StringComparison.OrdinalIgnoreCase) ? "tel:" + string.Concat(b.Where(c => !char.IsWhiteSpace(c))) : b);
            _l.Set(_from, ref end, name, b.Length > 0 ? line : null);
        }
        if (to.Name != was.Name)
        {
            _l.Set(_from, ref end, "FN", "FN:" + Lines.Quoted(to.Name));
            _l.Set(_from, ref end, "N", Names(to.Name));
        }
        Put("EMAIL", was.Mail, to.Mail, "EMAIL;TYPE=INTERNET:" + to.Mail, true);
        Put("TEL", was.Phone, to.Phone, "TEL;TYPE=VOICE:" + to.Phone, true);
        if (to.Born != was.Born)
            _l.Set(_from, ref end, "BDAY", Born(to.Born));
        Put("NOTE", was.Note, to.Note, "NOTE:" + Lines.Quoted(to.Note), false);
        _l.Set(_from, ref end, "REV", "REV:" + DateTime.UtcNow.ToString("yyyyMMdd'T'HHmmss'Z'", CultureInfo.InvariantCulture));
        return _l.ToString();
    }
}
