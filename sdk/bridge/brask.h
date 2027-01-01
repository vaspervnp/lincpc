// brask.h - asking the bridge for what is its user's own (plan item 254): a folder of the PC, other machines, the assistant
//
//      r = br_open();                          // once: where the bridge is, and the code of the PC
//      r = br_begin(&h, "GET /api/files/get");
//      br_arg("?p=", path);                    // more of the address, with %XX where that is needed
//      br_head(-1);                            // the rest of the head; a body of so many bytes comes (POST), -1 none
//      ... write(h.fd, ...)                    // the body
//      r = br_answer(&h);                      // 200, another status or HTTP_E...: br_why says it in words
//      ... http_read(&h, ...), http_close(&h);
//
// /etc/bridge has the address (bridge.h), ~/.bridge the code, which "bridge -k CODE" wrote for the user who runs this. After
// <http.h> and util.h (u_home).
#ifndef BRASK_H
#define BRASK_H
#include "bridge.h"

enum { BR_NONE = -20 };                 // no bridge is set
enum { BR_OUT = 250 };
char br_host[64], br_addr[4], br_code[24];
int br_port;
char br_out[BR_OUT];                    // the head on its way: in few pieces, each is one command of the board's
int br_n, br_fd;

int br_key()                            // the code of ~/.bridge: how long it is, 0 there is none
{
    char f[64];
    int fd, n;
    u_home(f);
    if (strcmp(f, "/"))
        strcat(f, "/.bridge");
    else
        strcpy(f, "/.bridge");
    fd = open(f, O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, br_code, 20);
    if (fd >= 0)
        close(fd);
    for (int k = 0; k < n; k++)
        if (br_code[k] <= ' ')
            n = k;
    br_code[n > 0 ? n : 0] = 0;
    return n > 0 ? n : 0;
}

int br_address()                        // br_host as four numbers
{
    char *q;
    int n;
    for (q = br_host; (*q >= '0' && *q <= '9') || *q == '.'; q++)
        ;
    if (*q)
        return resolve(br_host, br_addr) < 0 ? HTTP_EHOST : 0;
    for (q = br_host, n = 0; n < 4; n++) {
        br_addr[n] = atoi(q);
        while (*q && *q++ != '.')
            ;
    }
    return 0;
}

int br_open()
{
    char url[72], path[100];
    if (!br_site(url) || http_url(url, br_host, &br_port, path) < 0)
        return BR_NONE;
    br_key();
    return br_address();
}

void br_flush()
{
    if (br_n)
        write(br_fd, br_out, br_n);
    br_n = 0;
}

void br_put(const char *s)
{
    int k = strlen(s), r;
    while (k) {
        r = BR_OUT - br_n;
        if (r > k)
            r = k;
        memcpy(br_out + br_n, s, r);
        br_n += r;
        s += r;
        k -= r;
        if (br_n == BR_OUT)
            br_flush();
    }
}

void br_arg(const char *name, const char *v)
{
    char t[4];
    br_put(name);
    t[3] = 0;
    for (; *v; v++) {
        int c = *v & 255;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '/' || c == '_' || c == '~') {
            t[0] = c;
            t[1] = 0;
        } else {
            t[0] = '%';
            t[1] = "0123456789ABCDEF"[c >> 4];
            t[2] = "0123456789ABCDEF"[c & 15];
        }
        br_put(t);
    }
}

void br_num(const char *name, int v)
{
    char t[8];
    itoa(v, t);
    br_put(name);
    br_put(t);
}

int br_begin(struct http *h, const char *what)
{
    h->status = h->n = h->at = 0;
    br_n = 0;
    br_fd = h->fd = socket(SOCK_STREAM);
    if (h->fd < 0)
        return HTTP_ENET;
    socktimeout(h->fd, 1500);           // (30 seconds in which nothing comes, 20 in which it takes nothing)
    ioctl(h->fd, SIOCSWTIMEO, 62);
    if (connect(h->fd, br_addr, br_port) < 0) {
        http_close(h);
        return HTTP_ECONN;
    }
    br_put(what);
    return 0;
}

void br_head(long length)
{
    char t[12];
    br_put(" HTTP/1.0\r\nHost: ");
    br_put(br_host);
    br_put("\r\nConnection: close");
    if (br_code[0]) {
        br_put("\r\nKey: ");
        br_put(br_code);
    }
    if (length >= 0) {
        int k = 11;
        t[11] = 0;
        do {
            t[--k] = '0' + (int)(length % 10);
            length /= 10;
        } while (length);
        br_put("\r\nContent-Length: ");
        br_put(t + k);
    }
    br_put("\r\n\r\n");
    br_flush();
}

int br_answer(struct http *h)
{
    char line[80];
    h->length = -1;
    if (http_line(h, line, 80) < 12 || memcmp(line, "HTTP/1.", 7)) {
        http_close(h);
        return HTTP_EPROTO;
    }
    h->status = atoi(line + 9);
    while (http_line(h, line, 80) > 0)
        if (http_is(line, "content-length:"))
            h->length = atol(line + 15);
    h->left = h->length;
    return h->status;
}

// Why r is not 200, in a line of the bridge's own or one of ours; the connection is closed. none: what a 404 without a
// word means (the bridge was started without that)
char *br_why(struct http *h, int r, const char *none, char *to, int size)
{
    to[0] = 0;
    if (r > 0) {
        if (h->left && http_line(h, to, size) > 0)
            ;
        else
            strcpy(to, r == 404 ? none : "The bridge could not do it");
        http_close(h);
    } else
        strcpy(to, r == BR_NONE ? "No bridge is set: man bridge" : r == HTTP_ECONN ? "The PC's bridge does not answer" : http_error(r));
    return to;
}
#endif
