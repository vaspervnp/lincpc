// bin.h - what is deleted goes into a bin and can come back (plan item 232): files.cpp, tests/bin/bin.cpp
//
// A bin is a directory .trash: in the user's home for what lies where that does, in memory or on the SD card, and for
// the other of the two at the top of its file system (/mnt/.trash; .trash100 for user 100), so that a file is only given
// another name and not copied: it takes no time and no memory, whatever its size. In it the things have numbers for names, and a line of its file "index" says which
// is which: "7 /root/doc/note.txt", the last one deleted at the end. What the floppies have goes for good: they have no
// directories. The index is written before a thing moves, so a power cut leaves a line without its file at the worst,
// and such a line is not shown.
#ifndef DESK_BIN_H
#define DESK_BIN_H
#include <errno.h>
#include "util.h"

enum { BIN_PATH = 80 };                 // the longest path here, with its end
char bin_at[BIN_PATH];                  // the bin: .../.trash; what is done with it goes behind that for a while
int bin_fd = -1, bin_i, bin_n;          // its index, while it is read

int bin_mount(const char *p, char *where)       // the file system that p lies on: the first letter of its name ("ramfs",
{                                               // "m4fs"...); where: its top, "" for /. 0: p is a top itself
    int fd = open("/proc/mounts", O_RDONLY, 0), n = 0, len = -1, k;
    char fs = 0;
    if (fd >= 0) {
        while (n < U_BUF && (k = read(fd, u_buf + n, U_BUF - n)) > 0)
            n += k;                     // (/proc gives 128 bytes at a time)
        close(fd);
    }
    while (n && u_buf[n - 1] != '\n')   // (whole lines)
        n--;
    u_buf[n] = 0;
    for (char *l = u_buf, *e; *l; l = e + 1) {  // (lines "device where kind rw")
        char *w = strchr(l, ' ') + 1;
        e = strchr(w, ' ');
        k = e - w;
        if (k == 1)
            k = 0;
        if (k > len && !memcmp(p, w, k) && (!p[k] || p[k] == '/')) {
            len = k;
            memcpy(where, w, k);
            where[k] = 0;
            fs = p[k] && p[k + 1] ? e[1] : 0;
        }
        e = strchr(e, '\n');
    }
    return fs;
}

void bin_top()                          // bin_at is the top of a file system: the user's bin there
{
    strcat(bin_at, "/.trash");
    if (getuid())
        u_num(bin_at, getuid());
}

int bin_which(int k)                    // bin_at: bin k; 0: there are no more of them
{
    char home[64];
    u_home(home);
    bin_mount(home, bin_at);            // (for u_buf)
    if (!k) {
        strcpy(bin_at, home[1] ? home : "");
        strcat(bin_at, "/.trash");
    } else {
        char *l = u_buf;                // (as bin_mount left it: line k)
        while (--k && *l)
            l = strchr(l, '\n') + 1;
        if (!*l)
            return 0;
        l = strchr(l, ' ') + 1;
        char *e = strchr(l, ' ');
        k = e - l;
        memcpy(bin_at, l, k);
        bin_at[k == 1 ? 0 : k] = 0;
        if ((e[1] != 'r' && e[1] != 'm') || !strcmp(bin_at, home[1] ? home : ""))
            bin_at[0] = '-';            // (one that has none: nothing is found there)
        bin_top();
    }
    return 1;
}

int bin_open()                          // the index of the bin at bin_at
{
    int n = strlen(bin_at);
    strcat(bin_at, "/index");
    bin_fd = open(bin_at, O_RDONLY, 0);
    bin_at[n] = 0;
    bin_i = bin_n = 0;
    return bin_fd >= 0;
}

int bin_line(char *path)                // its next line: the number, and the path; 0 at the end
{
    int no = 0, k = 0, c, far = 0;
    for (;;) {
        if (bin_i == bin_n) {
            bin_n = read(bin_fd, u_buf, U_BUF);
            bin_i = 0;
            if (bin_n <= 0) {
                close(bin_fd);
                bin_fd = -1;
                bin_n = 0;
                return 0;
            }
        }
        c = u_buf[bin_i++];
        if (c == '\n')
            break;
        if (far) {
            if (k < BIN_PATH - 1)
                path[k++] = c;
        } else if (c == ' ')
            far = 1;
        else
            no = no * 10 + c - '0';
    }
    path[k] = 0;
    return no;
}

int bin_path(int no, char *path)        // where thing no of this bin was: 1
{
    int n = 0;
    if (bin_open())
        while ((n = bin_line(path)) && n != no)
            ;
    if (bin_fd >= 0)
        close(bin_fd);
    bin_fd = -1;
    return n == no;
}

void bin_no(char *to, int no)           // the thing's name in this bin
{
    strcpy(to, bin_at);
    strcat(to, "/");
    u_num(to, no);
}

int bin_stat(int no, struct stat *st)
{
    int n = strlen(bin_at), r;
    strcat(bin_at, "/");
    u_num(bin_at, no);
    r = stat(bin_at, st);
    bin_at[n] = 0;
    return r;
}

void bin_drop(int no)                   // its line goes; the last one takes the bin with it
{
    char path[BIN_PATH], t[8];
    int n = strlen(bin_at), left = 0, k, fd;
    strcat(bin_at, "/new");
    fd = open(bin_at, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    bin_at[n] = 0;
    if (fd < 0)
        return;
    if (bin_open())
        while ((k = bin_line(path)))
            if (k != no) {
                itoa(k, t);
                strcat(t, " ");
                write(fd, t, strlen(t));
                k = strlen(path);
                path[k] = '\n';
                write(fd, path, k + 1);
                left = 1;
            }
    close(fd);
    strcpy(path, bin_at);
    strcat(bin_at, "/index");
    strcat(path, "/new");
    unlink(bin_at);
    if (left)
        rename(path, bin_at);
    else
        unlink(path);
    bin_at[n] = 0;
    if (!left)
        rmdir(bin_at);
}

// path goes into its bin: 0; -1: errno says why not (EXDEV: there is no bin where it lies, EINVAL: not that one)
int bin_put(const char *path)
{
    char top[64], t[BIN_PATH + 8];      // (t: the home, then others)
    int fs = bin_mount(path, top), no = 0, k, n = strlen(path), fd;
    if (!fs || n >= BIN_PATH) {
        errno = EINVAL;
        return -1;
    }
    if (fs != 'r' && fs != 'm') {
        errno = EXDEV;
        return -1;
    }
    u_home(bin_at);                     // (within memory and within the card a file moves from any mount to any other)
    strcat(bin_at, "/.");
    if (bin_at[1] != '/' && bin_mount(bin_at, t) == fs)
        strcat(bin_at, "trash");
    else {
        strcpy(bin_at, top);
        bin_top();
    }
    if (!memcmp(bin_at, path, n) && (!bin_at[n] || bin_at[n] == '/')) {
        errno = EINVAL;                 // (the bin lies in it)
        return -1;
    }
    if (mkdir(bin_at, 0700) < 0 && errno != EEXIST)
        return -1;
    if (bin_open())
        while ((k = bin_line(t)))
            if (k > no)
                no = k;
    no++;
    k = strlen(bin_at);
    strcat(bin_at, "/index");
    fd = open(bin_at, O_WRONLY | O_CREAT | O_APPEND, 0600);
    bin_at[k] = 0;
    if (fd < 0)
        return -1;
    itoa(no, t);
    strcat(t, " ");
    k = strlen(t);
    strcpy(t + k, path);
    strcat(t, "\n");
    k = strlen(t);
    n = write(fd, t, k);
    close(fd);
    bin_no(t, no);
    if (n == k && rename(path, t) == 0)
        return 0;
    k = n == k ? errno : ENOSPC;
    bin_drop(no);
    errno = k;
    return -1;
}

int bin_back(int no, char *path)        // thing no of this bin goes where it was, into path: 0, or -1 and errno
{
    struct stat st;
    int n = strlen(bin_at), r;
    if (!bin_path(no, path)) {
        errno = ENOENT;
        return -1;
    }
    if (stat(path, &st) == 0) {
        errno = EEXIST;
        return -1;
    }
    for (char *p = path + 1; *p; p++)   // (its directory may be gone too)
        if (*p == '/') {
            *p = 0;
            if (stat(path, &st) < 0)
                mkdir(path, 0755);
            *p = '/';
        }
    strcat(bin_at, "/");
    u_num(bin_at, no);
    r = rename(bin_at, path);
    bin_at[n] = 0;
    if (r == 0)
        bin_drop(no);
    return r;
}

int bin_wipe(char *p)                   // p and all that is in it, for good (p has room for BIN_PATH): 0, or -1
{
    struct stat st;
    char name[16];
    int top = strlen(p), d, n, more;
    for (;;) {
        if (stat(p, &st) < 0)
            return -1;
        n = strlen(p);
        if ((st.st_mode & S_IFMT) == S_IFDIR) {
            more = 0;
            d = opendir(p);
            while (d >= 0 && (more = readdir(d, name)) && name[0] == '.' && (!name[1] || (name[1] == '.' && !name[2])))
                ;
            if (d >= 0)
                close(d);
            if (more) {
                if (n + strlen(name) > BIN_PATH - 2) {
                    errno = EINVAL;     // (too long)
                    return -1;
                }
                strcat(p, "/");
                strcat(p, name);
                continue;
            }
            if (rmdir(p) < 0)
                return -1;
        } else if (unlink(p) < 0)
            return -1;
        if (n == top)
            return 0;
        while (p[n] != '/')
            n--;
        p[n] = 0;
    }
}
#endif
