/* files and other calls of the kernel */
// expect: wrote 26
// expect: read 26: abcdefghijklmnopqrstuvwxyz
// expect: seek: klmno
// expect: gone -1 2
// expect: pid ok, args 3 one two
// expect: stat 0 1 2026 1
// expect: cwd /etc
// expect: why: No such file or directory
#include <stdio.h>
#include <string.h>
#include <unistd.h>

char buf[40];

int main(int argc, char **argv)
{
    int fd, n, i;
    fd = open("/tmp/cc_test.txt", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    for (i = 0; i < 26; i++)
        buf[i] = 'a' + i;
    n = write(fd, buf, 26);
    close(fd);
    printf("wrote %d\n", n);
    memset(buf, 0, 40);
    fd = open("/tmp/cc_test.txt", O_RDONLY, 0);
    n = read(fd, buf, 39);
    printf("read %d: %s\n", n, buf);
    lseek(fd, 10);
    memset(buf, 0, sizeof(buf));
    read(fd, buf, 5);
    printf("seek: %s\n", buf);
    close(fd);
    unlink("/tmp/cc_test.txt");
    fd = open("/tmp/cc_test.txt", O_RDONLY, 0);
    printf("gone %d %d\n", fd, errno);
    printf("pid %s, args %d %s %s\n", getpid() > 0 ? "ok" : "bad", argc, argv[1], argv[2]);
    struct stat st;                     /* (a function may have the name of a struct) */
    n = stat("/etc/passwd", &st);
    printf("stat %d %d %d %d\n", n, (st.st_mode & S_IFMT) != S_IFDIR, (st.st_date >> 9) + 1980, st.st_nlink);
    chdir("/etc");
    printf("cwd %s\n", getcwd(buf, 40));
    printf("why: %s\n", strerror_r(2, buf, 40));
    return 0;
}
