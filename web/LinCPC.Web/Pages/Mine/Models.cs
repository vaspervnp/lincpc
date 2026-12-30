using System.Text.Json;
using LinCPC.Web.Data;
using LinCPC.Web.Pages.Account;
using LinCPC.Web.Services;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Google;
using Microsoft.AspNetCore.Identity;
using Microsoft.AspNetCore.Mvc;
using Microsoft.AspNetCore.Mvc.RazorPages;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Pages.Mine;

/// <summary>The Amstrads of a person, the code that adds one, and the works.</summary>
public class MineModel(Db db, Person person, Devices devices, Words t) : PageModel
{
    public Device[] Machines { get; private set; } = [];
    public Work[] Works { get; private set; } = [];
    public string? Code { get; private set; }

    async Task<IActionResult> Show()
    {
        if (await person.User() is not { } u)
            return Forbid();
        Machines = await db.Devices.Where(d => d.UserId == u.Id).OrderByDescending(d => d.Seen).ToArrayAsync();
        Works = await db.Works.Include(w => w.User).Where(w => w.UserId == u.Id).OrderByDescending(w => w.Changed).ToArrayAsync();
        return Page();
    }

    public Task<IActionResult> OnGet() => Show();

    public async Task<IActionResult> OnPostCode()
    {
        if (await person.User() is not { } u)
            return Forbid();
        Code = await devices.NewCode(u);
        Response.Headers.CacheControl = "no-store";
        return await Show();
    }

    public async Task<IActionResult> OnPostRemove(int id)
    {
        if (await person.User() is not { } u)
            return Forbid();
        await db.Devices.Where(d => d.Id == id && d.UserId == u.Id).ExecuteDeleteAsync();
        TempData["Say"] = t["That Amstrad is logged out."];
        return Redirect("/mine");
    }
}

public class WorkModel(Db db, WorkStore store, Person person, Words t) : PageModel
{
    public Work Work { get; private set; } = null!;
    [BindProperty] public string? Title { get; set; }
    [BindProperty] public string? Description { get; set; }

    async Task<bool> Find(int id)
    {
        var u = await person.User();
        var w = u == null ? null : await db.Works.FirstOrDefaultAsync(x => x.Id == id && x.UserId == u.Id);
        Work = w!;
        return w != null;
    }

    public async Task<IActionResult> OnGet(int id)
    {
        if (!await Find(id))
            return NotFound();
        (Title, Description) = (Work.Title, Work.Description);
        return Page();
    }

    public async Task<IActionResult> OnPostTexts(int id)
    {
        if (!await Find(id))
            return NotFound();
        if (WorkRules.Line(Title, 60) is not { Length: > 0 } title || WorkRules.Text(Description, 1000) is not { } text)
        {
            ModelState.AddModelError("", t["A title has 1 to 60 characters, a description at most 1000."]);
            return Page();
        }
        (Work.Title, Work.Description) = (title, text);
        await db.SaveChangesAsync();
        return Redirect("/works/" + id);
    }

    public async Task<IActionResult> OnPostRemove(int id)
    {
        if (!await Find(id))
            return NotFound();
        await store.Remove(Work);
        TempData["Say"] = t["The work is removed."];
        return Redirect("/mine");
    }
}

/// <summary>The password, the address, Google; everything the site knows about one, and the end of it.</summary>
public class AccountModel(UserManager<AppUser> users, SignInManager<AppUser> login, Mailer mailer, Words t, Person person,
                          Db db, WorkStore store, IAuthenticationSchemeProvider schemes) : AccountPage(users, mailer, t)
{
    public AppUser Me { get; private set; } = null!;
    public bool HasPassword { get; private set; }
    public bool HasGoogle { get; private set; }
    public bool Google { get; private set; }
    [BindProperty] public string? Old { get; set; }
    [BindProperty] public string? New { get; set; }
    [BindProperty] public string? Email { get; set; }
    [BindProperty] public string? Sure { get; set; }

    public override async Task OnPageHandlerExecutionAsync(Microsoft.AspNetCore.Mvc.Filters.PageHandlerExecutingContext c,
        Microsoft.AspNetCore.Mvc.Filters.PageHandlerExecutionDelegate next)
    {
        if (await person.User() is not { } u)
        {
            c.Result = Forbid();
            return;
        }
        Me = u;
        HasPassword = await Users.HasPasswordAsync(u);
        HasGoogle = (await Users.GetLoginsAsync(u)).Any(l => l.LoginProvider == GoogleDefaults.AuthenticationScheme);
        Google = await schemes.GetSchemeAsync(GoogleDefaults.AuthenticationScheme) != null;
        await next();
    }

    IActionResult Done(string text)
    {
        TempData["Say"] = T[text];
        return Redirect("/mine/account");
    }

    public async Task<IActionResult> OnPostPassword()
    {
        var r = HasPassword ? await Users.ChangePasswordAsync(Me, Old ?? "", New ?? "") : await Users.AddPasswordAsync(Me, New ?? "");
        if (!r.Succeeded)
            return Wrong(r);
        await login.RefreshSignInAsync(Me);
        return Done("The new password is set.");
    }

    public async Task<IActionResult> OnPostEmail()
    {
        if (!IsMail(Email))
            return Wrong("That is no mail address.");
        if (HasPassword && !await Users.CheckPasswordAsync(Me, Old ?? ""))
            return Wrong("That is not your password.");
        if (await Users.FindByEmailAsync(Email!) == null)
        {
            string token = Pack(await Users.GenerateChangeEmailTokenAsync(Me, Email!));
            await Mailer.Send(new AppUser { UserName = Me.UserName, Email = Email, Greek = Me.Greek }, "confirm your address",
                "Open this link within 24 hours, and this is the address of your account at the site of LinCPC:",
                $"/account/confirm?user={Me.Id}&mail={Uri.EscapeDataString(Email!)}&token={token}");
        }
        return Redirect("/account/sent");
    }

    public async Task<IActionResult> OnPostNoGoogle()
    {
        if (!HasPassword)
            return Wrong("Set a password first: without one you could not log in.");
        foreach (var l in await Users.GetLoginsAsync(Me))
            await Users.RemoveLoginAsync(Me, l.LoginProvider, l.ProviderKey);
        await login.RefreshSignInAsync(Me);
        return Done("Google is taken away.");
    }

    public async Task<IActionResult> OnPostExport()
    {
        var all = new
        {
            Me.UserName, Me.Email, Me.Created, Google = HasGoogle,
            Amstrads = await db.Devices.Where(d => d.UserId == Me.Id).Select(d => new { d.Name, d.Created, d.Seen }).ToListAsync(),
            Works = await db.Works.Where(w => w.UserId == Me.Id)
                .Select(w => new { w.Id, Kind = w.Kind.ToString(), w.FileName, w.Title, w.Description, w.Size, w.Sha256, w.Created, w.Changed, w.Downloads }).ToListAsync(),
            Scores = await db.Scores.Where(s => s.UserId == Me.Id).Select(s => new { s.Game, s.Points, s.When }).ToListAsync(),
            Chess = await db.ChessGames.Where(g => g.WhiteId == Me.Id || g.BlackId == Me.Id)
                .Select(g => new { g.Id, White = g.White!.UserName, Black = g.Black!.UserName, g.State, Moves = g.Moves.Trim(), g.Created, g.Changed }).ToListAsync(),
        };
        return File(JsonSerializer.SerializeToUtf8Bytes(all, new JsonSerializerOptions { WriteIndented = true }), "application/json",
                    $"lincpc-{Me.UserName}.json");
    }

    public async Task<IActionResult> OnPostDelete()
    {
        if (!string.Equals(Sure?.Trim(), Me.UserName, StringComparison.OrdinalIgnoreCase))
            return Wrong("Write your name there to say that you are sure.");
        if (HasPassword && !await Users.CheckPasswordAsync(Me, Old ?? ""))
            return Wrong("That is not your password.");
        await login.SignOutAsync();
        await store.RemovePerson(Me, () => Users.DeleteAsync(Me));
        TempData["Say"] = T["The account and all that was in it are gone."];
        return Redirect("/");
    }
}
