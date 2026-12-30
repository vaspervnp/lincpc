// hwtest.cpp - does LinCPC do on this CPC what it does in the emulators? (plan item 227, docs/HWTEST.md)
//
//      hwtest                  all the tests, and a report: /mnt/hwtest.txt (the SD card), or on the disc
//      hwtest memory card      some of them: machine memory clock card floppy network screen sound keys mouse
//      hwtest -a               those that need nobody in front of the machine
//      hwtest -b DIR           from the test disc's /etc/rc: the programs are in DIR; the system is also saved
//                              and looked at after a reset
//
// Every test is a program of its own (hw.h says why). This one starts them, and counts.
#define HW_KEY
#include "hw.h"

enum { TESTS = 10, ALONE = 5 };          // (the first ALONE need nobody)
const char *g_name[TESTS] = {"machine", "memory", "clock", "card", "floppy", "network", "screen", "sound", "keys", "mouse"};
const char *g_prog[TESTS] = {"hwinfo", "hwmem", "hwclock", "hwcard", "hwfloppy", "hwnet", "hwscreen", "hwsound", "hwkeys", "hwmouse"};
const char *g_says[4] = {"ok", "FAILED", "not here", "nobody answered"};
char g_dir[32], g_path[48], g_args[48];

int run(const char *prog, const char *more)     // a test: how it ended
{
    int pid, st = HW_BAD;
    strcpy(g_path, g_dir);
    strcat(g_path, "/");
    strcat(g_path, prog);
    strcpy(g_args, h_rep);
    strcat(g_args, more);
    pid = spawn(g_path, g_args);
    if (pid < 0) {
        badno(g_path);
        flush();
        return HW_BAD;
    }
    while (wait(&st) != pid)
        ;
    ttymode(0, COOKED);
    return st > 3 ? HW_BAD : st;
}

int there(const char *p)
{
    struct stat st;
    return stat(p, &st) >= 0;
}

int mounted(const char *p)
{
    int i;
    for (i = 0; i < 8; i++)
        if (sysinfo(SI_MOUNT, i, h_out) >= 0 && (h_out[0] || h_out[1]) && !strcmp(h_out + 10, p))
            return 1;
    return 0;
}

int place(const char *dir, const char *file, int fresh)   // can the report be there?
{
    int fd, pid;
    char q[4];
    if (!mounted(dir)) {
        q[0] = q[1] = q[2] = fd = open("/dev/null", O_RDWR, 0);
        q[3] = 0;
        pid = spawnfd("/bin/mount", dir, q);
        close(fd);
        if (pid > 0)
            waitpid(pid, 0);
        if (!mounted(dir))
            return 0;
    }
    strcpy(h_rep, file);
    if (fresh)
        unlink(file);
    fd = open(file, O_WRONLY | O_CREAT | O_APPEND, 0644);
    if (fd < 0) {
        h_rep[0] = 0;
        return 0;
    }
    close(fd);
    return 1;
}

void where()
{
    say("\nThe report is ");
    if (!h_rep[0])
        say("nowhere: no SD card, and no disc that can be written to.\n");
    else if (!memcmp(h_rep, "/mnt", 4))
        say("HWTEST.TXT, on the SD card.\n");
    else if (!memcmp(h_rep, "/media", 6))
        say("HWTEST.TXT, on the disc in drive A.\n");
    else {
        say(h_rep);
        say("\n");
    }
}

int main(int argc, char **argv)
{
    int i, k, auto_ = 0, some = 0, second, count[4];
    char st[TESTS], want[TESTS];
    int boot = 0;
    h_out = malloc(400);
    strcpy(g_dir, "/usr/lib/hwtest");
    memset(want, 0, TESTS);
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-a"))
            auto_ = 1;
        else if (!strcmp(argv[i], "-b") && i + 1 < argc && strlen(argv[i + 1]) < 32) {
            strcpy(g_dir, argv[++i]);
            boot = 1;
        } else {
            for (k = 0; k < TESTS; k++)
                if (!strcmp(argv[i], g_name[k]))
                    break;
            if (k == TESTS) {
                puts("usage: hwtest [-a] [machine memory clock card floppy network screen sound keys mouse]");
                return 1;
            }
            want[k] = 1;
            some = 1;
        }
    }
    if (geteuid()) {
        puts("hwtest: only root can test the machine (sudo hwtest)");
        return 1;
    }
    second = boot && there("/root/hwsave.bin");
    scr("\033c");
    if (!place("/mnt", "/mnt/HWTEST.TXT", !second) && !place("/media/fd0", "/media/fd0/hwtest.txt", !second)) {
        strcpy(h_rep, "/root/hwtest.txt");
        if (!second)
            unlink(h_rep);
    }
    if (second) {
        i = run("hwsave", " 2");
        say(i ? "\nThe saved system: FAILED\n" : "\nThe saved system: ok. That was all.\n");
        where();
        flush();
        scr("The CPC can be switched off.\n");
        key(600);
        return 0;
    }
    say("LinCPC on a real machine: hwtest 1.0\n");
    flush();
    memset((char *)count, 0, sizeof(count));
    for (i = 0; i < TESTS; i++) {
        st[i] = 255;
        if (some ? !want[i] : auto_ && i >= ALONE)
            continue;
        st[i] = run(g_prog[i], "");
        count[st[i]]++;
    }
    say("\n---- all together ----\n");
    for (i = 0; i < TESTS; i++)
        if (st[i] != 255) {
            say("  ");
            say(g_name[i]);
            for (k = strlen(g_name[i]); k < 9; k++)
                say(" ");
            say(g_says[st[i]]);
            say("\n");
        }
    where();
    flush();
    if (boot && !some)
        run("hwsave", " 1");
    if (boot)
        key(600);
    return count[HW_BAD] ? 1 : 0;
}
