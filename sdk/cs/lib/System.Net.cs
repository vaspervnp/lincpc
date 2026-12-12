// System.Net.cs - a library of the SDK: connections over the network, under the names .NET gives them.
//
//     using System.Net.Sockets;        TcpClient, TcpListener, NetworkStream, SocketException, SocketError,
//                                      UdpClient (which the board cannot do: see there)
//     using System.Net;                IPAddress, IPEndPoint, Dns, HttpStatusCode
//
// lcs finds this file by the namespace a using line names, and compiles of it what the program uses.
// The network is the M4 Board's: without one, or with the network down, a connection fails with a
// SocketException. A connection is a descriptor of the system, so a StreamReader and a StreamWriter
// work over its NetworkStream as they do over a file.
//
// Time limits. A connection waits as long as it takes unless it is told otherwise: ReceiveTimeout and
// SendTimeout of a TcpClient, ReadTimeout and WriteTimeout of its stream (a read that ran out of time
// throws an IOException with a SocketException inside, SocketError.TimedOut), a CancellationToken with
// a time limit for ConnectAsync, ReadAsync and AcceptTcpClientAsync (OperationCanceledException), and
// TcpListener.Pending, which does not wait at all. Underneath are two limits the system keeps for a
// socket: one for connecting, accepting and reading (socktimeout of the C library, in fiftieths of a
// second) and one for writing (in steps of a third of a second). The system keeps them, so a
// StreamReader over the connection, which reads from the descriptor, is bound by them as well.
using System;
using System.IO;
using System.Runtime.InteropServices;
using System.Text;
using System.Threading;
using System.Threading.Tasks;

namespace System.Net
{
    // the C library's part (sdk/include/unistd.h)
    static class cs_Net
    {
        [DllImport("libc")] public static extern short socket(short type);
        [DllImport("libc")] public static extern short connect(short fd, byte[] address, short port);
        [DllImport("libc")] public static extern short bind(short fd, short port);
        [DllImport("libc")] public static extern short listen(short fd);
        [DllImport("libc")] public static extern short accept(short fd);
        [DllImport("libc")] public static extern short read(short fd, byte[] buffer, short count);
        [DllImport("libc")] public static extern short write(short fd, byte[] buffer, short count);
        [DllImport("libc")] public static extern short close(short fd);
        [DllImport("libc")] public static extern short resolve(string name, byte[] address);
        [DllImport("libc")] public static extern short netinfo(byte[] info);
        [DllImport("libc")] public static extern short socktimeout(short fd, ushort ticks);
        [DllImport("libc")] public static extern short ioctl(short fd, short request, short argument);
        [DllImport("libc")] public static extern short sockavail(short fd);
        [DllImport("libc")] public static extern short cs_readat(short fd, byte[] buffer, ushort at, ushort count);
        [DllImport("libc")] public static extern short cs_writeat(short fd, byte[] buffer, ushort at, ushort count);
        [DllImport("libc")] public static extern short cs_errno();

        // the system said no: what .NET would say
        public static System.Net.Sockets.SocketException Fail()
        {
            short e = cs_errno();
            string text = e == 41 ? "Connection refused"
                        : e == 42 ? "Connection timed out"
                        : e == 43 ? "No route to host"
                        : e == 40 ? "Network is down"
                        : e == 19 ? "There is no network: no M4 Board"
                        : e == 44 ? "Protocol not supported"
                        : e == 45 ? "Address already in use"
                        : e == 46 ? "Socket is not connected"
                        : e == 24 || e == 23 ? "Too many open files"
                        : "The network refused (error " + e + ")";
            return new System.Net.Sockets.SocketException(e, text);
        }

        // The longest that connect, accept and read may wait on a socket from now on, in milliseconds:
        // below 0 for ever, 0 not at all. The system counts in fiftieths of a second, where 1 is "not at
        // all" and 0 "no limit"; it never waits less than was asked, and 21 minutes at most.
        public static void Limit(short fd, int milliseconds)
        {
            int ticks = milliseconds < 0 ? 0 : milliseconds == 0 ? 1 : milliseconds / 20 + 2;
            socktimeout(fd, (ushort)(ticks > 65535 ? 65535 : ticks));
        }

        // the same for write: the system counts that in steps of 0.32 seconds, 81 seconds at most
        public static void WriteLimit(short fd, int milliseconds)
        {
            int steps = milliseconds < 0 ? 0 : milliseconds / 320 + 1;
            ioctl(fd, 17, (short)(steps > 255 ? 255 : steps));
        }
    }

    // what a web server answers with (the numbers of HTTP that have a name)
    public enum HttpStatusCode
    {
        Continue = 100, OK = 200, Created = 201, Accepted = 202, NoContent = 204, PartialContent = 206,
        MovedPermanently = 301, Found = 302, SeeOther = 303, NotModified = 304, TemporaryRedirect = 307, PermanentRedirect = 308,
        BadRequest = 400, Unauthorized = 401, Forbidden = 403, NotFound = 404, MethodNotAllowed = 405, RequestTimeout = 408,
        Conflict = 409, Gone = 410, LengthRequired = 411, RequestEntityTooLarge = 413, UnsupportedMediaType = 415,
        TooManyRequests = 429, InternalServerError = 500, NotImplemented = 501, BadGateway = 502, ServiceUnavailable = 503,
        GatewayTimeout = 504, HttpVersionNotSupported = 505
    }

    // an address of the network: four numbers
    public class IPAddress
    {
        byte[] bytes;

        public static readonly IPAddress Any = new IPAddress(new byte[] { 0, 0, 0, 0 });
        public static readonly IPAddress Loopback = new IPAddress(new byte[] { 127, 0, 0, 1 });
        public static readonly IPAddress None = new IPAddress(new byte[] { 255, 255, 255, 255 });

        public IPAddress(byte[] address)
        {
            if (address == null)
                throw new ArgumentNullException("address");
            if (address.Length != 4)
                throw new ArgumentException("An invalid IP address was specified.");
            bytes = new byte[4];
            for (int i = 0; i < 4; i++)
                bytes[i] = address[i];
        }

        public static bool TryParse(string text, out IPAddress address)
        {
            address = null;
            if (text == null)
                return false;
            string[] parts = text.Split('.');
            if (parts.Length != 4)
                return false;
            var b = new byte[4];
            for (int i = 0; i < 4; i++)
            {
                string p = parts[i];
                if (p.Length == 0 || p.Length > 3)
                    return false;
                int n = 0;
                foreach (char c in p)
                {
                    if (c < '0' || c > '9')
                        return false;
                    n = n * 10 + (c - '0');
                }
                if (n > 255)
                    return false;
                b[i] = (byte)n;
            }
            address = new IPAddress(b);
            return true;
        }

        public static IPAddress Parse(string text)
        {
            if (text == null)
                throw new ArgumentNullException("ipString");
            if (!TryParse(text, out IPAddress address))
                throw new FormatException("An invalid IP address was specified.");
            return address;
        }

        public byte[] GetAddressBytes()
        {
            var b = new byte[4];
            for (int i = 0; i < 4; i++)
                b[i] = bytes[i];
            return b;
        }

        public byte[] cs_bytes() { return bytes; }          // (for this library: no copy)

        public override string ToString() => bytes[0] + "." + bytes[1] + "." + bytes[2] + "." + bytes[3];

        public override bool Equals(object other)
        {
            var a = other as IPAddress;
            if (a == null)
                return false;
            for (int i = 0; i < 4; i++)
                if (a.bytes[i] != bytes[i])
                    return false;
            return true;
        }

        public override int GetHashCode() => (bytes[0] << 24) | (bytes[1] << 16) | (bytes[2] << 8) | bytes[3];
    }

    // an address and a port
    public class IPEndPoint
    {
        public IPAddress Address { get; set; }
        public int Port { get; set; }

        public IPEndPoint(IPAddress address, int port)
        {
            if (address == null)
                throw new ArgumentNullException("address");
            if (port < 0 || port > 65535)
                throw new ArgumentOutOfRangeException("port");
            Address = address;
            Port = port;
        }

        public override string ToString() => Address + ":" + Port;
    }

    // names of hosts: the name server the system knows is asked
    public static class Dns
    {
        public static IPAddress[] GetHostAddresses(string hostNameOrAddress)
        {
            if (hostNameOrAddress == null)
                throw new ArgumentNullException("hostNameOrAddress");
            if (IPAddress.TryParse(hostNameOrAddress, out IPAddress written))
                return new IPAddress[] { written };
            if (hostNameOrAddress == "localhost")
                return new IPAddress[] { IPAddress.Loopback };
            var b = new byte[4];
            if (cs_Net.resolve(hostNameOrAddress, b) != 0)
                throw new System.Net.Sockets.SocketException(cs_Net.cs_errno(), "No such host is known");
            return new IPAddress[] { new IPAddress(b) };
        }

        // the name this machine goes by on the network (the M4 Board's)
        public static string GetHostName()
        {
            var info = new byte[52];
            cs_Net.netinfo(info);
            var sb = new StringBuilder();
            for (int i = 35; i < 52 && info[i] != 0; i++)
                sb.Append((char)info[i]);
            return sb.ToString();
        }
    }
}

namespace System.Net.Sockets
{
    // what went wrong, as .NET numbers it
    public enum SocketError
    {
        SocketError = -1, Success = 0, TooManyOpenSockets = 10024, ProtocolNotSupported = 10043, AddressAlreadyInUse = 10048,
        NetworkDown = 10050, NotConnected = 10057, TimedOut = 10060, ConnectionRefused = 10061, HostUnreachable = 10065,
        HostNotFound = 11001
    }

    public class SocketException : SystemException
    {
        public int ErrorCode { get; private set; }          // the system's error number (sdk/include/lincpc.h)

        public SocketException(int errorCode, string message) : base(message) { ErrorCode = errorCode; }

        public SocketError SocketErrorCode
        {
            get
            {
                int e = ErrorCode;
                return e == 41 ? SocketError.ConnectionRefused
                     : e == 42 ? SocketError.TimedOut
                     : e == 43 ? (Message == "No such host is known" ? SocketError.HostNotFound : SocketError.HostUnreachable)
                     : e == 40 || e == 19 ? SocketError.NetworkDown
                     : e == 44 ? SocketError.ProtocolNotSupported
                     : e == 45 ? SocketError.AddressAlreadyInUse
                     : e == 46 ? SocketError.NotConnected
                     : e == 23 || e == 24 ? SocketError.TooManyOpenSockets
                     : e == 0 ? SocketError.Success : SocketError.SocketError;
            }
        }
    }

    // the bytes of a connection, both ways
    public class NetworkStream : Stream
    {
        short fd;
        bool owns;
        int reading = -1, writing = -1;     // the longest a read and a write may wait, in milliseconds (-1: for ever)

        public NetworkStream(short fd, bool ownsSocket)     // (a descriptor of the system where .NET has a Socket)
        {
            this.fd = fd;
            owns = ownsSocket;
        }

        public override short cs_handle() { return fd; }
        public override bool CanRead => fd >= 0;
        public override bool CanWrite => fd >= 0;
        public bool CanTimeout => true;

        // The system keeps both limits for the socket, so they hold for a StreamReader over this
        // stream too. A read that waited too long: IOException, with a SocketException inside it.
        public int ReadTimeout
        {
            get => reading;
            set
            {
                reading = Checked(value);
                if (fd >= 0)
                    cs_Net.Limit(fd, reading);
            }
        }

        public int WriteTimeout
        {
            get => writing;
            set
            {
                writing = Checked(value);
                if (fd >= 0)
                    cs_Net.WriteLimit(fd, writing);
            }
        }

        static int Checked(int milliseconds)
        {
            if (milliseconds == 0 || milliseconds < -1)
                throw new ArgumentOutOfRangeException("value", "Timeout can be only be set to 'System.Threading.Timeout.Infinite' or a value > 0.");
            return milliseconds;
        }

        // (for TcpClient, which has told the system already: what ReadTimeout and WriteTimeout say)
        public void cs_note(int read, int write)
        {
            reading = read;
            writing = write;
        }

        // With a token that has a time limit, what is left of it is the longest the read waits:
        // OperationCanceledException if nothing came by then. (Through a variable of type Stream it
        // is Stream's ReadAsync, which looks at the token before the read and not during it.)
        public new Task<int> ReadAsync(byte[] buffer, int offset, int count, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            int left = cancellationToken.cs_left();
            if (left < 0)
                return Task.FromResult(Read(buffer, offset, count));
            Open();
            cs_Net.Limit(fd, left);
            try
            {
                return Task.FromResult(Read(buffer, offset, count));
            }
            catch (IOException) when (cancellationToken.IsCancellationRequested)
            {
                throw new OperationCanceledException();
            }
            finally
            {
                if (fd >= 0)
                    cs_Net.Limit(fd, reading);
            }
        }

        public new ValueTask<int> ReadAsync(byte[] buffer, CancellationToken cancellationToken)
            => ReadAsync(buffer, 0, buffer.Length, cancellationToken);

        // bytes have come and wait to be read
        public bool DataAvailable
        {
            get
            {
                Open();
                return cs_Net.sockavail(fd) > 0;
            }
        }

        // Waits for bytes; 0 says that the other side has closed.
        public override int Read(byte[] buffer, int offset, int count)
        {
            Check(buffer, offset, count);
            if (count == 0)
                return 0;
            short n = cs_Net.cs_readat(fd, buffer, (ushort)offset, (ushort)(count > 4096 ? 4096 : count));
            if (n < 0)
                cs_failed();
            return n;
        }

        // a read of this connection failed: why (a StreamReader over it asks the same)
        public override void cs_failed()
        {
            SocketException e = cs_Net.Fail();
            throw new IOException("Unable to read data from the transport connection: " + e.Message + ".", e);
        }

        public override void Write(byte[] buffer, int offset, int count)
        {
            Check(buffer, offset, count);
            while (count > 0)
            {
                short n = cs_Net.cs_writeat(fd, buffer, (ushort)offset, (ushort)(count > 4096 ? 4096 : count));
                if (n <= 0)
                {
                    SocketException e = cs_Net.Fail();
                    throw new IOException("Unable to write data to the transport connection: " + e.Message + ".", e);
                }
                offset += n;
                count -= n;
            }
        }

        void Check(byte[] buffer, int offset, int count)
        {
            if (buffer == null)
                throw new ArgumentNullException("buffer");
            if (offset < 0 || count < 0 || offset + count > buffer.Length)
                throw new ArgumentOutOfRangeException("count");
            Open();
        }

        void Open()
        {
            if (fd < 0)
                throw new ObjectDisposedException("System.Net.Sockets.NetworkStream");
        }

        public override void Flush() { }            // (nothing is held back: what is written goes out)

        public override void Close()
        {
            if (fd >= 0 && owns)
                cs_Net.close(fd);
            fd = -1;
        }
    }

    // a connection to a server
    public class TcpClient : IDisposable
    {
        short fd = -1;
        NetworkStream stream;
        int receive, send;                  // time limits as .NET counts them: milliseconds, 0 for none
        Action limits;                      // what tells the system about them, once one is set (a connection
                                            // without limits carries nothing of all that)

        public TcpClient() { }

        public TcpClient(string hostname, int port) { Connect(hostname, port); }

        public void cs_take(short connected) { fd = connected; }    // (for TcpListener: a client that called)

        // (for HttpClient) connect, waiting no longer than so many milliseconds (-1: as long as the system does)
        public void cs_connect(string host, int port, int milliseconds) { Join(Dns.GetHostAddresses(host)[0], port, milliseconds); }

        public bool Connected => fd >= 0 && (stream == null || stream.cs_handle() >= 0);

        // bytes that have come and wait to be read
        public int Available => Connected ? cs_Net.sockavail(fd) : 0;

        // the longest a read, and a write, of this connection waits: milliseconds, 0 for ever
        public int ReceiveTimeout
        {
            get => receive;
            set
            {
                receive = Checked(value);
                limits ??= Limits;
                limits();
            }
        }

        public int SendTimeout
        {
            get => send;
            set
            {
                send = Checked(value);
                limits ??= Limits;
                limits();
            }
        }

        void Limits()                       // the system keeps them with the socket, once there is one
        {
            if (fd >= 0)
            {
                cs_Net.Limit(fd, receive == 0 ? -1 : receive);
                cs_Net.WriteLimit(fd, send == 0 ? -1 : send);
            }
            if (stream != null)
                stream.cs_note(receive == 0 ? -1 : receive, send == 0 ? -1 : send);
        }

        static int Checked(int milliseconds)
        {
            if (milliseconds < -1)
                throw new ArgumentOutOfRangeException("value");
            return milliseconds < 0 ? 0 : milliseconds;
        }

        public void Connect(string hostname, int port)
        {
            if (hostname == null)
                throw new ArgumentNullException("hostname");
            Join(Dns.GetHostAddresses(hostname)[0], port);
        }

        public void Connect(IPAddress address, int port) { Join(address, port); }

        // (one thread: the connection is there when these come back)
        public Task ConnectAsync(string host, int port) { Connect(host, port); return Task.CompletedTask; }
        public Task ConnectAsync(IPAddress address, int port) { Join(address, port); return Task.CompletedTask; }

        // With a token that has a time limit, the connection gets what is left of it and no more:
        // OperationCanceledException if that runs out. (The name server has a limit of its own, 10 s.)
        public ValueTask ConnectAsync(string host, int port, CancellationToken cancellationToken)
        {
            if (host == null)
                throw new ArgumentNullException("host");
            cancellationToken.ThrowIfCancellationRequested();
            return ConnectAsync(Dns.GetHostAddresses(host)[0], port, cancellationToken);
        }

        public ValueTask ConnectAsync(IPAddress address, int port, CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            try
            {
                Join(address, port, cancellationToken.cs_left());
            }
            catch (SocketException e) when (e.ErrorCode == 42 && cancellationToken.CanBeCanceled)
            {
                throw new OperationCanceledException();
            }
            return Task.CompletedTask;
        }

        // a socket for a connection to that address, after the checks .NET makes
        short Socket(IPAddress address, int port)
        {
            if (address == null)
                throw new ArgumentNullException("address");
            if (port < 0 || port > 65535)
                throw new ArgumentOutOfRangeException("port");
            if (fd >= 0)
                throw new SocketException(0, "A connect request was made on an already connected socket.");
            short s = cs_Net.socket(1);
            if (s < 0)
                throw cs_Net.Fail();
            return s;
        }

        void Joined(short s, short answer)
        {
            if (answer != 0)
            {
                SocketException e = cs_Net.Fail();
                cs_Net.close(s);
                throw e;
            }
            fd = s;
            if (limits != null)
                limits();
        }

        // connect, waiting as long as the system does (10 seconds)
        void Join(IPAddress address, int port)
        {
            short s = Socket(address, port);
            Joined(s, cs_Net.connect(s, address.cs_bytes(), (short)port));
        }

        // the same, waiting no longer than so many milliseconds (-1: as above)
        void Join(IPAddress address, int port, int milliseconds)
        {
            short s = Socket(address, port);
            if (milliseconds >= 0)
                cs_Net.Limit(s, milliseconds);
            short answer = cs_Net.connect(s, address.cs_bytes(), (short)port);
            if (milliseconds >= 0 && answer == 0)
                cs_Net.Limit(s, -1);
            Joined(s, answer);
        }

        public NetworkStream GetStream()
        {
            if (fd < 0)
                throw new InvalidOperationException("The operation is not allowed on non-connected sockets.");
            if (stream == null)
            {
                stream = new NetworkStream(fd, true);       // (closing the stream closes the connection)
                stream.cs_note(receive == 0 ? -1 : receive, send == 0 ? -1 : send);
            }
            return stream;
        }

        public void Close()
        {
            if (stream != null)
                stream.Close();
            else if (fd >= 0)
                cs_Net.close(fd);
            fd = -1;
        }

        public void Dispose() { Close(); }
    }

    // A server: waits for clients on a port. The M4 Board turns the socket that listens into the
    // connection, so there is a new one behind every client that was accepted; a second client that
    // calls before the program is back in AcceptTcpClient is refused.
    public class TcpListener
    {
        int port;
        short fd = -1;
        short ready = -1;               // a client that Pending found: the next Accept takes it
        bool started;

        public TcpListener(IPAddress localaddr, int port)
        {
            if (localaddr == null)
                throw new ArgumentNullException("localaddr");
            if (port < 0 || port > 65535)
                throw new ArgumentOutOfRangeException("port");
            this.port = port;
        }

        void Listen()
        {
            short s = cs_Net.socket(1);
            if (s < 0)
                throw cs_Net.Fail();
            if (cs_Net.bind(s, (short)port) != 0 || cs_Net.listen(s) != 0)
            {
                SocketException e = cs_Net.Fail();
                cs_Net.close(s);
                throw e;
            }
            fd = s;
        }

        public void Start()
        {
            if (!started)
                Listen();
            started = true;
        }

        public void Stop()
        {
            if (fd >= 0)
                cs_Net.close(fd);
            if (ready >= 0)
                cs_Net.close(ready);
            fd = ready = -1;
            started = false;
        }

        // the connection of the next client, however long that takes
        short Next()
        {
            if (!started)
                throw new InvalidOperationException("Not listening. You must call the Start() method before calling this method.");
            if (ready >= 0)
            {
                short held = ready;
                ready = -1;
                return held;
            }
            if (fd < 0)
                Listen();
            short c = cs_Net.accept(fd);
            if (c < 0)
                throw cs_Net.Fail();
            fd = -1;                    // (the socket that listened is the connection now)
            return c;
        }

        // The same, waiting no longer than so many milliseconds (below 0: for ever); -1 if no client
        // came. A wait that ran out leaves the socket listening, and the next one goes on with it.
        short Next(int milliseconds)
        {
            if (milliseconds < 0 || ready >= 0)
                return Next();
            if (!started)
                throw new InvalidOperationException("Not listening. You must call the Start() method before calling this method.");
            if (fd < 0)
                Listen();
            cs_Net.Limit(fd, milliseconds);
            short c = cs_Net.accept(fd);
            cs_Net.Limit(fd, -1);
            if (c >= 0)
                fd = -1;
            else if (cs_Net.cs_errno() != 42)
                throw cs_Net.Fail();
            return c;
        }

        static TcpClient Client(short connection)
        {
            var client = new TcpClient();
            client.cs_take(connection);
            return client;
        }

        // Is a client there? Does not wait. The client it finds is the one the next Accept gives.
        public bool Pending()
        {
            if (ready < 0)
                ready = Next(0);
            return ready >= 0;
        }

        public TcpClient AcceptTcpClient() => Client(Next());

        public Task<TcpClient> AcceptTcpClientAsync() => Task.FromResult(Client(Next()));

        // with a token that has a time limit: OperationCanceledException if no client came by then
        public ValueTask<TcpClient> AcceptTcpClientAsync(CancellationToken cancellationToken)
        {
            cancellationToken.ThrowIfCancellationRequested();
            short c = Next(cancellationToken.cs_left());
            if (c < 0)
                throw new OperationCanceledException();
            return Task.FromResult(Client(c));
        }
    }

    // what ReceiveAsync of a UdpClient gives
    public class UdpReceiveResult
    {
        public byte[] Buffer { get; private set; }
        public IPEndPoint RemoteEndPoint { get; private set; }

        public UdpReceiveResult(byte[] buffer, IPEndPoint remoteEndPoint)
        {
            Buffer = buffer;
            RemoteEndPoint = remoteEndPoint;
        }
    }

    // Datagrams (UDP). The M4 Board's firmware makes connections (TCP) and looks up names, and that is
    // all it does: the system refuses a socket for datagrams, and so no UdpClient can be made here. The
    // class is in the library so that a program written with it compiles, asks the system, and says
    // what the answer was: a SocketException, SocketError.ProtocolNotSupported with a board and
    // NetworkDown without one. Nothing behind the constructors can run.
    public class UdpClient : IDisposable
    {
        public UdpClient() { Ask(); }
        public UdpClient(int port) { Ask(); }
        public UdpClient(string hostname, int port) { Ask(); }

        static SocketException No() => new SocketException(44, "Protocol not supported");

        static void Ask()
        {
            short s = cs_Net.socket(2);             // 2: a socket for datagrams
            if (s < 0)
                throw cs_Net.Fail();
            cs_Net.close(s);                        // (a system that has them, and a library that does not yet)
            throw No();
        }

        public int Available => throw No();
        public void Connect(string hostname, int port) { throw No(); }
        public void Connect(IPAddress addr, int port) { throw No(); }
        public int Send(byte[] dgram, int bytes) => throw No();
        public int Send(byte[] dgram, int bytes, string hostname, int port) => throw No();
        public int Send(byte[] dgram, int bytes, IPEndPoint endPoint) => throw No();
        public byte[] Receive(ref IPEndPoint remoteEP) => throw No();
        public Task<int> SendAsync(byte[] datagram, int bytes) => throw No();
        public Task<int> SendAsync(byte[] datagram, int bytes, string hostname, int port) => throw No();
        public Task<UdpReceiveResult> ReceiveAsync() => throw No();
        public void Close() { }
        public void Dispose() { }
    }
}
