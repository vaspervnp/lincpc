using System.IO.Pipes;
using System.Text;
using LinCPC.Bridge.Shell;
using Microsoft.AspNetCore.Http.Features;

namespace LinCPC.Bridge.Api;

/// <summary>
/// Another machine's terminal for the command ssh of LinCPC (plan item 255): GET /api/ssh?to=user@host:port&amp;w=80&amp;h=24 with
/// "Upgrade: lincpc-terminal", and when it is answered with 101 the connection is the terminal's (Terminal). plain=1: no size is told
/// to the other side, for what has no shell.
/// </summary>
public static class SshApi
{
    const int Most = 8;
    static int _open;

    static IResult Say(string text, int status) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapSsh(this WebApplication app)
        => app.MapGet("/api/ssh", async (string? to, int? w, int? h, int? plain, Ssh ssh, HttpContext c, ILogger<Ssh> log, IHostApplicationLifetime life) =>
        {
            if (Ssh.Program().Length == 0)
                return Say("The PC has no ssh", 503);
            if (ssh.To(to ?? "") is not { } where)
                return Say("The bridge was not told of that machine (--ssh)", 403);
            if (c.Features.Get<IHttpUpgradeFeature>() is not { IsUpgradableRequest: true } up)
                return Say("This is for the command ssh", 400);
            if (Interlocked.Increment(ref _open) > Most)
            {
                Interlocked.Decrement(ref _open);
                return Say("Too many connections at once", 503);
            }
            try
            {
                string name = Ssh.NewPipe();
                await using var pipe = new NamedPipeServerStream(name, PipeDirection.InOut, 1, PipeTransmissionMode.Byte, PipeOptions.Asynchronous | PipeOptions.CurrentUserOnly);
                int columns = Math.Clamp(w ?? 80, 20, 132), rows = Math.Clamp(h ?? 24, 4, 50);
                using var p = ssh.Start(where.Host, where.Port, columns, rows, plain == 1, name);
                log.LogInformation("{From}: ssh to {Host}", c.Connection.RemoteIpAddress, where.Host);
                c.Response.Headers.Upgrade = "lincpc-terminal";
                await using var line = await up.UpgradeAsync();
                using var stop = CancellationTokenSource.CreateLinkedTokenSource(c.RequestAborted, life.ApplicationStopping);
                await new Terminal(line, p, pipe, columns, rows).Run(stop.Token);
            }
            finally
            {
                Interlocked.Decrement(ref _open);
            }
            return Results.Empty;
        }).ForOwn();
}
