using System.Runtime.InteropServices;
using System.Text;

namespace LinCPC.Bridge.Desk;

/// <summary>Linux with X11: XGetImage, and the XTEST extension. Under Wayland no program may look at the screen so.</summary>
public sealed class XScreen : PcScreen
{
    const string X = "libX11.so.6", T = "libXtst.so.6";
    [DllImport(X)] static extern nint XOpenDisplay(string? name);
    [DllImport(X)] static extern int XCloseDisplay(nint d);
    [DllImport(X)] static extern int XDefaultScreen(nint d);
    [DllImport(X)] static extern nint XRootWindow(nint d, int screen);
    [DllImport(X)] static extern int XDisplayWidth(nint d, int screen);
    [DllImport(X)] static extern int XDisplayHeight(nint d, int screen);
    [DllImport(X)] static extern nint XGetImage(nint d, nint window, int x, int y, uint w, uint h, ulong planes, int format);
    [DllImport(X)] static extern int XDestroyImage(nint image);
    [DllImport(X)] static extern int XFlush(nint d);
    [DllImport(X)] static extern int XSync(nint d, int discard);
    [DllImport(X)] static extern byte XKeysymToKeycode(nint d, nuint sym);
    [DllImport(X)] static extern nuint XkbKeycodeToKeysym(nint d, byte code, int group, int level);
    [DllImport(X)] static extern int XDisplayKeycodes(nint d, out int first, out int last);
    [DllImport(X)] static extern int XChangeKeyboardMapping(nint d, int first, int per, nuint[] syms, int n);
    [DllImport(X)] static extern nint XSetErrorHandler(Handler h);
    [DllImport(T)] static extern int XTestQueryExtension(nint d, out int a, out int b, out int c, out int e);
    [DllImport(T)] static extern int XTestFakeMotionEvent(nint d, int screen, int x, int y, ulong delay);
    [DllImport(T)] static extern int XTestFakeButtonEvent(nint d, uint button, int down, ulong delay);
    [DllImport(T)] static extern int XTestFakeKeyEvent(nint d, uint code, int down, ulong delay);

    delegate int Handler(nint d, nint error);
    static readonly Handler Quiet = (_, _) => 0;            // (X ends the program at the first error, otherwise)
    readonly nint _d, _root;
    readonly int _screen;
    readonly byte _spare;                                   // a key that the keyboard has not: for letters that it has not either

    public override (int W, int H) Size { get; }

    public XScreen()
    {
        try
        {
            _d = XOpenDisplay(null);
            if (_d == 0)
                throw new ScreenFault("The bridge does not see the PC's screen (DISPLAY)");
            if (XTestQueryExtension(_d, out _, out _, out _, out _) == 0)
                throw new ScreenFault("The PC's X server has no XTEST");
        }
        catch (DllNotFoundException)
        {
            throw new ScreenFault("The PC wants libX11 and libXtst for that");
        }
        if (Environment.GetEnvironmentVariable("WAYLAND_DISPLAY") is { Length: > 0 } && Environment.GetEnvironmentVariable("XDG_SESSION_TYPE") == "wayland")
        {
            XCloseDisplay(_d);
            throw new ScreenFault("The PC's desktop is Wayland, which shows itself to nobody: X11 is wanted");
        }
        XSetErrorHandler(Quiet);
        _screen = XDefaultScreen(_d);
        _root = XRootWindow(_d, _screen);
        Size = (XDisplayWidth(_d, _screen), XDisplayHeight(_d, _screen));
        XDisplayKeycodes(_d, out int first, out int last);
        for (int k = last; k > first && _spare == 0; k--)
            if (XkbKeycodeToKeysym(_d, (byte)k, 0, 0) == 0 && XkbKeycodeToKeysym(_d, (byte)k, 0, 1) == 0)
                _spare = (byte)k;
        if (_spare != 0)                                    // (programs do not see the first letter that a key gets that had none)
            XChangeKeyboardMapping(_d, _spare, 2, [0x20, 0x20], 1);
        XSync(_d, 0);
    }

    public override void Look(byte[] to)
    {
        nint i = XGetImage(_d, _root, 0, 0, (uint)Size.W, (uint)Size.H, ulong.MaxValue, 2);
        if (i == 0)
            throw new ScreenFault("The PC's screen cannot be read");
        try
        {
            nint data = Marshal.ReadIntPtr(i, 16);          // (XImage: width, height, xoffset, format, data, ... bytes_per_line at 44, bits_per_pixel at 48)
            int per = Marshal.ReadInt32(i, 44), bits = Marshal.ReadInt32(i, 48);
            if (bits != 32)
                throw new ScreenFault("The PC's screen has an unusual kind of pixels");
            for (int y = 0; y < Size.H; y++)
                Marshal.Copy(data + y * per, to, y * Size.W * 4, Size.W * 4);
        }
        finally
        {
            XDestroyImage(i);
        }
    }

    public override void Move(int x, int y)
    {
        XTestFakeMotionEvent(_d, _screen, x, y, 0);
        XFlush(_d);
    }

    public override void Button(int which, bool down)
    {
        XTestFakeButtonEvent(_d, which == 2 ? 3u : 1u, down ? 1 : 0, 0);
        XFlush(_d);
    }

    public override void Wheel(int clicks)
    {
        for (int k = Math.Abs(clicks); k > 0; k--)
        {
            XTestFakeButtonEvent(_d, clicks > 0 ? 4u : 5u, 1, 0);
            XTestFakeButtonEvent(_d, clicks > 0 ? 4u : 5u, 0, 0);
        }
        XFlush(_d);
    }

    void Press(nuint sym, bool control = false, bool alt = false)
    {
        byte code = XKeysymToKeycode(_d, sym);
        bool shift = false;
        if (code != 0 && XkbKeycodeToKeysym(_d, code, 0, 0) != sym)
            if (XkbKeycodeToKeysym(_d, code, 0, 1) == sym)
                shift = true;
            else
                code = 0;
        if (code == 0)                                      // (not on this keyboard as it is now: the spare key becomes it)
        {
            if (_spare == 0)
                return;
            XChangeKeyboardMapping(_d, _spare, 2, [sym, sym], 1);
            XSync(_d, 0);
            Thread.Sleep(20);                               // (who has the keys has to hear of it first)
            code = _spare;
        }
        var with = new List<byte>();
        if (shift) with.Add(XKeysymToKeycode(_d, 0xFFE1));
        if (control) with.Add(XKeysymToKeycode(_d, 0xFFE3));
        if (alt) with.Add(XKeysymToKeycode(_d, 0xFFE9));
        foreach (byte w in with)
            XTestFakeKeyEvent(_d, w, 1, 0);
        XTestFakeKeyEvent(_d, code, 1, 0);
        XTestFakeKeyEvent(_d, code, 0, 0);
        with.Reverse();
        foreach (byte w in with)
            XTestFakeKeyEvent(_d, w, 0, 0);
        XFlush(_d);
        if (code == _spare)
            Thread.Sleep(20);
    }

    public override void Letter(string letter)
    {
        foreach (var r in letter.EnumerateRunes())
            Press(r.Value < 0x100 ? (nuint)r.Value : 0x01000000u + (nuint)r.Value);
    }

    public override void Control(char letter) => Press(char.ToLowerInvariant(letter), true);

    public override void Key(Special key, bool control, bool alt) => Press(key switch
    {
        Special.Return => 0xFF0D, Special.Back => 0xFF08, Special.Tab => 0xFF09, Special.Escape => 0xFF1B, Special.Left => 0xFF51, Special.Up => 0xFF52, Special.Right => 0xFF53, Special.Down => 0xFF54,
        Special.PageUp => 0xFF55, Special.PageDown => 0xFF56, Special.End => 0xFF57, Special.Home => 0xFF50, Special.Insert => 0xFF63, Special.Delete => 0xFFFF, Special.Menu => 0xFF67, Special.Win => 0xFFEB,
        _ => (nuint)(0xFFBE + (key - Special.F1))
    }, control, alt);

    public override void Dispose()
    {
        if (_spare != 0)
            XChangeKeyboardMapping(_d, _spare, 2, [0, 0], 1);
        XCloseDisplay(_d);
        base.Dispose();
    }
}
