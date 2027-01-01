// build.cpp - building and running, and going to the places a compiler names.
//
// cc, the compiler on the CPC, needs 44 of the 64 pages of memory that all
// processes share, and the editor has 32: the two cannot be there together.
// So the editor does not start the compiler. It saves the file, writes down
// where it was (/tmp/code<n>.s) and what is to be done (/tmp/code<n>.j: the
// commands of the build, the program to run, and the editor's own command
// line), and becomes `codemk` with exec. That small program runs the
// commands with their output in a log (/tmp/code<n>.l) and then becomes the
// editor again, which finds its place and reads the log.
//
// What is built on the PC goes through `rbuild`, a command of its own that
// sends the project to tools/rbuildd.py and gets the program back.
#include "code.h"

int shown_place = -1;                   // the place of the log that the cursor went to last

static void number(int fd, unsigned v)
{
    char num[8];
    itoa(v, num);
    add_to(fd, num);
    add_to(fd, "\n");
}

static void save_state()
{
    int fd = open(tmpname('s'), O_WRONLY | O_CREAT | O_TRUNC, 0600);
    add_to(fd, fname);
    add_to(fd, "\n");
    number(fd, cy);
    number(fd, cx);
    number(fd, top);
    number(fd, left);
    add_to(fd, pargs);
    add_to(fd, "\n");
    close(fd);
}

void build(int run)
{
    char job[24], num[8];
    int fd, debug = run == 3;
    if (debug) {
        run = 1;
        if (pf_filesize("/usr/bin/cdb") < 0) {
            strcpy(msg, "/usr/bin/cdb is missing: it is the debugger");
            return;
        }
    }
    if (!target()) {
        strcpy(msg, "Nothing to build: no project, and not a .c, .cpp, .cs or .asm file");
        return;
    }
    if (changed && !save_file())
        return;
    if (pf_filesize("/usr/bin/codemk") < 0) {
        strcpy(msg, "/usr/bin/codemk is missing: it runs the build");
        return;
    }
    if (run && !stale && pf_filesize(pout) >= 0)
        run = 2;                        // nothing was saved since the program was built: only run it
    strcpy(job, tmpname('j'));
    fd = open(job, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        report(errno);
        return;
    }
    add_to(fd, tmpname('l'));
    add_to(fd, "\n");
    if (run != 2) {
        if (pwhere == 'c' && (pkind == 's' || ends_with(pmain, ".cs"))) {
            add_to(fd, "b /usr/bin/csc ");     // csc C# and hands it to cc itself
            add_to(fd, pkind ? pfile : pmain);
            add_to(fd, " -o ");
            add_to(fd, pout);
        } else if (pwhere == 'c' && !pkind && ends_with(pmain, ".asm")) {
            add_to(fd, "b /usr/bin/asm -g ");   // (its package: asm)
            add_to(fd, pmain);
            add_to(fd, " -o ");
            add_to(fd, pout);
        } else if (pwhere == 'c') {
            add_to(fd, "b /usr/bin/cc ");
            add_to(fd, pmain);
            add_to(fd, " -o ");
            add_to(fd, pout);
            add_to(fd, " -m ");
            itoa(ppages, num);
            add_to(fd, num);
        } else {
            add_to(fd, "b /usr/bin/rbuild -o ");
            add_to(fd, pout);
            add_to(fd, " ");
            add_to(fd, pkind ? pfile : pmain);
        }
        add_to(fd, "\n");
    }
    if (run) {
        add_to(fd, debug ? "r /usr/bin/cdb ./" : "r ./");
        add_to(fd, pout);
        if (pargs[0]) {
            add_to(fd, " ");
            add_to(fd, pargs);
        }
        add_to(fd, "\n");
    }
    add_to(fd, "e /usr/bin/code -r ");
    add_to(fd, run == 2 ? "r" : "b");
    add_to(fd, "\n");
    close(fd);
    save_state();
    text.done();
    clear();
    at(0, 0);
    cursor(1);
    if (run != 2) {
        out("Building ");
        outn(pout, strlen(pout));
        out(pwhere == 'p' ? " on the PC ...\r\n" : pkind == 's' || ends_with(pmain, ".cs") ? " with csc and cc ...\r\n"
            : !pkind && ends_with(pmain, ".asm") ? " with asm ...\r\n" : " with cc ...\r\n");
    }
    oflush();
    pf_tty(0);
    pf_job(job);
    pf_tty(1);
    fd = errno;
    open_file(fname);
    report(fd);
}

static void first_line()
{
    int fd = open(tmpname('l'), O_RDONLY, 0), n = 0;
    char *q;
    if (fd >= 0) {
        n = read(fd, msg, 79);
        close(fd);
    }
    msg[n > 0 ? n : 0] = 0;
    q = strchr(msg, '\n');
    if (q)
        *q = 0;
    if (!msg[0])
        strcpy(msg, "The build failed, and said nothing");
    if (strlen(msg) > cols - 3)
        msg[cols - 3] = 0;
}

// The editor is back after a job: the file and the place it had, and what
// the build came to.
void resume(const char *how, int status)
{
    char name[PATHLEN];
    unsigned v[4];
    char *p, *q;
    int fd, n = 0, i;
    long size;
    fd = open(tmpname('s'), O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, scratch, 767);
        close(fd);
    }
    scratch[n > 0 ? n : 0] = 0;
    p = scratch;
    name[0] = 0;
    pargs[0] = 0;
    for (i = 0; i < 6 && *p; i++) {
        q = strchr(p, '\n');
        if (!q)
            break;
        *q = 0;
        if (i == 0 && strlen(p) < PATHLEN)
            strcpy(name, p);
        else if (i == 5 && strlen(p) < 40)
            strcpy(pargs, p);
        else if (i >= 1 && i <= 4)
            v[i - 1] = atoi(p);
        p = q + 1;
    }
    unlink(tmpname('s'));
    unlink(tmpname('j'));
    open_file(name);
    if (i == 6) {
        cy = v[0];
        cx = v[1];
        top = v[2];
        left = v[3];
    }
    target();
    stale = 1;
    if (how[0] == 't') {                // the program failed, and the log says where: `where` (codemk)
        stale = 0;
        shown_place = -1;
        next_error(1);
        if (shown_place >= 0 && strlen(msg) < 66) {
            memmove(msg + 11, msg, strlen(msg) + 1);
            memcpy(msg, "Stopped at ", 11);     // "Stopped at t.cpp:11: in depth"
        }
    } else if (how[0] != 'b')
        stale = 0;
    else if (status == 0) {
        stale = 0;
        size = pf_filesize(pout);
        strcpy(msg, "Built ");
        strcat(msg, pout);
        if (size >= 0) {
            strcat(msg, ": ");
            p = msg + strlen(msg);
            if (size >= 10000) {        // (itoa knows 16 bits)
                itoa((int)(size / 1000), p);
                strcat(p, "K");
            } else {
                itoa((int)size, p);
                strcat(p, " bytes");
            }
        }
    } else {
        shown_place = -1;
        next_error(1);
        if (shown_place < 0)            // no place named: the first line it said
            first_line();
    }
}

// A place that a line of a compiler names: file:line: (cc and lcc) or
// file(line) (lcs, as .NET writes it).
int place_of(char *l, char *file, unsigned *line)
{
    char *p, *s, *d;
    unsigned v;
    int n;
    for (p = l; *p; p++) {
        if ((*p != ':' && *p != '(') || p[1] < '0' || p[1] > '9')
            continue;
        d = p + 1;
        v = 0;
        while (*d >= '0' && *d <= '9')
            v = v * 10 + (*d++ - '0');
        if (*d != ':' && *d != ')' && *d != ',')
            continue;
        s = p;
        while (s > l && s[-1] != ' ')
            s--;
        n = p - s;
        if (n == 0 || n >= PATHLEN)
            continue;
        memcpy(file, s, n);
        file[n] = 0;
        *line = v;
        return 1;
    }
    return 0;
}

// The cursor goes to the next place that the log names (round and round),
// and the bottom line says what the compiler said about it.
void next_error(int step)
{
    char file[PATHLEN];
    unsigned line;
    int fd, n = 0, count = 0, len;
    char *p, *q;
    fd = open(tmpname('l'), O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, scratch, 767);
        close(fd);
    }
    if (n <= 0) {
        strcpy(msg, "Nothing was built yet");
        return;
    }
    scratch[n] = 0;
    for (p = scratch; p < scratch + n; p = q) {
        q = strchr(p, '\n');
        if (q)
            *q++ = 0;
        else
            q = scratch + n;
        if (place_of(p, file, &line))
            count++;
    }
    if (count == 0) {
        strcpy(msg, "The build named no place. CTRL+L shows what it said");
        return;
    }
    shown_place += step;
    if (shown_place >= count || shown_place < 0)
        shown_place = 0;
    count = 0;
    for (p = scratch; p < scratch + n; p += strlen(p) + 1)
        if (place_of(p, file, &line) && count++ == shown_place)
            break;
    if (strcmp(file, fname)) {
        if (!leave_file())
            return;
        len = strlen(p);                // (reading the file may use `scratch`: keep the line)
        if (len > 78)
            len = 78;
        memcpy(msg, p, len);
        msg[len] = 0;
        open_file(file);
    } else {
        len = strlen(p);
        if (len > 78)
            len = 78;
        memcpy(msg, p, len);
        msg[len] = 0;
    }
    cy = line ? line - 1 : 0;
    cx = 0;
}

// Where the PC is that builds: a line in the file .rbuild of the user's
// home, which `rbuild` reads.
void server()
{
    char path[PATHLEN + 10], addr[40];
    int fd, n;
    if (pf_home(path) < 0) {
        strcpy(msg, "No home directory to keep it in");
        return;
    }
    strcat(path, "/.rbuild");
    addr[0] = 0;
    fd = open(path, O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, addr, 39);
        close(fd);
        addr[n > 0 ? n : 0] = 0;
        for (n = 0; addr[n] >= ' '; n++)
            ;
        addr[n] = 0;
    }
    strcpy(msg, "The PC that builds, as host or host:port: ");
    if (!ask(addr, 40))
        return;
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd < 0) {
        report(errno);
        return;
    }
    add_to(fd, addr);
    add_to(fd, "\n");
    close(fd);
    strcpy(msg, "Kept in .rbuild of your home directory");
}
