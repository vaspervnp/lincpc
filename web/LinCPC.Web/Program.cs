using System.Globalization;
using System.Threading.RateLimiting;
using LinCPC.Web.Api;
using LinCPC.Web.Chess;
using LinCPC.Web.Data;
using LinCPC.Web.Map;
using LinCPC.Web.News;
using LinCPC.Web.Live;
using LinCPC.Web.Reader;
using LinCPC.Web.Services;
using Microsoft.AspNetCore.Authentication;
using Microsoft.AspNetCore.DataProtection;
using Microsoft.AspNetCore.HttpOverrides;
using Microsoft.AspNetCore.Identity;
using Microsoft.AspNetCore.Localization;
using Microsoft.AspNetCore.RateLimiting;
using Microsoft.AspNetCore.StaticFiles;
using Microsoft.EntityFrameworkCore;
using Microsoft.Extensions.FileProviders;

// The web site of LinCPC (plan item 209). web/README.md: how it is set up and what the settings are.

System.Text.Encoding.RegisterProvider(System.Text.CodePagesEncodingProvider.Instance);      // (pages in windows-1253 and its like)
var builder = WebApplication.CreateBuilder(args);
var services = builder.Services;
var site = builder.Configuration.GetSection("Site").Get<SiteOptions>() ?? new SiteOptions();
var folders = new SiteFolders(site, builder.Environment.ContentRootPath);
bool production = builder.Environment.IsProduction();

services.Configure<SiteOptions>(builder.Configuration.GetSection("Site"));
services.Configure<MailOptions>(builder.Configuration.GetSection("Mail"));
services.Configure<MapOptions>(builder.Configuration.GetSection("Map"));
services.Configure<ReaderOptions>(builder.Configuration.GetSection("Reader"));
services.Configure<NewsOptions>(builder.Configuration.GetSection("News"));
services.Configure<WeatherOptions>(builder.Configuration.GetSection("Weather"));
services.AddSingleton(folders);
services.AddSingleton<MapQueue>();
services.AddSingleton<MapTiles>();
services.AddSingleton<Maps>();
services.AddSingleton<MapFinder>();
services.AddMemoryCache(o => o.SizeLimit = 96L * 1024 * 1024);         // (the reader's pages and pictures)
services.AddSingleton<PageAddress>();
services.AddSingleton<PageFetch>();
services.AddSingleton<PageText>();
services.AddSingleton<ReaderPass>();
services.AddSingleton<LiveTabs>();
services.AddHostedService(s => s.GetRequiredService<LiveTabs>());
services.AddSingleton<Feeds>();
services.AddSingleton<Weather>();
services.AddSingleton<ChessBell>();
services.AddScoped<ChessTable>();
services.AddSingleton<Words>();
services.AddSingleton<Release>();
services.AddSingleton<Mailer>();
services.AddScoped<Devices>();
services.AddScoped<WorkStore>();
services.AddScoped<Person>();
services.AddHttpContextAccessor();

services.AddDbContext<Db>(o => o.UseSqlite($"Data Source={folders.Database}"));
services.AddDataProtection().PersistKeysToFileSystem(new DirectoryInfo(folders.Keys)).SetApplicationName("LinCPC.Web");

// ---- accounts
var auth = services.AddAuthentication(o =>
{
    o.DefaultScheme = IdentityConstants.ApplicationScheme;
    o.DefaultSignInScheme = IdentityConstants.ExternalScheme;
});
auth.AddIdentityCookies();
if (builder.Configuration["Google:ClientId"] is { Length: > 0 } googleId)
    auth.AddGoogle(o =>
    {
        o.ClientId = googleId;
        o.ClientSecret = builder.Configuration["Google:ClientSecret"] ?? "";
        o.ClaimActions.MapJsonKey("email_verified", "email_verified", "boolean");
    });
services.AddIdentityCore<AppUser>(o =>
{
    o.User.RequireUniqueEmail = true;
    o.User.AllowedUserNameCharacters = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_";
    o.SignIn.RequireConfirmedEmail = true;
    o.Password.RequiredLength = 8;
    o.Password.RequireDigit = o.Password.RequireUppercase = o.Password.RequireLowercase = o.Password.RequireNonAlphanumeric = false;
    o.Password.RequiredUniqueChars = 4;
    o.Lockout.MaxFailedAccessAttempts = 8;
    o.Lockout.DefaultLockoutTimeSpan = TimeSpan.FromMinutes(15);
}).AddEntityFrameworkStores<Db>().AddSignInManager().AddDefaultTokenProviders().AddErrorDescriber<Mistakes>();
services.Configure<SecurityStampValidatorOptions>(o => o.ValidationInterval = TimeSpan.FromMinutes(2));
services.Configure<DataProtectionTokenProviderOptions>(o => o.TokenLifespan = TimeSpan.FromHours(24));
services.ConfigureApplicationCookie(o =>
{
    o.LoginPath = "/account/login";
    o.AccessDeniedPath = "/account/login";
    o.ExpireTimeSpan = TimeSpan.FromDays(30);
    o.Cookie.Name = "lincpc";
    o.Cookie.SecurePolicy = production ? CookieSecurePolicy.Always : CookieSecurePolicy.SameAsRequest;
});

// ---- pages
services.AddRazorPages(o =>
{
    o.Conventions.AuthorizeFolder("/Mine");
    o.Conventions.AuthorizeFolder("/Admin");
});
services.AddRouting(o => o.LowercaseUrls = true);
services.AddHttpsRedirection(o => o.HttpsPort = 443);        // (the proxy's: this program itself has no certificate)
services.AddAntiforgery(o =>
{
    o.Cookie.Name = "lincpc-form";
    o.Cookie.SecurePolicy = production ? CookieSecurePolicy.Always : CookieSecurePolicy.SameAsRequest;
});
services.Configure<RequestLocalizationOptions>(o =>
{
    var both = new[] { new CultureInfo("en"), new CultureInfo("el") };
    o.DefaultRequestCulture = new RequestCulture("en");
    o.SupportedCultures = o.SupportedUICultures = both;
    o.RequestCultureProviders =
        [new CookieRequestCultureProvider { CookieName = "lincpc-language" }, new AcceptLanguageHeaderRequestCultureProvider()];
});
services.Configure<ForwardedHeadersOptions>(o =>            // (from a proxy on this machine only: the default)
    o.ForwardedHeaders = ForwardedHeaders.XForwardedFor | ForwardedHeaders.XForwardedProto);
builder.WebHost.ConfigureKestrel(o => o.Limits.MaxRequestBodySize = Limits.FileSize + 64 * 1024);

// ---- not too much from one address
double pace = builder.Configuration.GetValue("Site:Pace", 1.0);         // (the tests ask faster than people)
services.AddRateLimiter(o =>
{
    o.RejectionStatusCode = StatusCodes.Status429TooManyRequests;
    o.OnRejected = async (c, stop) =>
    {
        c.HttpContext.Response.ContentType = "text/plain; charset=utf-8";
        await c.HttpContext.Response.WriteAsync("too many requests: wait a minute\n", stop);
    };
    o.GlobalLimiter = PartitionedRateLimiter.Create<HttpContext, string>(c =>
    {
        string who = c.Connection.RemoteIpAddress?.ToString() ?? "?", path = c.Request.Path.Value ?? "";
        bool login = HttpMethods.IsPost(c.Request.Method)
                     && (path.StartsWith("/account", StringComparison.OrdinalIgnoreCase)
                         || path.Equals("/api/login", StringComparison.OrdinalIgnoreCase)
                         || path.EndsWith("/report", StringComparison.OrdinalIgnoreCase));
        int most = (int)((login ? 12 : 300) * pace);
        return RateLimitPartition.GetFixedWindowLimiter((login ? "L" : "A") + who, _ => new FixedWindowRateLimiterOptions
            { PermitLimit = most, Window = TimeSpan.FromMinutes(1), QueueLimit = 0 });
    });
});

var app = builder.Build();

if (production && string.IsNullOrEmpty(app.Configuration["Mail:Host"]))
    app.Logger.LogWarning("Mail:Host is not set: nobody will get the mail that confirms an account");

using (var scope = app.Services.CreateScope())
{
    var db = scope.ServiceProvider.GetRequiredService<Db>();
    db.Database.Migrate();
    db.Database.ExecuteSqlRaw("PRAGMA journal_mode=WAL;");
}

app.UseForwardedHeaders();
app.Use(async (c, next) =>
{
    var h = c.Response.Headers;
    h.XContentTypeOptions = "nosniff";
    if (c.Request.Path.StartsWithSegments("/api/map") || c.Request.Path.StartsWithSegments("/api/web"))      // (no page, and every line of the head costs an Amstrad time)
    {
        await next();
        return;
    }
    h.XFrameOptions = "DENY";
    h["Referrer-Policy"] = "same-origin";
    h.ContentSecurityPolicy = "default-src 'self'; img-src 'self' data:; object-src 'none'; base-uri 'self'; frame-ancestors 'none'; "
                              + "form-action 'self' https://accounts.google.com";
    await next();
});
if (production)
    app.UseExceptionHandler("/error");
app.UseStatusCodePagesWithReExecute("/error/{0}");
if (site.Https)                                             // an Amstrad has no TLS: what it asks for stays http
    app.UseWhen(c => !c.Request.Path.StartsWithSegments("/api") && !c.Request.Path.StartsWithSegments("/repo"),
                a => { a.UseHsts(); a.UseHttpsRedirection(); });
app.UseRequestLocalization();
app.UseStaticFiles();

// what "make site" made: the discs, and the packages as cpk asks for them
if (app.Services.GetRequiredService<Release>().Folder is { } files && Directory.Exists(files))
{
    var types = new FileExtensionContentTypeProvider(new Dictionary<string, string>());     // (all of it bytes)
    foreach (string part in new[] { "files", "repo" })
        if (Directory.Exists(Path.Combine(files, part)))
            app.UseStaticFiles(new StaticFileOptions
            {
                RequestPath = "/" + part, FileProvider = new PhysicalFileProvider(Path.Combine(files, part)),
                ServeUnknownFileTypes = true, DefaultContentType = "application/octet-stream", ContentTypeProvider = types,
            });
}

app.UseRouting();
app.UseRateLimiter();
app.UseAuthentication();
app.UseAuthorization();

app.MapGet("/language/{to}", (string to, string? back, HttpContext c) =>
{
    c.Response.Cookies.Append("lincpc-language",
        CookieRequestCultureProvider.MakeCookieValue(new RequestCulture(to == "el" ? "el" : "en")),
        new CookieOptions { MaxAge = TimeSpan.FromDays(365), IsEssential = true, SameSite = SameSiteMode.Lax, Secure = c.Request.IsHttps });
    return Results.LocalRedirect(back is ['/', ..] && back is not ['/', '/' or '\\', ..] ? back : "/");
});
app.MapRazorPages();
app.MapWorkFiles();
app.MapAmstrad();
app.MapMaps();
app.MapReader();
app.MapNews();
app.MapChess();

app.Run();
