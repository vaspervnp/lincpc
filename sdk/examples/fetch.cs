// fetch.cs - a page or a file from a web server, with HttpClient (the library sdk/cs/lib/System.Net.Http.cs,
// which comes in by itself when a program names HttpClient) and a FileStream. The names are .NET's, so
// the same file runs on a PC:  dotnet run fetch.cs -- http://127.0.0.1:8642/hello.txt
//
//     tools/lcs.py sdk/examples/fetch.cs -o FETCH --pages 40
//     fetch URL            the answer's first line, and the page
//     fetch URL FILE       the body into a file, a piece at a time: it may be larger than memory
//
// http only: there is no TLS on a CPC. The network is the M4 Board's.
using System;
using System.IO;
using System.Net.Http;
using System.Threading.Tasks;

if (args.Length == 0)
{
    Console.WriteLine("fetch URL [FILE]: a page from a web server, on the screen or into a file");
    return 2;
}
using var client = new HttpClient { Timeout = TimeSpan.FromSeconds(15) };
client.DefaultRequestHeaders.Add("User-Agent", "LinCPC-fetch/1.0");
try
{
    using HttpResponseMessage answer = await client.GetAsync(args[0], HttpCompletionOption.ResponseHeadersRead);
    long? length = answer.Content.Headers.ContentLength;
    Console.WriteLine($"{(int)answer.StatusCode} {answer.ReasonPhrase}: {answer.Content.Headers.ContentType?.MediaType ?? "no type"}, "
                      + (length == null ? "length not said" : length + " bytes"));
    if (!answer.IsSuccessStatusCode)
        return 1;
    if (args.Length > 1)
    {
        using Stream body = await answer.Content.ReadAsStreamAsync();       // the connection itself
        using FileStream file = File.Create(args[1]);
        body.CopyTo(file);
        Console.WriteLine($"{file.Length} bytes in {args[1]}");
    }
    else
        Console.Write(await answer.Content.ReadAsStringAsync());
    return 0;
}
catch (HttpRequestException e)
{
    Console.WriteLine("failed: " + e.Message);
    return 1;
}
catch (TaskCanceledException)
{
    Console.WriteLine("failed: no answer within 15 seconds");
    return 1;
}
