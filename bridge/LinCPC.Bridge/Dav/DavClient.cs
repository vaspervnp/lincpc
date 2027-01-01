using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Xml;
using System.Xml.Linq;

namespace LinCPC.Bridge.Dav;

/// <summary>Why the server of calendars and contacts could not be used: a line for the person at the Amstrad.</summary>
public sealed class DavFault(string why) : Exception(why);

/// <summary>A thing of a collection: where it is, which state of it this is, and itself.</summary>
public sealed record Item(Uri At, string Etag, string Data);

/// <summary>
/// As much of CalDAV and CardDAV (RFC 4791, 6352) as one calendar and one address book want: found from an address of the server,
/// read whole, and one thing of them written or deleted if it is still as it was read.
/// </summary>
public sealed class DavClient : IDisposable
{
    static readonly XNamespace D = "DAV:", Cal = "urn:ietf:params:xml:ns:caldav", Book = "urn:ietf:params:xml:ns:carddav";
    readonly HttpClient _web;
    readonly string _agent;

    public DavClient(string user, string password, string agent)
    {
        _agent = agent;
        _web = new HttpClient(new SocketsHttpHandler { AllowAutoRedirect = false, AutomaticDecompression = DecompressionMethods.All, ActivityHeadersPropagator = null, ConnectTimeout = TimeSpan.FromSeconds(10) })
        {
            Timeout = TimeSpan.FromSeconds(60),
            MaxResponseContentBufferSize = 32 * 1024 * 1024
        };
        _web.DefaultRequestHeaders.Authorization = new AuthenticationHeaderValue("Basic", Convert.ToBase64String(Encoding.UTF8.GetBytes(user + ":" + password)));
    }

    public void Dispose() => _web.Dispose();

    async Task<(HttpResponseMessage R, Uri At)> Send(string how, Uri at, string? body, Action<HttpRequestMessage>? more, CancellationToken stop)
    {
        for (int hops = 0; ; hops++)
        {
            var q = new HttpRequestMessage(new HttpMethod(how), at);
            q.Headers.TryAddWithoutValidation("User-Agent", _agent);
            if (body != null)
                q.Content = new StringContent(body, Encoding.UTF8, "application/xml");
            more?.Invoke(q);
            HttpResponseMessage r;
            try
            {
                r = await _web.SendAsync(q, stop);
            }
            catch (HttpRequestException)
            {
                throw new DavFault($"{at.Host} cannot be reached from the PC");
            }
            catch (OperationCanceledException) when (!stop.IsCancellationRequested)
            {
                throw new DavFault($"{at.Host} does not answer");
            }
            if ((int)r.StatusCode is 301 or 302 or 303 or 307 or 308 && r.Headers.Location is { } to && hops < 5)
            {
                var next = new Uri(at, to);
                // (the password goes along: only to the same place, by its name or one under the same domain, and never from https to http)
                if (next.Scheme != at.Scheme && next.Scheme != "https" || Domain(next.Host) != Domain(at.Host))
                    throw new DavFault($"{at.Host} sends one to {next.Host}: give that address to the bridge");
                at = next;
                r.Dispose();
                continue;
            }
            if (r.StatusCode is HttpStatusCode.Unauthorized or HttpStatusCode.Forbidden)
                throw new DavFault($"{at.Host} does not take the name and the password");
            return (r, at);
        }
    }

    static string Domain(string host) => string.Join('.', host.Split('.')[^Math.Min(2, host.Split('.').Length)..]);

    async Task<(List<XElement> Of, Uri At)> Ask(string how, Uri at, int depth, XElement body, CancellationToken stop)
    {
        var (r, was) = await Send(how, at, new XDocument(body).ToString(SaveOptions.DisableFormatting), q => q.Headers.Add("Depth", depth.ToString()), stop);
        using (r)
        {
            if ((int)r.StatusCode != 207)
                throw new DavFault($"{at.Host}: what is at {at.AbsolutePath} is no calendar and no address book ({(int)r.StatusCode})");
            try
            {
                using var x = XmlReader.Create(await r.Content.ReadAsStreamAsync(stop), new XmlReaderSettings { DtdProcessing = DtdProcessing.Prohibit, XmlResolver = null, Async = true });
                return ([.. (await XDocument.LoadAsync(x, LoadOptions.None, stop)).Root!.Elements(D + "response")], was);
            }
            catch (XmlException)
            {
                throw new DavFault($"{at.Host} says something that is no answer");
            }
        }
    }

    static XElement? Prop(XElement response, XName name)
        => response.Elements(D + "propstat").Where(p => p.Element(D + "status")?.Value.Contains(" 200") != false).Select(p => p.Element(D + "prop")?.Element(name)).FirstOrDefault(p => p != null);

    static XElement Find(params XName[] props) => new(D + "propfind", new XElement(D + "prop", props.Select(p => new XElement(p))));

    static Uri? Href(XElement? e, Uri at) => e?.Element(D + "href")?.Value.Trim() is { Length: > 0 } h ? new Uri(at, h) : null;

    /// <summary>The collection: at that address itself, or the one of that user there; name: by its name, if there are several.</summary>
    public async Task<Uri> Collection(Uri at, bool calendar, string name, CancellationToken stop)
    {
        XName kind = calendar ? Cal + "calendar" : Book + "addressbook", home = calendar ? Cal + "calendar-home-set" : Book + "addressbook-home-set";
        List<XElement>? of = null;
        Uri from = at;
        foreach (var start in at.AbsolutePath.Length > 1 ? new[] { at } : [new Uri(at, calendar ? "/.well-known/caldav" : "/.well-known/carddav"), at])
            try
            {
                (of, from) = await Ask("PROPFIND", start, 0, Find(D + "resourcetype", D + "current-user-principal", home), stop);
                break;
            }
            catch (DavFault e) when (start != at && !e.Message.Contains("password"))
            {
            }
        var first = of?.FirstOrDefault() ?? throw new DavFault($"{at.Host}: there is nothing at {at.AbsolutePath}");
        if (Prop(first, D + "resourcetype")?.Element(kind) != null)
            return from;
        var homes = Href(Prop(first, home), from);
        if (homes == null && Href(Prop(first, D + "current-user-principal"), from) is { } who)
        {
            (of, from) = await Ask("PROPFIND", who, 0, Find(home), stop);
            homes = of.Select(r => Href(Prop(r, home), from)).FirstOrDefault(h => h != null);
        }
        (of, from) = await Ask("PROPFIND", homes ?? from, 1, Find(D + "resourcetype", D + "displayname", Cal + "supported-calendar-component-set"), stop);
        var all = of.Where(r => Prop(r, D + "resourcetype")?.Element(kind) != null)
            .Where(r => !calendar || Prop(r, Cal + "supported-calendar-component-set") is not { } s || s.Elements(Cal + "comp").Any(c => c.Attribute("name")?.Value == "VEVENT"))
            .Select(r => (At: Href(r, from)!, Name: Prop(r, D + "displayname")?.Value ?? "")).ToList();
        if (all.Count == 0)
            throw new DavFault($"{at.Host} has no {(calendar ? "calendar" : "address book")} for that user");
        if (name.Length == 0)
            return all[0].At;
        return all.Where(a => a.Name.Equals(name, StringComparison.CurrentCultureIgnoreCase)).Select(a => a.At).FirstOrDefault()
               ?? throw new DavFault($"There is no \"{name}\" there, but: {string.Join(", ", all.Select(a => a.Name))}");
    }

    /// <summary>All that is in it.</summary>
    public async Task<List<Item>> Read(Uri at, bool calendar, CancellationToken stop)
    {
        XName data = calendar ? Cal + "calendar-data" : Book + "address-data";
        var body = calendar
            ? new XElement(Cal + "calendar-query", new XElement(D + "prop", new XElement(D + "getetag"), new XElement(data)),
                new XElement(Cal + "filter", new XElement(Cal + "comp-filter", new XAttribute("name", "VCALENDAR"), new XElement(Cal + "comp-filter", new XAttribute("name", "VEVENT")))))
            : new XElement(Book + "addressbook-query", new XElement(D + "prop", new XElement(D + "getetag"), new XElement(data)));
        var (of, from) = await Ask("REPORT", at, 1, body, stop);
        return [.. of.Where(r => Prop(r, data) != null).Select(r => new Item(new Uri(from, r.Element(D + "href")!.Value.Trim()), Prop(r, D + "getetag")?.Value.Trim() ?? "", Prop(r, data)!.Value))];
    }

    /// <summary>Writes it: etag null a new one, else only if it is still that one. false: it is another by now.</summary>
    public async Task<bool> Put(Uri at, string? etag, string data, bool calendar, CancellationToken stop)
    {
        var (r, _) = await Send("PUT", at, null, q =>
        {
            q.Content = new StringContent(data, Encoding.UTF8, calendar ? "text/calendar" : "text/vcard");
            q.Headers.TryAddWithoutValidation(etag == null ? "If-None-Match" : "If-Match", etag ?? "*");
        }, stop);
        using (r)
            return r.StatusCode == HttpStatusCode.PreconditionFailed ? false : r.IsSuccessStatusCode ? true : throw new DavFault($"{at.Host} does not take a change ({(int)r.StatusCode})");
    }

    public async Task<bool> Delete(Uri at, string etag, CancellationToken stop)
    {
        var (r, _) = await Send("DELETE", at, null, q => q.Headers.TryAddWithoutValidation("If-Match", etag), stop);
        using (r)
            return r.StatusCode == HttpStatusCode.PreconditionFailed ? false : r.IsSuccessStatusCode || r.StatusCode is HttpStatusCode.NotFound or HttpStatusCode.Gone ? true : throw new DavFault($"{at.Host} does not take a change ({(int)r.StatusCode})");
    }
}
