// serve.cs - a small server, with the network library of the SDK (using System.Net.Sockets): what a
// client sends comes back in capitals, line by line. "quit" ends the client's visit, "stop" the server.
// A client that says nothing for 30 seconds is shown the door, and a server that nobody has called
// for five minutes (or for as many seconds as its second argument says) ends by itself.
//
//     tools/lcs.py sdk/examples/serve.cs -o SERVE
//     serve [port [seconds]]           then, from a PC:  telnet <the CPC's address> 2300
using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Threading;

int port = args.Length > 0 ? int.Parse(args[0]) : 2300;
var listener = new TcpListener(IPAddress.Any, port);
try
{
    listener.Start();
}
catch (SocketException e)
{
    Console.WriteLine("cannot listen: " + e.Message);
    return 1;
}
Console.WriteLine($"waiting on port {port}");
int patience = args.Length > 1 ? int.Parse(args[1]) : 300;
int served = 0;
bool stop = false;
while (!stop)
{
    int quarters = 0;                           // Pending does not wait: the server could do other work here
    while (!listener.Pending() && quarters < patience * 4)
    {
        Thread.Sleep(250);
        quarters++;
    }
    if (!listener.Pending())
    {
        Console.WriteLine($"nobody called for {patience} seconds");
        break;
    }
    using TcpClient client = listener.AcceptTcpClient();
    client.ReceiveTimeout = 30000;
    NetworkStream stream = client.GetStream();
    var reader = new StreamReader(stream);
    var writer = new StreamWriter(stream) { AutoFlush = true };
    writer.WriteLine("LinCPC here. Lines come back in capitals; quit ends, stop ends the server.");
    served++;
    try
    {
        string? line;
        while ((line = reader.ReadLine()) != null && line != "quit")
        {
            if (line == "stop")
            {
                stop = true;
                break;
            }
            writer.WriteLine(line.ToUpper());
        }
        Console.WriteLine($"client {served} is gone");
    }
    catch (IOException)
    {
        writer.WriteLine("Nothing for 30 seconds: goodbye.");
        Console.WriteLine($"client {served} fell silent");
    }
}
listener.Stop();
return 0;
