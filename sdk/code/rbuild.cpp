// rbuild.cpp - builds a project on the PC: the sources go there over the
// network, the program comes back.
//
//      rbuild [-o program] [project file | source file | directory]
//      rbuild -s host[:port]           says where the PC is (kept in ~/.rbuild; port 6128 if none)
//
// LinCPC has no C# compiler of its own, and its C++ compiler, cc, knows less
// than the one on the PC. So tools/rbuildd.py runs on a PC, and this command
// sends it the project: every source file below the project's directory
// (.cs .csproj .proj .props .targets .c .cpp .h .hpp .cproj). The PC builds
// with tools/lcs.py (a .csproj, a .proj, a .cs file) or tools/lcc.py (a
// .cproj, a .c or .cpp file), and sends back what the compiler said and,
// if it went well, the program, which is written here with mode 755.
// Without an argument the project file of the current directory is built.
// What the compiler says is printed, so `code` can show it; the status is
// 0 if the program was built.
//
// It needs an M4 Board. The talk is plain text and bytes:
//
//      RBUILD 1 Stock.csproj           the request: what to build
//      F Program.cs 412                a file and its length, then its bytes   (as often as needed)
//      E                               that was all
//
//      M 57                            the answer: so many bytes of what the compiler said
//      P - 24058                       the program, so many bytes   (P .1 n: its second file, if it has one;
//                                      P .map n: its map, PROG.map, for `where`)
//      S 0                             the end, and the status
//
// For tests there are two more options: -w file writes the request into a
// file instead of sending it, and -a file takes the answer from a file.
//
//      tools/lcc.py sdk/code/rbuild.cpp -o RBUILD --pages 8
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

enum { PATHLEN = 48, NAMELEN = 15, PORT = 6128 };

char buf[256];                          // what goes out, a piece at a time
char in[128];                           // what came in and is not used yet
int inn, inp;
int sock = -1;
int nfiles;
char target[PATHLEN];                   // what the PC is to build
char prog[PATHLEN];                     // what the program is called here
char text[48];

int fail(const char *what, const char *why)
{
    write(2, "rbuild: ", 8);
    write(2, what, strlen(what));
    if (why) {
        write(2, ": ", 2);
        write(2, why, strlen(why));
    }
    write(2, "\n", 1);
    return 1;
}

int failed(const char *what)            // with the system's reason
{
    strerror_r(errno, text, 40);
    return fail(what, text);
}

int ends_with(const char *name, const char *ext)
{
    int n = strlen(name), e = strlen(ext);
    return n > e && !strcmp(name + n - e, ext);
}

int is_source(const char *name)
{
    return ends_with(name, ".cs") || ends_with(name, ".csproj") || ends_with(name, ".proj") ||
           ends_with(name, ".props") || ends_with(name, ".targets") || ends_with(name, ".c") ||
           ends_with(name, ".cpp") || ends_with(name, ".h") || ends_with(name, ".hpp") || ends_with(name, ".cproj");
}

int is_project(const char *name)
{
    return ends_with(name, ".csproj") || ends_with(name, ".proj") || ends_with(name, ".cproj");
}

int put(const char *p, int n)           // to the PC, all of it
{
    int k;
    while (n > 0) {
        k = write(sock, p, n);
        if (k <= 0)
            return -1;
        p += k;
        n -= k;
    }
    return 0;
}

// ---- the request ----
int send_file(const char *path)
{
    struct stat st;
    int fd, n;
    unsigned left;
    if (stat(path, &st) < 0 || st.st_sizehi)
        return 0;                       // (not a file this can send: left out)
    fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    strcpy(buf, "F ");
    strcat(buf, path);
    strcat(buf, " ");
    itoa(st.st_size, text);             // (itoa knows 16 bits with a sign: a size above 32767 by hand)
    if (st.st_size > 32767) {
        left = st.st_size;
        n = 5;
        text[5] = 0;
        while (n > 0) {
            text[--n] = '0' + left % 10;
            left = left / 10;
        }
    }
    strcat(buf, text);
    strcat(buf, "\n");
    n = put(buf, strlen(buf));
    left = st.st_size;
    while (n == 0 && left > 0) {
        n = read(fd, buf, left > 256 ? 256 : left);
        if (n <= 0) {
            n = -1;
            break;
        }
        left -= n;
        n = put(buf, n);
    }
    close(fd);
    nfiles++;
    return n;
}

// The source files of a directory and of the directories in it, three deep.
int send_dir(char *path, int depth)     // path: "" or "dir/", and room behind it
{
    char name[NAMELEN + 2];
    struct stat st;
    int d, len = strlen(path), r = 0;
    d = opendir(len ? path : ".");
    if (d < 0)
        return 0;
    while (r == 0 && readdir(d, name) > 0) {
        if (name[0] == '.' || len + strlen(name) + 2 > PATHLEN)
            continue;
        strcpy(path + len, name);
        if (stat(path, &st) < 0)
            continue;
        if ((st.st_mode & S_IFMT) == S_IFDIR) {
            if (depth < 3 && strcmp(name, "bin") && strcmp(name, "obj")) {
                strcat(path, "/");
                r = send_dir(path, depth + 1);
            }
        } else if (is_source(name))
            r = send_file(path);
    }
    close(d);
    path[len] = 0;
    return r;
}

// ---- the answer ----
int get()                               // the next byte, or -1
{
    if (inp == inn) {
        inn = read(sock, in, 128);
        inp = 0;
        if (inn <= 0) {
            inn = 0;
            return -1;
        }
    }
    return in[inp++];
}

int get_line(char *l, int max)
{
    int c, n = 0;
    while ((c = get()) >= 0 && c != '\n')
        if (n < max - 1)
            l[n++] = c;
    l[n] = 0;
    return c < 0 && n == 0 ? -1 : n;
}

int get_bytes(int out, long count)      // so many bytes into a file (or nowhere, if out < 0)
{
    int n, bad = 0;
    while (count > 0) {
        if (inp == inn) {
            inn = read(sock, in, 128);
            inp = 0;
            if (inn <= 0) {
                inn = 0;
                return -1;
            }
        }
        n = inn - inp;
        if (n > count)
            n = count;
        if (out >= 0 && !bad && write(out, in + inp, n) != n)
            bad = 1;
        inp += n;
        count -= n;
    }
    return bad ? -2 : 0;
}

int answer()                            // what the PC says: the status of the build, or 100 and more for a mishap here
{
    char l[64], path[PATHLEN + 4];
    char *p;
    long size;
    int fd, r, mode;
    for (;;) {
        if (get_line(l, 64) < 0)
            return 100 + fail("the PC ended the talk early", NULL);
        if (l[0] == 'S')
            return atoi(l + 2);
        p = strchr(l + 2, ' ');
        size = atol(p ? p + 1 : l + 2);
        if (l[0] == 'M')
            r = get_bytes(1, size);
        else if (l[0] == 'P') {
            if (p)
                *p = 0;
            strcpy(path, prog);
            if (l[2] == '-') {          // a new program: the map of the old one is wrong now
                strcat(path, ".map");
                unlink(path);
                strcpy(path, prog);
            }
            if (l[2] == '.')
                strcat(path, l + 2);    // (the second file of a program of more than 64K: name.1)
            mode = strcmp(l + 2, ".map") ? 0755 : 0644;
            fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, mode);
            if (fd < 0)
                failed(path);
            r = get_bytes(fd, size);
            if (fd >= 0) {
                close(fd);
                chmod(path, mode);
            }
            if (r == -2)
                return 100 + failed(path);
            if (fd < 0)
                return 101;
        } else
            return 100 + fail("the PC said something this does not know", l);
        if (r == -1)
            return 100 + fail("the PC ended the talk early", NULL);
    }
}

// ---- where the PC is ----
int home_file(char *path)               // ~/.rbuild; the home is the sixth field of the user's line in /etc/passwd
{
    int fd = open("/etc/passwd", O_RDONLY, 0);
    int n, i, c, field = 0, len = 0, mine = 0;
    unsigned uid = getuid(), v = 0;
    if (fd < 0)
        return -1;
    while ((n = read(fd, buf, 64)) > 0)
        for (i = 0; i < n; i++) {
            c = buf[i];
            if (c == ':' || c == '\n') {
                if (field == 2)
                    mine = v == uid;
                if (field == 5 && mine) {
                    close(fd);
                    strcpy(path + len, "/.rbuild");
                    return 0;
                }
                if (c == '\n') {
                    field = 0;
                    v = 0;
                    mine = 0;
                } else
                    field++;
                len = 0;
            } else if (field == 2)
                v = v * 10 + (c - '0');
            else if (field == 5 && len < PATHLEN - 10)
                path[len++] = c;
        }
    close(fd);
    return -1;
}

int call()                              // a connection to the PC that ~/.rbuild names: 0, or 1 after saying why not
{
    char path[PATHLEN], host[48], addr[4];
    char *p;
    int fd, n, i, port = PORT, dots = 0, v = 0;
    host[0] = 0;
    if (home_file(path) == 0 && (fd = open(path, O_RDONLY, 0)) >= 0) {
        n = read(fd, host, 47);
        close(fd);
        for (i = 0; i < n && host[i] > ' '; i++)
            ;
        host[i] = 0;
    }
    if (!host[0])
        return fail("where is the PC that builds? Say it once: rbuild -s host[:port]", NULL);
    p = strchr(host, ':');
    if (p) {
        *p = 0;
        port = atoi(p + 1);
    }
    for (p = host; *p && dots >= 0; p++) {      // a.b.c.d, or a name to look up
        if (*p == '.' && dots < 3) {
            addr[dots++] = v;
            v = 0;
        } else if (*p >= '0' && *p <= '9')
            v = v * 10 + (*p - '0');
        else
            dots = -1;
    }
    addr[3] = v;
    if (dots != 3 && resolve(host, addr) < 0)
        return failed(host);
    sock = socket(SOCK_STREAM);
    if (sock < 0)
        return failed("the network");
    socktimeout(sock, 500);
    if (connect(sock, addr, port) < 0)
        return failed(host);
    socktimeout(sock, 6000);            // the PC may take two minutes over a build
    return 0;
}

int main(int argc, char **argv)
{
    char path[PATHLEN + NAMELEN + 2], name[NAMELEN + 2];
    char *wire = NULL, *canned = NULL, *what = NULL, *p;
    int i, d, fd, r;
    prog[0] = 0;
    for (i = 1; i < argc; i++) {
        if (argv[i][0] != '-')
            what = argv[i];
        else if (i + 1 < argc && argv[i][1] == 'o')
            strcpy(prog, argv[++i]);
        else if (i + 1 < argc && argv[i][1] == 'w')
            wire = argv[++i];
        else if (i + 1 < argc && argv[i][1] == 'a')
            canned = argv[++i];
        else if (i + 1 < argc && argv[i][1] == 's') {
            if (home_file(path) < 0 || (fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0)
                return failed("~/.rbuild");
            write(fd, argv[i + 1], strlen(argv[i + 1]));
            write(fd, "\n", 1);
            close(fd);
            return 0;
        } else
            return fail("usage: rbuild [-o program] [project file | source file | directory]    rbuild -s host[:port]", NULL);
    }
    // the directory the project is in becomes the current one; `target` is what to build in it
    target[0] = 0;
    if (what) {
        struct stat st;
        if (stat(what, &st) < 0)
            return failed(what);
        if ((st.st_mode & S_IFMT) == S_IFDIR) {
            if (chdir(what) < 0)
                return failed(what);
        } else {
            p = what + strlen(what);
            while (p > what && p[-1] != '/')
                p--;
            strcpy(target, p);
            if (p > what) {
                p[p - what > 1 ? -1 : 0] = 0;
                if (chdir(what) < 0)
                    return failed(what);
            }
        }
    }
    if (!target[0]) {
        d = opendir(".");
        while (d >= 0 && !target[0] && readdir(d, name) > 0)
            if (is_project(name))
                strcpy(target, name);
        if (d >= 0)
            close(d);
        if (!target[0])
            return fail("no project file in this directory", NULL);
    }
    if (!is_source(target))
        return fail(target, "not a project file and not a source file");
    if (!prog[0]) {                     // the program: the target's name without its ending, in small letters
        strcpy(prog, target);
        p = prog + strlen(prog);
        while (*p != '.')
            p--;
        *p = 0;
        for (p = prog; *p; p++)
            if (*p >= 'A' && *p <= 'Z')
                *p += 32;
    }
    if (canned) {                       // (a test: the answer is in a file)
        sock = open(canned, O_RDONLY, 0);
        if (sock < 0)
            return failed(canned);
        return answer();
    }
    if (wire) {                         // (a test: the request goes into a file)
        sock = open(wire, O_WRONLY | O_CREAT | O_TRUNC, 0600);
        if (sock < 0)
            return failed(wire);
    } else if (call())
        return 1;
    strcpy(buf, "RBUILD 1 ");
    strcat(buf, target);
    strcat(buf, "\n");
    path[0] = 0;
    r = put(buf, strlen(buf));
    if (r == 0)
        r = is_project(target) ? send_dir(path, 0) : send_file(target);
    if (r == 0)
        r = put("E\n", 2);
    if (r < 0)
        return failed("sending");
    if (wire)
        return 0;
    r = answer();
    close(sock);
    return r;
}
