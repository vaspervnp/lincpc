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

// The parts of HttpClient's library that need no network: requests, answers and headers as objects
// (httpbody.cs has the bodies). (The network itself: the tests of tests/cs.py that only LinCPC is asked, and the
// programs of sdk/examples in Retro Virtual Machine.)

// ---- methods
Console.WriteLine($"{HttpMethod.Get} {HttpMethod.Post.Method} {HttpMethod.Put} {HttpMethod.Delete} {HttpMethod.Head} {new HttpMethod("PATCH")}");
Console.WriteLine($"{HttpMethod.Get == HttpMethod.Get} {HttpMethod.Get != HttpMethod.Post} {HttpMethod.Get.Equals(new HttpMethod("GET"))} {HttpMethod.Put.Equals("PUT")}");

// ---- a request
var request = new HttpRequestMessage(HttpMethod.Post, "http://Example.com:8080/api/items?page=2");
Console.WriteLine($"{request.Method} {request.RequestUri} {request.RequestUri.Host} {request.RequestUri.Port} {request.Content == null}");
request.Headers.Add("X-Trace", "abc");
request.Headers.Add("Accept", "text/plain");
request.Headers.Add("X-Trace", "def");
request.Headers.TryAddWithoutValidation("X-Empty", "");
Console.WriteLine($"{request.Headers.Contains("x-trace")} {request.Headers.Contains("Nothing")} {string.Join("|", request.Headers.GetValues("X-TRACE"))}");
foreach (var header in request.Headers)
    Console.WriteLine("  " + header.Key + " = " + string.Join(", ", header.Value));
Console.WriteLine(request.Headers.TryGetValues("Accept", out IEnumerable<string> accepts) + " " + string.Join(",", accepts)
                  + " " + request.Headers.TryGetValues("Missing", out IEnumerable<string> none) + " " + (none == null));
try { request.Headers.GetValues("Missing"); }
catch (InvalidOperationException e) { Console.WriteLine(e.Message); }
Console.WriteLine(request.Headers.Remove("X-Trace") + " " + request.Headers.Remove("X-Trace") + " " + request.Headers.Contains("X-Trace"));
request.Headers.Host = "other.example";
Console.WriteLine(request.Headers.Host);
request.Headers.Clear();
Console.WriteLine(request.Headers.Contains("Accept"));
var plain = new HttpRequestMessage();
Console.WriteLine($"{plain.Method} {plain.RequestUri == null}");
var byUri = new HttpRequestMessage(HttpMethod.Get, new Uri("http://host/x"));
Console.WriteLine(byUri.RequestUri.AbsolutePath + " " + new HttpRequestMessage(HttpMethod.Get, "/relative").RequestUri.IsAbsoluteUri);

// ---- an answer
var answer = new HttpResponseMessage(HttpStatusCode.NotFound) { ReasonPhrase = "Not Found", Content = new StringContent("nothing here") };
Console.WriteLine($"{answer.StatusCode} {(int)answer.StatusCode} {answer.IsSuccessStatusCode} {answer.ReasonPhrase} {answer.Content.Headers.ContentLength}");
answer.Headers.Add("Server", "test/1.0");
answer.Headers.Add("Location", "http://moved.example/there");
Console.WriteLine(string.Join(";", answer.Headers.GetValues("server")) + " " + answer.Headers.Location);
try { answer.EnsureSuccessStatusCode(); }
catch (HttpRequestException e) { Console.WriteLine(e.Message + " " + e.StatusCode + " " + (e.StatusCode == HttpStatusCode.NotFound)); }
var fine = new HttpResponseMessage();
Console.WriteLine($"{fine.StatusCode} {fine.IsSuccessStatusCode} {fine.EnsureSuccessStatusCode() == fine} {(int)HttpStatusCode.Created} {(HttpStatusCode)503} {(HttpStatusCode)299}");
fine.StatusCode = HttpStatusCode.NoContent;
fine.RequestMessage = request;
Console.WriteLine($"{fine.StatusCode} {fine.IsSuccessStatusCode} {fine.RequestMessage.Method}");
var failed = new HttpRequestException("it went wrong", new IOException("underneath"));
Console.WriteLine(failed.Message + " / " + failed.InnerException.Message + " / " + (failed.StatusCode == null));
request.Dispose();
answer.Dispose();

// ---- a client, as far as it goes without a network
var client = new HttpClient();
Console.WriteLine($"{client.Timeout} {client.BaseAddress == null}");
client.Timeout = TimeSpan.FromSeconds(5);
client.BaseAddress = new Uri("http://base.example/api/");
client.DefaultRequestHeaders.Add("User-Agent", "lincpc-test");
Console.WriteLine($"{client.Timeout.TotalSeconds} {client.BaseAddress} {client.DefaultRequestHeaders.Contains("user-agent")} {HttpCompletionOption.ResponseHeadersRead}");
try { await new HttpClient().GetAsync("/no/base"); }
catch (InvalidOperationException e) { Console.WriteLine(e.Message); }
try { await new HttpClient().GetStringAsync("ftp://files.example/x"); }
catch (NotSupportedException e) { Console.WriteLine(e.Message); }
client.Dispose();
