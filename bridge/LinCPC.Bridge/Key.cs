using System.Collections.Concurrent;
using System.Net;
using System.Security.Cryptography;
using System.Text;

namespace LinCPC.Bridge;

/// <summary>
/// The code of this PC (plan item 254). Pages and maps are for every Amstrad of the network; what is the user's own, a folder, other
/// machines by ssh, the assistant, the calendar, the screen, is for those alone who know it. The bridge makes one up when it first
/// has such a thing to guard, and shows it at this PC; in LinCPC "bridge -k CODE" keeps it for the user who types it.
/// </summary>
public sealed class Key
{
    const string Signs = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    const int Tries = 10;                                   // wrong ones from one address in a minute
    readonly byte[] _code = [];
    readonly ConcurrentDictionary<IPAddress, (long Minute, int N)> _wrong = new();

    /// <summary>As it is written: ABCD-EFGH.</summary>
    public string Shown { get; } = "";

    /// <summary>There is something to guard.</summary>
    public bool Wanted { get; }

    public Key(Settings o, Folders f)
    {
        Wanted = o.Own;
        if (!Wanted)
            return;
        string code = Plain(o.Code), file = Path.Combine(f.Keep, "code");
        if (code.Length == 0 && File.Exists(file))
            code = Plain(File.ReadAllText(file));
        if (code.Length < 8)
        {
            code = RandomNumberGenerator.GetString(Signs, 8);
            Directory.CreateDirectory(f.Keep);
            var how = new FileStreamOptions { Mode = FileMode.Create, Access = FileAccess.Write };
            if (!OperatingSystem.IsWindows())
                how.UnixCreateMode = UnixFileMode.UserRead | UnixFileMode.UserWrite;
            using var w = new StreamWriter(file, Encoding.ASCII, how);
            w.Write(Dashed(code) + "\n");
        }
        _code = Encoding.ASCII.GetBytes(code);
        Shown = Dashed(code);
    }

    public static string Plain(string s) => string.Concat(s.Where(char.IsAsciiLetterOrDigit)).ToUpperInvariant();

    static string Dashed(string s) => string.Join('-', s.Chunk(4).Select(c => new string(c)));

    /// <summary>200: the request knows it; 401: it does not; 429: too many wrong ones came from there just now.</summary>
    public int Check(HttpContext c)
    {
        string said = Plain(c.Request.Headers["Key"].ToString());
        if (!Wanted || said.Length == 0)
            return 401;
        var from = c.Connection.RemoteIpAddress ?? IPAddress.None;
        long minute = Environment.TickCount64 / 60_000;
        var (m, n) = _wrong.GetValueOrDefault(from);
        if (m == minute && n >= Tries)
            return 429;
        if (CryptographicOperations.FixedTimeEquals(Encoding.ASCII.GetBytes(said), _code))
            return 200;
        _wrong[from] = (minute, m == minute ? n + 1 : 1);
        if (_wrong.Count > 1000)
            _wrong.Clear();
        return 401;
    }
}

/// <summary>On a path: only for who knows the code.</summary>
public static class KeyFilter
{
    public static TBuilder ForOwn<TBuilder>(this TBuilder b) where TBuilder : IEndpointConventionBuilder
        => b.AddEndpointFilter(async (x, next) => x.HttpContext.RequestServices.GetRequiredService<Key>().Check(x.HttpContext) switch
        {
            200 => await next(x),
            429 => Results.Text("Too many wrong codes: wait a minute\n", "text/plain", Encoding.ASCII, 429),
            _ => Results.Text(x.HttpContext.Request.Headers.ContainsKey("Key") ? "That is not this PC's code: bridge -k CODE\n" : "The PC's code is wanted: bridge -k CODE\n", "text/plain", Encoding.ASCII, 401)
        });
}
