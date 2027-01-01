using System.Net;
using System.Reflection;
using System.Security.Cryptography.X509Certificates;

namespace LinCPC.Bridge;

/// <summary>A mail service: where it is, and whether it speaks TLS from the start or by STARTTLS.</summary>
public sealed record MailServer(string Host, int Port, bool Tls);

/// <summary>What the command line says, or the file of settings, which has the same words (bridge/README.md).</summary>
public sealed class Settings
{
    public const string Home = "https://github.com/vaspervnp/lincpc", FileName = "lincpc-bridge.conf";
    public static readonly string Version = Assembly.GetExecutingAssembly().GetName().Version!.ToString(2);

    static readonly Dictionary<string, (string Imap, string Smtp)> Services = new()
    {
        ["gmail"] = ("imap.gmail.com:993", "smtp.gmail.com:465"),
        ["outlook"] = ("outlook.office365.com:993", "smtp-mail.outlook.com:587"),
        ["yahoo"] = ("imap.mail.yahoo.com:993", "smtp.mail.yahoo.com:465"),
        ["icloud"] = ("imap.mail.me.com:993", "smtp.mail.me.com:587"),
    };

    public IPAddress Listen = IPAddress.Loopback;
    public int Port = 6128, ImapPort = 1143, SmtpPort = 1025;
    public MailServer? Imap, Smtp;                      // null: no mail
    public bool Insecure, Quiet, Pages = true, Maps = true;
    public X509Certificate2Collection? Ca;
    public string Browser = "auto", Search = "", Contact = "", Languages = "", Data = "";
    public string Files = "", Code = "";                // a folder of this PC; the code for what is its user's own (Key)
    public string Calendar = "", CalendarName = "", Contacts = "", DavUser = "", DavPasswordFile = "";    // a CalDAV and a CardDAV server
    public bool Screen, ScreenOnly;                     // the PC's screen is shown and used; only shown
    public List<string> Assistants = [];                // ollama, lmstudio, claude, an address; each may have =MODEL behind it
    public string KeyFile = "";
    public string SshConfig = "";                       // (a file instead of ~/.ssh/config)
    public string Ssh = "";                             // the machines that may be reached by this PC's ssh, commas between them, or any
    public bool ReadOnly;
    public List<string> Names = [];                     // names of this PC that its own network knows

    public bool Mail => Imap != null;
    public bool Alone => IPAddress.IsLoopback(Listen);
    public bool Own => Files.Length > 0 || Ssh.Length > 0 || Assistants.Count > 0 || Dav || Screen;                // something that only those may use who know the code

    public bool Dav => Calendar.Length > 0 || Contacts.Length > 0;

    public string DavPassword() => (DavPasswordFile.Length > 0 ? File.ReadAllText(DavPasswordFile) : Environment.GetEnvironmentVariable("LINCPC_DAV_PASSWORD") ?? "").Trim();

    public const string Usage = """
        usage: lincpc-bridge [MAIL] [options]          mail, web pages and maps for LinCPC on an Amstrad CPC

        MAIL         gmail, outlook, yahoo, icloud, or IMAPSERVER[:port] SMTPSERVER[:port]; without it: no mail
        --lan        for the Amstrads of the home network; without it only for this PC (an emulator)
        --port N     for pages and maps (6128); --imap-port N (1143), --smtp-port N (1025) for mail
        --browser P  the browser for pages that JavaScript makes: its program, or none. Else Chrome, Chromium or Edge
                     if there is one on this PC
        --search A   finding places in Maps: osm (nominatim.openstreetmap.org; read its usage policy first), or
                     the address of another Nominatim up to /search. Without it there is none
        --contact M  a mail address that OpenStreetMap may write to if something is wrong with what is asked of it
        --languages L   what pages are asked for in (el,en;q=0.8)
        --no-pages, --no-maps   not those
        --files DIR  a folder of this PC that LinCPC sees (PC on the desktop, the command pc); --read-only: nothing in it changes.
                     For who knows the code of this PC alone: it is shown at the start and at http://127.0.0.1:6128/
        --ssh HOSTS  LinCPC's command ssh reaches these machines by this PC's ssh, with its keys: any, or nas,me@10.0.0.5 as one
                     would write them behind ssh. For who knows the code. --ssh-config FILE: instead of ~/.ssh/config
        --assistant W   the assistant of LinCPC asks a model that runs on this PC: ollama or lmstudio (each on its usual port), or the
                     address of a server like them, http://10.0.0.5:8080/v1. Or claude, at Anthropic, which costs money and wants a
                     key: in ANTHROPIC_API_KEY, or --key-file FILE, or by "ant auth login". W=MODEL: that model alone. Several times:
                     LinCPC chooses. For who knows the code
        --calendar A, --contacts A   the calendar and the contacts of LinCPC are kept the same as those there, by CalDAV and CardDAV:
                     icloud, or the address of a server (Nextcloud: https://its.example/remote.php/dav). --calendar-name N: that
                     one of several. --dav-user U, --dav-password-file FILE (or LINCPC_DAV_PASSWORD). For who knows the code
        --screen     LinCPC shows this PC's screen and uses its mouse and keys (pcscreen); --look: shows it, and no more.
                     Whoever knows the code can do here what you can: think about it. On Linux for X11
        --code C     that code, eight letters or more, instead of the one the bridge makes up
        --name N     another name that this PC has in its network
        --listen A   the address to listen on, instead of --lan; --data DIR  where the maps are kept
        --imap-mode tls|starttls, --smtp-mode tls|starttls, --insecure, --cafile FILE   for mail servers of one's own
        --conf FILE  the settings from a file; with no words at all from lincpc-bridge.conf beside the program
        --quiet      does not say who connects

        lincpc-bridge install [MAIL] [options]    Linux, macOS: runs from now on, whenever you are logged in
        lincpc-bridge uninstall                   and no more
        """;

    /// <summary>The words of a file of settings: parted by blanks and lines, "..." around one with a blank in it, # a remark.</summary>
    public static string[] FromFile(string path) => [.. File.ReadAllLines(path).SelectMany(Words)];

    static IEnumerable<string> Words(string line)
    {
        for (int i = 0, e; i < line.Length; i = e + 1)
        {
            e = i;
            if (char.IsWhiteSpace(line[i]))
                continue;
            if (line[i] == '#')
                yield break;
            if (line[i] == '"')
            {
                e = line.IndexOf('"', i + 1);
                if (e < 0)
                    throw new FormatException("a \" without its second one: " + line.Trim());
                yield return line[(i + 1)..e];
                continue;
            }
            while (e < line.Length && !char.IsWhiteSpace(line[e]))
                e++;
            yield return line[i..e];
        }
    }

    public static string Word(string s) => s.Length == 0 || s.Any(char.IsWhiteSpace) || s[0] is '#' or '"' ? $"\"{s}\"" : s;

    static MailServer Server(string s, int usual, string? mode)
    {
        int i = s.LastIndexOf(':'), port = i > 0 ? int.Parse(s[(i + 1)..]) : usual;
        if (mode is not (null or "tls" or "starttls"))
            throw new ArgumentException("a mode is tls or starttls, not " + mode);
        return new MailServer(i > 0 ? s[..i] : s, port, mode != null ? mode == "tls" : port == usual);
    }

    static string Dav1(string s, string icloud) => s == "icloud" ? icloud : Uri.TryCreate(s, UriKind.Absolute, out var u) && u.Scheme is "https" or "http" ? s : throw new ArgumentException(s + " is no address");

    static int PortOf(string s) => int.TryParse(s, out int n) && n is > 0 and < 65536 ? n : throw new ArgumentException(s + " is no port");

    public static Settings Parse(string[] a)
    {
        var o = new Settings();
        var mail = new List<string>();
        string? imap = null, smtp = null;
        for (int i = 0; i < a.Length; i++)
        {
            string Next() => i + 1 < a.Length ? a[++i] : throw new ArgumentException(a[i] + " needs a value");
            switch (a[i])
            {
                case "--lan": o.Listen = IPAddress.Any; break;
                case "--listen": o.Listen = IPAddress.TryParse(Next(), out var ip) ? ip : throw new ArgumentException(a[i] + " is no address"); break;
                case "--port": o.Port = PortOf(Next()); break;
                case "--imap-port": o.ImapPort = PortOf(Next()); break;
                case "--smtp-port": o.SmtpPort = PortOf(Next()); break;
                case "--imap-mode": imap = Next(); break;
                case "--smtp-mode": smtp = Next(); break;
                case "--cafile": o.Ca = []; o.Ca.ImportFromPemFile(Next()); break;
                case "--insecure": o.Insecure = true; break;
                case "--quiet": o.Quiet = true; break;
                case "--no-pages": o.Pages = false; break;
                case "--no-maps": o.Maps = false; break;
                case "--browser": o.Browser = Next(); break;
                case "--search": o.Search = Next(); break;
                case "--contact": o.Contact = Next(); break;
                case "--languages": o.Languages = Next(); break;
                case "--data": o.Data = Next(); break;
                case "--files": o.Files = Next(); break;
                case "--calendar": o.Calendar = Dav1(Next(), "https://caldav.icloud.com/"); break;
                case "--contacts": o.Contacts = Dav1(Next(), "https://contacts.icloud.com/"); break;
                case "--calendar-name": o.CalendarName = Next(); break;
                case "--dav-user": o.DavUser = Next(); break;
                case "--dav-password-file": o.DavPasswordFile = Next(); break;
                case "--assistant": o.Assistants.Add(Next()); break;
                case "--key-file": o.KeyFile = Next(); break;
                case "--screen": o.Screen = true; break;
                case "--look": o.Screen = o.ScreenOnly = true; break;
                case "--ssh": o.Ssh = Next(); break;
                case "--ssh-config": o.SshConfig = Path.GetFullPath(Next()); break;
                case "--read-only": o.ReadOnly = true; break;
                case "--code": o.Code = Next(); break;
                case "--name": o.Names.Add(Next()); break;
                default:
                    if (a[i].StartsWith('-'))
                        throw new ArgumentException("unknown option " + a[i]);
                    mail.Add(a[i]);
                    break;
            }
        }
        if (mail.Count == 1 && Services.TryGetValue(mail[0].ToLowerInvariant(), out var s))
            mail = [s.Imap, s.Smtp];
        if (mail.Count is not (0 or 2))
            throw new ArgumentException(mail.Count == 1 ? "the SMTP server is missing (or is it one of gmail, outlook, yahoo, icloud?)" : "too many servers");
        if (mail.Count == 2)
            (o.Imap, o.Smtp) = (Server(mail[0], 993, imap), Server(mail[1], 465, smtp));
        if (o.Search == "osm")
            o.Search = "https://nominatim.openstreetmap.org/search";
        if (o.Search.Length > 0 && !(Uri.TryCreate(o.Search, UriKind.Absolute, out var u) && u.Scheme is "http" or "https"))
            throw new ArgumentException("--search wants osm, or an address");
        if (o.Code.Length > 0 && Key.Plain(o.Code).Length < 8)
            throw new ArgumentException("--code wants eight letters or digits at least");
        foreach (string w in o.Assistants.Select(w => w.Split('=')[0]))
            if (w.ToLowerInvariant() is not ("ollama" or "lmstudio" or "claude") && !(Uri.TryCreate(w, UriKind.Absolute, out var at) && at.Scheme is "http" or "https"))
                throw new ArgumentException("--assistant wants ollama, lmstudio, claude or an address");
        if (o.Dav && o.DavUser.Length == 0)
            throw new ArgumentException("--calendar and --contacts want --dav-user");
        if (o.DavPasswordFile.Length > 0 && !File.Exists(o.DavPasswordFile))
            throw new ArgumentException("there is no file " + o.DavPasswordFile);
        if (o.KeyFile.Length > 0 && !File.Exists(o.KeyFile))
            throw new ArgumentException("there is no file " + o.KeyFile);
        if (o.Files.Length > 0 && !Directory.Exists(o.Files))
            throw new ArgumentException("there is no folder " + o.Files);
        if (o.Mail && (o.ImapPort == o.SmtpPort || o.ImapPort == o.Port || o.SmtpPort == o.Port))
            throw new ArgumentException("the ports have to be different ones");
        return o;
    }
}
