// csc.cpp - csc: a compiler of C# that runs in LinCPC.
//
//      csc file.cs ... [-o program] [-m pages]
//      csc name.csproj                 every .cs file of its directory and the directories in it
//      csc directory                   the project in that directory (or its .cs files)
//      csc                             the project of the current directory
//
// It translates the program into the C++ of cc, the compiler on the CPC
// (/tmp/csc.cpp, with the parts of the runtime /usr/lib/csc.rt it needs),
// and cc makes the program of it. The C# it knows, and what it does not,
// is in docs/CSHARP.md, section "csc".
//
//      on LinCPC: tools/lcc.py sdk/csc/csc.cpp -o CSC --pages 40
//      on Linux:  g++ -funsigned-char -o csc sdk/csc/csc.cpp; ./csc a.cs -c a.cpp -r sdk/csc/csrt.c
//
// This file is the whole program for the compiler: it takes the others in.
#include "csc.h"
#ifdef __LINCPC__
#include "pf_lincpc.cpp"
#define RTFILE "/usr/lib/csc.rt"
#define CFILE "/tmp/csc.cpp"
#else
#include "pf_linux.cpp"
#define RTFILE "csrt.c"
#define CFILE "csc.cpp"
#endif
#include "lex.cpp"
#include "decl.cpp"
#include "expr.cpp"
#include "bi.cpp"
#include "stmt.cpp"
#include "gen.cpp"

char cfile[64];
int failing, verbose;

void stage(const char *what)            // -v: what is done, and when (in fiftieths of a second)
{
    char num[8];
    if (verbose) {
        write(1, what, strlen(what));
#ifdef __LINCPC__
        itoa((int)jiffies(), num);
        write(1, " ", 1);
        write(1, num, strlen(num));
#endif
        write(1, "\n", 1);
    }
}

static void say(const char *s)
{
    write(1, s, strlen(s));
}

void fail(const char *msg)              // file(line): error: msg, and the end
{
    char num[8];
    if (failing++)
        exit(1);
    if (nfiles) {
        say(nm(files[fileno_]));
        say("(");
        itoa(line, num);
        say(num);
        say("): ");
    } else
        say("csc: ");
    say("error: ");
    say(msg);
    say("\n");
    lex_cleanup();
    unlink(cfile);
    exit(1);
}

void failn(const char *msg, int name)
{
    char m[100];
    strcpy(m, msg);
    copyn(m + strlen(m), nm(name), 40);
    fail(m);
}

void unsupported(const char *what)
{
    char m[120];
    strcpy(m, what);
    strcat(m, " is not in this version of csc (the compiler on the PC, lcs, has it)");
    fail(m);
}

int add_dir(const char *dir, int deep);

static int is_dir(const char *path)
{
    struct stat st;
    return stat(path, &st) >= 0 && (st.st_mode & S_IFMT) == S_IFDIR;
}

static int find_proj(const char *dir, char *name);

static int ends_with(const char *s, const char *e)
{
    int n = strlen(s), k = strlen(e);
    return n >= k && !strcmp(s + n - k, e);
}

char prog[16];
int pages = 24;

static void prog_name(const char *path)  // the program: the name of the file without .cs, in small letters
{
    const char *p = path + strlen(path);
    int n = 0;
    while (p > path && p[-1] != '/')
        p--;
    while (p[n] && p[n] != '.' && n < 15) {
        prog[n] = p[n] >= 'A' && p[n] <= 'Z' ? p[n] + 32 : p[n];
        n++;
    }
    prog[n] = 0;
}

static void prop(const char *text, const char *name, char *value, int max)   // <name>value</name>
{
    const char *p = text;
    int n = strlen(name), k;
    while ((p = strchr(p, '<')) != NULL) {
        p++;
        if (memcmp(p, name, n) || p[n] != '>')
            continue;
        p += n + 1;
        for (k = 0; p[k] && p[k] != '<' && k < max - 1; k++)
            value[k] = p[k];
        value[k] = 0;
        return;
    }
}

static void project(const char *path)   // what a project file says, and its directory's .cs files
{
    char text[512], v[16], dir[48];
    int fd = open(path, O_RDONLY, 0), n, k;
    if (fd < 0) {
        say("csc: cannot read ");
        say(path);
        say("\n");
        exit(1);
    }
    n = read(fd, text, 511);
    close(fd);
    text[n > 0 ? n : 0] = 0;
    prog_name(path);
    v[0] = 0;
    prop(text, "AssemblyName", v, 16);
    if (v[0])
        strcpy(prog, v);
    v[0] = 0;
    prop(text, "LinCPCPages", v, 8);
    if (v[0])
        pages = atoi(v);
    strcpy(dir, path);
    for (k = strlen(dir); k > 0 && dir[k - 1] != '/'; k--)
        ;
    dir[k] = 0;
    add_dir(dir[0] ? dir : "", 0);
}

int add_dir(const char *dir, int deep)  // the .cs files of a directory (and of those in it, but bin and obj)
{
    char name[20], path[48];
    int d, found = 0;
#ifdef __LINCPC__
    d = opendir(dir[0] ? dir : ".");
    if (d < 0)
        return 0;
    while (readdir(d, name) > 0) {
#else
    DIR *dd = opendir(dir[0] ? dir : ".");
    struct dirent *de;
    d = 0;
    if (!dd)
        return 0;
    while ((de = readdir(dd)) != NULL) {
        copyn(name, de->d_name, 20);
#endif
        if (name[0] == '.' || strlen(dir) + strlen(name) + 2 > 47)
            continue;
        strcpy(path, dir);
        strcat(path, name);
        if (ends_with(name, ".cs")) {
            lex_file(path);
            found = 1;
        } else if (deep < 2 && strcmp(name, "bin") && strcmp(name, "obj") && is_dir(path)) {
            strcat(path, "/");
            found |= add_dir(path, deep + 1);
        }
    }
#ifdef __LINCPC__
    close(d);
#else
    closedir(dd);
#endif
    return found;
}

static int find_proj(const char *dir, char *name)    // the project file of a directory
{
    int found = 0;
#ifdef __LINCPC__
    int d = opendir(dir);
    if (d < 0)
        return 0;
    while (!found && readdir(d, name) > 0)
        found = ends_with(name, ".csproj") || ends_with(name, ".proj");
    close(d);
#else
    DIR *dd = opendir(dir);
    struct dirent *de;
    if (!dd)
        return 0;
    while (!found && (de = readdir(dd)) != NULL) {
        copyn(name, de->d_name, 20);
        found = ends_with(name, ".csproj") || ends_with(name, ".proj");
    }
    closedir(dd);
#endif
    return found;
}

int main(int argc, char **argv)
{
    int i, n = 0;
    const char *out = NULL, *rt = RTFILE, *proj = NULL;
    int only = 0;
    strcpy(cfile, CFILE);
#ifdef __LINCPC__
    stackguard();
#endif
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-v"))
            verbose = 1;
    }
    stage("start");
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "-o") && i + 1 < argc)
            out = argv[++i];
        else if (!strcmp(argv[i], "-m") && i + 1 < argc)
            pages = atoi(argv[++i]);
        else if (!strcmp(argv[i], "-c") && i + 1 < argc)
            copyn(cfile, argv[++i], 64);
        else if (!strcmp(argv[i], "-r") && i + 1 < argc)
            rt = argv[++i];
        else if (!strcmp(argv[i], "-v"))
            verbose = 1;
        else if (!strcmp(argv[i], "-n"))
            only = 1;                   // the C++ only: cc is not started
        else if (argv[i][0] == '-') {
            say("usage: csc [file.cs ... | project | directory] [-o program] [-m pages]\n");
            return 1;
        } else if (ends_with(argv[i], ".cs")) {
            if (!n)
                prog_name(argv[i]);
            lex_file(argv[i]);
            n++;
        } else
            proj = argv[i];
    }
    if (!n) {                           // a project: its file, or a directory with one
        char p[48], name[20];
        if (proj && !is_dir(proj))
            project(proj);
        else {
            strcpy(p, proj ? proj : ".");
            if (p[strlen(p) - 1] != '/')
                strcat(p, "/");
            if (!find_proj(p, name)) {
                if (!add_dir(strcmp(p, "./") ? p : "", 0)) {
                    say("csc: no project and no .cs file here\n");
                    return 1;
                }
                prog_name(proj ? proj : "program");
            } else {
                if (!strcmp(p, "./"))
                    p[0] = 0;
                strcat(p, name);
                project(p);
            }
        }
    }
    if (out)
        strcpy(prog, out);
    if (pages < 4 || pages > 48)
        pages = 24;
    stage("lexed");
    lex_done();
    stage("tokens");
    declarations();
    stage("declarations");
    out_open(cfile);
    gen_program();
    stage("translated");
    write_runtime(rt);
    stage("runtime");
    out_close();
    lex_cleanup();
#ifdef __LINCPC__
    if (only)
        return 0;
    pf_run_cc(cfile, prog, pages);
    say("csc: cannot start /usr/bin/cc\n");
    return 1;
#else
    return 0;
#endif
}
