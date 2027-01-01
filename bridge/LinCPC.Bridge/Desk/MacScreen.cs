using System.Runtime.InteropServices;

namespace LinCPC.Bridge.Desk;

/// <summary>macOS: Core Graphics. It asks its user to allow the bridge Screen Recording and Accessibility, once each (System
/// Settings, Privacy and Security). Written from Apple's documentation; it has not been tried on a Mac.</summary>
public sealed class MacScreen : PcScreen
{
    const string G = "/System/Library/Frameworks/ApplicationServices.framework/ApplicationServices", F = "/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation";
    [StructLayout(LayoutKind.Sequential)] struct Point { public double X, Y; }
    [StructLayout(LayoutKind.Sequential)] struct Rect { public double X, Y, W, H; }
    [DllImport(G)] static extern uint CGMainDisplayID();
    [DllImport(G)] static extern nint CGDisplayCreateImage(uint display);
    [DllImport(G)] static extern Rect CGDisplayBounds(uint display);
    [DllImport(G)] static extern bool CGPreflightScreenCaptureAccess();
    [DllImport(G)] static extern bool CGRequestScreenCaptureAccess();
    [DllImport(G)] static extern nint CGImageGetWidth(nint image);
    [DllImport(G)] static extern nint CGImageGetHeight(nint image);
    [DllImport(G)] static extern nint CGImageGetBytesPerRow(nint image);
    [DllImport(G)] static extern nint CGImageGetDataProvider(nint image);
    [DllImport(G)] static extern nint CGDataProviderCopyData(nint provider);
    [DllImport(G)] static extern void CGImageRelease(nint image);
    [DllImport(G)] static extern nint CGEventCreateMouseEvent(nint source, uint type, Point at, uint button);
    [DllImport(G)] static extern nint CGEventCreateScrollWheelEvent2(nint source, uint unit, uint wheels, int a, int b, int c);
    [DllImport(G)] static extern nint CGEventCreateKeyboardEvent(nint source, ushort key, bool down);
    [DllImport(G)] static extern void CGEventKeyboardSetUnicodeString(nint e, nuint n, [MarshalAs(UnmanagedType.LPWStr)] string s);
    [DllImport(G)] static extern void CGEventSetFlags(nint e, ulong flags);
    [DllImport(G)] static extern void CGEventPost(uint tap, nint e);
    [DllImport(F)] static extern nint CFDataGetBytePtr(nint data);
    [DllImport(F)] static extern void CFRelease(nint what);

    readonly uint _display = CGMainDisplayID();
    readonly double _scale;                                 // (its pixels to its points)
    Point _at;
    int _held;

    public override (int W, int H) Size { get; }

    public MacScreen()
    {
        if (!CGPreflightScreenCaptureAccess() && !CGRequestScreenCaptureAccess())
            throw new ScreenFault("macOS has to allow the bridge Screen Recording first");
        nint i = CGDisplayCreateImage(_display);
        if (i == 0)
            throw new ScreenFault("The Mac's screen cannot be read");
        Size = ((int)CGImageGetWidth(i), (int)CGImageGetHeight(i));
        CGImageRelease(i);
        _scale = Size.W / CGDisplayBounds(_display).W;
    }

    public override void Look(byte[] to)
    {
        nint i = CGDisplayCreateImage(_display);
        if (i == 0)
            throw new ScreenFault("The Mac's screen cannot be read");
        nint data = CGDataProviderCopyData(CGImageGetDataProvider(i));
        int per = (int)CGImageGetBytesPerRow(i), h = Math.Min(Size.H, (int)CGImageGetHeight(i)), w = Math.Min(Size.W, (int)CGImageGetWidth(i));
        for (int y = 0; y < h; y++)
            Marshal.Copy(CFDataGetBytePtr(data) + y * per, to, y * Size.W * 4, w * 4);
        CFRelease(data);
        CGImageRelease(i);
    }

    static void Post(nint e)
    {
        CGEventPost(0, e);
        CFRelease(e);
    }

    public override void Move(int x, int y)
    {
        _at = new Point { X = x / _scale, Y = y / _scale };
        Post(CGEventCreateMouseEvent(0, _held == 1 ? 6u : _held == 2 ? 7u : 5u, _at, _held == 2 ? 1u : 0));
    }

    public override void Button(int which, bool down)
    {
        _held = down ? which : 0;
        Post(CGEventCreateMouseEvent(0, which == 2 ? down ? 3u : 4u : down ? 1u : 2u, _at, which == 2 ? 1u : 0));
    }

    public override void Wheel(int clicks) => Post(CGEventCreateScrollWheelEvent2(0, 1, 1, clicks * 3, 0, 0));

    public override void Letter(string letter)
    {
        foreach (bool down in (bool[])[true, false])
        {
            nint e = CGEventCreateKeyboardEvent(0, 0, down);
            CGEventKeyboardSetUnicodeString(e, (nuint)letter.Length, letter);
            Post(e);
        }
    }

    static void Press(ushort code, ulong flags)
    {
        foreach (bool down in (bool[])[true, false])
        {
            nint e = CGEventCreateKeyboardEvent(0, code, down);
            CGEventSetFlags(e, flags);
            Post(e);
        }
    }

    public override void Control(char letter)               // (with the command key, as it is meant there)
    {
        const string keys = "asdfhgzxcv\0bqweryt123465=97-80]ou[ip\0lj'k;\\,/nm.";
        int i = keys.IndexOf(char.ToLowerInvariant(letter));
        if (i >= 0)
            Press((ushort)i, 0x100000);
    }

    public override void Key(Special key, bool control, bool alt) => Press(key switch
    {
        Special.Return => 0x24, Special.Back => 0x33, Special.Tab => 0x30, Special.Escape => 0x35, Special.Left => 0x7B, Special.Right => 0x7C, Special.Down => 0x7D, Special.Up => 0x7E,
        Special.PageUp => 0x74, Special.PageDown => 0x79, Special.Home => 0x73, Special.End => 0x77, Special.Delete => 0x75, Special.Win => 0x37,
        Special.F1 => 0x7A, Special.F2 => 0x78, Special.F3 => 0x63, Special.F4 => 0x76, Special.F5 => 0x60, Special.F6 => 0x61, Special.F7 => 0x62, Special.F8 => 0x64, Special.F9 => 0x65,
        Special.F10 => 0x6D, Special.F11 => 0x67, Special.F12 => 0x6F, _ => 0x72
    }, (control ? 0x100000ul : 0) | (alt ? 0x100000ul : 0));       // (Alt+Tab is Command+Tab)
}
