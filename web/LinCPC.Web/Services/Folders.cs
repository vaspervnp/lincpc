using Microsoft.Extensions.Options;

namespace LinCPC.Web.Services;

/// <summary>Where the site writes. Everything of it is under one directory, which is what to back up.</summary>
public sealed class SiteFolders
{
    public string Root { get; }
    public string Works { get; }
    public string Mail { get; }
    public string Keys { get; }
    public string Database => Path.Combine(Root, "site.db");

    public SiteFolders(IOptions<SiteOptions> o, IWebHostEnvironment env) : this(o.Value, env.ContentRootPath) { }

    public SiteFolders(SiteOptions o, string root)
    {
        Root = Path.GetFullPath(o.Data, root);
        Works = Path.Combine(Root, "works");
        Mail = Path.Combine(Root, "mail");
        Keys = Path.Combine(Root, "keys");
        foreach (string d in new[] { Works, Mail, Keys })
            Directory.CreateDirectory(d);
    }

    public string Work(int id) => Path.Combine(Works, id + ".bin");

    /// <summary>The whole file, or none of it: written beside and moved into its place.</summary>
    public async Task WriteWork(int id, ReadOnlyMemory<byte> bytes)
    {
        string to = Work(id), tmp = to + ".new";
        await File.WriteAllBytesAsync(tmp, bytes);
        File.Move(tmp, to, overwrite: true);
    }
}
