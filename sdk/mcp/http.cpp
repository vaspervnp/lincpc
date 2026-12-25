// http.cpp - the streamable HTTP of MCP: every message is a POST to /mcp with a connection of its own, which ends
// with the answer. There are no sessions and no stream that stays open (a GET), as in the protocol's
// revision of 2026-07-28; the older ones allow a server to have neither.

char *g_body;
char g_token[80];
char g_hversion[24], g_hmethod[32], g_hname[48];
static char h_buf[128];
static int h_at, h_n;

static int h_get()                      // the next byte, or -1
{
    if (h_at == h_n) {
        h_at = 0;
        h_n = pf_recv(g_client, h_buf, sizeof h_buf);
        if (h_n <= 0) {
            h_n = 0;
            return -1;
        }
    }
    return h_buf[h_at++];
}

static int h_line(char *to)             // a line without its end: its length (all of it: LINE - 1 are kept), or -1
{
    int n = 0, c;
    for (;;) {
        c = h_get();
        if (c < 0)
            return -1;
        if (c == '\n')
            break;
        if (c == '\r')
            continue;
        if (n < LINE - 1)
            to[n] = c;
        n++;
    }
    to[n < LINE - 1 ? n : LINE - 1] = 0;
    return n;
}

static int h_lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static char *h_is(char *line, const char *name)         // the value of a header line, if it has that name (in small letters)
{
    while (*name)
        if (h_lower(*line++) != *name++)
            return 0;
    if (*line++ != ':')
        return 0;
    while (*line == ' ' || *line == '\t')
        line++;
    return line;
}

static void h_keep(char *to, const char *v, int size)   // a value, without the spaces behind it
{
    int n = strlen(v);
    if (n >= size)
        n = size - 1;
    memcpy(to, v, n);
    while (n && to[n - 1] == ' ')
        n--;
    to[n] = 0;
}

static int h_token(const char *v)       // "Bearer SECRET": 1 if it is ours (it takes as long when it is not)
{
    const char *t = g_token;
    int bad = 0, i;
    if (h_lower(v[0]) != 'b' || h_lower(v[5]) != 'r' || v[6] != ' ')
        return 0;
    v += 7;
    while (*v == ' ')
        v++;
    for (i = 0; i < 80; i++) {
        bad |= *v ^ *t;
        if (*v) v++;
        if (*t) t++;
    }
    return !bad && g_token[0];
}

static int h_body(u16 length, int chunked, char *line)  // the message: 1, 0: it is too long, -1: it ended before its end
{
    u16 n = 0;
    int c, k;
    if (!chunked) {
        if (length > BODY)
            return 0;
        while (n < length) {
            c = h_get();
            if (c < 0)
                return -1;
            g_body[n++] = c;
        }
        g_body[n] = 0;
        return 1;
    }
    for (;;) {
        if (h_line(line) < 0)
            return -1;
        length = 0;
        for (k = 0; line[k] && line[k] != ';'; k++) {
            c = line[k] | 32;
            c = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 0;
            if (length > BODY / 16)
                return 0;
            length = length * 16 + c;
        }
        if (n + length > BODY)
            return 0;
        if (!length) {
            while ((k = h_line(line)) > 0)      // (what may come behind the last chunk)
                ;
            g_body[n] = 0;
            return k < 0 ? -1 : 1;
        }
        while (length--) {
            c = h_get();
            if (c < 0)
                return -1;
            g_body[n++] = c;
        }
        if (h_line(line) < 0)
            return -1;
    }
}

static void request()                   // one request of g_client's
{
    char line[LINE], path[16];
    int n, k, post, chunked = 0, known = 0, origin = 0;
    u16 length = 0;
    char *v;
    h_at = h_n = 0;
    o_fresh();
    g_chunks = 0;
    if (h_line(line) <= 0)
        return;
    post = !memcmp(line, "POST ", 5);
    for (n = 0; line[n] && line[n] != ' '; n++)
        ;
    for (k = 0; line[n]; k++) {         // the path, without what is behind a ?
        n++;
        if (line[n] == ' ' || line[n] == '?' || k == 15)
            break;
        path[k] = line[n];
    }
    path[k] = 0;
    n = strlen(line);
    if (n > 8 && !memcmp(line + n - 8, "HTTP/1.1", 8))
        g_chunks = 1;
    g_hversion[0] = g_hmethod[0] = g_hname[0] = 0;
    for (;;) {
        k = h_line(line);
        if (k < 0)
            return;
        if (!k)
            break;
        if ((v = h_is(line, "authorization")) != 0)
            known = h_token(v);
        else if ((v = h_is(line, "content-length")) != 0) {
            for (length = 0; *v >= '0' && *v <= '9'; v++)
                if (length <= BODY)
                    length = length * 10 + *v - '0';
        } else if ((v = h_is(line, "transfer-encoding")) != 0)
            chunked = 1;
        else if (h_is(line, "origin"))
            origin = 1;
        else if ((v = h_is(line, "mcp-protocol-version")) != 0)
            h_keep(g_hversion, v, sizeof g_hversion);
        else if ((v = h_is(line, "mcp-method")) != 0)
            h_keep(g_hmethod, v, sizeof g_hmethod);
        else if ((v = h_is(line, "mcp-name")) != 0)
            h_keep(g_hname, v, sizeof g_hname);
    }
    k = h_body(length, chunked, line);  // (before a refusal too: the client is still sending it)
    if (k < 0)
        return;
    if (strcmp(path, "/mcp"))
        o_empty(404, "");
    else if (origin)                    // a page in a browser: none has any business here
        o_empty(403, "");
    else if (!known)
        o_empty(401, "WWW-Authenticate: Bearer\r\n");
    else if (!post)
        o_empty(405, "Allow: POST\r\n");
    else if (!k)
        o_empty(413, "");
    else
        answer();
}

// The board makes the socket that listens the connection of the first client that comes, and a second one that came
// to the same socket in that moment is cut off. So the next socket is there, and takes its client at once, while this
// one's request is still being answered: what waits longer (a chunk that goes out, a pause) calls watch().
static int h_port, h_l = -1;            // the socket that listens, -1: none
static int h_wait[2], h_waits;          // clients that have come and wait their turn

void watch()
{
    int c;
    while (h_port && h_waits < 2) {
        if (h_l < 0)
            h_l = pf_listen(h_port, 0);
        if (h_l < 0)
            return;
        c = pf_take(h_l);
        if (c == -1)
            return;
        if (c == -2)
            pf_hangup(h_l);
        else
            h_wait[h_waits++] = c;
        if (c == -2 || c == h_l)
            h_l = -1;
    }
}

void serve(int port)
{
    int c, n;
    g_http = 1;
    h_port = port;
    for (;;) {
        for (n = 0; !h_waits; n++) {
            watch();
            if (h_waits)
                break;
            if (h_l < 0) {
                h_l = pf_listen(port, 1);
                if (h_l < 0) {
                    puts("mcpd: cannot listen on that port (is the network up?)");
                    return;
                }
            } else
                pf_nap(n < 50 ? 1 : n < 75 ? 4 : 12);   // (a client that has just had an answer often comes again
        }                               // at once; with nobody there it costs the others little)
        c = h_wait[0];
        h_wait[0] = h_wait[1];
        h_waits--;
        watch();
        g_client = c;
        request();
        pf_hangup(c);
    }
}

void serve_lines()                      // MCP's stdio: a message a line, an answer a line
{
    int n, c;
    g_client = 0;
    for (;;) {
        for (n = 0; (c = h_get()) >= 0 && c != '\n'; n++)
            if (n < BODY)
                g_body[n] = c;
        if (c < 0 && !n)
            return;
        g_body[n < BODY ? n : BODY] = 0;
        o_fresh();
        g_client = 1;
        if (n)
            answer();
        g_client = 0;
    }
}
