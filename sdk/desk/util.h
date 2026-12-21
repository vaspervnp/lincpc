// util.h - what the desktop's own programs share (sdk/desk: settings, about, tasks)
#ifndef DESK_UTIL_H
#define DESK_UTIL_H
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

#ifndef U_BUF                           // (a program short of memory makes it smaller: sbedit.cpp)
#define U_BUF 1024
#endif
char u_buf[U_BUF + 1];

// the home directory of the user who runs this, from /etc/passwd ("/" if none)
void u_home(char *dir)
{
    strcpy(dir, "/");
    int fd = open("/etc/passwd", O_RDONLY, 0);
    if (fd < 0)
        return;
    int n = read(fd, u_buf, U_BUF);
    close(fd);
    if (n <= 0)
        return;
    u_buf[n] = 0;
    char *l = u_buf;
    while (*l) {
        char *e = strchr(l, '\n');
        if (e)
            *e = 0;
        char *f[7];
        int k = 0;
        f[0] = l;
        for (char *c = l; *c && k < 6; c++)
            if (*c == ':') {
                *c = 0;
                f[++k] = c + 1;
            }
        if (k == 6 && atoi(f[2]) == getuid()) {
            if (strlen(f[5]) < 48)
                strcpy(dir, f[5]);
            break;
        }
        if (!e)
            break;
        l = e + 1;
    }
}

// a number at the end of s
char *u_num(char *s, int v)
{
    char t[8];
    itoa(v, t);
    return strcat(s, t);
}
#endif
