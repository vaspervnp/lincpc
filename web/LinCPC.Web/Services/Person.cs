using LinCPC.Web.Data;
using Microsoft.AspNetCore.Identity;
using Microsoft.Extensions.Options;

namespace LinCPC.Web.Services;

/// <summary>Who is looking at the page: nobody, somebody, an administrator.</summary>
public sealed class Person(IHttpContextAccessor http, UserManager<AppUser> users, IOptions<SiteOptions> site)
{
    AppUser? _user;
    bool _asked;

    public async Task<AppUser?> User()
    {
        if (!_asked && http.HttpContext?.User is { Identity.IsAuthenticated: true } who)
            _user = await users.GetUserAsync(who);
        _asked = true;
        return _user is { Blocked: false } ? _user : null;
    }

    public async Task<bool> IsAdmin()
        => await User() is { EmailConfirmed: true, Email: { } mail } && site.Value.Admins.Contains(mail, StringComparer.OrdinalIgnoreCase);
}
