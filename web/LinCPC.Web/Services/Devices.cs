using System.Security.Cryptography;
using System.Text;
using LinCPC.Fetch;
using LinCPC.Web.Data;
using Microsoft.AspNetCore.DataProtection;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Services;

/// <summary>
/// The login of an Amstrad. It speaks plain http (the M4 Board has no TLS), so nothing secret may ever
/// travel: the code that the person reads in the browser and types on the Amstrad is not sent, only a hash
/// that finds it; both sides make a key of the code and a number of the server's, and every request
/// afterwards is signed with that key and counted (docs/COMMUNITY.md has the protocol).
/// </summary>
public sealed class Devices(Db db, IDataProtectionProvider protection)
{
    const string Letters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";          // no I, O, 0 or 1: 5 bits each
    readonly IDataProtector _seal = protection.CreateProtector("LinCPC.Device");

    static byte[] Sha(string s) => SHA256.HashData(Encoding.ASCII.GetBytes(s));

    public static string Lookup(string code) => Convert.ToHexStringLower(Sha("LinCPC find " + code))[..16];
    public static byte[] Key(string code, string nonce) => Sha("LinCPC key " + code + " " + nonce);
    public static string Sign(byte[] key, string text)
        => Convert.ToHexStringLower(HMACSHA256.HashData(key, Encoding.ASCII.GetBytes(text)));

    /// <summary>A new code for that person, as it is shown: XXXX-XXXX-XXXX. The ones before it are void.</summary>
    public async Task<string> NewCode(AppUser user)
    {
        var now = DateTime.UtcNow;
        await db.LoginCodes.Where(c => c.UserId == user.Id || c.Expires < now).ExecuteDeleteAsync();
        string code = RandomNumberGenerator.GetString(Letters, 12);
        db.LoginCodes.Add(new LoginCode { UserId = user.Id, Lookup = Lookup(code), Code = _seal.Protect(code), Expires = now + Limits.Code });
        await db.SaveChangesAsync();
        return $"{code[..4]}-{code[4..8]}-{code[8..]}";
    }

    /// <summary>The code that hash belongs to is used up; the Amstrad gets a number, and proof that this is the site.</summary>
    public async Task<(string? Answer, string? Error)> Login(string lookup, string name)
    {
        var now = DateTime.UtcNow;
        var c = await db.LoginCodes.Include(x => x.User).FirstOrDefaultAsync(x => x.Lookup == lookup && x.Expires > now);
        if (c == null || c.User.Blocked || await db.LoginCodes.Where(x => x.Id == c.Id).ExecuteDeleteAsync() != 1)
            return (null, "that code is wrong, too old or was used");
        if (await db.Devices.CountAsync(d => d.UserId == c.UserId) >= Limits.DevicesEach)
        {
            int oldest = await db.Devices.Where(d => d.UserId == c.UserId).OrderBy(d => d.Seen).Select(d => d.Id).FirstAsync();
            await db.Devices.Where(d => d.Id == oldest).ExecuteDeleteAsync();
        }
        string nonce = Convert.ToHexStringLower(RandomNumberGenerator.GetBytes(8));
        byte[] key = Key(_seal.Unprotect(c.Code), nonce);
        var device = new Device { UserId = c.UserId, Name = name, Key = _seal.Protect(Convert.ToHexStringLower(key)), Created = now, Seen = now };
        db.Devices.Add(device);
        await db.SaveChangesAsync();
        string first = $"{device.Id} {nonce} {c.User.UserName}";
        return ($"{first} {Sign(key, first)[..32]}\n", null);
    }

    /// <summary>
    /// Whose request that is. It says "Device: id count signature", the signature being the first 32 digits of
    /// HMAC-SHA-256(key, "METHOD /path count length crc32"), and count more than in any request before.
    /// </summary>
    public async Task<(AppUser? User, Device? Device, string? Error)> Who(HttpRequest q, ReadOnlyMemory<byte> body)
    {
        var part = q.Headers["Device"].ToString().Split(' ');
        if (part.Length != 3 || !int.TryParse(part[0], out int id) || !long.TryParse(part[1], out long count) || count <= 0)
            return (null, null, "log in first");
        var d = await db.Devices.Include(x => x.User).FirstOrDefaultAsync(x => x.Id == id);
        if (d == null || d.User.Blocked)
            return (null, null, "this machine is not known any more: log in again");
        string text = $"{q.Method} {q.Path}{q.QueryString} {count} {body.Length} {Crc32.Of(body.Span):x8}";
        string want = Sign(Convert.FromHexString(_seal.Unprotect(d.Key)), text)[..32];
        if (!CryptographicOperations.FixedTimeEquals(Encoding.ASCII.GetBytes(want), Encoding.ASCII.GetBytes(part[2])))
            return (null, null, "wrong signature: log in again");
        var now = DateTime.UtcNow;
        if (await db.Devices.Where(x => x.Id == id && x.Count < count)
                .ExecuteUpdateAsync(s => s.SetProperty(x => x.Count, count).SetProperty(x => x.Seen, now)) == 1)
            return (d.User, d, null);
        await db.Entry(d).ReloadAsync();
        return (null, d, "count " + d.Count);           // (an Amstrad whose files were not saved: it goes on from there)
    }
}
