// long output
// pages: 40
#nullable disable
using System;
using System.Collections.Generic;
using System.Threading;
using System.Threading.Tasks;

// ---- lengths of time
TimeSpan ten2 = TimeSpan.FromSeconds(10), half = TimeSpan.FromMilliseconds(1500);
Console.WriteLine($"{ten2} {half} {TimeSpan.FromMinutes(90)} {TimeSpan.FromHours(26)} {TimeSpan.Zero}");
Console.WriteLine($"{ten2.TotalMilliseconds} {half.TotalSeconds} {half.Seconds} {half.Milliseconds} {TimeSpan.FromMinutes(90).Hours} {TimeSpan.FromMinutes(90).Minutes} {TimeSpan.FromHours(26).Days}");
Console.WriteLine($"{ten2 + half} {ten2 - half} {ten2 > half} {ten2 == TimeSpan.FromMilliseconds(10000)} {half != ten2} {half <= ten2} {half >= ten2} {half < ten2}");
Console.WriteLine($"{TimeSpan.FromSeconds(2.5)} {TimeSpan.FromMilliseconds(250.0).TotalMilliseconds} {TimeSpan.FromMinutes(3).TotalMinutes} {Timeout.Infinite} {Timeout.InfiniteTimeSpan.TotalMilliseconds}");
TimeSpan none = default;
Console.WriteLine(none == TimeSpan.Zero);

// ---- tokens: what calls an operation off
var source = new CancellationTokenSource();
CancellationToken token = source.Token, never = default;
Console.WriteLine($"{token.IsCancellationRequested} {token.CanBeCanceled} {never.CanBeCanceled} {CancellationToken.None.IsCancellationRequested}");
token.ThrowIfCancellationRequested();
source.Cancel();
Console.WriteLine($"{token.IsCancellationRequested} {source.IsCancellationRequested}");
try { token.ThrowIfCancellationRequested(); }
catch (OperationCanceledException e) { Console.WriteLine(e.Message); }
using (var timed = new CancellationTokenSource(TimeSpan.FromMilliseconds(200)))
{
    Console.Write(timed.Token.IsCancellationRequested);
    Thread.Sleep(600);
    Console.WriteLine(" " + timed.Token.IsCancellationRequested);
}
var later = new CancellationTokenSource(100000);
later.CancelAfter(100);
Thread.Sleep(500);
Console.Write(later.IsCancellationRequested);
later = new CancellationTokenSource();
later.CancelAfter(TimeSpan.FromSeconds(100));
Console.WriteLine(" " + later.IsCancellationRequested);
try { throw new TaskCanceledException(); }
catch (OperationCanceledException e) { Console.WriteLine(e.Message); }

// ---- addresses of the web
foreach (string text in new[] { "http://Example.COM/a/b.html?x=1&y=2#top", "http://host:8080", "https://user@www.site.org:443/dir/",
                                 "http://h/a/./b/../c", "ftp://files.net:2121/pub/x.zip", "HTTP://H:80/Path?Q" })
{
    var u = new Uri(text);
    Console.WriteLine($"{u.Scheme} {u.Host} {u.Port} {u.AbsolutePath} [{u.Query}] [{u.Fragment}] {u.IsDefaultPort} {u.PathAndQuery} {u.Authority} -> {u}");
}
var page = new Uri("http://site.org:81/docs/guide/index.html?v=2");
foreach (string rel in new[] { "next.html", "/top.html", "../img/a.png", "?v=3", "http://other.net/x", "sub/", "//cdn.net/lib.js", "./same" })
    Console.WriteLine(rel + " -> " + new Uri(page, rel).AbsoluteUri);
Console.WriteLine(page.OriginalString + " " + page.IsAbsoluteUri + " " + new Uri("https://user@www.site.org/").UserInfo);
var part = new Uri("../other/page?x=1", UriKind.Relative);
Console.WriteLine($"{part.IsAbsoluteUri} {part} {part.OriginalString} {new Uri(page, part)} {new Uri("http://whole.net/a", UriKind.RelativeOrAbsolute).Host} {new Uri("just/a/path", UriKind.RelativeOrAbsolute).IsAbsoluteUri}");
try { new Uri("http://whole.net/", UriKind.Relative); }
catch (UriFormatException e) { Console.WriteLine(e.Message); }
var watch = System.Diagnostics.Stopwatch.StartNew();
Console.WriteLine(watch.Elapsed >= TimeSpan.Zero);
foreach (string bad in new[] { "no scheme", "http://", "http://host:port/" })
    try { new Uri(bad); }
    catch (UriFormatException e) { Console.WriteLine(e.Message); }
