// net.cs - a page from a web server, with the network library of the SDK (sdk/cs/lib/System.Net.cs),
// which a program gets by saying "using System.Net.Sockets;". The names are .NET's, so the same file
// runs on a PC:  dotnet run net.cs -- 127.0.0.1 8642 /hello.txt
//
//     tools/lcs.py sdk/examples/net.cs -o NET
//     net [host [port [path]]]         (the network is the M4 Board's)
//
// It waits five seconds for the connection and five for each piece of the answer, not for ever.
using System;
using System.IO;
using System.Net.Sockets;
using System.Text;
using System.Threading;

string host = args.Length > 0 ? args[0] : "127.0.0.1";
int port = args.Length > 1 ? int.Parse(args[1]) : 8642;
string path = args.Length > 2 ? args[2] : "/hello.txt";
try
{
    using var client = new TcpClient();
    using var limit = new CancellationTokenSource(TimeSpan.FromSeconds(5));
    await client.ConnectAsync(host, port, limit.Token);         // five seconds to get through,
    client.ReceiveTimeout = 5000;                               // and five for whatever the server says
    NetworkStream stream = client.GetStream();
    byte[] ask = Encoding.ASCII.GetBytes($"GET {path} HTTP/1.0\r\nHost: {host}\r\n\r\n");
    stream.Write(ask, 0, ask.Length);
    using var reader = new StreamReader(stream);        // lines, over the same connection
    string status = reader.ReadLine() ?? "";
    string last = "";
    int lines = 1;
    string? line;
    while ((line = reader.ReadLine()) != null)
    {
        lines++;
        last = line;
    }
    Console.WriteLine($"{lines} lines from {host}:{port}");
    Console.WriteLine(status);
    Console.WriteLine(last);
    return 0;
}
catch (SocketException e)
{
    Console.WriteLine("no connection: " + e.Message);
    return 1;
}
catch (OperationCanceledException)
{
    Console.WriteLine("no connection: nobody there within 5 seconds");
    return 1;
}
catch (IOException)
{
    Console.WriteLine("no answer: the server said nothing for 5 seconds");
    return 1;
}
