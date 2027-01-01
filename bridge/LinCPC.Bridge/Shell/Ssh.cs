using System.Diagnostics;
using System.IO.Pipes;
using System.Security.Cryptography;
using System.Text;

namespace LinCPC.Bridge.Shell;

/// <summary>
/// The ssh of this PC (OpenSSH, which Windows, Linux and macOS have), started for an Amstrad (plan item 255): its keys, its
/// known hosts and its ~/.ssh/config are this PC's. What it wants to be told, a password or whether a machine is the right one,
/// it asks a program for, since it has no terminal (SSH_ASKPASS): that is this program again, which passes the question on.
/// </summary>
public sealed class Ssh(Settings o)
{
    public const string AskedBy = "LINCPC_ASKPASS";

    public static string Program()
    {
        string name = OperatingSystem.IsWindows() ? "ssh.exe" : "ssh";
        var all = (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator).Where(p => p.Length > 0).ToList();
        if (OperatingSystem.IsWindows())
            all.Add(Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.System), "OpenSSH"));
        return all.Select(p => Path.Combine(p, name)).FirstOrDefault(File.Exists) ?? "";
    }

    /// <summary>user@host:port in its parts; null if it is no such thing, or the bridge was told of others only.</summary>
    public (string Host, int Port)? To(string to)
    {
        int i = to.LastIndexOf(':'), port = 0;
        if (i > 0 && to.IndexOf(':') == i)                  // (an address of IPv6 has more of them, and no port here)
        {
            if (!int.TryParse(to[(i + 1)..], out port) || port is < 1 or > 65535)
                return null;
            to = to[..i];
        }
        if (to.Length is 0 or > 120 || to[0] == '-' || to.Any(c => !(char.IsAsciiLetterOrDigit(c) || "._@:-%".Contains(c))) || to.Split('@')[^1] is var h && (h.Length == 0 || h[0] == '-'))
            return null;
        var may = o.Ssh.Split(',', StringSplitOptions.TrimEntries | StringSplitOptions.RemoveEmptyEntries);
        return may.Contains("any") || may.Contains(to) ? (to, port) : null;
    }

    public Process Start(string host, int port, int columns, int rows, bool plain, string pipe)
    {
        var i = new ProcessStartInfo(Program()) { RedirectStandardInput = true, RedirectStandardOutput = true, RedirectStandardError = true, CreateNoWindow = true };
        foreach (string a in (string[])["-tt", "-e", "none", "-o", "ClearAllForwardings=yes", "-o", "ConnectTimeout=15", "-o", "ServerAliveInterval=30"])
            i.ArgumentList.Add(a);
        if (o.SshConfig.Length > 0)
        {
            i.ArgumentList.Add("-F");
            i.ArgumentList.Add(o.SshConfig);
        }
        if (port > 0)
        {
            i.ArgumentList.Add("-p");
            i.ArgumentList.Add(port.ToString());
        }
        i.ArgumentList.Add("--");
        i.ArgumentList.Add(host);
        if (!plain)                                         // (there is no terminal here whose size it could tell)
            i.ArgumentList.Add($"exec sh -c 'stty rows {rows} cols {columns} 2>/dev/null; exec \"${{SHELL:-/bin/sh}}\" -l'");
        i.Environment["TERM"] = "xterm";
        i.Environment["SSH_ASKPASS"] = Environment.ProcessPath is { } me && Path.GetFileNameWithoutExtension(me) != "dotnet" ? me : Path.Combine(AppContext.BaseDirectory, "lincpc-bridge");
        i.Environment["SSH_ASKPASS_REQUIRE"] = "force";
        i.Environment[AskedBy] = pipe;
        i.Environment.TryAdd("DISPLAY", ":0");              // (ssh before 8.4 asks a program only where there is a screen)
        return Process.Start(i) ?? throw new IOException("ssh did not start");
    }

    public static string NewPipe() => "lincpc-" + RandomNumberGenerator.GetHexString(16, true);

    // ---- the question on its way: ssh starts this program with it, this asks the bridge that runs, and writes the answer
    public static int Ask(string[] args, string pipe)
    {
        try
        {
            using var p = new NamedPipeClientStream(".", pipe, PipeDirection.InOut, PipeOptions.CurrentUserOnly);
            p.Connect(5000);
            using var w = new BinaryWriter(p, Encoding.UTF8, true);
            using var r = new BinaryReader(p, Encoding.UTF8, true);
            w.Write(Environment.GetEnvironmentVariable("SSH_ASKPASS_PROMPT") ?? "");
            w.Write(string.Join(' ', args));
            w.Flush();
            if (!r.ReadBoolean())
                return 1;
            byte[] answer = Encoding.UTF8.GetBytes(r.ReadString() + "\n");
            using var to = Console.OpenStandardOutput();
            to.Write(answer);
            return 0;
        }
        catch (Exception e) when (e is IOException or TimeoutException or UnauthorizedAccessException)
        {
            return 1;
        }
    }
}
