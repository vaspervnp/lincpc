// webpass.cpp - Web's way to the site of LinCPC (plan item 228): a pass, and pictures
//
//      webpass                         a pass of the site into /tmp/web/pass
//      webpass COLUMNS ADDRESS PICTURE the picture whose address the file ADDRESS holds, into PICTURE;
//                                      the file's second line says which part of it, "Z X Y" (plan item 242)
//
//      on the PC:   tools/lcc.py sdk/desk/webpass.cpp -o WEBPASS --pages 26
//
// The M4 Board has no TLS, and Web's pages leave no room for more than its GIFs. Who has an
// account at the site (Community's login, ~/.community) gets both from there: https pages made
// simple, and PNG, JPEG and WebP pictures in the bytes of the desktop's screen, over plain http
// (docs/DESKTOP.md). The site wants to know who asks: a request signed with the login's key
// brings a pass, good for half a day and for this alone, which goes along with each address.
//
// /tmp/web/pass is two lines, the start of all such addresses ("http://SITE/api/web/") and the
// pass. A program of its own, because the signing (SHA-256) is more than Web has room for.
// PICTURE is as gifpic makes it: 'L', then 'P', '0' or '2'. If there is none it holds why, in words.
// The answer is 0, or 1: nobody is logged in here, or the site does not answer.
#include "../community/net.h"

#define PASS "/tmp/web/pass"
char g_pass[128];                       // the file's two lines
char g_at[256];                         // the picture's address
char *g_part;                           // and which part of it is wanted

void cm_step(long, long) {}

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

int ask_pass()                          // a new pass: 0, or -1
{
    unlink(PASS);
    if (!cm_me() || cm_post("/api/web/pass", "", 0, -1, 0, 1) != 200)
        return -1;
    cm_line(cm_t, 40);
    http_close(&cm_h);
    if (strlen(cm_t) < 16)
        return cm_fail("the answer is not the site's");
    strcpy(g_pass, cm_site);
    strcat(g_pass, "/api/web/\n");
    strcat(g_pass, cm_t);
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
    if (take("/tmp/.deskmode", u_buf, 40) && !memcmp(u_buf, "mode ", 5))
        mode = u_buf[5];
    u_home(cm_t);
    strcat(cm_t, "/.deskrc");
    take(cm_t, u_buf, 200);
    at = after(u_buf, "pens ");
    for (i = 0; i < 4 && at >= 0; i++) {
        while (u_buf[at] == ' ')
            at++;
        if (u_buf[at] < '0' || u_buf[at] > '9')
            break;
        ink[i] = atoi(u_buf + at) % 27;
        while (u_buf[at] >= '0' && u_buf[at] <= '9')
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

int get(const char *path, const char *wish)     // GET at the site, with the pass: the answer's status
{
    char host[64], p[100], a[4], *q;
    int port, n;
    if (http_url(cm_site, host, &port, p) < 0)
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
    cm_h.fd = socket(SOCK_STREAM);
    if (cm_h.fd < 0)
        return HTTP_ENET;
    socktimeout(cm_h.fd, 1500);
    if (connect(cm_h.fd, a, port) < 0)
        return HTTP_ECONN;
    cm_broken = 0;
    cm_puts("GET ");
    cm_puts(path);
    cm_puts(" HTTP/1.0\r\nHost: ");
    cm_puts(host);
    cm_puts("\r\nConnection: close\r\nPass: ");
    cm_puts(wish);
    cm_puts("\r\n\r\n");
    cm_h.n = cm_h.at = 0;
    cm_h.length = -1;
    if (http_line(&cm_h, cm_t, 128) < 12 || memcmp(cm_t, "HTTP/1.", 7))
        return HTTP_EPROTO;
    cm_h.status = atoi(cm_t + 9);
    while (http_line(&cm_h, cm_t, 128) > 0)
        if (http_is(cm_t, "content-length:"))
            cm_h.length = atol(cm_t + 15);
    cm_h.left = cm_h.length;
    return cm_h.status;
}

int picture(const char *columns, const char *out)
{
    // its address at the site: SITE/api/web/ is/HOST/PATH for https://HOST/PATH, ih/ for http; one that is
    // the site's already gets the i, if it is a page's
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
        r = get(path, wish);
        if (r != 401)
            break;
        http_close(&cm_h);              // too old, or the site has started again: another one
        unlink(PASS);
    }
    if (r != 200) {
        if (r)
            cm_bad(r);
        put(out, cm_say, strlen(cm_say));
        return 1;
    }
    int fd = open(out, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while (fd >= 0 && (n = http_read(&cm_h, cm_part, CM_PIECE)) > 0) {
        if (write(fd, cm_part, n) != n)
            break;
        got += n;
    }
    close(fd);
    http_close(&cm_h);
    return got < 5;
}

int main(int argc, char **argv)
{
    cm_init();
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
