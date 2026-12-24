// zip.cpp - puts files into a zip (plan item 203)
//
//      zip file.zip NAME...            files, and directories with all that is in them
//      zip -d file.zip NAME...         takes these entries out of it (a directory's name: all in it)
//
//      on the PC:   tools/lcc.py sdk/desk/zip.cpp -o ZIP -I build/desk --pages 24
//
// The zip is made anew beside the old one, which goes when the new one is whole: an entry of the same
// name is replaced, the others are copied as they are. What is put in is stored, not compressed: any
// unzip reads it, and the CPC has done it in the time it takes to read the file twice. A path from the
// root is kept without the directories it lies in ("/root/pics" is pics/...).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include "crc.h"

int g_fd, g_dir;                        // the new zip; its directory's records, in a file of /tmp
long g_at;                              // so many bytes are written
int g_n, g_bad, g_added, g_gone;
char g_tmp[64], g_rec[24];
char g_buf[512], g_h[46];
int g_argc, g_first, g_del;
char **g_argv;

void put2(char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

unsigned get2(const char *p)
{
    return p[0] | p[1] << 8;
}

void die(const char *what)
{
    char m[64];
    sysinfo(SI_STRERR, errno, m);
    printf("zip: %s: %s\n", what, m);
    unlink(g_tmp);
    unlink(g_rec);
    exit(1);
}

void out(const char *p, int n)
{
    if (write(g_fd, p, n) != n)
        die(g_tmp);
    g_at += n;
}

int in_new(const char *name)            // an entry of that name is in the new zip already
{
    char h[46], t[128];
    int fd = open(g_rec, O_RDONLY, 0), hit = 0;
    while (!hit && fd >= 0 && read(fd, h, 46) == 46) {
        int n = get2(h + 28), x = get2(h + 30);
        if (n < 0 || n > 127 || read(fd, t, n) != n)     // (a length past 32767 is below 0 here)
            break;
        t[n] = 0;
        hit = !strcmp(t, name);
        while (x > 0 && read(fd, t, x < 128 ? x : 128) > 0)
            x -= 128;
    }
    if (fd >= 0)
        close(fd);
    return hit;
}

void add(const char *path, const char *name, struct stat *st)   // a file
{
    int fd = open(path, O_RDONLY, 0), n, nl = strlen(name);
    if (fd < 0) {
        char m[64];
        sysinfo(SI_STRERR, errno, m);
        printf("zip: %s: %s\n", path, m);
        g_bad++;
        return;
    }
    if (in_new(name)) {                 // (named twice)
        close(fd);
        return;
    }
    printf("%s\n", name);
    long at = g_at, size = 0;
    memset(g_h, 0, 46);
    memcpy(g_h, "PK\3\4", 4);
    g_h[4] = 10;
    put2(g_h + 10, st->st_time);
    put2(g_h + 12, st->st_date);
    put2(g_h + 26, nl);
    out(g_h, 30);
    out(name, nl);
    cr_begin();
    while ((n = read(fd, g_buf, 512)) > 0) {
        cr_add(g_buf, n);
        out(g_buf, n);
        size += n;
    }
    close(fd);
    cr_end(g_h + 14);
    memcpy(g_h + 18, (char *)&size, 4);
    memcpy(g_h + 22, (char *)&size, 4);
    if (lseekl(g_fd, at + 14) < 0 || write(g_fd, g_h + 14, 12) != 12 || lseekl(g_fd, g_at) < 0)
        die(g_tmp);
    char d[46];                         // its record in the directory
    memset(d, 0, 46);
    memcpy(d, "PK\1\2", 4);
    d[4] = 20;
    d[5] = 3;                           // (made on a Unix: its rights are below)
    memcpy(d + 6, g_h + 4, 26);
    put2(d + 40, 0100000 | st->st_mode & 0777);
    memcpy(d + 42, (char *)&at, 4);
    if (write(g_dir, d, 46) != 46 || write(g_dir, name, nl) != nl)
        die(g_rec);
    g_n++;
    g_added++;
}

char g_path[128];
int g_base;                             // where the names begin in g_path

void walk(int deep)                     // g_path: a file, or a directory with all that is in it
{
    struct stat st;
    if (stat(g_path, &st) < 0) {
        printf("zip: %s: No such file or directory\n", g_path);
        g_bad++;
        return;
    }
    if ((st.st_mode & S_IFMT) != S_IFDIR) {
        if ((st.st_mode & S_IFMT) == S_IFREG)
            add(g_path, g_path + g_base, &st);
        return;
    }
    int d = opendir(g_path), n = strlen(g_path), k = 0;
    char name[16];
    if (d < 0 || deep > 6) {
        g_bad++;
        return;
    }
    if (g_path[n - 1] != '/')
        g_path[n++] = '/';
    while (readdir(d, name)) {          // (its files are opened meanwhile)
        k++;
        if (name[0] == '.' && (!name[1] || name[1] == '.' && !name[2]) || n + strlen(name) > 126)
            continue;
        strcpy(g_path + n, name);
        if (stat(g_path, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR) {
            close(d);                   // (a process has few descriptors: only one directory is open)
            walk(deep + 1);
            g_path[n] = 0;
            d = opendir(g_path);
            for (int i = 0; i < k && d >= 0; i++)
                readdir(d, name);
            if (d < 0)
                break;
        } else
            walk(deep + 1);
    }
    g_path[n] = 0;
    close(d);
}

int named(const char *name)             // -d: one of these, or in one of these
{
    for (int k = g_first; k < g_argc; k++) {
        int n = strlen(g_argv[k]);
        if (!memcmp(name, g_argv[k], n) && (!name[n] || name[n] == '/'))
            return 1;
    }
    return 0;
}

void old(const char *zip)               // the entries of the zip there was, those that stay
{
    struct stat st;
    int fd = open(zip, O_RDONLY, 0);
    if (fd < 0) {
        if (g_del)
            die(zip);
        return;
    }
    stat(zip, &st);
    long size = st.st_size + ((long)st.st_sizehi << 16), from = size > 280 ? size - 280 : 0;
    lseekl(fd, from);
    int n = read(fd, g_buf, 280), i = n - 22;
    while (i >= 0 && memcmp(g_buf + i, "PK\5\6", 4))
        i--;
    if (i < 0) {
        printf("zip: %s: it is no zip\n", zip);
        unlink(g_tmp);
        unlink(g_rec);
        exit(1);
    }
    int count = get2(g_buf + i + 10);
    long at = *(long *)(g_buf + i + 16);
    while (count-- > 0) {
        char d[46], name[128];
        lseekl(fd, at);
        if (read(fd, d, 46) != 46 || memcmp(d, "PK\1\2", 4))
            break;
        int nl = get2(d + 28), xl = get2(d + 30);
        n = nl >= 0 && nl < 127 ? nl : 127;     // (a damaged zip may say anything)
        read(fd, name, n);
        name[n] = 0;
        at += 46 + nl + xl + get2(d + 32);
        if (g_del ? named(name) : in_new(name)) {
            g_gone++;
            continue;
        }
        long from = *(long *)(d + 42), left = *(long *)(d + 20);
        lseekl(fd, from);               // its header, its name, what it holds: as they are
        if (read(fd, g_h, 30) != 30)
            break;
        left += 30 + get2(g_h + 26) + get2(g_h + 28);
        lseekl(fd, from);
        from = g_at;
        while (left > 0) {
            n = read(fd, g_buf, left < 512 ? (int)left : 512);
            if (n <= 0)
                break;
            out(g_buf, n);
            left -= n;
        }
        put2(d + 30, 0);                // (no extra field, no comment in the directory)
        put2(d + 32, 0);
        put2(d + 28, strlen(name));
        memcpy(d + 42, (char *)&from, 4);
        write(g_dir, d, 46);
        write(g_dir, name, strlen(name));
        g_n++;
    }
    close(fd);
}

int main(int argc, char **argv)
{
    int k = 1, n;
    if (argc > 1 && !strcmp(argv[1], "-d")) {
        g_del = 1;
        k++;
    }
    if (argc < k + 2) {
        printf("usage: zip file.zip NAME...\n       zip -d file.zip NAME...\n");
        return 1;
    }
    char *zip = argv[k++];
    if (strlen(zip) > 58) {
        printf("zip: %s: too long a name\n", zip);
        return 1;
    }
    g_argc = argc;
    g_argv = argv;
    g_first = k;
    strcpy(g_tmp, zip);                 // the new one beside the old one: .zNNN
    char *s = g_tmp;
    for (char *p = g_tmp; *p; p++)
        if (*p == '/')
            s = p + 1;
    strcpy(s, ".z");
    itoa(getpid(), s + 2);
    strcpy(g_rec, "/tmp/.zr");
    itoa(getpid(), g_rec + 8);
    g_fd = open(g_tmp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (g_fd < 0)
        die(zip);
    g_dir = open(g_rec, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (g_dir < 0)
        die(g_rec);
    if (!g_del)
        for (; k < argc; k++) {
            if (strlen(argv[k]) > 100) {
                printf("zip: %s: too long a name\n", argv[k]);
                g_bad++;
                continue;
            }
            strcpy(g_path, argv[k]);
            n = strlen(g_path);
            while (n > 1 && g_path[n - 1] == '/')
                g_path[--n] = 0;
            g_base = 0;
            if (g_path[0] == '/')
                for (int i = 0; i < n; i++)
                    if (g_path[i] == '/')
                        g_base = i + 1;
            while (g_path[g_base] == '.' && g_path[g_base + 1] == '/')
                g_base += 2;
            walk(0);
        }
    old(zip);
    close(g_dir);
    long at = g_at;
    g_dir = open(g_rec, O_RDONLY, 0);
    while ((n = read(g_dir, g_buf, 512)) > 0)
        out(g_buf, n);
    close(g_dir);
    unlink(g_rec);
    memset(g_h, 0, 22);
    memcpy(g_h, "PK\5\6", 4);
    put2(g_h + 8, g_n);
    put2(g_h + 10, g_n);
    long size = g_at - at;
    memcpy(g_h + 12, (char *)&size, 4);
    memcpy(g_h + 16, (char *)&at, 4);
    out(g_h, 22);
    if (close(g_fd) < 0)
        die(g_tmp);
    if (g_del ? !g_gone : !g_added) {
        unlink(g_tmp);
        printf("zip: nothing to do\n");
        return 1;
    }
    unlink(zip);
    if (rename(g_tmp, zip) < 0)
        die(zip);
    if (g_del)
        printf("%d taken away, %d in it\n", g_gone, g_n);
    else
        printf("%d put in, %d in it\n", g_added, g_n);
    return g_bad != 0;
}
