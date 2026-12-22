// ram.cpp - where the installed programs live: the SD card's /usr, or /usr in RAM (plan item 117)
//
//      ram             the programs in RAM from now on (copied there from the card now)
//      noram           the programs on the SD card from now on (what was put in RAM copied there)
//      ram -s          where they are, and why
//      ram -b          at boot (/etc/rc, after mount /usr): in RAM when that is the choice
//      ram -i          puts the line of ram -b into /etc/rc (cpk runs it when it installs cpk)
//      ram -p [N]      the share of the Z80's time the save of LINCPC.SAV takes, 1 to 100 per cent
//                      (plan item 153; 33 unless set, kept in /etc/savecpu, put in force by ram -b)
//
//      on the PC:   tools/lcc.py sdk/cpk/ram.cpp -o RAM --pages 28   (noram: noram.cpp, the same with NORAM)
//
// With an M4 Board /etc/rc mounts the card's /usr: what cpk installs is on the card, and a program
// is read through the board each time it starts. In RAM (the RAM file system's /usr, saved in
// LINCPC.SAV with the rest of it) a program starts at once, but takes memory and makes the save
// larger, so the machine is longer in coming up after a reboot. The choice: the card, unless ram
// said RAM (/etc/ram; plan item 167: until cpk 1.7 it was RAM above 1088K, and a machine with
// forty packages took minutes to boot). The RAM /usr is a copy of the card's the first time
// (/etc/ramusr says it is there), and when there is not room for it with 256K left free the programs
// stay on the card. noram copies what is in RAM to the card and frees the memory.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>

enum { MT_M4FS = 5, KEEP_K = 256 };    // (MT_M4FS: a mount's kind, src/defs.asm FS_M4FS)
const char *g_marker = "/etc/ramusr";   // the RAM /usr holds the programs
char g_buf[512];
int g_files;                            // files copied

char *find(char *s, const char *w)      // where w is in s, 0 if not
{
    int n = strlen(w);
    for (; *s; s++)
        if (!memcmp(s, w, n))
            return s;
    return 0;
}

int exists(const char *p)
{
    struct stat st;
    return stat(p, &st) >= 0;
}

int on_card(const char *p)              // a mount point (/usr, /mnt) that has the SD card mounted on it
{                                       // (stat sees the directory under the mount: the mount table)
    char b[64];
    for (int slot = 0; slot < 8; slot++)
        if (sysinfo(SI_MOUNT, slot, b) >= 0 && (b[0] || b[1]) && !strcmp(b + 10, p))
            return b[2] == MT_M4FS;
    return 0;
}

int u16(const char *p)
{
    return (p[0] & 255) | (p[1] & 255) << 8;
}

int mem_k()                             // the machine's RAM in K
{
    char b[64];
    return sysinfo(SI_MEM, 0, b) < 0 ? 0 : u16(b);
}

int free_k()                            // free memory for files, in K
{
    char b[64];
    return sysinfo(SI_MEM, 0, b) < 0 ? 0 : u16(b + 4) / 4;
}

int want_ram()                          // 1: the programs belong in RAM: ram said so
{
    return exists("/etc/ram");
}

int run(const char *prog, const char *args)     // a command of the system, to its end: 0 when it went well
{
    int pid = spawn(prog, args), st = 0;
    if (pid < 0)
        return -1;
    while (wait(&st) != pid)
        ;
    return st ? -1 : 0;
}

// a directory's names, read whole before anything else is opened (the M4 Board lists one directory at
// a time): into g_names from g_ntop, each with its 0; the caller takes them back (g_ntop = where)
enum { NAMES = 4096 };
char g_names[NAMES];
int g_ntop;

int list(const char *dir, int *count)  // where they start, -1 when dir cannot be read
{
    char name[16];
    int d = opendir(dir), at = g_ntop, n = 0;
    if (d < 0)
        return -1;
    while (readdir(d, name)) {
        int l = strlen(name);
        if (!strcmp(name, ".") || !strcmp(name, ".."))
            continue;
        if (g_ntop + l + 1 > NAMES)
            break;
        strcpy(g_names + g_ntop, name);
        g_ntop += l + 1;
        n++;
    }
    close(d);
    *count = n;
    return at;
}

void join(char *to, const char *dir, const char *name)
{
    strcpy(to, dir);
    if (strcmp(dir, "/"))
        strcat(to, "/");
    strcat(to, name);
}

long tree_k(const char *dir)            // the files below dir, in K (each rounded up)
{
    char p[64];
    long k = 0;
    int n, at = list(dir, &n), top = at;
    if (at < 0)
        return 0;
    for (; n > 0; n--, at += strlen(g_names + at) + 1) {
        const char *name = g_names + at;
        if (strlen(dir) + strlen(name) + 2 > sizeof p)
            continue;
        join(p, dir, name);
        struct stat st;
        if (stat(p, &st) < 0)
            continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
            k += tree_k(p);
        else
            k += ((long)st.st_sizehi << 16 | st.st_size) / 1024 + 1;
    }
    g_ntop = top;
    return k;
}

int copy_file(const char *from, const char *to, int mode)
{
    int in = open(from, O_RDONLY, 0);
    if (in < 0)
        return -1;
    unlink(to);
    int out = open(to, O_WRONLY | O_CREAT | O_TRUNC, mode & 0777);
    if (out < 0) {
        close(in);
        return -1;
    }
    int n, bad = 0;
    while ((n = read(in, g_buf, sizeof g_buf)) > 0)
        if (write(out, g_buf, n) != n) {
            bad = 1;
            break;
        }
    close(in);
    close(out);
    if (bad || n < 0) {
        unlink(to);
        return -1;
    }
    chmod(to, mode & 07777);
    g_files++;
    return 0;
}

int copy_tree(const char *from, const char *to) // what is in from into to (made if need be)
{
    char a[64], b[64];
    struct stat st;
    if (stat(from, &st) < 0)
        return -1;
    if (!exists(to) && mkdir(to, st.st_mode & 0777) < 0)
        return -1;
    int n, at = list(from, &n), top = at;
    if (at < 0)
        return -1;
    int r = 0;
    for (; r == 0 && n > 0; n--, at += strlen(g_names + at) + 1) {
        const char *name = g_names + at;
        if (strlen(from) + strlen(name) + 2 > sizeof a || strlen(to) + strlen(name) + 2 > sizeof b)
            continue;
        join(a, from, name);
        join(b, to, name);
        if (stat(a, &st) < 0)
            continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR)
            r = copy_tree(a, b);
        else if (copy_file(a, b, st.st_mode) < 0) {
            char why[40];
            strerror_r(errno, why, sizeof why);
            printf("ram: %s: %s\n", b, why);
            r = -1;
        }
    }
    g_ntop = top;
    return r;
}

void rm_below(const char *dir)          // everything below dir (dir itself stays)
{
    char p[64];
    int n, at = list(dir, &n), top = at;
    if (at < 0)
        return;
    for (; n > 0; n--, at += strlen(g_names + at) + 1) {
        const char *name = g_names + at;
        if (strlen(dir) + strlen(name) + 2 > sizeof p)
            continue;
        join(p, dir, name);
        struct stat st;
        if (stat(p, &st) >= 0 && (st.st_mode & S_IFMT) == S_IFDIR) {
            rm_below(p);
            rmdir(p);
        } else
            unlink(p);
    }
    g_ntop = top;
}

void touch(const char *p)
{
    int fd = open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0)
        close(fd);
}

int card_root()                         // the card's top at /mnt: 0, or -1 without a card
{
    if (!on_card("/mnt"))
        run("/bin/mount", "/mnt");
    return on_card("/mnt") && exists("/mnt/usr") ? 0 : -1;
}

// the programs into RAM: the card's /usr unmounted, and the first time copied to the RAM /usr
int to_ram(int quiet)
{
    if (!on_card("/usr")) {
        if (!quiet)
            printf("ram: the programs are in RAM already\n");
        return 0;
    }
    if (exists(g_marker)) {             // (copied before: the RAM /usr is theirs)
        if (run("/bin/umount", "/usr") < 0) {
            printf("ram: /usr cannot be unmounted: the programs stay on the SD card\n");
            return 1;
        }
        if (!quiet)
            printf("ram: the programs are in RAM\n");
        return 0;
    }
    if (card_root() < 0) {              // (the card's /usr as /mnt/usr: /usr itself names the
        printf("ram: the SD card's /usr cannot be reached: the programs stay there\n");  // directory
        return 1;                       // under the mount, for stat and opendir)
    }
    long need = tree_k("/mnt/usr");
    int have = free_k();
    if (need + KEEP_K > have) {
        printf("ram: the programs take %ldK and %dK is free (%dK must stay free): they stay on the SD card\n",
               need, have, KEEP_K);
        return 1;
    }
    printf("ram: copying the programs (%ldK) from the SD card into RAM...\n", need);
    if (run("/bin/umount", "/usr") < 0) {
        printf("ram: the SD card's /usr cannot be reached: the programs stay there\n");
        run("/bin/mount", "/usr");
        return 1;
    }
    rm_below("/usr");                   // (what was hidden under the mount: an older copy)
    if (copy_tree("/mnt/usr", "/usr") < 0) {
        printf("ram: not enough room in RAM: the programs stay on the SD card\n");
        rm_below("/usr");
        run("/bin/mount", "/usr");
        return 1;
    }
    touch(g_marker);
    printf("ram: %d files in RAM; saving...\n", g_files);
    sync();
    return 0;
}

// the programs onto the card: what is in RAM copied there, the RAM /usr emptied, the card's mounted
int to_card()
{
    if (on_card("/usr")) {
        if (exists(g_marker) && run("/bin/umount", "/usr") == 0) {   // (a copy hidden under it: freed)
            rm_below("/usr");
            unlink(g_marker);
            run("/bin/mount", "/usr");
        }
        printf("ram: the programs are on the SD card\n");
        return 0;
    }
    if (card_root() < 0) {
        printf("ram: no SD card (an M4 Board's) for them\n");
        return 1;
    }
    printf("ram: copying the programs from RAM to the SD card...\n");
    if (copy_tree("/usr", "/mnt/usr") < 0) {
        printf("ram: the SD card did not take them all: they stay in RAM\n");
        return 1;
    }
    rm_below("/usr");
    unlink(g_marker);
    if (run("/bin/mount", "/usr") < 0) {
        printf("ram: /usr cannot be mounted from the SD card\n");
        return 1;
    }
    printf("ram: %d files on the SD card; saving...\n", g_files);
    sync();
    return 0;
}

// The save of the whole image (LINCPC.SAV) sleeps between its writes, so that the machine does not
// stand still: `work` jiffies of writing, `idle` asleep (the kernel's k2/pace.asm, with a RAM
// expansion). N per cent of the time: up to 50, a jiffy worked and 100/N - 1 asleep; above, a jiffy
// asleep for every N/(100-N) worked; 100, no pauses. The save is as many times longer.
const char *g_pace = "/etc/savecpu";

int pace_set(int n)                     // n per cent in force: 0, or -1 (no RAM expansion, not root)
{
    int work = 1, idle = 0;
    if (mem_k() <= 128)
        return -1;
    if (n <= 50)
        idle = (100 + n / 2) / n - 1;
    else if (n < 100) {
        work = (n + (100 - n) / 2) / (100 - n);
        idle = 1;
    }
    return savepace(work, idle) < 0 ? -1 : 0;
}

int pace_now()                          // per cent, as the kernel has it; -1 without a RAM expansion
{
    if (mem_k() <= 128)
        return -1;
    int v = savepace(0, 0);
    if (v < 0)
        return -1;
    int work = v >> 8 & 255, idle = v & 255;
    return (100 * work + (work + idle) / 2) / (work + idle);
}

int pace_file()                         // what /etc/savecpu says, 0 without one
{
    char b[8];
    int fd = open(g_pace, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    int n = read(fd, b, sizeof b - 1);
    close(fd);
    b[n < 0 ? 0 : n] = 0;
    n = atoi(b);
    return n >= 1 && n <= 100 ? n : 0;
}

void pace_say()
{
    int n = pace_now();
    if (n < 0)
        printf("The save of LINCPC.SAV takes all of the Z80's time (no RAM expansion): the machine waits for it.\n");
    else
        printf("The save of LINCPC.SAV takes %d%% of the Z80's time (ram -p N: 1 to 100).\n", n);
}

// ram -i, as cpk installs a new ram: with the programs in RAM the one that /etc/rc runs at boot is
// the card's (/usr is the card's until ram -b unmounts it), the one of the day they were copied. The
// new ones go there too, or a machine that has its programs in RAM from the time that was the
// choice above 1088K would keep them there: the old ram -b says RAM
void renew()
{
    if (on_card("/usr") || !exists(g_marker) || card_root() < 0)
        return;
    copy_file("/usr/bin/ram", "/mnt/usr/bin/ram", 0755);
    copy_file("/usr/bin/noram", "/mnt/usr/bin/noram", 0755);
}

int add_rc()                            // the line of ram -b after mount /usr in /etc/rc
{
    char rc[600], out[680];
    int fd = open("/etc/rc", O_RDONLY, 0);
    int n = fd < 0 ? -1 : read(fd, rc, sizeof rc - 1);
    if (fd >= 0)
        close(fd);
    if (n < 0)
        return 1;
    rc[n] = 0;
    if (find(rc, "ram -b"))
        return 0;
    const char *line = "[ -f /usr/bin/ram ] && ram -b\n";
    char *m = find(rc, "mount /usr\n");
    int at = m ? m - rc + 11 : n;       // (after mount /usr, else at the end)
    memcpy(out, rc, at);
    strcpy(out + at, line);
    strcat(out, rc + at);
    fd = open("/etc/rc", O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (fd < 0)
        return 1;
    write(fd, out, strlen(out));
    close(fd);
    return 0;
}

int main(int argc, char **argv)
{
#ifdef NORAM
    const char *me = "noram";
    int off = 1;
#else
    const char *me = "ram";
    int off = 0;
#endif
    const char *opt = argc > 1 ? argv[1] : "";
    if (!strcmp(opt, "-s")) {
        printf("The programs (/usr) are %s. Chosen: %s.\n",
               on_card("/usr") ? "on the SD card" : "in RAM",
               exists("/etc/ram") ? "RAM (ram)" : exists("/etc/noram") ? "the SD card (noram)"
               : "the SD card, where they are unless ram puts them in RAM");
        pace_say();
        return 0;
    }
    if (!strcmp(opt, "-p") && argc < 3) {
        pace_say();
        return 0;
    }
    if (geteuid() != 0) {
        printf("%s: only root chooses where the programs are\n", me);
        return 1;
    }
    if (!strcmp(opt, "-i")) {
        renew();
        return add_rc();
    }
    if (!strcmp(opt, "-b")) {
        int n = pace_file();
        if (n)
            pace_set(n);
        if (want_ram())
            return to_ram(1);
        if (exists(g_marker)) {         // in RAM since the time that was the choice above 1088K, and
            run("/bin/umount", "/usr"); // nobody said ram: onto the card, with what was put there since
            return to_card();
        }
        return 0;
    }
    if (!strcmp(opt, "-p")) {
        int n = atoi(argv[2]);
        if (n < 1 || n > 100) {
            printf("ram: -p takes 1 to 100 (per cent of the Z80's time for the save of LINCPC.SAV)\n");
            return 1;
        }
        if (pace_set(n) < 0) {
            printf("ram: this machine has no RAM expansion: its save takes all of the time\n");
            return 1;
        }
        char b[8];
        int k = 0;
        if (n >= 100)
            b[k++] = '1';
        if (n >= 10)
            b[k++] = '0' + n / 10 % 10;
        b[k++] = '0' + n % 10;
        b[k++] = '\n';
        b[k] = 0;
        int fd = open(g_pace, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (fd >= 0) {
            write(fd, b, strlen(b));
            close(fd);
        }
        pace_say();
        return 0;
    }
    if (opt[0]) {
        printf("usage: ram [-s] | ram -p [N] | noram   (the programs in RAM or on the SD card; the save's share of the time)\n");
        return 1;
    }
    if (off) {
        touch("/etc/noram");
        unlink("/etc/ram");
        return to_card();
    }
    unlink("/etc/noram");
    touch("/etc/ram");
    return to_ram(0);
}
