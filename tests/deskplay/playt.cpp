// playt.cpp - a game for tests/deskplay.py (plan item 192): it takes the whole screen in Mode 0,
// fills it with a pattern the test knows, waits until SPACE is down, gives the screen back and
// leaves a file that says how it went.
//
//      playt [pages]           pages: so much more memory is asked for and written (a large game)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <gfx.h>

void say(const char *s)
{
    int fd = open("/tmp/playt.out", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        write(fd, s, strlen(s));
        close(fd);
    }
}

int main(int argc, char **argv)
{
    char keys[10];
    int n = argc > 1 ? atoi(argv[1]) : 0, sum = 0;
    char *big = n ? (char *)malloc(n * 256) : 0;        // (its memory lies over the desktop's)
    if (n && !big) {
        say("no memory\n");
        return 1;
    }
    for (int i = 0; i < n * 256; i++)
        big[i] = i * 7;
    if (gfx_open(0) < 0) {
        say("no screen\n");
        return 1;
    }
    gfx_fill(gfx_at(0, 0), 0xC3, 80, 100);
    gfx_fill(gfx_at(0, 100), 0x3C, 80, 100);
    for (int f = 0; f < 3000; f++) {    // (a minute at most)
        gfx_wait();
        gfx_keys(keys);
        if (gfx_key(keys, KEY_SPACE))
            break;
    }
    gfx_close();
    for (int i = 0; i < n * 256; i++)
        sum += (big[i] & 255) == ((i * 7) & 255);
    say(sum == n * 256 ? "played\n" : "memory changed\n");
    return 0;
}
