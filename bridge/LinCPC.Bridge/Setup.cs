using System.Diagnostics;
using System.Security;

namespace LinCPC.Bridge;

/// <summary>
/// "lincpc-bridge install ...": from now on it runs whenever this user is logged in, by systemd on Linux and launchd on macOS, with
/// these settings; "uninstall": no more. No rights but the user's are needed, and the program stays where it lies. (On Windows the
/// installer does it, as a service.)
/// </summary>
static class Setup
{
    const string Label = "com.lincpc.bridge", Unit = "lincpc-bridge.service";

    public static int Do(bool install, string[] args)
    {
        if (OperatingSystem.IsWindows())
            return Fail("on Windows lincpc-bridge-setup.exe does this");
        string home = Environment.GetFolderPath(Environment.SpecialFolder.UserProfile);
        bool mac = OperatingSystem.IsMacOS();
        string config = mac ? Path.Combine(home, "Library", "Application Support", "lincpc-bridge")
            : Path.Combine(Environment.GetEnvironmentVariable("XDG_CONFIG_HOME") is { Length: > 0 } x ? x : Path.Combine(home, ".config"), "lincpc-bridge");
        string conf = Path.Combine(config, Settings.FileName), program = Environment.ProcessPath!;
        string job = mac ? Path.Combine(home, "Library", "LaunchAgents", Label + ".plist") : Path.Combine(Path.GetDirectoryName(config)!, "systemd", "user", Unit);

        if (!install)
        {
            if (!File.Exists(job))
                return Fail("it is not installed");
            if (mac)
                Run("launchctl", "bootout", $"gui/{Id()}/{Label}");
            else
                Run("systemctl", "--user", "disable", "--now", Unit);
            File.Delete(job);
            File.Delete(conf);
            if (!mac)
                Run("systemctl", "--user", "daemon-reload");
            Console.WriteLine("The bridge does not run by itself any more. Its store of maps, if you want it gone: " + Folders.Usual());
            return 0;
        }

        for (int i = 1; i < args.Length; i++)
            if (args[i - 1] is "--cafile" or "--data" or "--files" or "--ssh-config" or "--key-file" or "--dav-password-file" || args[i - 1] == "--browser" && args[i].Contains('/'))
                args[i] = Path.GetFullPath(args[i]);
        var o = Settings.Parse(args);                       // (what is wrong is said now and not in a log)
        if (Path.GetFileNameWithoutExtension(program) == "dotnet")
            return Fail("only the program itself can be installed (make bridge), not one that dotnet runs");
        Directory.CreateDirectory(config);
        Directory.CreateDirectory(Path.GetDirectoryName(job)!);
        File.WriteAllText(conf, "# LinCPC Bridge: the words of its command line (lincpc-bridge --help). After a change: lincpc-bridge install, or start it again\n" + string.Concat(Lines(args)));
        if (mac)
        {
            string log = Path.Combine(home, "Library", "Logs", "lincpc-bridge.log");
            string S(string s) => $"<string>{SecurityElement.Escape(s)}</string>";
            File.WriteAllText(job, $"""
                <?xml version="1.0" encoding="UTF-8"?>
                <!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
                <plist version="1.0"><dict>
                <key>Label</key>{S(Label)}
                <key>ProgramArguments</key><array>{S(program)}{S("--conf")}{S(conf)}</array>
                <key>RunAtLoad</key><true/>
                <key>KeepAlive</key><dict><key>SuccessfulExit</key><false/></dict>
                <key>StandardOutPath</key>{S(log)}
                <key>StandardErrorPath</key>{S(log)}
                </dict></plist>

                """);
            Run("launchctl", "bootout", $"gui/{Id()}/{Label}");         // (one that runs already, with other settings)
            if (Run("launchctl", "bootstrap", $"gui/{Id()}", job) != 0)
                return Fail("launchctl did not start it. At the next login it starts by itself; now by hand: launchctl bootstrap gui/$(id -u) " + job);
        }
        else
        {
            static string Q(string s) => "\"" + s.Replace("\\", "\\\\").Replace("\"", "\\\"").Replace("%", "%%").Replace("$", "$$") + "\"";
            File.WriteAllText(job, $"""
                [Unit]
                Description=LinCPC Bridge: mail, web pages and maps for LinCPC on an Amstrad CPC

                [Service]
                ExecStart={Q(program)} --conf {Q(conf)}
                Restart=on-failure
                RestartSec=5

                [Install]
                WantedBy=default.target

                """);
            if (Run("systemctl", "--user", "daemon-reload") != 0 || Run("systemctl", "--user", "enable", Unit) != 0 || Run("systemctl", "--user", "restart", Unit) != 0)
                return Fail("systemd did not take it. Start it by hand, or from what starts your session: " + Q(program) + " --conf " + Q(conf));
        }
        Console.WriteLine($"The bridge runs from now on, whenever you are logged in. Its settings: {conf}");
        if (!mac)
            Console.WriteLine("Without a login too: loginctl enable-linger     What it says: journalctl --user -u lincpc-bridge");
        Console.WriteLine($"See what it can do: http://127.0.0.1:{o.Port}/");
        if (o.Alone)
            Console.WriteLine("It is for this PC only (an emulator). For the Amstrads of the network: lincpc-bridge install --lan ...");
        return 0;
    }

    static IEnumerable<string> Lines(string[] args)         // an option and its value in one line
    {
        for (int i = 0; i < args.Length; i++)
            yield return Settings.Word(args[i]) + (i + 1 < args.Length && !args[i + 1].StartsWith('-') ? " " : "\n");
    }

    static string Id()
    {
        using var p = Process.Start(new ProcessStartInfo("id", "-u") { RedirectStandardOutput = true })!;
        return p.StandardOutput.ReadToEnd().Trim();
    }

    static int Run(string program, params string[] args)
    {
        try
        {
            using var p = Process.Start(new ProcessStartInfo(program, args) { RedirectStandardError = true })!;
            p.StandardError.ReadToEnd();
            p.WaitForExit();
            return p.ExitCode;
        }
        catch (System.ComponentModel.Win32Exception)
        {
            return -1;
        }
    }

    static int Fail(string why)
    {
        Console.Error.WriteLine("lincpc-bridge: " + why);
        return 1;
    }
}
