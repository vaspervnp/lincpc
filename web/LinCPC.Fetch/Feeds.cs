using System.Collections.Concurrent;
using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;
using System.Xml;
using System.Xml.Linq;
using AngleSharp.Dom;
using AngleSharp.Html.Parser;
using Microsoft.Extensions.Options;

namespace LinCPC.Fetch;

/// <summary>One thing that a feed tells: Key names it in an address, Text is its paragraphs, a line each.</summary>
public sealed record Item(string Key, string Title, DateTimeOffset? When, string Link, string Text);

public sealed record Feed(string Title, IReadOnlyList<Item> Items, DateTimeOffset Read);

/// <summary>
/// News: feeds (RSS 0.9 to 2.0, Atom) in the letters that the desktop of an Amstrad has. They are fetched as pages are
/// (PageFetch: nothing but the whole internet's addresses), at most once in News:Minutes for all who read them. One that
/// does not answer is given as it was the last time.
/// </summary>
public sealed partial class Feeds(IOptions<NewsOptions> options, PageFetch fetch)
{
    const int Most = 40, Kept = 200, TextMost = 6000;

    sealed class Slot
    {
        public readonly SemaphoreSlim One = new(1);
        public Feed? Feed;
        public DateTimeOffset Used = DateTimeOffset.UtcNow, Tried;
        public string Why = "";
    }

    readonly ConcurrentDictionary<string, Slot> _slots = [];

    /// <summary>Those that are chosen for everybody: "Name https://...", a name and its address.</summary>
    public IReadOnlyList<(string Name, Uri At)> Chosen { get; } =
    [
        .. options.Value.Feeds.Select(f => f.Trim()).Where(f => f.Contains(' '))
            .Select(f => (Letters.Of(f[..f.LastIndexOf(' ')].Trim()), f[(f.LastIndexOf(' ') + 1)..]))
            .Where(f => Uri.TryCreate(f.Item2, UriKind.Absolute, out _)).Select(f => (f.Item1, new Uri(f.Item2)))
    ];

    /// <summary>A number for the address, and the address for the number, as long as the feed is kept here.</summary>
    public static string Number(Uri at) => Crc32.Of(Encoding.UTF8.GetBytes(at.AbsoluteUri)).ToString("x8");

    public Uri? Of(string number) => _slots.Keys.Select(k => new Uri(k)).FirstOrDefault(u => Number(u) == number);

    public async Task<Feed> Get(Uri at, CancellationToken stop)
    {
        if (_slots.Count > Kept)
            foreach (var (k, s) in _slots.OrderBy(p => p.Value.Used).Take(Kept / 4))
                _slots.TryRemove(k, out _);
        var slot = _slots.GetOrAdd(at.AbsoluteUri, _ => new Slot());
        await slot.One.WaitAsync(stop);
        try
        {
            var now = slot.Used = DateTimeOffset.UtcNow;
            if (slot.Feed != null && now - slot.Feed.Read < TimeSpan.FromMinutes(options.Value.Minutes))
                return slot.Feed;
            if (now - slot.Tried < TimeSpan.FromSeconds(30))        // (it failed a moment ago)
                return slot.Feed ?? throw new PageFault(slot.Why);
            slot.Tried = now;
            try
            {
                var f = await fetch.Get(at, false, stop);
                if (f.Status < 400 && f.Type.Contains("html", StringComparison.OrdinalIgnoreCase) && Named(f) is { } there)
                    f = await fetch.Get(there, false, stop);
                slot.Feed = f.Status < 400 ? Read(f.Body, f.At) : throw new PageFault($"The server says {f.Status}.");
                slot.Tried = default;
                return slot.Feed;
            }
            catch (PageFault e)
            {
                slot.Why = e.Message;
                if (slot.Feed == null)
                    throw;
                return slot.Feed;
            }
            catch (OperationCanceledException)
            {
                slot.Tried = default;
                throw;
            }
        }
        finally
        {
            slot.One.Release();
        }
    }

    /// <summary>
    /// The feed for an Amstrad (docs/NEWS.md), and the status to send it with. key null: "TITLE", then "KEY TAB MINUTES TAB TITLE" for
    /// each thing, number in front of its key, -1 minutes when it does not say when; else that thing.
    /// </summary>
    public async Task<(string Text, int Status)> Told(Uri at, string? key, CancellationToken stop, string number = "")
    {
        Feed f;
        try
        {
            f = await Get(at, stop);
        }
        catch (PageFault e)
        {
            return (e.Message, 502);
        }
        static long Ago(Item i) => i.When is { } w ? Math.Max(0, (long)(DateTimeOffset.UtcNow - w).TotalMinutes) : -1;
        if (key == null)
            return (f.Title + "\n" + string.Concat(f.Items.Select(i => $"{number}{i.Key}\t{Ago(i)}\t{i.Title}\n")) + "end", 200);
        return f.Items.FirstOrDefault(i => i.Key == key) is { } it ? ($"{it.Title}\n{Ago(it)}\t{it.Link}\n{it.Text}", 200) : ("It is not in the feed any more", 404);
    }

    /// <summary>The feed that a page names as its own.</summary>
    static Uri? Named(Fetched f)
    {
        var doc = new HtmlParser().ParseDocument(new MemoryStream(f.Body));
        string? to = doc.QuerySelectorAll("link[rel~=alternate][href]").FirstOrDefault(e => e.GetAttribute("type") is "application/rss+xml" or "application/atom+xml")?.GetAttribute("href");
        return to != null && Uri.TryCreate(f.At, to, out var u) ? u : throw new PageFault("It is a page, and names no feed.");
    }

    // ---- reading one
    static Feed Read(byte[] body, Uri at)
    {
        XElement root;
        try
        {
            root = Xml(new MemoryStream(body)) ?? Xml(new MemoryStream(Encoding.UTF8.GetBytes(Mended(body)))) ?? throw new PageFault("It is no feed.");
        }
        catch (Exception e) when (e is XmlException or ArgumentException or InvalidOperationException or NotSupportedException)
        {
            throw new PageFault("It is no feed.");
        }
        string kind = root.Name.LocalName;
        var channel = kind == "rss" ? Child(root, "channel") ?? root : kind == "RDF" ? Child(root, "channel") ?? root : root;
        if (kind is not ("rss" or "RDF" or "feed"))
            throw new PageFault("It is no feed.");
        var items = new List<Item>();
        var seen = new HashSet<string>();
        foreach (var x in (kind == "RDF" ? root : channel).Elements().Where(e => e.Name.LocalName is "item" or "entry").Take(200))
        {
            string link = Link(x, at), text = Paragraphs(Longest(x)), title = OneLine(Plain(Text(x, "title")));
            if (title.Length == 0)
                title = text.Split('\n')[0] is { Length: > 0 } t ? Cut(t, 80) : link;
            string id = Text(x, "guid") is { Length: > 0 } g ? g : Text(x, "id") is { Length: > 0 } i ? i : link.Length > 0 ? link : title;
            string key = Crc32.Of(Encoding.UTF8.GetBytes(id)).ToString("x8");
            if (title.Length > 0 && seen.Add(key))
                items.Add(new Item(key, Cut(title, 160), When(x), link, Cut(text, TextMost)));
        }
        if (items.Count > 1 && items.All(i => i.When != null))      // (the newest first, as most have them)
            items = [.. items.OrderByDescending(i => i.When)];
        string name = OneLine(Plain(Text(channel, "title")));
        return new Feed(Cut(name.Length > 0 ? name : at.Host, 60), [.. items.Take(Most)], DateTimeOffset.UtcNow);
    }

    static XElement? Xml(Stream s)
    {
        try
        {
            using var r = XmlReader.Create(s, new XmlReaderSettings { DtdProcessing = DtdProcessing.Ignore, XmlResolver = null, CheckCharacters = false, MaxCharactersInDocument = 20_000_000 });
            return XDocument.Load(r).Root;
        }
        catch (XmlException)
        {
            return null;
        }
    }

    /// <summary>What many feeds have wrong: blanks before their beginning, names of HTML's letters (&amp;nbsp;), an &amp; by itself.</summary>
    static string Mended(byte[] body)
    {
        string s = Encoding.UTF8.GetString(body);
        s = s[Math.Max(0, s.IndexOf('<'))..];
        s = Declaration().Replace(s, "");
        return Ampersand().Replace(s, m => m.Groups[1].Value switch
        {
            "amp" or "lt" or "gt" or "quot" or "apos" => m.Value,
            { Length: > 0 } n when System.Net.WebUtility.HtmlDecode($"&{n};") is var c && c != $"&{n};" => c,
            _ when m.Value.StartsWith("&#") => m.Value,
            _ => "&amp;" + m.Value[1..]
        });
    }

    [GeneratedRegex(@"^<\?xml[^>]*\?>")]
    private static partial Regex Declaration();
    [GeneratedRegex(@"&(?:#x?[0-9a-fA-F]+;|([a-zA-Z][a-zA-Z0-9]*);)?")]
    private static partial Regex Ampersand();
    [GeneratedRegex(@"\s+")]
    private static partial Regex Space();

    static XElement? Child(XElement x, string name) => x.Elements().FirstOrDefault(e => e.Name.LocalName == name);

    static string Text(XElement x, string name)
        => x.Elements().Where(e => e.Name.LocalName == name).OrderBy(e => e.Name.NamespaceName.Contains("media") || e.Name.NamespaceName.Contains("itunes")).FirstOrDefault() is not { } e ? ""
            : e.Attribute("type")?.Value == "xhtml" ? string.Concat(e.Nodes()) : e.Value.Trim();

    static string Longest(XElement x) => new[] { "encoded", "content", "description", "summary" }.Select(n => Text(x, n)).MaxBy(s => s.Length)!;

    static string Link(XElement x, Uri at)
    {
        var all = x.Elements().Where(e => e.Name.LocalName == "link").ToList();
        var one = all.FirstOrDefault(e => e.Attribute("href") != null && (e.Attribute("rel")?.Value ?? "alternate") == "alternate") ?? all.FirstOrDefault(e => e.Value.Trim().Length > 0);
        string s = one?.Attribute("href")?.Value ?? one?.Value ?? "";
        return Uri.TryCreate(at, s.Trim(), out var u) && s.Trim().Length > 0 && u.Scheme is "http" or "https" ? u.AbsoluteUri : "";
    }

    static DateTimeOffset? When(XElement x)
    {
        string s = new[] { "pubDate", "published", "date", "updated" }.Select(n => Text(x, n)).FirstOrDefault(t => t.Length > 0) ?? "";
        foreach (var (name, zone) in new[] { ("UT", "+0000"), ("EST", "-0500"), ("EDT", "-0400"), ("CST", "-0600"), ("CDT", "-0500"), ("PST", "-0800"), ("PDT", "-0700"), ("EET", "+0200"), ("EEST", "+0300"), ("CET", "+0100"), ("CEST", "+0200"), ("BST", "+0100") })
            if (s.EndsWith(" " + name, StringComparison.Ordinal))
                s = s[..^name.Length] + zone;
        return DateTimeOffset.TryParse(s, CultureInfo.InvariantCulture, DateTimeStyles.AssumeUniversal | DateTimeStyles.AllowWhiteSpaces, out var d) ? d : null;
    }

    // ---- its text
    static string OneLine(string s) => Space().Replace(s, " ").Trim();

    static string Cut(string s, int most) => s.Length <= most ? s : s[..(s.LastIndexOf(' ', most - 4) is > 0 and var k && k > most / 2 ? k : most - 4)].TrimEnd() + " ...";

    static string Plain(string html) => Letters.Of(html.Contains('<') || html.Contains('&') ? new HtmlParser().ParseDocument(html).Body?.TextContent ?? "" : html);

    static string Paragraphs(string html)
    {
        var o = new StringBuilder();
        if (html.Contains('<') || html.Contains('&'))
            Walk(new HtmlParser().ParseDocument(html).Body!, o);
        else
            o.Append(html);
        return string.Join('\n', Letters.Of(o.ToString(), true).Split('\n').Select(OneLine).Where(l => l.Length > 0));
    }

    static void Walk(INode n, StringBuilder o)
    {
        foreach (var c in n.ChildNodes)
            if (c is IText t)
                o.Append(Space().Replace(t.Data, " "));
            else if (c is IElement e && e.LocalName is not ("script" or "style" or "iframe" or "noscript" or "svg"))
            {
                bool block = e.LocalName is "p" or "div" or "br" or "li" or "ul" or "ol" or "tr" or "table" or "blockquote" or "h1" or "h2" or "h3" or "h4" or "h5" or "h6" or "pre" or "hr" or "figure" or "figcaption";
                if (block)
                    o.Append('\n');
                if (e.LocalName == "li")
                    o.Append("* ");
                Walk(e, o);
                if (block)
                    o.Append('\n');
            }
    }
}
