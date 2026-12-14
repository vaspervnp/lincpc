// Files.cs - LinCPC's paths on the PC (plan item 49). A program names /usr/share/vrouves/stage01.dat or
// $HOME/.vrouves as on the CPC; on the PC such an absolute path is under a folder that stands for the
// CPC's root: $LINCPC_ROOT, or ./cpcroot (where the program is started), or the cpcroot beside the program.
// A relative path stays relative.
//
// tools/pccs.py makes the program's project with `global using` aliases, so that the program's File,
// Directory, FileStream, StreamReader, StreamWriter and Environment are these, which pass every path
// through Root.Map and otherwise do what .NET's do. $HOME is /home/<the user> there.
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;

namespace LinCPC.Pc
{
    public static class Root
    {
        public static readonly string Dir = Find();

        // $LINCPC_ROOT; else ./cpcroot; else the cpcroot beside the program (a copy started from elsewhere,
        // say from the Finder or the Explorer)
        static string Find()
        {
            string r = System.Environment.GetEnvironmentVariable("LINCPC_ROOT");
            if (!string.IsNullOrEmpty(r))
                return Path.GetFullPath(r);
            string here = Path.GetFullPath("cpcroot"), beside = Path.Combine(AppContext.BaseDirectory, "cpcroot");
            return !System.IO.Directory.Exists(here) && System.IO.Directory.Exists(beside) ? beside : here;
        }

        public static string Map(string path)
        {
            if (path == null || !path.StartsWith("/"))
                return path;
            return Path.Combine(Dir, path.TrimStart('/'));
        }
    }

    public class FileStream : System.IO.FileStream
    {
        public FileStream(string path, FileMode mode) : base(Root.Map(path), mode) { }
        public FileStream(string path, FileMode mode, FileAccess access) : base(Root.Map(path), mode, access) { }
        public FileStream(string path, FileMode mode, FileAccess access, FileShare share)
            : base(Root.Map(path), mode, access, share) { }
        public FileStream(string path, FileMode mode, FileAccess access, FileShare share, int bufferSize)
            : base(Root.Map(path), mode, access, share, bufferSize) { }
    }

    public class StreamReader : System.IO.StreamReader
    {
        public StreamReader(Stream s) : base(s) { }
        public StreamReader(Stream s, Encoding e) : base(s, e) { }
        public StreamReader(string path) : base(Root.Map(path)) { }
        public StreamReader(string path, Encoding e) : base(Root.Map(path), e) { }
    }

    public class StreamWriter : System.IO.StreamWriter
    {
        public StreamWriter(Stream s) : base(s) { }
        public StreamWriter(Stream s, Encoding e) : base(s, e) { }
        public StreamWriter(string path) : base(Root.Map(path)) { }
        public StreamWriter(string path, bool append) : base(Root.Map(path), append) { }
        public StreamWriter(string path, bool append, Encoding e) : base(Root.Map(path), append, e) { }
    }

    public static class File
    {
        public static bool Exists(string p) => System.IO.File.Exists(Root.Map(p));
        public static FileStream OpenRead(string p) => new FileStream(p, FileMode.Open, FileAccess.Read, FileShare.Read);
        public static FileStream OpenWrite(string p) => new FileStream(p, FileMode.OpenOrCreate, FileAccess.Write);
        public static FileStream Create(string p) => new FileStream(p, FileMode.Create, FileAccess.ReadWrite);
        public static FileStream Open(string p, FileMode m) => new FileStream(p, m);
        public static FileStream Open(string p, FileMode m, FileAccess a) => new FileStream(p, m, a);
        public static StreamReader OpenText(string p) => new StreamReader(p);
        public static StreamWriter CreateText(string p) => new StreamWriter(p);
        public static StreamWriter AppendText(string p) => new StreamWriter(p, true);
        public static byte[] ReadAllBytes(string p) => System.IO.File.ReadAllBytes(Root.Map(p));
        public static void WriteAllBytes(string p, byte[] b) => System.IO.File.WriteAllBytes(Root.Map(p), b);
        public static string ReadAllText(string p) => System.IO.File.ReadAllText(Root.Map(p));
        public static string ReadAllText(string p, Encoding e) => System.IO.File.ReadAllText(Root.Map(p), e);
        public static void WriteAllText(string p, string s) => System.IO.File.WriteAllText(Root.Map(p), s);
        public static void WriteAllText(string p, string s, Encoding e) => System.IO.File.WriteAllText(Root.Map(p), s, e);
        public static string[] ReadAllLines(string p) => System.IO.File.ReadAllLines(Root.Map(p));
        public static IEnumerable<string> ReadLines(string p) => System.IO.File.ReadLines(Root.Map(p));
        public static void WriteAllLines(string p, IEnumerable<string> l) => System.IO.File.WriteAllLines(Root.Map(p), l);
        public static void WriteAllLines(string p, string[] l) => System.IO.File.WriteAllLines(Root.Map(p), l);
        public static void AppendAllText(string p, string s) => System.IO.File.AppendAllText(Root.Map(p), s);
        public static void AppendAllLines(string p, IEnumerable<string> l) => System.IO.File.AppendAllLines(Root.Map(p), l);
        public static void Delete(string p) => System.IO.File.Delete(Root.Map(p));
        public static void Copy(string a, string b) => System.IO.File.Copy(Root.Map(a), Root.Map(b));
        public static void Copy(string a, string b, bool over) => System.IO.File.Copy(Root.Map(a), Root.Map(b), over);
        public static void Move(string a, string b) => System.IO.File.Move(Root.Map(a), Root.Map(b));
        public static DateTime GetLastWriteTime(string p) => System.IO.File.GetLastWriteTime(Root.Map(p));
    }

    public static class Directory
    {
        static string[] Back(string[] a, string asked)          // the CPC's paths again
        {
            if (asked == null || !asked.StartsWith("/"))
                return a;
            for (int i = 0; i < a.Length; i++)
                a[i] = "/" + Path.GetRelativePath(Root.Dir, a[i]).Replace('\\', '/');
            return a;
        }

        public static bool Exists(string p) => System.IO.Directory.Exists(Root.Map(p));
        public static DirectoryInfo CreateDirectory(string p) => System.IO.Directory.CreateDirectory(Root.Map(p));
        public static void Delete(string p) => System.IO.Directory.Delete(Root.Map(p));
        public static void Delete(string p, bool all) => System.IO.Directory.Delete(Root.Map(p), all);
        public static string[] GetFiles(string p) => Back(System.IO.Directory.GetFiles(Root.Map(p)), p);
        public static string[] GetFiles(string p, string pattern) => Back(System.IO.Directory.GetFiles(Root.Map(p), pattern), p);
        public static string[] GetDirectories(string p) => Back(System.IO.Directory.GetDirectories(Root.Map(p)), p);
        public static string[] GetFileSystemEntries(string p) => Back(System.IO.Directory.GetFileSystemEntries(Root.Map(p)), p);
        public static void Move(string a, string b) => System.IO.Directory.Move(Root.Map(a), Root.Map(b));
        public static string GetCurrentDirectory() => System.IO.Directory.GetCurrentDirectory();
        public static void SetCurrentDirectory(string p) => System.IO.Directory.SetCurrentDirectory(Root.Map(p));
    }

    // System.Environment, with $HOME as the CPC has it
    public static class Environment
    {
        public static int TickCount => System.Environment.TickCount;
        public static long TickCount64 => System.Environment.TickCount64;
        public static string NewLine => System.Environment.NewLine;
        public static string UserName => System.Environment.UserName;
        public static string MachineName => System.Environment.MachineName;
        public static int ProcessorCount => System.Environment.ProcessorCount;
        public static Version Version => System.Environment.Version;
        public static string CommandLine => System.Environment.CommandLine;
        public static string StackTrace => System.Environment.StackTrace;
        public static int ExitCode { get => System.Environment.ExitCode; set => System.Environment.ExitCode = value; }
        public static string CurrentDirectory
        {
            get => System.Environment.CurrentDirectory;
            set => System.Environment.CurrentDirectory = value;
        }
        public static string[] GetCommandLineArgs() => System.Environment.GetCommandLineArgs();
        public static void Exit(int code)
        {
            Cpc.Dump();
            System.Environment.Exit(code);
        }

        public static string GetEnvironmentVariable(string name)
        {
            if (name == "HOME")
            {
                string home = "/home/" + System.Environment.UserName;
                System.IO.Directory.CreateDirectory(Root.Map(home));
                return home;
            }
            if (name == "USER")
                return System.Environment.UserName;
            return System.Environment.GetEnvironmentVariable(name);
        }

        public static void SetEnvironmentVariable(string name, string value) =>
            System.Environment.SetEnvironmentVariable(name, value);
    }
}
