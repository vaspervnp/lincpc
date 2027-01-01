// webscreen.cpp - the Amstrad's screen in a browser of the PC, with the PC's keyboard and mouse (plan item 235)
//
//      webscreen [-p port]         until CTRL+C; it shows the address and a code
//      webscreen -d                the service: what /etc/webscreen.conf says (service webscreen start)
//      webscreen -k                the service's code
//      webscreen --install         a line in /etc/svctab, and a code (cpk runs this)
//
// Root's, because who can type here can do everything here; it needs a RAM expansion and base 0.9.9, for the kernel's
// requests that mcpd uses too (sdk/mcp/look.cpp).
//
// The page (page.html) opens a WebSocket. This way go pieces of the screen's memory, those that are not what they were
// (scan.asm), and what the screen is: its mode, its scroll, its colours; the browser has a copy of the CPC's 16K and draws
// it. That way come keys, texts and places of the mouse. Messages are binary, the first byte says what they are:
//      to the browser      0 mode drawn pointer scroll(2) inks(17)     1 pieces, one after the other
//      from it             1 key modifiers matrix(10)    2 characters    3 x(2) y buttons    4 all of it again
//
// On LinCPC:  tools/lcc.py sdk/webscreen/webscreen.cpp -o WEBSCREEN -I build/webscreen --pages 24
// On Linux:   g++ -funsigned-char -o webscreen sdk/webscreen/webscreen.cpp     (for its tests)
#ifndef __LINCPC__
#define WEB_PC "../../tests/webscreen/pc.h"
#endif
#define COOKIE "screen="
#include "../webshare/serve.h"
#include "../mcp/screen.h"
char *g_body;
void pf_settle(int most);
#ifdef __LINCPC__
#include "../mcp/look.h"
#include "../mcp/look.cpp"
#include "scanb.h"
int scrolled() { return g_scroll; }     // (what pf_screen found)
const char *PAGE = "/usr/share/webscreen/page.html";
#else
const char *PAGE = getenv("WEBSCREEN_PAGE");
#endif

const char *CONF = "/etc/webscreen.conf";
enum { PIECES = 256, ROOM = 980 };      // pieces of 64 bytes; so much goes out in one message
char *g_sums;                           // of each piece as it went out last, two bytes
char *g_msg;                            // a message on its way: 4 bytes in front of it for its head
int g_quiet;

// ---- the handshake: SHA-1 of a key and a text that is in the protocol -------------------------------------------
unsigned long g_h[5];

unsigned long turn(unsigned long v, int n) { return v << n | (v & 0xFFFFFFFF) >> (32 - n); }

void sha1_block(const char *p)
{
    unsigned long w[16], a = g_h[0], b = g_h[1], c = g_h[2], d = g_h[3], e = g_h[4], t;
    int i;
    for (i = 0; i < 16; i++, p += 4)
        w[i] = (unsigned long)(p[0] & 255) << 24 | (unsigned long)(p[1] & 255) << 16 | (unsigned)(p[2] & 255) << 8 | (p[3] & 255);
    for (i = 0; i < 80; i++) {
        if (i > 15)
            w[i & 15] = turn(w[(i + 13) & 15] ^ w[(i + 8) & 15] ^ w[(i + 2) & 15] ^ w[i & 15], 1);
        t = turn(a, 5) + e + w[i & 15] + (i < 20 ? ((b & c) | (~b & d)) + 0x5A827999 : i < 40 ? (b ^ c ^ d) + 0x6ED9EBA1
            : i < 60 ? ((b & c) | (b & d) | (c & d)) + 0x8F1BBCDC : (b ^ c ^ d) + 0xCA62C1D6);
        e = d;
        d = c;
        c = turn(b, 30);
        b = a;
        a = t & 0xFFFFFFFF;
    }
    g_h[0] += a;
    g_h[1] += b;
    g_h[2] += c;
    g_h[3] += d;
    g_h[4] += e;
}

void accept_key(const char *key, char *to)      // the 28 letters that say the key has been understood
{
    const char *a64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    char b[128], r[21];
    int n, i;
    unsigned long v;
    g_h[0] = 0x67452301;
    g_h[1] = 0xEFCDAB89;
    g_h[2] = 0x98BADCFE;
    g_h[3] = 0x10325476;
    g_h[4] = 0xC3D2E1F0;
    memset(b, 0, 128);
    strcpy(b, key);
    strcat(b, "258EAFA5-E914-47DA-95CA-C5AB0DC85B11");
    n = strlen(b);
    b[n] = 0x80;
    b[126] = n * 8 >> 8;
    b[127] = n * 8;
    sha1_block(b);
    sha1_block(b + 64);
    for (i = 0; i < 20; i++)
        r[i] = g_h[i >> 2] >> (24 - 8 * (i & 3));
    r[20] = 0;
    for (i = 0; i < 21; i += 3) {
        v = (unsigned long)(r[i] & 255) << 16 | (unsigned)(r[i + 1] & 255) << 8 | (r[i + 2] & 255);
        for (n = 0; n < 4; n++)
            *to++ = a64[(int)(v >> (18 - 6 * n)) & 63];
    }
    to[-1] = '=';
    *to = 0;
}

// ---- a request before that: the page, the code, the handshake ----------------------------------------------------
int g_ws = -1;                          // the connection to the page that is open

int request()                           // what g_c wants: 1 when it is the page's connection from now on
{
    char key[28], origin[48], host[48], *v2;
    const char *v;
    int login, known = 0, ws = 0, i;
    unsigned length = 0;
    g_broken = g_on = 0;
    key[0] = origin[0] = host[0] = 0;
    if (line() <= 0)
        return 0;
    login = has(g_line, "POST /?login ");
    ws = has(g_line, "GET /ws ");
    i = login || ws || has(g_line, "GET / ");
    for (;;) {
        int n = line();
        if (n < 0)
            return 0;
        if (!n)
            break;
        if ((v = is("cookie")) != 0)
            known |= cookie(v);
        else if ((v = is("authorization")) != 0)
            known |= basic(v);
        else if ((v = is("content-length")) != 0)
            length = atoi(v);
        else if ((v = is("sec-websocket-key")) != 0 && strlen(v) < 28)
            strcpy(key, v);
        else if ((v = is("host")) != 0 && strlen(v) < 48)
            strcpy(host, v);
        else if ((v = is("origin")) != 0) {
            v2 = strchr((char *)v, '/');
            strcpy(origin, "?");
            if (v2 && strlen(v2) < 48)
                strcpy(origin, v2 + 2);
        }
    }
    if (login) {
        for (i = 0; i < 40 && length; length--) {
            int c = get();
            if (c < 0)
                return 0;
            g_line[i++] = c;
        }
        g_line[i] = 0;
        if (has(g_line, "code=") && same(g_line + 5)) {
            head("303 See Other", "text/plain");
            puts_("Location: /\r\nContent-Length: 0\r\nSet-Cookie: " COOKIE);
            puts_(g_code);
            puts_("; Path=/; HttpOnly; SameSite=Strict\r\n\r\n");
            flush();
            return 0;
        }
        known = 0;
    }
    if (!i) {
        answer("404 Not Found", "Only the screen is here: /");
        return 0;
    }
    if (!known) {                       // (a second for each wrong one: nobody goes through them all)
        if (login)
            sleep(1);
        head("401 Unauthorized", "text/html; charset=utf-8");
        puts_("\r\n<!DOCTYPE html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>LinCPC</title>"
              "<style>body{font:16px/1.5 system-ui,sans-serif;max-width:30em;margin:4em auto;padding:0 1em}input,button{font:inherit;padding:.3em}</style>"
              "<h1>LinCPC</h1><p>The code that the Amstrad shows (<code>webscreen -k</code>):<form method=post action='/?login'>"
              "<input name=code autofocus autocomplete=off autocapitalize=off> <button>Open</button></form>");
        flush();
        return 0;
    }
    if (ws) {
        if (!key[0] || (origin[0] && strcmp(origin, host))) {   // (a page of another site)
            answer("403 Forbidden", "not from there");
            return 0;
        }
        g_on = 0;
        puts_("HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ");
        accept_key(key, g_line);
        puts_(g_line);
        puts_("\r\n\r\n");
        flush();
        return !g_broken;
    }
    head("200 OK", "text/html; charset=utf-8");
    puts_("\r\n");
    flush();
    i = open(PAGE, O_RDONLY, 0);
    if (i < 0)
        send("/usr/share/webscreen/page.html is missing", 41);
    else {
        int n;
        while (!g_broken && (n = read(i, g_buf, BUF)) > 0)
            send(g_buf, n);
        close(i);
    }
    return 0;
}

// ---- messages ----------------------------------------------------------------------------------------------------
void message(int n)                     // the n bytes at g_msg + 4 go to the page
{
    char *p;
    int c = g_c;
    if (n < 126) {
        p = g_msg + 2;
        p[1] = n;
    } else {
        p = g_msg;
        p[1] = 126;
        p[2] = n >> 8;
        p[3] = n;
    }
    p[0] = 0x82;                        // (a whole message, binary)
    g_c = g_ws;
    g_broken = 0;
    send(p, (int)(g_msg + 4 - p) + n);
    g_c = c;
    if (g_broken)
        hangup(&g_ws);
}

char g_fr[140];                         // what has come from the page and is not a whole message yet
int g_fn;
int g_mx, g_my, g_home, g_deaf;         // where the pointer is, if g_home; nobody reads the mouse
int g_to[4];                            // the last place asked for: x, y, buttons, 1: it has still to be done
int g_busy;                             // something came from the page lately

void place()                            // the pointer to g_to
{
    int x = g_to[0], y = g_to[1], cx, cy, kind;
    if (!g_to[3])
        return;
    g_to[3] = 0;
    kind = pf_pointer(&cx, &cy);
    if (!kind || g_deaf)
        return;
    if (kind == 2) {                    // the text desktops': cells, four counts each
        pf_mouse((x / 4 - cx) * 4, (y / 8 - cy) * 4, g_to[2]);
        return;
    }
    if (!g_home) {                      // only the program knows where its pointer is: into the corner first
        g_mx = g_my = 0;
        g_home = 1;
        if (pf_mouse(-340, -220, 0) < 0) {
            g_deaf = 1;
            return;
        }
    }
    if (pf_mouse(x - g_mx, y - g_my, g_to[2]) < 0)
        g_deaf = 1;
    g_mx = x;
    g_my = y;
}

void take(const char *p, int n)         // a message of the page's
{
    int i;
    if (p[0] == 3 && n >= 5) {
        if (g_to[3] && g_to[2] != p[4])         // (of places one after the other only the last counts, but not of clicks)
            place();
        g_to[0] = (p[1] & 255) | p[2] << 8;
        g_to[1] = p[3] & 255;
        g_to[2] = p[4];
        g_to[3] = 1;
        return;
    }
    place();
    if (p[0] == 1 && n >= 13)
        pf_key(p + 3, p[1] & 255, p[2]);
    else if (p[0] == 2)
        for (i = 1; i < n && pf_type(p[i] & 255) == 0; i++)
            ;
    else if (p[0] == 4) {
        g_home = g_deaf = 0;
        g_busy = -1;
    }
}

int input()                             // what has come: 1 there was something
{
    int n, k, i, any = 0;
    char *p;
    while (g_ws >= 0) {
        socktimeout(g_ws, 1);
        n = read(g_ws, g_fr + g_fn, (int)sizeof g_fr - g_fn > 128 ? 128 : (int)sizeof g_fr - g_fn);
        if (n <= 0) {
            if (n == 0 || errno != ETIMEDOUT)
                hangup(&g_ws);
            break;
        }
        any = 1;
        g_fn += n;
        p = g_fr;
        while (g_ws >= 0 && g_fn >= 2) {
            n = p[1] & 127;             // (the page sends short ones; masked, as the protocol wants it)
            if (n > 125 || !(p[1] & 128)) {
                hangup(&g_ws);
                break;
            }
            if (g_fn < n + 6)
                break;
            for (i = 0; i < n; i++)
                p[6 + i] ^= p[2 + (i & 3)];
            k = p[0] & 15;
            if (k == 8)
                hangup(&g_ws);
            else if (k == 2 && n)
                take(p + 6, n);
            g_fn -= n + 6;
            memmove(p, p + n + 6, g_fn);
        }
    }
    place();
    return any;
}

// ---- the screen --------------------------------------------------------------------------------------------------
char g_was[23];                         // what the page was told last

void state()                            // the mode, the colours and so on, if they are not what they were
{
    Screen s;
    char *p = g_msg + 4;
    int x, y;
    pf_screen(&s);
    p[0] = 0;
    p[1] = s.mode;
    p[2] = s.drawn;
    p[3] = pf_pointer(&x, &y);
    p[4] = scrolled();
    p[5] = scrolled() >> 8;
    memcpy(p + 6, s.ink, 17);
    if (memcmp(p, g_was, 23)) {
        if (p[2] != g_was[2] || p[3] != g_was[3])
            g_home = g_deaf = 0;        // (another program has the pointer)
        memcpy(g_was, p, 23);
        message(23);
    }
}

#ifdef __LINCPC__
int desk_call(int address, int a, int b, int c, int d, int e);
int g_scan;                             // where scan.asm is: in private memory

void scan_begin()
{
    int i;
    char *p = (char *)malloc(scan_size);
    memcpy(p, scan_code, scan_size);
    g_scan = (int)p;
    for (i = 0; i < scan_nrel; i++)
        *(unsigned *)(p + scan_rel[i] - 1) += g_scan;
}

int pieces(int *at, int one, int all)   // from piece *at on those that have changed into g_msg: their bytes; *at 256: done
{
    int *w = (int *)(g_scan + 4);
    char *b = (char *)g_scan;
    b[3] = g_scrbank;
    if (!g_scrbank) {
        *at = PIECES;
        return 0;
    }
    w[0] = *at;
    w[1] = (int)g_msg + 5;
    w[2] = (int)g_msg + 5 + ROOM - 73;
    w[3] = (int)g_sums;
    b[12] = one;
    b[13] = all;
    desk_call(g_scan, 0, 0, 0, 0, 0);
    *at = w[0];
    return w[1] - (int)g_msg - 5;
}
#else
int pieces(int *at, int one, int all)
{
    unsigned char m[64], *o = (unsigned char *)g_msg + 5, *bits;
    int i, a, b, c;
    for (; *at < PIECES && o - (unsigned char *)g_msg - 5 <= ROOM - 73; ++*at) {
        memcpy(m, g_ram + *at * 64, 64);
        for (i = a = b = 0; i < 64; i++) {
            a = (a + m[i]) & 255;
            a = a >> 1 | (a & 1) << 7;
            if ((i & 3) == 3)
                b = (b + a) & 255;
        }
        unsigned char *s = (unsigned char *)g_sums + *at * 2;
        if (s[0] == a && s[1] == b && !all && *at != one)
            continue;
        s[0] = a;
        s[1] = b;
        *o++ = *at;
        bits = o;
        memset(bits, 0, 8);
        o += 8;
        for (i = c = 0; i < 64; i++)
            if (m[i] != c) {
                bits[i >> 3] |= 128 >> (i & 7);
                *o++ = c = m[i];
            }
    }
    return o - (unsigned char *)g_msg - 5;
}
#endif

void others()                           // whoever else has come: another window takes the screen over
{
    int at = g_ix, n = g_n;
    if (next()) {
        if (request()) {
            hangup(&g_ws);
            g_ws = g_c;
            g_c = -1;
            g_fn = 0;
            g_busy = -1;
        } else
            hangup(&g_c);
    }
    g_ix = at;
    g_n = n;
}

void session()                          // as long as the page is there
{
    int at, n, all, one = 0, still = 0;
    long quiet = jiffies();
    g_fn = 0;
    g_busy = -1;
    while (g_ws >= 0) {
        all = g_busy < 0;
        if (all)
            memset(g_was, 255, 23);
        g_busy = 0;
        state();
        for (at = 0, n = 0; at < PIECES && g_ws >= 0; ) {
            int k = pieces(&at, one, all);
            if (k) {
                g_msg[4] = 1;
                message(k + 1);
                n += k;
            }
            if (g_ws >= 0 && input()) {
                still = 0;
                if (g_busy < 0)
                    break;
            }
        }
        one = (one + 1) & 255;            // (a change whose sums are the same by chance is not lost for good)
        if (g_ws < 0)
            break;
        if (n > 80) {
            still = 0;
            quiet = jiffies();
        } else if (jiffies() - quiet > 500) {   // is anybody there? (a "ping", which browsers answer)
            quiet = jiffies();
            g_msg[2] = 0x89;
            g_msg[3] = 0;
            g_c = g_ws;
            send(g_msg + 2, 2);
            g_c = -1;
            if (g_broken)
                hangup(&g_ws);
        }
        if (still < 100)
            still++;
        others();
        msleep(still < 4 ? 20 : still < 20 ? 80 : 300);         // (what looks costs the others time)
    }
    memset(g_fr, 0, 10);                // (no key stays down)
    pf_key(g_fr, 255, 0);
}

#ifndef WEBSCREEN_TEST
// ---- starting ----------------------------------------------------------------------------------------------------
void settings()                         // /etc/webscreen.conf: "code CODE", "port N"
{
    char *p = g_buf, *q;
    load(CONF, g_buf, BUF);
    for (; *p; p = q) {
        for (q = p; *q && *q != '\n'; q++)
            ;
        if (*q)
            *q++ = 0;
        if (has(p, "code ") && strlen(p) < 25)
            strcpy(g_code, p + 5);
        else if (has(p, "port "))
            g_port = atoi(p + 5);
    }
    for (p = g_code; *p; p++)
        *p = lower(*p);
}

int conf_new()
{
    int fd = open(CONF, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        printf("webscreen: cannot write %s\n", CONF);
        return -1;
    }
    chmod(CONF, 0600);
    code_new();
    strcpy(g_buf, "# webscreen, the screen in the PC's browser (service webscreen start)\ncode ");
    strcat(g_buf, g_code);
    strcat(g_buf, "\nport 8081\n");
    write(fd, g_buf, strlen(g_buf));
    close(fd);
    return 0;
}

int install()                           // a line in /etc/svctab, unless there is one
{
    int n = load("/etc/svctab", g_buf, BUF), i, fd;
    for (i = 0; i < n; i++)
        if ((!i || g_buf[i - 1] == '\n') && has(g_buf + i, "webscreen:"))
            return 0;
    fd = open("/etc/svctab", O_WRONLY | O_APPEND | O_CREAT, 0644);
    if (fd < 0)
        return -1;
    if (n && g_buf[n - 1] != '\n')
        write(fd, "\n", 1);
    write(fd, "webscreen:/usr/bin/webscreen -d\n", 32);
    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
    int i, n, key = 0, idle = 0;
    char ip[24];
    g_buf = (char *)malloc(BUF + 8);
    g_body = g_buf;
    g_port = 8081;
    for (i = 0; i < WAIT; i++)
        g_wait[i] = -1;
    for (i = 1; i < argc; i++)
        if (!strcmp(argv[i], "-d") || !strcmp(argv[i], "-k") || !strcmp(argv[i], "--install")) {
            settings();
            if (argv[i][1] == '-')
                return install() < 0 || (!g_code[0] && conf_new() < 0);
            if (!g_code[0] && conf_new() < 0)
                return 1;
            g_quiet = 1;
            key = argv[i][1] == 'k';
        } else if (!strcmp(argv[i], "-p") && i + 1 < argc)
            g_port = atoi(argv[++i]);
        else {
            printf("usage: webscreen [-p port]\n       webscreen -d | -k | --install\n");
            return 2;
        }
    if (key) {
        printf("%s\n", g_code);
        return 0;
    }
    if (geteuid()) {
        printf("webscreen: only root may run it\n");
        return 1;
    }
#ifdef __LINCPC__
    if (gfx_sys(GFX_LOOK, g_line, 0, 0) < 0) {
        printf("webscreen: it needs base 0.9.9 and a RAM expansion\n");
        return 1;
    }
    memcpy(g_at, g_line, sizeof g_at);
    scan_begin();
#endif
    g_sums = (char *)malloc(2 * PIECES);
    g_msg = (char *)malloc(ROOM + 8);
    if (my_address(ip) < 0) {
        printf("webscreen: no network (an M4 Board with its WiFi set up is needed)\n");
        return 1;
    }
    if (!g_quiet) {
        code_new();
        printf("In a browser on your PC:\n  http://%s:%d/\nThe code: %s\nCTRL+C ends it.\n", ip, g_port, g_code);
    }
    for (n = 0;; ) {
        if (next()) {
            if (request()) {
                g_ws = g_c;
                g_c = -1;
                session();
            } else
                hangup(&g_c);
            n = idle = 0;
            continue;
        }
        if (g_l < 0 && g_wait[0] < 0 && g_wait[1] < 0 && g_wait[2] < 0) {
            sleep(1);                   // (the port may be free a moment after the last client only)
            if (++n > 15) {
                printf("webscreen: cannot listen on port %d (another program does?)\n", g_port);
                return 1;
            }
        } else
            n = 0;
        if (++idle > 50)                // (with nobody there it costs the others little)
            msleep(idle < 100 ? 60 : 240);
    }
}
#endif
