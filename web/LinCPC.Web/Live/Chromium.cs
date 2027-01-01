using System.Collections.Concurrent;
using System.Diagnostics;
using System.Runtime.InteropServices;
using System.Text.Json;
using LinCPC.Web.Reader;

namespace LinCPC.Web.Live;

/// <summary>
/// A browser without a window (Chromium: chrome-headless-shell, chrome or chromium), spoken to in its own protocol
/// (chromedevtools.github.io/devtools-protocol) through two pipes: it opens no port that another program of the machine,
/// or a page, could speak to. It gets nothing of the site's environment, where the passwords are.
/// </summary>
public sealed class Chromium : IAsyncDisposable
{
    readonly Process _p;
    readonly FileStream _to, _from;
    readonly string _folder;
    readonly ConcurrentDictionary<int, TaskCompletionSource<JsonElement>> _asked = new();
    readonly ConcurrentDictionary<string, Action<string, JsonElement>> _heard = new();     // by the tab's session
    readonly Lock _write = new();
    int _n;
    volatile bool _gone;

    public bool Gone => _gone;
    public string Version { get; private set; } = "";

    [DllImport("libc", SetLastError = true)]
    static extern int mkfifo(string path, uint mode);

    /// <summary>What the browser says of its tabs as a whole: a new one, one that has crashed.</summary>
    public event Action<string, JsonElement>? Heard;

    Chromium(Process p, FileStream to, FileStream from, string folder)
    {
        (_p, _to, _from, _folder) = (p, to, from, folder);
        new Thread(Read) { IsBackground = true, Name = "Chromium" }.Start();
        p.EnableRaisingEvents = true;
        p.Exited += (_, _) => End();
        if (p.HasExited)
            End();
    }

    public static async Task<Chromium> Start(string program, CancellationToken stop)
    {
        if (!OperatingSystem.IsLinux())
            throw new PageFault("This site has no browser for such pages.");
        string folder = Directory.CreateTempSubdirectory("lincpc-browser-").FullName;      // (readable by the site alone)
        string to = Path.Combine(folder, "to"), from = Path.Combine(folder, "from");
        if (mkfifo(to, 0x180) != 0 || mkfifo(from, 0x180) != 0)
            throw new IOException("mkfifo");
        // both ends open here, so that neither waits for the other
        var opts = new FileStreamOptions { Mode = FileMode.Open, Access = FileAccess.ReadWrite, Share = FileShare.ReadWrite, BufferSize = 0 };
        var a = new FileStream(to, opts);
        var b = new FileStream(from, opts);
        var p = new ProcessStartInfo("/bin/sh") { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true, RedirectStandardInput = true, WorkingDirectory = folder };
        foreach (string s in (string[])["-c", "to=$1; from=$2; shift 2; exec \"$@\" 3<\"$to\" 4>\"$from\"", "sh", to, from, program,
            "--headless", "--remote-debugging-pipe", "--user-data-dir=" + Path.Combine(folder, "profile"), "--no-first-run", "--no-default-browser-check",
            "--disable-extensions", "--disable-background-networking", "--disable-component-update", "--disable-default-apps", "--disable-sync", "--disable-domain-reliability",
            "--disable-breakpad", "--no-pings", "--mute-audio", "--deny-permission-prompts", "--hide-scrollbars", "--disable-gpu", "--js-flags=--max-old-space-size=384",
            // nothing leaves but through a tab's gate (LiveGate): a proxy where nobody is unless a tab has its own, this
            // machine's names and addresses not excepted; no name looked up here; no telephony past the proxy
            "--proxy-server=http://127.0.0.1:1", "--proxy-bypass-list=<-loopback>", "--host-resolver-rules=MAP * ~NOTFOUND , EXCLUDE 127.0.0.1",
            "--force-webrtc-ip-handling-policy=disable_non_proxied_udp", "--disable-quic"])
            p.ArgumentList.Add(s);
        p.Environment.Clear();
        foreach (string k in (string[])["PATH", "LANG", "FONTCONFIG_PATH"])
            if (Environment.GetEnvironmentVariable(k) is { } v)
                p.Environment[k] = v;
        p.Environment["HOME"] = p.Environment["TMPDIR"] = p.Environment["XDG_CONFIG_HOME"] = p.Environment["XDG_CACHE_HOME"] = folder;
        Process started;
        try
        {
            started = Process.Start(p)!;
        }
        catch
        {
            a.Dispose();
            b.Dispose();
            Directory.Delete(folder, true);
            throw;
        }
        started.OutputDataReceived += (_, _) => { };
        started.ErrorDataReceived += (_, _) => { };                 // (read, so that it never waits for a reader)
        started.BeginOutputReadLine();
        started.BeginErrorReadLine();
        var c = new Chromium(started, a, b, folder);
        try
        {
            string version = (await c.Ask("Browser.getVersion", null, null, stop)).GetProperty("product").GetString()!;     // HeadlessChrome/159.0.8154.112
            c.Version = version[(version.IndexOf('/') + 1)..].Split('.')[0];
            await c.Ask("Target.setDiscoverTargets", new { discover = true }, null, stop);
            return c;
        }
        catch
        {
            await c.DisposeAsync();
            throw;
        }
    }

    public async Task<JsonElement> Ask(string method, object? args, string? tab, CancellationToken stop)
    {
        int id = Interlocked.Increment(ref _n);
        var t = _asked[id] = new TaskCompletionSource<JsonElement>(TaskCreationOptions.RunContinuationsAsynchronously);
        if (_gone)
        {
            _asked.TryRemove(id, out _);
            throw new IOException("the browser has gone");
        }
        var q = new Dictionary<string, object> { ["id"] = id, ["method"] = method };
        if (args != null)
            q["params"] = args;
        if (tab != null)
            q["sessionId"] = tab;
        byte[] b = [.. JsonSerializer.SerializeToUtf8Bytes(q), 0];
        await Task.Run(() =>
        {
            lock (_write)
                _to.Write(b);
        }, CancellationToken.None);
        try
        {
            return await t.Task.WaitAsync(stop);
        }
        finally
        {
            _asked.TryRemove(id, out _);
        }
    }

    public void Listen(string tab, Action<string, JsonElement> heard) => _heard[tab] = heard;
    public void Forget(string tab) => _heard.TryRemove(tab, out _);

    void Read()
    {
        var all = new MemoryStream();
        var b = new byte[65536];
        try
        {
            while (!_gone)
            {
                int n = _from.Read(b, 0, b.Length), at = 0;
                for (int i; (i = Array.IndexOf(b, (byte)0, at, n - at)) >= 0; at = i + 1)
                {
                    all.Write(b, at, i - at);
                    Take(all.GetBuffer().AsMemory(0, (int)all.Length));
                    all.SetLength(0);
                }
                all.Write(b, at, n - at);
                if (all.Length > 64 << 20)
                    break;                                          // (nothing asked for here is so long)
            }
        }
        catch (Exception e) when (e is IOException or ObjectDisposedException or JsonException)
        {
        }
        End();
    }

    void Take(ReadOnlyMemory<byte> one)
    {
        if (one.Length == 0)
            return;
        using var d = JsonDocument.Parse(one);
        var m = d.RootElement;
        if (m.TryGetProperty("id", out var id))
        {
            if (_asked.TryGetValue(id.GetInt32(), out var t))
                if (m.TryGetProperty("error", out var e))
                    t.TrySetException(new BrowserFault(e.GetProperty("message").GetString() ?? ""));
                else
                    t.TrySetResult(m.GetProperty("result").Clone());
            return;
        }
        string method = m.GetProperty("method").GetString()!;
        var args = m.TryGetProperty("params", out var p) ? p.Clone() : default;
        if (!m.TryGetProperty("sessionId", out var s))
            Heard?.Invoke(method, args);
        else if (_heard.TryGetValue(s.GetString()!, out var h))
            h(method, args);
    }

    void End()
    {
        _gone = true;
        foreach (var t in _asked.Values)
            t.TrySetException(new IOException("the browser has gone"));
    }

    public async ValueTask DisposeAsync()
    {
        End();
        try
        {
            _p.Kill(entireProcessTree: true);
            await _p.WaitForExitAsync().WaitAsync(TimeSpan.FromSeconds(10));
        }
        catch (Exception e) when (e is InvalidOperationException or TimeoutException or System.ComponentModel.Win32Exception)
        {
        }
        try
        {
            _from.Write([0]);                                       // (its reader waits: something to wake it)
        }
        catch (IOException)
        {
        }
        await Task.Delay(50);
        _to.Dispose();
        _from.Dispose();
        _p.Dispose();
        try
        {
            Directory.Delete(_folder, true);
        }
        catch (IOException)
        {
        }
    }
}

/// <summary>The browser says no to something it was asked.</summary>
public sealed class BrowserFault(string message) : Exception(message);
