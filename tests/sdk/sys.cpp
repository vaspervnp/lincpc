// sys.cpp - the kernel calls through the library (LinCPC only)
// expect: args 3 one two
// expect: size 18 reg 1
// expect: read 18 [line]
// expect: missing -1 2
// expect: from a child
// expect: child 1 0
// expect: own 1000 100 755
// expect: gone -1
// expect: heap 100 1
// expect: dir 1 uid 0
// expect: stat 2026 1 cwd /etc
// expect: why No such file or directory
// expect: rc=7
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    printf("args %d %s %s\n", argc, argv[1], argv[2]);
    int fd = open("/tmp/sdk.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    write(fd, "line one\nline two\n", 18);
    close(fd);
    struct stat st;
    stat("/tmp/sdk.txt", &st);
    printf("size %u reg %d\n", st.st_size, (st.st_mode & S_IFREG) != 0);
    fd = open("/tmp/sdk.txt", O_RDONLY, 0);
    char buf[40];
    int n = read(fd, buf, 39);
    buf[n] = 0;
    close(fd);
    printf("read %d [%c%c%c%c]\n", n, buf[0], buf[1], buf[2], buf[3]);
    int bad = open("/nofile", O_RDONLY, 0);
    printf("missing %d %d\n", bad, errno);
    int pid = spawn("/bin/echo", "from a child");
    int status = -1;
    int got = wait(&status);
    printf("child %d %d\n", got == pid, status);
    chown("/tmp/sdk.txt", 1000, 100);
    chmod("/tmp/sdk.txt", 0755);
    stat("/tmp/sdk.txt", &st);
    printf("own %u %u %d%d%d\n", st.st_uid, st.st_gid, (st.st_mode >> 6) & 7, (st.st_mode >> 3) & 7, st.st_mode & 7);
    unlink("/tmp/sdk.txt");
    printf("gone %d\n", stat("/tmp/sdk.txt", &st));
    char *a = malloc(100);
    char *b = malloc(100);
    printf("heap %d %d\n", (int)(b - a), malloc(30000) == NULL);
    int d = opendir("/etc/skel");
    char name[16];
    int count = 0;
    while (readdir(d, name) > 0)
        count++;
    close(d);
    printf("dir %d uid %d\n", count, getuid());
    stat("/etc/passwd", &st);
    chdir("/etc");
    printf("stat %d %d cwd %s\n", (st.st_date >> 9) + 1980, st.st_nlink, getcwd(buf, 40));
    printf("why %s\n", strerror_r(2, buf, 40));
    return 7;
}
