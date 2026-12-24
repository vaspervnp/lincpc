// unzip.cpp - takes the files out of a zip (plan item 203)
//
//      unzip file.zip [name...]        all of it, or these files and directories of it, here
//      unzip -d dir file.zip [name...] there
//      unzip -l file.zip               what is in it: the size of each, its name
//      unzip -o ...                    writes over files that are there already (else they stay)
//
//      on the PC:   tools/lcc.py sdk/desk/unzip.cpp -o UNZIP -I build/desk --pages 82
//
// A zip of the SD card may be larger than 64K, and what comes out too, when it goes to the SD card.
// Every file's CRC is checked. A name with .. in it, or one from the root, stays inside the directory.
#define ZIP_LARGE
#define ZPOS long
#define ZSEEK lseekl
#define ZIP_ASM
enum { WIN = 12288 };                   // (what a copy goes further back for is read from a file. 82 pages:
                                        // the window Zip starts it, and 86 are what its child may have)
#define WIN WIN
#include "unzip.h"
#include "crc.h"
#include <errno.h>
#include <lincpc.h>

int g_list, g_over, g_argc, g_first, g_took, g_there, g_bad;
char **g_argv;
char g_to[128];                         // where to, with a / after it
int g_tolen;

void line(const char *a, const char *b)
{
    os(a);
    os(b);
    oc('\n');
}

void lnum(long v)                       // eight wide
{
    char t[12];
    int k = 11;
    t[11] = 0;
    do {
        t[--k] = '0' + (int)(v % 10);
        v /= 10;
    } while (v && k);
    while (k > 3)
        t[--k] = ' ';
    os(t + k);
}

int wanted(const char *name)            // named on the line, or in a directory that is
{
    if (g_first >= g_argc)
        return 1;
    for (int k = g_first; k < g_argc; k++) {
        int n = strlen(g_argv[k]);
        if (!memcmp(name, g_argv[k], n) && (!name[n] || name[n] == '/' || (n && g_argv[k][n - 1] == '/')))
            return 1;
    }
    return 0;
}

void found(const char *name, Entry *e)
{
    if (!wanted(name))
        return;
    if (g_list) {
        lnum(e->size);
        line("  ", name);
        return;
    }
    char *to = g_to + g_tolen;          // the name, without what would lead out of the directory
    const char *q = name;
    while (*q) {
        while (*q == '/' || (q[0] == '.' && (q[1] == '/' || (q[1] == '.' && q[2] == '/'))))
            q++;
        if (q[0] == '.' && q[1] == '.' && !q[2])
            break;
        while (*q && *q != '/' && to < g_to + 126)
            *to++ = *q++;
        if (*q == '/' && to < g_to + 126) {
            *to = 0;
            mkdir(g_to, 0755);
            *to++ = *q++;
        } else if (*q)
            break;
    }
    *to = 0;
    if (to == g_to + g_tolen || to[-1] == '/')
        return;                         // (a directory)
    struct stat st;
    if (!g_over && !stat(g_to, &st)) {
        line(g_to, ": is there already");
        g_there++;
        return;
    }
    int fd = open(g_to, O_WRONLY | O_CREAT | O_TRUNC, 0644), n, bad = 0;
    if (fd < 0) {
        char m[64];
        sysinfo(SI_STRERR, errno, m);
        os(g_to);
        line(": ", m);
        g_bad++;
        return;
    }
    line(g_to, "");
    oflush();
    open_entry(e);
    cr_begin();
    while (!bad && (n = z_next()) != 0) {
        cr_add(g_zp, n);
        bad = write(fd, g_zp, n) != n;
    }
    if (close(fd) < 0)
        bad = 1;
    if (bad)
        line(g_to, ": no room for it");
    else {
        unsigned long crc;
        cr_end((char *)&crc);
        if (crc != e->crc) {
            line(g_to, ": it is damaged (its CRC)");
            bad = 1;
        }
    }
    g_bad += bad;
    g_took += !bad;
}

int main(int argc, char **argv)
{
    int k = 1;
    char n[8];
    g_prog = "unzip";
    g_notzip = "it is no zip";
    for (; k < argc && argv[k][0] == '-'; k++)
        if (argv[k][1] == 'l')
            g_list = 1;
        else if (argv[k][1] == 'o')
            g_over = 1;
        else if (argv[k][1] == 'd' && k + 1 < argc) {
            strcpy(g_to, argv[++k]);
            mkdir(g_to, 0755);
            if (g_to[strlen(g_to) - 1] != '/')
                strcat(g_to, "/");
        }
    if (k >= argc) {
        os("usage: unzip [-l] [-o] [-d directory] file.zip [name...]\n");
        oflush();
        return 1;
    }
    g_file = argv[k];
    g_argc = argc;
    g_argv = argv;
    g_first = k + 1;
    g_tolen = strlen(g_to);
    strcpy(g_tmp[0], "/tmp/uz");        // (inflate's ring; the other two are not used)
    num(getpid(), g_tmp[0] + 7);
    strcpy(g_tmp[1], g_tmp[0]);
    strcpy(g_tmp[2], g_tmp[0]);
    g_zfd = open(g_file, O_RDONLY, 0);
    if (g_zfd < 0)
        fail("cannot read", g_file);
    directory();
    if (!g_list) {
        os(num(g_took, n));
        os(" taken out");               // (all of it on 32 characters: the window Zip shows it)
        if (g_there) {
            os(", ");
            os(num(g_there, n));
            os(" there already");
        }
        if (g_bad) {
            os(", ");
            os(num(g_bad, n));
            os(" not");
        }
        oc('\n');
    }
    oflush();
    close(g_zfd);
    unlink(g_tmp[0]);
    return g_bad != 0;
}
