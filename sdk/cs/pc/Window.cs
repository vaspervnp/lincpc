// Window.cs - the CPC's screen in a window (Avalonia), at twice its size (LINCPC_SCALE), and the PC's
// keys as the CPC's matrix. The window runs on a thread of its own (an STA one on Windows, as Win32 wants)
// and the program goes on in Main; on macOS it is the other way round (Boot.cs).
using System;
using System.Threading;
using Avalonia;
using Avalonia.Controls;
using Avalonia.Controls.ApplicationLifetimes;
using Avalonia.Input;
using Avalonia.Media;
using Avalonia.Media.Imaging;
using Avalonia.Platform;
using Avalonia.Threading;
using AvKey = Avalonia.Input.Key;

namespace LinCPC.Pc
{
    static class Window
    {
        static readonly ManualResetEventSlim ready = new ManualResetEventSlim();
        public static int Scale = 2;

        public static void Open()
        {
            if (int.TryParse(System.Environment.GetEnvironmentVariable("LINCPC_SCALE"), out int s) && s >= 1 && s <= 4)
                Scale = s;
            if (Boot.MacMode)
            {
                Boot.WantWindow.Set();              // macOS: the first thread runs it (Boot.Main)
                ready.Wait(10000);
                return;
            }
            var t = new Thread(RunHere);
            t.IsBackground = true;
            if (OperatingSystem.IsWindows())
                t.SetApartmentState(ApartmentState.STA);
            t.Start();
            ready.Wait(10000);
        }

        // the window's loop, on this thread, until it is closed; then the program ends
        public static void RunHere()
        {
            AppBuilder.Configure<App>().UsePlatformDetect()
                .StartWithClassicDesktopLifetime(new string[0], ShutdownMode.OnMainWindowClose);
            Cpc.Dump();
            System.Environment.Exit(0);
        }

        class App : Application
        {
            public override void OnFrameworkInitializationCompleted()
            {
                if (ApplicationLifetime is IClassicDesktopStyleApplicationLifetime d)
                    d.MainWindow = new CpcWindow();
                base.OnFrameworkInitializationCompleted();
                ready.Set();
            }
        }

        // 640 x 200 CRTC pixels, shown 2 wide and 4 high at scale 2 (the CPC's pixels are tall), in a border
        class CpcWindow : Avalonia.Controls.Window
        {
            const int Border = 16;          // CRTC pixels of border on each side, as the CPC shows some
            readonly WriteableBitmap bmp = new WriteableBitmap(new PixelSize(640, 200), new Vector(96, 96),
                                                               PixelFormat.Bgra8888, AlphaFormat.Opaque);
            readonly uint[] px = new uint[640 * 200];

            public CpcWindow()
            {
                Title = System.AppDomain.CurrentDomain.FriendlyName + " - LinCPC";
                int s = Scale;
                Width = (640 + 2 * Border) * s;
                Height = (200 + 2 * Border) * 2 * s;
                CanResize = true;
                Content = new Screen(this);
                var timer = new DispatcherTimer { Interval = TimeSpan.FromMilliseconds(20) };
                timer.Tick += (o, e) => Refresh();
                timer.Start();
                KeyDown += (o, e) => { Key(e, true); e.Handled = true; };
                KeyUp += (o, e) => { Key(e, false); e.Handled = true; };
                Deactivated += (o, e) => { lock (Cpc.Lock) Array.Clear(Cpc.Down, 0, 10); };
            }

            // LINCPC_SHOT=file.png[:frame]: the window as it is, into a PNG, at that frame (100 by default)
            string shot = System.Environment.GetEnvironmentVariable("LINCPC_SHOT");

            void Refresh()
            {
                Cpc.Render(px);
                using (var fb = bmp.Lock())
                    System.Runtime.InteropServices.Marshal.Copy((int[])(object)px, 0, fb.Address, px.Length);
                ((Control)Content).InvalidateVisual();
                if (!string.IsNullOrEmpty(shot))
                {
                    string[] p = shot.Split(':');
                    if (Cpc.Frame >= (p.Length > 1 ? int.Parse(p[1]) : 100))
                    {
                        shot = null;
                        var c = (Control)Content;
                        var rtb = new RenderTargetBitmap(new PixelSize((int)c.Bounds.Width, (int)c.Bounds.Height));
                        rtb.Render(c);
                        rtb.Save(p[0]);
                    }
                }
            }

            class Screen : Control
            {
                readonly CpcWindow w;
                public Screen(CpcWindow w)
                {
                    this.w = w;
                    RenderOptions.SetBitmapInterpolationMode(this, BitmapInterpolationMode.None);
                }

                public override void Render(DrawingContext ctx)
                {
                    var r = new Rect(Bounds.Size);
                    ctx.FillRectangle(new SolidColorBrush(Color.FromUInt32(Cpc.Rgb(Cpc.Pens[16]))), r);
                    // the picture in the middle, the border around it in proportion
                    double sx = r.Width / (640 + 2 * Border), sy = r.Height / (2 * (200 + 2 * Border));
                    var dst = new Rect(Border * sx, 2 * Border * sy, 640 * sx, 400 * sy);
                    ctx.DrawImage(w.bmp, new Rect(0, 0, 640, 200), dst);
                }
            }

            static void Key(KeyEventArgs e, bool down)
            {
                int k = Map(e.Key);
                if (k >= 0)
                    Cpc.SetKey(k, down);
            }

            // the PC's keys: the CPC's numbers (LinCPC.Graphics.Key); ALT is COPY, the numeric keypad's
            // 8 2 4 6 and 0 / 5 the joystick
            static int Map(AvKey k)
            {
                switch (k)
                {
                    case AvKey.Up: return 0;
                    case AvKey.Right: return 1;
                    case AvKey.Down: return 2;
                    case AvKey.Left: return 8;
                    case AvKey.Return: return 18;
                    case AvKey.Space: return 47;
                    case AvKey.Escape: return 66;
                    case AvKey.Tab: return 68;
                    case AvKey.Back: return 79;
                    case AvKey.Delete: return 16;
                    case AvKey.LeftShift: case AvKey.RightShift: return 21;
                    case AvKey.LeftCtrl: case AvKey.RightCtrl: return 23;
                    case AvKey.LeftAlt: case AvKey.RightAlt: return 9;
                    case AvKey.CapsLock: return 70;
                    case AvKey.NumPad8: return 72;
                    case AvKey.NumPad2: return 73;
                    case AvKey.NumPad4: return 74;
                    case AvKey.NumPad6: return 75;
                    case AvKey.NumPad5: return 76;
                    case AvKey.NumPad0: return 77;
                    case AvKey.OemComma: return 39;
                    case AvKey.OemPeriod: return 31;
                    case AvKey.OemMinus: return 25;
                }
                if (k >= AvKey.A && k <= AvKey.Z)
                    return Letters[k - AvKey.A];
                if (k >= AvKey.D0 && k <= AvKey.D9)
                    return Digits[k - AvKey.D0];
                return -1;
            }

            static readonly int[] Letters = { 69, 54, 62, 61, 58, 53, 52, 44, 35, 45, 37, 36, 38, 46, 34, 27,
                                              67, 50, 60, 51, 42, 55, 59, 63, 43, 71 };
            static readonly int[] Digits = { 32, 64, 65, 57, 56, 49, 48, 41, 40, 33 };
        }
    }
}
