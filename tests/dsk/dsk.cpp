// dsk.cpp - in the place of dsk for tests/deskdisc.py: writes down what it was asked, and says what dsk would say
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
int main(int argc, char **argv)
{
    int i, fd = open("/tmp/asked", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    for (i = 1; i < argc; i++) {
        write(fd, argv[i], strlen(argv[i]));
        write(fd, " ", 1);
    }
    close(fd);
    for (i = 0; i < 40; i += 2) {
        printf("\rTrack %d ", i);
        msleep(200);
    }
    if (!strcmp(argv[1], "format")) {
        printf("\rThe disc is closed to writing\n");
        return 1;
    }
    printf("\r40 tracks written and read back, 9 sectors with errors\n");
    return 0;
}
