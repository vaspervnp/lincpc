using System.Security.Cryptography;
using System.Text;
using LinCPC.Fetch;

namespace LinCPC.Bridge.Files;

/// <summary>Why something was not done: a line for the person at the Amstrad.</summary>
public sealed class FileFault(string why, int status = 400) : Exception(why)
{
    public int Status { get; } = status;
}

/// <summary>A file or a directory of the folder: its own name, and the one that LinCPC calls it by.</summary>
public sealed record Entry(string Name, string Short, bool Dir, long Size, DateTime When);

/// <summary>
/// The folder of this PC that the Amstrads see (plan item 254). Nothing outside it can be reached: a path is walked from its top, each
/// name looked for among those that are there, and links are not followed. Nothing in it is lost either: what is replaced or
/// deleted goes into the folder .lincpc-old in it.
/// Names of LinCPC have 14 letters. One that is longer, or has others than those of ASCII, is called by a short name made of it:
/// "Letter to the bank.docx" is Letter~k7.docx, as long as it has that name.
/// </summary>
public sealed class Share(Settings o)
{
    public const string Old = ".lincpc-old";
    public const long Most = 64L << 20;
    const int Longest = 14;
    readonly string _root = o.Files.Length > 0 ? Path.TrimEndingDirectorySeparator(Path.GetFullPath(o.Files)) : "";

    public bool On => _root.Length > 0;
    public bool ReadOnly => o.ReadOnly;
    public string Root => _root;

    // ---- names -----------------------------------------------------------------------------------------------
    static readonly string[] Latin = ["a", "v", "g", "d", "e", "z", "i", "th", "i", "k", "l", "m", "n", "x", "o", "p", "r", "s", "s", "t", "y", "f", "ch", "ps", "o"];

    static bool Simple(char c) => char.IsAsciiLetterOrDigit(c) || c is '.' or '_' or '-' or '+' or '~';

    static string Ascii(string s)
    {
        var b = new StringBuilder();
        foreach (char c in Letters.Of(s).Normalize(NormalizationForm.FormD))
        {
            char low = char.ToLowerInvariant(c);
            if (low is >= 'α' and <= 'ω')
            {
                string l = Latin[low - 'α'];
                b.Append(low == c ? l : char.ToUpperInvariant(l[0]) + l[1..]);
            }
            else if (Simple(c))
                b.Append(c);
            else if (c == ' ' && b.Length > 0 && b[^1] != '-')
                b.Append('-');
        }
        return b.ToString();
    }

    static string Shorter(string name, int salt)
    {
        string ext = Ascii(Path.GetExtension(name)), stem = Ascii(Path.GetFileNameWithoutExtension(name)).Trim('.', '-');
        if (ext.Length is < 2 or > 5)
            ext = "";
        uint h = BitConverter.ToUInt32(SHA256.HashData(Encoding.UTF8.GetBytes(salt + name)));
        const string signs = "abcdefghijkmnpqrstuvwxyz23456789";
        string mark = $"~{signs[(int)(h & 31)]}{signs[(int)(h >> 5 & 31)]}";
        stem = stem[..Math.Min(stem.Length, Longest - ext.Length - mark.Length)].TrimEnd('-');
        return (stem.Length > 0 ? stem : "x") + mark + ext;
    }

    /// <summary>All that is in a directory: directories first, each kind by its names.</summary>
    public List<Entry> List(string dir)
    {
        var all = new List<(FileSystemInfo I, bool Dir)>();
        try
        {
            foreach (var i in new DirectoryInfo(dir).EnumerateFileSystemInfos("*", new EnumerationOptions { IgnoreInaccessible = true, AttributesToSkip = FileAttributes.Hidden | FileAttributes.System }))
            {
                if (i.Name.StartsWith('.') || i.Attributes.HasFlag(FileAttributes.ReparsePoint) && i.LinkTarget != null)
                    continue;
                all.Add((i, i is DirectoryInfo));
            }
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            throw new FileFault("The PC does not let its bridge read that", 403);
        }
        var taken = new HashSet<string>(StringComparer.OrdinalIgnoreCase);
        var names = new Dictionary<string, string>();
        foreach (var (i, _) in all)
            if (i.Name.Length <= Longest && i.Name.All(Simple))
                taken.Add(names[i.Name] = i.Name);
        foreach (string n in all.Select(a => a.I.Name).Where(n => !names.ContainsKey(n)).Order(StringComparer.Ordinal))
            for (int salt = 0; ; salt++)
                if (taken.Add(names[n] = Shorter(n, salt)))
                    break;
        return [.. all.Select(a => new Entry(a.I.Name, names[a.I.Name], a.Dir, a.I is FileInfo f ? f.Length : 0, a.I.LastWriteTime))
            .OrderByDescending(e => e.Dir).ThenBy(e => e.Name, StringComparer.CurrentCultureIgnoreCase).ThenBy(e => e.Name, StringComparer.Ordinal)];
    }

    static Entry? Among(List<Entry> all, string name)
        => all.Find(e => e.Name == name) ?? all.Find(e => e.Short == name)
           ?? all.Find(e => e.Short.Equals(name, StringComparison.OrdinalIgnoreCase)) ?? all.Find(e => e.Name.Equals(name, StringComparison.OrdinalIgnoreCase));

    /// <summary>What a path of LinCPC's means here: where it is, its short names from the top, and the thing itself (null: the top).</summary>
    public (string Full, string Short, Entry? E) Find(string path)
    {
        var at = new List<(string Full, string Short, Entry E)>();
        foreach (string part in path.Split('/', '\\'))
        {
            if (part is "" or ".")
                continue;
            if (part == "..")
            {
                if (at.Count > 0)
                    at.RemoveAt(at.Count - 1);
                continue;
            }
            var (full, name, e) = at.Count > 0 ? at[^1] : (_root, "", null);
            if (e is { Dir: false })
                throw new FileFault("That is no directory");
            var next = Among(List(full), part) ?? throw new FileFault("There is no such thing in the PC's folder", 404);
            at.Add((Path.Combine(full, next.Name), name + "/" + next.Short, next));
        }
        return at.Count > 0 ? at[^1] : (_root, "/", null);
    }

    public string Directory(string path, out string named)
    {
        var (full, name, e) = Find(path);
        named = name;
        return e is { Dir: false } ? throw new FileFault("That is a file") : full;
    }

    // ---- changes ---------------------------------------------------------------------------------------------
    void Writable()
    {
        if (ReadOnly)
            throw new FileFault("The PC's folder is only for reading", 403);
    }

    static readonly string[] Reserved = ["CON", "PRN", "AUX", "NUL"];

    static string Good(string name)
    {
        name = name.Trim().TrimEnd('.');
        string stem = name.Split('.')[0].ToUpperInvariant();
        if (name.Length is 0 or > 120 || name[0] == '.' || name.Any(c => c < 32 || "/\\:*?\"<>|".Contains(c)) || Reserved.Contains(stem)
            || stem.Length == 4 && stem[..3] is "COM" or "LPT" && char.IsAsciiDigit(stem[^1]))
            throw new FileFault("The PC takes no such name");
        return name;
    }

    /// <summary>Out of the way, where it can be had from at the PC: the folder's .lincpc-old.</summary>
    void Away(string full)
    {
        string old = Path.Combine(_root, Old);
        var d = System.IO.Directory.CreateDirectory(old);
        if (OperatingSystem.IsWindows())
            d.Attributes |= FileAttributes.Hidden;
        string name = Path.GetFileName(full), when = DateTime.Now.ToString("yyyy-MM-dd HH.mm.ss "), to = Path.Combine(old, when + name);
        for (int k = 2; Path.Exists(to); k++)
            to = Path.Combine(old, $"{when}({k}) {name}");
        if (System.IO.Directory.Exists(full))
            System.IO.Directory.Move(full, to);
        else
            File.Move(full, to);
    }

    static T Did<T>(Func<T> f)
    {
        try
        {
            return f();
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException)
        {
            throw new FileFault(e is UnauthorizedAccessException ? "The PC does not let its bridge write there" : "The PC could not do it: the disc is full, or the file is in use", 409);
        }
    }

    /// <summary>A file comes: whole, and then in the place of the one of that name. Its short name.</summary>
    public async Task<string> Put(string dir, string name, Stream from, long length, CancellationToken stop)
    {
        Writable();
        if (length > Most)
            throw new FileFault("The file is too large", 413);
        string full = Directory(dir, out _);
        var there = Among(List(full), name);
        if (there is { Dir: true })
            throw new FileFault("There is a directory of that name");
        string real = there?.Name ?? Good(name), part = Path.Combine(full, $".lincpc-{RandomNumberGenerator.GetHexString(8, true)}.part");
        try
        {
            await using (var f = Did(() => new FileStream(part, FileMode.CreateNew, FileAccess.Write)))
            {
                var b = new byte[64 * 1024];
                long got = 0;
                for (int n; (n = await from.ReadAsync(b, stop)) > 0; got += n)
                {
                    int k = n;
                    Did(() => { f.Write(b, 0, k); return 0; });
                }
                if (got != length)
                    throw new FileFault("The file did not come whole: nothing was changed");
            }
            string to = Path.Combine(full, real);
            return Did(() =>
            {
                if (there != null)
                    Away(to);
                File.Move(part, to);
                return Among(List(full), real)?.Short ?? real;
            });
        }
        finally
        {
            if (File.Exists(part))
                File.Delete(part);
        }
    }

    public string NewDirectory(string dir, string name)
    {
        Writable();
        string full = Directory(dir, out _);
        if (Among(List(full), name) != null)
            throw new FileFault("There is something of that name already", 409);
        Did(() => System.IO.Directory.CreateDirectory(Path.Combine(full, Good(name))));
        return Among(List(full), name)?.Short ?? name;
    }

    public void Delete(string path)
    {
        Writable();
        var (full, _, e) = Find(path);
        if (e == null)
            throw new FileFault("The folder itself stays");
        Did(() => { Away(full); return 0; });
    }

    /// <summary>Another name, or into another directory, or both.</summary>
    public void Rename(string path, string to)
    {
        Writable();
        var (full, _, e) = Find(path);
        if (e == null)
            throw new FileFault("The folder itself stays");
        string into, name;
        try
        {
            into = Directory(to, out _);                    // (a directory that is there: into it)
            name = e.Name;
        }
        catch (FileFault)
        {
            int i = to.TrimEnd('/').LastIndexOf('/');
            into = Directory(i < 0 ? Up(path) : to[..i], out _);
            name = Good(to.TrimEnd('/')[(i + 1)..]);
        }
        string there = Path.Combine(into, name);
        if (e.Dir && (there + Path.DirectorySeparatorChar).StartsWith(full + Path.DirectorySeparatorChar, StringComparison.OrdinalIgnoreCase) && !there.Equals(full, StringComparison.OrdinalIgnoreCase))
            throw new FileFault("A directory cannot go into itself");
        if (Among(List(into), name) is { } x && Path.Combine(into, x.Name) != full)
            throw new FileFault("There is something of that name already", 409);
        Did(() =>
        {
            if (e.Dir)
                System.IO.Directory.Move(full, there);
            else
                File.Move(full, there);
            return 0;
        });
    }

    static string Up(string path)
    {
        path = path.TrimEnd('/');
        int i = path.LastIndexOf('/');
        return i < 0 ? "" : path[..i];
    }
}
