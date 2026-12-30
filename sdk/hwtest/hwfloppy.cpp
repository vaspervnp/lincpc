// hwfloppy.cpp - the disc in drive A: 12K written, the drive let go and taken again, read back and compared
#define HW_RATE
#include "hw.h"

enum { BLOCK = 512, BLOCKS = 24, LAST = 500 };  // (the last one ends within a record of the disc's)
char *g_pat, *g_buf;
const char *g_f = "/media/fd0/hwtest.tmp";

int mounted()
{
    char b[64];
    int i;
    for (i = 0; i < 8; i++)
        if (sysinfo(SI_MOUNT, i, b) >= 0 && (b[0] || b[1]) && !strcmp(b + 10, "/media/fd0"))
            return 1;
    return 0;
}

int tool(const char *name)              // mount or umount, quietly
{
    char f[4];
    int pid, nul = open("/dev/null", O_RDWR, 0);
    f[0] = nul;
    f[1] = nul;
    f[2] = nul;
    f[3] = 0;
    pid = spawnfd(name, "/media/fd0", f);
    close(nul);
    if (pid > 0)
        waitpid(pid, 0);
    return mounted();
}

int part(int k)
{
    return k == BLOCKS - 1 ? LAST : BLOCK;
}

void stamp(int k)
{
    g_pat[0] = k;
    g_pat[300] = ~k;
}

int main(int argc, char **argv)
{
    int fd, k, i, was;
    long t;
    begin(argc, argv, "floppy", "the disc in drive A: a file is written on it, and deleted again");
    g_pat = malloc(BLOCK);
    g_buf = malloc(BLOCK);
    was = mounted();
    if (!was && !tool("/bin/mount")) {
        say("  no disc in drive A that LinCPC can read\n");
        done(HW_SKIP);
    }
    for (i = 0; i < BLOCK; i++)
        g_pat[i] = i * 13 + (i >> 8);
    t = jiffies();
    fd = open(g_f, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        k = errno;
        if (!was)
            tool("/bin/umount");
        errno = k;
        if (k == EROFS || k == ENOSPC) {
            say("  the disc is full, or closed to writing\n");
            done(HW_SKIP);
        }
        badno("a file on the disc");
        done(HW_BAD);
    }
    for (k = 0; k < BLOCKS; k++) {
        stamp(k);
        if (write(fd, g_pat, part(k)) != part(k)) {
            badno("writing (is the disc closed to writing, or full?)");
            break;
        }
    }
    if (close(fd) < 0)
        badno("closing the file");
    say("  12K written: ");
    num(rate((long)BLOCK * BLOCKS, jiffies() - t));
    say(" bytes a second");
    if (tool("/bin/umount"))
        say(" (the disc stays in use)");
    else if (!tool("/bin/mount"))
        bad("the disc cannot be read any more");
    t = jiffies();
    fd = open(g_f, O_RDONLY, 0);
    if (fd < 0)
        badno("the file is not there any more");
    for (k = 0; k < BLOCKS && fd >= 0; k++) {
        i = read(fd, g_buf, BLOCK);
        stamp(k);
        if (i != part(k)) {
            badno("reading");
            break;
        }
        if (memcmp(g_buf, g_pat, i)) {
            bad("what came back is not what was written");
            break;
        }
    }
    if (fd >= 0)
        close(fd);
    say("; read: ");
    num(rate((long)BLOCK * BLOCKS, jiffies() - t));
    say("\n");
    if (unlink(g_f) < 0)
        badno("the file deleted");
    if (!was)
        tool("/bin/umount");
    done(HW_OK);
    return 0;
}
