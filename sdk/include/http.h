/* LinCPC SDK - http.h: fetching a file over HTTP/1.0 with the M4 Board's sockets.

   Plain http only: the M4 has no TLS, so https:// is refused (HTTP_ETLS). A redirect to
   another http:// address is followed, three times at most.

       struct http h;
       if (http_open(&h, "http://lincpc.revive8bit.com/repo/0.9.0/INDEX") == 200)
           while ((n = http_read(&h, buf, sizeof buf)) > 0)
               ...
       http_close(&h);

   http_open answers the status of the answer (200, 404 ...) or a negative HTTP_E number;
   http_error() says that in words. h.length is the Content-Length, -1 when the server did
   not tell. A program that includes this file gets the code of it (it is not in libc). */
#ifndef HTTP_H
#define HTTP_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#define HTTP_EURL   (-2)                /* not an address of the form http://host[:port]/path */
#define HTTP_ETLS   (-3)                /* https://: the M4 has no TLS */
#define HTTP_EHOST  (-4)                /* the name of the host is not known (or no network) */
#define HTTP_ECONN  (-5)                /* the host did not take the connection */
#define HTTP_EPROTO (-6)                /* what came back is not HTTP, or too many redirects */
#define HTTP_ENET   (-7)                /* no socket: no M4 Board, or the network is down */

struct http {
    int fd;
    int status;
    long length;                        /* the Content-Length, -1 if the server did not say */
    long left;                          /* body bytes still to come, -1: until the server closes */
    char location[100];                 /* where a redirect points */
    char buf[128];                      /* what was read beyond the line being parsed */
    int n, at;
};

/* http://host[:port]/path into its parts. 0, or HTTP_EURL / HTTP_ETLS */
int http_url(const char *url, char *host, int *port, char *path)
{
    int i = 0;
    if (!memcmp(url, "https:", 6))
        return HTTP_ETLS;
    if (memcmp(url, "http://", 7))
        return HTTP_EURL;
    url += 7;
    while (*url && *url != '/' && *url != ':' && i < 63)
        host[i++] = *url++;
    host[i] = 0;
    if (!i)
        return HTTP_EURL;
    *port = 80;
    if (*url == ':') {
        *port = atoi(url + 1);
        while (*url && *url != '/')
            url++;
    }
    if (*url != '/')
        strcpy(path, "/");
    else {
        for (i = 0; url[i] && i < 99; i++)
            path[i] = url[i];
        path[i] = 0;
    }
    return 0;
}

int http_byte(struct http *h)           /* the next byte from the socket, -1 at its end */
{
    if (h->at == h->n) {
        h->n = read(h->fd, h->buf, 128);
        h->at = 0;
        if (h->n <= 0) {
            h->n = 0;
            return -1;
        }
    }
    return h->buf[h->at++] & 255;
}

int http_line(struct http *h, char *line, int size)     /* a line of the head, without its end; -1 at the end */
{
    int len = 0, c;
    for (;;) {
        c = http_byte(h);
        if (c < 0)
            return len ? len : -1;
        if (c == 10)
            break;
        if (c != 13 && len < size - 1)
            line[len++] = c;
    }
    line[len] = 0;
    return len;
}

int http_is(const char *line, const char *name)         /* does the header line start with name (any case)? */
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

int http_one(struct http *h, const char *url)
{
    char host[64], path[100], line[128], addr[4];
    int port, r, i, k;
    const char *p;
    r = http_url(url, host, &port, path);
    if (r)
        return r;
    for (p = host; *p && ((*p >= '0' && *p <= '9') || *p == '.'); p++)
        ;
    if (!*p) {                          /* a.b.c.d */
        p = host;
        for (i = 0; i < 4; i++) {
            addr[i] = atoi(p);
            while (*p && *p != '.')
                p++;
            if (*p)
                p++;
        }
    } else if (resolve(host, addr) < 0)
        return HTTP_EHOST;
    h->fd = socket(SOCK_STREAM);
    if (h->fd < 0)
        return HTTP_ENET;
    socktimeout(h->fd, 1000);           /* 20 seconds without a byte: it is gone */
    if (connect(h->fd, addr, port) < 0) {
        close(h->fd);
        h->fd = -1;
        return HTTP_ECONN;
    }
    strcpy(line, "GET ");
    strcat(line, path);
    strcat(line, " HTTP/1.0\r\nHost: ");
    write(h->fd, line, strlen(line));
    strcpy(line, host);
    strcat(line, "\r\nUser-Agent: LinCPC\r\nConnection: close\r\n\r\n");
    write(h->fd, line, strlen(line));
    h->n = 0;
    h->at = 0;
    h->length = -1;
    h->location[0] = 0;
    if (http_line(h, line, 128) < 12 || memcmp(line, "HTTP/1.", 7))
        return HTTP_EPROTO;
    h->status = atoi(line + 9);
    while (http_line(h, line, 128) > 0) {
        if (http_is(line, "content-length:"))
            h->length = atol(line + 15);
        else if (http_is(line, "location:")) {
            for (i = 9; line[i] == ' '; i++)
                ;
            for (k = 0; line[i] && k < 99; k++)
                h->location[k] = line[i++];
            h->location[k] = 0;
        }
    }
    h->left = h->length;
    return h->status;
}

void http_close(struct http *h)
{
    if (h->fd >= 0)
        close(h->fd);
    h->fd = -1;
}

int http_open(struct http *h, const char *url)
{
    char next[100];
    int r, tries;
    h->fd = -1;
    h->status = 0;
    r = http_one(h, url);
    for (tries = 0; tries < 3 && (r == 301 || r == 302 || r == 303 || r == 307 || r == 308); tries++) {
        if (!h->location[0])
            return HTTP_EPROTO;
        strcpy(next, h->location);
        http_close(h);
        r = http_one(h, next);
    }
    if (r == 301 || r == 302 || r == 303 || r == 307 || r == 308)
        return HTTP_EPROTO;
    if (r < 0)
        http_close(h);
    return r;
}

int http_read(struct http *h, char *buf, int size)     /* bytes of the body: how many, 0 at its end, -1 */
{
    int n = 0, c;
    while (n < size && h->left) {
        if (h->at < h->n) {             /* what came with the head first */
            c = h->n - h->at;
            if (c > size - n)
                c = size - n;
            if (h->left > 0 && c > h->left)
                c = h->left;
            memcpy(buf + n, h->buf + h->at, c);
            h->at += c;
        } else {
            c = size - n;
            if (h->left > 0 && c > h->left)
                c = h->left;
            c = read(h->fd, buf + n, c);
            if (c <= 0)
                return n ? n : (h->left > 0 ? -1 : 0);
        }
        n += c;
        if (h->left > 0)
            h->left -= c;
    }
    return n;
}

const char *http_error(int r)
{
    if (r == HTTP_EURL)
        return "not an http:// address";
    if (r == HTTP_ETLS)
        return "https is not possible (the M4 has no TLS)";
    if (r == HTTP_EHOST)
        return "host not found";
    if (r == HTTP_ECONN)
        return "the connection was refused";
    if (r == HTTP_EPROTO)
        return "the server did not answer in HTTP";
    if (r == HTTP_ENET)
        return "no network (an M4 Board is needed)";
    if (r == 404)
        return "not found on the server (404)";
    return "the server refused (an HTTP error)";
}

#endif
