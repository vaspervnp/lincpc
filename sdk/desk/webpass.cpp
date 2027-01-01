// webpass.cpp - Web's way to the bridge, the program on a PC (plan items 228 and 253): a pass, and pictures
//
//      webpass                         a pass of the bridge into /tmp/web/pass
//      webpass COLUMNS ADDRESS PICTURE the picture whose address the file ADDRESS holds, into PICTURE;
//                                      the file's second line says which part of it, "Z X Y" (plan item 242)
//
//      on the PC:   tools/lcc.py sdk/desk/webpass.cpp -o WEBPASS --pages 16
//
// The M4 Board has no TLS, and Web's pages leave no room for more than its GIFs. LinCPC Bridge on a PC of the network
// (bridge/, its address in /etc/bridge: bridge.h) has both: https pages made simple, and PNG, JPEG and WebP pictures in
// the bytes of the desktop's screen, over plain http (docs/DESKTOP.md). It gives a pass to whoever asks from there, which
// goes along with each address: what a page in a browser of the PC asks for has none.
//
// /tmp/web/pass is two lines, the start of all such addresses ("http://PC:6128/api/web/") and the pass. A program of its
// own, because Web has no room for it. PICTURE is as gifpic makes it: 'L', then 'P', '0' or '2'. If there is none it holds
// why, in words. The answer is 0, or 1: there is no bridge, or it does not answer.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#define U_BUF 512
#include "util.h"
#include <http.h>
#include "../bridge/bridge.h"

#define PASS "/tmp/web/pass"
char g_site[64];                        // http://PC:6128
char g_pass[128];                       // the file's two lines
char g_at[256];                         // the picture's address
char g_t[130], g_why[80], g_part_b[512];
char *g_part;                           // and which part of it is wanted
struct http g_h;

int put(const char *file, const char *b, int n)
{
    int fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        return -1;
    n = write(fd, b, n) == n ? 0 : -1;
    close(fd);
    return n;
}

int take(const char *file, char *b, int size)   // a small file: its bytes, 0 none
{
    int fd = open(file, O_RDONLY, 0);
    int n = fd < 0 ? 0 : read(fd, b, size - 1);
    if (fd >= 0)
        close(fd);
    b[n > 0 ? n : 0] = 0;
    return n > 0 ? n : 0;
}

void puts_(const char *s) { write(g_h.fd, s, strlen(s)); }

// A request at the bridge, pass: what goes with it, 0 one for a pass (a POST): the answer's status
int ask(const char *path, const char *pass)
{
    char host[64], p[100], a[4], *q;
    int port, n;
    if (http_url(g_site, host, &port, p) < 0)
        return HTTP_EURL;
    for (q = host; (*q >= '0' && *q <= '9') || *q == '.'; q++)
        ;
    if (!*q)
        for (q = host, n = 0; n < 4; n++) {
            a[n] = atoi(q);
            while (*q && *q++ != '.')
                ;
        }
    else if (resolve(host, a) < 0)
        return HTTP_EHOST;
    g_h.fd = socket(SOCK_STREAM);
    if (g_h.fd < 0)
        return HTTP_ENET;
    socktimeout(g_h.fd, 1500);
    if (connect(g_h.fd, a, port) < 0)
        return HTTP_ECONN;
    puts_(pass ? "GET " : "POST ");
    puts_(path);
    puts_(" HTTP/1.0\r\nHost: ");
    puts_(host);
    puts_("\r\nConnection: close\r\n");
    puts_(pass ? "Pass: " : "Content-Length: 0");
    if (pass)
        puts_(pass);
    puts_("\r\n\r\n");
    g_h.n = g_h.at = 0;
    g_h.length = -1;
    if (http_line(&g_h, g_t, 128) < 12 || memcmp(g_t, "HTTP/1.", 7))
        return HTTP_EPROTO;
    g_h.status = atoi(g_t + 9);
    while (http_line(&g_h, g_t, 128) > 0)
        if (http_is(g_t, "content-length:"))
            g_h.length = atol(g_t + 15);
    g_h.left = g_h.length;
    return g_h.status;
}

int ask_pass()                          // a new pass: 0, or -1
{
    unlink(PASS);
    if (!br_site(g_site)) {
        strcpy(g_why, "No bridge is set: see man bridge");
        return -1;
    }
    int r = ask("/api/web/pass", 0);
    g_t[0] = 0;
    if (r == 200)
        http_line(&g_h, g_t, 40);
    http_close(&g_h);
    if (strlen(g_t) < 16) {
        strcpy(g_why, r == 404 ? "The bridge fetches no pages" : r > 0 ? "What answers is no bridge" : "The bridge does not answer");
        return -1;
    }
    strcpy(g_pass, g_site);
    strcat(g_pass, "/api/web/\n");
    strcat(g_pass, g_t);
    strcat(g_pass, "\n");
    mkdir("/tmp/web", 0700);
    return put(PASS, g_pass, strlen(g_pass));
}

int after(const char *b, const char *word)      // the place behind word in b, -1: it is not there
{
    int n = strlen(word);
    for (int i = 0; b[i]; i++)
        if (!memcmp(b + i, word, n))
            return i + n;
    return -1;
}

// " MODE COLUMNS INK INK INK INK": the desktop on the screen (/tmp/.deskmode) and the colours of its
// four pens (~/.deskrc), behind what is in `to`
void wishes(char *to, const char *columns)
{
    int ink[4] = {25, 0, 15, 2}, i, at;
    char mode = '1';
    if (take("/tmp/.deskmode", g_part_b, 40) && !memcmp(g_part_b, "mode ", 5))
        mode = g_part_b[5];
    u_home(g_t);
    strcat(g_t, "/.deskrc");
    take(g_t, g_part_b, 200);
    at = after(g_part_b, "pens ");
    for (i = 0; i < 4 && at >= 0; i++) {
        while (g_part_b[at] == ' ')
            at++;
        if (g_part_b[at] < '0' || g_part_b[at] > '9')
            break;
        ink[i] = atoi(g_part_b + at) % 27;
        while (g_part_b[at] >= '0' && g_part_b[at] <= '9')
            at++;
    }
    char *p = to + strlen(to);
    *p++ = ' ';
    *p++ = mode;
    *p++ = ' ';
    strcpy(p, columns);
    for (i = 0; i < 4; i++) {
        strcat(p, " ");
        u_num(p, ink[i]);
    }
    if (g_part) {
        strcat(p, " ");
        strcat(p, g_part);
    }
}

int picture(const char *columns, const char *out)
{
    // its address at the bridge: PC/api/web/ is/HOST/PATH for https://HOST/PATH, ih/ for http; one that is
    // the bridge's already gets the i, if it is a page's
    char path[256], wish[96], *u = g_at, *line;
    int again, r = 0, n;
    long got = 0;
    for (again = 0; again < 2; again++) {
        if (!take(PASS, g_pass, sizeof g_pass) && ask_pass() < 0)
            break;
        line = strchr(g_pass, '\n');
        if (!line)
            break;
        *line++ = 0;                    // (the pass, and the end of its line)
        n = strlen(line);
        if (n > 40)
            break;
        memcpy(wish, line, n);
        wish[n && line[n - 1] == '\n' ? n - 1 : n] = 0;
        wishes(wish, columns);
        strcpy(path, "/api/web/");
        n = strlen(g_pass);
        if (!memcmp(u, g_pass, n)) {
            if (u[n] != 'i')
                strcat(path, "i");
            strcat(path, u + n);
        } else {
            strcat(path, u[4] == 's' ? "is/" : "ih/");
            strcat(path, u + (u[4] == 's' ? 8 : 7));
        }
        br_site(g_site);
        r = ask(path, wish);
        if (r != 401)
            break;
        http_close(&g_h);               // too old, or the bridge has started again: another one
        unlink(PASS);
    }
    if (r != 200) {
        if (r > 0) {                    // (it says why, in a line)
            if (http_line(&g_h, g_why, 78) <= 0)
                strcpy(g_why, "The bridge could not do it");
        } else if (r < 0)
            strcpy(g_why, r == HTTP_ECONN ? "The bridge does not answer" : http_error(r));
        http_close(&g_h);
        put(out, g_why, strlen(g_why));
        return 1;
    }
    int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while (fd >= 0 && (n = http_read(&g_h, g_part_b, 512)) > 0) {
        if (write(fd, g_part_b, n) != n)
            break;
        got += n;
    }
    close(fd);
    http_close(&g_h);
    return got < 5;
}

int main(int argc, char **argv)
{
    if (argc < 4)
        return ask_pass() < 0;
    int n = take(argv[2], g_at, 240);
    g_part = strchr(g_at, '\n');
    if (g_part) {
        *g_part++ = 0;
        if (strlen(g_part) > 24)
            g_part = 0;
        n = strlen(g_at);
    }
    while (n && g_at[n - 1] <= ' ')
        g_at[--n] = 0;
    if (memcmp(g_at, "http", 4))
        return 1;
    return picture(argv[1], argv[3]);
}
