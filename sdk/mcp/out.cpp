// out.cpp - the answer: HTTP in chunks, because its length is not known before it is made (a screenshot is
// sent as it is made), or a line on stdout

enum { OUT = 480, OUT_HEAD = 5 };       // a chunk: its length in three hexadecimal digits, CR LF, the bytes, CR LF

int g_client;
char g_broken;
char g_http, g_chunks;                  // (g_chunks: not for a client of HTTP/1.0, which reads until the end)
static char o_buf[OUT + OUT_HEAD + 2];
static int o_n;

static void o_flush()
{
    char *p = o_buf + OUT_HEAD;
    int n = o_n, i, d;
    if (!n)
        return;
    if (g_chunks) {
        for (i = 2, d = n; i >= 0; i--, d >>= 4)
            o_buf[i] = "0123456789abcdef"[d & 15];
        o_buf[3] = '\r';
        o_buf[4] = '\n';
        p[n] = '\r';
        p[n + 1] = '\n';
        p = o_buf;
        n += OUT_HEAD + 2;
    }
    if (!g_broken && pf_send(g_client, p, n) < 0)
        g_broken = 1;
    watch();
    o_n = 0;
}

void o_chr(int c)
{
    o_buf[OUT_HEAD + o_n] = c;
    if (++o_n >= OUT)
        o_flush();
}

char *o_room(int least, int *room)      // where the next bytes go, and for how many there is room (least at least)
{
    if (OUT - o_n < least)
        o_flush();
    *room = OUT - o_n;
    return o_buf + OUT_HEAD + o_n;
}

void o_more(int n) { o_n += n; }        // so many were put there

void o_str(const char *s)
{
    while (*s)
        o_chr(*s++);
}

void o_num(int n)
{
    char b[8];
    int i = 0;
    if (n < 0) {
        o_chr('-');
        n = -n;
    }
    do
        b[i++] = '0' + n % 10;
    while (n /= 10);
    while (i)
        o_chr(b[--i]);
}

void o_json(int c)                      // (c: 16 bits)
{
    u16 u = c;
    if (u == '"' || u == '\\') {
        o_chr('\\');
        o_chr(u);
    } else if (u == 10) {
        o_chr('\\');
        o_chr('n');
    } else if (u < 32)
        o_chr(' ');
    else if (u < 128)
        o_chr(u);
    else {
        if (u >= 0x800) {
            o_chr(0xE0 | u >> 12);
            o_chr(0x80 | u >> 6 & 63);
        } else
            o_chr(0xC0 | u >> 6);
        o_chr(0x80 | u & 63);
    }
}

static void o_status(int status)
{
    const char *s = "Bad Request";
    if (status == 200) s = "OK";
    else if (status == 202) s = "Accepted";
    else if (status == 401) s = "Unauthorized";
    else if (status == 403) s = "Forbidden";
    else if (status == 404) s = "Not Found";
    else if (status == 405) s = "Method Not Allowed";
    else if (status == 413) s = "Content Too Large";
    o_n = 0;
    o_str("HTTP/1.1 ");
    o_num(status);
    o_chr(' ');
    o_str(s);
    o_str("\r\nConnection: close\r\n");
}

void o_begin(int status)
{
    char chunks = g_chunks;
    o_n = 0;
    if (!g_http)
        return;
    o_status(status);
    o_str("Content-Type: application/json\r\n");
    if (chunks)
        o_str("Transfer-Encoding: chunked\r\n");
    o_str("\r\n");
    g_chunks = 0;                       // (the header is no chunk)
    o_flush();
    g_chunks = chunks;
}

void o_end()
{
    if (!g_http)
        o_chr('\n');
    o_flush();
    if (g_chunks && !g_broken && pf_send(g_client, "0\r\n\r\n", 5) < 0)
        g_broken = 1;
}

void o_empty(int status, const char *more)
{
    if (!g_http)
        return;
    g_chunks = 0;
    o_status(status);
    o_str(more);
    o_str("Content-Length: 0\r\n\r\n");
    o_flush();
}

void o_fresh()                          // a new request: nothing of its answer has gone out
{
    g_broken = 0;
    o_n = 0;
}
