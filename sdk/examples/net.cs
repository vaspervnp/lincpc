// net.cs - a page from a web server, through the C library's sockets (it needs an M4 Board).
// tools/lcs.py sdk/examples/net.cs -o NET     The server here: python3 -m http.server 8642, on the PC
using System;
using System.Runtime.InteropServices;

short fd = Lin.socket(1);
byte[] host = { 127, 0, 0, 1 };
if (fd < 0 || Lin.connect(fd, host, 8642) != 0)
{
    Console.WriteLine("no connection");
    return 1;
}
string ask = "GET /hello.txt HTTP/1.0\r\n\r\n";
Lin.write(fd, ask, (short)ask.Length);
var buf = new byte[128];
var page = new System.Text.StringBuilder();
short n;
while ((n = Lin.read(fd, buf, 128)) > 0)
    for (int i = 0; i < n; i++)
        page.Append((char)buf[i]);
Lin.close(fd);
string[] lines = page.ToString().Split('\n');
Console.WriteLine($"{page.Length} bytes in {lines.Length} lines");
Console.WriteLine(lines[0].Trim());
Console.WriteLine(lines[lines.Length - 2].Trim());
return 0;

static class Lin
{
    [DllImport("libc")] public static extern short socket(short type);
    [DllImport("libc")] public static extern short connect(short fd, byte[] address, short port);
    [DllImport("libc")] public static extern short write(short fd, string text, short count);
    [DllImport("libc")] public static extern short read(short fd, byte[] buffer, short count);
    [DllImport("libc")] public static extern short close(short fd);
}
