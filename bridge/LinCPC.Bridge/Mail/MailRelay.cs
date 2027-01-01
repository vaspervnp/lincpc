using System.Net;
using System.Net.Security;
using System.Net.Sockets;
using System.Security.Cryptography.X509Certificates;
using System.Text;

namespace LinCPC.Bridge.Mail;

/// <summary>
/// Plain IMAP and SMTP for LinCPC's mail, TLS to the real mail service (plan items 81, 103; tools/mailbridge.py does the same).
/// A server with TLS from the start, or plain first and then STARTTLS, which is done here before the Amstrad's commands go through.
/// Its certificate is checked as a browser would.
/// </summary>
public sealed class MailRelay(Settings o, ILogger<MailRelay> log, IHostApplicationLifetime life) : BackgroundService
{
    static readonly TimeSpan Idle = TimeSpan.FromMinutes(10);  // nothing either way: the connection is gone

    protected override async Task ExecuteAsync(CancellationToken stop)
    {
        if (!o.Mail)
            return;
        try
        {
            await Task.WhenAll(Serve("imap", o.ImapPort, o.Imap!, stop), Serve("smtp", o.SmtpPort, o.Smtp!, stop));
        }
        catch (OperationCanceledException)
        {
        }
        catch (SocketException e)   // (the port taken, say: the service stops, and says why)
        {
            log.LogError("The ports for mail cannot be had: {Message}", e.Message);
            Environment.ExitCode = 1;
            life.StopApplication();
        }
    }

    async Task Serve(string kind, int lport, MailServer to, CancellationToken stop)
    {
        var (host, port, tls) = to;
        var ls = new TcpListener(o.Listen, lport);
        if (!OperatingSystem.IsWindows())   // (on Windows it would let another program take the port too)
            ls.Server.SetSocketOption(SocketOptionLevel.Socket, SocketOptionName.ReuseAddress, true);
        ls.Start(4);
        log.LogInformation("{Kind}: {Listen}:{Port} -> {Host}:{Remote} ({Tls})", kind.ToUpperInvariant(),
                           o.Listen, lport, host, port, tls ? "TLS" : "STARTTLS");
        try
        {
            while (true)
            {
                var c = await ls.AcceptTcpClientAsync(stop);
                if (c.Client.RemoteEndPoint is not IPEndPoint from || !Who.Near(from.Address))
                {
                    c.Dispose();
                    continue;
                }
                _ = One(kind, c, host, port, tls, stop);
            }
        }
        finally
        {
            ls.Stop();
        }
    }

    async Task One(string kind, TcpClient c, string host, int port, bool tls, CancellationToken stop)
    {
        string who = (c.Client.RemoteEndPoint as IPEndPoint)?.Address.ToString() ?? "?";
        using (c)
        {
            var cs = c.GetStream();
            TcpClient? up = null;
            Stream s;
            byte[] greet;
            try
            {
                (up, s, greet) = await Upstream(kind, host, port, tls, stop);
            }
            catch (Exception e) when (e is not OperationCanceledException || !stop.IsCancellationRequested)
            {
                string why = e is OperationCanceledException ? "the server did not answer" : e.Message;
                if (!o.Quiet)
                    log.LogWarning("{Kind}: {Who}: {Why}", kind, who, why);
                try
                {
                    await cs.WriteAsync(Encoding.UTF8.GetBytes(
                        (kind == "imap" ? "* BYE the bridge: " : "421 the bridge: ") + why + "\r\n"), stop);
                }
                catch (Exception)
                {
                }
                up?.Dispose();
                return;
            }
            if (!o.Quiet)
                log.LogInformation("{Kind}: {Who} connected", kind, who);
            using (up)
            await using (s)
            {
                try
                {
                    if (greet.Length > 0)
                        await cs.WriteAsync(greet, stop);
                    await Relay(cs, s, stop);
                }
                catch (Exception)   // (either side gone: both are closed)
                {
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
        try
        {
            await up.ConnectAsync(host, port, t.Token);
            Stream ns = up.GetStream();
            var greet = new MemoryStream();
            if (!tls)   // plain first: STARTTLS, then TLS
            {
                if (kind == "smtp")
                {
                    await Lines(ns, greet, l => l.Length < 4 || l[3] != '-', t.Token);
                    await Say(ns, "EHLO bridge\r\n", t.Token);
                    await Lines(ns, null, l => l.Length < 4 || l[3] != '-', t.Token);
                    await Say(ns, "STARTTLS\r\n", t.Token);
                    string ans = await Lines(ns, null, l => l.Length < 4 || l[3] != '-', t.Token);
                    if (!ans.StartsWith("220"))
                        throw new IOException("STARTTLS refused: " + ans.TrimEnd());
                }
                else
                {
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
        }
        catch
        {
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
        while (true)
        {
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
            try
            {
                int n;
                while ((n = await from.ReadAsync(buf, t.Token)) > 0)
                {
                    t.CancelAfter(Idle);
                    await to.WriteAsync(buf.AsMemory(0, n), t.Token);
                }
            }
            finally
            {
                t.Cancel();                 // (one side gone: the other way stops too)
            }
        }
        var a = Pump(c, s);
        var b = Pump(s, c);
        try
        {
            await Task.WhenAll(a, b);
        }
        catch (Exception)
        {
        }
    }
}
