using System.Diagnostics;
using System.IO.Pipes;
using System.Text;

namespace LinCPC.Bridge.Shell;

/// <summary>
/// An Amstrad at one end, a program at the other, and the Screen between them (plan item 255). To the Amstrad go pieces: two bytes, how
/// long it is (the low one first; 0: the end), and that much for its terminal. For each it answers with a byte of 0 when it has
/// written it, and until then no other goes: so it is never behind, whatever the program writes. Else what comes from it is what was typed.
/// </summary>
public sealed class Terminal(Stream cpc, Process program, NamedPipeServerStream asked, int columns, int rows)
{
    const int Piece = 1500;
    readonly Screen _screen = new(columns, rows);
    readonly SemaphoreSlim _changed = new(0);
    readonly object _lock = new();
    volatile bool _dirty = true, _taken = true, _gone;
    StringBuilder? _answer;                                 // what is being typed for a question of ssh's
    bool _secret;
    TaskCompletionSource<string?>? _question;
    readonly Decoder _letters = Encoding.UTF8.GetDecoder();
    readonly List<byte> _escape = [];

    void Changed()
    {
        _dirty = true;
        if (_changed.CurrentCount == 0)
            _changed.Release();
    }

    void Show(string s)
    {
        lock (_lock)
            _screen.Write(Encoding.UTF8.GetBytes(s));
        Changed();
    }

    public async Task Run(CancellationToken stop)
    {
        using var end = CancellationTokenSource.CreateLinkedTokenSource(stop);
        var keys = program.StandardInput.BaseStream;
        _screen.Answer = s => Type(keys, Encoding.ASCII.GetBytes(s));
        Show("The PC calls ...\r\n");
        var output = Task.WhenAll(From(program.StandardOutput.BaseStream, false, end.Token), From(program.StandardError.BaseStream, true, end.Token));
        var typed = Typed(keys, end.Token);
        var questions = Questions(end.Token);
        var frames = Frames(end.Token);
        try
        {
            await Task.WhenAny(Task.WhenAll(output, program.WaitForExitAsync(end.Token)), typed);
            if (!_gone && !stop.IsCancellationRequested)
            {
                Show($"\x1b[0m\r\nThe connection is closed.\r\n");
                for (int i = 0; i < 100 && (_dirty || !_taken) && !_gone; i++)
                    await Task.Delay(50, stop);
                await cpc.WriteAsync(new byte[2], stop);
                await cpc.FlushAsync(stop);
            }
        }
        catch (Exception e) when (e is IOException or OperationCanceledException)
        {
        }
        finally
        {
            end.Cancel();
            _question?.TrySetResult(null);
            if (!program.HasExited)
                program.Kill(true);
            foreach (var t in new[] { output, typed, questions, frames })
                await t.ContinueWith(_ => { }, TaskScheduler.Default);
        }
    }

    async Task From(Stream s, bool errors, CancellationToken stop)
    {
        var b = new byte[16 * 1024];
        byte last = 0;
        for (int n; (n = await s.ReadAsync(b, stop)) > 0;)
        {
            lock (_lock)
                if (!errors)
                    _screen.Write(b.AsSpan(0, n));
                else
                    for (int i = 0; i < n; i++)             // (its own words end in a line feed alone, as on a terminal that adds the rest)
                    {
                        if (b[i] == 10 && last != 13)
                            _screen.Write("\r"u8);
                        _screen.Write(b.AsSpan(i, 1));
                        last = b[i];
                    }
            Changed();
        }
    }

    async Task Frames(CancellationToken stop)
    {
        for (; ; )
        {
            await _changed.WaitAsync(stop);
            if (!_dirty || !_taken)
                continue;
            await Task.Delay(30, stop);                     // (what comes together goes together)
            string frame;
            lock (_lock)
            {
                _dirty = false;
                frame = _screen.Frame();
            }
            byte[] b = Encoding.UTF8.GetBytes(frame);
            if (b.Length == 0)
                continue;
            _taken = false;
            for (int at = 0; at < b.Length;)
            {
                int n = Math.Min(Piece, b.Length - at);
                while (at + n < b.Length && (b[at + n] & 0xC0) == 0x80)
                    n--;
                var piece = new byte[n + 2];
                (piece[0], piece[1]) = ((byte)n, (byte)(n >> 8));
                b.AsSpan(at, n).CopyTo(piece.AsSpan(2));
                at += n;
                _taken = false;
                await cpc.WriteAsync(piece, stop);
                await cpc.FlushAsync(stop);
                while (!_taken)
                    await _changed.WaitAsync(stop);
            }
            if (_dirty)
                Changed();
        }
    }

    // ---- what is typed
    static readonly object Keys = new();

    static void Type(Stream keys, byte[] b)
    {
        try
        {
            lock (Keys)
            {
                keys.Write(b);
                keys.Flush();
            }
        }
        catch (Exception e) when (e is IOException or ObjectDisposedException)
        {
        }
    }

    async Task Typed(Stream keys, CancellationToken stop)
    {
        var b = new byte[512];
        Task<int>? reading = null;
        for (; ; )
        {
            reading ??= cpc.ReadAsync(b, stop).AsTask();
            if (_escape.Count > 0 && await Task.WhenAny(reading, Task.Delay(300, stop)) != reading)
            {
                Type(keys, [.. _escape]);                   // (ESC alone: nothing followed it)
                _escape.Clear();
                continue;
            }
            int n = await reading;
            reading = null;
            if (n == 0)
            {
                _gone = true;
                return;
            }
            var to = new List<byte>();
            for (int i = 0; i < n; i++)
            {
                if (b[i] == 0)
                {
                    _taken = true;
                    Changed();
                }
                else if (_question is { Task.IsCompleted: false })
                    Answered(b[i]);
                else
                    Cursor(b[i], to);
            }
            if (to.Count > 0)
                Type(keys, [.. to]);
        }
    }

    /// <summary>A cursor key comes as ESC [ A, a byte at a time it may be; a program may want it as ESC O A.</summary>
    void Cursor(byte c, List<byte> to)
    {
        if (_escape.Count == 0 && c != 27)
        {
            to.Add(c);
            return;
        }
        _escape.Add(c);
        if (_escape.Count == 1 || _escape.Count == 2 && c == '[')
            return;
        if (_escape.Count == 3 && c is >= (byte)'A' and <= (byte)'D' && _screen.KeysO)
            _escape[1] = (byte)'O';
        to.AddRange(_escape);
        _escape.Clear();
    }

    // ---- ssh's questions
    async Task Questions(CancellationToken stop)
    {
        for (; ; )
        {
            await asked.WaitForConnectionAsync(stop);
            try
            {
                using var w = new BinaryWriter(asked, Encoding.UTF8, true);
                using var r = new BinaryReader(asked, Encoding.UTF8, true);
                string kind = r.ReadString(), text = r.ReadString();
                _secret = kind == "" && !text.Contains("yes/no", StringComparison.Ordinal);
                lock (_lock)
                {
                    _answer = new StringBuilder();
                    _question = new TaskCompletionSource<string?>(TaskCreationOptions.RunContinuationsAsynchronously);
                }
                Show(text.ReplaceLineEndings("\r\n") + (text.EndsWith(' ') ? "" : " "));
                string? answer = await _question.Task.WaitAsync(stop);
                Show("\r\n");
                w.Write(answer != null);
                if (answer != null)
                    w.Write(answer);
                w.Flush();
                if (OperatingSystem.IsWindows())
                    asked.WaitForPipeDrain();
            }
            catch (IOException)
            {
            }
            asked.Disconnect();
        }
    }

    void Answered(byte c)
    {
        var a = _answer!;
        switch (c)
        {
            case 13 or 10: _question!.TrySetResult(a.ToString()); return;
            case 3: _question!.TrySetResult(null); return;
            case 8 or 127:
                if (a.Length > 0)
                {
                    a.Length--;
                    if (!_secret)
                        Show("\b \b");
                }
                return;
            case 21: a.Clear(); return;
        }
        Span<char> t = stackalloc char[2];
        int n = _letters.GetChars([c], t, false);
        if (c < 32 || n == 0 || a.Length > 500)
            return;
        a.Append(t[..n]);
        if (!_secret)
            Show(new string(t[..n]));
    }
}
