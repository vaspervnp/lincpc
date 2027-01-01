using System.Collections.Concurrent;
using System.Net;
using System.Security.Cryptography;
using Microsoft.Extensions.Options;

namespace LinCPC.Bridge.Reader;

/// <summary>
/// The passes of the Amstrads that read the web through here. One asks for it and sends it along with each page it asks for, from
/// the same address, for half a day. It is no secret between the Amstrad and the bridge: it keeps out what a page in a browser of
/// this network may ask for, since that cannot send such a header here. In memory: when the bridge starts again, the Amstrads ask
/// for others.
/// </summary>
public sealed class ReaderPass(IOptions<ReaderOptions> options)
{
    public static readonly TimeSpan Good = TimeSpan.FromHours(12);
    const string Signs = "abcdefghijkmnpqrstuvwxyz23456789";
    const int Most = 8;                                     // for one address
    int _n;

    public sealed class One(IPAddress from, int n)
    {
        public IPAddress From { get; } = from;
        public string User { get; } = $"{from} {n}";        // (two emulators on one PC have one address)
        public DateTime Until { get; } = DateTime.UtcNow + Good;
        public SemaphoreSlim AtOnce { get; } = new(3);
        internal long Minute;
        internal int Asked;
    }

    readonly ConcurrentDictionary<string, One> _all = new();

    public string New(IPAddress from)
    {
        foreach (var (k, o) in _all)
            if (o.Until < DateTime.UtcNow)
                _all.TryRemove(k, out _);
        foreach (var (k, _) in _all.Where(p => p.Value.From.Equals(from)).OrderByDescending(p => p.Value.Until).Skip(Most - 1).ToList())
            _all.TryRemove(k, out _);
        string pass = RandomNumberGenerator.GetString(Signs, 20);
        _all[pass] = new One(from, Interlocked.Increment(ref _n));
        return pass;
    }

    public One? Find(string? pass, IPAddress? from)
        => pass != null && _all.TryGetValue(pass, out var o) && o.Until > DateTime.UtcNow && o.From.Equals(from) ? o : null;

    /// <summary>One more request of that Amstrad: false when they were too many in this minute.</summary>
    public bool Count(One o)
    {
        long minute = Environment.TickCount64 / 60_000;
        lock (o)
        {
            if (o.Minute != minute)
                (o.Minute, o.Asked) = (minute, 0);
            return ++o.Asked <= options.Value.PerMinute;
        }
    }
}
