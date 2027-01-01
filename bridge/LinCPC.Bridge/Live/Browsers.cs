namespace LinCPC.Bridge.Live;

/// <summary>The browser of this PC that opens the pages which JavaScript makes: any that is made of Chromium.</summary>
public static class Browsers
{
    /// <summary>wish: auto, none, or a program. "" is none.</summary>
    public static string Find(string wish) => wish switch
    {
        "none" => "",
        "auto" => Usual().FirstOrDefault(File.Exists) ?? "",
        _ => wish.Contains(Path.DirectorySeparatorChar) || wish.Contains('/') ? wish : OnPath(wish).FirstOrDefault(File.Exists) ?? wish
    };

    static IEnumerable<string> Usual()
    {
        if (OperatingSystem.IsWindows())
            return from f in (Environment.SpecialFolder[])[Environment.SpecialFolder.ProgramFiles, Environment.SpecialFolder.ProgramFilesX86, Environment.SpecialFolder.LocalApplicationData]
                   let root = Environment.GetFolderPath(f) where root.Length > 0
                   from p in (string[])[@"Google\Chrome\Application\chrome.exe", @"Chromium\Application\chrome.exe", @"Microsoft\Edge\Application\msedge.exe"] select Path.Combine(root, p);
        if (OperatingSystem.IsMacOS())
            return from root in (string[])["/Applications", Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.UserProfile), "Applications")]
                   from p in (string[])["Google Chrome", "Chromium", "Microsoft Edge"] select $"{root}/{p}.app/Contents/MacOS/{p}";
        return from p in (string[])["chrome-headless-shell", "google-chrome", "google-chrome-stable", "chromium", "chromium-browser", "microsoft-edge", "microsoft-edge-stable"]
               from f in OnPath(p) select f;
    }

    static IEnumerable<string> OnPath(string program)
        => (Environment.GetEnvironmentVariable("PATH") ?? "").Split(Path.PathSeparator, StringSplitOptions.RemoveEmptyEntries).Select(d => Path.Combine(d, program));
}
