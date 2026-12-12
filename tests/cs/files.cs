// long output
// pages: 40
#nullable disable
using System;
using System.Collections.Generic;
using System.Diagnostics;
using System.IO;
using System.Linq;
using System.Threading;

// files
string dir = "/tmp/cstest";
if (Directory.Exists(dir))
{
    foreach (var old in Directory.GetFiles(dir))
        File.Delete(old);
    Directory.Delete(dir);
}
Directory.CreateDirectory(dir);
string notes = Path.Combine(dir, "notes.txt");
File.WriteAllText(notes, "first line\nsecond line\n");
File.AppendAllText(notes, "third");
Console.WriteLine(File.Exists(notes) + " " + File.Exists(dir + "/nothing") + " " + Directory.Exists(dir) + " " + new FileInfo(notes).Length);
string all = File.ReadAllText(notes);
Console.WriteLine(all.Length + " [" + all.Replace("\n", "|") + "]");
string[] lines = File.ReadAllLines(notes);
Console.WriteLine(lines.Length + " " + lines[1].ToUpper() + " " + lines[2]);
File.WriteAllLines(Path.Combine(dir, "list.txt"), new[] { "pear", "apple", "fig" });
File.AppendAllLines(dir + "/list.txt", new List<string> { "kiwi" });
Console.WriteLine(string.Join(",", File.ReadAllLines(dir + "/list.txt").OrderBy(s => s)));
using (var w = new StreamWriter(dir + "/table.txt"))
{
    for (int i = 1; i <= 5; i++)
        w.WriteLine($"{i} squared is {i * i}");
    w.Write("total ");
    w.Write(55);
    w.Write('!');
    w.WriteLine();
}
using (var w = File.AppendText(dir + "/table.txt"))
    w.WriteLine("appended " + 3.5);
int count = 0, sum = 0;
using (var r = new StreamReader(dir + "/table.txt"))
{
    string line;
    while ((line = r.ReadLine()) != null)
    {
        count++;
        if (line.Contains("squared"))
            sum += int.Parse(line.Substring(line.LastIndexOf(' ') + 1));
        else
            Console.Write("[" + line + "] ");
    }
    Console.WriteLine(count + " " + sum + " " + r.EndOfStream);
}
using var rest = File.OpenText(notes);
Console.WriteLine((char)rest.Read() + "" + (char)rest.Peek() + " " + rest.ReadLine() + " / " + rest.ReadToEnd().Length);
rest.Close();
File.Copy(notes, dir + "/copy.txt");
File.Move(dir + "/copy.txt", dir + "/moved.txt");
var names = Directory.GetFiles(dir).Select(f => Path.GetFileName(f)).OrderBy(n => n).ToList();
Console.WriteLine(string.Join(" ", names) + " " + File.Exists(dir + "/copy.txt") + " " + File.ReadAllText(dir + "/moved.txt").Length);
try
{
    File.ReadAllText(dir + "/missing.txt");
}
catch (FileNotFoundException e)
{
    Console.WriteLine(e.Message);
}
try
{
    File.Copy(notes, dir + "/moved.txt");
}
catch (IOException e)
{
    Console.WriteLine(e.GetType().Name + ": " + e.Message);
}
try
{
    var bad = new StreamReader("/tmp/no/such/dir/file");
}
catch (Exception e)
{
    Console.WriteLine(e is IOException);
}
foreach (var f in Directory.GetFiles(dir))
    File.Delete(f);
Directory.Delete(dir);
Console.WriteLine(Directory.Exists(dir) + " " + Path.GetFileName("/a/b/c.txt") + " " + Path.GetExtension("/a/b/c.txt") + " "
                  + Path.GetFileNameWithoutExtension("/a/b/c.txt") + " " + Path.GetDirectoryName("/a/b/c.txt") + " "
                  + Path.Combine("/usr", "bin", "tool") + " " + Path.Combine("x/", "/abs"));

// numbers by chance, the same ones every time
var rnd = new Random(42);
Console.WriteLine(rnd.Next() + " " + rnd.Next(100) + " " + rnd.Next(1, 7) + " " + rnd.Next(1000) + " " + rnd.NextDouble());
var dice = new Random(7);
int[] faces = new int[6];
for (int i = 0; i < 60; i++)
    faces[dice.Next(6)]++;
Console.WriteLine(string.Join(" ", faces) + " " + new Random(0).Next(10) + new Random(-5).Next(10) + new Random(123456789).Next(10));
var wide = new Random(12345);
long spread = 0;
for (int i = 0; i < 30; i++)
    spread = spread * 31 + wide.Next(10) + wide.Next(65535) + wide.Next(65536) + wide.Next(70000) + wide.Next(1000000) + wide.Next(-500, 500);
Console.WriteLine(spread + " " + wide.Next(100000, 200000) + " " + wide.Next(0) + " " + wide.Next(1));

// the clock, the program itself
var day = new DateTime(2024, 3, 9, 7, 5, 2);
Console.WriteLine(day + " | " + day.ToString("yyyy-MM-dd HH:mm:ss") + " | " + day.ToString("d/M/yy") + " | " + (DateTime.Now.Month >= 1));
var watch = Stopwatch.StartNew();
Thread.Sleep(20);
watch.Stop();
string[] cmd = Environment.GetCommandLineArgs();
Console.WriteLine((watch.ElapsedMilliseconds >= 0) + " " + cmd.Length + " " + cmd[1] + " " + (Environment.ProcessId > 0) + " "
                  + (Environment.CurrentDirectory.Length > 0) + " " + (Environment.TickCount >= 0) + " " + args.Length);
