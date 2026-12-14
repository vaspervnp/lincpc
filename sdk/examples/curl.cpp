// curl.cpp - curl for LinCPC: transfers to and from a web server, with the options and exit codes
// of Linux's curl, over plain HTTP (the M4 Board has no TLS: https:// is "(1) Protocol "https"
// not supported", as curl says of a protocol it was built without). Plan item 70.
//
//      curl http://example.com/                            the page on the terminal
//      curl -o page.html http://example.com/               into a file (-O: the name from the address)
//      curl -sSL -w '%{http_code}\n' example.com/a         silent, errors shown, redirects followed
//      curl -d 'name=cpc&x=1' http://host:8080/form        a POST (-d @file: the file's text)
//      curl -X PUT -T notes.txt http://host/notes.txt      an upload
//      curl -i -H 'Accept: text/plain' http://host/        the answer's head too, a header of one's own
//
//      on the PC:   tools/lcc.py sdk/examples/curl.cpp -o CURL --pages 40
//
// What it knows: -o -O -s -S -v -i -I -L --max-redirs -X -d --data-raw --data-binary --data-ascii
// --data-urlencode -G -H -A -e -u -T -f -w -D -m --connect-timeout -0 --http1.1 -k --compressed
// (these two change nothing here) --url -h -V, short options together (-sSL) and their argument
// joined (-ofile), several addresses with an -o or -O each. HTTP/1.1, an answer's body by its
// Content-Length, in chunks, or to the end of the connection. No progress meter, no cookies, no
// HTTPS, no IPv6. Exit codes as curl's: 1 protocol, 2 usage, 3 address, 6 host, 7 connection,
// 18 partial body, 22 -f and an HTTP error, 23 writing, 26 reading, 28 time, 47 redirects,
// 52 empty answer, 56 receiving.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

enum { MAXURL = 8, MAXHDR = 16, DATAMAX = 2048, URLLEN = 256 };
#define VERSION "curl 8.5.0 (z80-amstrad-lincpc) LinCPC\nProtocols: http\nFeatures: \n"

// ---- the options ----
char silent, showerr, verbose, include, headonly, follow, failhttp, getdata, http10;
const char *method, *agent, *referer, *userpw, *wfmt, *dumpname, *upload;
char agent_set;
long maxtime, conntime;                 // fiftieths of a second, 0: no limit
int maxredirs = 50;
const char *hdrs[MAXHDR];
int nhdr;
const char *urls[MAXURL], *outs[MAXURL];        // an output each: 0 stdout, "" -O, else a file
int nurl, nout;

char data[DATAMAX];                     // what -d and its kind send
int datalen;
char hasdata;
const char *datafile;                   // or a file sent as it is read: -d @file alone, or -T
char datakeep;                          // its line ends stay (--data-binary, -T)

// ---- one transfer ----
char url[URLLEN], host[64], path[URLLEN], auth[100];
unsigned port;                          // (1 - 65535: more than an int of 16 bits holds)
char addr[4];
int sock = -1, outfd = -1, dumpfd = -1;
long t0;                                // jiffies at the start
int code, redirs;
long got, hsize;                        // the body's bytes, the head's
char ctype[64], location[URLLEN];
char cur_method[16];
char cur_data;                          // the request carries the data

void say(int fd, const char *s) { write(fd, s, strlen(s)); }

void copyn(char *to, const char *from, int n)  // at most n characters, and a 0
{
    while (n-- > 0 && *from)
        *to++ = *from++;
    *to = 0;
}

void addn(char *to, const char *from, int size) // to + from, the whole within size bytes
{
    int n = strlen(to);
    copyn(to + n, from, size - 1 - n);
}

int has(const char *s, const char *part)        // is part in s?
{
    int n = strlen(part);
    for (; *s; s++)
        if (!memcmp(s, part, n))
            return 1;
    return 0;
}

char *ltoa(long v, char *p)             // v in digits at p, ended by a 0: where they end
{
    char d[12];
    int i = 0;
    if (v < 0) {
        *p++ = '-';
        v = -v;
    }
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (i)
        *p++ = d[--i];
    *p = 0;
    return p;
}

// An error as curl says it, "curl: (N) what", unless -s without -S; the number is the exit code.
int fail(int n, const char *what, const char *more)
{
    char num[8];
    if (!silent || showerr) {
        ltoa(n, num);
        say(2, "curl: (");
        say(2, num);
        say(2, ") ");
        say(2, what);
        if (more)
            say(2, more);
        say(2, "\n");
    }
    return n;
}

int usage(const char *opt, const char *what)    // curl: option -x: is unknown
{
    say(2, "curl: option ");
    say(2, opt);
    say(2, what);
    say(2, "\ncurl: try 'curl --help' for more information\n");
    return 2;
}

void help()
{
    say(1, "Usage: curl [options...] <url>\n"
           " -d, --data <data>          HTTP POST data (@file: from a file)\n"
           "     --data-binary <data>   the same, line ends kept\n"
           "     --data-raw <data>      the same, @ is no file\n"
           "     --data-urlencode <d>   the same, URL-encoded (name=value)\n"
           " -D, --dump-header <file>   write the received headers there\n"
           " -f, --fail                 fail with no output on HTTP errors (22)\n"
           " -G, --get                  put the data in the URL, with GET\n"
           " -H, --header <header>      a header of your own ('Name:' removes one)\n"
           " -i, --include              the response headers in the output\n"
           " -I, --head                 only the headers (HEAD)\n"
           " -L, --location             follow redirects (--max-redirs <n>)\n"
           " -m, --max-time <secs>      the longest the whole transfer may take\n"
           " -o, --output <file>        write to a file, not to stdout\n"
           " -O, --remote-name          write to a file named as the remote file\n"
           " -s, --silent               no error messages (-S: show them all the same)\n"
           " -T, --upload-file <file>   send a file (PUT)\n"
           " -u, --user <user:pass>     server user and password (Basic)\n"
           " -A, --user-agent <name>    the User-Agent to send\n"
           " -e, --referer <URL>        the Referer to send\n"
           " -v, --verbose              tell what is sent and received\n"
           " -w, --write-out <format>   %{http_code} %{size_download} %{url_effective} ...\n"
           " -X, --request <method>     the method to use\n"
           " -0, --http1.0              HTTP/1.0\n"
           " -V, --version              the version\n"
           "Only http:// (the M4 Board has no TLS).\n");
}

// ---- reading a file into the data (-d @file) ----
int add_data(const char *s, int kind)   // kind: 0 -d (CR LF of a file dropped), 1 --data-binary, 2 --data-raw
{
    int fd, n;
    char c;
    if (hasdata && datalen < DATAMAX)
        data[datalen++] = '&';
    hasdata = 1;
    if (kind == 2 || *s != '@') {
        n = strlen(s);
        if (datalen + n > DATAMAX)
            return fail(26, "the data is too long here: 2048 bytes at most (-T sends a file of any size)", 0);
        memcpy(data + datalen, s, n);
        datalen += n;
        return 0;
    }
    if (datalen == 0 && !datafile) {    // the only data: sent from the file as it is read, any size
        datafile = s + 1;
        datakeep = kind == 1;
        return 0;
    }
    fd = strcmp(s + 1, "-") ? open(s + 1, O_RDONLY, 0) : 0;
    if (fd < 0)
        return fail(26, "Failed to open/read local data from file/application", 0);
    while (read(fd, &c, 1) == 1)
        if (kind == 1 || (c != 13 && c != 10)) {
            if (datalen == DATAMAX)
                return fail(26, "the data is too long here: 2048 bytes at most (-T sends a file of any size)", 0);
            data[datalen++] = c;
        }
    if (fd)
        close(fd);
    return 0;
}

int hexdigit(int v) { return v < 10 ? '0' + v : 'A' + v - 10; }

int add_urlencoded(const char *s)       // --data-urlencode: "name=value" or "value"
{
    const char *eq = strchr(s, '=');
    int c;
    if (hasdata && datalen < DATAMAX)
        data[datalen++] = '&';
    hasdata = 1;
    if (eq) {
        while (s <= eq && datalen < DATAMAX)
            data[datalen++] = *s++;
    }
    for (; *s; s++) {
        c = *s & 255;
        if (datalen > DATAMAX - 3)
            return fail(26, "the data is too long here: 2048 bytes at most", 0);
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '.'
            || c == '_' || c == '~')
            data[datalen++] = c;
        else {
            data[datalen++] = '%';
            data[datalen++] = hexdigit(c >> 4);
            data[datalen++] = hexdigit(c & 15);
        }
    }
    return 0;
}

long seconds(const char *s)             // "2", "2.5": in fiftieths
{
    long v = atol(s) * 50;
    while (*s && *s != '.')
        s++;
    if (*s == '.' && s[1] >= '0' && s[1] <= '9')
        v += (s[1] - '0') * 5;
    return v;
}

// ---- the address: [http://][user:pass@]host[:port][/path][?query][#fragment] ----
const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void basic(const char *up, int n)       // "Basic " and user:pass in base 64, into auth
{
    char *o = auth;
    int i, v, k;
    strcpy(o, "Basic ");
    o += 6;
    for (i = 0; i < n && o < auth + 94; i += 3) {
        v = (up[i] & 255) << 8;
        k = i + 1 < n ? up[i + 1] & 255 : 0;
        *o++ = B64[(v >> 10) & 63];
        *o++ = B64[((v >> 4) & 48) | (k >> 4)];
        v = i + 2 < n ? up[i + 2] & 255 : 0;
        *o++ = i + 1 < n ? B64[((k & 15) << 2) | (v >> 6)] : '=';
        *o++ = i + 2 < n ? B64[v & 63] : '=';
    }
    *o = 0;
}

int parse_url(const char *u)            // into host, port, path: 0 or a curl error
{
    const char *p = u, *at, *end;
    char scheme[16];
    int i = 0;
    for (; *p && *p != ':' && *p != '/' && i < 15; p++)
        scheme[i++] = *p >= 'A' && *p <= 'Z' ? *p + 32 : *p;
    scheme[i] = 0;
    if (p[0] == ':' && p[1] == '/' && p[2] == '/') {
        if (strcmp(scheme, "http"))
            return 1;                   // (bad_scheme said so)
        p += 3;
    } else
        p = u;                          // no scheme: http, as curl guesses for a plain host
    end = p;
    while (*end && *end != '/' && *end != '?' && *end != '#')
        end++;
    for (at = end; at > p && at[-1] != '@'; at--)
        ;
    auth[0] = 0;
    if (at > p) {                       // user:pass@
        basic(p, at - p - 1);
        p = at;
    }
    if (userpw)
        basic(userpw, strlen(userpw));
    for (i = 0; p < end && *p != ':' && i < 63; p++)
        host[i++] = *p;
    host[i] = 0;
    port = 80;
    if (p < end && *p == ':') {
        long n = atol(p + 1);
        if (n <= 0 || n > 65535)
            return fail(3, "URL using bad/illegal format or missing URL", 0);
        port = n;
        p = end;
    }
    if (!host[0] || p != end)
        return fail(3, "URL using bad/illegal format or missing URL", 0);
    i = 0;
    if (*p != '/')
        path[i++] = '/';
    for (; *p && *p != '#' && i < URLLEN - 1; p++)
        path[i++] = *p;
    path[i] = 0;
    return 0;
}

int bad_scheme(const char *u)           // curl: (1) Protocol "https" not supported
{
    char s[20];
    int i = 0;
    for (; u[i] && u[i] != ':' && i < 15; i++)
        s[i] = u[i];
    s[i] = 0;
    if (u[i] != ':' || u[i + 1] != '/' || u[i + 2] != '/' || !strcmp(s, "http") || !strcmp(s, "HTTP"))
        return 0;
    if (!silent || showerr) {
        say(2, "curl: (1) Protocol \"");
        say(2, s);
        say(2, "\" not supported");
        if (!strcmp(s, "https"))
            say(2, " (the M4 Board has no TLS: use http://)");
        say(2, "\n");
    }
    return 1;
}

// ---- the connection ----
char rbuf[256];
int rn, rat;
char obuf[512];
int on;

int timed_out() { return maxtime && jiffies() - t0 > maxtime; }

int rbyte()                             // the next byte of the answer; -1 at its end, -3 out of time
{
    int n;
    while (rat == rn) {
        rat = 0;
        rn = 0;
        n = read(sock, rbuf, 256);
        if (n > 0)
            rn = n;
        else if (n < 0 && errno == ETIMEDOUT) {
            if (!maxtime || timed_out())
                return -3;
        } else
            return -1;
    }
    return rbuf[rat++] & 255;
}

int rline(char *line, int size)         // a line of the head, without its end; -1: none
{
    int len = 0, c;
    for (;;) {
        c = rbyte();
        if (c < 0)
            return len ? len : c == -3 ? -3 : -1;
        if (c == 10)
            break;
        if (c != 13 && len < size - 1)
            line[len++] = c;
    }
    line[len] = 0;
    return len;
}

int oflush()
{
    if (on && outfd >= 0 && write(outfd, obuf, on) != on) {
        on = 0;
        return -1;
    }
    on = 0;
    return 0;
}

int out(const char *p, int n)           // bytes for the output
{
    int k;
    while (n > 0) {
        k = 512 - on < n ? 512 - on : n;
        memcpy(obuf + on, p, k);
        on += k;
        p += k;
        n -= k;
        if (on == 512 && oflush() < 0)
            return -1;
    }
    return 0;
}

void send(const char *s)
{
    write(sock, s, strlen(s));
    if (verbose) {                      // "> " before each line
        while (*s) {
            const char *e = strchr(s, '\n');
            int n = e ? e - s + 1 : strlen(s);
            if (s[0] != '\r') {
                say(2, "> ");
                write(2, s, n);
            } else
                say(2, ">\n");
            s += n;
        }
    }
}

void sendh(const char *name, const char *value)        // "Name: value\r\n"
{
    char line[300];
    strcpy(line, name);
    strcat(line, ": ");
    addn(line, value, 296);
    strcat(line, "\r\n");
    send(line);
}

int custom(const char *name)            // the -H with this name, or -1
{
    int i, n = strlen(name), c, k;
    for (i = 0; i < nhdr; i++) {
        for (k = 0; k < n; k++) {
            c = hdrs[i][k];
            if (c >= 'A' && c <= 'Z')
                c += 32;
            if (c != name[k])
                break;
        }
        if (k == n && (hdrs[i][n] == ':' || hdrs[i][n] == ';'))
            return i;
    }
    return -1;
}

void send_custom(int i)                 // -H "Name: value"; "Name:" alone is no header, "Name;" an empty one
{
    const char *h = hdrs[i], *c = h;
    char line[300];
    while (*c && *c != ':' && *c != ';')
        c++;
    if (*c == ';') {
        if (c[1])
            return;
        copyn(line, h, c - h < 290 ? c - h : 290);
        strcat(line, ":\r\n");
        send(line);
        return;
    }
    if (!*c)
        return;
    c++;
    while (*c == ' ')
        c++;
    if (!*c)
        return;
    copyn(line, h, 290);
    strcat(line, "\r\n");
    send(line);
}

long data_length()                      // of the body to send
{
    struct stat st;
    long n;
    int fd;
    char buf[64];
    int k, i;
    if (!datafile)
        return datalen;
    if (stat(datafile, &st) < 0)
        return -1;
    n = ((long)st.st_sizehi << 16) + st.st_size;
    if (datakeep)
        return n;
    fd = open(datafile, O_RDONLY, 0);   // -d @file: its CR and LF are not sent
    if (fd < 0)
        return -1;
    while ((k = read(fd, buf, 64)) > 0)
        for (i = 0; i < k; i++)
            if (buf[i] == 13 || buf[i] == 10)
                n--;
    close(fd);
    return n;
}

int send_body()
{
    char buf[128];
    int fd, k, i, j;
    if (!datafile) {
        write(sock, data, datalen);
        return 0;
    }
    fd = open(datafile, O_RDONLY, 0);
    if (fd < 0)
        return fail(26, "Failed to open/read local data from file/application", 0);
    while ((k = read(fd, buf, 128)) > 0) {
        if (!datakeep) {
            for (i = j = 0; i < k; i++)
                if (buf[i] != 13 && buf[i] != 10)
                    buf[j++] = buf[i];
            k = j;
        }
        if (write(sock, buf, k) != k) {
            close(fd);
            return fail(55, "Failed sending data to the peer", 0);
        }
    }
    close(fd);
    return 0;
}

int connect_to()
{
    const char *p;
    char num[8];
    int i;
    char ni[52];
    if (netinfo(ni) < 0 || (ni[0] & 3) != 3)    // an M4 Board, and its network up
        return fail(7, "Couldn't connect to server: no network (an M4 Board is needed)", 0);
    for (p = host; *p && ((*p >= '0' && *p <= '9') || *p == '.'); p++)
        ;
    if (!*p) {                          // a.b.c.d
        p = host;
        for (i = 0; i < 4; i++) {
            addr[i] = atoi(p);
            while (*p && *p != '.')
                p++;
            if (*p)
                p++;
        }
    } else if (resolve(host, addr) < 0)
        return errno == ENETDOWN ? fail(7, "Couldn't connect to server: no network (an M4 Board is needed)", 0)
            : fail(6, "Could not resolve host: ", host);
    sock = socket(SOCK_STREAM);
    if (sock < 0)
        return fail(7, "Couldn't connect to server: no network (an M4 Board is needed)", 0);
    if (conntime)
        socktimeout(sock, conntime > 60000 ? 60000 : conntime);
    if (connect(sock, addr, port) < 0) {
        ltoa(port, num);
        if (errno == ETIMEDOUT)
            return fail(28, "Failed to connect: the time ran out (port ", num);
        if (!silent || showerr) {
            say(2, "curl: (7) Failed to connect to ");
            say(2, host);
            say(2, " port ");
            say(2, num);
            say(2, ": Couldn't connect to server\n");
        }
        return 7;
    }
    socktimeout(sock, maxtime ? 25 : 1500);     // a read waits half a second at most when time counts
    if (verbose) {
        say(2, "* Connected to ");
        say(2, host);
        say(2, " (");
        for (i = 0; i < 4; i++) {
            ltoa(addr[i] & 255, num);
            say(2, num);
            if (i < 3)
                say(2, ".");
        }
        say(2, ") port ");
        ltoa(port, num);
        say(2, num);
        say(2, "\n");
    }
    return 0;
}

int request()
{
    char line[URLLEN + 40], num[12], hostport[72];
    long len = 0;
    int r;
    strcpy(line, cur_method);
    strcat(line, " ");
    strcat(line, path);
    strcat(line, http10 ? " HTTP/1.0\r\n" : " HTTP/1.1\r\n");
    send(line);
    strcpy(hostport, host);
    if (port != 80) {
        strcat(hostport, ":");
        ltoa(port, num);
        strcat(hostport, num);
    }
    if (custom("host") < 0)
        sendh("Host", hostport);
    if (auth[0] && custom("authorization") < 0)
        sendh("Authorization", auth);
    if (custom("user-agent") < 0 && !(agent_set && !agent[0]))
        sendh("User-Agent", agent_set ? agent : "curl/8.5.0");
    if (referer && custom("referer") < 0)
        sendh("Referer", referer);
    if (custom("accept") < 0)
        sendh("Accept", "*/*");
    if (cur_data) {
        len = data_length();
        if (len < 0)
            return fail(26, "Failed to open/read local data from file/application", 0);
        if (custom("content-length") < 0) {
            ltoa(len, num);
            sendh("Content-Length", num);
        }
        if (!upload && custom("content-type") < 0)
            sendh("Content-Type", "application/x-www-form-urlencoded");
    }
    for (r = 0; r < nhdr; r++)
        send_custom(r);
    send("\r\n");
    if (cur_data && (r = send_body()) != 0)
        return r;
    return 0;
}

// The head of the answer: the status, and what the body is. -i, -v and -D see its lines.
long blen;                              // the body's Content-Length, -1: not said
char chunked;

void head_line(const char *line, int show)
{
    int n = strlen(line);
    hsize += n + 2;
    if (show && out(line, n) == 0)
        out("\r\n", 2);
    if (verbose) {
        say(2, "< ");
        say(2, line);
        say(2, "\n");
    }
    if (dumpfd >= 0) {
        write(dumpfd, line, n);
        write(dumpfd, "\r\n", 2);
    }
}

int is(const char *line, const char *name)
{
    int c;
    while (*name) {
        c = *line++;
        if (c >= 'A' && c <= 'Z')
            c += 32;
        if (c != *name++)
            return 0;
    }
    return 1;
}

const char *value(const char *line)     // after the colon and the blanks
{
    while (*line && *line != ':')
        line++;
    if (*line)
        line++;
    while (*line == ' ')
        line++;
    return line;
}

int read_head(int show)
{
    char line[URLLEN + 20];
    int n;
    n = rline(line, sizeof line);
    if (n == -3)
        return fail(28, "Operation timed out", 0);
    if (n < 0)
        return fail(52, "Empty reply from server", 0);
    if (n < 12 || memcmp(line, "HTTP/1.", 7))
        return fail(8, "Weird server reply", 0);
    code = atoi(line + 9);
    head_line(line, show);
    blen = -1;
    chunked = 0;
    ctype[0] = 0;
    location[0] = 0;
    while ((n = rline(line, sizeof line)) > 0) {
        head_line(line, show);
        if (is(line, "content-length:"))
            blen = atol(value(line));
        else if (is(line, "transfer-encoding:") && is(value(line), "chunked"))
            chunked = 1;
        else if (is(line, "content-type:"))
            copyn(ctype, value(line), 63);
        else if (is(line, "location:"))
            copyn(location, value(line), URLLEN - 1);
    }
    if (n == -3)
        return fail(28, "Operation timed out", 0);
    head_line("", show);
    if (code < 200 && code >= 100)      // 100 Continue: the real answer follows
        return read_head(show);
    return 0;
}

// The body, to the output if keep: by its length, in chunks, or to the end.
int body(int keep)
{
    char buf[128];
    long left = blen, chunk;
    int n, c;
    if (!strcmp(cur_method, "HEAD") || code == 204 || code == 304)
        return 0;
    if (chunked) {
        for (;;) {
            n = rline(buf, sizeof buf);
            if (n < 0)
                return fail(18, "transfer closed with outstanding read data remaining", 0);
            chunk = 0;
            for (n = 0; buf[n]; n++) {
                c = buf[n];
                if (c >= '0' && c <= '9')
                    c -= '0';
                else if (c >= 'a' && c <= 'f')
                    c -= 'a' - 10;
                else if (c >= 'A' && c <= 'F')
                    c -= 'A' - 10;
                else
                    break;
                chunk = chunk * 16 + c;
            }
            if (chunk == 0) {
                while (rline(buf, sizeof buf) > 0)      // trailers
                    ;
                return 0;
            }
            while (chunk > 0) {
                c = rbyte();
                if (c < 0)
                    return fail(c == -3 ? 28 : 18, c == -3 ? "Operation timed out" :
                                "transfer closed with outstanding read data remaining", 0);
                buf[0] = c;
                if (keep && out(buf, 1) < 0)
                    return fail(23, "Failure writing output to destination", 0);
                got++;
                chunk--;
            }
            rline(buf, sizeof buf);     // the CR LF after the chunk
        }
    }
    while (left != 0) {
        if (rat < rn) {                 // what came with the head first
            n = rn - rat;
            if (left > 0 && n > left)
                n = left;
            if (keep && out(rbuf + rat, n) < 0)
                return fail(23, "Failure writing output to destination", 0);
            rat += n;
        } else {
            n = 128;
            if (left > 0 && n > left)
                n = left;
            n = read(sock, buf, n);
            if (n <= 0) {
                if (n < 0 && errno == ETIMEDOUT) {
                    if (!timed_out())
                        continue;
                    return fail(28, "Operation timed out", 0);
                }
                if (left > 0)
                    return fail(18, "transfer closed with outstanding read data remaining", 0);
                return 0;
            }
            if (keep && out(buf, n) < 0)
                return fail(23, "Failure writing output to destination", 0);
        }
        got += n;
        if (left > 0)
            left -= n;
        if (timed_out())
            return fail(28, "Operation timed out", 0);
    }
    return 0;
}

// a redirect's Location, against the address it came from
void next_url()
{
    char base[URLLEN];
    char *p, *slash;
    if (has(location, "://")) {
        strcpy(url, location);
        return;
    }
    strcpy(base, "http://");
    strcat(base, host);
    if (port != 80) {
        p = base + strlen(base);
        *p++ = ':';
        ltoa(port, p);
    }
    if (location[0] != '/') {           // relative to the directory of the path
        p = base + strlen(base);
        strcpy(p, path);
        slash = strchr(p, '?');
        if (slash)
            *slash = 0;
        slash = p + strlen(p);
        while (slash > p && slash[-1] != '/')
            slash--;
        *slash = 0;
    }
    addn(base, location, URLLEN);
    strcpy(url, base);
}

int open_out(const char *spec)          // the output of this address
{
    const char *name = spec, *p;
    char nm[64];
    int i;
    if (!spec || !strcmp(spec, "-")) {
        outfd = 1;
        return 0;
    }
    if (!spec[0]) {                     // -O: the last part of the path, without the query
        p = path;
        for (i = 0; p[i] && p[i] != '?'; i++)
            ;
        while (i > 0 && p[i - 1] != '/')
            i--;
        for (name = p + i, i = 0; name[i] && name[i] != '?' && i < 63; i++)
            nm[i] = name[i];
        nm[i] = 0;
        if (!nm[0])
            return fail(23, "Remote file name has no length", 0);
        name = nm;
    }
    outfd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (outfd < 0)
        return fail(23, "Failure writing output to destination: ", name);
    return 0;
}

// ---- -w: what came of it ----
void write_out()
{
    const char *f = wfmt;
    char buf[24], name[24];
    int i;
    long ms;
    for (; *f; f++) {
        if (*f == '\\' && f[1]) {
            f++;
            buf[0] = *f == 'n' ? '\n' : *f == 't' ? '\t' : *f == 'r' ? '\r' : *f;
            write(1, buf, 1);
        } else if (*f == '%' && f[1] == '%') {
            write(1, "%", 1);
            f++;
        } else if (*f == '%' && f[1] == '{') {
            for (f += 2, i = 0; *f && *f != '}' && i < 23; f++)
                name[i++] = *f;
            name[i] = 0;
            if (!*f)
                break;
            buf[0] = 0;
            if (!strcmp(name, "http_code") || !strcmp(name, "response_code")) {
                buf[0] = '0' + code / 100 % 10;
                buf[1] = '0' + code / 10 % 10;
                buf[2] = '0' + code % 10;
                buf[3] = 0;
            } else if (!strcmp(name, "size_download"))
                ltoa(got, buf);
            else if (!strcmp(name, "size_header"))
                ltoa(hsize, buf);
            else if (!strcmp(name, "num_redirects"))
                ltoa(redirs, buf);
            else if (!strcmp(name, "exitcode"))
                strcpy(buf, "0");
            else if (!strcmp(name, "time_total")) {
                ms = (jiffies() - t0) * 20;
                ltoa(ms / 1000, buf);
                i = strlen(buf);
                buf[i++] = '.';
                buf[i++] = '0' + ms / 100 % 10;
                buf[i++] = '0' + ms / 10 % 10;
                buf[i++] = '0' + ms % 10;
                strcpy(buf + i, "000");
            } else if (!strcmp(name, "url_effective") || !strcmp(name, "url")) {
                say(1, url);
                continue;
            } else if (!strcmp(name, "content_type")) {
                say(1, ctype);
                continue;
            } else if (!strcmp(name, "redirect_url")) {
                if (code >= 300 && code < 400 && location[0]) {
                    next_url();
                    say(1, url);
                }
                continue;
            } else if (!strcmp(name, "method")) {
                say(1, cur_method);
                continue;
            }
            say(1, buf);
        } else
            write(1, f, 1);
    }
}

// ---- one address, with its redirects ----
int transfer(const char *u, const char *spec)
{
    int r, len;
    char *q;
    t0 = jiffies();
    got = hsize = 0;
    redirs = 0;
    code = 0;
    if (bad_scheme(u))
        return 1;
    copyn(url, u, URLLEN - 1);
    if (getdata && hasdata && !datafile) {      // -G: the data goes into the address
        len = strlen(url);
        q = strchr(url, '?');
        if (len + datalen + 2 < URLLEN) {
            url[len] = q ? '&' : '?';
            memcpy(url + len + 1, data, datalen);
            url[len + 1 + datalen] = 0;
        }
    }
    strcpy(cur_method, method ? method : headonly ? "HEAD" : upload ? "PUT" : hasdata && !getdata ? "POST" : "GET");
    cur_data = (hasdata && !getdata) || upload;
    outfd = -1;
    for (;;) {
        if (bad_scheme(url))
            return 1;
        r = parse_url(url);
        if (r)
            return r;
        r = connect_to();
        if (r)
            return r;
        rn = rat = 0;
        r = request();
        if (!r)
            r = read_head(include || headonly);
        if (r) {
            close(sock);
            return r;
        }
        if (follow && code >= 300 && code < 400 && code != 304 && location[0]) {
            if (redirs == maxredirs) {
                close(sock);
                ltoa(maxredirs, url);
                return fail(47, "Maximum redirects followed: ", url);
            }
            close(sock);
            redirs++;
            if (code == 303 || ((code == 301 || code == 302) && !method && !strcmp(cur_method, "POST"))) {
                if (strcmp(cur_method, "HEAD"))
                    strcpy(cur_method, "GET");
                cur_data = 0;
            }
            next_url();
            if (verbose) {
                say(2, "* Issue another request to this URL: '");
                say(2, url);
                say(2, "'\n");
            }
            continue;
        }
        break;
    }
    if (failhttp == 1 && code >= 400) {
        close(sock);
        ltoa(code, location);
        return fail(22, "The requested URL returned error: ", location);
    }
    if (outfd < 0 && (r = open_out(spec)) != 0) {
        close(sock);
        return r;
    }
    r = body(1);
    close(sock);
    if (oflush() < 0 && !r)
        r = fail(23, "Failure writing output to destination", 0);
    if (outfd > 1)
        close(outfd);
    if (!r && wfmt)
        write_out();
    if (!r && failhttp == 2 && code >= 400) {
        ltoa(code, location);
        return fail(22, "The requested URL returned error: ", location);
    }
    return r;
}

// ---- the command line ----
int takes(int c)                        // does the short option take an argument?
{
    return strchr("oXdHAeuwmDT", c) != 0;
}

// The long options: the short option each is (a letter of its own for those that have none), and
// whether it takes an argument.
const char *lnames[] = {
    "silent", "show-error", "verbose", "include", "head", "location", "fail", "insecure", "get", "remote-name",
    "output", "request", "data", "header", "user-agent", "referer", "user", "write-out", "max-time",
    "dump-header", "upload-file", "http1.0", "help", "version", "data-ascii",
    "data-binary", "data-raw", "data-urlencode", "max-redirs", "connect-timeout", "http1.1", "compressed",
    "url", "fail-with-body", 0};
const char lcodes[] = "sSviILfkGOoXdHAeuwmDT0hVdbrnRCZpqF";
const char largs[]  = "0000000000111111111110001111110010";

int option(int c, const char *arg)      // one option and its argument: 0, or an exit code
{
    if (c == 's')
        silent = 1;
    else if (c == 'S')
        showerr = 1;
    else if (c == 'v')
        verbose = 1;
    else if (c == 'i')
        include = 1;
    else if (c == 'I')
        headonly = 1;
    else if (c == 'L')
        follow = 1;
    else if (c == 'f')
        failhttp = 1;
    else if (c == 'k' || c == 'p' || c == '#')
        ;                               // --insecure, --compressed: nothing to do without TLS and gzip
    else if (c == 'G')
        getdata = 1;
    else if (c == '0')
        http10 = 1;
    else if (c == 'Z')
        http10 = 0;
    else if (c == 'O' || c == 'o') {
        if (nout < MAXURL)
            outs[nout++] = c == 'O' ? "" : arg;
    } else if (c == 'X')
        method = arg;
    else if (c == 'd')
        return add_data(arg, 0);
    else if (c == 'b')
        return add_data(arg, 1);
    else if (c == 'r')
        return add_data(arg, 2);
    else if (c == 'n')
        return add_urlencoded(arg);
    else if (c == 'H') {
        if (nhdr < MAXHDR)
            hdrs[nhdr++] = arg;
    } else if (c == 'A') {
        agent = arg;
        agent_set = 1;
    } else if (c == 'e')
        referer = arg;
    else if (c == 'u')
        userpw = arg;
    else if (c == 'w')
        wfmt = arg;
    else if (c == 'm')
        maxtime = seconds(arg);
    else if (c == 'C')
        conntime = seconds(arg);
    else if (c == 'D')
        dumpname = arg;
    else if (c == 'T') {
        upload = arg;
        datafile = arg;
        datakeep = 1;
    } else if (c == 'R')
        maxredirs = atoi(arg);
    else if (c == 'q') {
        if (nurl < MAXURL)
            urls[nurl++] = arg;
    } else if (c == 'F')
        failhttp = 2;                   // --fail-with-body: the body all the same, then 22
    return 0;
}

int main(int argc, char **argv)
{
    int i, k, c, r = 0, rr;
    const char *a, *arg;
    char one[3];
    for (i = 1; i < argc; i++) {
        a = argv[i];
        if (a[0] == '-' && a[1] == '-' && a[2]) {       // --name value
            for (k = 0; lnames[k] && strcmp(lnames[k], a + 2); k++)
                ;
            if (!lnames[k])
                return usage(a, ": is unknown");
            c = lcodes[k];
            if (c == 'h') {
                help();
                return 0;
            }
            if (c == 'V') {
                say(1, VERSION);
                return 0;
            }
            arg = 0;
            if (largs[k] == '1') {
                if (++i == argc)
                    return usage(a, ": requires parameter");
                arg = argv[i];
            }
            if ((rr = option(c, arg)) != 0)
                return rr;
            continue;
        }
        if (a[0] == '-' && a[1]) {      // -sSL, -ofile, -o file
            for (k = 1; a[k]; k++) {
                c = a[k];
                if (c == 'h') {
                    help();
                    return 0;
                }
                one[0] = '-';
                one[1] = c;
                one[2] = 0;
                if (c == 'V') {
                    say(1, VERSION);
                    return 0;
                }
                if (!strchr("sSviILfkGO0oXdHAeuwmDT#", c))
                    return usage(one, ": is unknown");
                arg = 0;
                if (takes(c)) {
                    if (a[k + 1])
                        arg = a + k + 1;
                    else if (++i < argc)
                        arg = argv[i];
                    else
                        return usage(one, ": requires parameter");
                }
                if ((rr = option(c, arg)) != 0)
                    return rr;
                if (arg)
                    break;
            }
            continue;
        }
        if (nurl < MAXURL)
            urls[nurl++] = a;
    }
    if (!nurl) {
        say(2, "curl: no URL specified\ncurl: try 'curl --help' for more information\n");
        return 2;
    }
    if (dumpname) {
        dumpfd = strcmp(dumpname, "-") ? open(dumpname, O_WRONLY | O_CREAT | O_TRUNC, 0644) : 1;
        if (dumpfd < 0)
            return fail(23, "Failure writing output to destination: ", dumpname);
    }
    for (i = 0; i < nurl; i++) {        // curl goes on after a failed one, and says the last error
        rr = transfer(urls[i], i < nout ? outs[i] : 0);
        if (rr)
            r = rr;
    }
    if (dumpfd > 1)
        close(dumpfd);
    return r;
}
