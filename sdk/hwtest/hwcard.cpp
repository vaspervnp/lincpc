// hwcard.cpp - the SD card through the M4 Board: a file longer than 64K written, read back, read from the
// middle; names, folders, modes; and how fast
#define HW_RATE
#include "hw.h"

enum { BLOCK = 1024, KB = 80 };
char *g_pat, *g_buf;
const char *g_dir = "/mnt/hwtest.tmp";
const char *g_a = "/mnt/hwtest.tmp/a.bin", *g_b = "/mnt/hwtest.tmp/b.bin";

void stamp(int k)
{
    g_pat[0] = k;
    g_pat[513] = ~k;
}

void speed(const char *what, long time)
{
    say(what);
    num(rate((long)KB * 1024, time));
    say(" bytes a second");
}

int main(int argc, char **argv)
{
    char b[64], names[20];
    struct stat st;
    int fd, k, i, mounted = 0, found;
    long t;
    begin(argc, argv, "card", "the SD card of the M4 Board");
    g_pat = malloc(BLOCK);
    g_buf = malloc(BLOCK);
    sysinfo(SI_HW, 0, b);
    if (!b[0]) {
        say("  no M4 Board\n");
        done(HW_SKIP);
    }
    for (i = 0; i < 8; i++)
        if (sysinfo(SI_MOUNT, i, b) >= 0 && (b[0] || b[1]) && !strcmp(b + 10, "/mnt"))
            mounted = 1;
    if (!mounted) {
        k = spawn("/bin/mount", "/mnt");
        if (k > 0)
            waitpid(k, 0);
    }
    unlink(g_a);
    unlink(g_b);
    rmdir(g_dir);
    if (mkdir(g_dir, 0755) < 0 && stat(g_dir, &st) < 0) {
        badno("a folder on the card");
        done(HW_BAD);
    }
    for (i = 0; i < BLOCK; i++)
        g_pat[i] = i * 7 + (i >> 8);
    t = jiffies();
    fd = open(g_a, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        badno("a file on the card");
    for (k = 0; k < KB && fd >= 0; k++) {
        stamp(k);
        if (write(fd, g_pat, BLOCK) != BLOCK) {
            badno("writing");
            break;
        }
    }
    if (fd >= 0)
        close(fd);
    speed("  80K written: ", jiffies() - t);
    t = jiffies();
    fd = open(g_a, O_RDONLY, 0);
    for (k = 0; k < KB && fd >= 0; k++) {
        i = read(fd, g_buf, BLOCK);
        stamp(k);
        if (i != BLOCK) {
            badno("reading");
            break;
        }
        if (memcmp(g_buf, g_pat, BLOCK)) {
            bad("what came back is not what was written");
            break;
        }
    }
    speed("; read: ", jiffies() - t);
    say("\n");
    if (fd >= 0) {
        for (i = 0; i < 3; i++) {       // from the middle: beyond 64K, back, and beyond again
            k = i == 0 ? 71 : i == 1 ? 3 : 66;
            stamp(k);
            if (lseekl(fd, (long)k * 1024) < 0 || read(fd, g_buf, BLOCK) != BLOCK || memcmp(g_buf, g_pat, BLOCK))
                bad("read from the middle, it is another place");
        }
        close(fd);
    }
    if (stat(g_a, &st) < 0 || st.st_sizehi != 1 || st.st_size != (unsigned)(KB - 64) * 1024)
        bad("the file's length");
    if (rename(g_a, g_b) < 0 || stat(g_a, &st) >= 0 || stat(g_b, &st) < 0)
        bad("a file renamed");
    if (chmod(g_b, 0600) < 0 || stat(g_b, &st) < 0 || (st.st_mode & 0777) != 0600)
        bad("a file's mode (PERM.SAV)");
    found = 0;
    fd = opendir(g_dir);
    while (fd >= 0 && readdir(fd, names) > 0)
        if (!strcmp(names, "b.bin"))
            found++;
    if (fd >= 0)
        close(fd);
    if (found != 1)
        bad("the folder's list");
    if (unlink(g_b) < 0)
        badno("a file deleted");
    unlink("/mnt/hwtest.tmp/perm.sav");
    if (rmdir(g_dir) < 0)               // (1984 on Windows cannot: its remove() is for files)
        badno("the folder deleted");
    done(HW_OK);
    return 0;
}
