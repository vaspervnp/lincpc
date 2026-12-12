// sums.cs - a program that uses two libraries: Checksums, which is beside it (Checksums.cs, with a part
// in C++), and LinCPC, which the SDK has (sdk/cs/lib/LinCPC.cs).
//
//     tools/lcs.py sdk/examples/sums.cs -o SUMS
//     sums [file ...]
using System;
using System.Diagnostics;
using System.IO;
using Checksums;
using LinCPC;
using static System.Console;

if (args.Length == 0)
{
    string text = "123456789";
    WriteLine($"{text}: crc {Crc16.Of(text):X4}, fletcher {Fletcher.Of(text):X4}");
    string words = "The quick brown fox jumps over the lazy dog. ";
    var watch = Stopwatch.StartNew();
    ushort fast = 0, slow = 0;
    for (int i = 0; i < 20; i++)
        fast = Crc16.Of(words);
    long first = watch.ElapsedMilliseconds;
    for (int i = 0; i < 20; i++)
        slow = SlowCrc16.Of(words);
    WriteLine($"C++ {fast:X4} in {first} ms, C# {slow:X4} in {watch.ElapsedMilliseconds - first} ms, on {Machine.Name} {Machine.Release}");
    return 0;
}
int missing = 0;
foreach (string path in args)
{
    if (!File.Exists(path))
    {
        Error.WriteLine($"sums: {path}: no such file");
        missing++;
        continue;
    }
    string content = File.ReadAllText(path);
    WriteLine($"{Crc16.Of(content):X4} {content.Length,6} {new FileStatus(path)} {User.NameOf(new FileStatus(path).Owner)} {path}");
}
return missing == 0 ? 0 : 1;
