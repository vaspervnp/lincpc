/* LinCPC SDK - unistd.h: the kernel calls.
   A call that fails returns -1 and leaves the error number in errno. */
#ifndef UNISTD_H
#define UNISTD_H
#include <lincpc.h>

extern int errno;

/* files: open() flags are O_RDONLY, O_WRONLY, O_RDWR, with O_CREAT, O_TRUNC, O_APPEND */
int open(const char *path, int flags, int mode);
int close(int fd);
int read(int fd, char *buf, int n);
int write(int fd, const char *buf, int n);
int lseek(int fd, int position);        /* from the start; files of the RAM file system */
int dup2(int oldfd, int newfd);
int pipe(int *fd);                      /* fd[0] to read, fd[1] to write */
int unlink(const char *path);
int rename(const char *from, const char *to);
int mkdir(const char *path, int mode);
int rmdir(const char *path);
int chdir(const char *path);
char *getcwd(char *buf, int size);      /* the current directory (48 bytes are enough) */
int chmod(const char *path, int mode);
int chown(const char *path, int uid, int gid);   /* -1 leaves that one as it is; root only */
int sync(void);

/* struct stat: what stat() fills in */
struct stat {
    unsigned st_mode;                   /* S_IFDIR, S_IFREG ... and the permission bits */
    unsigned st_uid;
    unsigned st_gid;
    unsigned st_size;
    unsigned st_sizehi;                 /* (always 0: no file is larger than 64K) */
    unsigned st_time;                   /* FAT style: hour << 11 | minute << 5 | second / 2 */
    unsigned st_date;                   /* FAT style: (year - 1980) << 9 | month << 5 | day; 0: no date */
    unsigned char st_nlink;
    unsigned char st_fs;                /* the kind of file system it is on */
};
int stat(const char *path, struct stat *st);

/* directories: opendir gives a descriptor, readdir the next name (up to 14 characters) */
int opendir(const char *path);
int readdir(int fd, char *name);        /* 1, or 0 at the end */

/* processes */
int getpid(void);
int getuid(void);
int spawn(const char *path, const char *args);   /* start a program: its pid */
int exec(const char *path, const char *args);    /* become that program */
int wait(int *status);                  /* wait for a child to end: its pid */
int kill(int pid, int sig);
int signal(int sig, int ignore);       /* 1: this process ignores the signal (SIGINT is CTRL+C), 0: as usual.
                                          A program it starts does not inherit that. */
int sleep(int seconds);
int msleep(int milliseconds);           /* in steps of 20 */

/* the network (with an M4 Board): a socket is a descriptor for read(), write() and close().
   read() waits for bytes and gives 0 when the other side has closed. */
#define SOCK_STREAM 1
int socket(int type);                   /* a descriptor, or -1 (errno: ENETDOWN ...) */
int bind(int fd, int port);
int listen(int fd);
int accept(int fd);                     /* waits for a client; the listening socket becomes the connection
                                           (the board's way): the same descriptor comes back */
int connect(int fd, const char *address, int port);     /* address: 4 bytes, a.b.c.d */

/* the clock */
struct lc_time {
    int year;
    char month, day, hour, minute, second, source;
};
int gettime(struct lc_time *t);

/* terminals */
int isatty(int fd);
unsigned stackroom(void);               /* bytes the stack may still grow: nothing checks it for you */
int ttymode(int fd, int flags);         /* COOKED, or TL_ bits for raw input */

#endif
