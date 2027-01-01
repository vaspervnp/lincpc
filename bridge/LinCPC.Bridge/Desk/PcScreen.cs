namespace LinCPC.Bridge.Desk;

/// <summary>Why this PC's screen cannot be seen or used: a line for the person at the Amstrad.</summary>
public sealed class ScreenFault(string why) : Exception(why);

/// <summary>Keys that are no letter.</summary>
public enum Special { None, Return, Back, Tab, Escape, Left, Up, Right, Down, PageUp, PageDown, Home, End, Delete, Insert, Menu, Win, F1, F2, F3, F4, F5, F6, F7, F8, F9, F10, F11, F12 }

/// <summary>
/// The screen of this PC, its mouse and its keys (plan item 258), as Windows, X11 and macOS give them to a program of the user
/// who is logged in. Pixels are four bytes: blue, green, red, one that means nothing.
/// </summary>
public abstract class PcScreen : IDisposable
{
    public abstract (int W, int H) Size { get; }

    /// <summary>All of it as it is now, W x H pixels.</summary>
    public abstract void Look(byte[] to);
    public abstract void Move(int x, int y);
    public abstract void Button(int which, bool down);      // 1 left, 2 right
    public abstract void Wheel(int clicks);                 // up, or down if less than 0
    public abstract void Letter(string letter);
    public abstract void Key(Special key, bool control = false, bool alt = false);
    public abstract void Control(char letter);              // CTRL and a letter
    public virtual void Dispose() => GC.SuppressFinalize(this);

    public static PcScreen Open()
    {
        if (Environment.GetEnvironmentVariable("LINCPC_SCREEN") is { Length: > 0 } f)
            return new PaintedScreen(f);
        if (OperatingSystem.IsWindows())
            return new WindowsScreen();
        if (OperatingSystem.IsMacOS())
            return new MacScreen();
        return new XScreen();
    }
}

/// <summary>For the tests: what is seen is a file of raw pixels ("WxH" and the file's name), what is done is written down.</summary>
public sealed class PaintedScreen(string spec) : PcScreen
{
    readonly string _file = spec[(spec.IndexOf(' ') + 1)..];

    public override (int W, int H) Size { get; } = (int.Parse(spec.Split(' ')[0].Split('x')[0]), int.Parse(spec.Split(' ')[0].Split('x')[1]));

    public override void Look(byte[] to)
    {
        using var f = new FileStream(_file, FileMode.Open, FileAccess.Read, FileShare.ReadWrite);
        f.ReadAtLeast(to.AsSpan(0, Size.W * Size.H * 4), Size.W * Size.H * 4, false);
    }

    void Did(string s) => File.AppendAllText(_file + ".did", s + "\n");

    public override void Move(int x, int y) => Did($"move {x} {y}");
    public override void Button(int which, bool down) => Did($"{(down ? "down" : "up")} {which}");
    public override void Wheel(int clicks) => Did($"wheel {clicks}");
    public override void Letter(string letter) => Did($"letter {letter}");
    public override void Key(Special key, bool control, bool alt) => Did($"key {(control ? "control " : "")}{(alt ? "alt " : "")}{key}");
    public override void Control(char letter) => Did($"control {letter}");
}
