using System.Text.Json;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Services;

public record ReleaseFile(string Name, string Group, string Text, long Size, string Sha256);
public record ReleasePackage(string Name, string Version, string Text, string Group);
public record ReleaseInfo(string Release, string Date, ReleaseFile[] Files, ReleasePackage[] Packages, Dictionary<string, string> Groups);

/// <summary>What there is to download: the directory that "make site" fills (files.json says what is in it).</summary>
public sealed class Release(IOptions<SiteOptions> o, IWebHostEnvironment env, ILogger<Release> log)
{
    static readonly JsonSerializerOptions Json = new(JsonSerializerDefaults.Web);
    readonly Lock _lock = new();
    DateTime _read;
    ReleaseInfo? _info;

    public string? Folder => o.Value.Files.Length == 0 ? null : Path.GetFullPath(o.Value.Files, env.ContentRootPath);

    /// <summary>Null when nothing has been put there yet. Read again when the file is a new one.</summary>
    public ReleaseInfo? Info
    {
        get
        {
            string? file = Folder == null ? null : Path.Combine(Folder, "files.json");
            if (file == null || !File.Exists(file))
                return null;
            DateTime at = File.GetLastWriteTimeUtc(file);
            lock (_lock)
            {
                if (at != _read)
                    try
                    {
                        _info = JsonSerializer.Deserialize<ReleaseInfo>(File.ReadAllText(file), Json);
                        _read = at;
                    }
                    catch (Exception e) when (e is JsonException or IOException)
                    {
                        log.LogError(e, "files.json cannot be read");
                    }
                return _info;
            }
        }
    }
}
