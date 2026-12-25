// HttpClient against a real server (tests/webcs.py): .NET on the PC and LinCPC must write the same. The server says in
// a header which connection a request came over, and how many requests that one has had.
using System.Net;
using System.Text;

var client = new HttpClient { BaseAddress = new Uri(args[0]), Timeout = TimeSpan.FromSeconds(20) };

static string Which(HttpResponseMessage r)
    => string.Join("", r.Headers.TryGetValues("X-Line", out var v) ? v : new List<string>());

static int Sum(byte[] all)
{
    int s = 0;
    foreach (byte b in all)
        s = (s * 31 + b) % 65521;
    return s;
}

async Task Get(string page)
{
    var r = await client.GetAsync(page);
    var all = await r.Content.ReadAsByteArrayAsync();
    Console.WriteLine($"{page}: {(int)r.StatusCode} {all.Length} bytes, sum {Sum(all)}, over {Which(r)}");
}

await Get("len?300");
await Get("chunks?1,2,3,255,256,257,700");
await Get("chunks?1500");
await Get("len?0");
await Get("nothing");
await Get("moved");
await Get("continue");
Console.WriteLine(await client.GetStringAsync("text"));
var post = await client.PostAsync("echo", new StringContent("what was sent: caf\u00e9", Encoding.UTF8, "text/plain"));
Console.WriteLine($"{await post.Content.ReadAsStringAsync()} over {Which(post)}");

// larger than the memory of the program: as a stream, in chunks and by length
foreach (string page in new[] { "chunks?6000,6000,1", "len?12001" })
{
    using var s = await client.GetStreamAsync(page);
    var part = new byte[1000];
    int n, all = 0, sum = 0;
    while ((n = await s.ReadAsync(part, 0, part.Length)) > 0)
    {
        for (int i = 0; i < n; i++)
            sum = (sum * 31 + part[i]) % 65521;
        all += n;
    }
    Console.WriteLine($"{page}: a stream of {all} bytes, sum {sum}");
}
await Get("len?5");

// the server closes: said, not said, and in the middle
await Get("close");
await Get("len?6");
await Get("quiet");                     // (it closes behind this one without a word)
Thread.Sleep(500);
await Get("len?7");
await Get("old");
await Get("len?8");
try { await Get("broken"); }
catch (HttpRequestException) { Console.WriteLine("broken: the body ended before its end"); }
await Get("len?9");
client.DefaultRequestHeaders.ConnectionClose = true;
await Get("len?10");
await Get("len?11");
client.DefaultRequestHeaders.ConnectionClose = null;

// many small ones over one connection
int ok = 0;
string first = null, last = null;
for (int i = 0; i < 30; i++)
{
    var r = await client.GetAsync("len?" + (i + 20));
    if ((await r.Content.ReadAsByteArrayAsync()).Length == i + 20)
        ok++;
    last = Which(r);
    first ??= last;
}
Console.WriteLine($"{ok} of 30, the first over {first}, the last over {last}");
