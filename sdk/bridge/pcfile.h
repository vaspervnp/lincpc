// pcfile.h - files from and to the folder of the PC, for the command pc and the window PC (plan item 254)
//
// After brask.h. The program has pf_step(done, all), which is told how far a file is (and may end it: pf_stop = 1).
#ifndef PCFILE_H
#define PCFILE_H
#include <errno.h>

#define PF_NONE "The bridge shows no folder (--files)"
#ifndef PF_BUF
#define PF_BUF 1024
#endif
char pf_buf[PF_BUF];
struct http pf_h;
int pf_stop;

void pf_step(long done, long all);

char *ltoa_(long v, char *t)
{
    char r[12];
    int n = 0, k = 0;
    do {
        r[n++] = '0' + (int)(v % 10);
        v /= 10;
    } while (v);
    while (n)
        t[k++] = r[--n];
    t[k] = 0;
    return t;
}

int pf_send(long length)                // the head's end, and the answer where no body goes along
{
    br_head(length);
    return length > 0 ? 0 : br_answer(&pf_h);
}

// The file far of the PC to the path near: its bytes, -1 and why. scr: a picture as a screen of that mode, -1 as it is.
// It is written beside the old one and takes its place when it is whole
long pf_get(const char *far_, const char *near_, int scr, char *why)
{
    char part[260], t[10];
    int r = br_begin(&pf_h, "GET /api/files/get"), fd, n = 0, k;
    long got = 0, all;
    if (!r) {
        br_arg("?p=", far_);
        if (scr >= 0)
            br_num("&scr=", scr);
        r = pf_send(-1);
    }
    if (r != 200) {
        br_why(&pf_h, r, PF_NONE, why, 80);
        return -1;
    }
    all = pf_h.length;
    strcpy(part, near_);
    for (k = strlen(part); k && part[k - 1] != '/'; k--)
        ;
    strcpy(part + k, "pc");             // (a name that the SD card has too: eight letters, a point, three)
    itoa(getpid(), t);
    strcat(part + k, t);
    strcat(part + k, ".tmp");
    fd = open(part, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) {
        strerror_r(errno, why, 60);
        http_close(&pf_h);
        return -1;
    }
    pf_stop = 0;
    why[0] = 0;
    while (!pf_stop && (n = http_read(&pf_h, pf_buf, PF_BUF)) > 0) {
        errno = ENOSPC;
        if (write(fd, pf_buf, n) != n) {
            strcpy(why, errno == ENOSPC ? "No room for it here" : "It cannot be written");
            break;
        }
        got += n;
        pf_step(got, all);
    }
    if (close(fd) < 0 && !why[0])
        strcpy(why, "No room for it here");
    http_close(&pf_h);
    if (!why[0] && (pf_stop || got != all))
        strcpy(why, pf_stop ? "Stopped" : "The network stopped half way");
    if (!why[0]) {
        unlink(near_);
        if (rename(part, near_) < 0)
            strerror_r(errno, why, 60);
    }
    if (why[0]) {
        unlink(part);
        return -1;
    }
    return got;
}

// Our file near into the directory far of the PC, as name: its bytes, -1 and why. pf_buf then has the name it got
long pf_put(const char *near_, const char *far_, const char *name, char *why)
{
    struct stat st;
    int fd = open(near_, O_RDONLY, 0), r, n = 0;
    long all, got = 0;
    if (fd < 0 || stat(near_, &st) < 0) {
        strerror_r(errno, why, 60);
        return -1;
    }
    all = (long)st.st_sizehi << 16 | st.st_size;
    r = br_begin(&pf_h, "POST /api/files/put");
    if (!r) {
        br_arg("?p=", far_);
        br_arg("&n=", name);
        pf_stop = 0;
        br_head(all);
        while (got < all && !pf_stop && (n = read(fd, pf_buf, PF_BUF)) > 0) {
            if (sockavail(pf_h.fd) > 0 || write(pf_h.fd, pf_buf, n) != n)
                break;                  // (it does not want it, and says why in its answer)
            got += n;
            pf_step(got, all);
        }
        if (pf_stop) {
            http_close(&pf_h);
            close(fd);
            strcpy(why, "Stopped");
            return -1;
        }
        r = br_answer(&pf_h);
    }
    close(fd);
    if (r != 200) {
        br_why(&pf_h, r, PF_NONE, why, 80);
        return -1;
    }
    http_line(&pf_h, pf_buf, 20);
    http_close(&pf_h);
    return all;
}

// mkdir (arg "&n=" the name), rm, mv ("&t=" where to): 0, or -1 and why
int pf_do(const char *what, const char *path, const char *arg, const char *v, char *why)
{
    int r = br_begin(&pf_h, "POST /api/files/do?w=");
    if (!r) {
        br_put(what);
        br_arg("&p=", path);
        if (arg)
            br_arg(arg, v);
        r = pf_send(0);
    }
    if (r != 200) {
        br_why(&pf_h, r, PF_NONE, why, 80);
        return -1;
    }
    http_close(&pf_h);
    return 0;
}

int pf_name(const char *path, char *name, char *why)    // the name of 14 letters that it has for us: 1 a directory, 0 a file, -1 why
{
    int r = br_begin(&pf_h, "GET /api/files/name");
    if (!r) {
        br_arg("?p=", path);
        r = pf_send(-1);
    }
    if (r != 200) {
        br_why(&pf_h, r, PF_NONE, why, 80);
        return -1;
    }
    if (http_line(&pf_h, name, 16) < 0)
        name[0] = 0;
    http_line(&pf_h, pf_buf, 20);
    http_close(&pf_h);
    return pf_buf[0] == 'd';
}
#endif
