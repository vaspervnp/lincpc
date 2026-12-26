using System.Security.Cryptography;
using LinCPC.Web.Data;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Services;

/// <summary>The works: their lines in the database and their files, always the two together.</summary>
public sealed class WorkStore(Db db, SiteFolders folders)
{
    public IQueryable<Work> Seen => db.Works.Include(w => w.User).Where(w => !w.Hidden && !w.User.Blocked);

    public IQueryable<Work> Find(Kind? kind, string? words)
    {
        var q = Seen;
        if (kind != null)
            q = q.Where(w => w.Kind == kind);
        if (!string.IsNullOrWhiteSpace(words))
        {
            string like = "%" + words.Trim().Replace("\\", "\\\\").Replace("%", "\\%").Replace("_", "\\_") + "%";
            q = q.Where(w => EF.Functions.Like(w.Title, like, "\\") || EF.Functions.Like(w.FileName, like, "\\")
                             || EF.Functions.Like(w.Description, like, "\\") || EF.Functions.Like(w.User.UserName!, like, "\\"));
        }
        return q.OrderByDescending(w => w.Changed).ThenByDescending(w => w.Id);
    }

    /// <summary>A work of that person: a new one, or the one of that file name anew. An error is in English, for an Amstrad.</summary>
    public async Task<(Work? Work, bool Anew, string? Error)> Put(AppUser user, Kind kind, string name, string title,
                                                                 string text, ReadOnlyMemory<byte> file)
    {
        if (!WorkRules.IsName(name))
            return (null, false, "a file's name has 1 to 14 letters, digits, . - or _");
        if (file.Length > Limits.FileSize)
            return (null, false, $"a file has at most {Limits.FileSize / 1024}K");
        if (WorkRules.Wrong(kind, name, file.Span) is { } wrong)
            return (null, false, wrong);
        var now = DateTime.UtcNow;
        var old = await db.Works.FirstOrDefaultAsync(w => w.UserId == user.Id && w.FileName == name);
        if (old is { Hidden: true })
            return (null, false, "that work was taken off by an administrator");
        var mine = db.Works.Where(w => w.UserId == user.Id);
        if (old == null && await mine.CountAsync() >= Limits.WorksEach)
            return (null, false, $"you have {Limits.WorksEach} works here: remove one first");
        if (await mine.SumAsync(w => (long)w.Size) - (old?.Size ?? 0) + file.Length > Limits.BytesEach)
            return (null, false, $"your works would be more than {Limits.BytesEach >> 20}M: remove one first");
        if (await mine.CountAsync(w => w.Changed > now.AddDays(-1)) >= Limits.WorksADay)
            return (null, false, "enough for today: go on tomorrow");
        var work = old ?? new Work { UserId = user.Id, FileName = name, Title = title, Created = now };
        work.Kind = kind;
        work.Title = title.Length > 0 ? title : old?.Title is { Length: > 0 } t ? t : name;
        if (text.Length > 0)
            work.Description = text;
        work.Size = file.Length;
        work.Sha256 = Convert.ToHexStringLower(SHA256.HashData(file.Span));
        work.Changed = now;
        await using var all = await db.Database.BeginTransactionAsync();
        if (old == null)
            db.Works.Add(work);
        await db.SaveChangesAsync();
        await folders.WriteWork(work.Id, file);
        await all.CommitAsync();
        return (work, old != null, null);
    }

    public async Task Remove(params Work[] works)
    {
        var ids = works.Select(w => w.Id).ToArray();
        await db.Reports.Where(r => ids.Contains(r.WorkId)).ExecuteDeleteAsync();
        await db.Works.Where(w => ids.Contains(w.Id)).ExecuteDeleteAsync();
        foreach (int id in ids)
            File.Delete(folders.Work(id));
    }

    public Task<byte[]> Bytes(Work w) => File.ReadAllBytesAsync(folders.Work(w.Id));

    public Task Counted(Work w) => db.Works.Where(x => x.Id == w.Id).ExecuteUpdateAsync(s => s.SetProperty(x => x.Downloads, x => x.Downloads + 1));

    /// <summary>All that a person has here goes, and then the account itself.</summary>
    public async Task RemovePerson(AppUser user, Func<Task<Microsoft.AspNetCore.Identity.IdentityResult>> account)
    {
        await Remove(await db.Works.AsNoTracking().Where(w => w.UserId == user.Id).ToArrayAsync());
        await db.Scores.Where(s => s.UserId == user.Id).ExecuteDeleteAsync();
        await db.Devices.Where(d => d.UserId == user.Id).ExecuteDeleteAsync();
        await db.LoginCodes.Where(c => c.UserId == user.Id).ExecuteDeleteAsync();
        if (await account() is { Succeeded: false } r)
            throw new InvalidOperationException("An account was not deleted: " + r);
    }
}
