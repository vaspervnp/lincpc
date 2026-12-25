// memstr.cs - MemoryStream, BinaryWriter and BinaryReader, and text readers and writers over a
// stream that is only memory (plan item 215)
// long output
// pages: 48
#nullable disable
using System;
using System.IO;
using System.Linq;
using System.Text;

// ---- a stream that grows
var ms = new MemoryStream();
Console.WriteLine($"{ms.CanRead} {ms.CanWrite} {ms.CanSeek} {ms.Length} {ms.Position} {ms.Capacity}");
for (int i = 0; i < 10; i++)
    ms.WriteByte((byte)(i * 30));
ms.Write(new byte[] { 1, 2, 3, 4, 5 }, 1, 3);
Console.WriteLine($"{ms.Length} {ms.Position} {ms.Capacity}");
ms.Position = 8;
var buf = new byte[4];
Console.WriteLine($"{ms.ReadByte()} {ms.Read(buf, 0, 4)}: {string.Join(",", buf)}, {ms.ReadByte()}, {ms.Read(buf, 0, 4)}");
Console.WriteLine($"{ms.Seek(-2, SeekOrigin.End)} {ms.Seek(1, SeekOrigin.Current)} {ms.ReadByte()} {ms.Seek(0, SeekOrigin.Begin)}");
ms.Position = 20;                               // beyond the end: zeros between
ms.WriteByte(7);
Console.WriteLine($"{ms.Length}: {string.Join(" ", ms.ToArray())}");
ms.SetLength(5);
Console.WriteLine($"{ms.Length} {ms.Position}: {string.Join(" ", ms.ToArray())}");
ms.SetLength(8);
Console.WriteLine($"{ms.Length}: {string.Join(" ", ms.ToArray())} {ms.GetBuffer().Length}");
ms.Position = ms.Length;
var big = new byte[300];
for (int i = 0; i < 300; i++)
    big[i] = (byte)i;
ms.Write(big);
Console.WriteLine($"{ms.Length} {ms.Capacity} {ms.ToArray()[307]}");

ms.Capacity = 400;
Console.WriteLine($"{ms.Capacity} {ms.Length}");
// ---- over an array of the program's own
byte[] own = { 10, 11, 12, 13, 14, 15 };
var part = new MemoryStream(own, 1, 4);
part.WriteByte(99);
Console.WriteLine($"{part.Length} {part.ReadByte()} {own[1]} {string.Join(" ", part.ToArray())}");
part.Position = 4;
try { part.WriteByte(1); } catch (NotSupportedException e) { Console.WriteLine(e.Message); }
try { part.GetBuffer(); } catch (UnauthorizedAccessException e) { Console.WriteLine(e.Message); }
var ro = new MemoryStream(own, false);
Console.WriteLine($"{ro.CanWrite} {ro.Length}");
try { ro.WriteByte(1); } catch (NotSupportedException e) { Console.WriteLine(e.Message); }
try { ro.Seek(-1, SeekOrigin.Begin); } catch (IOException e) { Console.WriteLine(e.Message); }
ro.Dispose();
try { ro.ReadByte(); } catch (ObjectDisposedException e) { Console.WriteLine(e.Message); }
Console.WriteLine($"{ro.CanRead} {ro.ToArray().Length}");
var copy = new MemoryStream();
part.WriteTo(copy);
part.Position = 2;
part.CopyTo(copy);
Console.WriteLine(string.Join(" ", copy.ToArray()));

// ---- numbers and texts as bytes, and back
var mem = new MemoryStream();
using (var w = new BinaryWriter(mem, Encoding.UTF8, true))
{
    w.Write(true);
    w.Write((byte)200);
    w.Write((sbyte)-5);
    w.Write((short)-12345);
    w.Write((ushort)54321);
    w.Write(-123456789);
    w.Write(3000000000u);
    w.Write(-1234567890123456789L);
    w.Write(12345678901234567890UL);
    w.Write(1.5f);
    w.Write(-0.1);
    w.Write('x');
    w.Write("a text");
    w.Write("");
    w.Write(new string('y', 200));
    w.Write(new byte[] { 9, 8, 7 });
    w.Write7BitEncodedInt(100000);
}
var all = mem.ToArray();
Console.WriteLine($"{all.Length}: {string.Join(" ", all.Take(52))}");
mem.Position = 0;
var r = new BinaryReader(mem);
Console.WriteLine($"{r.ReadBoolean()} {r.ReadByte()} {r.ReadSByte()} {r.ReadInt16()} {r.ReadUInt16()} {r.ReadInt32()} {r.ReadUInt32()}");
Console.WriteLine($"{r.ReadInt64()} {r.ReadUInt64()} {r.ReadSingle()} {r.ReadDouble()}");
Console.WriteLine($"{(char)r.PeekChar()} {r.ReadChar()} [{r.ReadString()}] [{r.ReadString()}] {r.ReadString().Length}");
Console.WriteLine($"{string.Join(",", r.ReadBytes(3))} {r.Read7BitEncodedInt()} {r.PeekChar()} {r.ReadBytes(5).Length}");
try { r.ReadInt32(); } catch (EndOfStreamException e) { Console.WriteLine(e.Message); }
r.Close();
Console.WriteLine(mem.CanRead);

// ---- text over it
var text = new MemoryStream();
var sw = new StreamWriter(text);
sw.WriteLine("first line");
sw.Write("number ");
sw.Write(42);
sw.WriteLine();
sw.Write('z');
sw.Flush();
Console.WriteLine(text.Length);
text.Position = 0;
var sr = new StreamReader(text);
string line;
while ((line = sr.ReadLine()) != null)
    Console.WriteLine($"<{line}>");
Console.WriteLine(sr.EndOfStream);
sr.Close();
Console.WriteLine(text.CanRead);

// ---- a stream class of the program's own under a reader
using (var up = new StreamReader(new Upper(new MemoryStream(Encoding.ASCII.GetBytes("small letters\nmade large")))))
    Console.WriteLine($"{up.ReadLine()} / {up.ReadLine()} / {up.ReadLine() == null}");

// ---- a file of records
File.Delete("/tmp/records.bin");
using (var w = new BinaryWriter(File.Create("/tmp/records.bin")))
    for (int i = 1; i <= 3; i++)
    {
        w.Write("item " + i);
        w.Write(i * 1.25);
        w.Write(i * 1000);
    }
using (var rec = new BinaryReader(File.OpenRead("/tmp/records.bin")))
    while (rec.BaseStream.Position < rec.BaseStream.Length)
        Console.WriteLine($"{rec.ReadString()} {rec.ReadDouble()} {rec.ReadInt32()}");
Console.WriteLine(Encoding.UTF8.GetString(Encoding.UTF8.GetBytes("plain text")) + Encoding.ASCII.GetBytes("abc").Length);

class Upper : Stream
{
    Stream under;
    public Upper(Stream under) { this.under = under; }
    public override bool CanRead => true;
    public override bool CanWrite => false;
    public override bool CanSeek => false;
    public override long Length => throw new NotSupportedException();
    public override long Position { get => throw new NotSupportedException(); set => throw new NotSupportedException(); }
    public override long Seek(long offset, SeekOrigin origin) => throw new NotSupportedException();
    public override void SetLength(long value) => throw new NotSupportedException();
    public override void Flush() { }
    public override void Write(byte[] buffer, int offset, int count) => throw new NotSupportedException();

    public override int Read(byte[] buffer, int offset, int count)
    {
        int n = under.Read(buffer, offset, count);
        for (int i = 0; i < n; i++)
            if (buffer[offset + i] >= 'a' && buffer[offset + i] <= 'z')
                buffer[offset + i] -= 32;
        return n;
    }
}
