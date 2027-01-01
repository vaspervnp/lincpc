// bbsd.cpp - bbsd: answers who calls the BBS (plan item 259); each caller gets a bbs (bbs.cpp) of their own
//
//      bbsd                the service (service bbs start)
//      bbsd --install      a line in /etc/svctab, the user bbs and /etc/bbs.conf (cpk runs this)
//
//      on LinCPC:  tools/lcc.py sdk/bbs/bbsd.cpp -o BBSD --pages 18
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include "../desk/pwcheck.h"
#include "conf.h"

char *on_file(int k)                    // DIR/onK: who is on line K
{
    char t[6];
    strcpy(t, "on0");
    t[2] = '0' + k;
    return in_dir(t);
}

int serve()                             // the service: lines that wait, and who calls gets one
{
    int pid[3], k, s, c, n, gid, uid;
    char fds[4], word[8];
    uid = uid_of(g_who, &gid);
    if (uid <= 0) {
        printf("bbs: there is no user %s (bbs --install)\n", g_who);
        return 1;
    }
    for (k = 0; k < 4; k++)
        unlink(on_file(k));
    rmdir(in_dir("lock"));
    unlink(in_dir("talk"));
    become();
    printf("bbs: waiting for calls on port %d\n", g_port);
    for (k = 0; k < 3; k++)
        pid[k] = 0;
    for (;;) {
        for (n = k = 0; k < g_lines; k++) {
            if (pid[k] > 0 && waitpid(pid[k], WNOHANG))
                pid[k] = 0;
            n += pid[k] > 0;
        }
        if (n == g_lines) {
            sleep(1);
            continue;
        }
        s = socket(SOCK_STREAM);
        if (s < 0 || bind(s, g_port) < 0 || listen(s) < 0) {
            if (s >= 0)
                close(s);
            sleep(2);
            continue;
        }
        socktimeout(s, 3000);           // (a minute: then who has gone meanwhile is seen)
        do {
            c = accept(s);
            for (k = 0; k < g_lines; k++)
                if (pid[k] > 0 && waitpid(pid[k], WNOHANG))
                    pid[k] = 0;
        } while (c < 0 && errno == ETIMEDOUT);
        if (c >= 0) {
            for (k = 0; pid[k] > 0; k++)
                ;
            strcpy(word, "-l 1");
            word[3] = '1' + k;
            fds[0] = fds[1] = fds[2] = c;
            fds[3] = 1;
            pid[k] = spawnfd("/usr/bin/bbs", word, fds);
            close(c);
        }
        if (c != s)
            close(s);
    }
}

const char *g_first[3] = {
    "# bbs, a board where others call by telnet (man bbs; service bbs start)\nname A BBS on an Amstrad\nport 6400\nlines 2\nminutes 60\n"
    "dir /var/bbs\nuser bbs\n# new no: nobody new gets in. uploads no: nobody sends files\nnew yes\nuploads yes\n",
    "board General\nboard Amstrad CPC\nboard For sale, wanted\n# door NAME|PROGRAM ITS WORDS: a program that wants no more than a terminal\n",
    "Welcome! This board runs on an Amstrad CPC with LinCPC.\nWrite NEW if this is your first call.\n" };

int install()
{
    struct stat st;
    int fd, n, i, gid = 0, uid;
    fd = open("/etc/svctab", O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, g_conf, CONFIG - 1);
    if (fd >= 0)
        close(fd);
    g_conf[n > 0 ? n : 0] = 0;
    for (i = 0; i < n; i++)
        if ((!i || g_conf[i - 1] == '\n') && begins(g_conf + i, "bbs:"))
            break;
    if (i >= n) {
        fd = open("/etc/svctab", O_WRONLY | O_APPEND | O_CREAT, 0644);
        if (n > 0 && g_conf[n - 1] != '\n')
            write(fd, "\n", 1);
        write(fd, "bbs:/usr/bin/bbsd\n", 18);
        close(fd);
    }
    if (stat(CONF, &st) < 0) {
        fd = open(CONF, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        write(fd, g_first[0], strlen(g_first[0]));
        write(fd, g_first[1], strlen(g_first[1]));
        if (stat("/usr/share/story/lastdisc.z3", &st) == 0)
            write(fd, "door The last disc, an adventure|/usr/bin/story /usr/share/story/lastdisc.z3\n", 77);
        close(fd);
    }
    settings();
    if (uid_of(g_who, &gid) < 0) {
        n = spawn("/sbin/useradd", g_who);
        if (n > 0)
            waitpid(n, 0);
    }
    uid = uid_of(g_who, &gid);
    if (uid < 0) {
        printf("bbs: the user %s could not be made\n", g_who);
        return 1;
    }
    mkdir(g_dir, 0700);
    mkdir(in_dir("files"), 0700);
    if (stat(in_dir("welcome.txt"), &st) < 0) {
        fd = open(in_dir("welcome.txt"), O_WRONLY | O_CREAT | O_TRUNC, 0600);
        write(fd, g_first[2], strlen(g_first[2]));
        close(fd);
        chown(in_dir("welcome.txt"), uid, gid);
    }
    chown(g_dir, uid, gid);
    chown(in_dir("files"), uid, gid);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "--install"))
        return install();
    if (argc > 1) {
        puts("usage: bbsd   (man bbs; service bbs start)");
        return 2;
    }
    settings();
    return serve();
}
