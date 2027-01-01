// bridge.cpp - bridge: which PC of the network fetches the web, maps and mail for this Amstrad (plan item 253)
//
//      bridge                          which one it is, and what it does
//      bridge ADDRESS[:PORT]           it is this one from now on (root): 192.168.1.10, or a name
//      bridge -f ADDRESS[:PORT]        the same, whether it answers or not
//      bridge off                      none
//      bridge -k CODE                  the code of that PC, for who types this: what is its user's own there wants it
//                                      (kept in ~/.bridge, which nobody else can read; -k - forgets it)
//
//      on the PC:   tools/lcc.py sdk/bridge/bridge.cpp -o BRIDGE --pages 16
//
// It asks the program on the PC what it can do (GET /api/bridge, bridge/README.md) and keeps the address in /etc/bridge,
// where Web, Maps, News and mail look for it (bridge.h).
#include <stdio.h>
#include <string.h>
#include <errno.h>
#include <http.h>
#define U_BUF 512
#include "../desk/util.h"
#include "brask.h"

struct http g_h;
char g_url[100], g_line[80], g_file[100];       // (the lines of /etc/bridge)

int g_good;                             // it took the code

int ask()                               // what the one at g_url is: said in words; 0 it is none, or does not answer
{
    char path[100];
    int r = http_url(g_url, br_host, &br_port, path) < 0 ? HTTP_EURL : br_address();
    br_key();
    if (!r)
        r = br_begin(&g_h, "GET /api/bridge");
    if (!r) {
        br_head(-1);
        r = br_answer(&g_h);
    }
    if (r != 200 || http_line(&g_h, g_line, 78) < 14 || memcmp(g_line, "LinCPC Bridge ", 14)) {
        http_close(&g_h);
        if (r == 403)
            printf("The bridge at %s does not want this Amstrad: it is not of its network.\n", g_url);
        else if (r > 0)
            printf("What answers at %s is no LinCPC Bridge.\n", g_url);
        else if (r == HTTP_ENET || r == HTTP_EHOST)
            printf("bridge: %s\n", http_error(r));
        else
            printf("Nobody answers at %s. Does LinCPC Bridge run on that PC, started with --lan\n"
                   "if it is another one than this emulator's? And its firewall lets us in?\n", g_url);
        return 0;
    }
    printf("%s at %s\n", g_line, g_url);
    while (http_line(&g_h, g_line, 78) > 0 && strcmp(g_line, "end")) {
        if (!strcmp(g_line, "pages"))
            puts("  Web       pages and pictures, https too; feeds of one's own for News");
        else if (!strcmp(g_line, "javascript"))
            puts("  Web       pages that JavaScript makes (j)");
        else if (!strcmp(g_line, "maps"))
            puts("  Maps");
        else if (!strcmp(g_line, "search"))
            puts("  Maps      places by their names (Find)");
        else if (!memcmp(g_line, "mail ", 5)) {
            printf("  mail      IMAP and SMTP at its ports %s: a in mail sets the account\n", g_line + 5);
            strcpy(g_file, g_line);
        } else if (!memcmp(g_line, "files", 5))
            printf("  PC        its folder%s: pc, and PC on the desktop\n", g_line[5] ? ", for reading" : "");
        else if (!strcmp(g_line, "code good"))
            g_good = 1;
        else if (!memcmp(g_line, "code ", 5))
            puts(g_line[6] == 'r' ? "The code you have given is not that PC's: bridge -k CODE" :
                 "For what is its user's own it wants the PC's code, each of us once: bridge -k CODE");
    }
    http_close(&g_h);
    return 1;
}

int code(const char *c)                 // -k: into ~/.bridge
{
    char f[64], t[20];
    int n = 0, fd;
    for (; *c && n < 17; c++)
        if (*c != '-' && *c > ' ')
            t[n++] = *c >= 'a' && *c <= 'z' ? *c - 32 : *c;
    u_home(f);
    strcat(f, strcmp(f, "/") ? "/.bridge" : ".bridge");
    if (!n) {
        unlink(f);
        puts("The code is forgotten.");
        return 0;
    }
    if (n < 8 || n > 16) {
        puts("bridge: the code has eight letters and digits, the PC shows it: ABCD-EFGH");
        return 2;
    }
    t[n] = '\n';
    fd = open(f, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0 || write(fd, t, n + 1) != n + 1) {
        printf("bridge: %s cannot be written\n", f);
        return 1;
    }
    close(fd);
    chmod(f, 0600);
    if (!br_site(g_url)) {
        puts("It is kept. No bridge is set yet: as root, bridge ADDRESS-OF-THE-PC");
        return 0;
    }
    if (ask() && g_good)
        puts("The code is right.");
    return !g_good;
}

int main(int argc, char **argv)
{
    if (argc == 3 && !strcmp(argv[1], "-k"))
        return code(argv[2]);
    int force = argc > 1 && !strcmp(argv[1], "-f"), fd, n, k, port = 0;
    char *a = argc > 1 + force ? argv[1 + force] : 0;
    if (!a && !force) {
        if (br_site(g_url))
            return !ask();
        puts("No bridge is set: Web asks FrogFind, and there are no maps. LinCPC Bridge runs on a PC of your");
        puts("network (Windows, Linux, macOS). When it does, as root: bridge ADDRESS-OF-THE-PC");
        return 1;
    }
    if (!a || argc > 2 + force || *a == '-') {
        puts("usage: bridge [[-f] ADDRESS[:PORT] | off | -k CODE]");
        return 2;
    }
    if (!strcmp(a, "off")) {
        if (unlink(BR_FILE) < 0 && errno != ENOENT) {
            puts("bridge: only root can do that (su)");
            return 1;
        }
        unlink("/tmp/web/pass");
        puts("No bridge from now on.");
        return 0;
    }
    if (!memcmp(a, "http://", 7))
        a += 7;
    n = strlen(a);
    if (n && a[n - 1] == '/')
        n--;
    for (k = 0; k < n; k++)
        if (a[k] == ':')
            port = 1;
        else if (a[k] <= ' ' || a[k] == '/')
            n = 0;
    if (n < 1 || n > (port ? 54 : 49)) {
        puts("bridge: an address like 192.168.1.10, or 192.168.1.10:6128");
        return 2;
    }
    strcpy(g_url, "http://");
    memcpy(g_url + 7, a, n);
    strcpy(g_url + 7 + n, port ? "" : ":6128");
    if (!ask() && !force) {
        puts("It is not set (-f sets it all the same).");
        return 1;
    }
    strcpy(g_line, g_file);
    strcpy(g_file, g_url);
    strcat(g_file, "\n");
    if (g_line[0]) {
        strcat(g_file, g_line);
        strcat(g_file, "\n");
    }
    n = strlen(g_file);
    fd = open(BR_FILE, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0 || write(fd, g_file, n) != n) {
        puts(fd < 0 ? "bridge: only root can set it (su)" : "bridge: /etc/bridge cannot be written: the disc is full");
        if (fd >= 0)
            close(fd);
        return 1;
    }
    close(fd);
    unlink("/tmp/web/pass");            // (of the one before)
    puts("Web, Maps, News and mail use it from now on.");
    return 0;
}
