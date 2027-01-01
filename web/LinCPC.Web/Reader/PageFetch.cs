using System.Net;
using System.Net.Sockets;
using LinCPC.Web.Services;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Reader;

/// <summary>Why there is no page: a sentence for the person at the Amstrad.</summary>
public sealed class PageFault(string message) : Exception(message);

public sealed record Fetched(Uri At, string Type, byte[] Body, int Status = 200);

/// <summary>What of this machine and its network may be read, against the rule: what the settings name.</summary>
public sealed class Reach(ReaderOptions o)
{
    public bool Named(string host, int port) => o.Anywhere || o.Also.Contains($"{host}:{port}", StringComparer.OrdinalIgnoreCase);
}

/// <summary>
/// Fetches from the web what somebody at an Amstrad asks for. It is their wish and this machine's place in the
/// network, so: only http and https at their usual ports, only addresses that are the whole internet's (looked at when
/// the connection is made, so that no name can mean this machine or its neighbours, nor a redirect lead there), no
/// cookies, no more than some megabytes and seconds.
/// </summary>
public sealed class PageFetch
{
    const int Redirects = 6;
    const int PageBytes = 6 * 1024 * 1024, PictureBytes = 12 * 1024 * 1024;

    readonly HttpClient _web;
    readonly Reach _reach;
    readonly SemaphoreSlim _all = new(24);              // at a time, for everybody

    public PageFetch(IOptions<ReaderOptions> options, IOptions<SiteOptions> site)
    {
        var o = options.Value;
        _reach = new Reach(o);
        var handler = new SocketsHttpHandler
        {
            AllowAutoRedirect = false, UseCookies = false, UseProxy = false, AutomaticDecompression = DecompressionMethods.All,
            ConnectTimeout = TimeSpan.FromSeconds(6), PooledConnectionLifetime = TimeSpan.FromMinutes(5),
            MaxConnectionsPerServer = 6, ConnectCallback = Connect
        };
        if (o.Anywhere)                                 // (the tests' server signs for itself)
            handler.SslOptions.RemoteCertificateValidationCallback = (_, _, _, _) => true;
        _web = new HttpClient(handler) { Timeout = TimeSpan.FromSeconds(15) };
        _web.DefaultRequestHeaders.TryAddWithoutValidation("User-Agent",
            o.Agent.Length > 0 ? o.Agent : $"Mozilla/5.0 (compatible; LinCPC-web/1.0; +{site.Value.Address})");
        _web.DefaultRequestHeaders.TryAddWithoutValidation("Accept", "text/html,application/xhtml+xml,text/plain;q=0.8,image/png,image/jpeg,image/webp,image/gif;q=0.8,*/*;q=0.1");
        _web.DefaultRequestHeaders.TryAddWithoutValidation("Accept-Language", o.Languages);
    }

    async ValueTask<Stream> Connect(SocketsHttpConnectionContext c, CancellationToken stop)
        => new NetworkStream(await Open(c.DnsEndPoint.Host, c.DnsEndPoint.Port, _reach, stop), ownsSocket: true);

    /// <summary>A connection to a host of the public internet; PageFault if it is none. (The gate of the live pages too)</summary>
    public static async Task<Socket> Open(string host, int port, Reach reach, CancellationToken stop)
    {
        var all = IPAddress.TryParse(host.Trim('[', ']'), out var one) ? [one] : await Dns.GetHostAddressesAsync(host, stop);
        var good = reach.Named(host, port) ? all : [.. all.Where(IsPublic)];
        if (good.Length == 0)
            throw new PageFault(all.Length == 0 ? "There is no such host." : "That address is not on the public internet.");
        var s = new Socket(SocketType.Stream, ProtocolType.Tcp) { NoDelay = true };
        try
        {
            await s.ConnectAsync(good, port, stop);
            return s;
        }
        catch
        {
            s.Dispose();
            throw;
        }
    }

    /// <summary>An address of the whole internet: not this machine, its network, or one that is kept for something else.</summary>
    public static bool IsPublic(IPAddress a)
    {
        if (a.IsIPv4MappedToIPv6)
            a = a.MapToIPv4();
        byte[] b = a.GetAddressBytes();
        if (a.AddressFamily == AddressFamily.InterNetworkV6)
            return (b[0] & 0xE0) == 0x20                                        // 2000::/3, but not
                   && !(b[0] == 0x20 && b[1] == 0x02)                           // 6to4 (an IPv4 address inside),
                   && !(b[0] == 0x20 && b[1] == 0x01 && b[2] < 2)               // 2001::/23 (Teredo and its like),
                   && !(b[0] == 0x20 && b[1] == 0x01 && b[2] == 0x0D && b[3] == 0xB8)
                   && !(b[0] == 0x3F && b[1] == 0xFF && b[2] < 0x10);           // examples
        return (b[0], b[1], b[2]) switch
        {
            (0 or 10 or 127, _, _) => false,
            (100, >= 64 and < 128, _) => false,
            (169, 254, _) => false,
            (172, >= 16 and < 32, _) => false,
            (192, 0, 0 or 2) => false,
            (192, 88, 99) => false,
            (192, 168, _) => false,
            (198, 18 or 19, _) => false,
            (198, 51, 100) => false,
            (203, 0, 113) => false,
            ( >= 224, _, _) => false,
            _ => true
        };
    }

    public async Task<Fetched> Get(Uri at, bool picture, CancellationToken stop)
    {
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(stop);
        limit.CancelAfter(TimeSpan.FromSeconds(18));    // (the Amstrad gives up after thirty)
        bool mine = false;
        int most = picture ? PictureBytes : PageBytes;
        try
        {
            await _all.WaitAsync(limit.Token);
            mine = true;
            for (int n = 0; ; n++)
            {
                if (at.Scheme != Uri.UriSchemeHttp && at.Scheme != Uri.UriSchemeHttps)
                    throw new PageFault("Only http and https are fetched, not " + at.Scheme + ".");
                if (!at.IsDefaultPort && !_reach.Named(at.Host, at.Port))
                    throw new PageFault("Only the usual ports are fetched from, 80 and 443.");
                using var r = await _web.GetAsync(at, HttpCompletionOption.ResponseHeadersRead, limit.Token);
                if ((int)r.StatusCode is 301 or 302 or 303 or 307 or 308 && r.Headers.Location is { } to)
                {
                    if (n == Redirects)
                        throw new PageFault("It sends one from address to address, without an end.");
                    at = to.IsAbsoluteUri ? to : new Uri(at, to);
                    continue;
                }
                if (r.Content.Headers.ContentLength > most)
                    throw new PageFault($"It is too large: {r.Content.Headers.ContentLength / 1024}K.");
                byte[] body = await Read(r, most, limit.Token);
                string type = r.Content.Headers.ContentType?.ToString() ?? "";
                if (!r.IsSuccessStatusCode && (picture || body.Length == 0 || !type.StartsWith("text/", StringComparison.OrdinalIgnoreCase)))
                    throw new PageFault($"The server says {(int)r.StatusCode} {r.ReasonPhrase}.");
                return new Fetched(at, type, body, (int)r.StatusCode);
            }
        }
        catch (HttpRequestException e)
        {
            throw e.InnerException as PageFault ?? new PageFault(e.HttpRequestError switch
            {
                HttpRequestError.NameResolutionError => "There is no such host.",
                HttpRequestError.SecureConnectionError => "Its certificate is not in order.",
                HttpRequestError.ConnectionError => "It does not answer.",
                _ => "It could not be fetched."
            });
        }
        catch (Exception e) when (e is IOException or InvalidOperationException)
        {
            throw new PageFault("It could not be fetched.");
        }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested)
        {
            throw new PageFault("It took too long.");
        }
        finally
        {
            if (mine)
                _all.Release();
        }
    }

    static async Task<byte[]> Read(HttpResponseMessage r, int most, CancellationToken stop)
    {
        await using var s = await r.Content.ReadAsStreamAsync(stop);
        using var m = new MemoryStream();
        var b = new byte[16384];
        for (int n; (n = await s.ReadAsync(b, stop)) > 0;)
        {
            if (m.Length + n > most)
                throw new PageFault($"It is larger than {most / 1024 / 1024} MB.");
            m.Write(b, 0, n);
        }
        return m.ToArray();
    }
}
