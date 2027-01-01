// sitefile.h - what the site of LinCPC says, into a file of /tmp (News and Weather; plan item 237)
//
// The site is the one of /etc/community, or lincpc.revive8bit.com. The program has u_buf (util.h) and says how it goes
// with say(). Its window is deaf while it waits, some seconds at most.
#ifndef DESK_SITEFILE_H
#define DESK_SITEFILE_H
#include <http.h>
#include <fcntl.h>

void say(const char *s);                // the program's

char sf_url[180];                       // the site, and behind it what is asked for
int sf_site;                            // so long is the site
struct http sf_h;

#ifdef SF_BRIDGE                        // (News: a feed of one's own comes by the bridge, a PC of the network)
#include "../bridge/bridge.h"
int sf_bridge()                         // the next request goes there: 0, there is none
{
    return sf_site = br_site(sf_url);
}
#endif

void sf_begin()
{
    int fd = open("/etc/community", O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, sf_url, 62);
    if (fd >= 0)
        close(fd);
    for (int k = 0; k < n; k++)
        if (sf_url[k] <= ' ')
            n = k;
    sf_url[n > 0 ? n : 0] = 0;
    if (n > 7) {
        if (sf_url[n - 1] == '/')
            sf_url[n - 1] = 0;
    } else
        strcpy(sf_url, "http://lincpc.revive8bit.com");
    sf_site = strlen(sf_url);
}

char *sf_path(const char *path)         // the request: more may be put behind it
{
    strcpy(sf_url + sf_site, path);
    return sf_url;
}

void sf_put(const char *s)              // text into the address, as %XX where that is needed
{
    char *q = sf_url + strlen(sf_url);
    for (; *s && q < sf_url + sf_site + 94; s++) {
        int c = *s & 255;
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '.' || c == '-' || c == '/' || c == ':' || c == '_')
            *q++ = c;
        else {
            *q++ = '%';
            *q++ = "0123456789ABCDEF"[c >> 4];
            *q++ = "0123456789ABCDEF"[c & 15];
        }
    }
    *q = 0;
}

#ifdef SF_TEST                          // (tests/desknews.py, where there is no network: /root/NAME, the request's last 13 letters)
int sf_get(const char *file)
{
    char n[24];
    int k = strlen(sf_url), i, in, out;
    strcpy(n, "/root/");
    for (i = k - sf_site - 1 > 13 ? k - 13 : sf_site + 1; i < k; i++)
        n[6 + i - (k - sf_site - 1 > 13 ? k - 13 : sf_site + 1)] = sf_url[i] == '/' || sf_url[i] == '?' || sf_url[i] == '=' || sf_url[i] == '%' ? '_' : sf_url[i];
    n[6 + (k - sf_site - 1 > 13 ? 13 : k - sf_site - 1)] = 0;
    in = open(n, O_RDONLY, 0);
    if (in < 0) {
        say(n);
        return 404;
    }
    out = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    while ((k = read(in, u_buf, U_BUF)) > 0)
        write(out, u_buf, k);
    close(in);
    close(out);
    return 200;
}
#else
int sf_get(const char *file)            // the request at sf_url: 200 and the file, else it is said and the status returned
{
    int n = http_open(&sf_h, sf_url), fd, k;
    if (n != 200) {
        if (n > 0 && http_line(&sf_h, u_buf, 60) > 0 && u_buf[0] != '<' && !http_is(u_buf, "pass"))
            say(u_buf);
        else
            say(n > 0 ? "The site does not have this yet" : http_error(n));
        http_close(&sf_h);
        return n;
    }
    fd = open(file, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0)
        n = -1;
    while (n > 0 && (k = http_read(&sf_h, u_buf, U_BUF)) != 0)
        if (k < 0 || write(fd, u_buf, k) != k)
            n = k < 0 ? -2 : -1;
    http_close(&sf_h);
    if (fd >= 0)
        close(fd);
    if (n < 0) {
        say(n == -1 ? "Cannot write in /tmp" : "The network stopped half way");
        unlink(file);
    }
    return n;
}
#endif
#endif
