#ifndef UNISTD_H
#define UNISTD_H
#define O_RDONLY 1
#define O_WRONLY 2
#define O_RDWR 3
#define O_CREAT 4
#define O_TRUNC 8
#define O_APPEND 16
#define COOKED 7
#define SIGINT 2
#define S_IFMT 0xF000
#define S_IFDIR 0x4000
struct stat {
    unsigned st_mode, st_uid, st_gid, st_size, st_sizehi, st_time, st_date;
    char st_nlink, st_fs;
};
extern int errno;
char *getcwd(char *, int);
#endif
