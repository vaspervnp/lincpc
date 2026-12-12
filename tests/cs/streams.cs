// long output
// pages: 48
#nullable disable
using System;
using System.Collections.Generic;
using System.IO;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

// ---- a file as a stream: written, read from any place, written over
string dir = "/tmp/cstream";
if (Directory.Exists(dir))
{
    foreach (var old in Directory.GetFiles(dir))
        File.Delete(old);
    Directory.Delete(dir);
}
Directory.CreateDirectory(dir);
string path = dir + "/data.bin";

using (var fs = new FileStream(path, FileMode.Create))
{
    Console.WriteLine($"{fs.CanRead} {fs.CanWrite} {fs.CanSeek} {fs.Length} {fs.Position} {fs.Name}");
    var squares = new byte[100];
    for (int i = 0; i < 100; i++)
        squares[i] = (byte)(i * i);
    fs.Write(squares, 0, 100);
    fs.Write(squares, 10, 5);
    fs.WriteByte(255);
    Console.WriteLine($"{fs.Length} {fs.Position}");
    fs.Position = 3;
    Console.WriteLine($"{fs.ReadByte()} {fs.ReadByte()} {fs.Position}");
    Console.WriteLine(fs.Seek(-2, SeekOrigin.End) + " " + fs.ReadByte() + " " + fs.ReadByte() + " " + fs.ReadByte());
    Console.WriteLine(fs.Seek(10, SeekOrigin.Begin) + " " + fs.Seek(5, SeekOrigin.Current) + " " + fs.ReadByte());
    fs.Seek(50, SeekOrigin.Begin);
    fs.Write(new byte[] { 1, 2, 3 });               // over what was there
    fs.Seek(48, SeekOrigin.Begin);
    var six = new byte[6];
    Console.WriteLine(fs.Read(six, 0, 6) + ": " + string.Join(",", six) + " at " + fs.Position);
    fs.Flush();
}
Console.WriteLine(new FileInfo(path).Length);

using (FileStream fs = File.OpenRead(path))
{
    Console.WriteLine($"{fs.CanRead} {fs.CanWrite} {fs.Length}");
    var buf = new byte[40];
    int total = 0, n, reads = 0;
    long sum = 0;
    while ((n = fs.Read(buf, 0, buf.Length)) > 0)
    {
        for (int i = 0; i < n; i++)
            sum += buf[i];
        total += n;
        reads++;
    }
    Console.WriteLine($"{total} bytes in {reads} reads, sum {sum}, then {fs.Read(buf, 0, 40)} and {fs.ReadByte()}");
    fs.Position = 100;
    Console.WriteLine(fs.Read(buf, 30, 10) + " " + buf[30] + " " + buf[35] + " " + buf[36]);
    try { fs.WriteByte(1); }
    catch (NotSupportedException e) { Console.WriteLine("write: " + e.Message); }
    try { Console.WriteLine(fs.Read(buf, 35, 10)); }
    catch (ArgumentException e) { Console.WriteLine("read: " + e.GetType().Name); }
}

// beyond the end: zeros in between
using (var fs = new FileStream(path, FileMode.Open, FileAccess.ReadWrite))
{
    fs.Seek(4, SeekOrigin.End);
    Console.WriteLine($"{fs.Position} {fs.Length} {fs.ReadByte()}");
    fs.WriteByte(7);
    Console.WriteLine($"{fs.Position} {fs.Length}");
    fs.Position = 104;
    var tail = new byte[10];
    Console.WriteLine(fs.Read(tail) + ": " + string.Join(",", tail));
}

// the modes
using (var fs = new FileStream(path, FileMode.Append))
{
    Console.WriteLine($"append: {fs.CanRead} {fs.CanWrite} {fs.Position} {fs.Length}");
    fs.Write(Encoding.ASCII.GetBytes("end"), 0, 3);
    try { fs.Seek(0, SeekOrigin.Begin); }
    catch (IOException) { Console.WriteLine("append: no way back"); }
}
using (var fs = File.OpenWrite(path))
{
    fs.WriteByte(42);
    Console.WriteLine($"openwrite: {fs.CanRead} {fs.Length} {fs.Position}");
}
using (var fs = File.Open(path, FileMode.Truncate))
    Console.WriteLine("truncate: " + fs.Length);
using (var fs = File.Open(path, FileMode.OpenOrCreate, FileAccess.Read))
    Console.WriteLine("read only: " + fs.CanWrite + " " + fs.ReadByte());
using (var fs = File.Create(dir + "/new.bin"))
    fs.Write(new byte[] { 65, 66, 67, 10 }, 0, 4);
Console.WriteLine(File.ReadAllText(dir + "/new.bin").Trim());
try { new FileStream(dir + "/new.bin", FileMode.CreateNew).Close(); }
catch (IOException e) { Console.WriteLine(e.Message); }
try { new FileStream(dir + "/none.bin", FileMode.Open).Close(); }
catch (FileNotFoundException e) { Console.WriteLine(e.Message); }
try { new FileStream(dir + "/none.bin", FileMode.Truncate).Close(); }
catch (FileNotFoundException e) { Console.WriteLine(e.GetType().Name); }
try { new FileStream(dir, FileMode.Open).Close(); }
catch (UnauthorizedAccessException e) { Console.WriteLine(e.Message); }
try { new FileStream(path, FileMode.Append, FileAccess.ReadWrite).Close(); }
catch (ArgumentException e) { Console.WriteLine(e.Message); }
try { new FileStream(path, FileMode.Create, FileAccess.Read).Close(); }
catch (ArgumentException e) { Console.WriteLine(e.Message); }
using (var fs = new FileStream(dir + "/made.bin", FileMode.CreateNew, FileAccess.Write, FileShare.None))
    fs.WriteByte(9);
Console.WriteLine(File.Exists(dir + "/made.bin") + " " + new FileInfo(dir + "/made.bin").Length);

// closed
var shut = File.OpenRead(dir + "/new.bin");
shut.Close();
Console.WriteLine($"{shut.CanRead} {shut.CanSeek}");
try { Console.WriteLine(shut.Read(new byte[2], 0, 2)); }
catch (ObjectDisposedException e) { Console.WriteLine(e.Message); }
try { Console.WriteLine(shut.Length); }
catch (ObjectDisposedException) { Console.WriteLine("closed: no length"); }
shut.Dispose();

// bytes of a file at once, and one stream poured into another
var bytes = new byte[300];
for (int i = 0; i < 300; i++)
    bytes[i] = (byte)(i % 251);
File.WriteAllBytes(dir + "/b.bin", bytes);
byte[] back = File.ReadAllBytes(dir + "/b.bin");
Console.WriteLine($"{back.Length} {back[0]} {back[250]} {back[251]} {back[299]}");
using (var from = File.OpenRead(dir + "/b.bin"))
using (var to = File.Create(dir + "/c.bin"))
{
    from.Position = 290;
    from.CopyTo(to);
    Console.WriteLine($"{from.Position} {to.Length}");
}
using (Stream s = File.OpenRead(dir + "/c.bin"))
{
    var ten = new byte[10];
    s.ReadExactly(ten, 0, 10);
    Console.WriteLine(string.Join(" ", ten) + " " + s.Length + " " + s.CanSeek);
    try { s.ReadExactly(ten, 0, 1); }
    catch (EndOfStreamException) { Console.WriteLine("no more"); }
}

// readers and writers over a file stream
using (var w = new StreamWriter(new FileStream(dir + "/t.txt", FileMode.Create)))
{
    w.WriteLine("one");
    w.WriteLine("two");
}
using (var r = new StreamReader(File.OpenRead(dir + "/t.txt")))
    Console.WriteLine(r.ReadLine() + "+" + r.ReadLine() + "+" + (r.ReadLine() ?? "null"));
try { new StreamWriter(File.OpenRead(dir + "/t.txt")); }
catch (ArgumentException e) { Console.WriteLine(e.Message); }

// ---- with await: one thread, so each has run when it comes back
await Later(dir);

static async Task Later(string dir)
{
    await File.WriteAllTextAsync(dir + "/a.txt", "written with await\nsecond\n");
    Console.WriteLine((await File.ReadAllTextAsync(dir + "/a.txt")).Length);
    await File.WriteAllBytesAsync(dir + "/a.bin", new byte[] { 5, 6, 7 });
    Console.WriteLine((await File.ReadAllBytesAsync(dir + "/a.bin"))[2]);
    await using (var fs = new FileStream(dir + "/a.bin", FileMode.Open))
    {
        var three = new byte[8];
        int n = await fs.ReadAsync(three, 0, 8);
        fs.Position = 1;
        n += await fs.ReadAsync(three, 4, 4, CancellationToken.None);
        fs.Position = 0;
        n += await fs.ReadAsync(three);
        fs.Position = 0;
        n += await fs.ReadAsync(three, CancellationToken.None);
        fs.Position = 1;
        fs.ReadExactly(new byte[2]);
        await fs.WriteAsync(new byte[] { 8, 9 }, 0, 2);
        await fs.WriteAsync(new byte[] { 10 });
        await fs.WriteAsync(new byte[] { 11 }, CancellationToken.None);
        await fs.FlushAsync();
        Console.WriteLine($"{n} {three[0]} {three[4]} {three[5]} {fs.Length}");
    }
    using (var from = File.OpenRead(dir + "/a.bin"))
    using (var to = File.Create(dir + "/d.bin"))
        await from.CopyToAsync(to);
    Console.WriteLine(new FileInfo(dir + "/d.bin").Length);
    using (var r = new StreamReader(dir + "/a.txt"))
        Console.WriteLine(await r.ReadLineAsync() + "|" + (await r.ReadToEndAsync()).Trim());
    using (var w = new StreamWriter(dir + "/w.txt"))
    {
        await w.WriteAsync("a");
        await w.WriteLineAsync("b");
        await w.FlushAsync();
    }
    Console.WriteLine(File.ReadAllText(dir + "/w.txt").Trim());
}
