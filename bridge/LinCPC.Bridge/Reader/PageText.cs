using System.Globalization;
using System.Text;
using System.Text.RegularExpressions;
using AngleSharp;
using AngleSharp.Dom;
using AngleSharp.Html.Dom;
using LinCPC.Bridge.Live;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Reader;

/// <summary>A page as an Amstrad gets it: in parts, each some seconds of its time.</summary>
public sealed class SimplePage
{
    public required Uri At { get; init; }
    public required string Title { get; init; }
    public required bool Whole { get; init; }
    public required bool LeftOut { get; init; }             // menus and margins are not in it
    public required IReadOnlyList<string> Parts { get; init; }
    public int Status { get; init; } = 200;                 // (a page may come with a 404)
    public bool Scripts { get; init; }                      // there are programs in it
    public bool Empty { get; init; }                        // hardly any text: they make it, perhaps
    public int First { get; init; } = 1;                    // of a live page: the part with the place where one goes on, 0: there is nothing new
    public IReadOnlyList<string> Said { get; init; } = [];                              // of a live page: its blocks, to know the new ones by
    public IReadOnlyDictionary<int, string> Fields { get; init; } = new Dictionary<int, string>();      // and what stands in its fields
}

/// <summary>
/// Makes a page of today one that Web shows (sdk/desk/web.cpp): headings, paragraphs, lists, tables, links, pictures
/// and forms that send with GET, in the letters that the desktop has. Scripts, styles and frames go; of a page that is
/// not asked for whole also its menus, margins and offers.
/// </summary>
public sealed partial class PageText(PageAddress addresses)
{
    const int PartText = 14_000, PartLinks = 90;            // Web holds 120 links and fields; a K takes it a second
    const int Little = 40;                                  // letters that are new: too few to go there for them (a count, a clock)

    static readonly IBrowsingContext Html = BrowsingContext.New(Configuration.Default);

    static readonly HashSet<string> Never = new(StringComparer.OrdinalIgnoreCase)
    {
        "script", "style", "noscript", "template", "svg", "math", "iframe", "object", "embed", "canvas", "video", "audio", "map",
        "head", "link", "dialog", "progress", "meter", "datalist", "button", "portal"
    };
    static readonly HashSet<string> Blocks = new(StringComparer.OrdinalIgnoreCase)
    {
        "p", "div", "section", "article", "main", "header", "footer", "nav", "aside", "figure", "figcaption", "address", "ul", "ol", "li", "dl",
        "dt", "dd", "table", "thead", "tbody", "tfoot", "tr", "td", "th", "caption", "pre", "blockquote", "hr", "form", "fieldset", "legend",
        "details", "summary", "h1", "h2", "h3", "h4", "h5", "h6", "hgroup", "center", "body"
    };

    [GeneratedRegex(@"(^|[-_ ])(cookies?|consent|gdpr|banner|share|sharing|social|advert(isement)?s?|ads?|sponsor(ed)?|promo|newsletter|subscribe|related|recommend(ed|ations)?|sidebar|side-bar|menu|navbar|nav|breadcrumbs?|popup|modal|overlay|toolbar|skip(-?(link|to-content))?|comments?|navbox|mw-editsection|noprint)([-_ ]|$)",
        RegexOptions.IgnoreCase)]
    private static partial Regex Margin();

    [GeneratedRegex(@"\s+")]
    private static partial Regex Space();

    sealed record Block(string Text, int Links, string Open);

    /// <summary>What the addresses in a page are read against, and the tab it is open in, if it is (its fields: Fields).</summary>
    sealed record Place(Uri At, LiveTab? Tab, Dictionary<int, string> Fields);

    sealed class Writer
    {
        public readonly List<Block> Done = [];
        public readonly StringBuilder Now = new();
        public int Links;
        public string Open = "";                            // the lists it stands in: a part that begins here opens them again
        public string Start = "";                           // what the next block begins with

        public bool Empty => Now.Length == 0;

        public void End()
        {
            string s = Now.ToString().Trim();
            if (s.Length > 0)
                Done.Add(new Block(Start + s + "\n", Links, Open));
            if (s.Length > 0 || Start is not "<li>")
                Start = "";
            Now.Clear();
            Links = 0;
        }

        public void Tag(string s)                           // a tag that stands by itself: a list's beginning or end
        {
            End();
            Done.Add(new Block(s + "\n", 0, Open));
        }
    }

    public async Task<SimplePage> Make(Fetched f, bool whole)
    {
        if (f.Type.StartsWith("text/plain", StringComparison.OrdinalIgnoreCase))
            return Plain(f, whole);
        var doc = await Html.OpenAsync(q => q.Address(f.At.AbsoluteUri).Status(200).Header("Content-Type", f.Type.Length > 0 ? f.Type : "text/html")
            .Content(new MemoryStream(f.Body)));
        bool scripts = doc.QuerySelector("script[src], script:not([type]), script[type=module], script[type='text/javascript']") != null;
        foreach (var e in doc.All.Where(e => Never.Contains(e.LocalName) && e.LocalName != "head" || IsHidden(e)).ToList())
            e.Remove();
        IElement body = doc.Body ?? doc.DocumentElement;
        string title = Letters.Of(Space().Replace(doc.Title ?? "", " ").Trim());
        bool less = false;
        if (!whole)
        {
            int all = Length(body);
            var root = Middle(body, all);
            var margins = root.QuerySelectorAll("nav, aside, footer, [role=navigation], [role=banner], [role=contentinfo], [role=complementary], [role=search], sup.reference")
                .Concat(root.QuerySelectorAll("*").Where(e => e.LocalName is not ("body" or "main" or "article" or "html" or "a" or "p" or "h1" or "h2") && IsMargin(e)))
                .Where(e => Length(e) < all * 0.6).ToList();
            foreach (var e in margins)
                e.Remove();
            if (ReferenceEquals(root, body))
                foreach (var e in body.QuerySelectorAll("header").Where(e => e.QuerySelector("h1") == null && Length(e) < all * 0.3).ToList())
                    e.Remove();
            if (Length(root) < Math.Min(200, all))          // it was more than margins: all of it, then
                return await Make(f, true) is var p ? new SimplePage { At = p.At, Title = p.Title, Whole = true, LeftOut = false, Parts = p.Parts, Status = p.Status, Scripts = p.Scripts, Empty = p.Empty } : p;
            less = Length(root) < all;
            body = root;
        }
        var w = new Writer();
        var at = new Place(BaseOf(doc, f.At), null, []);
        if (!whole && body.QuerySelector("h1") == null && title.Length > 0)
        {
            w.Now.Append(Letters.Safe(title));
            w.Start = "<h1>";
            w.End();
        }
        Children(body, w, at);
        w.End();
        int much = w.Done.Sum(b => b.Text.Length);
        if (much < 80)
        {
            string about = doc.QuerySelector("meta[name=description]")?.GetAttribute("content") ?? "";
            w.Done.Add(new Block($"<p>{Letters.Safe(Letters.Of(about))}\n<p>There is hardly any text in this page. Perhaps a program in it (JavaScript) makes the rest.\n", 0, ""));
        }
        return new SimplePage { At = f.At, Title = title, Whole = whole, LeftOut = less, Parts = Cut(w.Done), Status = f.Status, Scripts = scripts, Empty = much < 80 || much < 250 && scripts };
    }

    // ---- a page that is open in the PC's browser (LiveTab): the tags of page.js
    static readonly Regex Addresses = new(@"(href|src|name)=""[^""]*""|<stay>", RegexOptions.Compiled);       // (what is new in a page is what is to be read there)

    [GeneratedRegex("<[^>]*>")]
    private static partial Regex Tags();

    /// <summary>
    /// before: the page as it was. The place where its owner goes on is marked for Web: &lt;stay&gt; is before the thing
    /// that was pressed or filled in, which is to stand in the line of the window where it stood; &lt;here&gt; begins what is new,
    /// where that is another page, or above the thing (as the next ten of a list are), or the thing is gone. What is far
    /// above the place is a part of its own: it need not be loaded first. again: nothing was done but to look.
    /// </summary>
    public async Task<SimplePage> Make(Sight s, LiveTab tab, bool whole, SimplePage? before, bool again)
    {
        var at = new Place(s.At, tab, []);
        var over = new Writer();
        foreach (string one in s.Over)
        {
            Children((await Html.OpenAsync(q => q.Address(s.At.AbsoluteUri).Content(one))).Body!, over, at);
            over.Tag("<hr>");
        }
        var doc = await Html.OpenAsync(q => q.Address(s.At.AbsoluteUri).Content(s.Html));
        IElement body = doc.Body!;
        int all = Length(body);
        bool less = false;
        if (!whole && all > 2500)                           // (a small page is one that is worked with: nothing of it is a margin)
        {
            var root = Middle(body, all);
            foreach (var e in root.QuerySelectorAll("nav, aside, footer, [role=navigation], [role=banner], [role=contentinfo], [role=complementary]")
                         .Concat(root.QuerySelectorAll("*").Where(e => e.LocalName is not ("body" or "main" or "article" or "html" or "a" or "p" or "h1" or "h2") && IsMargin(e)))
                         .Where(e => e.QuerySelector("input[field]") == null && Length(e) < all * 0.6).ToList())
                e.Remove();
            if (Length(root) >= 200)
                (less, body) = (Length(root) < all, root);
            else
                body = (doc = await Html.OpenAsync(q => q.Address(s.At.AbsoluteUri).Content(s.Html))).Body!;
        }
        var w = new Writer();
        string title = Letters.Of(Space().Replace(s.Title, " ").Trim());
        if (body.QuerySelector("h1") == null && title.Length > 0)
        {
            w.Now.Append(Letters.Safe(title));
            w.Start = "<h1>";
            w.End();
        }
        Children(body, w, at);
        w.End();
        if (s.Cut)
            w.Done.Add(new Block("<p>(The page goes on: it is too long.)\n", 0, ""));
        List<Block> done = [.. over.Done, .. w.Done];
        if (done.Sum(b => b.Text.Length) < 60)
            done.Add(new Block($"<p>{Letters.Safe(Letters.Of(s.About))}\n<p>There is hardly any text in this page, even with its programs.\n", 0, ""));
        string[] key = [.. done.Select(b => Addresses.Replace(b.Text, ""))];
        int place = done.FindIndex(b => b.Text.Contains("<stay>")), from = 0, first = 1;
        if (before != null)
        {
            var was = before.Said.ToHashSet();
            var (fresh, much) = New(key, was);
            int same = key.Zip(before.Said).TakeWhile(x => x.First == x.Second).Count();
            bool other = s.At.GetLeftPart(UriPartial.Query) != before.At.GetLeftPart(UriPartial.Query);
            if (key.Take(over.Done.Count).Any(k => !was.Contains(k)))
                place = -1;                                 // (something lies over the page now: that first)
            else if (much >= Little ? place < 0 || other || fresh < place : place < 0 && !again && same < Math.Max(key.Length, before.Said.Count))
            {
                place = much >= Little ? fresh : Math.Max(0, same - 2);     // (gone, and nothing for it, or not yet: where it was)
                for (int i = 0; i < done.Count; i++)
                    done[i] = done[i] with { Text = (i == place ? "<here>" : "") + done[i].Text.Replace("<stay>", "") };
            }
            else if (place < 0)
                first = 0;
        }
        if (place > 0 && done.Take(place).Sum(b => b.Text.Length) > 4000)
            for (int near = 0, i = place; i > 0 && (near += done[i - 1].Text.Length) < 1500; i--)
                from = i - 1;
        var above = from > 0 ? Cut(done[..from]) : [];
        string form = $"<form action=\"{Letters.Safe(LiveAddress.Make(tab, "f" + tab.Serial))}\">\n";
        List<string> parts = [.. above, .. Cut(done[from..])];
        for (int i = 0; i < parts.Count; i++)
            if (parts[i].Contains("<input "))               // (Web has room for two forms: its fields are one)
                parts[i] = form + parts[i];
        return new SimplePage
        {
            At = s.At, Title = title, Whole = whole, LeftOut = less, Parts = parts, Status = s.Status, Scripts = true, First = first == 0 ? 0 : above.Count + 1,
            Said = key, Fields = at.Fields
        };
    }

    // where most is new: the run of blocks with the most letters that were not there before, less those in it that were
    // (the same button stands under everything in a list). Where it begins, and how much it is
    static (int From, int Much) New(string[] key, HashSet<string> was)
    {
        int from = 0, most = 0, run = 0, first = 0;
        for (int i = 0; i < key.Length; i++)
        {
            int n = Tags().Replace(key[i], "").Trim().Length + (key[i].Contains("<img") || key[i].Contains("<input") ? 10 : 0);
            if (run <= 0)
                (run, first) = (0, i);
            run += was.Contains(key[i]) ? -n : n;
            if (run > most)
                (most, from) = (run, first);
        }
        return (from, most);
    }

    /// <summary>A list to choose from, in parts: its name, and an address and words for each.</summary>
    public static List<string> Choices(string name, IEnumerable<(string Address, string Text, bool On)> all)
        => Cut([new Block($"<h1>{Letters.Safe(Letters.Of(name.Length > 0 ? name : "Choose"))}\n", 0, ""),
            .. all.Select(o => new Block($"<p>{(o.On ? "(o)" : "( )")} <a href=\"{Letters.Safe(o.Address)}\">{Letters.Safe(Letters.Of(o.Text.Length > 0 ? o.Text : "(empty)"))}</a>\n", 1, ""))]);

    static bool Act(IElement e, Writer w, Place at)         // what page.js says can be done: true, it was that
    {
        if (at.Tab == null)
            return false;
        if (e.GetAttribute("act") is { } act)
        {
            string text = Space().Replace(Letters.Of(e.TextContent), " ").Trim(), kind = e.GetAttribute("kind") ?? "";
            if (w.Now.Length > 0 && w.Now[^1] == '>' && w.Now.ToString().EndsWith("</a>"))
                w.Now.Append(' ');
            w.Now.Append(e.HasAttribute("here") ? "<stay>" : "").Append($"<a href=\"{Letters.Safe(LiveAddress.Make(at.Tab, kind == "choose" ? "o" + act : act))}\">")
                .Append(Letters.Safe(kind == "button" ? $"[{text}]" : kind == "choose" ? $"<{text}>" : text)).Append("</a>");
            w.Links++;
            return true;
        }
        if (e.GetAttribute("field") is { } field)
        {
            string value = Space().Replace(Letters.Of(e.GetAttribute("value") ?? ""), " ").Trim();
            if (value.Length > 55)
                value = value[..52] + "...";
            at.Fields[int.Parse(field)] = value;
            w.Now.Append(e.HasAttribute("here") ? "<stay>" : "").Append($"<input type=\"text\" name=\"{field}\" value=\"{Letters.Safe(value)}\"> ");
            w.Links++;
            return true;
        }
        if (e.GetAttribute("see") is { } see)
        {
            string alt = Space().Replace(Letters.Of(e.GetAttribute("alt") ?? ""), " ").Trim();
            w.Now.Append($"<img src=\"{Letters.Safe(LiveAddress.Make(at.Tab, "c" + see, picture: true))}\" alt=\"{Letters.Safe(alt.Length > 40 ? alt[..40] : alt)}\">");
            w.Links++;
            return true;
        }
        return false;
    }

    SimplePage Plain(Fetched f, bool whole)
    {
        string s;
        try
        {
            s = new UTF8Encoding(false, true).GetString(f.Body);
        }
        catch (DecoderFallbackException)
        {
            s = Encoding.Latin1.GetString(f.Body);
        }
        var parts = new List<Block>();
        var now = new StringBuilder();
        foreach (string line in s.Replace("\r", "").Split('\n'))
        {
            now.Append(Letters.Safe(Letters.Of(line, true))).Append('\n');
            if (now.Length > 2000)
            {
                parts.Add(new Block("<pre>" + now + "</pre>\n", 0, ""));
                now.Clear();
            }
        }
        parts.Add(new Block("<pre>" + now + "</pre>\n", 0, ""));
        return new SimplePage { At = f.At, Title = Path.GetFileName(f.At.AbsolutePath), Whole = whole, LeftOut = false, Parts = Cut(parts), Status = f.Status };
    }

    // ---- which part of the page is the page
    static int Length(INode e) => e.TextContent.Count(c => !char.IsWhiteSpace(c));

    static bool IsHidden(IElement e)
        => e.HasAttribute("hidden") || e.GetAttribute("aria-hidden") == "true" && e.LocalName is not ("img" or "a")
           || e.GetAttribute("style") is { } s && s.Replace(" ", "").Contains("display:none", StringComparison.OrdinalIgnoreCase);

    static bool IsMargin(IElement e)
        => e.ClassName is { Length: > 0 and < 200 } c && Margin().IsMatch(c) || e.Id is { Length: > 0 } i && Margin().IsMatch(i);

    static IElement Middle(IElement body, int all)
    {
        foreach (string q in new[] { "#mw-content-text", "[itemprop=articleBody]", "article", "main", "[role=main]", "#content", "#main" })
        {
            var some = body.QuerySelectorAll(q);
            if (some.Length == 1 || some.Length > 1 && q is not "article")
            {
                int n = Length(some[0]);
                if (n >= 400 && n >= all * 0.35)
                    return some[0];
            }
        }
        return body;
    }

    static Uri BaseOf(IDocument doc, Uri at)
        => doc.QuerySelector("base[href]")?.GetAttribute("href") is { } b && Uri.TryCreate(at, b, out var u) && u.Scheme.StartsWith("http") ? u : at;

    // ---- the page's nodes, one after the other
    void Children(INode of, Writer w, Place at)
    {
        foreach (var n in of.ChildNodes)
            switch (n)
            {
                case IText t:
                    Text(w, t.Data);
                    break;
                case IElement e:
                    Element(e, w, at);
                    break;
            }
    }

    static void Text(Writer w, string s)
    {
        s = Space().Replace(Letters.Of(s), " ");
        if (w.Now.Length == 0 || w.Now[^1] == ' ')
            s = s.TrimStart(' ');
        w.Now.Append(Letters.Safe(s));
    }

    // a program's text with its lines: ends of lines, <br> or blocks, and in some pages two of these
    static string Code(IElement e)
    {
        var s = new StringBuilder();
        void Line()
        {
            if (s.Length > 0 && s[^1] != '\n')
                s.Append('\n');
        }
        void Walk(INode of)
        {
            foreach (var n in of.ChildNodes)
                if (n is IText t)
                    s.Append(t.Data.Replace("\r", ""));
                else if (n is IElement x)
                {
                    bool block = Blocks.Contains(x.LocalName) && x.LocalName is not ("td" or "th");
                    if (x.LocalName == "br")
                        s.Append('\n');
                    if (block)
                        Line();
                    Walk(x);
                    if (block)
                        Line();
                }
        }
        Walk(e);
        return s.ToString().TrimEnd();
    }

    void Element(IElement e, Writer w, Place at)
    {
        string name = e.LocalName;
        if (Act(e, w, at))
            return;
        switch (name)
        {
            case "br":
                if (!w.Empty)
                    w.Now.Append("<br>");
                return;
            case "hr":
                w.Tag("<hr>");
                return;
            case "a":
                Link(e, w, at);
                return;
            case "img":
                if (Picture(e, at) is { } img)
                {
                    w.Now.Append(img);
                    w.Links++;
                }
                return;
            case "pre":
                w.End();
                foreach (var some in Code(e).Split('\n').Chunk(40))
                    w.Done.Add(new Block("<pre>" + Letters.Safe(Letters.Of(string.Join('\n', some), true)) + "</pre>\n", 0, w.Open));
                return;
            case "ul" or "ol":
            {
                w.End();
                string open = w.Open;
                int at0 = w.Done.Count;
                w.Done.Add(new Block($"<{name}>\n", 0, open));
                w.Open = open + $"<{name}>";
                Children(e, w, at);
                w.End();
                w.Start = "";
                w.Open = open;
                if (w.Done.Count == at0 + 1)                // (nothing in it: a menu that is folded)
                    w.Done.RemoveAt(at0);
                else
                    w.Done.Add(new Block($"</{name}>\n", 0, open));
                return;
            }
            case "table":
                Table(e, w, at);
                return;
            case "form":
                Form(e, w, at);
                return;
            case "input" or "select" or "textarea" or "label" when e.Closest("form") == null || name is "select" or "textarea":
                return;
            case "input":
                Field(e, w);
                return;
        }
        if (!Blocks.Contains(name))
        {
            Children(e, w, at);
            return;
        }
        w.End();
        string start = name switch
        {
            "h1" or "h2" or "h3" or "h4" or "h5" or "h6" => $"<{name}>",
            "li" => "<li>",
            "dt" => "<dt>",
            "dd" => "<dd>",
            "blockquote" => "",
            _ => "<p>"
        };
        if (name == "blockquote")
            w.Tag("<blockquote>");
        if (!(w.Start == "<li>" && start == "<p>"))         // (a paragraph that begins an item is the item)
            w.Start = start;
        Children(e, w, at);
        w.End();
        w.Start = name == "li" ? "" : "<p>";                // (words that stand behind it by themselves are a line of their own)
        if (name == "blockquote")
            w.Tag("</blockquote>");
    }

    void Link(IElement e, Writer w, Place at)
    {
        string? href = e.GetAttribute("href")?.Trim();
        var img = e.QuerySelectorAll("img").Select(i => Picture(i, at)).FirstOrDefault(i => i != null);
        string text = Space().Replace(Letters.Of(string.Join(" ", Pieces(e))), " ").Trim();
        if (text.Length > 240)
            text = text[..240] + "...";
        bool good = href is { Length: > 0 } && href[0] != '#' && Uri.TryCreate(at.At, href, out _);
        Uri? to = good ? new Uri(at.At, href!) : null;
        if (to != null && to.Scheme != Uri.UriSchemeHttp && to.Scheme != Uri.UriSchemeHttps)
            to = null;
        bool block = e.QuerySelectorAll("*").Any(x => Blocks.Contains(x.LocalName));
        if (block)
        {
            string start = w.Start is "<li>" && w.Empty ? "<li>" : e.QuerySelector("h1, h2, h3, h4") is { } h ? $"<{h.LocalName}>" : "<p>";
            w.End();
            w.Start = start;
        }
        if (to == null)
            Text(w, text);
        else if (text.Length > 0 || img != null)
        {
            if (w.Now.Length > 0 && w.Now[^1] == '>' && w.Now.ToString().EndsWith("</a>"))
                w.Now.Append(' ');
            w.Now.Append("<a href=\"").Append(Letters.Safe(addresses.Make(to, live: at.Tab != null && to.Host == at.At.Host))).Append("\">").Append(Letters.Safe(text)).Append(img).Append("</a>");
            w.Links += img != null ? 2 : 1;
            img = null;
        }
        if (img != null)
        {
            w.Now.Append(img);
            w.Links++;
        }
        if (block)
            w.End();
    }

    static IEnumerable<string> Pieces(INode n)              // the text of a link, with spaces where blocks part it
    {
        foreach (var c in n.ChildNodes)
            if (c is IText t)
                yield return t.Data;
            else if (c is IElement e)
                foreach (string s in Pieces(e))
                    yield return s;
    }

    string? Picture(IElement e, Place at)
    {
        string? src = Largest(e.GetAttribute("srcset") ?? e.GetAttribute("data-srcset"));
        foreach (string a in new[] { "data-src", "data-original", "data-lazy-src", "src" })
            if (src == null && e.GetAttribute(a) is { Length: > 0 } s && !s.StartsWith("data:", StringComparison.OrdinalIgnoreCase))
                src = s;
        if (src == null || !Uri.TryCreate(at.At, src.Trim(), out var u) || !u.Scheme.StartsWith("http") || u.AbsolutePath.EndsWith(".svg", StringComparison.OrdinalIgnoreCase))
            return null;
        if (Small(e.GetAttribute("width")) || Small(e.GetAttribute("height")))
            return null;
        string alt = Space().Replace(Letters.Of(e.GetAttribute("alt") ?? ""), " ").Trim();
        return $"<img src=\"{Letters.Safe(addresses.Make(u, picture: true))}\" alt=\"{Letters.Safe(alt.Length > 40 ? alt[..40] : alt.Length > 0 ? alt : "picture")}\">";
    }

    static bool Small(string? s) => s != null && int.TryParse(s.Trim().Replace("px", ""), out int n) && n < 24;

    static string? Largest(string? set)                     // of a srcset: the smallest that is wide enough for a CPC
    {
        if (string.IsNullOrWhiteSpace(set))
            return null;
        (string At, double Wide)? best = null;
        foreach (string one in set.Split(", ", StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries))
        {
            var part = one.TrimEnd(',').Split(' ', StringSplitOptions.RemoveEmptyEntries);
            if (part.Length == 0 || part[0].StartsWith("data:", StringComparison.OrdinalIgnoreCase))
                continue;
            double wide = part.Length > 1 && double.TryParse(part[1][..^1], CultureInfo.InvariantCulture, out double v) ? part[1][^1] == 'x' ? v * 300 : v : 300;
            if (best is not { } b || (b.Wide < 320 ? wide > b.Wide : wide >= 320 && wide < b.Wide))
                best = (part[0], wide);
        }
        return best?.At;
    }

    void Table(IElement e, Writer w, Place at)
    {
        var rows = e.QuerySelectorAll("tr").ToList();
        bool data = e.QuerySelector("table") == null && rows.Count > 0 && e.GetAttribute("role") != "presentation"
                    && rows.Max(r => r.Children.Length) > 1 && e.QuerySelectorAll("td, th").All(c => Length(c) < 160 && c.QuerySelector("p, ul, ol, h1, h2, h3, form") == null);
        w.End();
        if (!data)
        {
            foreach (var c in e.QuerySelectorAll("td, th, caption").Where(c => ReferenceEquals(c.Closest("table"), e)))
            {
                w.End();
                w.Start = "<p>";
                Children(c, w, at);
                w.End();
            }
            w.Start = "";
            return;
        }
        if (e.QuerySelector("caption") is { } title)
        {
            w.Start = "<p>";
            Children(title, w, at);
            w.End();
        }
        foreach (var r in rows)
        {
            w.Start = "<tr>";
            foreach (var c in r.Children)
            {
                w.Now.Append("<td>");
                int before = w.Now.Length;
                Children(c, w, at);
                while (w.Now.Length > before && w.Now[^1] == ' ')
                    w.Now.Length--;
            }
            w.End();
        }
        w.Start = "<p>";
    }

    void Form(IElement e, Writer w, Place at)
    {
        string method = e.GetAttribute("method") ?? "get";
        if (!method.Equals("get", StringComparison.OrdinalIgnoreCase) || !Uri.TryCreate(at.At, e.GetAttribute("action") ?? at.At.AbsoluteUri, out var to) || !to.Scheme.StartsWith("http"))
        {
            foreach (var i in e.QuerySelectorAll("input, select, textarea").ToList())
                i.Remove();                                 // (what is sent another way cannot be sent from here)
            Children(e, w, at);
            return;
        }
        var fields = e.QuerySelectorAll("input").Where(i => Kind(i) is "text" or "search" or "hidden" or "submit" or "url" or "email" or "number").ToList();
        if (!fields.Any(i => Kind(i) is not ("hidden" or "submit")))
        {
            Children(e, w, at);
            return;
        }
        w.Tag($"<form action=\"{Letters.Safe(addresses.Make(new UriBuilder(to) { Query = "", Fragment = "" }.Uri))}\">");
        Children(e, w, at);
        w.End();
        if (!fields.Any(i => Kind(i) == "submit"))
        {
            w.Now.Append("<input type=\"submit\" value=\"Send\">");
            w.Links++;
        }
        w.Tag("</form>");
    }

    static string Kind(IElement i) => (i.GetAttribute("type") ?? "text").ToLowerInvariant();

    static void Field(IElement i, Writer w)
    {
        string kind = Kind(i), name = i.GetAttribute("name") ?? "", value = Letters.Of(i.GetAttribute("value") ?? "");
        if (kind is not ("text" or "search" or "hidden" or "submit" or "url" or "email" or "number") || name.Length > 22 || value.Length > 58)
            return;
        if (kind is "url" or "email" or "number")
            kind = "text";
        w.Now.Append($"<input type=\"{kind}\"");
        if (name.Length > 0)
            w.Now.Append($" name=\"{Letters.Safe(name)}\"");
        w.Now.Append($" value=\"{Letters.Safe(value)}\"> ");
        w.Links++;
    }

    // ---- in parts
    static List<string> Cut(List<Block> all)
    {
        var parts = new List<string>();
        var now = new StringBuilder();
        int links = 0;
        foreach (var b in all)
        {
            if (now.Length > 0 && (now.Length + b.Text.Length > PartText || links + b.Links > PartLinks) && now.Length > 400)
            {
                parts.Add(now.ToString());
                now.Clear().Append(b.Open);
                links = 0;
            }
            now.Append(b.Text);
            links += b.Links;
        }
        parts.Add(now.ToString());
        return parts;
    }
}
