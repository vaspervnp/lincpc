using LinCPC.Bridge.Reader;
using LinCPC.Fetch;
using Microsoft.Extensions.Options;

namespace LinCPC.Bridge.Live;

/// <summary>
/// The pages that are open in the browser, one for a person at an Amstrad, so many for all (Reader:Tabs). The browser
/// is started for the first of them and ended when there has been none for some minutes; a page that nobody has asked
/// anything of for ten is closed, and its cookies with it.
/// </summary>
public sealed class LiveTabs(IOptions<ReaderOptions> options, ILogger<LiveTabs> log) : BackgroundService
{
    readonly ReaderOptions _o = options.Value;
    readonly Dictionary<string, LiveTab> _all = [];             // by the person
    readonly SemaphoreSlim _door = new(1);
    Chromium? _c;
    DateTime _empty = DateTime.UtcNow;
    readonly Dictionary<string, (Uri At, DateTime When)> _closed = [];        // where a tab was, in memory, for a day: to open it again

    public bool On => _o.Browser.Length > 0;

    public LiveTab? Find(string id, string user)
    {
        lock (_all)
        {
            if (!_all.TryGetValue(user, out var t) || t.Id != id || t.Dead)
                return null;
            t.Touch();                                          // (so that its time is not over just now)
            return t;
        }
    }

    /// <summary>Where a page was that is closed now, if that is known.</summary>
    public Uri? Was(string id)
    {
        lock (_all)
            return _closed.TryGetValue(id, out var o) ? o.At : null;
    }

    /// <summary>It is closed: its time is over, or its programs do not come to an end.</summary>
    public async Task Close(LiveTab t)
    {
        lock (_all)
        {
            if (_all.TryGetValue(t.User, out var o) && ReferenceEquals(o, t))
                _all.Remove(t.User);
            foreach (string k in _closed.Where(c => DateTime.UtcNow - c.Value.When > TimeSpan.FromDays(1)).Select(c => c.Key).ToList())
                _closed.Remove(k);
            if (t.At.Scheme.StartsWith("http") && _closed.Count < 5000)
                _closed[t.Id] = (t.At, DateTime.UtcNow);
        }
        await t.DisposeAsync();
    }

    public async Task<LiveTab> Of(string user, CancellationToken stop)
    {
        await _door.WaitAsync(stop);
        try
        {
            LiveTab? mine, other = null;
            lock (_all)
            {
                _all.TryGetValue(user, out mine);
                if (mine is { Dead: false })
                {
                    mine.Touch();
                    return mine;
                }
                _all.Remove(user);
                if (_all.Count >= Math.Max(1, _o.Tabs))
                {
                    string here = user.Split(' ')[0];       // (an Amstrad that was started again has another pass, and its page of before)
                    other = _all.Values.Where(t => t.User.Split(' ')[0] == here).MinBy(t => t.Used) ?? _all.Values.MinBy(t => t.Used)!;
                    if (DateTime.UtcNow - other.Used < TimeSpan.FromSeconds(90) && !other.Dead && other.User.Split(' ')[0] != here)
                        throw new PageFault("Other Amstrads are using the browser just now. Try again in a minute or two.");
                    _all.Remove(other.User);
                }
            }
            if (mine != null)
                await Close(mine);
            if (other != null)
                await Close(other);
            if (_c is { Gone: true })
            {
                await _c.DisposeAsync();
                _c = null;
            }
            if (_c == null)
                try
                {
                    using var limit = CancellationTokenSource.CreateLinkedTokenSource(stop);
                    limit.CancelAfter(12_000);
                    _c = await Chromium.Start(_o.Browser, limit.Token);
                    _c.Heard += Hear;
                }
                catch (Exception e) when (e is IOException or System.ComponentModel.Win32Exception or OperationCanceledException or BrowserFault && !stop.IsCancellationRequested)
                {
                    log.LogError("The browser for live pages did not start ({What}): {Why}", _o.Browser, e.Message);
                    throw new PageFault("The browser on the PC does not start.");
                }
            var t = await LiveTab.Open(_c, user, Agent(_c, _o), _o, stop);
            lock (_all)
                _all[user] = t;
            return t;
        }
        finally
        {
            _door.Release();
        }
    }

    /// <summary>What the browser says it is: Chromium, and whose.</summary>
    static string Agent(Chromium c, ReaderOptions o)
    {
        string on = OperatingSystem.IsWindows() ? "Windows NT 10.0; Win64; x64" : OperatingSystem.IsMacOS() ? "Macintosh; Intel Mac OS X 10_15_7" : "X11; Linux x86_64";
        string whose = o.Agent.StartsWith("Mozilla/") ? $"LinCPC-bridge/{Settings.Version} (+{Settings.Home})" : o.Agent;
        return $"Mozilla/5.0 ({on}) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/{c.Version}.0.0.0 Safari/537.36 {whose}";
    }

    void Hear(string what, System.Text.Json.JsonElement a)
    {
        if (what is not ("Target.targetCreated" or "Target.targetInfoChanged"))
            return;
        var i = a.GetProperty("targetInfo");
        if (i.GetProperty("type").GetString() != "page" || !i.TryGetProperty("browserContextId", out var c))
            return;
        LiveTab? t;
        lock (_all)
            t = _all.Values.FirstOrDefault(t => t.Context == c.GetString());
        t?.Window(i.GetProperty("targetId").GetString()!, i.GetProperty("url").GetString()!, what == "Target.targetCreated");
    }

    protected override async Task ExecuteAsync(CancellationToken stop)
    {
        using var clock = new PeriodicTimer(TimeSpan.FromSeconds(20));
        try
        {
            while (await clock.WaitForNextTickAsync(stop))
                await Tidy(stop);
        }
        catch (OperationCanceledException)
        {
        }
    }

    async Task Tidy(CancellationToken stop)
    {
        await _door.WaitAsync(stop);
        try
        {
            List<LiveTab> old;
            lock (_all)
            {
                old = [.. _all.Values.Where(t => t.Dead || DateTime.UtcNow - t.Used > TimeSpan.FromMinutes(Math.Max(1, _o.TabMinutes)))];
                foreach (var t in old)
                    _all.Remove(t.User);
                if (_all.Count > 0)
                    _empty = DateTime.UtcNow;
            }
            foreach (var t in old)
                await Close(t);
            if (_c != null && (_c.Gone || DateTime.UtcNow - _empty > TimeSpan.FromMinutes(5)))
            {
                await _c.DisposeAsync();
                _c = null;
            }
        }
        finally
        {
            _door.Release();
        }
    }

    public override async Task StopAsync(CancellationToken stop)
    {
        await base.StopAsync(stop);
        if (_c != null)
            await _c.DisposeAsync();
        _c = null;
    }
}
