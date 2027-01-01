using System.Text;
using LinCPC.Bridge.Assistant;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Api;

/// <summary>
/// The assistant, for the program of that name on the desktop and the command ask (plan item 256). GET models: a line for each that
/// can be asked. POST new?m=1&amp;a=0: a conversation with that one, a=1 about SuperBASIC; its number, and who it is with. POST
/// say?c=NUMBER, the question in the body (behind a byte of 0 a file's text): the answer as it comes, in the letters of the Amstrad,
/// with a 1 now and then while nothing else does, 3 and 4 around a program, and at its end a 2 and why it ended, nothing if as it should.
/// </summary>
public static class AssistantApi
{
    const int Most = 60_000;

    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    static async Task<IResult> Or(Func<Task<IResult>> f)
    {
        try
        {
            return await f();
        }
        catch (ModelFault e)
        {
            return Say(Letters.Of(e.Message), 503);
        }
    }

    public static void MapAssistant(this WebApplication app)
    {
        var g = app.MapGroup("/api/assistant").ForOwn();
        g.MapGet("/models", (Talks talks, HttpContext c) => Or(async () =>
            Say(string.Join('\n', (await talks.Choice(c.RequestAborted)).Select(x => $"{x.M.Name}\t{Letters.Of(x.Model)}{(x.M.Here ? "\there" : "")}").Append("end")))));

        g.MapPost("/new", (Talks talks, int? m, int? a, HttpContext c) => Or(async () =>
        {
            var (id, t) = await talks.New(m ?? 0, a ?? 0, c.RequestAborted);
            return Say($"{id}\n{t.With.Name}\n{Letters.Of(t.Model)}");
        }));

        g.MapPost("/say", async (Talks talks, string? c, HttpContext x, ILogger<Talks> log) =>
        {
            if (talks.Find(c) is not { } t)
                return Say("The bridge has forgotten this: begin a new one", 404);
            using var all = new MemoryStream();
            await x.Request.Body.CopyToAsync(all, x.RequestAborted);
            if (all.Length is 0 or > Most)
                return Say(all.Length == 0 ? "There is no question" : "That is too long to ask", 400);
            string[] part = Encoding.UTF8.GetString(all.ToArray()).Split('\0', 2);
            string question = part.Length == 1 ? part[0].Trim() : $"{part[0].Trim()}\n\nThe file:\n```\n{part[1].TrimEnd()}\n```";
            x.Response.ContentType = "text/plain; charset=utf-8";
            var to = x.Response.Body;
            string why = "";
            using var stop = CancellationTokenSource.CreateLinkedTokenSource(x.RequestAborted);
            var answer = talks.Ask(t, question, stop.Token).GetAsyncEnumerator(stop.Token);
            try
            {
                Task<bool>? next = null;
                for (long quiet = Environment.TickCount64; ;)
                {
                    next ??= answer.MoveNextAsync().AsTask();
                    if (await Task.WhenAny(next, Task.Delay(1000, stop.Token)) != next)
                    {
                        await to.WriteAsync("\x01"u8.ToArray(), stop.Token);
                        await to.FlushAsync(stop.Token);
                        quiet = Environment.TickCount64;
                        continue;
                    }
                    if (!await next)
                        break;
                    next = null;
                    string s = answer.Current;
                    if (s.Length == 0 && Environment.TickCount64 - quiet < 1000)
                        continue;
                    await to.WriteAsync(s.Length == 0 ? "\x01"u8.ToArray() : Encoding.UTF8.GetBytes(s), stop.Token);
                    await to.FlushAsync(stop.Token);
                    quiet = Environment.TickCount64;
                }
            }
            catch (ModelFault e)
            {
                why = Letters.Of(e.Message);
            }
            catch (Exception e) when (e is HttpRequestException or IOException or System.Text.Json.JsonException or InvalidOperationException && !x.RequestAborted.IsCancellationRequested)
            {
                log.LogWarning("The assistant: {Message}", e.Message);
                why = "The answer broke off";
            }
            catch (OperationCanceledException)
            {
                return Results.Empty;                       // (nobody reads any more)
            }
            finally
            {
                stop.Cancel();
                try
                {
                    await answer.DisposeAsync();
                }
                catch (Exception e) when (e is NotSupportedException or OperationCanceledException or IOException or HttpRequestException)
                {
                }
            }
            await to.WriteAsync(Encoding.UTF8.GetBytes("\x02" + why + "\n"), x.RequestAborted);
            return Results.Empty;
        });
    }
}
