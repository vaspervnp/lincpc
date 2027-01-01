using System.Collections.Concurrent;
using System.Text.Json;
using LinCPC.Web.Reader;
using LinCPC.Web.Services;

namespace LinCPC.Web.Live;

/// <summary>What stands in a page now: what lies over it, and the page, in the tags that PageText reads (page.js).</summary>
public sealed record Sight(Uri At, string Title, string About, string Html, IReadOnlyList<string> Over, bool Below, bool Cut, int Status);

/// <summary>
/// One person's page in the browser, with a profile of its own in memory (cookies too) and a gate of its own to the
/// web. It stays open while its owner looks at it on the Amstrad, but nothing in it runs meanwhile: it is frozen until
/// something is pressed in it.
/// </summary>
public sealed class LiveTab : IAsyncDisposable
{
    const int Most = 1_500_000;                                 // letters of HTML that are taken of a page
    const long Bytes = 40L << 20;                               // that come in for one wish of its owner's
    static readonly string Script = Read();

    public string Id { get; } = System.Security.Cryptography.RandomNumberGenerator.GetString("abcdefghijkmnpqrstuvwxyz23456789", 8);
    public string User { get; }
    public DateTime Used { get; private set; } = DateTime.UtcNow;
    public void Touch() => Used = DateTime.UtcNow;
    public SemaphoreSlim One { get; } = new(1);
    public SimplePage? Page { get; set; }                       // as it was sent last
    public int Shown { get; set; } = 1;                         // and which part of it
    public Uri At { get; private set; } = new("about:blank");
    public bool Whole { get; set; }
    public int Serial { get; set; }                             // counts what was done in it
    public bool Below { get; private set; }
    public bool Followed { get; private set; }                  // the page did itself what its link leads to, where it stands
    public bool OnlyPart { get; private set; }                  // what was seen last is the form that is being filled in, not all of the page

    readonly Chromium _c;
    readonly LiveGate _gate;
    readonly CancellationTokenSource _end = new();
    readonly ConcurrentDictionary<string, long> _asked = new();                  // what the page waits for, and since when
    readonly ConcurrentQueue<string> _said = new();
    readonly ConcurrentDictionary<string, string> _opened = new();
    readonly HashSet<string> _done = [];
    string _context = "", _target = "", _tab = "";
    volatile int _world, _status;
    volatile string _type = "";
    volatile bool _crashed;
    long _net;
    int _next = 1;

    /// <summary>Is it asked for the first time? (An address may be loaded again, which is not to press twice.)</summary>
    public bool First(string wish) => _done.Add(wish);

    public bool Dead => _c.Gone || _crashed;
    public string Context => _context;

    LiveTab(Chromium c, string user, ReaderOptions o) => (_c, User, _gate) = (c, user, new LiveGate(new Reach(o)));

    static string Read()
    {
        using var s = new StreamReader(typeof(LiveTab).Assembly.GetManifestResourceStream("page.js")!);
        return s.ReadToEnd();
    }

    public static async Task<LiveTab> Open(Chromium c, string user, string agent, ReaderOptions o, CancellationToken stop)
    {
        var t = new LiveTab(c, user, o);
        try
        {
            t._context = (await c.Ask("Target.createBrowserContext", new { disposeOnDetach = false, proxyServer = $"http://127.0.0.1:{t._gate.Port}", proxyBypassList = "<-loopback>" }, null, stop)).GetProperty("browserContextId").GetString()!;
            await c.Ask("Browser.setDownloadBehavior", new { behavior = "deny", browserContextId = t._context }, null, stop);
            t._target = (await c.Ask("Target.createTarget", new { url = "about:blank", browserContextId = t._context, width = 1024, height = 768 }, null, stop)).GetProperty("targetId").GetString()!;
            t._tab = (await c.Ask("Target.attachToTarget", new { targetId = t._target, flatten = true }, null, stop)).GetProperty("sessionId").GetString()!;
            c.Listen(t._tab, t.Hear);
            await t.Ask("Page.enable", null, stop);
            await t.Ask("Runtime.enable", null, stop);
            await t.Ask("Inspector.enable", null, stop);
            await t.Ask("Network.enable", new { maxTotalBufferSize = 0, maxResourceBufferSize = 0 }, stop);
            await t.Ask("Network.setBypassServiceWorker", new { bypass = true }, stop);
            await t.Ask("Emulation.setUserAgentOverride", new { userAgent = agent, acceptLanguage = o.Languages, platform = "Linux x86_64" }, stop);
            await t.Ask("Emulation.setDeviceMetricsOverride", new { width = 1024, height = 768, deviceScaleFactor = 1, mobile = false }, stop);
            await t.Ask("Emulation.setFocusEmulationEnabled", new { enabled = true }, stop);
            await t.Ask("Page.setInterceptFileChooserDialog", new { enabled = true }, stop);
            await t.Ask("Fetch.enable", new { patterns = new object[] { new { resourceType = "Media" }, new { resourceType = "Font" } } }, stop);
            if (o.Anywhere)                                     // (the tests' server signs for itself)
                await t.Ask("Security.setIgnoreCertificateErrors", new { ignore = true }, stop);
            await t.Ask("Page.addScriptToEvaluateOnNewDocument", new { source = Script, worldName = "lincpc" }, stop);
            return t;
        }
        catch
        {
            await t.DisposeAsync();
            throw;
        }
    }

    async Task<JsonElement> Ask(string method, object? args, CancellationToken stop)
    {
        for (int i = 0; ; i++)
            try
            {
                return await _c.Ask(method, args, _tab, stop);
            }
            catch (BrowserFault e) when (i < 20 && e.Message.StartsWith("Not attached to an active page"))
            {
                await Task.Delay(100, stop);                    // (between two pages: in a moment the new one is there)
            }
    }

    void Tell(string method, object args) => _ = _c.Ask(method, args, _tab, _end.Token).ContinueWith(t => t.Exception, TaskContinuationOptions.OnlyOnFaulted);

    // ---- what the browser says
    void Hear(string what, JsonElement a)
    {
        switch (what)
        {
            case "Runtime.executionContextCreated":
                var x = a.GetProperty("context");
                if (x.GetProperty("name").GetString() == "lincpc" && x.GetProperty("auxData").GetProperty("frameId").GetString() == _target)
                    _world = x.GetProperty("id").GetInt32();
                break;
            case "Runtime.executionContextDestroyed":
                if (a.GetProperty("executionContextId").GetInt32() == _world)
                    _world = 0;
                break;
            case "Runtime.executionContextsCleared":
                _world = 0;
                break;
            case "Network.requestWillBeSent":
                if (a.TryGetProperty("type", out var kind) && kind.GetString() is "WebSocket" or "EventSource" or "Ping" or "Media")
                    break;
                _asked[a.GetProperty("requestId").GetString()!] = _net = Environment.TickCount64;
                break;
            case "Network.loadingFinished" or "Network.loadingFailed":
                _asked.TryRemove(a.GetProperty("requestId").GetString()!, out _);
                _net = Environment.TickCount64;
                break;
            case "Network.responseReceived":
                if (a.GetProperty("type").GetString() == "Document" && a.TryGetProperty("frameId", out var f) && f.GetString() == _target)
                {
                    var r = a.GetProperty("response");
                    (_status, _type) = (r.GetProperty("status").GetInt32(), r.GetProperty("mimeType").GetString() ?? "");
                }
                else if (a.GetProperty("type").GetString() is "EventSource")
                    _asked.TryRemove(a.GetProperty("requestId").GetString()!, out _);
                break;
            case "Page.javascriptDialogOpening":
                string type = a.GetProperty("type").GetString()!, says = a.GetProperty("message").GetString()!;
                if (type != "beforeunload" && _said.Count < 5)
                    _said.Enqueue(type == "alert" ? says : says + " (The site has answered no.)");
                Tell("Page.handleJavaScriptDialog", new { accept = type is "alert" or "beforeunload" });
                break;
            case "Fetch.requestPaused":
                Tell("Fetch.failRequest", new { requestId = a.GetProperty("requestId").GetString(), errorReason = "BlockedByClient" });
                break;
            case "Inspector.targetCrashed":
                _crashed = true;
                break;
        }
    }

    /// <summary>A window that a page has opened: it is not kept, only where it led.</summary>
    public void Window(string target, string url, bool made)
    {
        if (target == _target || _opened.Count > 4 && !_opened.ContainsKey(target))
            return;
        if (made)
            _ = Task.Delay(1500).ContinueWith(_ => _c.Ask("Target.closeTarget", new { targetId = target }, null, _end.Token).ContinueWith(t => t.Exception));
        if (made || url.StartsWith("http", StringComparison.Ordinal))
            _opened[target] = url;
    }

    public List<string> Said()
    {
        var all = new List<string>();
        while (_said.TryDequeue(out var s))
            all.Add(s);
        return all;
    }

    public List<Uri> Opened()
    {
        var all = _opened.Values.Where(u => u.StartsWith("http", StringComparison.Ordinal)).Distinct().Select(u => new Uri(u)).ToList();
        _opened.Clear();
        return all;
    }

    // ---- asking the page
    async Task<JsonElement> Call(string what, object[] args, CancellationToken stop)
    {
        while (true)
        {
            if (_crashed)
                throw new PageFault("The page has brought its browser down.");
            if (_world is var w and not 0)
                try
                {
                    var r = await Ask("Runtime.callFunctionOn", new
                    {
                        functionDeclaration = $"function(...a) {{ return lincpc.{what}(...a); }}", executionContextId = w,
                        arguments = args.Select(v => new { value = v }).ToArray(), returnByValue = true
                    }, stop);
                    if (r.TryGetProperty("exceptionDetails", out var x))
                        throw new InvalidOperationException("page.js: " + (x.TryGetProperty("exception", out var e) && e.TryGetProperty("description", out var d) ? d.GetString() : x.GetRawText()));
                    return r.GetProperty("result") is var v && v.TryGetProperty("value", out var value) ? value : default;
                }
                catch (BrowserFault)                            // (it went on to another page just now)
                {
                    if (_world == w)
                        _world = 0;
                }
            await Task.Delay(50, stop);
        }
    }

    /// <summary>
    /// Until nothing is under way and the page has stood still for a moment, or the time is up. Some never rest: after
    /// four seconds what moves and asks all the time is not waited for, only an answer that has been due for a while.
    /// </summary>
    async Task Settle(int most, CancellationToken stop)
    {
        long begun = Environment.TickCount64;
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(stop);
        limit.CancelAfter(most);
        try
        {
            while (true)
            {
                await Task.Delay(100, limit.Token);
                long now = Environment.TickCount64;
                var q = await Call("quiet", [], limit.Token);
                string ready = q.GetProperty("ready").GetString()!;
                bool late = now - begun > 4000;
                bool net = late ? !_asked.Values.Any(t => now - t is > 400 and < 6000) : !_asked.Values.Any(t => now - t < 6000) && now - _net > 500;     // (what has hung for long is not waited for either)
                bool still = late || q.GetProperty("dom").GetDouble() > 350;
                if (now - begun > 300 && ready != "loading" && net && still)
                    return;
            }
        }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested)
        {
        }
    }

    async Task<int> Changes(CancellationToken stop) => (await Call("quiet", [], stop)).GetProperty("changes").GetInt32();

    async Task Wake(CancellationToken stop)
    {
        Touch();
        _gate.Allow(Bytes);
        await Ask("Page.setWebLifecycleState", new { state = "active" }, stop);
        await Ask("Emulation.setFocusEmulationEnabled", new { enabled = true }, stop);
    }

    async Task Sleep(CancellationToken stop)
    {
        Touch();
        await Ask("Emulation.setFocusEmulationEnabled", new { enabled = false }, stop);   // (what seems to be looked at does not sleep)
        await Ask("Page.setWebLifecycleState", new { state = "frozen" }, stop);
    }

    async Task<Sight> Look(int part, CancellationToken stop)
    {
        var v = await Call("snapshot", [_next, Most, part], stop);
        if (v.ValueKind != JsonValueKind.Object)
            throw new PageFault("There is nothing in that page.");
        _next = v.GetProperty("next").GetInt32();
        string at = v.GetProperty("at").GetString()!;
        if (at.StartsWith("http", StringComparison.Ordinal))
            At = new Uri(at);
        Below = v.GetProperty("below").GetBoolean();
        OnlyPart = v.GetProperty("part").GetBoolean();
        return new Sight(At, v.GetProperty("title").GetString()!, v.GetProperty("about").GetString()!, v.GetProperty("html").GetString()!,
            [.. v.GetProperty("dialogs").EnumerateArray().Select(d => d.GetString()!)], Below, v.GetProperty("cut").GetBoolean(), _status == 0 ? 200 : _status);
    }

    async Task<Sight> Seen(int most, int part, CancellationToken stop)
    {
        await Settle(most, stop);
        var s = await Look(part, stop);
        await Sleep(stop);
        return s;
    }

    // ---- what its owner wants
    public async Task<Sight> Go(Uri to, CancellationToken stop)
    {
        await Wake(stop);
        Followed = false;
        if (At.Host == to.Host && At != to && await Call("link", [_next, to.AbsoluteUri], stop) is { ValueKind: JsonValueKind.Number })
        {                                                       // a link of the page that is there: its program may do it itself
            int before = await Changes(stop);
            var was = At;
            await PressNow(_next++, stop);
            await Settle(9_000, stop);
            await Call("forget", [], stop);                     // (what it led to is what is wanted, not the place of the link)
            var s = await Look(0, stop);
            if (At != was || await Changes(stop) != before)
            {
                Followed = At == was;
                await Sleep(stop);
                return s;
            }
        }
        _asked.Clear();
        _opened.Clear();
        _said.Clear();
        _ = _gate.Fault;
        (_status, _type, _world) = (0, "", 0);
        using var limit = CancellationTokenSource.CreateLinkedTokenSource(stop);
        limit.CancelAfter(12_000);
        try
        {
            var r = await Ask("Page.navigate", new { url = to.AbsoluteUri }, limit.Token);
            if (r.TryGetProperty("errorText", out var e) && e.GetString() is { Length: > 0 } wrong)
                throw new PageFault(_gate.Fault is { } why ? why : r.TryGetProperty("isDownload", out var d) && d.GetBoolean() || wrong.Contains("ABORTED") ? "It is no page but a file."
                    : wrong.Contains("CERT") || wrong.Contains("SSL") ? "Its certificate is not in order." : wrong.Contains("TOO_MANY_REDIRECTS") ? "It sends one from address to address, without an end." : "It does not answer.");
        }
        catch (OperationCanceledException) when (!stop.IsCancellationRequested)
        {
            throw new PageFault("It took too long.");
        }
        if (_type.Length > 0 && !_type.Contains("html") && !_type.Contains("xml"))
            throw new PageFault($"It is no page but a file: {_type}.");
        return await Seen(11_000, 0, stop);
    }

    public async Task<Sight> Press(int n, CancellationToken stop)
    {
        await Wake(stop);
        await PressNow(n, stop);
        return await Seen(9_000, 0, stop);
    }

    async Task PressNow(int n, CancellationToken stop)
    {
        var r = await Call("press", [n], stop);
        if (r.ValueKind != JsonValueKind.Object)
            _said.Enqueue("What you chose is not in the page any more. This is how it stands now.");
        else if (r.TryGetProperty("x", out var x))
        {
            double y = r.GetProperty("y").GetDouble();
            foreach (var (type, buttons, count) in new[] { ("mouseMoved", 0, 0), ("mousePressed", 1, 1), ("mouseReleased", 0, 1) })
                await Ask("Input.dispatchMouseEvent", new { type, x = x.GetDouble(), y, button = count == 0 ? "none" : "left", buttons, clickCount = count }, stop);
        }
    }

    /// <summary>Fields filled in: number and value ("" is left as it is, a blank empties it).</summary>
    public async Task<Sight> Fill(IReadOnlyList<(int N, string Value)> all, CancellationToken stop)
    {
        await Wake(stop);
        int part = 0;
        foreach (var (n, value) in all)
        {
            var r = await Call("fill", [n, value.Trim()], stop);
            if (r.ValueKind != JsonValueKind.Object)
            {
                _said.Enqueue("That field is not in the page any more. This is how it stands now.");
                break;
            }
            bool enter = r.GetProperty("enter").GetBoolean() && value.Trim().Length > 0;
            if (r.GetProperty("type").GetBoolean())
                if (value.Trim().Length > 0)
                    await Ask("Input.insertText", new { text = value.Trim() }, stop);
                else
                    await Key("Backspace", 8, null, stop);
            if (enter)
                await Key("Enter", 13, "\r", stop);
            else
            {
                await Call("filled", [n], stop);
                part = n;
            }
        }
        return await Seen(9_000, part, stop);
    }

    async Task Key(string key, int code, string? text, CancellationToken stop)
    {
        await Ask("Input.dispatchKeyEvent", text == null ? new { type = "keyDown", key, code = key, windowsVirtualKeyCode = code }
            : new { type = "keyDown", key, code = key, windowsVirtualKeyCode = code, text }, stop);
        await Ask("Input.dispatchKeyEvent", new { type = "keyUp", key, code = key, windowsVirtualKeyCode = code }, stop);
    }

    public async Task<(string Name, List<(int At, string Text, bool On)> All)?> Options(int n, CancellationToken stop)
    {
        Touch();
        var r = await Call("options", [n], stop);
        return r.ValueKind != JsonValueKind.Object ? null
            : (r.GetProperty("name").GetString() ?? "", [.. r.GetProperty("all").EnumerateArray().Select(o => (o[0].GetInt32(), o[1].GetString()!, o[2].GetBoolean()))]);
    }

    public async Task<Sight> Choose(int n, int option, CancellationToken stop)
    {
        await Wake(stop);
        if (!(await Call("choose", [n, option], stop)).GetBoolean())
            _said.Enqueue("That list is not in the page any more. This is how it stands now.");
        return await Seen(9_000, n, stop);
    }

    public async Task<Sight> Down(CancellationToken stop)
    {
        await Wake(stop);
        await Call("forget", [], stop);
        await Call("down", [], stop);
        return await Seen(8_000, 0, stop);
    }

    /// <summary>The page some moments later: what comes by itself.</summary>
    public async Task<Sight> Again(CancellationToken stop)
    {
        await Wake(stop);
        await Call("forget", [], stop);
        await Task.Delay(1000, stop);
        return await Seen(8_000, 0, stop);
    }

    public async Task<Sight> Now(CancellationToken stop)
    {
        Touch();
        await Call("forget", [], stop);
        return await Look(0, stop);
    }

    /// <summary>
    /// The page as it would be seen, or one drawing of it (n): the part that is wanted, drawn as large as it will be, so
    /// that letters are letters.
    /// </summary>
    public async Task<(byte[] Png, byte[] Tail)> Picture(int n, Look look, int columns, int mode, CancellationToken stop)
    {
        await Wake(stop);
        if (n == 0)
            await Call("top", [], stop);
        var b = await Call("box", [n], stop);
        if (b.ValueKind != JsonValueKind.Object)
            throw new PageFault("That drawing is not in the page any more.");
        double D(string s) => b.GetProperty(s).GetDouble();
        double w = Math.Clamp(D("width"), 1, 4000), h = Math.Clamp(D("height"), 1, n == 0 ? 30_000 : 4000);
        var (x, y, pw, ph, s, tail) = look.Part(w, h, n == 0 ? Math.Min(h, 768) : h, columns, mode);
        await Task.Delay(150, stop);
        byte[] png = (await Ask("Page.captureScreenshot", new
        {
            format = "png", captureBeyondViewport = true, clip = new { x = D("x") + x, y = D("y") + y, width = pw, height = ph, scale = s * (mode == 1 ? 1 : 2) }
        }, stop)).GetProperty("data").GetBytesFromBase64();
        await Sleep(stop);
        return (png, tail);
    }

    public async ValueTask DisposeAsync()
    {
        _end.Cancel();
        _c.Forget(_tab);
        _gate.Dispose();
        if (_context.Length > 0 && !_c.Gone)
            try
            {
                using var limit = new CancellationTokenSource(5000);
                await _c.Ask("Target.disposeBrowserContext", new { browserContextId = _context }, null, limit.Token);
            }
            catch (Exception e) when (e is IOException or OperationCanceledException or BrowserFault)
            {
            }
    }
}
