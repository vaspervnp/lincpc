// bridge.h - where the bridge is: the program on a PC that fetches pages, pictures and maps for us (plan item 253)
//
// The M4 Board has no TLS. LinCPC Bridge (bridge/ in the sources) runs on a PC of the same network, Windows, Linux or macOS,
// and speaks plain http with us. /etc/bridge has its address in the first line, "http://192.168.1.10:6128", and if it does
// mail too, a line with the two ports for that, "mail 1143 1025". The command "bridge" writes it (bridge.cpp).
#ifndef BRIDGE_H
#define BRIDGE_H
#include <fcntl.h>
#include <unistd.h>

#define BR_FILE "/etc/bridge"

int br_site(char *to)                   // its address without a / at the end, 62 letters at most: how many, 0 there is none
{
    int fd = open(BR_FILE, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, to, 62);
    if (fd >= 0)
        close(fd);
    for (int k = 0; k < n; k++)
        if (to[k] <= ' ')
            n = k;
    if (n > 7 && to[n - 1] == '/')
        n--;
    if (n <= 7)
        n = 0;
    to[n] = 0;
    return n;
}
#endif
