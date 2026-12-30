using System.Collections.Concurrent;
using System.Net;
using System.Security.Cryptography;
using LinCPC.Web.Services;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Reader;

/// <summary>
/// The passes of those who read the web through the site. An Amstrad gets one with a signed request (Devices), and sends
/// it along with each page it asks for: no secret of the account's, only good for this, from the same address of the
/// internet, for half a day. In memory: when the site starts again, the Amstrads ask for others.
/// </summary>
public sealed class ReaderPass(IOptions<ReaderOptions> options)
{
    public static readonly TimeSpan Good = TimeSpan.FromHours(12);
    const string Letters = "abcdefghijkmnpqrstuvwxyz23456789";

    public sealed class One(string user, IPAddress? from)
    {
        public string User { get; } = user;
        public IPAddress? From { get; } = from;
        public DateTime Until { get; } = DateTime.UtcNow + Good;
        public SemaphoreSlim AtOnce { get; } = new(3);
        internal long Minute;
        internal int Asked;
    }

    readonly ConcurrentDictionary<string, One> _all = new();

    public string New(string user, IPAddress? from)
    {
        foreach (var (k, o) in _all)
            if (o.Until < DateTime.UtcNow || (o.User == user && Equals(o.From, from)))
                _all.TryRemove(k, out _);
        string pass = RandomNumberGenerator.GetString(Letters, 20);
        _all[pass] = new One(user, from);
        return pass;
    }

    public One? Find(string? pass, IPAddress? from)
        => pass != null && _all.TryGetValue(pass, out var o) && o.Until > DateTime.UtcNow && Equals(o.From, from) ? o : null;

    /// <summary>One more request of that person: false when they were too many in this minute.</summary>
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
