using System.Globalization;
using System.Security.Cryptography;
using System.Text;
using LinCPC.Bridge;
using LinCPC.Bridge.Api;
using LinCPC.Bridge.Assistant;
using LinCPC.Bridge.Dav;
using LinCPC.Bridge.Files;
using LinCPC.Bridge.Live;
using LinCPC.Bridge.Mail;
using LinCPC.Bridge.Map;
using LinCPC.Bridge.Reader;
using LinCPC.Bridge.Shell;
using LinCPC.Fetch;

// LinCPC Bridge (plan item 253; bridge/README.md): the M4 Board of an Amstrad has no TLS, and an Amstrad no room for the pages,
// pictures and maps of today. This program on a PC of the same network has both, and speaks plain http, IMAP and SMTP with it.

if (Environment.GetEnvironmentVariable(Ssh.AskedBy) is { Length: > 0 } pipe)        // (ssh asks for a password: Shell/Ssh.cs)
    return Ssh.Ask(args, pipe);

Settings o;
try
{
    if (args.Length == 1 && args[0] is "-h" or "--help" or "/?")
    {
        Console.WriteLine(Settings.Usage);
        return 0;
    }
    if (args.Length > 0 && args[0] is "install" or "uninstall")
        return Setup.Do(args[0] == "install", args[1..]);
    if (args.Length == 2 && args[0] == "--conf")
        args = Settings.FromFile(args[1]);
    else if (args.Length == 0)                              // (its old name: MailBridge 1, whose settings are still good)
        args = new[] { Settings.FileName, "mailbridge.conf" }.Select(n => Path.Combine(AppContext.BaseDirectory, n)).FirstOrDefault(File.Exists) is { } conf
            ? Settings.FromFile(conf) : [];
    o = Settings.Parse(args);
}
catch (Exception e) when (e is ArgumentException or FormatException or IOException or UnauthorizedAccessException or CryptographicException)
{
    Console.Error.WriteLine("lincpc-bridge: " + e.Message);
    Console.Error.WriteLine("lincpc-bridge --help says what there is");
    return 2;
}

CultureInfo.DefaultThreadCurrentCulture = CultureInfo.CurrentCulture = CultureInfo.InvariantCulture;     // (1.5 is no 1,5, whosever PC it is)
Encoding.RegisterProvider(CodePagesEncodingProvider.Instance);          // (pages in windows-1253 and its like)
var builder = WebApplication.CreateBuilder(new WebApplicationOptions { Args = [], ContentRootPath = AppContext.BaseDirectory });
var services = builder.Services;
services.Configure<HostOptions>(h => h.ShutdownTimeout = TimeSpan.FromSeconds(4));     // (not the half minute that somebody's half a request may hang on)
services.AddWindowsService(s => s.ServiceName = "LinCPCBridge");
builder.Logging.ClearProviders();
builder.Logging.AddSimpleConsole(c =>
{
    c.SingleLine = true;
    c.IncludeScopes = false;
});
if (OperatingSystem.IsWindows())
    WindowsLog.Add(builder.Logging);
builder.Logging.AddFilter("Microsoft", LogLevel.Warning).AddFilter("System", LogLevel.Warning).AddFilter("Microsoft.AspNetCore.Server.Kestrel", LogLevel.Critical)
    .AddFilter("Microsoft.Extensions.Hosting.Internal.Host", LogLevel.Critical);

var folders = new Folders(o.Data.Length > 0 ? o.Data : Folders.Usual());
string agent = $"Mozilla/5.0 (compatible; LinCPC-bridge/{Settings.Version}; +{Settings.Home})", browser = o.Pages ? Browsers.Find(o.Browser) : "";
services.AddSingleton(o);
services.AddSingleton(folders);
services.AddSingleton<Key>();
services.AddSingleton<Share>();
services.AddSingleton<Ssh>();
services.AddSingleton<Talks>();
services.AddSingleton<Sync>();
services.AddHostedService<MailRelay>();
services.Configure<FetchOptions>(Fetching);
services.Configure<FetchOptions>(builder.Configuration.GetSection("Reader"));
services.Configure<ReaderOptions>(r =>
{
    Fetching(r);
    r.Browser = browser;
});
services.Configure<ReaderOptions>(builder.Configuration.GetSection("Reader"));
services.Configure<MapOptions>(m => (m.Search, m.Contact) = (o.Search, o.Contact));
services.Configure<MapOptions>(builder.Configuration.GetSection("Map"));
services.Configure<NewsOptions>(builder.Configuration.GetSection("News"));
services.AddMemoryCache(c => c.SizeLimit = 96L * 1024 * 1024);          // (pages and pictures)
services.AddSingleton<PageAddress>();
services.AddSingleton<PageFetch>();
services.AddSingleton<PageText>();
services.AddSingleton<ReaderPass>();
services.AddSingleton<LiveTabs>();
services.AddHostedService(s => s.GetRequiredService<LiveTabs>());
services.AddSingleton<Feeds>();
services.AddSingleton<MapQueue>();
services.AddSingleton<MapTiles>();
services.AddSingleton<Maps>();
services.AddSingleton<MapFinder>();
builder.WebHost.ConfigureKestrel(k =>
{
    k.AddServerHeader = false;
    k.Limits.MaxRequestBodySize = 64 * 1024;
    k.Limits.MaxConcurrentConnections = 100;
    k.Listen(o.Listen, o.Port);
});

var app = builder.Build();
app.Use(async (c, next) =>
{
    if (c.Connection.RemoteIpAddress is not { } from || !Who.Near(from) || !Who.Own(c.Request, o))
    {
        c.Response.StatusCode = StatusCodes.Status403Forbidden;
        await c.Response.WriteAsync("The bridge is for the Amstrads of its own network\n");
        return;
    }
    await next();
});
app.MapStatus();
if (o.Pages)
{
    app.MapReader();
    app.MapNews();
}
if (o.Maps)
    app.MapMaps();
if (o.Files.Length > 0)
    app.MapFiles();
if (o.Ssh.Length > 0)
    app.MapSsh();
if (o.Assistants.Count > 0)
    app.MapAssistant();
if (o.Dav)
    app.MapDav();
if (o.Screen)
    app.MapScreen();

try
{
    await app.StartAsync();
}
catch (IOException e)
{
    app.Logger.LogError("The port {Port} cannot be had: {Message}", o.Port, e.Message);
    return 1;
}
app.Logger.LogInformation("WEB: {Listen}:{Port} ({What})", o.Listen, o.Port, Status.What(o, app.Services.GetRequiredService<LiveTabs>().On));
if (o.Alone)
    app.Logger.LogInformation("For this PC only, an emulator on it: \"bridge 127.0.0.1\" in LinCPC. With --lan for the Amstrads of the network too.");
else
    app.Logger.LogInformation("In LinCPC: {How}", string.Join(" or ", Who.Here().Select(a => $"\"bridge {a}{(o.Port == 6128 ? "" : ":" + o.Port)}\"")));
var key = app.Services.GetRequiredService<Key>();
if (key.Wanted)
    app.Logger.LogInformation("Its own things are for who knows the code of this PC. In LinCPC, each user once: \"bridge -k {Code}\"", key.Shown);
await app.WaitForShutdownAsync();
return Environment.ExitCode;

void Fetching(FetchOptions f)
{
    f.Agent = agent;
    if (o.Languages.Length > 0)
        f.Languages = o.Languages;
}
