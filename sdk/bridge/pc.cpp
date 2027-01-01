// pc.cpp - pc: the folder of the PC that LinCPC Bridge shows (plan item 254)
//
//      pc ls [DIR]                     what is in it: size, date, the name it has here, its own name
//      pc get PATH [TO]                a file, or a directory with all that is in it, to TO (or here)
//      pc get -s 0|1|2 PICTURE [TO]    a photograph as a screen in that mode: NAME.scr
//      pc put PATH [DIR]               a file or a directory of ours into a directory there
//      pc cat PATH                     a file, to the terminal or a pipe
//      pc mkdir DIR, pc rm PATH, pc mv PATH NAME-OR-DIR
//      -q                              says nothing but what went wrong
//
//      on the PC:   tools/lcc.py sdk/bridge/pc.cpp -o PC --pages 41
//
// A name longer than 14 letters, or with others than those of ASCII, has a shorter one here (Letter~k7.docx); both are
// taken. What is replaced or deleted there is kept by the bridge in the folder's .lincpc-old (bridge/README.md).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <lincpc.h>
#include <http.h>
#define U_BUF 512
#include "../desk/util.h"
#include "brask.h"
#include "pcfile.h"

enum { NAMES = 9000, LONG = 250 };
char g_line[180];                       // a line of a list
char *g_names;                          // the names of the directories it stands in
int g_ntop, g_quiet, g_files, g_bad;
char g_far[LONG], g_near[LONG];         // the path there, and here
char g_why[82];
int g_tty;

int wrong(const char *what)             // g_why about it
{
    if (g_tty && !g_quiet)
        write(1, "\r", 1);
    printf("pc: %s: %s\n", what, g_why);
    g_bad = 1;
    return -1;
}

void pf_step(long done, long all)       // (pcfile.h: how far a file is)
{
    if (g_quiet || !g_tty || all < 8000)
        return;
    printf("\r%d%%  ", (int)(done / (all / 100)));
}

void told(const char *name, long n)     // one is done
{
    g_files++;
    if (g_quiet)
        return;
    char t[14];
    ltoa_(n, t);
    printf("%s%s  %s\n", g_tty ? "\r" : "", name, t);
}

// ---- what is there ------------------------------------------------------------------------------------------
int g_kind;                             // of the last line: d, f, or 0 the end
char *g_f[5];

int next_line(struct http *h)           // the parts of a line of a list: 0 at its end
{
    int n = http_line(h, g_line, sizeof g_line), k = 1;
    if (n <= 0 || !strcmp(g_line, "end"))
        return 0;
    g_f[0] = g_line;
    g_f[1] = g_f[2] = g_f[3] = g_f[4] = "";
    for (char *p = g_line; *p && k < 5; p++)
        if (*p == '\t') {
            *p = 0;
            g_f[k++] = p + 1;
        }
    return k > 3;
}

struct http g_h;

int list(const char *path)              // its answer, 200: the lines come
{
    int r = br_begin(&g_h, "GET /api/files/list");
    if (!r) {
        br_arg("?p=", path);
        br_head(-1);
        r = br_answer(&g_h);
    }
    if (r != 200)
        br_why(&g_h, r, PF_NONE, g_why, 80);
    return r;
}

int ls(const char *path)
{
    if (list(path) != 200)
        return wrong(path);
    while (next_line(&g_h)) {
        int n = strlen(g_f[1]);
        if (g_f[0][0] == 'd')
            printf("     dir  ");
        else {
            for (; n < 8; n++)
                putchar(' ');
            printf("%s  ", g_f[1]);
        }
        printf("%s  %s", g_f[2], g_f[3]);
        if (*g_f[4]) {
            for (n = strlen(g_f[3]); n < 16; n++)
                putchar(' ');
            printf("%s", g_f[4]);
        }
        putchar('\n');
    }
    http_close(&g_h);
    return 0;
}

// ---- from there ------------------------------------------------------------------------------------------------
int is_dir(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

const char *last(const char *p)         // the name at a path's end
{
    const char *s = p;
    for (; *p; p++)
        if (*p == '/' && p[1])
            s = p + 1;
    return s;
}

int add(char *path, const char *name)   // name behind path: how long path was, -1 it does not fit
{
    int n = strlen(path);
    if (n + (int)strlen(name) + 2 > LONG)
        return -1;
    if (n && path[n - 1] != '/')
        strcat(path, "/");
    strcat(path, name);
    return n;
}

int get_one()                           // g_far to g_near
{
    long n = pf_get(g_far, g_near, -1, g_why);
    if (n < 0)
        return wrong(g_far);
    told(g_near, n);
    return 0;
}

int get_dir()                           // g_far with all in it to the directory g_near
{
    int from = g_ntop, end, at, k, a, b;
    if (!is_dir(g_near) && mkdir(g_near, 0755) < 0) {
        strerror_r(errno, g_why, 60);
        return wrong(g_near);
    }
    if (list(g_far) != 200)
        return wrong(g_far);
    while (next_line(&g_h)) {           // (the names first: one connection at a time)
        k = strlen(g_f[3]) + 2;
        if (g_ntop + k > NAMES) {
            strcpy(g_why, "too many files in it");
            wrong(g_far);
            break;
        }
        g_names[g_ntop] = g_f[0][0];
        strcpy(g_names + g_ntop + 1, g_f[3]);
        g_ntop += k;
    }
    http_close(&g_h);
    end = g_ntop;
    for (at = from; at < end; at += strlen(g_names + at) + 1) {
        a = add(g_far, g_names + at + 1);
        b = add(g_near, g_names + at + 1);
        if (a < 0 || b < 0) {
            strcpy(g_why, "its path is too long");
            wrong(g_names + at + 1);
        } else if (g_names[at] == 'd')
            get_dir();
        else
            get_one();
        if (a >= 0)
            g_far[a] = 0;
        if (b >= 0)
            g_near[b] = 0;
    }
    g_ntop = from;
    return 0;
}

int get(const char *path, const char *to, int scr)
{
    char name[24];
    int r, n;
    if (strlen(path) >= LONG || (to && strlen(to) >= LONG - 20)) {
        strcpy(g_why, "the path is too long");
        return wrong(path);
    }
    strcpy(g_far, path);
    strcpy(g_near, to ? to : "");
    r = pf_name(path, name, g_why);     // (what it is called here)
    if (r < 0)
        return wrong(path);
    if (r) {
        if (!to || is_dir(to))
            add(g_near, name[0] ? name : "pc");
        return get_dir();
    }
    if (!to || is_dir(to)) {            // (its short name; of a picture with .scr)
        if (scr >= 0) {
            for (n = strlen(name); n && name[n] != '.'; n--)
                ;
            name[n && n < 10 ? n : strlen(name) < 10 ? strlen(name) : 10] = 0;
            strcat(name, ".scr");
        }
        add(g_near, name);
    }
    long k = pf_get(g_far, g_near, scr, g_why);
    if (k < 0)
        return wrong(path);
    told(g_near, k);
    return 0;
}

int cat(const char *path)
{
    int r = br_begin(&g_h, "GET /api/files/get"), n;
    if (!r) {
        br_arg("?p=", path);
        br_head(-1);
        r = br_answer(&g_h);
    }
    if (r != 200) {
        br_why(&g_h, r, PF_NONE, g_why, 80);
        return wrong(path);
    }
    while ((n = http_read(&g_h, pf_buf, PF_BUF)) > 0)
        if (write(1, pf_buf, n) != n)
            break;
    http_close(&g_h);
    return n < 0 ? -1 : 0;
}

// ---- to there ------------------------------------------------------------------------------------------------------
int put_one(const char *name)           // g_near into the directory g_far
{
    long n = pf_put(g_near, g_far, name, g_why);
    if (n < 0)
        return wrong(g_near);
    told(g_near, n);
    return 0;
}

int put_dir(const char *name)           // the directory g_near into g_far
{
    int from = g_ntop, end, at, a, b, fd = opendir(g_near);
    char n[20];
    if (fd < 0) {
        strerror_r(errno, g_why, 60);
        return wrong(g_near);
    }
    while (readdir(fd, n) > 0) {
        if (!strcmp(n, ".") || !strcmp(n, ".."))
            continue;
        if (n[0] == '.')                // (the PC's folder shows none of those)
            continue;
        if (g_ntop + 16 > NAMES)
            break;
        strcpy(g_names + g_ntop, n);
        g_ntop += strlen(n) + 1;
    }
    close(fd);
    end = g_ntop;
    if (pf_do("mkdir", g_far, "&n=", name, g_why) < 0 && strcmp(g_why, "There is something of that name already"))
        return wrong(name);
    a = add(g_far, name);
    for (at = from; at < end && a >= 0; at += strlen(g_names + at) + 1) {
        b = add(g_near, g_names + at);
        if (b < 0) {
            strcpy(g_why, "its path is too long");
            wrong(g_names + at);
            continue;
        }
        if (is_dir(g_near))
            put_dir(g_names + at);
        else
            put_one(g_names + at);
        g_near[b] = 0;
    }
    if (a >= 0)
        g_far[a] = 0;
    g_ntop = from;
    return 0;
}

int put(const char *path, const char *to)
{
    char cwd[64];
    int n;
    if (strlen(path) >= LONG || (to && strlen(to) >= LONG)) {
        strcpy(g_why, "the path is too long");
        return wrong(path);
    }
    strcpy(g_near, path);
    strcpy(g_far, to ? to : "");
    n = strlen(g_near);
    if (n > 1 && g_near[n - 1] == '/')
        g_near[n - 1] = 0;
    const char *name = last(g_near);
    if (!strcmp(name, ".") && getcwd(cwd, 60))
        name = last(cwd);
    if (is_dir(g_near))
        return put_dir(name);
    return put_one(name);
}

int usage()
{
    puts("usage: pc ls [DIR]             the folder of the PC that its bridge shows");
    puts("       pc get PATH [TO]        a file or a directory from there; -s 0|1|2: a picture as a screen");
    puts("       pc put PATH [DIR]       a file or a directory to there");
    puts("       pc cat PATH | mkdir DIR | rm PATH | mv PATH NAME-OR-DIR");
    puts("       -q  says only what went wrong. Names with blanks in \"...\"; man pc");
    return 2;
}

int main(int argc, char **argv)
{
    char *w, **a;
    int n, r, scr = -1;
    g_tty = isatty(1);
    while (argc > 1 && !strcmp(argv[1], "-q")) {
        g_quiet = 1;
        argv++;
        argc--;
    }
    if (argc < 2)
        return usage();
    w = argv[1];
    a = argv + 2;
    n = argc - 2;
    if (!strcmp(w, "get") && n > 1 && !strcmp(a[0], "-s")) {
        scr = a[1][0] - '0';
        if (scr < 0 || scr > 2)
            return usage();
        a += 2;
        n -= 2;
    }
    r = br_open();
    if (r < 0) {
        printf("pc: %s\n", br_why(&g_h, r, "", g_why, 80));
        return 1;
    }
    g_names = (char *)malloc(NAMES);
    if (!g_names)
        return 1;
    if (!strcmp(w, "ls") && n < 2)
        ls(n ? a[0] : "/");
    else if (!strcmp(w, "get") && n && n < 3)
        get(a[0], n > 1 ? a[1] : 0, scr);
    else if (!strcmp(w, "put") && n && n < 3)
        put(a[0], n > 1 ? a[1] : 0);
    else if (!strcmp(w, "cat") && n == 1)
        cat(a[0]);
    else if (!strcmp(w, "rm") && n == 1) {
        if (pf_do("rm", a[0], 0, 0, g_why) < 0)
            wrong(a[0]);
    } else if (!strcmp(w, "mv") && n == 2) {
        if (pf_do("mv", a[0], "&t=", a[1], g_why) < 0)
            wrong(a[0]);
    } else if (!strcmp(w, "mkdir") && n == 1) {
        char *s = (char *)last(a[0]);
        strcpy(g_line, s);
        r = strlen(g_line);
        if (r && g_line[r - 1] == '/')
            g_line[r - 1] = 0;
        *s = 0;
        if (pf_do("mkdir", a[0], "&n=", g_line, g_why) < 0)
            wrong(g_line);
    } else
        return usage();
    return g_bad;
}
