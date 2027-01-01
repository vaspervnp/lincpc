using System.Net;
using System.Text;
using LinCPC.Bridge.Live;
using LinCPC.Bridge.Map;

namespace LinCPC.Bridge.Api;

/// <summary>What this bridge can do: for the command "bridge" of LinCPC, and as a page for the person at the PC.</summary>
public static class Status
{
    public static string What(Settings o, bool live)
        => string.Join(", ", new[] { o.Pages ? live ? "pages, JavaScript too" : "pages" : "", o.Maps ? o.Search.Length > 0 ? "maps with a search" : "maps" : "", o.Files.Length > 0 ? "the folder " + o.Files : "", o.Ssh.Length > 0 ? "ssh to " + o.Ssh : "", o.Assistants.Count > 0 ? "an assistant" : "", o.Calendar.Length > 0 ? "the calendar" : "", o.Contacts.Length > 0 ? "contacts" : "", o.Screen ? "the screen" : "" }.Where(s => s.Length > 0).DefaultIfEmpty("nothing but mail"));

    public static void MapStatus(this WebApplication app)
    {
        // a line for each thing, for a program: its name, and for mail its two ports
        app.MapGet("/api/bridge", (Settings o, LiveTabs tabs, MapFinder finder, Key key, HttpContext c) => Results.Text($"LinCPC Bridge {Settings.Version}\n"
            + (o.Pages ? "pages\n" : "") + (o.Pages && tabs.On ? "javascript\n" : "") + (o.Maps ? "maps\n" : "") + (o.Maps && finder.Works ? "search\n" : "")
            + (o.Mail ? $"mail {o.ImapPort} {o.SmtpPort}\n" : "") + (o.Files.Length > 0 ? o.ReadOnly ? "files read\n" : "files\n" : "") + (o.Ssh.Length > 0 ? "ssh\n" : "") + (o.Assistants.Count > 0 ? "assistant\n" : "") + (o.Calendar.Length > 0 ? "calendar\n" : "") + (o.Contacts.Length > 0 ? "contacts\n" : "") + (o.Screen ? o.ScreenOnly ? "screen look\n" : "screen\n" : "")
            + (key.Wanted ? key.Check(c) == 200 ? "code good\n" : c.Request.Headers.ContainsKey("Key") ? "code wrong\n" : "code wanted\n" : "") + "end\n", "text/plain", Encoding.ASCII));

        app.MapGet("/", (Settings o, LiveTabs tabs, MapFinder finder, Key key, HttpContext c) =>
        {
            string port = o.Port == 6128 ? "" : ":" + o.Port;
            string how = string.Join(" or ", (o.Alone ? [IPAddress.Loopback] : Who.Here()).Select(a => $"<code>bridge {a}{port}</code>"));
            bool here = c.Connection.RemoteIpAddress is { } a && IPAddress.IsLoopback(a);           // (the code is for who sits at this PC)
            string Row(string what, bool on, string more) => $"<tr><th>{what}<td>{(on ? "yes" : "no")}<td>{more}";
            return Results.Text($$"""
                <!doctype html><html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>LinCPC Bridge</title>
                <style>body { font: 1rem/1.5 system-ui, sans-serif; max-width: 42rem; margin: 2rem auto; padding: 0 1rem; color-scheme: light dark }
                th, td { text-align: left; padding: .2rem 1rem .2rem 0; vertical-align: top } code { font-size: 1.1em }</style>
                <h1>LinCPC Bridge {{Settings.Version}}</h1>
                <p>It works. {{(o.Alone ? "It is for this PC only (an emulator); started with <code>--lan</code> it is for the Amstrads of the network too." : "It is for the Amstrads of this network.")}}
                <p>In LinCPC, once, as root: {{how}}
                {{(!key.Wanted ? "" : here ? $"<p>What is yours on this PC is for those who know its code. Each user of LinCPC, once: <code>bridge -k {key.Shown}</code>" : "<p>What is its user's own wants the code of this PC: its page <code>http://127.0.0.1:" + o.Port + "/</code> shows it, at the PC.")}}
                <table>{{Row("Web pages", o.Pages, "https, and pictures of any kind, for Web")}}
                {{Row("with JavaScript", o.Pages && tabs.On, tabs.On ? "" : "no Chrome, Chromium or Edge was found on this PC, or none was wanted")}}
                {{Row("Maps", o.Maps, "the map is &copy; <a href=\"https://www.openstreetmap.org/copyright\">OpenStreetMap contributors</a>")}}
                {{Row("with a search", o.Maps && finder.Works, finder.Works ? "" : "<code>--search</code>")}}
                {{Row("Mail", o.Mail, o.Mail ? $"IMAP at port {o.ImapPort}, SMTP at port {o.SmtpPort}, for {WebUtility.HtmlEncode(o.Imap!.Host)}" : "it was started without a mail service")}}
                {{Row("A folder", o.Files.Length > 0, o.Files.Length == 0 ? "<code>--files</code>" : here ? WebUtility.HtmlEncode(o.Files) + (o.ReadOnly ? ", for reading" : "") : "")}}
                {{Row("ssh", o.Ssh.Length > 0, o.Ssh.Length == 0 ? "<code>--ssh</code>" : here ? "to " + WebUtility.HtmlEncode(o.Ssh) + (Shell.Ssh.Program().Length == 0 ? ", but this PC has no ssh" : "") : "")}}
                {{Row("An assistant", o.Assistants.Count > 0, o.Assistants.Count == 0 ? "<code>--assistant ollama</code>" : here ? WebUtility.HtmlEncode(string.Join(", ", o.Assistants)) : "")}}
                {{Row("The calendar", o.Calendar.Length > 0, o.Calendar.Length == 0 ? "<code>--calendar</code>" : here ? WebUtility.HtmlEncode(new Uri(o.Calendar).Host) : "")}}
                {{Row("Contacts", o.Contacts.Length > 0, o.Contacts.Length == 0 ? "<code>--contacts</code>" : here ? WebUtility.HtmlEncode(new Uri(o.Contacts).Host) : "")}}
                {{Row("The screen", o.Screen, o.Screen ? o.ScreenOnly ? "only to look at" : "its mouse and keys too" : "<code>--screen</code>")}}
                </table><p><a href="{{Settings.Home}}/tree/main/bridge">How it is set up</a>
                """, "text/html", Encoding.UTF8);
        });
    }
}
