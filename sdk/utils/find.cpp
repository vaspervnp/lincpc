// find.cpp - files looked for in a directory and all that are in it (plan item 230)
//
//      find [PATH]... [TEST]... [ACTION]
//      tests       -name PATTERN  -iname PATTERN  -type f|d  -size +N|-N|N (K)  -newer FILE  -maxdepth N
//      actions     -print (the usual one)  -delete  -exec 'COMMAND {}'
//
//      tools/lcc.py sdk/utils/find.cpp -o FIND --pages 20
#include "out.h"

enum { PATHS = 8, LONGEST = 118, NAMES = 3000 };
char g_path[LONGEST + 20];              // where it is
char *g_names;                          // the names of the directories it stands in, one after the other
int g_top;                              // so much of them
const char *g_name, *g_iname, *g_exec;
int g_type, g_size, g_sign, g_depth = 100, g_delete, g_rc;
unsigned long g_newer;
int g_isnewer;

int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

int fits(const char *p, const char *s, int fold)        // does the name s fit the pattern p?
{
    for (; *p; p++, s++) {
        if (*p == '*') {
            while (*p == '*')
                p++;
            if (!*p)
                return 1;
            for (; *s; s++)
                if (fits(p, s, fold))
                    return 1;
            return 0;
        }
        if (!*s || (*p != '?' && (fold ? low(*p) != low(*s) : *p != *s)))
            return 0;
    }
    return !*s;
}

unsigned long when(struct stat *st) { return (unsigned long)st->st_date << 16 | st->st_time; }

void run(const char *cmd)               // cmd by the shell, {} the path (between quotes, if it wants them)
{
    char arg[128];
    int n = 4, i, k, st, pid, plain = 1;
    strcpy(arg, "-c \"");
    for (i = 0; g_path[i]; i++)
        if (strchr(" ;&|<>()$*?#", g_path[i]))
            plain = 0;
    if (strchr(g_path, '\'') || strchr(g_path, '"')) {
        complain("find", g_path, "-exec cannot give the shell a name with a quote in it");
        g_rc = 1;
        return;
    }
    for (i = 0; cmd[i]; i++) {
        k = cmd[i] == '{' && cmd[i + 1] == '}' ? strlen(g_path) + 2 : 1;
        if (n + k > 119) {
            complain("find", g_path, "the command is too long");
            g_rc = 1;
            return;
        }
        if (k == 1) {
            arg[n++] = cmd[i];
            continue;
        }
        if (!plain)
            arg[n++] = '\'';
        strcpy(arg + n, g_path);
        n += k - 2;
        if (!plain)
            arg[n++] = '\'';
        i++;
    }
    arg[n++] = '"';
    arg[n] = 0;
    o_flush();
    pid = spawn("/bin/sh", arg);
    if (pid < 0) {
        complain("find", "/bin/sh", 0);
        g_rc = 1;
    } else
        while (wait(&st) != pid)
            ;
}

void act(struct stat *st)               // the entry g_path: is it one of those, and what is done with it
{
    const char *base = g_path + strlen(g_path);
    int dir = (st->st_mode & 0170000) == S_IFDIR;
    while (base > g_path && base[-1] != '/')
        base--;
    if (g_type && dir != (g_type == 'd'))
        return;
    if ((g_name && !fits(g_name, base, 0)) || (g_iname && !fits(g_iname, base, 1)))
        return;
    if (g_sign) {
        int k = st->st_sizehi * 64 + (st->st_size >> 10) + ((st->st_size & 1023) != 0);
        if (g_sign == '+' ? k <= g_size : g_sign == '-' ? k >= g_size : k != g_size)
            return;
    }
    if (g_isnewer && when(st) <= g_newer)
        return;
    if (g_exec)
        run(g_exec);
    else if (g_delete) {
        if ((dir ? rmdir(g_path) : unlink(g_path)) < 0) {
            complain("find", g_path, 0);
            g_rc = 1;
        }
    } else {
        o_text(g_path);
        o_put("\n", 1);
    }
}

void visit(int depth)                   // g_path, and what is in it
{
    struct stat st;
    char name[20];
    int from = g_top, n = strlen(g_path), fd, at, end, k;
    if (stat(g_path, &st) < 0) {
        complain("find", g_path, 0);
        g_rc = 1;
        return;
    }
    if (!g_delete)
        act(&st);
    // (all its names first: nothing stays open while it goes down, and what is deleted moves the others)
    if ((st.st_mode & 0170000) == S_IFDIR && depth < g_depth) {
        fd = opendir(g_path);
        if (fd < 0) {
            complain("find", g_path, 0);
            g_rc = 1;
        }
        while (fd >= 0 && readdir(fd, name) > 0) {
            if (!strcmp(name, ".") || !strcmp(name, ".."))
                continue;
            k = strlen(name) + 1;
            if (g_top + k > NAMES) {
                complain("find", g_path, "too many names: not all of them were seen");
                g_rc = 1;
                break;
            }
            memcpy(g_names + g_top, name, k);
            g_top += k;
        }
        if (fd >= 0)
            close(fd);
        end = g_top;
        k = n && g_path[n - 1] == '/' ? n : n + 1;
        for (at = from; at < end && !o_bad; at += strlen(g_names + at) + 1) {
            if (k + (int)strlen(g_names + at) > LONGEST) {
                complain("find", g_path, "the paths in it are too long");
                g_rc = 1;
                break;
            }
            g_path[k - 1] = '/';
            strcpy(g_path + k, g_names + at);
            visit(depth + 1);
            g_path[n] = 0;
        }
        g_top = from;
    }
    if (g_delete && depth)              // (what is in it before it; never the place where it began)
        act(&st);
}

int main(int argc, char **argv)
{
    const char *from[PATHS], *a, *v;
    int nfrom = 0, i, k;
    struct stat st;
    for (i = 1; i < argc; i++) {
        a = argv[i];
        if (a[0] != '-') {
            if (nfrom < PATHS)
                from[nfrom++] = a;
            continue;
        }
        if (!strcmp(a, "-print"))
            continue;
        if (!strcmp(a, "-delete")) {
            g_delete = 1;
            continue;
        }
        v = i + 1 < argc ? argv[++i] : 0;
        if (v && !strcmp(a, "-name"))
            g_name = v;
        else if (v && !strcmp(a, "-iname"))
            g_iname = v;
        else if (v && !strcmp(a, "-exec"))
            g_exec = v;
        else if (v && !strcmp(a, "-maxdepth"))
            g_depth = atoi(v);
        else if (v && !strcmp(a, "-type") && (v[0] == 'f' || v[0] == 'd') && !v[1])
            g_type = v[0];
        else if (v && !strcmp(a, "-size")) {
            g_sign = v[0] == '+' || v[0] == '-' ? v[0] : '=';
            g_size = atoi(g_sign == '=' ? v : v + 1);
        } else if (v && !strcmp(a, "-newer")) {
            if (stat(v, &st) < 0) {
                complain("find", v, 0);
                return 1;
            }
            g_newer = when(&st);
            g_isnewer = 1;
        } else {
            complain("find", a, v ? "what is that?" : "it wants something behind it");
            o_text("usage: find [PATH]... [-name PATTERN] [-iname PATTERN] [-type f|d] [-size +N|-N]\n"
                   "            [-newer FILE] [-maxdepth N] [-delete | -exec 'COMMAND {}']\n");
            o_flush();
            return 2;
        }
    }
    if (g_delete && g_exec) {
        complain("find", "-delete -exec", "one of them");
        return 2;
    }
    g_names = (char *)malloc(NAMES);
    if (!nfrom)
        from[nfrom++] = ".";
    for (i = 0; i < nfrom; i++) {
        k = strlen(from[i]);
        if (k > LONGEST)
            continue;
        strcpy(g_path, from[i]);
        while (k > 1 && g_path[k - 1] == '/')
            g_path[--k] = 0;
        visit(0);
    }
    o_flush();
    return g_rc;
}
