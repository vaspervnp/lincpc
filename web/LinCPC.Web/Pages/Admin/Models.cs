using LinCPC.Web.Data;
using LinCPC.Web.Services;
using Microsoft.AspNetCore.Identity;
using Microsoft.AspNetCore.Mvc;
using Microsoft.AspNetCore.Mvc.Filters;
using Microsoft.AspNetCore.Mvc.RazorPages;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Pages.Admin;

/// <summary>For those whose address is in Site:Admins: to everybody else there is no such page.</summary>
public class AdminModel(Db db, Person person, UserManager<AppUser> users) : PageModel
{
    public Report[] Reports { get; private set; } = [];
    public Work[] Hidden { get; private set; } = [];
    public string?[] Blocked { get; private set; } = [];
    public int People { get; private set; }
    public int Works { get; private set; }
    public int Scores { get; private set; }

    public override async Task OnPageHandlerExecutionAsync(PageHandlerExecutingContext c, PageHandlerExecutionDelegate next)
    {
        if (!await person.IsAdmin())
            c.Result = NotFound();
        else
            await next();
    }

    public async Task OnGet()
    {
        Reports = await db.Reports.Include(r => r.Work.User).Where(r => !r.Done).OrderBy(r => r.When).Take(50).ToArrayAsync();
        Hidden = await db.Works.Include(w => w.User).Where(w => w.Hidden).OrderByDescending(w => w.Changed).Take(50).ToArrayAsync();
        Blocked = await db.Users.Where(u => u.Blocked).Select(u => u.UserName).ToArrayAsync();
        (People, Works, Scores) = (await db.Users.CountAsync(), await db.Works.CountAsync(), await db.Scores.CountAsync());
    }

    public async Task<IActionResult> OnPostHide(int id, bool hidden)
    {
        await db.Works.Where(w => w.Id == id).ExecuteUpdateAsync(s => s.SetProperty(w => w.Hidden, hidden));
        await db.Reports.Where(r => r.WorkId == id).ExecuteUpdateAsync(s => s.SetProperty(r => r.Done, true));
        return Redirect("/admin");
    }

    public async Task<IActionResult> OnPostDone(int id)
    {
        await db.Reports.Where(r => r.Id == id).ExecuteUpdateAsync(s => s.SetProperty(r => r.Done, true));
        return Redirect("/admin");
    }

    public async Task<IActionResult> OnPostBlock(string? name, bool blocked)
    {
        if (await users.FindByNameAsync(name ?? "") is { } u && u.Id != (await person.User())?.Id)
        {
            u.Blocked = blocked;
            await users.UpdateSecurityStampAsync(u);        // (this saves both; the cookies of a blocked one end)
        }
        return Redirect("/admin");
    }
}
