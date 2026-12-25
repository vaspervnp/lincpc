// long output
// pages: 48
#nullable disable
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Http.Headers;
using System.Text;
using System.Threading.Tasks;

// The bodies of requests and answers, as objects (http.cs has the rest: the two are too large for one
// disc of the test).

// ---- bodies
await Bodies();

static async Task Bodies()
{
    var text = new StringContent("café au lait");
    Console.WriteLine($"{text.Headers.ContentType} {text.Headers.ContentType.MediaType} {text.Headers.ContentType.CharSet} {text.Headers.ContentLength}");
    string again = await text.ReadAsStringAsync();
    Console.WriteLine(again.Length + " " + (int)again[3] + " " + again.Substring(5) + " " + (await text.ReadAsByteArrayAsync()).Length);
    var json = new StringContent("{\"n\":1}", Encoding.UTF8, "application/json");
    Console.WriteLine(json.Headers.ContentType + " " + json.Headers.ContentLength + " " + await json.ReadAsStringAsync());
    var latin = new StringContent("café", Encoding.Latin1);
    Console.WriteLine(latin.Headers.ContentType + " " + (await latin.ReadAsByteArrayAsync()).Length + " " + (await latin.ReadAsStringAsync()).Length);
    var bytes = new ByteArrayContent(new byte[] { 72, 105, 33 });
    Console.WriteLine((bytes.Headers.ContentType == null) + " " + bytes.Headers.ContentLength + " " + await bytes.ReadAsStringAsync());
    bytes.Headers.ContentType = new MediaTypeHeaderValue("application/octet-stream");
    bytes.Headers.Add("Content-Language", "en");
    Console.WriteLine(bytes.Headers.ContentType + " " + string.Join(",", bytes.Headers.GetValues("Content-Language")));
    var form = new FormUrlEncodedContent(new Dictionary<string, string> { ["name"] = "CPC 6128", ["q"] = "a&b=c/d", ["x"] = "" });
    Console.WriteLine(form.Headers.ContentType + " " + await form.ReadAsStringAsync());
    Console.WriteLine(MediaTypeHeaderValue.Parse("text/html; charset=ISO-8859-1").CharSet + " " + new MediaTypeHeaderValue("text/css", "utf-8"));

    // a body that is a file, and one copied into a file
    string dir = "/tmp/cshttp";
    Directory.CreateDirectory(dir);
    File.WriteAllText(dir + "/up.txt", "sent from a file\n");
    using (var file = File.OpenRead(dir + "/up.txt"))
    {
        var upload = new StreamContent(file);
        Console.WriteLine(upload.Headers.ContentLength + " " + (await upload.ReadAsStringAsync()).Trim());
    }
    using (var to = File.Create(dir + "/down.txt"))
        await json.CopyToAsync(to);
    Console.WriteLine(File.ReadAllText(dir + "/down.txt"));
    using (var file = File.OpenRead(dir + "/up.txt"))
    using (var stream = await new StreamContent(file).ReadAsStreamAsync())
        Console.WriteLine(stream.ReadByte() + " " + stream.CanRead);
    File.Delete(dir + "/up.txt");
    File.Delete(dir + "/down.txt");
    Directory.Delete(dir);
}
