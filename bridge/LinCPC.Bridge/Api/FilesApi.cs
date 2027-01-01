using System.Text;
using LinCPC.Bridge.Files;
using LinCPC.Fetch;
using Microsoft.AspNetCore.Http.Features;

namespace LinCPC.Bridge.Api;

/// <summary>
/// The folder of this PC (Share; plan item 254), for the program PC of the desktop and the command pc. Every request has the code of
/// the PC in a header (Key). p: a path in the folder, by the names that LinCPC has for them, or by their own.
/// </summary>
public static class FilesApi
{
    const int Record = 64;
    static readonly string[] Pictures = [".jpg", ".jpeg", ".png", ".webp", ".gif", ".bmp"];

    static IResult Say(string text, int status = 200) => Results.Text(text + "\n", "text/plain", Encoding.UTF8, status);

    static bool Picture(string name) => Pictures.Contains(Path.GetExtension(name).ToLowerInvariant());

    static string Size(long n) => n < 100_000 ? n.ToString() : n < 10L << 20 ? (n >> 10) + "K" : n < 10L << 30 ? (n >> 20) + "M" : (n >> 30) + "G";

    /// <summary>At most so many bytes of UTF-8, no letter cut in two.</summary>
    static byte[] Bytes(string s, int most)
    {
        byte[] b = Encoding.UTF8.GetBytes(s);
        if (b.Length <= most)
            return b;
        while (most > 0 && (b[most] & 0xC0) == 0x80)
            most--;
        return b[..most];
    }

    public static void MapFiles(this WebApplication app)
    {
        var g = app.MapGroup("/api/files").ForOwn();
        g.AddEndpointFilter(async (x, next) =>
        {
            try
            {
                return await next(x);
            }
            catch (FileFault e)
            {
                return Say(e.Message, e.Status);
            }
            catch (PageFault e)
            {
                return Say(e.Message, 400);
            }
        });

        // ---- a directory. As text: "d" or "f", the size, the date and the time, the short name, the own name if it is another, with
        //      TABs between. r=1, for the window: records of 64 bytes, the first "D", how many there are (2 bytes), and the path;
        //      then the kind (d, f, p a picture), the size (6 bytes), the short name (15), the own name (42), each text ended by a 0
        g.MapGet("/list", (Share s, string? p, int? r, int? from, int? n) =>
        {
            string full = s.Directory(p ?? "", out string named);
            var all = s.List(full);
            if (r != 1)
                return Say(string.Join('\n', all.Select(e => $"{(e.Dir ? 'd' : 'f')}\t{e.Size}\t{e.When:yyyy-MM-dd HH:mm}\t{e.Short}{(e.Name == e.Short ? "" : "\t" + Letters.Of(e.Name))}").Append("end")));
            var some = all.Skip(Math.Max(0, from ?? 0)).Take(Math.Clamp(n ?? 500, 0, 1000)).ToList();
            var o = new byte[Record * (some.Count + 1)];
            o[0] = (byte)'D';
            (o[1], o[2]) = ((byte)Math.Min(all.Count, 65535), (byte)(Math.Min(all.Count, 65535) >> 8));
            Bytes(named, Record - 4).CopyTo(o, 3);
            for (int i = 0; i < some.Count; i++)
            {
                var e = some[i];
                var at = o.AsSpan(Record * (i + 1), Record);
                at[0] = (byte)(e.Dir ? 'd' : Picture(e.Name) ? 'p' : 'f');
                if (!e.Dir)
                    Encoding.ASCII.GetBytes(Size(e.Size), at[1..7]);
                Encoding.ASCII.GetBytes(e.Short, at[7..21]);
                Bytes(Letters.Of(e.Name), Record - 23).CopyTo(at[22..]);
            }
            return Results.Bytes(o);
        });

        // ---- the short name of what is at a path (nothing for the folder itself), and what it is
        g.MapGet("/name", (Share s, string? p) =>
        {
            var (_, named, e) = s.Find(p ?? "");
            return Say((e?.Short ?? "") + "\n" + (e is { Dir: false } ? "f" : "d"));
        });

        // ---- a file as it is; scr=0, 1, 2: a picture as a screen in that mode
        g.MapGet("/get", async (Share s, string? p, int? scr, HttpContext c) =>
        {
            var (full, named, e) = s.Find(p ?? "");
            if (e == null || e.Dir)
                throw new FileFault("That is a directory");
            if (e.Size > Share.Most)
                throw new FileFault("The file is too large", 413);
            FileStream f;
            try
            {
                f = new FileStream(full, FileMode.Open, FileAccess.Read, FileShare.ReadWrite | FileShare.Delete);
            }
            catch (Exception x) when (x is IOException or UnauthorizedAccessException)
            {
                throw new FileFault("The PC does not let its bridge read that", 403);
            }
            if (scr == null)
                return Results.Stream(f, "application/octet-stream");
            await using (f)
            {
                var b = new byte[f.Length];
                await f.ReadExactlyAsync(b, c.RequestAborted);
                return Results.Bytes(ScreenPicture.Make(b, Math.Clamp(scr.Value, 0, 2), named[(named.LastIndexOf('/') + 1)..]));
            }
        });

        // ---- a file comes into the directory p, by the name n; what comes back is the name it has here
        g.MapPost("/put", async (Share s, string? p, string? n, HttpContext c) =>
        {
            if (c.Request.ContentLength is not { } length)
                throw new FileFault("How long is it?", 411);
            if (length > Share.Most)
                throw new FileFault("The file is too large", 413);
            if (c.Features.Get<IHttpMaxRequestBodySizeFeature>() is { IsReadOnly: false } size)
                size.MaxRequestBodySize = length;
            return Say(await s.Put(p ?? "", n ?? "", c.Request.Body, length, c.RequestAborted));
        });

        // ---- w: mkdir (the directory n in p), rm, mv (to t)
        g.MapPost("/do", (Share s, string? w, string? p, string? n, string? t) =>
        {
            switch (w)
            {
                case "mkdir": return Say(s.NewDirectory(p ?? "", n ?? ""));
                case "rm": s.Delete(p ?? ""); return Say("done");
                case "mv": s.Rename(p ?? "", t ?? ""); return Say("done");
                default: throw new FileFault("That is not done here");
            }
        });
    }
}
