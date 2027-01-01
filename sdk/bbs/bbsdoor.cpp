// bbsdoor.cpp - a game for a caller of the BBS (plan item 259)
//
//      bbsdoor n1 /usr/bin/program its words           what bbs starts in its own place; n: telnet, t: a terminal; the line
//
//      on the PC:   tools/lcc.py sdk/bbs/bbsdoor.cpp -o BBSDOOR --pages 16
//
// The program runs on a terminal of its own (a pty), and what it writes goes to the line, what comes from there to it. When it
// ends, or nobody has touched a key for a while, this program makes room for bbs again.
//
// A game may want 96 pages, and the memory of a program never lies over that of the one which starts it, wherever that may be.
// So this program starts itself once more ("bbsdoor x /usr/bin/program its words"), and that one becomes the game: by exec a
// program may lie over all the others.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include "line.h"

enum { LONG = 6000 };                   // ten minutes: looks of a tenth of a second

int main(int argc, char **argv)
{
    char dev[12], fds[4], b[130], words[120];
    int n, pty, fd, pid = -1, c, still = 0, cr = 0, why;
    if (argc < 3 || (argv[1][0] != 'n' && argv[1][0] != 't' && argv[1][0] != 'x')) {
        puts("usage: bbsdoor is for bbs (man bbs)");
        return 2;
    }
    l_net = argv[1][0] == 'n';
    strcpy(words, "x");
    for (n = 2; n < argc; n++)
        if (strlen(words) + strlen(argv[n]) + 2 < sizeof words) {
            strcat(words, " ");
            strcat(words, argv[n]);
        }
    if (argv[1][0] == 'x') {
        exec(argv[2], words + strlen(argv[2]) + (argc > 3 ? 3 : 2));
        printf("It could not be started: %s\n", strerror_r(errno, words, 40));
        return 1;
    }
    if (l_net)
        socktimeout(0, 500);
    else
        ttymode(0, 1 << TL_NDELAY);
    pty = ptyopen();
    why = errno;
    if (pty >= 0) {
        strcpy(dev, "/dev/pts0");
        dev[8] = '0' + pty;
        fd = open(dev, O_RDWR, 0);
        fds[0] = fds[1] = fds[2] = fd;
        fds[3] = 1;
        pid = spawnfd("/usr/bin/bbsdoor", words, fds);
        why = errno;
        while (pid > 0 && !l_gone) {
            n = ptyread(fd, b, 128);
            if (n > 0) {
                still = 0;
                for (c = 0; c < n; c++) {
                    if (b[c] == '\n' && !cr)
                        raw(13);
                    cr = b[c] == 13;
                    raw(b[c]);
                }
                flush();
                continue;
            }
            if (waitpid(pid, WNOHANG))
                break;
            c = byte(3);
            if (c >= 0) {
                still = 0;
                if (c && c != 10)
                    ioctl(fd, TIOCSTI, c);
            } else if (++still > LONG)  // (nobody is there any more)
                l_gone = 1;
        }
        if (pid > 0 && l_gone)
            kill(pid, SIGKILL);
        close(fd);
        ptyclose(pty);
    }
    if (pid < 0) {
        strerror_r(why, words, 40);
        for (const char *s = "It could not be started: "; *s; s++)
            raw(*s);
        for (n = 0; words[n]; n++)
            raw(words[n]);
    }
    raw(13);
    raw(10);
    flush();
    strcpy(words, "-b 0");
    words[3] = argv[1][1];
    exec("/usr/bin/bbs", words);
    return 1;
}
