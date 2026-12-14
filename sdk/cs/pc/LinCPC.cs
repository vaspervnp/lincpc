// LinCPC.cs on the PC (plan item 49): the classes of sdk/cs/lib/LinCPC.cs with the PC's answers. The
// machine is "LinCPC" on .NET; memory and processes are the PC's own; there is no M4 Board, no consoles
// to switch; files are those under the CPC's root (Files.cs).
using System;
using System.Diagnostics;
using System.Net;
using System.Net.NetworkInformation;
using System.Text;
using LinCPC.Pc;

namespace LinCPC
{
    public static class Machine
    {
        public static string Name => "LinCPC";
        public static string Release => "0.9.0";
        public static string Version => ".NET " + System.Environment.Version;
        public static string Processor => System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture.ToString().ToLower();

        public static int MemoryK => (int)Math.Min(int.MaxValue, GC.GetGCMemoryInfo().TotalAvailableMemoryBytes / 1024);
        public static int FilePages => 0;
        public static int FreeFilePages => 0;
        public static int Banks => 0;
        public static int FreeProcessPages => 0;
        public static int Processes => Process.GetProcesses().Length;

        public static bool HasM4 => false;
        public static bool HasSymbiface => false;
        public static bool HasMouse => false;
        public static bool HasClock => true;

        public static int UptimeSeconds => (int)(System.Environment.TickCount64 / 1000);

        public static void Sync() { }
    }

    public static class Network
    {
        public static bool HasBoard => true;
        public static bool IsUp => NetworkInterface.GetIsNetworkAvailable();
        public static string Address
        {
            get
            {
                foreach (var a in Dns.GetHostAddresses(Dns.GetHostName()))
                    if (a.AddressFamily == System.Net.Sockets.AddressFamily.InterNetwork)
                        return a.ToString();
                return "0.0.0.0";
            }
        }
        public static string Netmask => "255.255.255.0";
        public static string Gateway => "0.0.0.0";
        public static string NameServer => "0.0.0.0";
        public static string HostName => Dns.GetHostName();
        public static string MacAddress => "00:00:00:00:00:00";
    }

    public static class Terminal
    {
        public static int Number => Console.IsOutputRedirected ? -1 : 0;
        public static string Name => Number < 0 ? "" : "tty1";
        public static int Columns => Console.IsOutputRedirected ? 80 : Math.Max(1, Console.WindowWidth);
        public static int Rows => Console.IsOutputRedirected ? 24 : Math.Max(1, Console.WindowHeight - 1);
        public static bool IsConsole => Number >= 0;
        public static bool IsWindow => false;
        public static int Desktop => 0;
        public static bool IsNetwork => false;
    }

    public static class Consoles
    {
        public static int Current => 0;
        public static int FirstFree => -1;
        public static void Show(int number) { }
    }

    public static class User
    {
        public static int Id => 1000;
        public static int EffectiveId => 1000;
        public static bool IsRoot => false;
        public static string Name => System.Environment.UserName;

        public static string NameOf(int id)
        {
            if (File.Exists("/etc/passwd"))
                foreach (string line in File.ReadAllLines("/etc/passwd"))
                {
                    string[] parts = line.Split(':');
                    if (parts.Length > 2 && parts[2] == id.ToString())
                        return parts[0];
                }
            return id == 1000 ? Name : id.ToString();
        }
    }

    public class FileStatus
    {
        public int Mode { get; private set; }
        public bool IsDirectory { get; private set; }
        public int Owner { get; private set; }
        public int Group { get; private set; }
        public int Size { get; private set; }
        public int Links { get; private set; }

        public FileStatus(string path)
        {
            string p = Root.Map(path);
            IsDirectory = System.IO.Directory.Exists(p);
            if (!IsDirectory && !System.IO.File.Exists(p))
                throw new System.IO.FileNotFoundException(path + ": No such file or directory");
            Links = 1;
            Owner = Group = User.Id;
            if (!IsDirectory)
                Size = (int)Math.Min(int.MaxValue, new System.IO.FileInfo(p).Length);
            if (!OperatingSystem.IsWindows())
                Mode = (int)System.IO.File.GetUnixFileMode(p) & 0x1FF;
            else
                Mode = IsDirectory ? 0x1ED : 0x1A4;
        }

        public override string ToString()
        {
            var sb = new StringBuilder();
            sb.Append(IsDirectory ? 'd' : '-');
            for (int bit = 8; bit >= 0; bit--)
                sb.Append((Mode & (1 << bit)) == 0 ? '-' : "xwr"[bit % 3]);
            return sb.ToString();
        }

        public static void SetMode(string path, int mode)
        {
            if (!OperatingSystem.IsWindows())
                System.IO.File.SetUnixFileMode(Root.Map(path), (System.IO.UnixFileMode)(mode & 0x1FF));
        }

        public static void SetOwner(string path, int owner, int group) { }
    }
}
