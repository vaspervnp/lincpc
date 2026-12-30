// hwsave.cpp - does the system come back after a reset? hwsave REPORT 1 leaves a file and saves the system;
// after the next start, hwsave REPORT 2 looks at it. (The test disc only: it saves under a name of its own.)
#ifndef BACK                            // (hwback.cpp: without what the plain 6128 has no room for)
#define HW_RATE
#define HW_ASK
#define HW_KEY
#endif
#include "hw.h"

enum { SIZE = 2000, PIECE = 250 };
char *g_a, *g_b;
const char *g_f = "/root/hwsave.bin";

int main(int argc, char **argv)
{
    int fd, i, n;
    struct stat st;
#ifndef BACK
    long t;
#endif
    int second = argc > 2 && argv[2][0] == '2';
    begin(argc, argv, "save", second ? "the system after a reset" : "the system saved, for the next start");
    g_a = malloc(SIZE);
    g_b = malloc(PIECE);
    srand(28);
    for (i = 0; i < SIZE; i++)
        g_a[i] = rand() >> 4;
    if (!second) {
        fd = open(g_f, O_WRONLY | O_CREAT | O_TRUNC, 0640);
        if (fd < 0 || write(fd, g_a, SIZE) != SIZE)
            badno("a file in /root");
        if (fd >= 0)
            close(fd);
#ifndef BACK
        t = jiffies();
        if (sync() < 0)
            badno("the system saved");
        say("  saved in ");
        tenths((jiffies() - t) / 5);
        say(" s\n");
        flush();
        if (!h_bad && yes("Restart the CPC now, to see whether it comes back?") == 1) {
            scr("\n  When BASIC is there, start LinCPC as before (RUN\"LINCPC\").\n");
            sleep(4);
            if (spawn("/sbin/reboot", "") > 0)
                sleep(60);
        }
#endif
        done(HW_OK);
    }
    if (stat(g_f, &st) < 0)
        bad("the file of before the reset is gone");
    else {
        if ((st.st_mode & 0777) != 0640)
            bad("its mode is another");
        fd = open(g_f, O_RDONLY, 0);
        if (fd < 0)
            badno("the file does not open");
        for (n = 0; fd >= 0 && n < SIZE; n += PIECE)
            if (read(fd, g_b, PIECE) != PIECE || memcmp(g_a + n, g_b, PIECE))
                break;
        if (fd >= 0)
            close(fd);
        if (n != SIZE || st.st_size != SIZE) {
            bad("the file came back changed");
            say("  from byte ");
            num(n);
            say(" of ");
            num(st.st_size);
            say("\n");
        } else
            say("  the file of before the reset is there, whole\n");
        unlink(g_f);
    }
    done(HW_OK);
    return 0;
}
