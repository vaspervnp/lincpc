// cpkrom.cpp - cpk out of the ROMs (plan item 77)
//
//      cpkrom          write /usr/bin/cpk from the ROMs LCP1, LCP2 and LCP3
//      cpkrom -b       the same at boot (/etc/rc): only when /usr/bin/cpk is not there; quiet
//                      without the ROMs, and then it deletes itself to give its memory back
//                      (a 128K CPC counts its pages)
//
// The package manager is 35K: it does not fit in the boot ROM beside the kernel and the seed,
// so it has three ROMs of its own, LCP1 to LCP3 (src/rom/roms.asm), in any slots 0-31: the
// signature at #C004, the length of the part at #C008, the bytes from #C010. System call 62
// (romread) reads them 128 bytes at a time. With an M4 Board /usr is the SD card, so this
// happens once; it lives in the seed root file system, as /etc/cpkrom.
//
//      tools/lcc.py sdk/examples/cpkrom.cpp -o CPKROM
#include <string.h>
#include <unistd.h>
#include <fcntl.h>

int romread(int slot, unsigned addr, void *buf, int n);

const char *g_to = "/usr/bin/cpk";

void say(const char *s)
{
    write(1, s, strlen(s));
}

int find(const char *sig)               // the slot of the ROM with this signature, or -1
{
    char b[4];
    int s;
    for (s = 0; s < 32; s++)
        if (romread(s, 0xC004, b, 4) == 4 && memcmp(b, sig, 4) == 0)
            return s;
    return -1;
}

int copy(int fd, int slot)              // a ROM's part of the program into fd: 0, or -1
{
    char b[128];
    unsigned at = 0xC010, len;
    int n;
    if (romread(slot, 0xC008, b, 2) != 2)
        return -1;
    len = (b[0] & 255) | (b[1] & 255) << 8;
    if (len > 0x3FF0)
        return -1;
    while (len) {
        n = len > 128 ? 128 : len;
        if (romread(slot, at, b, n) != n || write(fd, b, n) != n)
            return -1;
        at += n;
        len -= n;
    }
    return 0;
}

int main(int argc, char **argv)
{
    int boot = argc > 1 && strcmp(argv[1], "-b") == 0;
    int s1, s2, s3, fd;
    if (boot) {
        fd = open(g_to, O_RDONLY, 0);
        if (fd >= 0) {
            close(fd);
            return 0;
        }
    }
    s1 = find("LCP1");
    s2 = find("LCP2");
    s3 = find("LCP3");
    if (s1 < 0 || s2 < 0 || s3 < 0) {
        if (boot) {
            unlink("/etc/cpkrom");
            return 0;
        }
        say("cpkrom: no ROMs LCP1 to LCP3\n");
        return 1;
    }
    fd = open(g_to, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0 || copy(fd, s1) || copy(fd, s2) || copy(fd, s3)) {
        if (fd >= 0)
            close(fd);
        unlink(g_to);
        say("cpkrom: cannot write /usr/bin/cpk\n");
        return 1;
    }
    close(fd);
    chmod(g_to, 0755);
    say("cpkrom: /usr/bin/cpk from the ROMs\n");
    return 0;
}
