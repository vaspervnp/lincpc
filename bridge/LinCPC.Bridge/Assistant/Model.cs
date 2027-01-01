using System.Diagnostics;
using System.Net.Http.Headers;
using System.Net.Http.Json;
using System.Runtime.CompilerServices;
using System.Text;
using System.Text.Json;
using System.Text.Json.Nodes;

namespace LinCPC.Bridge.Assistant;

/// <summary>Why there is no answer: a line for the person at the Amstrad.</summary>
public sealed class ModelFault(string why) : Exception(why);

/// <summary>A piece of an answer: text, or "" while the model thinks.</summary>
public readonly record struct Piece(string Text);

/// <summary>A question or an answer. Kept: an answer's own blocks, which Claude wants back unchanged.</summary>
public sealed record Said(bool Mine, string Text, JsonArray? Kept = null);

/// <summary>A place where models answer: a program on this PC (Ollama, LM Studio), a server like them, or Claude.</summary>
public abstract class Model
{
    public abstract string Name { get; }

    /// <summary>It runs on this PC: nothing that is asked leaves it.</summary>
    public virtual bool Here => false;

    /// <summary>So many letters of a conversation it is given; what was said before them is left out.</summary>
    public virtual int Most => 400_000;
    public abstract Task<List<string>> Models(CancellationToken stop);

    /// <summary>The answer, as it comes. ended is told how it came to its end: null as it should, else in words; and what is to be kept.</summary>
    public abstract IAsyncEnumerable<Piece> Answer(string model, string system, IReadOnlyList<Said> said, Action<string?, JsonArray?> ended, CancellationToken stop);

    protected static readonly HttpClient Web = new(new SocketsHttpHandler
    {
        ActivityHeadersPropagator = null,
        ConnectTimeout = TimeSpan.FromSeconds(10),
        AllowAutoRedirect = false,
        PooledConnectionLifetime = TimeSpan.FromMinutes(5)
    })
    {
        Timeout = Timeout.InfiniteTimeSpan
    };

    /// <summary>The data lines of a stream of events.</summary>
    protected static async IAsyncEnumerable<JsonNode> Events(HttpResponseMessage r, [EnumeratorCancellation] CancellationToken stop)
    {
        using var lines = new StreamReader(await r.Content.ReadAsStreamAsync(stop), Encoding.UTF8);
        while (await lines.ReadLineAsync(stop) is { } l)
        {
            if (!l.StartsWith("data:"))
                continue;
            string data = l[5..].Trim();
            if (data == "[DONE]")
                yield break;
            JsonNode? n = null;
            try
            {
                n = JsonNode.Parse(data);
            }
            catch (JsonException)
            {
            }
            if (n != null)
                yield return n;
        }
    }

    protected static string? Text(JsonNode? n) => n is JsonValue v && v.TryGetValue(out string? s) ? s : null;

    /// <summary>What a server says went wrong: {"error": {"message": ...}} or {"error": "..."}.</summary>
    protected static async Task<string> Wrong(HttpResponseMessage r, CancellationToken stop)
    {
        string t = await r.Content.ReadAsStringAsync(stop);
        try
        {
            var e = JsonNode.Parse(t)?["error"];
            return Text(e) ?? Text(e?["message"]) ?? $"it says {(int)r.StatusCode}";
        }
        catch (Exception e) when (e is JsonException or InvalidOperationException)
        {
            return $"it says {(int)r.StatusCode}";
        }
    }
}

/// <summary>
/// A program that answers as Ollama and LM Studio do, by the paths /v1/models and /v1/chat/completions. On this PC as a rule, with a
/// model that runs on it: no account, no cost, and nothing that is asked goes out.
/// </summary>
public sealed class LocalModel(string name, string address, string key) : Model
{
    public override string Name => name;
    public override bool Here => Uri.TryCreate(address, UriKind.Absolute, out var u) && u.IsLoopback;
    public override int Most => 12_000;                     // (Ollama gives a model 4,096 tokens where nobody says otherwise)

    HttpRequestMessage Ask(HttpMethod how, string path, HttpContent? body = null)
    {
        var q = new HttpRequestMessage(how, address.TrimEnd('/') + path) { Content = body };
        if (key.Length > 0)
            q.Headers.Authorization = new AuthenticationHeaderValue("Bearer", key);
        return q;
    }

    async Task<HttpResponseMessage> Send(HttpRequestMessage q, CancellationToken stop)
    {
        try
        {
            return await Web.SendAsync(q, HttpCompletionOption.ResponseHeadersRead, stop);
        }
        catch (HttpRequestException)
        {
            throw new ModelFault($"{name} does not answer on the PC: is it started?");
        }
    }

    public override async Task<List<string>> Models(CancellationToken stop)
    {
        using var late = CancellationTokenSource.CreateLinkedTokenSource(stop);
        late.CancelAfter(TimeSpan.FromSeconds(10));
        try
        {
            using var r = await Send(Ask(HttpMethod.Get, "/models"), late.Token);
            if (!r.IsSuccessStatusCode)
                throw new ModelFault($"{name}: {await Wrong(r, late.Token)}");
            var all = (await r.Content.ReadFromJsonAsync<JsonNode>(late.Token))?["data"] as JsonArray;
            return [.. (all ?? []).Select(m => Text(m?["id"])).OfType<string>().Where(m => !m.Contains("embed", StringComparison.OrdinalIgnoreCase))];
        }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested)
        {
            throw new ModelFault($"{name} does not answer on the PC: is it started?");
        }
        catch (JsonException)
        {
            throw new ModelFault($"What answers for {name} is something else");
        }
    }

    public override async IAsyncEnumerable<Piece> Answer(string model, string system, IReadOnlyList<Said> said, Action<string?, JsonArray?> ended, [EnumeratorCancellation] CancellationToken stop)
    {
        var all = new JsonArray { new JsonObject { ["role"] = "system", ["content"] = system } };
        foreach (var s in said)
            all.Add(new JsonObject { ["role"] = s.Mine ? "assistant" : "user", ["content"] = s.Text });
        using var r = await Send(Ask(HttpMethod.Post, "/chat/completions", JsonContent.Create(new JsonObject { ["model"] = model, ["messages"] = all, ["stream"] = true })), stop);
        if (!r.IsSuccessStatusCode)
            throw new ModelFault($"{name}: {await Wrong(r, stop)}");
        string? end = null;
        await foreach (var e in Events(r, stop))
        {
            if (e["error"] is { } bad)
                throw new ModelFault($"{name}: {Text(bad) ?? Text(bad["message"]) ?? "something went wrong"}");
            var c = (e["choices"] as JsonArray)?.FirstOrDefault();
            if (c == null)
                continue;
            yield return new Piece(Text(c["delta"]?["content"]) ?? "");     // (what it thinks comes as another field: "" here)
            end = Text(c["finish_reason"]) ?? end;
        }
        if (end == null)
            throw new ModelFault("The answer broke off");
        ended(end == "length" ? "It had no room for more: ask it to go on" : null, null);
    }
}

/// <summary>Claude, by Anthropic's Messages API. What is asked goes to Anthropic, and costs what its price list says.</summary>
public sealed class ClaudeModel(string key, string address = "https://api.anthropic.com") : Model
{
    public const string Usual = "claude-opus-5-6";
    public override string Name => "Claude";

    HttpRequestMessage Ask(HttpMethod how, string path, HttpContent? body = null)
    {
        var q = new HttpRequestMessage(how, address + path) { Content = body };
        q.Headers.Add("anthropic-version", "2026-10-21");
        if (key.Length > 0)
            q.Headers.Add("x-api-key", key);
        else if (Token() is { Length: > 0 } t)
            q.Headers.Authorization = new AuthenticationHeaderValue("Bearer", t);
        else
            throw new ModelFault("The PC has no key for Claude: bridge/README.md");
        return q;
    }

    /// <summary>Of "ant auth login", if that was done on this PC: a token for a short while.</summary>
    static string? Token()
    {
        try
        {
            using var p = Process.Start(new ProcessStartInfo("ant", ["auth", "print-credentials", "--access-token"]) { RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true });
            string t = p!.StandardOutput.ReadToEnd().Trim();
            return p.WaitForExit(10_000) && p.ExitCode == 0 ? t : null;
        }
        catch (Exception e) when (e is System.ComponentModel.Win32Exception or InvalidOperationException)
        {
            return null;
        }
    }

    static async Task<HttpResponseMessage> Send(HttpRequestMessage q, CancellationToken stop)
    {
        try
        {
            return await Web.SendAsync(q, HttpCompletionOption.ResponseHeadersRead, stop);
        }
        catch (HttpRequestException)
        {
            throw new ModelFault("Claude cannot be reached from the PC");
        }
    }

    static async Task<ModelFault> Bad(HttpResponseMessage r, CancellationToken stop) => new((int)r.StatusCode switch
    {
        401 or 403 => "Claude does not take the PC's key",
        429 => "Too much was asked of Claude: wait a little",
        529 or 503 => "Claude has too much to do just now",
        _ => "Claude: " + await Wrong(r, stop)
    });

    public override async Task<List<string>> Models(CancellationToken stop)
    {
        using var r = await Send(Ask(HttpMethod.Get, "/v1/models?limit=100"), stop);
        if (!r.IsSuccessStatusCode)
            throw await Bad(r, stop);
        var all = (await r.Content.ReadFromJsonAsync<JsonNode>(stop))?["data"] as JsonArray;
        var ids = (all ?? []).Select(m => Text(m?["id"])).OfType<string>().ToList();
        return [.. ids.Where(i => i == Usual), .. ids.Where(i => i != Usual)];
    }

    public override async IAsyncEnumerable<Piece> Answer(string model, string system, IReadOnlyList<Said> said, Action<string?, JsonArray?> ended, [EnumeratorCancellation] CancellationToken stop)
    {
        var all = new JsonArray();
        foreach (var s in said)
            all.Add(new JsonObject { ["role"] = s.Mine ? "assistant" : "user", ["content"] = s.Kept?.DeepClone() ?? s.Text });
        var body = new JsonObject
        {
            ["model"] = model, ["max_tokens"] = 16000, ["stream"] = true, ["system"] = system, ["messages"] = all,
            ["cache_control"] = new JsonObject { ["type"] = "ephemeral" }
        };
        var q = Ask(HttpMethod.Post, "/v1/messages", JsonContent.Create(body));
        if (model == Usual)                                 // (what its safeguards decline by mistake another model answers; and a chat wants no long thinking)
        {
            body["output_config"] = new JsonObject { ["effort"] = "low" };
            body["fallbacks"] = "default";
            q.Headers.Add("anthropic-beta", "server-side-fallback-2026-07-01");
            q.Content = JsonContent.Create(body);
        }
        using var r = await Send(q, stop);
        if (!r.IsSuccessStatusCode)
            throw await Bad(r, stop);
        var kept = new SortedDictionary<int, JsonObject>();
        string? end = null;
        await foreach (var e in Events(r, stop))
            switch (Text(e["type"]))
            {
                case "content_block_start":
                    kept[(int)e["index"]!] = (JsonObject)e["content_block"]!.DeepClone();
                    yield return new Piece("");
                    break;
                case "content_block_delta":
                    var d = e["delta"]!;
                    var b = kept[(int)e["index"]!];
                    string? of = Text(d["type"]) switch { "text_delta" => "text", "thinking_delta" => "thinking", "signature_delta" => "signature", _ => null };
                    if (of != null)
                        b[of] = (Text(b[of]) ?? "") + Text(d[of]);
                    yield return new Piece(of == "text" ? Text(d["text"]) ?? "" : "");
                    break;
                case "message_delta":
                    end = Text(e["delta"]?["stop_reason"]) ?? end;
                    break;
                case "error":
                    throw new ModelFault("Claude: " + (Text(e["error"]?["message"]) ?? "something went wrong"));
                default:
                    yield return new Piece("");
                    break;
            }
        if (end == null)
            throw new ModelFault("The answer broke off");
        ended(end switch { "refusal" => "Claude does not answer that", "max_tokens" => "It had no room for more: ask it to go on", _ => null },
            [.. kept.Values.Where(b => Text(b["type"]) != "text" || Text(b["text"])?.Length > 0)]);
    }
}
