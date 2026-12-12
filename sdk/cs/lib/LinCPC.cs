// LinCPC.cs - a library of the SDK: what this system has and .NET has no name for.
//
//     using LinCPC;
//
//     Machine      the system and the hardware: memory, banks, boards, how long it has been up
//     Network      the M4 Board's side of things: is the network up, the address, the name
//     Terminal     the terminal the program writes to: which one, how large, a console or a window
//     Consoles     the consoles (tty1 to tty6): which one the screen shows, switching
//     User         who runs the program
//     FileStatus   the owner and the permission bits of a file, and changing them
//
// lcs finds this file by the namespace the using line names, and compiles of it what the program
// uses: a program that asks for Machine.MemoryK alone carries that and nothing else of it.
// Everything here is the kernel's own answer, through the C library (sdk/include/unistd.h).
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;

namespace LinCPC
{
    // the C library's part, and the answers of the kernel as bytes
    static class Kernel
    {
        [DllImport("libc")] public static extern short sysinfo(short what, short which, byte[] answer);
        [DllImport("libc")] public static extern short netinfo(byte[] answer);
        [DllImport("libc")] public static extern ushort uptime(ref short seconds);
        [DllImport("libc")] public static extern short ioctl(short fd, short request, short argument);
        [DllImport("libc")] public static extern short vtctl(short operation, short argument);
        [DllImport("libc")] public static extern short getuid();
        [DllImport("libc")] public static extern short geteuid();
        [DllImport("libc")] public static extern short stat(string path, byte[] answer);
        [DllImport("libc")] public static extern short chmod(string path, short mode);
        [DllImport("libc")] public static extern short chown(string path, short uid, short gid);
        [DllImport("libc")] public static extern short sync();

        public static byte[] Ask(short what, short which)
        {
            var answer = new byte[64];
            sysinfo(what, which, answer);
            return answer;
        }

        public static int Word(byte[] a, int at) => a[at] | (a[at + 1] << 8);

        public static string Text(byte[] a, int at)         // a text that a 0 ends
        {
            var sb = new StringBuilder();
            while (at < a.Length && a[at] != 0)
                sb.Append((char)a[at++]);
            return sb.ToString();
        }

        public static string Dotted(byte[] a, int at) => a[at] + "." + a[at + 1] + "." + a[at + 2] + "." + a[at + 3];
    }

    public static class Machine
    {
        static string Uname(int nth)                        // four texts, one behind the other
        {
            byte[] a = Kernel.Ask(3, 0);
            int at = 0;
            for (; nth > 0; nth--)
            {
                while (a[at] != 0)
                    at++;
                at++;
            }
            return Kernel.Text(a, at);
        }

        public static string Name => Uname(0);              // "LinCPC"
        public static string Release => Uname(1);           // "0.9.0"
        public static string Version => Uname(2);
        public static string Processor => Uname(3);         // "z80"

        public static int MemoryK => Kernel.Word(Kernel.Ask(0, 0), 0);          // all RAM, in K
        public static int FilePages => Kernel.Word(Kernel.Ask(0, 0), 2);        // pages of 256 bytes that hold files
        public static int FreeFilePages => Kernel.Word(Kernel.Ask(0, 0), 4);
        public static int Banks => Kernel.Ask(0, 0)[6];                         // RAM banks of 16K
        public static int FreeProcessPages => Kernel.Ask(0, 0)[7];              // memory programs may still ask for
        public static int Processes => Kernel.Ask(0, 0)[8];

        public static bool HasM4 => Kernel.Ask(6, 0)[0] != 0;                   // the M4 Board: SD card and network
        public static bool HasSymbiface => Kernel.Ask(6, 0)[1] != 0;            // SYMBiFACE II: clock, mouse, RAM
        public static bool HasMouse => Kernel.Ask(6, 0)[2] != 0;
        public static bool HasClock => Kernel.Ask(6, 0)[3] != 0;

        public static int UptimeSeconds
        {
            get
            {
                short seconds = 0;
                int minutes = Kernel.uptime(ref seconds);
                return minutes * 60 + seconds;
            }
        }

        // what is in memory goes to the SD card now (the system does it by itself a little later)
        public static void Sync() { Kernel.sync(); }
    }

    public static class Network
    {
        static byte[] Info()
        {
            var a = new byte[52];
            Kernel.netinfo(a);
            return a;
        }

        public static bool HasBoard => (Info()[0] & 1) != 0;
        public static bool IsUp => (Info()[0] & 2) != 0;
        public static string Address => Kernel.Dotted(Info(), 1);
        public static string Netmask => Kernel.Dotted(Info(), 5);
        public static string Gateway => Kernel.Dotted(Info(), 9);
        public static string NameServer => Kernel.Dotted(Info(), 13);
        public static string HostName => Kernel.Text(Info(), 35);

        public static string MacAddress
        {
            get
            {
                byte[] a = Info();
                var sb = new StringBuilder();
                for (int i = 17; i < 23; i++)
                {
                    if (i > 17)
                        sb.Append(':');
                    sb.Append(a[i].ToString("X2"));
                }
                return sb.ToString();
            }
        }
    }

    // The terminal the program's output goes to. Number: 0 to 5 are the consoles tty1 to tty6, 6 to 13
    // the terminals pts/0 to pts/7 (windows, and logins over the network); -1: none, the output goes
    // to a file or a pipe.
    public static class Terminal
    {
        public static int Number => Kernel.ioctl(1, 7, 0);

        public static string Name
        {
            get
            {
                int n = Number;
                return n < 0 ? "" : n < 6 ? "tty" + (n + 1) : "pts/" + (n - 6);
            }
        }

        static int Fact(int at, int otherwise)
        {
            int n = Number;
            return n < 0 ? otherwise : Kernel.Ask(2, (short)n)[at];
        }

        public static int Columns => Fact(1, 80);
        public static int Rows => Fact(2, 24);
        public static bool IsConsole => Number >= 0 && Fact(28, 0) == 0;
        public static bool IsWindow => Fact(28, 0) >= 1 && Fact(28, 0) <= 4;    // a window of a desktop
        public static int Desktop => IsWindow ? Fact(28, 0) : 0;                // which desktop: 1 to 4
        public static bool IsNetwork => Fact(28, 0) >= 128;                     // a login over the network
    }

    // The consoles, counted from 0: tty1 is 0.
    public static class Consoles
    {
        public static int Current => Kernel.vtctl(0, 0);            // the one the screen shows
        public static int FirstFree => Kernel.vtctl(6, 0);          // the first that nobody uses; -1: none
        public static void Show(int number) { Kernel.vtctl(1, (short)number); }
    }

    public static class User
    {
        public static int Id => Kernel.getuid();                    // who started the program
        public static int EffectiveId => Kernel.geteuid();          // whose rights it has (0 under su and sudo)
        public static bool IsRoot => Kernel.geteuid() == 0;
        public static string Name => NameOf(Kernel.getuid());

        // the name of a user by number, as /etc/passwd has it; the number as text if it has none
        public static string NameOf(int id)
        {
            if (File.Exists("/etc/passwd"))
                foreach (string line in File.ReadAllLines("/etc/passwd"))
                {
                    string[] parts = line.Split(':');
                    if (parts.Length > 2 && parts[2] == id.ToString())
                        return parts[0];
                }
            return id.ToString();
        }
    }

    // What the system knows of a file beyond its content.
    public class FileStatus
    {
        public int Mode { get; private set; }               // the permission bits: 0b110_100_100 is rw-r--r--
        public bool IsDirectory { get; private set; }
        public int Owner { get; private set; }              // a user's number
        public int Group { get; private set; }
        public int Size { get; private set; }
        public int Links { get; private set; }

        public FileStatus(string path)
        {
            var a = new byte[16];
            if (Kernel.stat(path, a) != 0)
                cs_C.Fail(path);
            int mode = Kernel.Word(a, 0);
            Mode = mode & 0x1FF;
            IsDirectory = (mode & 0xF000) == 0x4000;
            Owner = Kernel.Word(a, 2);
            Group = Kernel.Word(a, 4);
            Size = Kernel.Word(a, 6);
            Links = a[14];
        }

        // as ls -l writes it: drwxr-xr-x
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
            if (Kernel.chmod(path, (short)mode) != 0)
                cs_C.Fail(path);
        }

        // -1 leaves the owner, or the group, as it is. Root only.
        public static void SetOwner(string path, int owner, int group)
        {
            if (Kernel.chown(path, (short)owner, (short)group) != 0)
                cs_C.Fail(path);
        }
    }
}
