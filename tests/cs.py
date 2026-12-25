#!/usr/bin/env python3
"""Test lcs, the C# compiler (tools/lcs.py): the same source through .NET and through LinCPC.

    python3 tests/cs.py [name ...]             (or: make test-cs)

Every program of tests/cs is run twice. Once by the real thing: "dotnet run
name.cs" on this PC, .NET 10, whose output is what is right (it is kept in
build/cs until the source changes). And once as lcs compiles it, inside
LinCPC in the headless emulator. The two must write the same, line for line.

A source may say, in comments:
    // input: text      a line typed while it runs (given to both)
    // pages: N         the private memory lcs gives the program
    // libraries: A.cs  the libraries of tests/cs/libs it uses. lcs finds them
                        by the program's using lines (it is given -L for that
                        directory and for sdk/examples); .NET gets the program
                        and those files as a project

A program may write more than a screen holds: in LinCPC its output goes to a
file, "prog one two > /tmp/o", and a small C++ program made for this test,
pg, shows that file twenty lines at a time.

Five of them run a second time as lcs --gc-stress builds them (names ending
in "gc"): the program then collects its garbage before every single
allocation and spoils what it frees. A reference the collector fails to
see - a value that waits in a place it does not look at - would change
what the program writes.

A program may also be a project (PROJECTS: a .csproj and the files under it,
sdk/examples/stock): lcs is given the project file and .NET "dotnet run
--project" on a copy of the same directories. One line of it is each side's
own, by a file that a condition of the project chooses.

Then come the things only LinCPC can be asked: programs that end with an
exception nobody catches (what .NET writes about it and how it ends differ
by system, so what is expected is written down here), one that calls the
system, one that reads keys as they are pressed and writes where it likes
on the screen, programs that use libraries only LinCPC has (the SDK's LinCPC
and its network library, one with a part in C++), a program of several files
("//// file: name.cs" in its text starts the next one), a project laid out
here that uses what a project file can say beyond the plain case (XPROJ:
built twice, the second time with -p and -D), sources lcs must refuse, with
the line and the reason, and projects it must refuse, with the file.

It wants an emulator with a RAM expansion: CPCEMU_DIR=build/cpcemu576.
Without dotnet on the PC the first part is left out, and the test says so.
"""
import glob, hashlib, os, re, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cpctest
import cc as cctest

BUILD = os.path.join(ROOT, "build", "cs")
LIBDIR = os.path.join(ROOT, "tests", "cs", "libs")         # libraries for the tests of using
LCS = [sys.executable, os.path.join(ROOT, "tools", "lcs.py"), "-L", LIBDIR, "-L", os.path.join(ROOT, "sdk", "examples")]
LCC = [sys.executable, os.path.join(ROOT, "tools", "lcc.py")]

# pg FILE N: ten lines of FILE from line N on (0 is the first), each behind a ">" (what does not fit
# in a row of the screen follows behind a "+"), then "=more" or "=end"
PG = r"""
#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
char buf[128];
char out[240];
void show(int len)
{
    int at = 0, n;
    char first = '>';
    do {
        n = len - at > 78 ? 78 : len - at;
        write(1, &first, 1);
        write(1, out + at, n);
        write(1, "\n", 1);
        first = '+';
        at += n;
    } while (at < len);
}
int main(int argc, char **argv)
{
    int from = atoi(argv[2]);
    int line = 0, n, i, len = 0;
    int fd = open(argv[1], O_RDONLY, 0);
    char more = 0;
    if (fd < 0) {
        write(1, "=none\n", 6);
        return 1;
    }
    while (!more && (n = read(fd, buf, 128)) > 0) {
        for (i = 0; i < n; i++) {
            if (line >= from + 10) {
                more = 1;
                break;
            }
            if (buf[i] == '\n') {
                if (line >= from)
                    show(len);
                len = 0;
                line++;
            } else if (line >= from && len < 234)
                out[len++] = buf[i];
        }
    }
    if (!more && len > 0 && line >= from)
        show(len);
    if (more)
        write(1, "=more\n", 6);
    else
        write(1, "=end\n", 5);
    close(fd);
    return 0;
}
"""
ARGS = "one two"
STRESS = ("arrays", "classes", "lists", "shop", "strings")     # these run once more with the collector at every step
bad = 0

# programs that end badly: (name, source, what the screen shows, exit status)
ENDINGS = [
    ("xindex", """int[] a = new int[3];
int i = 3;
Console.WriteLine("before");
a[i] = 1;
Console.WriteLine("after");
""", ["before", "Unhandled exception. System.IndexOutOfRangeException: Index was outside the bounds of the array."], 1),
    ("xthrow", """class Account
{
    int balance = 10;
    public void Take(int n)
    {
        if (n > balance) throw new InvalidOperationException("not enough: " + balance);
        balance -= n;
    }
}
class Program
{
    static void Main()
    {
        var a = new Account();
        a.Take(4);
        Console.WriteLine("took 4");
        a.Take(7);
        Console.WriteLine("took 7");
    }
}
""", ["took 4", "Unhandled exception. System.InvalidOperationException: not enough: 6"], 1),
    ("xparse", """Console.WriteLine(int.Parse("12") + 1);
Console.WriteLine(int.Parse("twelve"));
""", ["13", "Unhandled exception. System.FormatException: The input string was not in a correct format."], 1),
    ("xcast", """class Animal { }
class Dog : Animal { }
class Cat : Animal { }
class Program
{
    static void Main()
    {
        Animal a = new Dog();
        Dog d = (Dog)a;
        Console.WriteLine(d != null);
        Cat c = (Cat)a;
        Console.WriteLine("a cat?");
    }
}
""", ["True", "Unhandled exception. System.InvalidCastException: Unable to cast object to the type asked for."], 1),
    ("xmemory", """// pages: 8
var all = new List<int[]>();
Console.WriteLine("filling");
for (int i = 0; i < 1000; i++) all.Add(new int[50]);
Console.WriteLine("never");
""", ["filling", "Unhandled exception. System.OutOfMemoryException: Insufficient memory to continue the execution "
                  "of the program."], 1),
    ("xdeep", """class Deep
{
    static int Down(int n) => Down(n + 1) + 1;
    static void Main()
    {
        Console.WriteLine("going down");
        Console.WriteLine(Down(0));
    }
}
""", ["going down", "Stack overflow."], 1),
    ("xexit", """Console.WriteLine("leaving");
Environment.Exit(3);
Console.WriteLine("never");
""", ["leaving"], 3),
    ("xsys", """using System.Diagnostics;
using System.Runtime.InteropServices;
if (args[0] == "child")
{
    Console.WriteLine("the child, process " + (Environment.ProcessId > 1));
    Environment.Exit(3);
}
Console.WriteLine(Libc.getpid() == Environment.ProcessId);
Libc.write(1, "written by C\\n", 13);
short both = 0;
Libc.pipe(ref both);
var p = Process.Start("/usr/bin/xsys", "child");
p.WaitForExit();
Console.WriteLine("it ended with " + p.ExitCode + " " + p.HasExited + " " + (p.Id != Environment.ProcessId));
Console.Error.WriteLine("to the error output");
Console.Out.Write("and to the usual one\\n");
Console.WriteLine(Environment.GetCommandLineArgs().Length + " " + Environment.CurrentDirectory);

static class Libc
{
    [DllImport("libc")] public static extern short getpid();
    [DllImport("libc")] public static extern short write(short fd, string text, short count);
    [DllImport("libc")] public static extern short pipe(ref short fds);
}
""", ["True", "written by C", "the child, process True", "it ended with 3 True True", "to the error output",
      "and to the usual one", "3 /root"], 0),
    ("xmemtry", """// pages: 8
var all = new List<int[]>();
try { Console.WriteLine("filling"); } catch (Exception) { Console.WriteLine("caught"); }
for (int i = 0; i < 1000; i++) all.Add(new int[50]);
Console.WriteLine("never");
""", ["filling", "Unhandled exception. System.OutOfMemoryException: Insufficient memory to continue the execution "
                  "of the program."], 1),
    ("xnofile", """using System.IO;
Console.WriteLine("reading");
Console.WriteLine(File.ReadAllText("nothing.txt"));
""", ["reading", "Unhandled exception. System.IO.FileNotFoundException: Could not find file '/root/nothing.txt'."], 1),
    ("xreturn", """int Twice(int n) { return n * 2; }
Func<int, int> f = x => { return x + 1; };
Console.WriteLine(Twice(4) + f(1));
if (args.Length > 5)
    return 9;
Console.WriteLine("on");
if (args.Length == 2)
    return 7;
Console.WriteLine("never");
""", ["10", "on"], 7),
    ("xkeys", """Console.Clear();
Console.Write("cleared");
Console.SetCursorPosition(10, 9);
Console.Write("here");
Console.SetCursorPosition(0, 1);
Console.WriteLine($"waiting: {Console.KeyAvailable}");
int n = 0;
while (true)
{
    ConsoleKeyInfo k = Console.ReadKey(true);
    if (k.KeyChar == 'q')
        break;
    n++;
    Console.WriteLine($"{n}: {k.Key} {(int)k.KeyChar} {(k.KeyChar > ' ' ? k.KeyChar : '-')}");
}
Console.Write("echoed: ");
ConsoleKeyInfo last = Console.ReadKey();
Console.WriteLine($" {last.Key}, {n} keys before it");
Console.SetCursorPosition(0, 10);
""", ["cleared", "waiting: False", "1: A 97 a", "2: UpArrow 0 -", "3: LeftArrow 0 -", "4: Z 90 Z", "5: Enter 13 -", "6: D7 55 7",
      "echoed: x X, 6 keys before it", "          here"], 0),
    # the console as a game uses it: keys that wait, unechoed, while the program sleeps; CTRL+C as a key;
    # colours (one ink and one paper: inverse video), the cursor, the size; then a line again, with its echo
    ("xscreen", """using System.Threading;
Console.TreatControlCAsInput = true;
Console.WriteLine($"{Console.WindowWidth}x{Console.WindowHeight} {Console.CursorVisible} {Console.TreatControlCAsInput} {Console.ForegroundColor} on {Console.BackgroundColor}");
Console.CursorVisible = false;
Console.BackgroundColor = ConsoleColor.White;
Console.ForegroundColor = ConsoleColor.Black;
Console.Write("black on white");
Console.ResetColor();
Console.WriteLine($" and back: {Console.CursorVisible} {Console.BackgroundColor}");
Console.ForegroundColor = ConsoleColor.Yellow;
Console.BackgroundColor = ConsoleColor.DarkBlue;
Console.WriteLine("light on dark stays as it is");
Console.ResetColor();
int seen = 0;
while (seen < 4)
{
    while (Console.KeyAvailable)
    {
        ConsoleKeyInfo k = Console.ReadKey(true);
        seen++;
        Console.WriteLine($"{seen}: {k.Key} {(int)k.KeyChar} {k.Modifiers}");
    }
    Thread.Sleep(100);
}
Console.CursorVisible = true;
Console.Write("a line: ");
string line = Console.ReadLine() ?? "";
var cleared = new int[] { 1, 2, 3, 4 };
Array.Clear(cleared, 1, 2);
Console.WriteLine($"[{line}] {Environment.UserName} {Environment.GetEnvironmentVariable("HOME")} {Environment.GetEnvironmentVariable("USER")} "
                  + $"{Environment.GetEnvironmentVariable("PATH") == null} {string.Join("", cleared)}");
""", ["80x24 True True Gray on Black", "black on white and back: False Black", "light on dark stays as it is",
      "1: A 97 None", "2: UpArrow 0 None", "3: Z 90 Shift", "4: C 3 Control", "a line: typed", "[typed] root /root root True 1004"], 0),
    # a library of the SDK, found by its using line: what the system says of itself
    ("xlincpc", """using LinCPC;
using static LinCPC.Machine;
Console.WriteLine($"{Machine.Name} {Release.Length > 2} {Processor} {MemoryK > 128} {Banks > 4} {Processes > 1} {UptimeSeconds >= 0}");
Console.WriteLine($"{Terminal.Name} {Terminal.Number} {Terminal.Columns}x{Terminal.Rows} {Terminal.IsConsole} {Terminal.IsWindow} {Terminal.IsNetwork} {Consoles.Current}");
Console.WriteLine($"{User.Id} {User.IsRoot} {User.Name} {User.NameOf(77)} {Network.IsUp} {Network.Address} {HasM4}");
File.WriteAllText("/tmp/x.txt", "x");
FileStatus.SetMode("/tmp/x.txt", 0x1C0);
Console.WriteLine($"{new FileStatus("/etc/passwd")} {new FileStatus("/etc")} {new FileStatus("/tmp/x.txt")} {new FileStatus("/tmp/x.txt").Mode}");
var none = new FileStatus("/nothing/here");
""", ["LinCPC True z80 True True True True", "tty1 0 80x24 True False False 0", "0 True root 77 False 0.0.0.0 False",
      "-rw-r--r-- drwxr-xr-x -rwx------ 448",
      "Unhandled exception. System.IO.DirectoryNotFoundException: Could not find a part of the path '/nothing/here'."], 1),
    # a library with a part in C++ (sdk/examples/Checksums.cs and checksums.h), found in a directory of -L
    ("xsums", """using Checksums;
Console.WriteLine($"{Crc16.Of("123456789"):X4} {Fletcher.Of("123456789"):X4} {SlowCrc16.Of("123456789"):X4} {Crc16.Of(new byte[] { 49, 50, 51 }):X4}");
ushort sum = Crc16.More(0, new byte[] { 49, 50, 51, 52 }, 4);
Console.WriteLine($"{Crc16.More(sum, new byte[] { 53, 54, 55, 56, 57, 0 }, 5):X4}");
""", ["31C3 1EDE 31C3 9752", "31C3"], 0),
    # the network library where there is no network: its classes, and what it throws
    ("xnonet", """using System.Net;
using System.Net.Sockets;
using System.Text;
Console.WriteLine(IPAddress.Parse("10.0.0.7") + " " + IPAddress.Loopback + " " + new IPEndPoint(IPAddress.Any, 80) + " "
                  + IPAddress.TryParse("1.2.3", out _) + " " + IPAddress.Parse("1.2.3.4").Equals(IPAddress.Parse("1.2.3.4")));
Console.WriteLine(Encoding.ASCII.GetString(Encoding.ASCII.GetBytes("as bytes")) + " " + Dns.GetHostAddresses("localhost")[0]);
try
{
    var c = new TcpClient("127.0.0.1", 80);
    Console.WriteLine("connected?");
}
catch (SocketException e)
{
    Console.WriteLine(e.GetType().FullName + ": " + e.Message + " (" + e.ErrorCode + ")");
}
try
{
    var l = new TcpListener(IPAddress.Any, 8080);
    l.Start();
}
catch (SocketException e)
{
    Console.WriteLine(e.Message);
}
try
{
    Console.WriteLine(new TcpClient().GetStream());
}
catch (InvalidOperationException e)
{
    Console.WriteLine(e.Message);
}
IPAddress.Parse("300.1.1.1");
""", ["10.0.0.7 127.0.0.1 0.0.0.0:80 False True", "as bytes 127.0.0.1", "System.Net.Sockets.SocketException: There is no network: no M4 Board (19)",
      "There is no network: no M4 Board", "The operation is not allowed on non-connected sockets.",
      "Unhandled exception. System.FormatException: An invalid IP address was specified."], 1),
    # HttpClient's reader, given what a server would send (from a file, as if it were a connection)
    ('xhttp', r"""// pages: 44
using System.Net;
using System.Net.Sockets;
using System.Text;

// what a server would send, in a file; the client's reader takes it from there as from a connection
static HttpResponseMessage Canned(string text, bool head = false)
{
    File.WriteAllText("/tmp/answer", text.Replace("\n", "\r\n"));
    return HttpClient.cs_answer(new NetworkStream(File.OpenRead("/tmp/answer").cs_handle(), true), head, -1);
}

var a = Canned("HTTP/1.1 200 OK\nServer: canned/1\nContent-Type: text/plain; charset=utf-8\nContent-Length: 12\nX-Two: a\nx-two: b\nLast-Modified: today\n\nhello, world and more");
Console.WriteLine($"{(int)a.StatusCode} {a.StatusCode} [{a.ReasonPhrase}] {a.IsSuccessStatusCode} {a.Content.Headers.ContentType} {a.Content.Headers.ContentLength}");
Console.WriteLine(string.Join(",", a.Headers.GetValues("X-Two")) + " " + a.Headers.Contains("Content-Type") + " " + a.Content.Headers.Contains("last-modified")
                  + " [" + await a.Content.ReadAsStringAsync() + "] [" + await a.Content.ReadAsStringAsync() + "]");
a = Canned("HTTP/1.0 404 Not Found\nContent-Type: text/html\n\n<h1>gone</h1>\n");      // no length: until the server closes
Console.WriteLine($"{a.StatusCode} {a.Content.Headers.ContentLength == null} {(await a.Content.ReadAsByteArrayAsync()).Length}");
try { a.EnsureSuccessStatusCode(); }
catch (HttpRequestException e) { Console.WriteLine(e.Message + " " + e.StatusCode); }
a = Canned("HTTP/1.1 200 OK\nContent-Length: 30\n\nline one\nline two\nline three\n");
using (var lines = new StreamReader(await a.Content.ReadAsStreamAsync()))
    Console.WriteLine(lines.ReadLine() + "|" + lines.ReadLine() + "|" + lines.ReadLine() + "|" + (lines.ReadLine() ?? "end"));
try { await a.Content.ReadAsStringAsync(); }
catch (InvalidOperationException e) { Console.WriteLine(e.Message); }
a = Canned("HTTP/1.1 200 OK\nContent-Length: 11\n\ninto a file");
using (var to = File.Create("/tmp/copy"))
    await a.Content.CopyToAsync(to);
Console.WriteLine(File.ReadAllText("/tmp/copy") + " " + new FileInfo("/tmp/copy").Length);
a = Canned("HTTP/1.1 200 OK\nContent-Length: 500\n\nshort");
try { await a.Content.ReadAsStringAsync(); }
catch (HttpRequestException e) { Console.WriteLine(e.Message); }
a = Canned("HTTP/1.1 200 OK\nContent-Length: 77\n\n", true);                             // the answer to a HEAD
Console.WriteLine((await a.Content.ReadAsByteArrayAsync()).Length + " " + a.Content.Headers.ContentLength);
a = Canned("HTTP/1.1 302 Found\nLocation: http://other.example/new\nContent-Length: 0\n\n");
a.Content.Headers.ContentLength = 5;
Console.WriteLine(a.StatusCode + " " + a.Headers.Location + " " + a.Headers.Location.Host + " " + a.Content.Headers.ContentLength + " " + a + " " + new HttpRequestMessage(HttpMethod.Put, "http://h/x"));
a.Dispose();
foreach (string bad in new[] { "<html>not http</html>\n", "HTTP/1.1 abc\n\n", "" })
    try { Canned(bad); }
    catch (HttpRequestException e) { Console.WriteLine(e.Message.Substring(0, 30)); }
    catch (IOException e) { Console.WriteLine(e.Message); }
// in chunks: sizes in hex, an extension, lines behind the last, and 100 Continue in front of it all
string chunks = "HTTP/1.1 100 Continue\n\nHTTP/1.1 200 OK\nTransfer-Encoding: chunked\n\n5\nhello\n1;a=b\n,\n1C\n twenty-seven characters now\n0\nTrailer: x\n\n";
a = Canned(chunks);
Console.WriteLine(a.Content.Headers.ContentLength == null);
Console.WriteLine(await a.Content.ReadAsStringAsync());
a = Canned(chunks);
using (var some = await a.Content.ReadAsStreamAsync())
{
    var part = new byte[40];
    Console.WriteLine(some.Read(part, 0, 40) + " " + some.Read(part, 5, 35) + " " + some.Read(part, 6, 10) + " " + some.Read(part, 16, 24) + " " + some.Read(part, 34, 6) + " " + Encoding.ASCII.GetString(part, 0, 34));
}
foreach (string bad in new[] { "5\nhel", "5\nhello\n", "x\nhello\n0\n\n", "", "5\nhello\n0\nTrailer" })
    try { Console.WriteLine(await Canned("HTTP/1.1 200 OK\nTransfer-Encoding: chunked\n\n" + bad).Content.ReadAsStringAsync()); }
    catch (HttpRequestException e) { Console.Write(e.Message.Substring(0, 30) + (e.Message.Contains("at least 2 ") ? "! " : " ")); }
a = Canned("HTTP/1.1 204 No Content\n\nHTTP/1.1");
Console.WriteLine(a.StatusCode + " " + (await a.Content.ReadAsStringAsync()).Length);
""", ['200 OK [OK] True text/plain; charset=utf-8 12',
      'a,b False True [hello, world] [hello, world]',
      'NotFound True 15',
      'Response status code does not indicate success: 404 (Not Found). NotFound',
      'line one|line two|line three|end',
      'The body went out as a stream and is not here any more.',
      'into a file 11',
      'The response ended prematurely, with at least 495 additional bytes expected.',
      '0 77',
      "Found http://other.example/new other.example 5 StatusCode: 302, ReasonPhrase: 'Found' Method: PUT, RequestUri: 'http://h/x'",
      'The server returned an invalid',
      'The server returned an invalid',
      'The response ended prematurely. (ResponseEnded)',
      'True', 'hello, twenty-seven characters now', '5 1 10 18 0 hello, twenty-seven characters now',
      'The response ended prematurely! ' + 4 * 'The response ended prematurely ' + 'NoContent 0'], 0),
    # one connection for several requests: what stands in for it is a file with several answers behind each other;
    # each time the client makes a connection, cs_wire is asked for the next file
    ('xkeep', r"""// pages: 48
using System.Net;
using System.Net.Sockets;
using System.Text;

static void Canned(string name, string text) => File.WriteAllText("/tmp/" + name, text.Replace("\n", "\r\n"));
Canned("w1", "HTTP/1.1 200 OK\nContent-Length: 3\n\none"
             + "HTTP/1.1 200 OK\nTransfer-Encoding: chunked\n\n2\ntw\n1\no\n0\n\n"
             + "HTTP/1.1 204 No Content\n\n"
             + "HTTP/1.1 302 Found\nLocation: /five\nContent-Length: 9\n\nelsewhere"
             + "HTTP/1.1 200 OK\nContent-Length: 4\n\nfive"
             + "HTTP/1.1 200 OK\nContent-Length: 6\n\nstream");
Canned("w2", "HTTP/1.1 200 OK\nContent-Length: 5\nConnection: close\n\nagainHTTP/1.1 500 No\n\n");
Canned("w3", "HTTP/1.0 200 OK\nContent-Length: 3\n\nold");
Canned("w4", "HTTP/1.0 200 OK\nConnection: Keep-Alive\nContent-Length: 3\n\noldHTTP/1.1 200 OK\n\nto the end");
Canned("w5", "HTTP/1.1 200 OK\nContent-Length: 5\n\nother");
Canned("w6", "HTTP/1.1 200 OK\nContent-Length: 40\n\nnot read to its end by the one who askedHTTP/1.1 200 OK\nContent-Length: 2\n\nno");
Canned("w7", "HTTP/1.1 200 OK\nContent-Length: 4\n\nlast");
Canned("w8", "HTTP/1.1 200 OK\nContent-Length: 1\n\n8");
Canned("w9", "HTTP/1.1 200 OK\nContent-Length: 1\n\n9");
int made = 0;
HttpClient.cs_sent = new NetworkStream(File.Create("/tmp/sent").cs_handle(), true);
HttpClient.cs_wire = to => { made++; return new NetworkStream(File.OpenRead("/tmp/w" + made).cs_handle(), true); };

var client = new HttpClient { BaseAddress = new Uri("http://a.ex/") };
async Task Say(string page) { string s = await client.GetStringAsync(page); Console.WriteLine(s + " " + made); }
await Say("1");
await Say("2");
Console.WriteLine((await client.GetAsync("3")).StatusCode + " " + made);
await Say("4");                                             // (the redirect's body is read past, the connection kept)
using (var s = await client.GetStreamAsync("6"))
using (var r = new StreamReader(s))
    Console.WriteLine(r.ReadToEnd() + " " + made);
var again = await client.PostAsync("7", new StringContent("body"));     // that file has ended, as if the server had closed:
Console.WriteLine(await again.Content.ReadAsStringAsync() + " " + made);        // the request goes out once more
await Say("8");                                             // (Connection: close: a new one)
await Say("9");                                             // (HTTP/1.0: a new one)
await Say("10");                                            // (1.0, but kept)
await Say("http://b.ex/");                                  // (another server)
await client.GetAsync("11");                                // nobody reads it: into memory at the next request
var half = await client.GetStreamAsync("12");
half.ReadByte();
half.Close();                                               // closed before its end: the connection goes with it
await Say("13");
client.DefaultRequestHeaders.ConnectionClose = true;
Console.WriteLine(client.DefaultRequestHeaders.ConnectionClose + " " + new HttpRequestMessage().Headers.ConnectionClose.HasValue);
var file = File.OpenRead("/tmp/w9");                        // a body from a file, sent twice: from where it began
file.Position = 34;
again = await client.PostAsync("14", new StreamContent(file));
Console.WriteLine(await again.Content.ReadAsStringAsync() + " " + made);
client.Dispose();
string sent = File.ReadAllText("/tmp/sent").Replace("\r\n", "|");
Console.WriteLine(sent.Substring(sent.IndexOf("POST /7")).Substring(0, 230));
Console.WriteLine(sent.Substring(sent.IndexOf("POST /14")));
""", ['one 1', 'two 1', 'NoContent 1', 'five 1', 'stream 1', 'again 2', 'old 3', 'old 4', 'to the end 4', 'other 5',
      'last 7', 'True False', '8 8',
      'POST /7 HTTP/1.1|Host: a.ex|Content-Type: text/plain; charset=utf-8|Content-Length: 4||body'
      'POST /7 HTTP/1.1|Host: a.ex|Content-Type: text/plain; charset=utf-8|Content-Length: 4||body'
      'GET /8 HTTP/1.1|Host: a.ex||GET /9 HTTP/1.1|Host',
      2 * 'POST /14 HTTP/1.1|Host: a.ex|Connection: close|Content-Length: 5||||9'], 0),
    # HttpClient where there is no network: every way of asking, https, a token that called it off
    ('xhttpno', r"""// pages: 40
using System.Net;

// without a network every request ends the same way; https and other schemes are refused before that
var client = new HttpClient { Timeout = TimeSpan.FromSeconds(3) };
var body = new StringContent("x");
var where = new Uri("http://10.1.2.3:8080/x");
string there = "http://10.1.2.3/x";
int failed = 0;
void Fails(Action request)
{
    try { request(); }
    catch (HttpRequestException) { failed++; }
}

try { await client.GetStringAsync(there); }
catch (HttpRequestException e) { Console.WriteLine(e.Message + " / " + e.InnerException.GetType().Name); }
try { await client.GetAsync(where); }
catch (HttpRequestException e) { Console.WriteLine(e.Message); }
Fails(() => client.GetAsync(there).Wait());
Fails(() => client.GetAsync(there, HttpCompletionOption.ResponseHeadersRead).Wait());
Fails(() => client.GetAsync(there, new CancellationTokenSource(2000).Token).Wait());
Fails(() => client.GetStringAsync(where).Wait());
Fails(() => client.GetStringAsync(there, CancellationToken.None).Wait());
Fails(() => client.GetByteArrayAsync(there).Wait());
Fails(() => client.GetByteArrayAsync(where).Wait());
Fails(() => client.GetStreamAsync(there).Wait());
Fails(() => client.GetStreamAsync(where).Wait());
Fails(() => client.PostAsync(there, body).Wait());
Fails(() => client.PostAsync(where, body).Wait());
Fails(() => client.PostAsync(there, body, CancellationToken.None).Wait());
Fails(() => client.PutAsync(there, body).Wait());
Fails(() => client.PutAsync(where, body).Wait());
Fails(() => client.DeleteAsync(there).Wait());
Fails(() => client.DeleteAsync(where).Wait());
Fails(() => client.SendAsync(new HttpRequestMessage(HttpMethod.Head, where)).Wait());
Fails(() => client.SendAsync(new HttpRequestMessage(HttpMethod.Get, where), CancellationToken.None).Wait());
Fails(() => client.SendAsync(new HttpRequestMessage(HttpMethod.Get, where), HttpCompletionOption.ResponseHeadersRead).Wait());
Fails(() => client.Send(new HttpRequestMessage(HttpMethod.Get, where)));
Fails(() => client.Send(new HttpRequestMessage(HttpMethod.Get, where), CancellationToken.None));
var based = new HttpClient { BaseAddress = new Uri("http://10.1.2.3/base/") };
Fails(() => based.GetAsync("page").Wait());
try { client.BaseAddress = null; }
catch (InvalidOperationException) { Console.Write("(a client that has asked keeps its settings) "); }
Console.WriteLine(failed + " requests failed as they must");
var called = new CancellationTokenSource();
called.Cancel();
try { await client.GetAsync(there, called.Token); }
catch (OperationCanceledException e) { Console.WriteLine(e.GetType().Name + ": " + e.Message); }
try { await client.GetStringAsync("https://secure.example/"); }
catch (HttpRequestException e) { Console.WriteLine(e.Message); }
client.Dispose();
await new HttpClient().GetStringAsync("https://end.example/");
""", ['There is no network: no M4 Board (10.1.2.3) / SocketException',
      'There is no network: no M4 Board (10.1.2.3:8080)',
      '(a client that has asked keeps its settings) 22 requests failed as they must',
      'TaskCanceledException: The operation was canceled.',
      'https is not possible here: there is no TLS on this machine (https://secure.example/). An http:// address works.',
      'Unhandled exception. System.Net.Http.HttpRequestException: https is not possible here: there is no TLS on this machine (https://end.example/). An http:// address works.'], 1),
    # HttpClient's requests, whole, without a network: what it sends goes to a file (HttpClient.cs_sent) and its
    # answers come out of files (cs_wire): the lines of a request, redirections, bodies, headers of the request
    ('xwire', r"""// pages: 48
using System.Net;
using System.Net.Sockets;
using System.Text;

// whole requests without a network: what the client sends goes to a file, its answers come out of files
static void Canned(string name, string text) => File.WriteAllText("/tmp/" + name, text.Replace("\n", "\r\n"));
Canned("page", "HTTP/1.1 200 OK\nConnection: close\nContent-Type: text/plain\nContent-Length: 5\n\nhello");
Canned("moved", "HTTP/1.1 301 Moved\nConnection: close\nLocation: http://b.ex:81/hop\nContent-Length: 0\n\n");
Canned("hop", "HTTP/1.1 302 Found\nConnection: close\nLocation: page?x=1\nContent-Length: 0\n\n");
Canned("made", "HTTP/1.1 201 Created\nConnection: close\nContent-Length: 2\n\nok");
Canned("other", "HTTP/1.1 303 See Other\nConnection: close\nLocation: /page\nContent-Length: 0\n\n");
Canned("loop", "HTTP/1.1 302 Found\nConnection: close\nLocation: /loop\nContent-Length: 0\n\n");
HttpClient.cs_sent = new NetworkStream(File.Create("/tmp/sent").cs_handle(), true);
HttpClient.cs_wire = to => new NetworkStream(File.OpenRead("/tmp/" + (to.AbsolutePath == "/page" ? "page" : to.AbsolutePath == "/api" ? "made"
                                                               : to.AbsolutePath.Substring(1))).cs_handle(), true);

// what went out since the last look: the lines of the requests with a | between them, 76 characters a row
int seen = 0;
void Sent(string what)
{
    using var file = File.OpenRead("/tmp/sent");
    file.Seek(seen, SeekOrigin.Begin);
    var bytes = new byte[(int)file.Length - seen];
    file.ReadExactly(bytes, 0, bytes.Length);
    seen += bytes.Length;
    string now = what + ": " + Encoding.ASCII.GetString(bytes).Replace("\r\n", "|");
    for (int i = 0; i < now.Length; i += 76)
        Console.WriteLine(now.Substring(i, Math.Min(76, now.Length - i)));
}

var client = new HttpClient();
client.DefaultRequestHeaders.Add("User-Agent", "t/1");
Sent(await client.GetStringAsync("http://a.ex/page") + " get");
{
    var r = await client.GetAsync("http://a.ex:8080/moved");            // to another host, and on from there
    Sent($"{(int)r.StatusCode} {r.RequestMessage.RequestUri} {await r.Content.ReadAsStringAsync()} moved");
}
{
    var r = await client.PostAsync("http://a.ex/api", new StringContent("{\"n\":1}", Encoding.UTF8, "application/json"));
    Sent(r.StatusCode + " " + await r.Content.ReadAsStringAsync() + " post");
}
{
    File.WriteAllText("/tmp/up", "from a file");
    using (var file = File.OpenRead("/tmp/up"))
        await client.PutAsync("http://a.ex/api", new StreamContent(file));
    Sent("put");
}
{
    var ask = new HttpRequestMessage(HttpMethod.Head, "http://a.ex/page?q=a%20b");
    ask.Headers.Add("Accept", "text/plain");
    ask.Headers.Add("User-Agent", "mine");                              // instead of the client's
    ask.Headers.Host = "named.ex";
    var r = await client.SendAsync(ask);
    Sent(r.Content.Headers.ContentLength + " " + (await r.Content.ReadAsStringAsync()).Length + " head");
}
{
    var form = new FormUrlEncodedContent(new Dictionary<string, string> { ["a"] = "1 2", ["b"] = "x&y" });
    var r = await client.PostAsync("http://a.ex/other", form);         // 303: the answer is fetched with GET
    Sent(r.StatusCode + " " + r.RequestMessage.RequestUri.AbsolutePath + " form");
}
{
    var r = await client.GetAsync("http://a.ex/loop");                  // a server that sends one round in circles
    Console.WriteLine($"{r.StatusCode} after {(new FileInfo("/tmp/sent").Length - seen) / 51} requests");
}
""", ['hello get: GET /page HTTP/1.1|Host: a.ex|User-Agent: t/1||',
      '200 http://b.ex:81/page?x=1 hello moved: GET /moved HTTP/1.1|Host: a.ex:8080',
      '|User-Agent: t/1||GET /hop HTTP/1.1|Host: b.ex:81|User-Agent: t/1||GET /page',
      '?x=1 HTTP/1.1|Host: b.ex:81|User-Agent: t/1||',
      'Created ok post: POST /api HTTP/1.1|Host: a.ex|User-Agent: t/1|Content-Type:',
      ' application/json; charset=utf-8|Content-Length: 7||{"n":1}',
      'put: PUT /api HTTP/1.1|Host: a.ex|User-Agent: t/1|Content-Length: 11||from a',
      ' file',
      '5 0 head: HEAD /page?q=a%20b HTTP/1.1|Accept: text/plain|User-Agent: mine|Ho',
      'st: named.ex||',
      'OK /page form: POST /other HTTP/1.1|Host: a.ex|User-Agent: t/1|Content-Type:',
      ' application/x-www-form-urlencoded|Content-Length: 13||a=1+2&b=x%26yGET /pag',
      'e HTTP/1.1|Host: a.ex|User-Agent: t/1||',
      'Found after 11 requests'], 0),
    # JSON over HTTP (System.Net.Http.Json), its requests and answers in files as above
    ('xjson', r"""// pages: 60
using System.Net.Http.Json;
using System.Net.Sockets;
using System.Text;

static void Canned(string name, string body)
    => File.WriteAllText("/tmp/" + name, "HTTP/1.1 200 OK\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: " + body.Length + "\r\n\r\n" + body);
Canned("who", "{ \"id\": 7, \"Name\": \"Ada\", \"tags\": [\"a\", \"b\"] }");
Canned("all", "[{\"id\":1},{\"id\":2,\"name\":\"Bob\"}]");
HttpClient.cs_sent = new NetworkStream(File.Create("/tmp/sent").cs_handle(), true);
HttpClient.cs_wire = to => new NetworkStream(File.OpenRead("/tmp" + to.AbsolutePath).cs_handle(), true);
var client = new HttpClient();
var p = await client.GetFromJsonAsync<Person>("http://a.ex/who");
Console.WriteLine($"{p.Id} {p.Name} {p.Tags.Length}");
var all = await client.GetFromJsonAsync<List<Person>>("http://a.ex/all");
Console.WriteLine($"{all.Count} {all[1].Name} {all[0].Name == null}");
var r = await client.PostAsJsonAsync("http://a.ex/who", new Person { Id = 9, Name = "New", Tags = new[] { "x" } });
var back = await r.Content.ReadFromJsonAsync<Person>();
Console.WriteLine($"{(int)r.StatusCode} {back.Name}");
await client.PutAsJsonAsync("http://a.ex/who", all[1]);
string sent = File.ReadAllText("/tmp/sent").Replace("\r\n", "|");
sent = sent.Substring(sent.IndexOf("POST"));
for (int i = 0; i < sent.Length; i += 76)
    Console.WriteLine(sent.Substring(i, Math.Min(76, sent.Length - i)));

class Person
{
    public int Id { get; set; }
    public string Name { get; set; }
    public string[] Tags { get; set; }
}
""", ['7 Ada 2', '2 Bob True', '200 Ada',
      'POST /who HTTP/1.1|Host: a.ex|Content-Type: application/json; charset=utf-8|',
      'Content-Length: 34||{"id":9,"name":"New","tags":["x"]}PUT /who HTTP/1.1|Host',
      ': a.ex|Content-Type: application/json; charset=utf-8|Content-Length: 33||{"i',
      'd":2,"name":"Bob","tags":null}'], 0),
    # time limits and UDP where there is no network: what is kept, checked and refused
    ('xlimits', r"""// pages: 40
using System.Net;
using System.Net.Sockets;

// time limits, as far as they go without a network: the numbers are kept and checked
var c = new TcpClient();
c.ReceiveTimeout = 1500;
c.SendTimeout = 250;
Console.WriteLine($"{c.ReceiveTimeout} {c.SendTimeout} {c.Connected} {c.Available}");
c.ReceiveTimeout = 0;
c.SendTimeout = -1;
Console.WriteLine($"{c.ReceiveTimeout} {c.SendTimeout}");
try { c.ReceiveTimeout = -5; }
catch (ArgumentOutOfRangeException) { Console.Write("no such limit, "); }
try { c.SendTimeout = -5; }
catch (ArgumentOutOfRangeException) { Console.WriteLine("nor this"); }

// a stream over a descriptor that is a file: the limits of a NetworkStream, and what it cannot do
File.WriteAllText("/tmp/bytes", "0123456789");
var s = new NetworkStream(File.OpenRead("/tmp/bytes").cs_handle(), true);
Console.WriteLine($"{s.ReadTimeout} {s.WriteTimeout} {s.CanTimeout} {s.CanRead} {s.CanWrite} {s.CanSeek} {s.DataAvailable}");
s.ReadTimeout = 300;
s.WriteTimeout = 400;
Console.WriteLine($"{s.ReadTimeout} {s.WriteTimeout}");
foreach (int bad in new[] { 0, -2 })
{
    try { s.ReadTimeout = bad; }
    catch (ArgumentOutOfRangeException) { Console.Write("read " + bad + " refused, "); }
    try { s.WriteTimeout = bad; }
    catch (ArgumentOutOfRangeException) { Console.WriteLine("write " + bad + " refused"); }
}
var four = new byte[4];
int n = s.Read(four, 0, 2) + await s.ReadAsync(four, 2, 2, new CancellationTokenSource(1000).Token);
Console.WriteLine(n + " " + (char)four[0] + (char)four[3] + " " + s.ReadTimeout + " " + (char)s.ReadByte());
try { Console.WriteLine(s.Length); }
catch (NotSupportedException e) { Console.WriteLine(e.Message); }
try { s.Position = 0; }
catch (NotSupportedException) { Console.Write("no place to go to, "); }
try { s.Seek(1, SeekOrigin.Begin); }
catch (NotSupportedException) { Console.Write("nor to seek, "); }
var off = new CancellationTokenSource();
off.Cancel();
try { await s.ReadAsync(four, 0, 4, off.Token); }
catch (OperationCanceledException) { Console.WriteLine("read called off"); }
s.Close();
try { s.Read(four, 0, 1); }
catch (ObjectDisposedException) { Console.Write("closed, "); }
try { Console.WriteLine(s.DataAvailable); }
catch (ObjectDisposedException) { Console.WriteLine("closed too"); }

// a connection and a listener with a token: called off before they start, or refused by the system
try { await c.ConnectAsync("10.1.2.3", 80, off.Token); }
catch (OperationCanceledException) { Console.Write("connect called off, "); }
try { await c.ConnectAsync(IPAddress.Loopback, 80, off.Token); }
catch (OperationCanceledException) { Console.WriteLine("and by address"); }
try { await c.ConnectAsync("10.1.2.3", 80, new CancellationTokenSource(500).Token); }
catch (SocketException e) { Console.WriteLine(e.Message + ": " + e.SocketErrorCode + " " + (int)e.SocketErrorCode); }
try { await c.ConnectAsync(IPAddress.Loopback, 80); }
catch (SocketException e) { Console.Write(e.ErrorCode + " "); }
try { await c.ConnectAsync("10.1.2.3", 80); }
catch (SocketException e) { Console.WriteLine(e.ErrorCode); }
var l = new TcpListener(IPAddress.Any, 9000);
try { l.Pending(); }
catch (InvalidOperationException e) { Console.Write(e.Message.Substring(0, 14) + " "); }
try { await l.AcceptTcpClientAsync(off.Token); }
catch (OperationCanceledException) { Console.Write("accept called off, "); }
try { await l.AcceptTcpClientAsync(new CancellationTokenSource(500).Token); }
catch (InvalidOperationException) { Console.Write("not started, "); }
try { await l.AcceptTcpClientAsync(); }
catch (InvalidOperationException) { Console.WriteLine("nor this way"); }
l.Stop();
Console.WriteLine($"{(int)SocketError.TimedOut} {(int)SocketError.ConnectionRefused} {SocketError.HostNotFound} {new SocketException(42, "late").SocketErrorCode} "
                  + $"{new SocketException(41, "no").SocketErrorCode} {new SocketException(44, "udp").SocketErrorCode} {new SocketException(99, "?").SocketErrorCode}");

// datagrams: the system has none to give (with a board it says so; without one, that there is no network)
int refused = 0;
try { new UdpClient(); }
catch (SocketException e) { Console.WriteLine("UdpClient: " + e.Message + " (" + e.SocketErrorCode + ")"); refused++; }
try { new UdpClient(5000); }
catch (SocketException) { refused++; }
try { Datagrams(new UdpClient("192.168.1.1", 53)); }
catch (SocketException) { refused++; }
Console.WriteLine(refused);

// (never reached: no UdpClient can be made; here so that every method of it is compiled)
static void Datagrams(UdpClient u)
{
    var from = new IPEndPoint(IPAddress.Any, 0);
    u.Connect("host", 1);
    u.Connect(IPAddress.Loopback, 1);
    int sent = u.Send(new byte[1], 1) + u.Send(new byte[1], 1, "host", 1) + u.Send(new byte[1], 1, from) + u.Available;
    byte[] got = u.Receive(ref from);
    UdpReceiveResult result = u.ReceiveAsync().Result;
    sent += u.SendAsync(new byte[1], 1).Result + u.SendAsync(new byte[1], 1, "host", 1).Result + result.Buffer.Length + result.RemoteEndPoint.Port;
    u.Close();
    u.Dispose();
}
""", ['1500 250 False 0',
      '0 0',
      'no such limit, nor this',
      '-1 -1 True True True False False',
      '300 400',
      'read 0 refused, write 0 refused',
      'read -2 refused, write -2 refused',
      '4 03 300 4',
      'This stream does not support seek operations.',
      'no place to go to, nor to seek, read called off',
      'closed, closed too',
      'connect called off, and by address',
      'There is no network: no M4 Board: NetworkDown 10050',
      '19 19',
      'Not listening. accept called off, not started, nor this way',
      '10060 10061 HostNotFound TimedOut ConnectionRefused ProtocolNotSupported SocketError',
      'UdpClient: There is no network: no M4 Board (NetworkDown)',
      '3'], 0),
    # a program of three files: a class in two parts, a namespace, a global using in another file; the
    # second part of the class sees the usings of its own file (Helpers), not those of the first part's
    ("xfiles", """using Parts;
var sb = new StringBuilder("three files: ");
sb.Append(Counter.Next()).Append(' ').Append(Counter.Next()).Append(' ').Append(new Note("b").Text);
sb.Append(' ').Append(Counter.Double());
Console.WriteLine(sb);
//// file: xfiles2.cs
global using System.Text;
namespace Parts
{
    public static partial class Counter
    {
        public static int Next() => ++n;
    }
}
//// file: xfiles3.cs
using Helpers;
namespace Parts
{
    public static partial class Counter
    {
        static int n = Twice.Of(5);
        public static int Double() => Twice.Of(n);
    }

    public class Note
    {
        public string Text;
        public Note(string text) { Text = new StringBuilder(text).Append('!').ToString(); }
    }
}
namespace Helpers
{
    public static class Twice
    {
        public static int Of(int x) => 2 * x;
    }
}
""", ["three files: 11 12 b! 24"], 0),
]

# the keys pressed one at a time while a program of ENDINGS runs (Console.ReadKey)
PRESSES = {"xkeys": [ord("a"), cpctest.K_UP, cpctest.K_LEFT, ord("Z"), 13, ord("7"), ord("q"), ord("x")],
           "xscreen": [ord("a"), cpctest.K_UP, ord("Z"), (ord("c"), cpctest.MOD_CTRL), "typed"]}    # a key, one with CTRL, a line

# sources lcs must refuse: (source, the line, a part of what it says)
REFUSED = [
    ("int x = \"text\";\n", 1, "is a string, and an int is needed"),
    ("int x = 5;\nint x = 6;\n", 2, "x is declared already"),
    ("Console.WriteLine(y);\n", 1, "the name y does not exist here"),
    ("string s = \"a\";\ns.Frobnicate();\n", 2, "has no method Frobnicate"),
    ("decimal d = 1.5m + 2.5;\n", 1, "on a decimal and a double: C# wants a cast"),
    ("int big = 5000000000;\n", 1, "is a long, and an int is needed"),
    ("double d = 1.5;\nint n = d;\n", 2, "a cast would do it"),
    ("double e = 1e30;\nlong l = (long)1e30;\n", 2, "does not fit in a long"),
    ("byte b = 300;\n", 1, "is an int, and a byte is needed"),
    ("int i = 5;\nbyte b = i;\n", 2, "a cast would do it"),
    ("ulong u = 5;\nint i = -1;\nConsole.WriteLine(u + i);\n", 3, "has no type to give its result"),
    ("class A { }\nclass B { }\nclass P { static void Main() { A a = new A(); B b = (B)a; } }\n", 3, "can never be"),
    ("class A { public abstract void F(); }\n", 1, "must be abstract too"),
    ("abstract class A { }\nclass P { static void Main() { var a = new A(); } }\n", 2, "is abstract"),
    ("class A { public void F(int n) { } }\nclass P { static void Main() { new A().F(\"x\"); } }\n", 2, "does not take (string)"),
    ("class A { public override void G() { } }\n", 1, "overrides nothing"),
    ("try { } catch (string s) { }\n", 1, "catch takes a class of exceptions"),
    ("throw new object();\n", 1, "throw takes an exception"),
    ("interface I { void F(); }\nclass A : I { }\nclass P { static void Main() { } }\n", 2, "has no method F"),
    ("interface I { }\nclass P { static void Main() { var i = new I(); } }\n", 2, "is an interface"),
    ("var f = (int x) => x + 1;\n", 1, "a lambda needs to know what it is to be"),
    ("var p = new P();\nbool b = p == p;\nstruct P { public int X; }\n", 2, "needs an operator == of its own"),
    ("Point p = null;\nstruct Point { }\n", 1, "the value of p is a null, and a Point is needed"),
    ("Action a = () => { };\na += () => { };\n", 2, "+= on a delegate"),
    ("var t = (1, 2, 3, 4, 5, 6);\n", 1, "a tuple of 6 parts is not supported"),
    ("static IEnumerable<int> F() { yield return 1; }\nF();\n", 1, "yield is not supported"),
    ("int x = 1;\nswitch (x) { case 1: goto done; }\ndone: x = 2;\n", 2, "goto is not supported"),
    ("using System.Runtime.InteropServices;\nC.f(new List<int>());\n"
     "static class C { [DllImport(\"libc\")] public static extern short f(List<int> l); }\n", 3,
     "an extern method takes numbers of up to 32 bits"),
    ("int[,] grid = new int[2, 2];\n", 1, "several dimensions"),
    ("if (1) { }\n", 1, "must be a bool"),
    ("int x = 10 / 0;\n", 1, "division by the constant zero"),
    ("string s = null;\nint n = s;\n", 2, "is a string, and an int is needed"),
    ("Console.WriteLine(\"unfinished);\n", 1, "does not end on its line"),
    ("class P { static void Main() { } }\nclass Q { static void Main() { } }\n", 2, "more than one Main"),
    ("class A { }\n", 0, "no Main"),
    ("int? n = 5;\nint m = n;\n", 2, "the value of m is an int?, and an int is needed"),
    ("foreach (var x in 5) { }\n", 1, "foreach goes through"),
    ("int a = 1;\na.b = 2;\n", 2, "has no member b"),
    ("void F<T>(T x) { }\nF(1);\n", 1, "a generic function inside a method is not supported"),
    ("byte b = (byte)300;\n", 1, "does not fit in a byte"),
    # namespaces, using lines and libraries
    ("using Nowhere.Else;\n", 1, "there is no namespace Nowhere.Else"),
    ("var w = Stopwatch.StartNew();\n", 1, "is in the namespace System.Diagnostics: write \"using System.Diagnostics;\""),
    ("var sb = new StringBuilder();\n", 1, "is in the namespace System.Text"),
    ("using Shapes;\nConsole.WriteLine(Length.Unit);\n", 2, "Length is in the namespace Units"),
    ("using Shapes;\nvar c = new Circle(1);\nclass Circle { public Circle(int r) { } }\n", 3,
     "Circle is declared twice: here and in the library Shapes.cs"),
    ("using Shapes.Nothing;\n", 1, "has no namespace Shapes.Nothing"),
    ("using static System.Nothing;\nConsole.WriteLine(Zero);\n", 1, "there is no type System.Nothing"),
    ("using X = System.Text.StringBuilder;\nusing X = System.Int32;\n", 2, "X is given a meaning twice"),
    ("Console.WriteLine(Sytem.Math.Max(1, 2));\n", 1, "the name Sytem does not exist here"),
    ("var x = System.IO;\n", 1, "is a namespace"),
    ("var p = new Shapes.Circle(1);\n", 1, "there is no namespace Shapes here: a library comes in with a using line"),
    ("class A { }\nusing System.Text;\n", 2, "belongs at the top of the file"),
    ("using static System.Math;\nConsole.WriteLine(Sqt(4.0));\n", 2, "there is no method Sqt here"),
]


def check(what, ok):
    global bad
    print("%s %s" % ("ok:  " if ok else "FAIL:", what))
    if not ok:
        bad += 1
    return ok


def dotnet():
    for exe in (shutil.which("dotnet"), os.path.expanduser("~/.dotnet/dotnet")):
        if exe and os.path.exists(exe):
            return exe
    return None


def typed(text):
    return re.findall(r"^// input: ?(.*)$", text, re.M)


def pages(text):
    m = re.search(r"^// pages: (\d+)", text, re.M)
    return ["--pages", m.group(1)] if m else []


def libraries(text):
    """The library files a test names for .NET ("// libraries: A.cs B.cs"; lcs finds them by their using
    lines): their paths."""
    m = re.search(r"^// libraries: ?(.*)$", text, re.M)
    return [os.path.join(LIBDIR, f) for f in m.group(1).split()] if m else []


# Programs that are projects (a .csproj and the files under it): (name, the project file, the directories
# .NET needs beside each other, the program's arguments, (how the one line begins that each side writes
# in its own words, what LinCPC's says))
PROJECTS = [("stock", "sdk/examples/stock/Stock.csproj", ["sdk/examples/stock", "sdk/examples/money"],
             "one sell:tape:5 sell:disc:99 add:mouse:2:19.90 sell:x:y", ("counted ", "counted on LinCPC, a machine of 576K"))]
ARGS_OF = {p[0]: p[3] for p in PROJECTS}

# A project that only lcs is given, for what a project file can say beyond the plain case: files that
# are listed and left out, symbols for #if, properties and conditions, an imported file, using lines
# of every kind for all files, no implicit usings, a second project in it that is a library.
# (name, {file: text}, what lcs is told, the lines the program writes)
XPROJ = ("xproj", {
    "app/App.csproj": """<Project Sdk="Microsoft.NET.Sdk">
  <Import Project="..\\shared\\common.props" />
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <AssemblyName>xproj</AssemblyName>
    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>
    <Flavour Condition="'$(Flavour)' == ''">plain</Flavour>
    <DefineConstants>$(DefineConstants);SHINY</DefineConstants>
    <Where>src</Where>
  </PropertyGroup>
  <PropertyGroup Condition="'$(Configuration)' == 'Debug' or ( '$(Flavour)' == 'mint' and !Exists('nothing.here') )">
    <DefineConstants>$(DefineConstants);MINTY</DefineConstants>
  </PropertyGroup>
  <ItemGroup>
    <Compile Include="$(Where)\\**\\*.cs;extra\\One.cs" Exclude="$(Where)\\skip\\**" />
    <Compile Remove="src\\Old*.cs" />
    <Compile Include="flavours\\$(Flavour).cs" Condition="Exists('flavours\\$(Flavour).cs')" />
    <Using Include="System" />
    <Using Include="System.Math" Static="true" />
    <Using Include="App.Text.Shout" Alias="Loud" />
    <ProjectReference Include="..\\lib\\Lib.csproj" />
    <None Include="notes.txt" />
  </ItemGroup>
</Project>
""",
    "shared/common.props": """<Project>
  <PropertyGroup>
    <LinCPCPages>20</LinCPCPages>
    <DefineConstants>FROM_PROPS</DefineConstants>
  </PropertyGroup>
  <ItemGroup>
    <Using Include="System.Collections.Generic" />
  </ItemGroup>
</Project>
""",
    "app/src/Main.cs": """using Lib;
var words = new List<string> { "a", "project" };
Console.WriteLine(Loud.Of(string.Join(" ", words)) + " " + Max(3, Abs(-7)) + " " + One.Value + " " + Flavour.Name);
#if SHINY && FROM_PROPS && LINCPC && !MINTY
Console.WriteLine("shiny, from the props, on LinCPC, not minty");
#elif MINTY
Console.WriteLine("minty");
#endif
#if GIVEN
Console.WriteLine("a symbol from the command line");
#endif
Console.WriteLine(Counter.Next() + Counter.Next() + " " + Environment.GetCommandLineArgs().Length);
""",
    "app/src/Text/Shout.cs": "namespace App.Text;\npublic static class Shout { public static string Of(string s) => s.ToUpper() + \"!\"; }\n",
    "app/src/skip/Broken.cs": "this file is left out by Exclude: it is not C#\n",
    "app/src/OldCode.cs": "this file is left out by Remove: it is not C#\n",
    "app/extra/One.cs": "public static class One { public const int Value = 1; }\n",
    "app/extra/Two.cs": "this file was never included: it is not C#\n",
    "app/flavours/plain.cs": "public static class Flavour { public const string Name = \"plain\"; }\n",
    "app/flavours/mint.cs": "public static class Flavour { public const string Name = \"mint\"; }\n",
    "app/notes.txt": "not a source\n",
    "lib/Lib.csproj": """<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <ImplicitUsings>enable</ImplicitUsings>
    <DefineConstants>IN_LIB</DefineConstants>
  </PropertyGroup>
  <ItemGroup>
    <Using Remove="System.IO" />
  </ItemGroup>
</Project>
""",
    "lib/Counter.cs": """global using Numbers = System.Collections.Generic.List<int>;
namespace Lib;
public static class Counter
{
    static readonly Numbers given = new Numbers();
#if IN_LIB && !SHINY
    public static int Next() { given.Add(given.Count + 1); return given.Sum(); }
#else
    public static int Next() => -1;
#endif
}
""",
    "lib/obj/Generated.cs": "what a build leaves in obj is not a source: it is not C#\n",
    "lib/.hidden/Junk.cs": "nor is what lies in a directory with a dot: it is not C#\n",
}, ["app"], ["A PROJECT! 7 1 plain", "shiny, from the props, on LinCPC, not minty", "4 3"])

# The same project with a property and a symbol from the command line: another file, other symbols
XPROJ2 = ("xproj2", ["app/App.csproj", "-p", "Flavour=mint", "-D", "GIVEN", "-o"],
          ["A PROJECT! 7 1 mint", "minty", "a symbol from the command line", "4 3"])

# Project files that lcs must refuse: ({file: text}, what lcs is told, where it says it, a part of what it says)
P = "<Project Sdk=\"Microsoft.NET.Sdk\">%s</Project>\n"
EXE = "<PropertyGroup><OutputType>Exe</OutputType><ImplicitUsings>enable</ImplicitUsings></PropertyGroup>"
HELLO = "Console.WriteLine(1);\n"
PROJECTS_REFUSED = [
    ({"A.csproj": P % (EXE + "<ItemGroup><PackageReference Include=\"Newtonsoft.Json\" Version=\"13.0.3\" /></ItemGroup>"),
      "a.cs": HELLO}, ["A.csproj"], "A.csproj: error: ", "a NuGet package cannot be used here"),
    ({"A.csproj": P % (EXE + "<ItemGroup><Reference Include=\"Some.Assembly\" /></ItemGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "an assembly cannot be used here"),
    ({"A.csproj": P % "<PropertyGroup><ImplicitUsings>enable</ImplicitUsings></PropertyGroup>", "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "this project is a library"),
    ({"A.csproj": P % (EXE + "<ItemGroup><ProjectReference Include=\"..\\\\b\\\\B.csproj\" /></ItemGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "there is no such project file"),
    ({"a/A.csproj": P % (EXE + "<ItemGroup><ProjectReference Include=\"../b/B.csproj\" /></ItemGroup>"), "a/a.cs": HELLO,
      "b/B.csproj": P % "<ItemGroup><ProjectReference Include=\"../a/A.csproj\" /></ItemGroup>", "b/b.cs": "class B { }\n"},
     ["a/A.csproj"], "A.csproj: error: ", "refer to each other in a circle"),
    ({"A.csproj": P % (EXE + "<PropertyGroup Condition=\"$(Count) &gt; 3\"><X>1</X></PropertyGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "lcs understands 'a' == 'b'"),
    ({"A.csproj": P % (EXE + "<PropertyGroup><X>$([System.DateTime]::Now)</X></PropertyGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "not MSBuild's functions"),
    ({"A.csproj": P % EXE, "B.csproj": P % EXE, "a.cs": HELLO}, ["."], "projno: error: ", "there are 2 project files here"),
    ({"a.cs": HELLO, "sub/x.txt": ""}, ["sub"], "sub: error: ", "there is no project file"),
    ({"A.csproj": P % "<PropertyGroup><OutputType>Exe</OutputType></PropertyGroup>", "a.cs": HELLO},
     ["A.csproj"], "a.cs(1): error: ", "Console is in the namespace System: write \"using System;\""),
    ({"A.csproj": P % (EXE + "<ItemGroup><Using Remove=\"System.IO\" /></ItemGroup>"),
      "a.cs": "Console.WriteLine(File.Exists(\"x\"));\n"}, ["A.csproj"], "a.cs(1): error: ", "File is in the namespace System.IO"),
    ({"a/A.csproj": P % (EXE + "<ItemGroup><ProjectReference Include=\"../b/B.csproj\" /></ItemGroup>"), "a/a.cs": HELLO,
      "b/B.csproj": P % "", "b/b.cs": "System.Console.WriteLine(2);\n"},
     ["a/A.csproj"], "../b/b.cs(1): error: ", "a project that another one refers to is a library"),
    ({"A.csproj": "<Project Sdk=\"Microsoft.NET.Sdk\"><PropertyGroup></Project>\n", "a.cs": HELLO},
     ["A.csproj"], "A.csproj(1): error: ", "not well-formed XML"),
    ({"A.csproj": "<Solution />\n", "a.cs": HELLO}, ["A.csproj"], "A.csproj: error: ", "this is not a project file"),
    ({"A.csproj": P % EXE, "a.cs": HELLO, "b.cs": "class B { }\n"}, ["A.csproj", "b.cs"], "lcs: ", "a project file stands alone"),
    ({"A.csproj": P % EXE, "notes.txt": ""}, ["A.csproj"], "A.csproj: error: ", "the project has no .cs files"),
    ({"A.csproj": P % (EXE + "<ItemGroup><Compile Include=\"Missing.cs\" /></ItemGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "there is no such file"),
    ({"A.csproj": P % (EXE + "<ItemGroup><Using Include=\"No.Such.Space\" /></ItemGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj(1): error: ", "there is no namespace No.Such.Space"),
    ({"A.csproj": P % (EXE + "<PropertyGroup><LinCPCPages>400</LinCPCPages></PropertyGroup>"), "a.cs": HELLO},
     ["A.csproj"], "A.csproj: error: ", "a number from 1 to 96 is meant"),
    ({"A.csproj": P % EXE, "Program.cs": HELLO, "Model/Item.cs": "namespace M;\nclass Item\n{\n    int n = \"text\";\n}\n"},
     ["A.csproj"], "Model/Item.cs(4): error: ", "is a string, and an int is needed"),
    ({"A.csproj": P % EXE, "one.cs": HELLO, "two.cs": "Console.WriteLine(2);\n"},
     ["A.csproj"], "two.cs(1): error: ", "statements outside a class in two files"),
    ({"A.csproj": P % EXE, "a.cs": "#if LINCPC\nint x = 1;\n"}, ["A.csproj"], "a.cs(1): error: ", "this #if has no #endif"),
    ({"A.csproj": P % EXE, "a.cs": "int x = 1;\n#else\n"}, ["A.csproj"], "a.cs(2): error: ", "#else without an #if"),
    ({"A.csproj": P % EXE, "a.cs": "#if 3 > 2\nint x = 1;\n#endif\n"}, ["A.csproj"], "a.cs(1): error: ", "is not understood here"),
]

PROJECT = """<Project Sdk="Microsoft.NET.Sdk">
  <PropertyGroup>
    <OutputType>Exe</OutputType>
    <TargetFramework>net10.0</TargetFramework>
    <ImplicitUsings>enable</ImplicitUsings>
    <Nullable>enable</Nullable>
  </PropertyGroup>
</Project>
"""


def expected(exe, src):
    """What .NET writes for the program (remembered until the source changes). A program of one file
    is run as that file; one with libraries as a project of all its files, with the same settings."""
    text = open(src).read()
    name = os.path.splitext(os.path.basename(src))[0]
    cache = os.path.join(BUILD, name + ".dotnet")
    libs = libraries(text)
    stamp = hashlib.sha1((text + ARGS + "".join(open(f).read() for f in libs)).encode()).hexdigest()
    if os.path.exists(cache):
        lines = open(cache).read().split("\n")
        if lines[0] == stamp:
            return lines[1:]
    work = os.path.join(BUILD, "dotnet", name)
    if libs and os.path.isdir(work):
        shutil.rmtree(work)
    os.makedirs(work, exist_ok=True)
    shutil.copy(src, os.path.join(work, name + ".cs"))
    cmd = [exe, "run", name + ".cs", "--"]
    if libs:
        for f in libs:
            shutil.copy(f, work)
        open(os.path.join(work, name + ".csproj"), "w").write(PROJECT)
        cmd = [exe, "run", "--"]
    env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1")
    r = subprocess.run(cmd + ARGS.split(), cwd=work, env=env, text=True,
                       input="".join(l + "\n" for l in typed(text)), stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                       timeout=600)
    if r.returncode or "warning CS" in r.stdout:
        sys.exit("FAIL: dotnet does not take tests/cs/%s.cs as it is:\n%s%s" % (name, r.stdout, r.stderr))
    lines = r.stdout.rstrip("\n").split("\n")
    open(cache, "w").write("\n".join([stamp] + lines))
    return lines


def expected_project(exe, name, proj, dirs, args):
    """What .NET writes for a project (remembered until one of its files changes): the directories are
    copied side by side, as they lie, and the project is run there."""
    texts = []
    for d in dirs:
        for base, _, names in sorted(os.walk(os.path.join(ROOT, d))):
            texts += [open(os.path.join(base, n), errors="replace").read() for n in sorted(names)]
    stamp = hashlib.sha1(("\0".join(texts) + args).encode()).hexdigest()
    cache = os.path.join(BUILD, name + ".dotnet")
    if os.path.exists(cache):
        lines = open(cache).read().split("\n")
        if lines[0] == stamp:
            return lines[1:]
    work = os.path.join(BUILD, "dotnet", name)
    if os.path.isdir(work):
        shutil.rmtree(work)
    for d in dirs:
        shutil.copytree(os.path.join(ROOT, d), os.path.join(work, os.path.basename(d)))
    where = os.path.join(work, os.path.basename(os.path.dirname(proj)), os.path.basename(proj))
    env = dict(os.environ, DOTNET_CLI_TELEMETRY_OPTOUT="1", DOTNET_NOLOGO="1")
    r = subprocess.run([exe, "run", "--project", where, "--"] + args.split(), cwd=work, env=env, text=True,
                       stdin=subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=600)
    if r.returncode or "warning CS" in r.stdout:
        sys.exit("FAIL: dotnet does not take the project %s as it is:\n%s%s" % (proj, r.stdout, r.stderr))
    lines = r.stdout.rstrip("\n").split("\n")
    open(cache, "w").write("\n".join([stamp] + lines))
    return lines


def lay_out(where, files):
    """A directory with these files in it (and nothing else)."""
    if os.path.isdir(where):
        shutil.rmtree(where)
    for name, text in files.items():
        path = os.path.join(where, name)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").write(text)


def compile_one(src, out, text, more=()):
    r = subprocess.run(LCS + [src, "-o", out] + pages(text) + list(more), stdout=subprocess.PIPE,
                       stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        print("FAIL: lcs does not compile %s\n%s" % (os.path.basename(src), r.stdout))
        return None
    return r.stdout.strip().split("/")[-1]


def pager():
    src = os.path.join(BUILD, "pg.cpp")
    open(src, "w").write(PG)
    r = subprocess.run(LCC + [src, "-o", os.path.join(BUILD, "PG")], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    if r.returncode:
        sys.exit("FAIL: the test's own pg.cpp does not compile:\n" + r.stdout)
    return os.path.join(BUILD, "PG")


def discs(files):
    """Copies of the boot disc with the programs on them, as many as it takes: [(disc, [names])]"""
    out, n = [], 0
    todo = list(files)
    pg = pager()
    while todo:
        n += 1
        dsk = os.path.join(BUILD, "cs%d.dsk" % n)
        shutil.copy(os.path.join(ROOT, "dist", "lincpc.dsk"), dsk)
        cpctest.disc_remove(dsk, "FM", "NEOFETCH", "SERVICE", "HELLO", "CPK", "MORE")   # (a test is "more")
        subprocess.run(["iDSK", dsk, "-i", pg, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        names = []
        while todo:
            size = sum((os.path.getsize(f) + 1023) // 1024 * 1024 for f in todo[0])     # a disc keeps blocks of 1K
            if cpctest.disc_free(dsk)[0] < size:
                break
            for f in todo[0]:
                subprocess.run(["iDSK", dsk, "-i", f, "-t", "2"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
                               check=True)
            names.append(os.path.basename(todo.pop(0)[0]).lower())
        if not names:
            sys.exit("FAIL: %s does not fit on a disc" % todo[0][0])
        out.append((dsk, names))
    return out


def run(dsk, names, keys, filed=()):
    """Run the programs of a disc inside LinCPC: {name: (the lines it wrote, exit status, seconds)}
    filed: the ones whose output goes to a file, which is then read a page at a time."""
    s = cctest.login(dsk)
    out = {}
    if any(n in filed for n in names):
        s.line("cp /media/fd0/pg /usr/bin/pg; chmod 755 /usr/bin/pg")
        s.frames(300)
    for n in names:
        s.line("cp /media/fd0/%s /usr/bin/%s; chmod 755 /usr/bin/%s" % (n, n, n))
        s.frames(300)
        if os.path.exists(os.path.join(BUILD, n.upper() + ".1")):
            s.line("cp /media/fd0/%s.1 /usr/bin/%s.1; chmod 755 /usr/bin/%s.1" % (n, n, n))
            s.frames(300)
        s.line("clear; %s %s%s; echo rc=$?" % (n, ARGS_OF.get(n, ARGS), " > /tmp/o" if n in filed else ""))
        for text in keys.get(n, []):
            s.settle()
            s.line(text)
        for code in PRESSES.get(n, []):
            s.settle()
            if isinstance(code, str):
                s.line(code)
            elif isinstance(code, tuple):
                s.press(*code)
            else:
                s.press(code)
        t = 0
        while not any(l.startswith("rc=") for l in s.screen()) and t < 15000:
            s.frames(10)
            t += 10
        s.frames(10)
        rows = [l.rstrip() for l in s.screen()]
        at = next((i for i, l in enumerate(rows) if l.startswith("rc=")), None)
        rc = None if at is None else int(rows[at][3:] or -1)
        lines = rows[1:] if at is None else rows[1:at]
        if n in filed and at is not None:
            lines, said = [], rows[1 + len(keys.get(n, [])):at]    # (what it wrote beside its output: errors)
            while len(lines) < 2000:
                s.line("clear; pg /tmp/o %d" % len(lines))
                w = 0
                while not any(l.startswith("=") for l in s.screen()) and w < 3000:
                    s.frames(10)
                    w += 10
                s.frames(10)
                page = [l.rstrip("\n") for l in s.screen()]
                for l in page:
                    if l.startswith(">"):
                        lines.append(l[1:79])
                    elif l.startswith("+") and lines:   # (the piece before filled its row: blanks at its end count)
                        lines[-1] += " " * (-len(lines[-1]) % 78) + l[1:79]
                lines = [l.rstrip() for l in lines[:-1]] + lines[-1:]
                if not any(l.startswith("=more") for l in page):
                    break
            lines = [l.rstrip() for l in lines] + said
            s.line("rm /tmp/o")
            s.frames(60)
        out[n] = (lines, rc, t / 50.0)
        s.line("rm /usr/bin/%s /usr/bin/%s.1" % (n, n))
        s.frames(80)
    return out


def drop_trace(rows):
    """The rows of the screen without the line "   at 0:01A3 ..." that a program writes after an exception
    nobody caught (tests/where.py looks at what it says), and whether there was one. A line longer than the
    screen goes on in the next row."""
    out, traced, more = [], False, False
    for r in rows:
        if more and re.match(r"^[0-9a-fA-F:]+( [0-9a-fA-F]:[0-9a-fA-F]{4})*$", r):
            more = len(r) >= 80
            continue
        more = False
        if re.match(r"^   at [0-9a-fA-F]:[0-9a-fA-F]{4}( [0-9a-fA-F]:[0-9a-fA-F]{4})*", r):
            traced, more = True, len(r) >= 80
            continue
        out.append(r)
    return out, traced


def main():
    os.makedirs(BUILD, exist_ok=True)
    only = sys.argv[1:]
    exe = dotnet()
    want, keys, files, status, filed = {}, {}, [], {}, set()
    for src in sorted(glob.glob(os.path.join(ROOT, "tests", "cs", "*.cs"))):
        name = os.path.splitext(os.path.basename(src))[0]
        if only and name not in only:
            continue
        text = open(src).read()
        out = os.path.join(BUILD, name.upper())
        for old in (out, out + ".1"):
            if os.path.exists(old):
                os.remove(old)
        said = compile_one(src, out, text)
        if said is None:
            global bad
            bad += 1
            continue
        print("built %s" % said)
        keys[name] = typed(text)
        long = "// long output" in text or not exe
        if exe:
            lines = expected(exe, src)
            long = long or len(lines) + len(keys[name]) > 21 or any(len(l) > 78 for l in lines)
            if any(len(l) > (230 if long else 78) for l in lines):
                sys.exit("FAIL: tests/cs/%s.cs writes a line that is too long for this test: make it shorter" % name)
            # (on the screen what is typed is seen too, in front; in a file it is not)
            want[name] = ([] if long else keys[name]) + [l.rstrip() for l in lines]
        if long:
            filed.add(name)
        status[name] = 0
        files.append([out] + ([out + ".1"] if os.path.exists(out + ".1") else []))
        if name in STRESS:              # the same program, collecting before every allocation
            twin = name[:6] + "gc"
            out = os.path.join(BUILD, twin.upper())
            if compile_one(src, out, text, ["--gc-stress"]) is None:
                bad += 1
                continue
            if name in want:
                want[twin] = want[name]
            if long:
                filed.add(twin)
            keys[twin], status[twin] = keys[name], 0
            files.append([out] + ([out + ".1"] if os.path.exists(out + ".1") else []))
    own = {}                            # a line each side writes in its own words: (how it begins, LinCPC's)
    for name, proj, dirs, args, mine in PROJECTS:
        if only and name not in only:
            continue
        out = os.path.join(BUILD, name.upper())
        said = compile_one(os.path.join(ROOT, proj), out, "")
        if said is None:
            bad += 1
            continue
        print("built %s (the project %s)" % (said, os.path.basename(proj)))
        if exe:
            want[name] = [l.rstrip() for l in expected_project(exe, name, os.path.join(ROOT, proj), dirs, args)
                          if not l.startswith(mine[0])]
        keys[name], status[name], own[name] = [], 0, mine
        files.append([out] + ([out + ".1"] if os.path.exists(out + ".1") else []))
    if not exe:
        print("no dotnet on this PC: the programs are compiled and run, and what they write is not compared")
    for name, laid, told, lines in ([XPROJ] if not only or XPROJ[0] in only or XPROJ2[0] in only else []):
        work = os.path.join(BUILD, "proj")
        lay_out(work, laid)
        for n, tell, wanted in ((name, told + ["-o"], lines), XPROJ2):
            if only and n not in only:
                continue
            out = os.path.join(BUILD, n.upper())
            r = subprocess.run(LCS + tell + [out], cwd=work, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            if r.returncode or "20 pages of memory" not in r.stdout:
                print("FAIL: lcs does not compile the project %s as it should\n%s" % (n, r.stdout))
                bad += 1
                continue
            want[n], status[n], keys[n] = wanted, 0, []
            files.append([out])
    for name, source, lines, rc in ENDINGS:
        if only and name not in only:
            continue
        src = os.path.join(BUILD, name + ".cs")
        texts = re.split(r"(?m)^//// file: (\S+)\n", source)    # (a program of several files: the first, then
        open(src, "w").write(texts[0])                          # name and text of each of the others)
        others = []
        for other, text in zip(texts[1::2], texts[2::2]):
            others.append(os.path.join(BUILD, other))
            open(others[-1], "w").write(text)
        out = os.path.join(BUILD, name.upper())
        if os.path.exists(out + ".1"):          # (of a build that was over 64K)
            os.remove(out + ".1")
        if compile_one(src, out, source, others) is None:
            bad += 1
            continue
        want[name], status[name], keys[name] = [l[i:i + 80] for l in lines for i in range(0, len(l), 80)], rc, []
        files.append([out] + ([out + ".1"] if os.path.exists(out + ".1") else []))
    for dsk, names in discs(files):
        got = run(dsk, names, keys, filed)
        for n in names:
            lines, rc, secs = got[n]
            lines, traced = drop_trace(lines)
            if any(l.startswith("Unhandled exception.") for l in lines) and not traced:
                rc = "no \"   at\" line after the exception"
            if n in own:                # (the line that is LinCPC's own must be the one expected; the rest is compared)
                rc = rc if own[n][1] in lines else "the line %r is missing" % own[n][1]
                lines = [l for l in lines if not l.startswith(own[n][0])]
            ok = rc == status[n] and (n not in want or lines == want[n])
            check("%s%s (%d lines, %.1f s on the CPC)" % (n, "" if n in want else ", not compared", len(lines), secs), ok)
            if not ok:
                print("      ended with %s, expected %s" % (rc, status[n]))
                for a, b in zip(want.get(n, lines) + [None] * 30, lines + [None] * 30):
                    if a != b:
                        print("      expected: %r\n      LinCPC:   %r" % (a, b))
                        break
                for l in lines:
                    print("      | " + l)
    if not only:
        wrong = []
        for k, (source, line, part) in enumerate(REFUSED):
            src = os.path.join(BUILD, "refused.cs")
            open(src, "w").write(source)
            r = subprocess.run(LCS + [src, "-o", os.path.join(BUILD, "REFUSED")], stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True)
            where = "refused.cs(%d): error: " % line if line else "refused.cs: error: "
            if r.returncode != 1 or not r.stdout.startswith(where) or part not in r.stdout:
                wrong.append("      %r\n      expected %s...%s...\n      lcs said: %s" % (source, where, part, r.stdout.strip()))
        check("lcs refuses %d wrong or unsupported sources, with the line and the reason" % len(REFUSED), not wrong)
        for w in wrong:
            print(w)
        wrong = []
        for laid, told, where, part in PROJECTS_REFUSED:
            work = os.path.join(BUILD, "projno")
            lay_out(work, laid)
            r = subprocess.run(LCS + told + ["-o", os.path.join(BUILD, "REFUSED")], cwd=work, stdout=subprocess.PIPE,
                               stderr=subprocess.STDOUT, text=True)
            if r.returncode != 1 or not r.stdout.startswith(where) or part not in r.stdout:
                wrong.append("      %r, lcs %s\n      expected %s...%s...\n      lcs said: %s"
                             % (sorted(laid), " ".join(told), where, part, r.stdout.strip()))
        check("lcs refuses %d projects that cannot be, and mistakes in their files, with the file and the reason"
              % len(PROJECTS_REFUSED), not wrong)
        for w in wrong:
            print(w)
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
