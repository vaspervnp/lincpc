// System.Net.Http.cs - a library of the SDK: HttpClient, a client for web servers, under .NET's names.
//
//     var client = new HttpClient();
//     string page = await client.GetStringAsync("http://192.168.1.10/notes.txt");
//
// System.Net.Http is a namespace every file of a .NET program sees, so lcs brings this library in
// when a program names HttpClient (or another of its classes): no using line is needed.
//
// What it does: GET, POST, PUT, DELETE and HEAD in HTTP/1.1, headers both ways, redirects, a time
// limit (Timeout, 100 seconds unless set, and a CancellationToken's), the answer as a string, as bytes
// or as a stream, whether the server says its length, sends it in chunks or ends it by closing.
//
// What it cannot do, and says so with an HttpRequestException: https. There is no TLS on this
// machine, and the M4 Board's own does not reach programs.
//
// What is different underneath. The body stays on the connection until somebody asks for it:
// ReadAsStringAsync and ReadAsByteArrayAsync read it into memory then (a program here has a few K of
// that), and ReadAsStreamAsync or GetStreamAsync hand over a stream that reads the connection, which
// is how something larger than memory is fetched: copy it to a FileStream. An answer nobody has read
// is read into memory when the same client sends its next request.
//
// The connection is kept for the next request to the same server (a socket of the M4 Board is one of
// four): one for each client, let go when it asks another server, when it is disposed of, or when the
// server closes it. A request over a kept connection that turns out to be closed is sent again over a
// new one. DefaultRequestHeaders.ConnectionClose = true: a connection for each request.
using System;
using System.Collections.Generic;
using System.IO;
using System.Net;
using System.Net.Http.Headers;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace System.Net.Http.Headers
{
    // The headers of a request, of an answer or of a body: names with their values, in the order they
    // came. A name is found whatever its capitals. They are kept as they travel, as one text of lines
    // "Name: value", and looked through when somebody asks: a program has little memory, an answer has
    // a dozen headers, and most programs ask for none of them. The headers of an answer and of its body
    // are two objects over the same text; each sees its own lines.
    public class HttpHeaders
    {
        string text = "";
        byte part;                      // of an answer's lines: 1 the ones about the body, 2 the others (0: all)

        public void cs_share(string lines, byte which)
        {
            text = lines;
            part = which;
        }

        // ---- going through the lines: where one of this object's begins, from `at` on (-1: no more)
        public int cs_line(int at)
        {
            while (at < text.Length)
            {
                if (part == 0 || About(at) == (part == 1))
                    return at;
                at = cs_after(at);
            }
            return -1;
        }

        public int cs_after(int at) => text.IndexOf('\n', at) + 1;
        public string cs_nameat(int at) => text.Substring(at, text.IndexOf(':', at) - at);
        public string cs_lineat(int at) => text.Substring(at, text.IndexOf('\n', at) - at);

        string Value(int at)
        {
            int colon = text.IndexOf(':', at);
            return text.Substring(colon + 1, text.IndexOf('\n', at) - colon - 1).Trim();
        }

        // does the line at `at` begin with this, whatever the capitals? (a name: the colon behind it too)
        bool Begins(int at, string with, bool whole)
        {
            int n = with.Length;
            if (at + n >= text.Length || (whole && text[at + n] != ':'))
                return false;
            for (int i = 0; i < n; i++)
                if (char.ToLower(text[at + i]) != char.ToLower(with[i]))
                    return false;
            return true;
        }

        // is the line at `at` about the body? (.NET keeps those with the body: answer.Content.Headers)
        bool About(int at) => Begins(at, "Content-", false) || Begins(at, "Expires", true) || Begins(at, "Last-Modified", true) || Begins(at, "Allow", true);

        int Find(string name, int from)
        {
            for (int at = cs_line(from); at >= 0; at = cs_line(cs_after(at)))
                if (Begins(at, name, true))
                    return at;
            return -1;
        }

        // ---- what .NET has
        public void Add(string name, string value)
        {
            if (name == null || name.Length == 0)
                throw new ArgumentException("The value cannot be null or empty.", "name");
            if (name.Contains(":") || name.Contains(" ") || name.Contains("\n"))
                throw new FormatException("The header name '" + name + "' has an invalid format.");
            text += name + ": " + (value ?? "").Replace("\n", " ") + "\n";
        }

        public bool TryAddWithoutValidation(string name, string value)
        {
            if (name == null || name.Length == 0 || name.Contains(":") || name.Contains(" ") || name.Contains("\n"))
                return false;
            Add(name, value);
            return true;
        }

        public bool Contains(string name) => Find(name, 0) >= 0;

        public bool Remove(string name)
        {
            bool any = false;
            for (int at = Find(name, 0); at >= 0; at = Find(name, at))
            {
                text = text.Substring(0, at) + text.Substring(cs_after(at));
                any = true;
            }
            return any;
        }

        public void Clear()
        {
            for (int at = cs_line(0); at >= 0; at = cs_line(at))
                text = text.Substring(0, at) + text.Substring(cs_after(at));
        }

        public bool TryGetValues(string name, out IEnumerable<string> values)
        {
            var found = new List<string>();
            for (int at = Find(name, 0); at >= 0; at = Find(name, cs_after(at)))
                found.Add(Value(at));
            values = found.Count > 0 ? found : null;
            return found.Count > 0;
        }

        public IEnumerable<string> GetValues(string name)
        {
            if (!TryGetValues(name, out IEnumerable<string> found))
                throw new InvalidOperationException("The given header was not found.");
            return found;
        }

        // (for the library) the first value of a header, or null; one value in place of what it had
        public string cs_first(string name)
        {
            int at = Find(name, 0);
            return at < 0 ? null : Value(at);
        }

        public void cs_set(string name, string value)
        {
            Remove(name);
            if (value != null)
                Add(name, value);
        }

        // is the line at `at` the first of its name? (foreach gives a name once, with all its values)
        public bool cs_firstof(int at) => Find(cs_nameat(at), 0) == at;

        // foreach (var header in headers): header.Key, and header.Value with all the values of that name
        public cs_HeaderWalk GetEnumerator() => new cs_HeaderWalk(this);

        // as they go over the wire: "Name: value" lines
        public override string ToString()
        {
            if (part == 0)
                return text.Replace("\n", "\r\n");
            var sb = new StringBuilder();
            for (int at = cs_line(0); at >= 0; at = cs_line(cs_after(at)))
                sb.Append(cs_lineat(at)).Append("\r\n");
            return sb.ToString();
        }
    }

    public class cs_HeaderWalk
    {
        HttpHeaders headers;
        int at = -1;

        public cs_HeaderWalk(HttpHeaders headers) { this.headers = headers; }

        public bool MoveNext()
        {
            at = headers.cs_line(at < 0 ? 0 : headers.cs_after(at));
            while (at >= 0 && !headers.cs_firstof(at))
                at = headers.cs_line(headers.cs_after(at));
            return at >= 0;
        }

        public KeyValuePair<string, IEnumerable<string>> Current
            => new KeyValuePair<string, IEnumerable<string>>(headers.cs_nameat(at), headers.GetValues(headers.cs_nameat(at)));
    }

    public class HttpRequestHeaders : HttpHeaders
    {
        public string Host
        {
            get => cs_first("Host");
            set => cs_set("Host", value);
        }

        // true: the server is to close the connection behind its answer
        public bool? ConnectionClose
        {
            get
            {
                string say = cs_first("Connection");
                if (say == null)
                    return null;
                return say.Equals("close", StringComparison.OrdinalIgnoreCase);
            }
            set => cs_set("Connection", value == true ? "close" : null);
        }
    }

    public class HttpResponseHeaders : HttpHeaders
    {
        // where a redirect points, if the answer is one
        public Uri Location
        {
            get
            {
                string to = cs_first("Location");
                return to != null && to.Contains("://") ? new Uri(to) : null;
            }
        }
    }

    // "text/html; charset=utf-8"
    public class MediaTypeHeaderValue
    {
        public string MediaType { get; set; }
        public string CharSet { get; set; }

        public MediaTypeHeaderValue(string mediaType) { MediaType = mediaType; }

        public MediaTypeHeaderValue(string mediaType, string charSet)
        {
            MediaType = mediaType;
            CharSet = charSet;
        }

        public static MediaTypeHeaderValue Parse(string input)
        {
            if (input == null)
                throw new ArgumentNullException("input");
            string[] parts = input.Split(';');
            var value = new MediaTypeHeaderValue(parts[0].Trim());
            for (int i = 1; i < parts.Length; i++)
            {
                string p = parts[i].Trim();
                if (System.Net.Http.cs_Http.Starts(p, "charset="))
                    value.CharSet = p.Substring(8).Replace("\"", "").Trim();
            }
            return value;
        }

        public override string ToString() => CharSet == null ? MediaType : MediaType + "; charset=" + CharSet;
    }

    public class HttpContentHeaders : HttpHeaders
    {
        System.Net.Http.HttpContent body;       // whose headers these are: it knows its length

        public HttpContentHeaders() { }
        public HttpContentHeaders(System.Net.Http.HttpContent content) { body = content; }

        public MediaTypeHeaderValue ContentType
        {
            get
            {
                string text = cs_first("Content-Type");
                return text == null ? null : MediaTypeHeaderValue.Parse(text);
            }
            set => cs_set("Content-Type", value == null ? null : value.ToString());
        }

        public long? ContentLength
        {
            get
            {
                string text = cs_first("Content-Length");
                if (text != null && int.TryParse(text, out int n))
                    return n;
                int size = body == null ? -1 : body.cs_size();
                if (size >= 0)
                    return size;
                return null;
            }
            set => cs_set("Content-Length", value == null ? null : value.ToString());
        }
    }
}

namespace System.Net.Http
{
    // when a request counts as answered: with the body in memory, or as soon as the headers are there
    public enum HttpCompletionOption { ResponseContentRead, ResponseHeadersRead }

    public class HttpRequestException : Exception
    {
        public HttpStatusCode? StatusCode { get; private set; }

        public HttpRequestException(string message) : base(message) { }
        public HttpRequestException(string message, Exception inner) : base(message, inner) { }

        public HttpRequestException(string message, Exception inner, HttpStatusCode? statusCode) : base(message, inner)
        {
            StatusCode = statusCode;
        }
    }

    public class HttpMethod
    {
        public string Method { get; private set; }

        public HttpMethod(string method)
        {
            if (method == null || method.Length == 0)
                throw new ArgumentException("The value cannot be null or empty.", "method");
            Method = method;
        }

        static HttpMethod get, post, put, delete, head;         // (made once each, when first asked for)

        public static HttpMethod Get => get ??= new HttpMethod("GET");
        public static HttpMethod Post => post ??= new HttpMethod("POST");
        public static HttpMethod Put => put ??= new HttpMethod("PUT");
        public static HttpMethod Delete => delete ??= new HttpMethod("DELETE");
        public static HttpMethod Head => head ??= new HttpMethod("HEAD");

        public override string ToString() => Method;
        public override bool Equals(object other) => other is HttpMethod m && m.Method.Equals(Method, StringComparison.OrdinalIgnoreCase);
        public override int GetHashCode() => Method.ToUpper().GetHashCode();
        public static bool operator ==(HttpMethod a, HttpMethod b) => (object)a == null ? (object)b == null : a.Equals(b);
        public static bool operator !=(HttpMethod a, HttpMethod b) => !(a == b);
    }

    // The body of a request or of an answer.
    public abstract class HttpContent : IDisposable
    {
        HttpContentHeaders headers;

        public HttpContentHeaders Headers => headers ??= new HttpContentHeaders(this);

        public abstract byte[] cs_bytes();              // all of it, in memory
        public virtual int cs_size() { return cs_bytes().Length; }                      // its length, -1 if nobody knows yet
        public virtual void cs_send(Stream to) { byte[] all = cs_bytes(); to.Write(all, 0, all.Length); }
        public virtual Stream cs_stream() { return null; }      // what it can still be read from, if it has not been
        public virtual bool cs_again() { return true; }         // can it be sent a second time? (made ready for that)
        public virtual void Dispose() { }

        public Task<byte[]> ReadAsByteArrayAsync() => Task.FromResult(cs_bytes());

        // as text: by the charset its Content-Type names (utf-8 if it names none)
        public Task<string> ReadAsStringAsync()
        {
            string set = cs_Http.Charset(Headers.cs_first("Content-Type"));
            byte[] all = cs_bytes();
            return Task.FromResult(set == "iso-8859-1" || set == "latin1" || set == "us-ascii" ? cs_Http.cs_fromchars(all) : cs_Http.cs_utf8(all));
        }

        // The body as a stream. For an answer that has not been read this reads the connection: nothing
        // is kept in memory. Closed before its end it closes the connection.
        public Task<Stream> ReadAsStreamAsync()
        {
            Stream live = cs_stream();
            if (live == null)
                throw new InvalidOperationException("The body is in memory already: ReadAsByteArrayAsync gives it. A stream is there for an answer that has not been read.");
            return Task.FromResult(live);
        }

        public Task CopyToAsync(Stream stream)
        {
            if (stream == null)
                throw new ArgumentNullException("stream");
            Stream live = cs_stream();
            if (live != null)
            {
                live.CopyTo(stream);
                live.Close();
            }
            else
                cs_send(stream);
            return Task.CompletedTask;
        }
    }

    public class ByteArrayContent : HttpContent
    {
        byte[] content;

        public ByteArrayContent(byte[] content)
        {
            if (content == null)
                throw new ArgumentNullException("content");
            this.content = content;
        }

        public override byte[] cs_bytes() { return content; }
    }

    public class StringContent : ByteArrayContent
    {
        public StringContent(string content) : this(content, Encoding.UTF8, "text/plain") { }
        public StringContent(string content, Encoding encoding) : this(content, encoding, "text/plain") { }

        public StringContent(string content, Encoding encoding, string mediaType)
            : base((encoding ?? Encoding.UTF8).GetBytes(content ?? ""))
        {
            Encoding how = encoding ?? Encoding.UTF8;
            Headers.cs_set("Content-Type", mediaType + "; charset=" + (how == Encoding.UTF8 ? "utf-8" : how == Encoding.ASCII ? "us-ascii" : "iso-8859-1"));
        }
    }

    // a form: name=value&name=value, with what is no letter or digit written as %XX
    public class FormUrlEncodedContent : ByteArrayContent
    {
        public FormUrlEncodedContent(IEnumerable<KeyValuePair<string, string>> nameValueCollection)
            : base(Form(nameValueCollection))
        {
            Headers.cs_set("Content-Type", "application/x-www-form-urlencoded");
        }

        static byte[] Form(IEnumerable<KeyValuePair<string, string>> pairs)
        {
            if (pairs == null)
                throw new ArgumentNullException("nameValueCollection");
            var sb = new StringBuilder();
            foreach (var pair in pairs)
            {
                if (sb.Length > 0)
                    sb.Append('&');
                Escape(sb, pair.Key);
                sb.Append('=');
                Escape(sb, pair.Value);
            }
            return Encoding.Latin1.GetBytes(sb.ToString());
        }

        static void Escape(StringBuilder sb, string text)
        {
            foreach (char c in text ?? "")
                if (char.IsLetterOrDigit(c) && c < 128 || c == '-' || c == '_' || c == '.' || c == '!' || c == '*' || c == '(' || c == ')')
                    sb.Append(c);
                else if (c == ' ')
                    sb.Append('+');
                else
                    sb.Append('%').Append(((int)c).ToString("X2"));
        }
    }

    // A body that is read from a stream when it is sent: a file, say. A stream that knows its length
    // (a FileStream) goes out as it is read, without all of it in memory.
    public class StreamContent : HttpContent
    {
        Stream content;
        byte[] all;
        int start;                      // where the body begins in it

        public StreamContent(Stream content)
        {
            if (content == null)
                throw new ArgumentNullException("content");
            this.content = content;
            if (content.CanSeek)
                start = (int)content.Position;
        }

        public override bool cs_again()
        {
            if (all == null && content.CanSeek)
                content.Position = start;
            return all != null || content.CanSeek;
        }

        public override byte[] cs_bytes()
        {
            if (all == null)
            {
                all = cs_Http.Rest(content, content.CanSeek ? (int)(content.Length - content.Position) : -1);
                content.Close();
            }
            return all;
        }

        public override int cs_size() { return all != null ? all.Length : content.CanSeek ? (int)(content.Length - content.Position) : -1; }

        public override void cs_send(Stream to)
        {
            if (all != null)
                to.Write(all, 0, all.Length);
            else
                content.CopyTo(to);
        }

        public override Stream cs_stream() { return all == null ? content : null; }
        public override void Dispose() { content.Close(); }
    }

    // The body of an answer as it comes over the connection: so many bytes, or in chunks, or (when the
    // server says neither) all there is until it closes. At its end the connection goes back to the client.
    public class cs_Flow : Stream
    {
        NetworkStream line;             // null once the body has ended or the stream is closed
        int left;                       // of the body, or of the chunk at hand; -1: until the server closes
        byte chunks;                    // 0 none, 1 the first is to come, 2 the others
        bool closed;
        HttpClient owner;               // who takes the connection back, and whose it is; null: it is closed then
        string place;

        public cs_Flow(NetworkStream line, int length, bool inChunks)
        {
            this.line = line;
            left = inChunks ? 0 : length;
            chunks = (byte)(inChunks ? 1 : 0);
        }

        public void cs_owner(HttpClient owner, string place)
        {
            this.owner = owner;
            this.place = place;
            if (left == 0 && chunks == 0)
                End();                  // (nothing to read: the connection is free at once)
        }

        public void cs_limit(int milliseconds)
        {
            if (line != null)
                line.ReadTimeout = milliseconds;
        }

        void End()
        {
            NetworkStream was = line;
            line = null;
            if (owner != null && left == 0)
                owner.cs_back(was, place);
            else
                was.Close();
        }

        public override bool CanRead => !closed;
        public override bool CanWrite => false;
        public override void Flush() { }
        public override void Write(byte[] buffer, int offset, int count) { throw new NotSupportedException("The stream does not support writing."); }

        public override int Read(byte[] buffer, int offset, int count)
        {
            if (closed)
                throw new ObjectDisposedException("System.Net.Http.HttpBaseStream");
            if (line == null || count == 0)
                return 0;
            if (left == 0 && chunks > 0)
            {
                left = cs_Http.cs_chunk(line.cs_handle(), chunks);
                chunks = 2;
                if (left < 0)
                {
                    if (cs_Http.cs_errno() != 0)
                        line.cs_failed();
                    Close();
                    throw new HttpRequestException("The response ended prematurely.");
                }
            }
            int n = left == 0 ? 0 : line.Read(buffer, offset, left > 0 && left < count ? left : count);
            if (n == 0 && left > 0)
            {
                Close();
                throw new HttpRequestException("The response ended prematurely, with at least " + left + " additional bytes expected.");
            }
            if (left > 0)
                left -= n;
            if (n == 0 || (left == 0 && chunks == 0))
                End();
            return n;
        }

        public override void Close()
        {
            closed = true;
            if (line != null)
                line.Close();
            line = null;
        }
    }

    // The body of an answer: on its connection until it is asked for.
    public class cs_Body : HttpContent
    {
        cs_Flow stream;                 // null once it is in memory, or given away, or closed
        int length;                     // what Content-Length said, -1 if it said nothing
        int wait;                       // the longest a read of it may wait: the client's Timeout
        byte[] all;
        bool given;

        public cs_Body(int wait) { this.wait = wait; }

        public void cs_expect(cs_Flow stream, int length)
        {
            this.stream = stream;
            this.length = length;
        }

        public override byte[] cs_bytes()
        {
            if (all == null)
            {
                if (stream == null)
                    throw new InvalidOperationException(given ? "The body went out as a stream and is not here any more." : "The answer is closed.");
                stream.cs_limit(wait);
                try
                {
                    all = cs_Http.Rest(stream, length);
                }
                catch (IOException e)
                {
                    throw cs_Http.Slow(e, wait);
                }
                finally
                {
                    stream.Close();
                    stream = null;
                }
            }
            return all;
        }

        public override int cs_size() { return all != null ? all.Length : length; }

        public override Stream cs_stream()
        {
            Stream live = stream;
            if (live != null)
                given = true;
            stream = null;
            return live;
        }

        // the client is about to send again: what nobody has read yet goes to memory, and the connection is free
        public void cs_settle()
        {
            if (stream != null)
                cs_bytes();
        }

        // (nobody wants it: a short one is read all the same, so that the connection can stay)
        public override void Dispose()
        {
            if (stream != null && length >= 0 && length <= 512)
                cs_bytes();
            else if (stream != null)
                stream.Close();
            stream = null;
        }
    }

    public class HttpRequestMessage : IDisposable
    {
        HttpRequestHeaders headers;

        public HttpMethod Method { get; set; }
        public Uri RequestUri { get; set; }
        public HttpContent Content { get; set; }
        public HttpRequestHeaders Headers => headers ??= new HttpRequestHeaders();

        public HttpRequestMessage() { Method = HttpMethod.Get; }

        public HttpRequestMessage(HttpMethod method, string requestUri)
        {
            Method = method ?? throw new ArgumentNullException("method");
            RequestUri = cs_Http.Address(requestUri);
        }

        public HttpRequestMessage(HttpMethod method, Uri requestUri)
        {
            Method = method ?? throw new ArgumentNullException("method");
            RequestUri = requestUri;
        }

        public void Dispose() { Content?.Dispose(); }
        public override string ToString() => "Method: " + Method + ", RequestUri: '" + RequestUri + "'";
    }

    public class HttpResponseMessage : IDisposable
    {
        public HttpStatusCode StatusCode { get; set; }
        public string ReasonPhrase { get; set; }
        public HttpContent Content { get; set; }
        public HttpRequestMessage RequestMessage { get; set; }
        public HttpResponseHeaders Headers { get; private set; }

        public cs_Flow cs_flow;         // what its body comes through,
        public bool cs_lasts;           // and whether the connection stays when that has ended

        public HttpResponseMessage() : this(HttpStatusCode.OK) { }

        public HttpResponseMessage(HttpStatusCode statusCode)
        {
            StatusCode = statusCode;
            Headers = new HttpResponseHeaders();
        }

        public bool IsSuccessStatusCode => (int)StatusCode >= 200 && (int)StatusCode <= 299;

        public HttpResponseMessage EnsureSuccessStatusCode()
        {
            if (!IsSuccessStatusCode)
                throw new HttpRequestException("Response status code does not indicate success: " + (int)StatusCode + " (" + ReasonPhrase + ").", null, StatusCode);
            return this;
        }

        public void Dispose() { Content?.Dispose(); }
        public override string ToString() => "StatusCode: " + (int)StatusCode + ", ReasonPhrase: '" + ReasonPhrase + "'";
    }

    // what the classes here share
    public static class cs_Http
    {
        [DllImport("libc")] public static extern string cs_fdhead(short fd, char[] room);
        [DllImport("libc")] public static extern int cs_chunk(short fd, byte which);
        [DllImport("libc")] public static extern string cs_utf8(byte[] bytes);
        [DllImport("libc")] public static extern string cs_fromchars(byte[] bytes);
        [DllImport("libc")] public static extern short cs_writeat(short fd, string text, ushort at, ushort count);
        [DllImport("libc")] public static extern short cs_errno();

        // Where the head of an answer is put together: 512 characters, taken once and kept, so that the
        // heap is not cut up by a block of that size for every answer. Headers beyond that are dropped.
        static char[] work;
        public static char[] Room() => work ??= new char[512];

        // a string that may be an address in full, or one to put behind a client's BaseAddress
        public static Uri Address(string text) => text == null ? null : new Uri(text, UriKind.RelativeOrAbsolute);

        // does a text begin with these characters, whatever their capitals?
        public static bool Starts(string text, string with)
            => text.Length >= with.Length && text.Substring(0, with.Length).Equals(with, StringComparison.OrdinalIgnoreCase);

        public static string Charset(string contentType)
        {
            if (contentType == null)
                return "";
            int at = contentType.ToLower().IndexOf("charset=");
            return at < 0 ? "" : contentType.Substring(at + 8).Replace("\"", "").Trim().ToLower();
        }

        // what is left of a stream: so many bytes, or with -1 all that comes until it ends
        public static byte[] Rest(Stream from, int length)
        {
            if (length >= 0)
            {
                var all = new byte[length];
                int got = 0, n;
                while (got < length && (n = from.Read(all, got, length - got)) > 0)
                    got += n;
                if (got < length)
                    throw new HttpRequestException("The response ended prematurely, with at least " + (length - got) + " additional bytes expected.");
                return all;
            }
            var room = new byte[256];
            int have = 0, more;
            while ((more = from.Read(room, have, room.Length - have)) > 0)
            {
                have += more;
                if (have == room.Length)
                    Array.Resize(ref room, have * 2);
            }
            if (have != room.Length)
                Array.Resize(ref room, have);
            return room;
        }

        // a read that waited too long: what .NET throws when a client's Timeout runs out
        public static Exception Slow(Exception e, int milliseconds)
        {
            if (e.InnerException is SocketException s && s.ErrorCode == 42)
                return new TaskCanceledException("The request was canceled due to the configured HttpClient.Timeout of "
                                                 + milliseconds / 1000 + " seconds elapsing.", new TimeoutException("The operation was canceled.", e));
            return e;
        }
    }

    public class HttpClient : IDisposable
    {
        // For the tests, which have no network: what stands in for a connection. cs_wire gives, for an
        // address, the stream the answer is read from (a file with what a server would say), and what
        // the client sends goes to cs_sent.
        public static Func<Uri, NetworkStream> cs_wire;
        public static NetworkStream cs_sent;

        HttpRequestHeaders defaults;
        cs_Body open;                   // the body of the last answer, while it is still on its connection
        NetworkStream idle;             // the connection of the request before, if it can take another,
        string idleTo;                  // and to which server
        bool gone;                      // disposed of: no connection is kept

        Uri home;
        TimeSpan patience;
        bool started;                   // (as in .NET: what a client is set to is fixed once it has sent a request)

        public Uri BaseAddress
        {
            get => home;
            set { Fresh(); home = value; }
        }

        // how long a request may take: its connection, and each wait for a piece of the answer
        public TimeSpan Timeout
        {
            get => patience;
            set { Fresh(); patience = value; }
        }

        void Fresh()
        {
            if (started)
                throw new InvalidOperationException("This instance has already started one or more requests. Properties can only be modified before sending the first request.");
        }

        public HttpRequestHeaders DefaultRequestHeaders => defaults ??= new HttpRequestHeaders();

        public HttpClient()
        {
            patience = TimeSpan.FromSeconds(100);
            cs_Http.Room();             // (taken now, while the heap is in one piece)
        }

        public void Dispose()
        {
            gone = true;
            if (open != null)
                open.Dispose();
            open = null;
            if (idle != null)
                idle.Close();
            idle = null;
        }

        // an answer has been read to its end: its connection is free
        public void cs_back(NetworkStream line, string to)
        {
            if (gone || idle != null)
            {
                line.Close();
                return;
            }
            idle = line;
            idleTo = to;
        }

        // the connection that is kept, if it leads there and is still good
        NetworkStream Kept(string to)
        {
            NetworkStream line = idle;
            idle = null;
            if (line == null)
                return null;
            short fd = line.cs_handle();
            if (idleTo == to && cs_Net.sockavail(fd) <= 0 && cs_Net.ioctl(fd, 0, 0) <= 0)
                return line;            // (else the server has closed it, or says what nobody has asked)
            line.Close();
            return null;
        }

        static NetworkStream Connect(Uri address, int wait)
        {
            if (cs_wire != null)
                return cs_wire(address);
            var connection = new TcpClient();
            connection.cs_connect(address.Host, address.Port, wait);
            return connection.GetStream();
        }

        // ---- the requests, as .NET names them
        public Task<HttpResponseMessage> GetAsync(string requestUri) => Task.FromResult(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, -1));
        public Task<HttpResponseMessage> GetAsync(Uri requestUri) => Task.FromResult(Go(HttpMethod.Get, requestUri, null, -1));

        public Task<HttpResponseMessage> GetAsync(string requestUri, CancellationToken cancellationToken)
            => Task.FromResult(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, cancellationToken.cs_left()));

        // (the body is fetched when it is asked for either way: see the top of the file)
        public Task<HttpResponseMessage> GetAsync(string requestUri, HttpCompletionOption completionOption)
            => Task.FromResult(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, -1));

        public Task<string> GetStringAsync(string requestUri) => Task.FromResult(Text(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, -1)));
        public Task<string> GetStringAsync(Uri requestUri) => Task.FromResult(Text(Go(HttpMethod.Get, requestUri, null, -1)));

        public Task<string> GetStringAsync(string requestUri, CancellationToken cancellationToken)
            => Task.FromResult(Text(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, cancellationToken.cs_left())));

        public Task<byte[]> GetByteArrayAsync(string requestUri) => Task.FromResult(Good(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, -1)).Content.cs_bytes());
        public Task<byte[]> GetByteArrayAsync(Uri requestUri) => Task.FromResult(Good(Go(HttpMethod.Get, requestUri, null, -1)).Content.cs_bytes());

        // the body as it comes over the connection: for what does not fit in memory
        public Task<Stream> GetStreamAsync(string requestUri) => Task.FromResult(Good(Go(HttpMethod.Get, cs_Http.Address(requestUri), null, -1)).Content.cs_stream());
        public Task<Stream> GetStreamAsync(Uri requestUri) => Task.FromResult(Good(Go(HttpMethod.Get, requestUri, null, -1)).Content.cs_stream());

        public Task<HttpResponseMessage> PostAsync(string requestUri, HttpContent content) => Task.FromResult(Go(HttpMethod.Post, cs_Http.Address(requestUri), content, -1));
        public Task<HttpResponseMessage> PostAsync(Uri requestUri, HttpContent content) => Task.FromResult(Go(HttpMethod.Post, requestUri, content, -1));

        public Task<HttpResponseMessage> PostAsync(string requestUri, HttpContent content, CancellationToken cancellationToken)
            => Task.FromResult(Go(HttpMethod.Post, cs_Http.Address(requestUri), content, cancellationToken.cs_left()));

        public Task<HttpResponseMessage> PutAsync(string requestUri, HttpContent content) => Task.FromResult(Go(HttpMethod.Put, cs_Http.Address(requestUri), content, -1));
        public Task<HttpResponseMessage> PutAsync(Uri requestUri, HttpContent content) => Task.FromResult(Go(HttpMethod.Put, requestUri, content, -1));
        public Task<HttpResponseMessage> DeleteAsync(string requestUri) => Task.FromResult(Go(HttpMethod.Delete, cs_Http.Address(requestUri), null, -1));
        public Task<HttpResponseMessage> DeleteAsync(Uri requestUri) => Task.FromResult(Go(HttpMethod.Delete, requestUri, null, -1));

        public Task<HttpResponseMessage> SendAsync(HttpRequestMessage request) => Task.FromResult(Send(request));

        public Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, CancellationToken cancellationToken)
            => Task.FromResult(Send(request, cancellationToken));

        public Task<HttpResponseMessage> SendAsync(HttpRequestMessage request, HttpCompletionOption completionOption)
            => Task.FromResult(Send(request));

        public HttpResponseMessage Send(HttpRequestMessage request)
        {
            if (request == null)
                throw new ArgumentNullException("request");
            return Go(request.Method, request.RequestUri, request, -1);
        }

        public HttpResponseMessage Send(HttpRequestMessage request, CancellationToken cancellationToken)
        {
            if (request == null)
                throw new ArgumentNullException("request");
            return Go(request.Method, request.RequestUri, request, cancellationToken.cs_left());
        }

        static HttpResponseMessage Good(HttpResponseMessage answer)
        {
            if (!answer.IsSuccessStatusCode)
            {
                answer.Dispose();
                answer.EnsureSuccessStatusCode();
            }
            return answer;
        }

        static string Text(HttpResponseMessage answer) => Good(answer).Content.ReadAsStringAsync().Result;

        HttpResponseMessage Go(HttpMethod method, Uri address, HttpContent content, int left)
        {
            var request = new HttpRequestMessage(method, address);
            request.Content = content;
            return Go(method, address, request, left);
        }

        // ---- one request: connect, send, read the headers, follow where the server points
        // left: the milliseconds a token leaves for it (-1: none), beside the client's Timeout
        HttpResponseMessage Go(HttpMethod method, Uri address, HttpRequestMessage request, int left)
        {
            if (left == 0)
                throw new TaskCanceledException("The operation was canceled.");
            started = true;
            if (address == null && BaseAddress == null)
                throw new InvalidOperationException("An invalid request URI was provided. Either the request URI must be an absolute URI or BaseAddress must be set.");
            if (address == null)
                address = BaseAddress;
            else if (!address.IsAbsoluteUri)
            {
                if (BaseAddress == null)
                    throw new InvalidOperationException("An invalid request URI was provided. Either the request URI must be an absolute URI or BaseAddress must be set.");
                address = new Uri(BaseAddress, address);
            }
            if (open != null)
                open.cs_settle();
            open = null;
            int wait = Timeout.cs_ms();
            bool token = left >= 0 && (wait < 0 || left < wait);        // whose limit is the shorter one
            if (token)
                wait = left;
            HttpContent body = request.Content;
            for (int hop = 0; ; )
            {
                if (address.Scheme == "https")
                    throw new HttpRequestException("https is not possible here: there is no TLS on this machine (" + address + "). An http:// address works.");
                if (address.Scheme != "http")
                    throw new NotSupportedException("The '" + address.Scheme + "' scheme is not supported.");
                NetworkStream stream = Kept(address.Authority);
                bool kept = stream != null;
                HttpResponseMessage answer;
                try
                {
                    stream ??= Connect(address, wait);
                    stream.WriteTimeout = wait < 0 ? -1 : wait;
                    Ask(cs_wire != null ? cs_sent : stream, method, address, request, body);
                    answer = cs_answer(stream, method == HttpMethod.Head, wait);
                }
                catch (SocketException e)               // (no connection)
                {
                    if (e.ErrorCode == 42 && wait >= 0)
                        throw Late(e, token);
                    throw new HttpRequestException(e.Message + " (" + address.Authority + ")", e);
                }
                catch (IOException e)
                {
                    stream.Close();
                    if (e.InnerException is SocketException s && s.ErrorCode == 42)
                        throw Late(e, token);
                    if (kept && (body == null || body.cs_again()))
                        continue;                           // the server had given it up: once more, over a new one
                    throw new HttpRequestException("An error occurred while sending the request.", e);
                }
                answer.RequestMessage = request;
                request.RequestUri = address;
                int code = (int)answer.StatusCode;
                string to = answer.Headers.cs_first("Location");
                if (to != null && hop < 10 && (code == 301 || code == 302 || code == 303 || code == 307 || code == 308))
                {
                    answer.cs_flow.cs_owner(answer.cs_lasts ? this : null, address.Authority);
                    answer.Dispose();                       // the server points elsewhere: ask there
                    hop++;
                    address = new Uri(address, to);
                    if (code == 303 || ((code == 301 || code == 302) && method == HttpMethod.Post))
                    {
                        method = HttpMethod.Get;            // (as .NET and every browser do)
                        body = null;
                    }
                    continue;
                }
                open = (cs_Body)answer.Content;
                answer.cs_flow.cs_owner(answer.cs_lasts ? this : null, address.Authority);
                return answer;
            }
        }

        Exception Late(Exception e, bool token)
        {
            if (token)
                return new TaskCanceledException("The operation was canceled.", e);
            return new TaskCanceledException("The request was canceled due to the configured HttpClient.Timeout of "
                                             + Timeout.cs_ms() / 1000 + " seconds elapsing.", new TimeoutException("The operation was canceled.", e));
        }

        // The request as it goes over the wire: a line at a time, so that no text of the whole of it
        // has to find room in a small heap.
        void Ask(NetworkStream stream, HttpMethod method, Uri address, HttpRequestMessage request, HttpContent body)
        {
            short fd = stream.cs_handle();
            Line(fd, method.Method.ToUpper() + " " + address.PathAndQuery + " HTTP/1.1");
            if (!request.Headers.Contains("Host") && !DefaultRequestHeaders.Contains("Host"))
                Line(fd, "Host: " + address.Authority);
            HttpRequestHeaders usual = DefaultRequestHeaders;
            for (int at = usual.cs_line(0); at >= 0; at = usual.cs_line(usual.cs_after(at)))
                if (!request.Headers.Contains(usual.cs_nameat(at)))
                    Line(fd, usual.cs_lineat(at));
            Lines(fd, request.Headers);
            int size = 0;
            if (body != null)
            {
                size = body.cs_size();
                if (size < 0)
                    size = body.cs_bytes().Length;          // (a stream that does not know its length: into memory first)
                body.Headers.cs_set("Content-Length", size.ToString());
                Lines(fd, body.Headers);
            }
            else if (method == HttpMethod.Post || method == HttpMethod.Put)
                Line(fd, "Content-Length: 0");
            Line(fd, "");
            if (body != null && size > 0)
                body.cs_send(stream);
        }

        static void Lines(short fd, HttpHeaders headers)
        {
            for (int at = headers.cs_line(0); at >= 0; at = headers.cs_line(headers.cs_after(at)))
                Line(fd, headers.cs_lineat(at));
        }

        static void Line(short fd, string text)
        {
            text += "\r\n";
            for (int sent = 0; sent < text.Length; )
            {
                short n = cs_Http.cs_writeat(fd, text, (ushort)sent, (ushort)(text.Length - sent));
                if (n <= 0)
                    throw new IOException("Unable to write data to the transport connection.", cs_Net.Fail());
                sent += n;
            }
        }

        // An answer as it comes over a connection: its first line and its headers, and behind them the
        // body, which stays on the connection for now. The runtime reads the head a byte at a time from
        // the system's descriptor, so that nothing of the body is taken with it.
        // nobody: the answer to a HEAD has no body; wait: the longest a read may wait (-1: for ever).
        public static HttpResponseMessage cs_answer(NetworkStream stream, bool nobody, int wait)
        {
            short fd = stream.cs_handle();
            cs_Net.Limit(fd, wait);
            string head;
            int first, end, code;
            do                                              // (100 Continue and its like: the answer is still to come)
            {
                head = cs_Http.cs_fdhead(fd, cs_Http.Room());
                bool late = head == null && cs_Http.cs_errno() == 42;
                if (late || head == null)
                    cs_Net.Limit(fd, -1);
                if (late)
                    throw new IOException("Unable to read data from the transport connection: Connection timed out.",
                                          new SocketException(42, "Connection timed out"));
                if (head == null)
                    throw new IOException("The response ended prematurely. (ResponseEnded)");
                // "HTTP/1.1 200 OK"
                first = head.IndexOf(' ');
                end = head.IndexOf('\n');
                code = 0;
                if (first < 0 || !head.StartsWith("HTTP/") || end < first + 4 || !int.TryParse(head.Substring(first + 1, 3), out code))
                    throw new HttpRequestException("The server returned an invalid or unrecognized response.");
            } while (code >= 100 && code < 200);
            cs_Net.Limit(fd, -1);
            var answer = new HttpResponseMessage((HttpStatusCode)code);
            answer.ReasonPhrase = end > first + 5 ? head.Substring(first + 5, end - first - 5) : "";
            string lines = head.Substring(end + 1);
            answer.Headers.cs_share(lines, 2);
            bool chunks = "chunked".Equals(answer.Headers.cs_first("Transfer-Encoding"), StringComparison.OrdinalIgnoreCase);
            string say = answer.Headers.cs_first("Connection") ?? "";
            var body = new cs_Body(wait);
            body.Headers.cs_share(lines, 1);
            int length = -1;
            string size = body.Headers.cs_first("Content-Length");
            if (size != null && !int.TryParse(size, out length))
                length = -1;
            if (nobody || code == 204 || code == 304)
            {
                chunks = false;
                length = 0;
            }
            answer.cs_flow = new cs_Flow(stream, length, chunks);
            body.cs_expect(answer.cs_flow, chunks ? -1 : length);
            answer.Content = body;
            // the connection stays when the server lets it (from HTTP/1.1 on unless it says otherwise) and one
            // can tell where the body ends
            answer.cs_lasts = (chunks || length >= 0) && (head.StartsWith("HTTP/1.0") ? say.Equals("keep-alive", StringComparison.OrdinalIgnoreCase)
                                                                                     : !say.Equals("close", StringComparison.OrdinalIgnoreCase));
            return answer;
        }
    }
}
