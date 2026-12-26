using Microsoft.AspNetCore.Identity.EntityFrameworkCore;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Data;

public class Db(DbContextOptions<Db> options) : IdentityUserContext<AppUser>(options)
{
    public DbSet<Work> Works => Set<Work>();
    public DbSet<Score> Scores => Set<Score>();
    public DbSet<Device> Devices => Set<Device>();
    public DbSet<LoginCode> LoginCodes => Set<LoginCode>();
    public DbSet<Report> Reports => Set<Report>();

    protected override void OnModelCreating(ModelBuilder b)
    {
        base.OnModelCreating(b);
        b.Entity<Work>().HasIndex(w => new { w.UserId, w.FileName }).IsUnique();
        b.Entity<Work>().HasIndex(w => new { w.Kind, w.Changed });
        b.Entity<Score>().HasIndex(s => new { s.Game, s.UserId }).IsUnique();
        b.Entity<LoginCode>().HasIndex(c => c.Lookup).IsUnique();
    }
}
