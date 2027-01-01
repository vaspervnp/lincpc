using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO.Pipes;
using System.Runtime.InteropServices;
using System.Text.Json;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Live;

/// <summary>
/// A browser without a window (Chromium: Chrome, Edge, chrome-headless-shell), spoken to in its own protocol
/// (chromedevtools.github.io/devtools-protocol) through two pipes: it opens no port that another program of the machine,
/// or a page, could speak to. It has a profile of its own, for as long as it runs: nothing of the one that the person at
/// this PC uses, and of the environment only what it cannot do without.
/// </summary>
public sealed class Chromium : IAsyncDisposable
{
    const string Mine = "lincpc-browser-";

    readonly Process _p;
    readonly Stream _to, _from;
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

    Chromium(Process p, Stream to, Stream from, string folder)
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
        foreach (string old in Directory.EnumerateDirectories(Path.GetTempPath(), Mine + "*"))      // (of a bridge that was ended with violence)
            if (DateTime.UtcNow - Directory.GetCreationTimeUtc(old) > TimeSpan.FromDays(1))
                try
                {
                    Directory.Delete(old, true);
                }
                catch (Exception e) when (e is IOException or UnauthorizedAccessException)
                {
                }
        string folder = Directory.CreateTempSubdirectory(Mine).FullName;                            // (of this user alone)
        var p = new ProcessStartInfo { UseShellExecute = false, RedirectStandardOutput = true, RedirectStandardError = true, RedirectStandardInput = true, CreateNoWindow = true, WorkingDirectory = folder };
        Stream a, b;
        AnonymousPipeServerStream? toIt = null, fromIt = null;
        if (OperatingSystem.IsWindows())
        {
            // its ends of two pipes are handles that it inherits, told by their numbers
            a = toIt = new AnonymousPipeServerStream(PipeDirection.Out, HandleInheritability.Inheritable, 65536);
            b = fromIt = new AnonymousPipeServerStream(PipeDirection.In, HandleInheritability.Inheritable, 65536);
            p.FileName = program;
            p.ArgumentList.Add($"--remote-debugging-io-pipes={toIt.GetClientHandleAsString()},{fromIt.GetClientHandleAsString()}");
        }
        else
        {
            // its ends are the files 3 and 4, opened by a shell; both ends are open here too, so that neither waits for the other
            string to = Path.Combine(folder, "to"), from = Path.Combine(folder, "from");
            if (mkfifo(to, 0x180) != 0 || mkfifo(from, 0x180) != 0)
                throw new IOException("mkfifo");
            var opts = new FileStreamOptions { Mode = FileMode.Open, Access = FileAccess.ReadWrite, Share = FileShare.ReadWrite, BufferSize = 0 };
            a = new FileStream(to, opts);
            b = new FileStream(from, opts);
            p.FileName = "/bin/sh";
            foreach (string s in (string[])["-c", "to=$1; from=$2; shift 2; exec \"$@\" 3<\"$to\" 4>\"$from\"", "sh", to, from, program])
                p.ArgumentList.Add(s);
        }
        // (a whole Chrome takes the word about telephony from its settings, not from its command line)
        string profile = Path.Combine(folder, "profile");
        Directory.CreateDirectory(Path.Combine(profile, "Default"));
        File.WriteAllText(Path.Combine(profile, "Default", "Preferences"), """{"webrtc":{"ip_handling_policy":"disable_non_proxied_udp","multiple_routes_enabled":false,"nonproxied_udp_enabled":false}}""");
        foreach (string s in (string[])["--headless", "--remote-debugging-pipe", "--user-data-dir=" + profile, "--no-first-run", "--no-default-browser-check",
            "--disable-extensions", "--disable-background-networking", "--disable-component-update", "--disable-default-apps", "--disable-sync", "--disable-domain-reliability",
            "--disable-breakpad", "--no-pings", "--mute-audio", "--deny-permission-prompts", "--hide-scrollbars", "--disable-gpu", "--js-flags=--max-old-space-size=384",
            // nothing leaves but through a tab's gate (LiveGate): a proxy where nobody is unless a tab has its own, this
            // machine's names and addresses not excepted; no name looked up here; no telephony past the proxy
            "--proxy-server=http://127.0.0.1:1", "--proxy-bypass-list=<-loopback>", "--host-resolver-rules=MAP * ~NOTFOUND , EXCLUDE 127.0.0.1",
            "--force-webrtc-ip-handling-policy=disable_non_proxied_udp", "--webrtc-ip-handling-policy=disable_non_proxied_udp", "--disable-quic"])
            p.ArgumentList.Add(s);
        p.Environment.Clear();
        foreach (string k in (string[])["PATH", "LANG", "FONTCONFIG_PATH", "SystemRoot", "SystemDrive", "windir", "ProgramFiles", "ProgramFiles(x86)", "ProgramW6432", "ProgramData",
            "USERPROFILE", "LOCALAPPDATA", "APPDATA"])             // (the last three: without them Chrome on Windows takes any profile for the usual one, and wants none of this)
            if (Environment.GetEnvironmentVariable(k) is { } v)
                p.Environment[k] = v;
        foreach (string k in OperatingSystem.IsWindows() ? (string[])["TEMP", "TMP"] : ["HOME", "TMPDIR", "XDG_CONFIG_HOME", "XDG_CACHE_HOME"])
            p.Environment[k] = folder;
        Process started;
        try
        {
            started = Process.Start(p)!;
            toIt?.DisposeLocalCopyOfClientHandle();                 // (so that the pipes end when it ends)
            fromIt?.DisposeLocalCopyOfClientHandle();
        }
        catch
        {
            a.Dispose();
            b.Dispose();
            Directory.Delete(folder, true);
            throw;
        }
        started.OutputDataReceived += (_, _) => { };
        string last = "";                                           // (read, so that it never waits for a reader)
        started.ErrorDataReceived += (_, e) => last = e.Data is { Length: > 0 } s ? s : last;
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
        catch (Exception e)
        {
            await c.DisposeAsync();
            throw new IOException(e.Message + (last.Length > 0 ? " It says: " + last : ""), e);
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
            {
                _to.Write(b);
                _to.Flush();
            }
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
                if (n == 0)
                    break;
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
            if (_from.CanWrite)
                _from.Write([0]);                                   // (its reader waits: something to wake it)
        }
        catch (IOException)
        {
        }
        await Task.Delay(50);
        _to.Dispose();
        _from.Dispose();
        _p.Dispose();
        for (int i = 0; i < 20; i++)
            try
            {
                Directory.Delete(_folder, true);
                break;
            }
            catch (Exception e) when (e is IOException or UnauthorizedAccessException)
            {
                await Task.Delay(100);                              // (Windows: the last of its processes holds a file yet)
            }
    }
}

/// <summary>The browser says no to something it was asked.</summary>
public sealed class BrowserFault(string message) : Exception(message);
