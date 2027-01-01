using System.Collections.Concurrent;
using System.Text;
using LinCPC.Bridge.Desk;
using LinCPC.Fetch;
using Microsoft.AspNetCore.Http.Features;

namespace LinCPC.Bridge.Api;

/// <summary>
/// The PC's screen, for the program pcscreen of LinCPC (plan item 258): GET /api/screen with "Upgrade: lincpc-screen", and when it is
/// answered with 101: to the Amstrad frames, two bytes of length (0: the end, then a line that says why) and pieces (View), each
/// piece with two bytes of length in front; from it a byte 0 for each frame that it has drawn, and what its user does:
/// 'm' steps right, steps down (signed bytes), the buttons; 'c' a letter's first byte and the rest of it, 1 to 4 in all, their number
/// in front; 'k' a key (Special) and 1 control + 2 alt; '^' a letter with CTRL; 'w' clicks of the wheel; 'z' + or -; 'v' a mode; 'i'
/// other colours; 'r' all of it again.
/// </summary>
public static class ScreenApi
{
    static int _open;

    static IResult Say(string text, int status) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    public static void MapScreen(this WebApplication app)
        => app.MapGet("/api/screen", async (Settings o, HttpContext c, ILogger<PcScreen> log, IHostApplicationLifetime life) =>
        {
            if (c.Features.Get<IHttpUpgradeFeature>() is not { IsUpgradableRequest: true } up)
                return Say("This is for the program pcscreen", 400);
            if (Interlocked.Increment(ref _open) > 2)
            {
                Interlocked.Decrement(ref _open);
                return Say("Two look at it already", 503);
            }
            try
            {
                using var pc = PcScreen.Open();
                log.LogInformation("{From} looks at the screen{And}", c.Connection.RemoteIpAddress, o.ScreenOnly ? "" : ", and uses it");
                c.Response.Headers.Upgrade = "lincpc-screen";
                await using var line = await up.UpgradeAsync();
                using var stop = CancellationTokenSource.CreateLinkedTokenSource(c.RequestAborted, life.ApplicationStopping);
                var (frames, bytes, ms) = await Run(pc, line, o.ScreenOnly, stop);
                log.LogInformation("{From} does not look any more: {Frames} frames, {Bytes} bytes, {Each} ms each until they were drawn", c.Connection.RemoteIpAddress, frames, bytes, frames > 0 ? ms / frames : 0);
            }
            catch (ScreenFault e)
            {
                return Say(Letters.Of(e.Message), 503);
            }
            finally
            {
                Interlocked.Decrement(ref _open);
            }
            return Results.Empty;
        }).ForOwn();

    static async Task<(int Frames, long Bytes, long Ms)> Run(PcScreen pc, Stream line, bool only, CancellationTokenSource stop)
    {
        var view = new View(pc.Size.W, pc.Size.H);
        var seen = new byte[pc.Size.W * pc.Size.H * 4];
        object one = new();
        int drawn = 1;                                      // (frames that the Amstrad has asked for)
        using var wake = new SemaphoreSlim(0);
        var sent = new ConcurrentQueue<long>();
        int frames = 0;
        long bytes = 0, took = 0, last = 0;
        var hears = Hear();
        try
        {
            while (!stop.IsCancellationRequested)
            {
                long begun = Environment.TickCount64;
                List<byte[]> pieces;
                try
                {
                    pc.Look(seen);
                }
                catch (ScreenFault e)
                {
                    await line.WriteAsync(Encoding.UTF8.GetBytes("\0\0" + Letters.Of(e.Message) + "\n"), stop.Token);
                    await line.FlushAsync(stop.Token);
                    return (frames, bytes, took);
                }
                lock (one)
                    pieces = view.Frame(seen);
                for (int i = 0; i < pieces.Count;)
                {
                    var f = new List<byte> { 0, 0 };
                    for (; i < pieces.Count && f.Count + pieces[i].Length + 2 < View.Largest; i++)
                        f.AddRange([(byte)pieces[i].Length, (byte)(pieces[i].Length >> 8), .. pieces[i]]);
                    (f[0], f[1]) = ((byte)(f.Count - 2), (byte)(f.Count - 2 >> 8));
                    while (Volatile.Read(ref drawn) < 0)    // (two are on their way: it draws one while the other comes)
                        await wake.WaitAsync(stop.Token);
                    Interlocked.Decrement(ref drawn);
                    sent.Enqueue(Environment.TickCount64);
                    bytes += f.Count;
                    await line.WriteAsync(f.ToArray(), stop.Token);
                    await line.FlushAsync(stop.Token);
                }
                int rest = (int)(begun + (pieces.Count > 0 ? 60 : 120) - Environment.TickCount64);
                if (rest > 0)
                    await wake.WaitAsync(rest, stop.Token); // (what the user does is seen at once)
                while (wake.CurrentCount > 0)
                    await wake.WaitAsync(stop.Token);
            }
        }
        catch (Exception e) when (e is IOException or OperationCanceledException)
        {
        }
        finally
        {
            stop.Cancel();
            await hears.ContinueWith(_ => { }, TaskScheduler.Default);
        }
        return (frames, bytes, took);

        async Task Hear()
        {
            var b = new byte[16];
            async Task<byte[]> Take(int n)
            {
                await line.ReadExactlyAsync(b.AsMemory(0, n), stop.Token);
                return b;
            }
            int buttons = 0;
            try
            {
                for (; ; )
                {
                    switch ((char)(await Take(1))[0])
                    {
                        case '\0':
                            Interlocked.Increment(ref drawn);
                            long now = Environment.TickCount64;
                            if (sent.TryDequeue(out long at))
                                (took, last, frames) = (took + now - Math.Max(at, last), now, frames + 1);
                            break;
                        case 'm':
                            await Take(3);
                            lock (one)
                                view.Go((sbyte)b[0], (sbyte)b[1]);
                            if (only)
                                break;
                            pc.Move(view.X, view.Y);
                            for (int k = 1; k < 3; k++)
                                if (((buttons ^ b[2]) & k) != 0)
                                    pc.Button(k, (b[2] & k) != 0);
                            buttons = b[2] & 3;
                            break;
                        case 'c':
                            int n = Math.Clamp((await Take(1))[0], (byte)1, (byte)4);
                            string s = Encoding.UTF8.GetString(await Take(n), 0, n);
                            if (!only && !char.IsControl(s, 0))
                                pc.Letter(s);
                            break;
                        case 'k':
                            await Take(2);
                            if (!only && Enum.IsDefined((Special)b[0]) && b[0] != 0)
                                pc.Key((Special)b[0], (b[1] & 1) != 0, (b[1] & 2) != 0);
                            break;
                        case '^':
                            await Take(1);
                            if (!only && char.IsAsciiLetter((char)b[0]))
                                pc.Control((char)b[0]);
                            break;
                        case 'w':
                            await Take(1);
                            if (!only)
                                pc.Wheel((sbyte)b[0]);
                            break;
                        case 'z':
                            await Take(1);
                            lock (one)
                                view.Nearer(b[0] == '-' ? -1 : 1);
                            break;
                        case 'v':
                            await Take(1);
                            lock (one)
                                view.Turn(b[0] % 3);
                            break;
                        case 'i':
                            lock (one)
                                view.Colours();
                            break;
                        case 'r':
                            lock (one)
                                view.Again();
                            break;
                        default:
                            throw new IOException("out of step");
                    }
                    wake.Release();
                }
            }
            catch (Exception e) when (e is IOException or OperationCanceledException or ObjectDisposedException)
            {
                stop.Cancel();
            }
        }
    }
}
