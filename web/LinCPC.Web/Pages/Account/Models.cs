using System.Security.Claims;
using System.Text;
using System.Text.RegularExpressions;
using LinCPC.Web.Data;
using LinCPC.Web.Services;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.Authentication.Google;
using Microsoft.AspNetCore.Identity;
using Microsoft.AspNetCore.Mvc;
using Microsoft.AspNetCore.Mvc.RazorPages;
using Microsoft.AspNetCore.WebUtilities;
using Microsoft.EntityFrameworkCore;

namespace LinCPC.Web.Pages.Account;

// What the pages of an account do. None of them says whether a mail address has an account here:
// whoever asks is told by mail.

/// <summary>What they share: the mails with their links, and the mistakes on the page.</summary>
public abstract partial class AccountPage(UserManager<AppUser> users, Mailer mailer, Words t) : PageModel
{
    protected UserManager<AppUser> Users => users;
    protected Mailer Mailer => mailer;
    protected Words T => t;

    [GeneratedRegex("^[A-Za-z0-9_-]{3,16}$")]
    protected static partial Regex Name();

    protected IActionResult Wrong(string text)
    {
        ModelState.AddModelError("", t[text]);
        return Page();
    }

    protected IActionResult Wrong(IdentityResult r)
    {
        foreach (var e in r.Errors)
            ModelState.AddModelError("", e.Description);
        return Page();
    }

    protected static string Pack(string token) => WebEncoders.Base64UrlEncode(Encoding.UTF8.GetBytes(token));

    protected static string Unpack(string? token)
    {
        try { return Encoding.UTF8.GetString(WebEncoders.Base64UrlDecode(token ?? "")); }
        catch (FormatException) { return ""; }
    }

    protected async Task<bool> MailConfirmation(AppUser u) => await mailer.Send(u, "confirm your address",
        "Open this link within 24 hours, and your account at the site of LinCPC is ready:",
        $"/account/confirm?user={u.Id}&token={Pack(await users.GenerateEmailConfirmationTokenAsync(u))}");

    protected static bool IsMail(string? s) => s is { Length: > 5 and < 200 } && s.IndexOf('@') is > 0 and var at
        && s.LastIndexOf('@') == at && s.IndexOf('.', at) > at + 1 && !s.EndsWith('.') && !s.Any(c => char.IsWhiteSpace(c) || char.IsControl(c));

    protected IActionResult Back(string? to) => LocalRedirect(Url.IsLocalUrl(to) ? to : "/mine");
}

public class RegisterModel(UserManager<AppUser> users, Mailer mailer, Words t) : AccountPage(users, mailer, t)
{
    [BindProperty] public string? UserName { get; set; }
    [BindProperty] public string? Email { get; set; }
    [BindProperty] public string? Password { get; set; }
    [BindProperty] public bool Agreed { get; set; }

    public async Task<IActionResult> OnPost()
    {
        if (!Name().IsMatch(UserName ?? ""))
            return Wrong("A name has 3 to 16 letters a-z, digits, - or _.");
        if (!IsMail(Email))
            return Wrong("That is no mail address.");
        if (!Agreed)
            return Wrong("Please say that you agree: what you send from your Amstrad is public.");
        var u = new AppUser { UserName = UserName, Email = Email, Created = DateTime.UtcNow, Greek = Words.IsGreek };
        var r = await Users.CreateAsync(u, Password ?? "");
        if (!r.Succeeded)
        {
            var told = r.Errors.Where(e => e.Code != nameof(IdentityErrorDescriber.DuplicateEmail)).ToArray();
            if (told.Length > 0)
                return Wrong(IdentityResult.Failed(told));
            if (await Users.FindByEmailAsync(Email!) is { } old)
                await Mailer.Send(old, "you have an account already",
                    "Somebody, probably you, wanted a new account with this address. You have one; if the password is forgotten, ask for a new one here:",
                    "/account/forgot");
        }
        else if (!await MailConfirmation(u))
        {
            await Users.DeleteAsync(u);
            return Wrong("The mail could not be sent. Please try again later.");
        }
        return Redirect("/account/sent");
    }
}

public class ConfirmModel(UserManager<AppUser> users, Mailer mailer, Words t) : AccountPage(users, mailer, t)
{
    public bool Good { get; private set; }

    public async Task OnGet(string? user, string? token, string? mail)
    {
        if (await Users.FindByIdAsync(user ?? "") is not { } u)
            return;
        Good = mail == null ? u.EmailConfirmed || (await Users.ConfirmEmailAsync(u, Unpack(token))).Succeeded
            : (await Users.ChangeEmailAsync(u, mail, Unpack(token))).Succeeded;
    }
}

public class LoginModel(UserManager<AppUser> users, SignInManager<AppUser> login, Mailer mailer, Words t,
                        IAuthenticationSchemeProvider schemes) : AccountPage(users, mailer, t)
{
    [BindProperty] public string? Who { get; set; }
    [BindProperty] public string? Password { get; set; }
    [BindProperty] public bool Stay { get; set; }
    [BindProperty(SupportsGet = true)] public string? ReturnUrl { get; set; }
    public bool Google { get; private set; }

    public override async Task OnPageHandlerExecutionAsync(Microsoft.AspNetCore.Mvc.Filters.PageHandlerExecutingContext c,
        Microsoft.AspNetCore.Mvc.Filters.PageHandlerExecutionDelegate next)
    {
        Google = await schemes.GetSchemeAsync(GoogleDefaults.AuthenticationScheme) != null;
        await next();
    }

    public async Task<IActionResult> OnPost()
    {
        string who = (Who ?? "").Trim();
        var u = who.Contains('@') ? await Users.FindByEmailAsync(who) : await Users.FindByNameAsync(who);
        const string no = "The name or the password is wrong. After eight wrong ones an account waits for a quarter of an hour.";
        if (u == null || await Users.IsLockedOutAsync(u))
            return Wrong(no);
        if (!await Users.CheckPasswordAsync(u, Password ?? ""))
        {
            await Users.AccessFailedAsync(u);
            return Wrong(no);
        }
        if (u.Blocked)
            return Wrong("An administrator has blocked this account.");
        if (!u.EmailConfirmed)
        {
            await MailConfirmation(u);
            return Wrong("Your mail address is not confirmed yet. The link was sent to you again.");
        }
        await Users.ResetAccessFailedCountAsync(u);
        await login.SignInAsync(u, Stay);
        return Back(ReturnUrl);
    }
}

public class LogoutModel(SignInManager<AppUser> login) : PageModel
{
    public IActionResult OnGet() => Redirect("/");

    public async Task<IActionResult> OnPost()
    {
        await login.SignOutAsync();
        return Redirect("/");
    }
}

public class ForgotModel(UserManager<AppUser> users, Mailer mailer, Words t) : AccountPage(users, mailer, t)
{
    [BindProperty] public string? Email { get; set; }

    public async Task<IActionResult> OnPost()
    {
        if (!IsMail(Email))
            return Wrong("That is no mail address.");
        if (await Users.FindByEmailAsync(Email!) is { Blocked: false } u)
            await Mailer.Send(u, "a new password", "Open this link within 24 hours to choose a new password:",
                $"/account/reset?user={u.Id}&token={Pack(await Users.GeneratePasswordResetTokenAsync(u))}");
        return Redirect("/account/sent");
    }
}

public class ResetModel(UserManager<AppUser> users, Mailer mailer, Words t) : AccountPage(users, mailer, t)
{
    [BindProperty(SupportsGet = true, Name = "user")] public string? UserId { get; set; }
    [BindProperty(SupportsGet = true)] public string? Token { get; set; }
    [BindProperty] public string? Password { get; set; }

    public async Task<IActionResult> OnPost()
    {
        if (await Users.FindByIdAsync(UserId ?? "") is not { Blocked: false } u)
            return Wrong("This link is not valid any more. Ask for a new one.");
        var r = await Users.ResetPasswordAsync(u, Unpack(Token), Password ?? "");
        if (!r.Succeeded)
            return Wrong(r);
        if (!u.EmailConfirmed)                              // (the link came by mail: that is the proof)
        {
            u.EmailConfirmed = true;
            await Users.UpdateAsync(u);
        }
        await Users.SetLockoutEndDateAsync(u, null);
        TempData["Say"] = T["The new password is set."];
        return Redirect("/account/login");
    }
}

/// <summary>To Google and back. A new person chooses a name; an old account is never taken over by an address alone.</summary>
public class GoogleModel(UserManager<AppUser> users, SignInManager<AppUser> login, Mailer mailer, Words t,
                         IAuthenticationSchemeProvider schemes) : AccountPage(users, mailer, t)
{
    [BindProperty] public string? UserName { get; set; }
    [BindProperty] public bool Agreed { get; set; }
    [BindProperty(SupportsGet = true)] public string? ReturnUrl { get; set; }

    public IActionResult OnGet() => Redirect("/account/login");

    public async Task<IActionResult> OnPostGo(string? returnUrl)
    {
        if (await schemes.GetSchemeAsync(GoogleDefaults.AuthenticationScheme) == null)
            return NotFound();
        string? me = login.IsSignedIn(User) ? Users.GetUserId(User) : null;
        return Challenge(login.ConfigureExternalAuthenticationProperties(GoogleDefaults.AuthenticationScheme,
            Url.Page("/Account/Google", "Back", new { returnUrl }), me), GoogleDefaults.AuthenticationScheme);
    }

    async Task<IActionResult> Failed(string text)
    {
        await HttpContext.SignOutAsync(IdentityConstants.ExternalScheme);
        TempData["Say"] = T[text];
        return Redirect(login.IsSignedIn(User) ? "/mine/account" : "/account/login");
    }

    public async Task<IActionResult> OnGetBack(string? returnUrl, string? remoteError)
    {
        var info = remoteError != null ? null : await login.GetExternalLoginInfoAsync(login.IsSignedIn(User) ? Users.GetUserId(User) : null);
        if (info == null)
            return await Failed("Google did not log you in.");
        var known = await Users.FindByLoginAsync(info.LoginProvider, info.ProviderKey);
        if (login.IsSignedIn(User))                         // from the page of the account: the two belong together
        {
            var me = await Users.GetUserAsync(User);
            if (known != null || me == null || !(await Users.AddLoginAsync(me, info)).Succeeded)
                return await Failed("That Google account belongs to another account here.");
            return await Failed("Google is added: you can log in with it.");
        }
        if (known != null)
        {
            if (known.Blocked)
                return await Failed("An administrator has blocked this account.");
            await HttpContext.SignOutAsync(IdentityConstants.ExternalScheme);
            await login.SignInAsync(known, isPersistent: false);
            return Back(returnUrl);
        }
        if (Mail(info) is not { } mail)
            return await Failed("Google does not say that your mail address is confirmed.");
        if (await Users.FindByEmailAsync(mail) != null)
            return await Failed("There is an account with that address. Log in with its password, and add Google to it on the page of the account.");
        return Page();                                      // the name is asked for; Google's answer waits in a cookie
    }

    static string? Mail(ExternalLoginInfo info) => info.Principal.FindFirstValue("email_verified") is "true" or "True"
        ? info.Principal.FindFirstValue(ClaimTypes.Email) : null;

    public async Task<IActionResult> OnPostName(string? returnUrl)
    {
        var info = await login.GetExternalLoginInfoAsync();
        if (info == null || Mail(info) is not { } mail)
            return await Failed("Google did not log you in.");
        if (!Name().IsMatch(UserName ?? ""))
            return Wrong("A name has 3 to 16 letters a-z, digits, - or _.");
        if (!Agreed)
            return Wrong("Please say that you agree: what you send from your Amstrad is public.");
        var u = new AppUser { UserName = UserName, Email = mail, EmailConfirmed = true, Created = DateTime.UtcNow, Greek = Words.IsGreek };
        var r = await Users.CreateAsync(u);
        if (r.Succeeded)
            r = await Users.AddLoginAsync(u, info);
        if (!r.Succeeded)
            return Wrong(r);
        await HttpContext.SignOutAsync(IdentityConstants.ExternalScheme);
        await login.SignInAsync(u, isPersistent: false);
        return Back(returnUrl);
    }
}
