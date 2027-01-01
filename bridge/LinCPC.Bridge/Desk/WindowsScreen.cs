using System.Runtime.InteropServices;
using System.Runtime.Versioning;

namespace LinCPC.Bridge.Desk;

/// <summary>Windows: the first screen, by GDI, and SendInput. A service has none: the bridge has to run as a program of the user's.</summary>
[SupportedOSPlatform("windows")]
public sealed class WindowsScreen : PcScreen
{
    [DllImport("user32.dll")] static extern int GetSystemMetrics(int what);
    [DllImport("user32.dll")] static extern nint GetDC(nint window);
    [DllImport("user32.dll")] static extern int ReleaseDC(nint window, nint dc);
    [DllImport("user32.dll")] static extern bool SetProcessDpiAwarenessContext(nint how);
    [DllImport("user32.dll")] static extern bool SetCursorPos(int x, int y);
    [DllImport("user32.dll", SetLastError = true)] static extern uint SendInput(uint n, Input[] what, int size);
    [DllImport("gdi32.dll")] static extern nint CreateCompatibleDC(nint dc);
    [DllImport("gdi32.dll")] static extern bool DeleteDC(nint dc);
    [DllImport("gdi32.dll")] static extern nint CreateDIBSection(nint dc, ref Header head, uint use, out nint bits, nint section, uint offset);
    [DllImport("gdi32.dll")] static extern nint SelectObject(nint dc, nint what);
    [DllImport("gdi32.dll")] static extern bool DeleteObject(nint what);
    [DllImport("gdi32.dll", SetLastError = true)] static extern bool BitBlt(nint to, int x, int y, int w, int h, nint from, int fx, int fy, uint how);

    [StructLayout(LayoutKind.Sequential)]
    struct Header
    {
        public int Size, Width, Height;
        public short Planes, Bits;
        public int Compression, Image, XPer, YPer, Used, Important;
    }

    [StructLayout(LayoutKind.Explicit, Size = 40)]
    struct Input                                            // (of 64-bit Windows, which the bridge is built for)
    {
        [FieldOffset(0)] public int Type;                   // 0 mouse, 1 keyboard
        [FieldOffset(8)] public int X;
        [FieldOffset(12)] public int Y;
        [FieldOffset(16)] public int Data;
        [FieldOffset(20)] public uint Flags;
        [FieldOffset(8)] public ushort Key;
        [FieldOffset(10)] public ushort Scan;
        [FieldOffset(12)] public uint KeyFlags;
    }

    readonly nint _dc, _bitmap, _old, _bits;

    public override (int W, int H) Size { get; }

    public WindowsScreen()
    {
        if (!Environment.UserInteractive)
            throw new ScreenFault("The bridge runs as a service, which has no screen");
        SetProcessDpiAwarenessContext(-4);                  // (each screen in its own pixels)
        Size = (GetSystemMetrics(0), GetSystemMetrics(1));
        var head = new Header { Size = 40, Width = Size.W, Height = -Size.H, Planes = 1, Bits = 32 };
        nint screen = GetDC(0);
        _dc = CreateCompatibleDC(screen);
        _bitmap = CreateDIBSection(screen, ref head, 0, out _bits, 0, 0);
        ReleaseDC(0, screen);
        if (Size.W == 0 || _bitmap == 0)
            throw new ScreenFault("The PC's screen cannot be read");
        _old = SelectObject(_dc, _bitmap);
    }

    public override void Look(byte[] to)
    {
        nint screen = GetDC(0);
        bool ok = BitBlt(_dc, 0, 0, Size.W, Size.H, screen, 0, 0, 0x40CC0020);
        ReleaseDC(0, screen);
        if (!ok)
            throw new ScreenFault("The PC is locked, or asks its user something");
        Marshal.Copy(_bits, to, 0, Size.W * Size.H * 4);
    }

    static void Send(params Input[] all) => SendInput((uint)all.Length, all, 40);

    static Input Mouse(uint flags, int data = 0) => new() { Type = 0, Flags = flags, Data = data };

    static Input Press(ushort key, bool up) => new() { Type = 1, Key = key, KeyFlags = (up ? 2u : 0) | (key is >= 0x21 and <= 0x2E or 0x5B or 0x5D ? 1u : 0) };

    public override void Move(int x, int y) => SetCursorPos(x, y);
    public override void Button(int which, bool down) => Send(Mouse(which == 2 ? down ? 8u : 16u : down ? 2u : 4u));
    public override void Wheel(int clicks) => Send(Mouse(0x800, clicks * 120));

    public override void Letter(string letter)
    {
        foreach (char c in letter)
            Send(new Input { Type = 1, Scan = c, KeyFlags = 4 }, new Input { Type = 1, Scan = c, KeyFlags = 6 });
    }

    static ushort Code(Special k) => k switch
    {
        Special.Return => 0x0D, Special.Back => 0x08, Special.Tab => 0x09, Special.Escape => 0x1B, Special.Left => 0x25, Special.Up => 0x26, Special.Right => 0x27, Special.Down => 0x28,
        Special.PageUp => 0x21, Special.PageDown => 0x22, Special.End => 0x23, Special.Home => 0x24, Special.Insert => 0x2D, Special.Delete => 0x2E, Special.Menu => 0x5D, Special.Win => 0x5B,
        >= Special.F1 and <= Special.F12 => (ushort)(0x70 + (k - Special.F1)), _ => 0
    };

    static void With(ushort key, bool control, bool alt)
    {
        var all = new List<Input>();
        if (control) all.Add(Press(0x11, false));
        if (alt) all.Add(Press(0x12, false));
        all.Add(Press(key, false));
        all.Add(Press(key, true));
        if (alt) all.Add(Press(0x12, true));
        if (control) all.Add(Press(0x11, true));
        Send([.. all]);
    }

    public override void Key(Special key, bool control, bool alt) => With(Code(key), control, alt);
    public override void Control(char letter) => With(char.ToUpperInvariant(letter), true, false);

    public override void Dispose()
    {
        SelectObject(_dc, _old);
        DeleteObject(_bitmap);
        DeleteDC(_dc);
        base.Dispose();
    }
}
