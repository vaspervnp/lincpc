// mailbridge - plain IMAP and SMTP for LinCPC's mail, TLS to the real mail service (plan items 81, 103).
//
// The M4 Board has no TLS, and mail services take nothing else. This runs on a PC and forwards every
// connection that LinCPC's `mail` makes to it, as tools/mailbridge.py does:
//
//     mailbridge gmail                                   the presets: gmail, outlook, yahoo, icloud
//     mailbridge imap.example.com smtp.example.com:587
//
//     IMAP: 127.0.0.1:1143 -> imap.gmail.com:993 (TLS)
//     SMTP: 127.0.0.1:1025 -> smtp.gmail.com:465 (TLS)
//
// A port of 993 or 465 is TLS from the start; any other is plain first, then STARTTLS, which the
// bridge does itself before it lets the CPC's commands through (--imap-mode, --smtp-mode say which).
// The server's certificate is checked as a browser would (--insecure: not checked, --cafile FILE:
// against the certificates of that file).
//
// With no arguments it takes them from mailbridge.conf beside it (one or more a line, # comments):
// that is how the Windows service the installer makes is set. It listens on 127.0.0.1 (the 1984
// emulator on the same PC reaches it there); a real CPC on the network needs --listen 0.0.0.0, and
// then anyone on that network can use the bridge, with the password in the clear between the CPC
// and this PC, as on any plain connection: keep that to a home network.
using System.Net;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Cryptography.X509Certificates;
using System.Text;
using Microsoft.Extensions.DependencyInjection;
using Microsoft.Extensions.Hosting;
using Microsoft.Extensions.Logging;

namespace MailBridge;

sealed class Options
{
    public static readonly Dictionary<string, (string Imap, string Smtp)> Presets = new()
    {
        ["gmail"] = ("imap.gmail.com:993", "smtp.gmail.com:465"),
        ["outlook"] = ("outlook.office365.com:993", "smtp-mail.outlook.com:587"),
        ["yahoo"] = ("imap.mail.yahoo.com:993", "smtp.mail.yahoo.com:465"),
        ["icloud"] = ("imap.mail.me.com:993", "smtp.mail.me.com:587"),
    };

    public string Listen = "127.0.0.1";
    public int ImapPort = 1143, SmtpPort = 1025;
    public string ImapHost = "", SmtpHost = "";
    public int ImapRemote, SmtpRemote;
    public bool ImapTls, SmtpTls, Insecure, Quiet;
    public X509Certificate2Collection? Ca;

    public const string Usage =
        "usage: mailbridge IMAP[:port] SMTP[:port] | gmail | outlook | yahoo | icloud\n" +
        "         [--listen ADDRESS] [--imap-port N] [--smtp-port N] [--imap-mode tls|starttls]\n" +
        "         [--smtp-mode tls|starttls] [--insecure] [--cafile FILE] [--quiet]\n" +
        "With no arguments, they come from mailbridge.conf beside the program.";

    public static string[] FromFile(string path) =>
        File.ReadAllLines(path)
            .Select(l => l.Split('#')[0])
            .SelectMany(l => l.Split((char[]?)null, StringSplitOptions.RemoveEmptyEntries))
            .ToArray();

    static (string, int) HostPort(string s, int dflt)
    {
        int i = s.LastIndexOf(':');
        return i > 0 ? (s[..i], int.Parse(s[(i + 1)..])) : (s, dflt);
    }

    public static Options Parse(string[] a)
    {
        var o = new Options();
        var pos = new List<string>();
        string? imode = null, smode = null, cafile = null;
        for (int i = 0; i < a.Length; i++) {
            string Next() => i + 1 < a.Length ? a[++i] : throw new ArgumentException(a[i] + " needs a value");
            switch (a[i]) {
            case "--listen": o.Listen = Next(); break;
            case "--imap-port": o.ImapPort = int.Parse(Next()); break;
            case "--smtp-port": o.SmtpPort = int.Parse(Next()); break;
            case "--imap-mode": imode = Next(); break;
            case "--smtp-mode": smode = Next(); break;
            case "--cafile": cafile = Next(); break;
            case "--insecure": o.Insecure = true; break;
            case "--quiet": o.Quiet = true; break;
            default:
                if (a[i].StartsWith('-'))
                    throw new ArgumentException("unknown option " + a[i]);
                pos.Add(a[i]);
                break;
            }
        }
        if (pos.Count == 1 && Presets.TryGetValue(pos[0].ToLowerInvariant(), out var p))
            pos = [p.Imap, p.Smtp];
        if (pos.Count != 2)
            throw new ArgumentException(pos.Count == 0 ? "the IMAP and SMTP servers are missing"
                                        : pos.Count == 1 ? "the SMTP server is missing (or use a preset)"
                                        : "too many servers");
        (o.ImapHost, o.ImapRemote) = HostPort(pos[0], 993);
        (o.SmtpHost, o.SmtpRemote) = HostPort(pos[1], 465);
        foreach (var m in new[] { imode, smode })
            if (m is not null and not "tls" and not "starttls")
                throw new ArgumentException("a mode is tls or starttls, not " + m);
        o.ImapTls = imode != null ? imode == "tls" : o.ImapRemote == 993;
        o.SmtpTls = smode != null ? smode == "tls" : o.SmtpRemote == 465;
        if (cafile != null) {
            o.Ca = new X509Certificate2Collection();
            o.Ca.ImportFromPemFile(cafile);
        }
        IPAddress.Parse(o.Listen);
        return o;
    }
}

static class Program
{
    static int Main(string[] args)
    {
        Options o;
        try {
            if (args.Length == 1 && args[0] is "-h" or "--help" or "/?") {
                Console.WriteLine(Options.Usage);
                return 0;
            }
            if (args.Length == 0) {
                string conf = Path.Combine(AppContext.BaseDirectory, "mailbridge.conf");
                if (!File.Exists(conf)) {
                    Console.Error.WriteLine(Options.Usage);
                    return 2;
                }
                args = Options.FromFile(conf);
            }
            o = Options.Parse(args);
        } catch (Exception e) when (e is ArgumentException or FormatException or IOException
                                    or System.Security.Cryptography.CryptographicException) {
            Console.Error.WriteLine("mailbridge: " + e.Message);
            Console.Error.WriteLine(Options.Usage);
            return 2;
        }
        var b = Host.CreateApplicationBuilder();
        b.Services.AddWindowsService(s => s.ServiceName = "MailBridge");
        b.Logging.ClearProviders();
        b.Logging.AddSimpleConsole(c => { c.SingleLine = true; c.IncludeScopes = false; });
        if (OperatingSystem.IsWindows())
            EventLog(b.Logging);
        b.Logging.AddFilter("Microsoft", LogLevel.Warning);
        b.Services.AddSingleton(o);
        b.Services.AddHostedService<Bridge>();
        b.Build().Run();
        return Environment.ExitCode;
    }

    [System.Runtime.Versioning.SupportedOSPlatform("windows")]
    static void EventLog(ILoggingBuilder l) => l.AddEventLog(e => e.SourceName = "MailBridge");   // (Windows' Event Viewer)
}

sealed class Bridge(Options o, ILogger<Bridge> log, IHostApplicationLifetime life) : BackgroundService
{
    static readonly TimeSpan Idle = TimeSpan.FromMinutes(10);  // nothing either way: the connection is gone

    protected override async Task ExecuteAsync(CancellationToken stop)
    {
        try {
            await Task.WhenAll(Serve("imap", o.ImapPort, o.ImapHost, o.ImapRemote, o.ImapTls, stop),
                               Serve("smtp", o.SmtpPort, o.SmtpHost, o.SmtpRemote, o.SmtpTls, stop));
        } catch (OperationCanceledException) {
        } catch (SocketException e) {   // (the port taken, say: the service stops, and says why)
            log.LogError("mailbridge cannot listen: {Message}", e.Message);
            Environment.ExitCode = 1;
            life.StopApplication();
        }
    }

    async Task Serve(string kind, int lport, string host, int port, bool tls, CancellationToken stop)
    {
        var ls = new TcpListener(IPAddress.Parse(o.Listen), lport);
        if (!OperatingSystem.IsWindows())   // (on Windows it would let another program take the port too)
            ls.Server.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.ReuseAddress, true);
        ls.Start(4);
        log.LogInformation("{Kind}: {Listen}:{Port} -> {Host}:{Remote} ({Tls})", kind.ToUpperInvariant(),
                           o.Listen, lport, host, port, tls ? "TLS" : "STARTTLS");
        try {
            while (true) {
                var c = await ls.AcceptTcpClientAsync(stop);
                _ = One(kind, c, host, port, tls, stop);
            }
        } finally {
            ls.Stop();
        }
    }

    async Task One(string kind, TcpClient c, string host, int port, bool tls, CancellationToken stop)
    {
        string who = (c.Client.RemoteEndPoint as IPEndPoint)?.Address.ToString() ?? "?";
        using (c) {
            var cs = c.GetStream();
            TcpClient? up = null;
            Stream s;
            byte[] greet;
            try {
                (up, s, greet) = await Upstream(kind, host, port, tls, stop);
            } catch (Exception e) when (e is not OperationCanceledException || !stop.IsCancellationRequested) {
                string why = e is OperationCanceledException ? "the server did not answer" : e.Message;
                if (!o.Quiet)
                    log.LogWarning("{Kind}: {Who}: {Why}", kind, who, why);
                try {
                    await cs.WriteAsync(Encoding.UTF8.GetBytes(
                        (kind == "imap" ? "* BYE mailbridge: " : "421 mailbridge: ") + why + "\r\n"), stop);
                } catch (Exception) {
                }
                up?.Dispose();
                return;
            }
            if (!o.Quiet)
                log.LogInformation("{Kind}: {Who} connected", kind, who);
            using (up)
            await using (s) {
                try {
                    if (greet.Length > 0)
                        await cs.WriteAsync(greet, stop);
                    await Relay(cs, s, stop);
                } catch (Exception) {   // (either side gone: both are closed)
                }
            }
        }
    }

    // The service: TLS up, and the greeting the client is to see (empty with TLS from the start:
    // the server's own comes through the relay)
    async Task<(TcpClient, Stream, byte[])> Upstream(string kind, string host, int port, bool tls, CancellationToken stop)
    {
        using var t = CancellationTokenSource.CreateLinkedTokenSource(stop);
        t.CancelAfter(TimeSpan.FromSeconds(30));
        var up = new TcpClient();
        try {
            await up.ConnectAsync(host, port, t.Token);
            Stream ns = up.GetStream();
            var greet = new MemoryStream();
            if (!tls) {                     // plain first: STARTTLS, then TLS
                if (kind == "smtp") {
                    await Lines(ns, greet, l => l.Length < 4 || l[3] != '-', t.Token);
                    await Say(ns, "EHLO mailbridge\r\n", t.Token);
                    await Lines(ns, null, l => l.Length < 4 || l[3] != '-', t.Token);
                    await Say(ns, "STARTTLS\r\n", t.Token);
                    string ans = await Lines(ns, null, l => l.Length < 4 || l[3] != '-', t.Token);
                    if (!ans.StartsWith("220"))
                        throw new IOException("STARTTLS refused: " + ans.TrimEnd());
                } else {
                    await Lines(ns, greet, _ => true, t.Token);
                    await Say(ns, "b0 STARTTLS\r\n", t.Token);
                    string ans = await Lines(ns, null, l => l.StartsWith("b0 "), t.Token);
                    if (!ans.StartsWith("b0 OK"))
                        throw new IOException("STARTTLS refused: " + ans.TrimEnd());
                }
            }
            var ssl = new SslStream(ns, false, Check);
            await ssl.AuthenticateAsClientAsync(new SslClientAuthenticationOptions { TargetHost = host }, t.Token);
            return (up, ssl, greet.ToArray());
        } catch {
            up.Dispose();
            throw;
        }
    }

    static Task Say(Stream s, string line, CancellationToken ct) => s.WriteAsync(Encoding.ASCII.GetBytes(line), ct).AsTask();

    // The server's lines until done(line) says the answer is over: the last one. A byte at a time,
    // since nothing more may be read: TLS starts right after.
    static async Task<string> Lines(Stream s, MemoryStream? keep, Func<string, bool> done, CancellationToken ct)
    {
        var b = new byte[1];
        var line = new MemoryStream();
        while (true) {
            if (await s.ReadAsync(b, ct) == 0)
                throw new IOException("the server closed the connection");
            line.WriteByte(b[0]);
            if (b[0] != '\n')
                continue;
            keep?.Write(line.GetBuffer(), 0, (int)line.Length);
            string l = Encoding.Latin1.GetString(line.GetBuffer(), 0, (int)line.Length);
            line.SetLength(0);
            if (done(l))
                return l;
        }
    }

    bool Check(object sender, X509Certificate? cert, X509Chain? chain, SslPolicyErrors errors)
    {
        if (o.Insecure || errors == SslPolicyErrors.None)
            return true;
        if (o.Ca == null || cert == null || (errors & SslPolicyErrors.RemoteCertificateNotAvailable) != 0
            || (errors & SslPolicyErrors.RemoteCertificateNameMismatch) != 0)
            return false;
        using var ch = new X509Chain();     // the chain again, against the --cafile's certificates
        ch.ChainPolicy.TrustMode = X509ChainTrustMode.CustomRootTrust;
        ch.ChainPolicy.CustomTrustStore.AddRange(o.Ca);
        ch.ChainPolicy.RevocationMode = X509RevocationMode.NoCheck;
        return ch.Build(cert as X509Certificate2 ?? X509CertificateLoader.LoadCertificate(cert.GetRawCertData()));
    }

    // Both ways at once (SslStream takes one reader and one writer together); ten minutes of
    // nothing either way ends it, and so does either side closing
    static async Task Relay(Stream c, Stream s, CancellationToken stop)
    {
        using var t = CancellationTokenSource.CreateLinkedTokenSource(stop);
        t.CancelAfter(Idle);
        async Task Pump(Stream from, Stream to)
        {
            var buf = new byte[4096];
            try {
                int n;
                while ((n = await from.ReadAsync(buf, t.Token)) > 0) {
                    t.CancelAfter(Idle);
                    await to.WriteAsync(buf.AsMemory(0, n), t.Token);
                }
            } finally {
                t.Cancel();                 // (one side gone: the other way stops too)
            }
        }
        var a = Pump(c, s);
        var b = Pump(s, c);
        try {
            await Task.WhenAll(a, b);
        } catch (Exception) {
        }
    }
}
