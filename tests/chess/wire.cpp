// wire.cpp - in the place of chesswire for tests/chessnet.py: the n-th time it is run it answers with the file /tmp/w/an,
// and writes down in /tmp/w/log what it was asked. The file's first letter says for whom it is: w, watch, which waits for
// it, or a, everything else
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

char b[512], t[40];

int main(int argc, char **argv)
{
    int fd, n = 0, i, k, out;
    fd = open("/tmp/w/n", O_RDONLY, 0);
    if (fd >= 0) {
        k = read(fd, b, 8);
        b[k > 0 ? k : 0] = 0;
        n = atoi(b);
        close(fd);
    }
    fd = open("/tmp/w/log", O_WRONLY | O_CREAT | O_APPEND, 0644);
    b[0] = 0;
    for (i = 2; i < argc; i++) {
        strcat(b, argv[i]);
        strcat(b, i < argc - 1 ? " " : "\n");
    }
    write(fd, b, strlen(b));
    close(fd);
    int watch = !strcmp(argv[2], "watch");
    if (watch)
        msleep(4000);
    strcpy(t, "/tmp/w/a");
    itoa(n, t + 8);
    fd = open(t, O_RDONLY, 0);
    if (fd < 0 || read(fd, b, 1) != 1 || (b[0] == 'w') != watch) {
        if (watch)
            for (;;)                    // (the next answer is somebody else's)
                sleep(100);
        return 1;
    }
    itoa(n + 1, t);
    i = open("/tmp/w/n", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    write(i, t, strlen(t));
    close(i);
    strcpy(t, argv[1]);
    strcat(t, "~");
    out = open(t, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    while ((k = read(fd, b, sizeof b)) > 0) {
        for (i = 0; i < k && b[i] != 26; i++)
            ;
        write(out, b, i);
    }
    close(out);
    close(fd);
    rename(t, argv[1]);
    return 0;
}
