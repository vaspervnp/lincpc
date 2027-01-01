using System.Collections.Concurrent;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Security.Cryptography;
using System.Text.Json.Nodes;

namespace LinCPC.Bridge.Assistant;

/// <summary>A conversation with a model: in memory, until three hours after it was last gone on with.</summary>
public sealed class Talk(Model with, string model, string system)
{
    public Model With { get; } = with;
    public string Model { get; } = model;
    public string System { get; } = system;
    public List<Said> Said { get; } = [];
    public SemaphoreSlim One { get; } = new(1);
    public DateTime Last { get; set; } = DateTime.UtcNow;
}

/// <summary>What the bridge was told to ask (--assistant), and the conversations of the Amstrads (plan item 256).</summary>
public sealed class Talks
{
    const int MostTalks = 40, MostTurns = 200;
    readonly ConcurrentDictionary<string, Talk> _all = new();
    readonly List<(Model M, string Only)> _with = [];

    public Talks(Settings o)
    {
        foreach (string w in o.Assistants)
        {
            string key = o.KeyFile.Length > 0 ? File.ReadAllText(o.KeyFile).Trim() : "";
            int i = w.IndexOf('=');
            string what = i < 0 ? w : w[..i], only = i < 0 ? "" : w[(i + 1)..];
            _with.Add((what.ToLowerInvariant() switch
            {
                "ollama" => new LocalModel("Ollama", Environment.GetEnvironmentVariable("LINCPC_OLLAMA") ?? "http://127.0.0.1:11434/v1", ""),
                "lmstudio" => new LocalModel("LM Studio", Environment.GetEnvironmentVariable("LINCPC_LMSTUDIO") ?? "http://127.0.0.1:1234/v1", ""),
                "claude" => new ClaudeModel(key.Length > 0 ? key : Environment.GetEnvironmentVariable("ANTHROPIC_API_KEY") ?? "", Environment.GetEnvironmentVariable("LINCPC_CLAUDE") ?? "https://api.anthropic.com"),
                _ => new LocalModel(new Uri(what).Host, what, key)
            }, only));
        }
    }

    public string Names => string.Join(", ", _with.Select(w => w.M.Name));

    /// <summary>What can be asked: where, which model. Who does not answer is left out, unless nobody does: then it is said why.</summary>
    public async Task<List<(Model M, string Model)>> Choice(CancellationToken stop)
    {
        var all = new List<(Model, string)>();
        ModelFault? why = null;
        foreach (var (m, only) in _with)
        {
            try
            {
                var names = only.Length > 0 ? [only] : await m.Models(stop);
                if (names.Count == 0)
                    why ??= new ModelFault($"{m.Name} has no model yet: it is got on the PC");
                all.AddRange(names.Take(30).Select(n => (m, n)));
            }
            catch (ModelFault e)
            {
                why ??= e;
            }
        }
        return all.Count > 0 ? all : throw why ?? new ModelFault("The bridge has no assistant (--assistant)");
    }

    static string Resource(string name)
    {
        using var s = new StreamReader(Assembly.GetExecutingAssembly().GetManifestResourceStream(name)!);
        return s.ReadToEnd();
    }

    const string Who = """
        You are the assistant on an Amstrad CPC 6128, a home computer of 1985, which runs LinCPC: a small Unix-like system of our days with a shell, a desktop, files, a network and compilers. The person reads you in a window of 60 columns and 17 rows of plain text, and types at its keyboard.

        Answer in the language you are asked in, and briefly: a few sentences as a rule, more only when more is asked for. Write plain text in short paragraphs. Leave out tables, formulas in LaTeX, emoji and links, which cannot be shown. Put programs and commands between ``` lines; they are kept as they are, and can be saved as a file.
        """;

    /// <summary>A new one: which (the number in Choice), about (1: SuperBASIC). Its number, and which model it is with.</summary>
    public async Task<(string Id, Talk T)> New(int which, int about, CancellationToken stop)
    {
        var choice = await Choice(stop);
        var (m, model) = choice[Math.Clamp(which, 0, choice.Count - 1)];
        foreach (var (k, t) in _all)
            if (t.Last < DateTime.UtcNow.AddHours(-3))
                _all.TryRemove(k, out _);
        foreach (var (k, _) in _all.OrderByDescending(p => p.Value.Last).Skip(MostTalks - 1).ToList())
            _all.TryRemove(k, out _);
        string id = RandomNumberGenerator.GetString("abcdefghijkmnpqrstuvwxyz23456789", 12);
        string system = Who;
        if (about == 1)
            system += "\n\nThe person writes programs in SuperBASIC, LinCPC's own BASIC. It has no line numbers, labels end in a colon, names may be long. Its numbers are whole ones of 16 bits; a name that ends in ! holds a fixed-point number, one in $ a string. Use only the words of this list, in the form it gives: other BASICs differ, and a word that is not here does not exist.\n\n" + Resource("superbasic.txt");
        var talk = new Talk(m, model, system);
        _all[id] = talk;
        return (id, talk);
    }

    public Talk? Find(string? id) => id != null && _all.TryGetValue(id, out var t) ? t : null;

    /// <summary>The answer to a question, as it comes: plain text, "" while the model thinks. It is kept when it came to its end; broken off,
    /// it is as if nothing had been asked.</summary>
    public async IAsyncEnumerable<string> Ask(Talk t, string question, [EnumeratorCancellation] CancellationToken stop)
    {
        await t.One.WaitAsync(stop);
        try
        {
            t.Last = DateTime.UtcNow;
            if (t.Said.Count >= MostTurns)
                throw new ModelFault("This conversation is long: begin a new one");
            var said = new List<Said>(t.Said) { new(false, question) };
            // (a small model on the PC remembers little: what was said first is left out, whole questions with their answers)
            int from = 0;
            while (said.Count - from > 1 && said.Skip(from).Sum(s => s.Text.Length) + t.System.Length > t.With.Most)
                from += 2;
            var plain = new Plain();
            var whole = new System.Text.StringBuilder();
            string? end = null;
            JsonArray? kept = null;
            bool done = false;
            await foreach (var p in t.With.Answer(t.Model, t.System, said[from..], (e, k) => (end, kept, done) = (e, k, true), stop))
            {
                whole.Append(p.Text);
                yield return plain.Add(p.Text);
            }
            yield return plain.End();
            if (!done)
                throw new ModelFault("The answer broke off");
            if (whole.ToString().Trim().Length > 0)
            {
                t.Said.Add(new Said(false, question));
                t.Said.Add(new Said(true, whole.ToString(), kept));
            }
            if (end != null)
                throw new ModelFault(end);
            if (whole.ToString().Trim().Length == 0)
                throw new ModelFault("The model said nothing");
        }
        finally
        {
            t.One.Release();
        }
    }
}
