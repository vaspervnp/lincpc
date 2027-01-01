using System.Net;
using System.Net.Http.Headers;
using System.Net.Sockets;
using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Live;

/// <summary>
/// The way out of one person's pages in the browser: a proxy on this machine that Chromium is told to use for all it
/// asks for. What a page's programs want is not looked at one by one: they can go where PageFetch goes, that is to the
/// public internet at the usual ports, and nowhere else, whatever name, redirect or program leads there, because the
/// address is looked at here, where the connection is made. And so many bytes, no more.
/// </summary>
public sealed class LiveGate : IDisposable
{
    const int AtOnce = 48, HeadBytes = 64 * 1024;

    readonly TcpListener _door = new(IPAddress.Loopback, 0);
    readonly CancellationTokenSource _end = new();
    readonly SemaphoreSlim _some = new(AtOnce);
    readonly HttpMessageInvoker _plain;
    readonly Reach _reach;
    long _left;
    volatile string? _fault;

    public int Port { get; }
    public bool Full => Interlocked.Read(ref _left) <= 0;
    /// <summary>Why something was not let out, the last of it since this was asked last.</summary>
    public string? Fault => Interlocked.Exchange(ref _fault, null);

    public LiveGate(Reach reach)
    {
        _reach = reach;
        _plain = new HttpMessageInvoker(new SocketsHttpHandler
        {
            AllowAutoRedirect = false, UseCookies = false, UseProxy = false, ActivityHeadersPropagator = null, ConnectTimeout = TimeSpan.FromSeconds(6), MaxConnectionsPerServer = 6,
            PooledConnectionIdleTimeout = TimeSpan.FromSeconds(20),
            ConnectCallback = async (c, stop) => new NetworkStream(await PageFetch.Open(c.DnsEndPoint.Host, c.DnsEndPoint.Port, _reach, stop), ownsSocket: true)
        });
        _door.Start(64);
        Port = ((IPEndPoint)_door.LocalEndpoint).Port;
        _ = Serve();
    }

    /// <summary>From now on so many bytes come in.</summary>
    public void Allow(long bytes) => Interlocked.Exchange(ref _left, bytes);

    async Task Serve()
    {
        try
        {
            while (true)
            {
                var s = await _door.AcceptSocketAsync(_end.Token);
                _ = One(s);
            }
        }
        catch (Exception e) when (e is OperationCanceledException or SocketException or ObjectDisposedException)
        {
        }
    }

    async Task One(Socket s)
    {
        using var client = new NetworkStream(s, ownsSocket: true);
        try
        {
            if (!await _some.WaitAsync(TimeSpan.FromSeconds(10), _end.Token))
                return;
        }
        catch (Exception e) when (e is OperationCanceledException or ObjectDisposedException)
        {
            return;
        }
        try
        {
            s.NoDelay = true;
            var (head, more) = await Head(client);
            if (head.Length == 0)
                return;
            string[] first = head[0].Split(' ');
            if (first.Length != 3)
                return;
            if (first[0] == "CONNECT")
                await Tunnel(client, first[1], more);
            else
                await Plain(client, first[0], first[1], head, more);
        }
        catch (Exception e) when (e is IOException or SocketException or OperationCanceledException or ObjectDisposedException or HttpRequestException or PageFault or FormatException or InvalidOperationException)
        {
            // no answer: one from here would pass for one of the server's
            if ((e as PageFault ?? e.InnerException as PageFault) is { } why)
                _fault = why.Message;
        }
        finally
        {
            try
            {
                _some.Release();
            }
            catch (ObjectDisposedException)
            {
            }
        }
    }

    async Task<(string[] Lines, byte[] More)> Head(NetworkStream client)
    {
        var b = new byte[HeadBytes];
        int n = 0;
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(_end.Token);
        limit.CancelAfter(TimeSpan.FromSeconds(60));
        while (true)
        {
            int end = b.AsSpan(0, n).IndexOf("\r\n\r\n"u8);
            if (end >= 0)
                return (Encoding.Latin1.GetString(b, 0, end).Split("\r\n"), b[(end + 4)..n]);
            int got = n == b.Length ? 0 : await client.ReadAsync(b.AsMemory(n), limit.Token);
            if (got == 0)
                return ([], []);
            n += got;
        }
    }

    bool Usual(string host, int port) => port is 80 or 443 || _reach.Named(host, port);

    async Task Tunnel(NetworkStream client, string to, byte[] more)     // https, and what speaks both ways
    {
        int colon = to.LastIndexOf(':');
        int port = int.Parse(to[(colon + 1)..]);
        if (colon < 1 || !Usual(to[..colon], port))
            throw new PageFault("Only the usual ports are read from here.");
        using var s = await PageFetch.Open(to[..colon], port, _reach, _end.Token);
        using var server = new NetworkStream(s, ownsSocket: false);
        await client.WriteAsync("HTTP/1.1 200 There\r\n\r\n"u8.ToArray(), _end.Token);
        if (more.Length > 0)
            await server.WriteAsync(more, _end.Token);
        using var done = CancellationTokenSource.CreateLinkedTokenSource(_end.Token);
        var a = Pass(client, server, false, done.Token);
        var b = Pass(server, client, true, done.Token);
        await Task.WhenAny(a, b);
        done.CancelAfter(TimeSpan.FromSeconds(3));                      // (what is still under way the other way)
        await Task.WhenAll(a, b);
    }

    async Task Pass(NetworkStream from, NetworkStream to, bool counted, CancellationToken stop)
    {
        var b = new byte[16384];
        try
        {
            for (int n; (n = await from.ReadAsync(b, stop)) > 0;)
            {
                if (counted && Interlocked.Add(ref _left, -n) < 0)
                    return;
                await to.WriteAsync(b.AsMemory(0, n), stop);
            }
            to.Socket.Shutdown(SocketShutdown.Send);
        }
        catch (Exception e) when (e is IOException or OperationCanceledException or SocketException or ObjectDisposedException)
        {
        }
    }

    static readonly HashSet<string> OfTheWay = new(StringComparer.OrdinalIgnoreCase)
    {
        "Connection", "Proxy-Connection", "Keep-Alive", "Proxy-Authorization", "Proxy-Authenticate", "TE", "Trailer", "Transfer-Encoding", "Upgrade"
    };

    async Task Plain(NetworkStream client, string method, string address, string[] head, byte[] more)     // http: one request, its answer, the end
    {
        if (!Uri.TryCreate(address, UriKind.Absolute, out var u) || u.Scheme != Uri.UriSchemeHttp)
            throw new FormatException(address);
        if (!Usual(u.Host, u.Port))
            throw new PageFault("Only the usual ports are read from here.");
        using var q = new HttpRequestMessage(new HttpMethod(method), u) { Version = HttpVersion.Version11 };
        long length = 0;
        var of = new List<(string, string)>();
        foreach (string l in head.Skip(1))
        {
            int c = l.IndexOf(':');
            if (c < 1)
                continue;
            string name = l[..c].Trim(), value = l[(c + 1)..].Trim();
            if (name.Equals("Transfer-Encoding", StringComparison.OrdinalIgnoreCase))
                throw new PageFault("A request of no known length.");
            if (name.Equals("Content-Length", StringComparison.OrdinalIgnoreCase))
                length = long.Parse(value);
            else if (!OfTheWay.Contains(name) && !q.Headers.TryAddWithoutValidation(name, value))
                of.Add((name, value));
        }
        if (length > 8 << 20 || more.Length > length)
            throw new PageFault("Too much is sent.");
        if (length > 0)
        {
            var body = new byte[length];
            more.CopyTo(body, 0);
            await client.ReadExactlyAsync(body.AsMemory(more.Length), _end.Token);
            q.Content = new ByteArrayContent(body);
            foreach (var (name, value) in of)
                q.Content.Headers.TryAddWithoutValidation(name, value);
        }
        using var r = await _plain.SendAsync(q, _end.Token);
        var s = new StringBuilder($"HTTP/1.1 {(int)r.StatusCode} {r.ReasonPhrase}\r\n");
        foreach (var (name, values) in r.Headers.NonValidated.Concat(r.Content.Headers.NonValidated))
            if (!OfTheWay.Contains(name) && !name.Equals("Content-Length", StringComparison.OrdinalIgnoreCase))
                foreach (string v in values)
                    s.Append(name).Append(": ").Append(v).Append("\r\n");
        s.Append("Connection: close\r\n\r\n");                          // (so no second request comes this way)
        await client.WriteAsync(Encoding.Latin1.GetBytes(s.ToString()), _end.Token);
        await using var from = await r.Content.ReadAsStreamAsync(_end.Token);
        var b = new byte[16384];
        for (int n; (n = await from.ReadAsync(b, _end.Token)) > 0;)
        {
            if (Interlocked.Add(ref _left, -n) < 0)
                return;
            await client.WriteAsync(b.AsMemory(0, n), _end.Token);
        }
        client.Socket.Shutdown(SocketShutdown.Send);
    }

    public void Dispose()
    {
        _end.Cancel();
        _door.Dispose();
        _plain.Dispose();
    }
}
