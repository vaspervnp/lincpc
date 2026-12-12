// service.cpp - the programs that stay and answer: start them, stop them,
// say which are up
//
//      service                                     every service, up or not
//      service <name> start|stop|restart|status    (starting and stopping: root)
//
//      on the PC:   tools/lcc.py sdk/examples/service.cpp -o SERVICE --pages 6
//      on the CPC:  cc service.cpp -m 6
//
// /etc/svctab names the services, a line each: "name:/the/program its
// arguments". A service is a program like any other, one that runs until it
// is told to end; it needs to know nothing about terminals. To start one,
// service lets go of its own terminal and starts the program, which so has
// none, with /dev/null for its input and /var/log/<name>.log for what it
// writes (if it does not stay, that is shown: it says why). Nothing is
// written down about it: a service is up when a process without a terminal
// has the name of its program, and that is the process "stop" ends, with
// SIGTERM and then, if it does not go, SIGKILL. telnetd, which leaves a
// second stage behind by itself, is found the same way.
//
// A system restored from an older LINCPC.SAV has no /etc/svctab: root's
// first use of service writes the one LinCPC comes with.
//
// Like fm.cpp it keeps to the C++ that cc, the compiler on the CPC, knows.
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef SI_PROC                         // (the small headers of cc do not have the kernel's numbers)
#define SI_PROC 1
#define SIGKILL 9
#define SIGTERM 15
#define O_EXCL 64
#define EPERM 1
#endif

enum { NPROC = 24, NTERM = 14, ST_ZOMBIE = 5 };                 // processes, as sysinfo describes one:
enum { P_STATE = 0, P_PID = 1, P_TTY = 24, P_NAME = 52 };       // state, number, terminal, 8 characters of name
enum { LIST, STATUS, START, STOP, RESTART };

const char *g_table = "/etc/svctab";

// what LinCPC comes with (rootfs/etc/svctab says the same)
const char *g_standard =
    "# /etc/svctab - services: name:program and its arguments\n"
    "# \"service\" lists them; \"service <name> start\" (stop, restart, status).\n"
    "# To have one at every boot, put its start line in /etc/rc.\n"
    "telnetd:/sbin/telnetd\n"
    "hellendb:/usr/bin/hellendb -s\n";

// ---- a text file, a line at a time ----
class Lines {
    char buf[64];
    int fd, n, at;
public:
    Lines(const char *path) { fd = open(path, O_RDONLY, 0); n = 0; at = 0; }
    ~Lines() { if (fd >= 0) close(fd); }
    int ok() { return fd >= 0; }
    int next(char *line, int size);     // 1 and the line without its end, 0 when there is none left
};

int Lines::next(char *line, int size)
{
    int len = 0;
    int c;
    if (fd < 0)
        return 0;
    for (;;) {
        if (at == n) {
            n = read(fd, buf, 64);
            at = 0;
            if (n <= 0) {
                n = 0;
                break;
            }
        }
        c = buf[at++];
        if (c == 10) {
            line[len] = 0;
            return 1;
        }
        if (c != 13 && len < size - 1)
            line[len++] = c;
    }
    line[len] = 0;
    return len > 0;
}

void complain(const char *who, int err)         // "who: what the system says about that error"
{
    char text[40];
    strerror_r(err, text, 40);
    printf("%s: %s\n", who, text);
}

// ---- one service: a line of the table ----
class Service {
    char process[9];                    // what its process is called: 8 characters of the program's name
public:
    const char *name;
    const char *path;
    const char *args;                   // 0: none
    int parse(char *line);              // 0: the line is not a service
    int pid();                          // its process, 0: there is none
    int state();                        // says it; 1: it is up
    int start();                        // 0, or 1: it did not start
    int stop();                         // 0, or 1: it would not go
    void log(char *path);               // where what it writes goes
};

int Service::parse(char *line)
{
    char *p = strchr(line, ':');
    char *q;
    int i;
    if (line[0] == '#' || !p || p == line)
        return 0;
    *p++ = 0;
    while (*p == ' ')
        p++;
    if (!*p)
        return 0;
    name = line;
    path = p;
    args = 0;
    q = strchr(p, ' ');
    if (q) {
        *q++ = 0;
        while (*q == ' ')
            q++;
        if (*q)
            args = q;
    }
    q = p;                              // the last part of the path
    while (*p)
        if (*p++ == '/')
            q = p;
    for (i = 0; i < 8 && q[i]; i++)
        process[i] = q[i];
    process[i] = 0;
    return 1;
}

int Service::pid()
{
    char p[64];
    int slot, i;
    for (slot = 0; slot < NPROC; slot++) {
        if (sysinfo(SI_PROC, slot, p) < 0)
            continue;
        if (!p[P_STATE] || p[P_STATE] == ST_ZOMBIE || p[P_TTY] < NTERM)
            continue;                   // nobody; one that has ended; one with a terminal
        for (i = 0; i < 8; i++) {
            if (p[P_NAME + i] != process[i])
                break;
            if (!process[i])
                i = 7;                  // both names end here
        }
        if (i == 8)
            return p[P_PID];
    }
    return 0;
}

int Service::state()
{
    int n = pid();
    if (n)
        printf("%s: running, pid %d\n", name, n);
    else
        printf("%s: stopped\n", name);
    return n != 0;
}

void Service::log(char *where)          // (a file name has 14 characters: 10 of the service's)
{
    int i;
    strcpy(where, "/var/log/");
    for (i = 0; i < 10 && name[i]; i++)
        where[9 + i] = name[i];
    where[9 + i] = 0;
    strcat(where, ".log");
}

int Service::start()
{
    char where[32];
    char piece[64];
    char fds[4];
    int null, out, n, err;
    if (pid()) {
        state();                        // it is up already
        return 0;
    }
    log(where);
    null = open("/dev/null", O_RDWR, 0);
    out = open(where, O_WRONLY | O_CREAT | O_TRUNC, 0x1A0);
    fds[0] = null < 0 ? 255 : null;
    fds[1] = out < 0 ? fds[0] : out;
    fds[2] = fds[1];
    fds[3] = 1;                         // a process group of its own
    vtctl(4, 0);                        // no terminal for us, so none for it
    n = spawnfd(path, args, fds);
    err = errno;
    if (out >= 0)
        close(out);
    if (null >= 0)
        close(null);
    if (n < 0) {
        complain(name, err);
        return 1;
    }
    sleep(2);                           // one that cannot work ends at once
    if (pid()) {
        state();
        return 0;
    }
    printf("%s: did not start\n", name);
    out = open(where, O_RDONLY, 0);     // and why not, if it said so
    if (out >= 0) {
        for (;;) {
            n = read(out, piece, 64);
            if (n <= 0)
                break;
            write(1, piece, n);
        }
        close(out);
    }
    return 1;
}

int Service::stop()
{
    int tries = 0;
    int n;
    for (;;) {
        n = pid();
        if (!n)
            return 0;
        if (tries == 12) {
            printf("%s: does not end\n", name);
            return 1;
        }
        if (kill(n, tries < 6 ? SIGTERM : SIGKILL) < 0) {
            complain(name, errno);
            return 1;
        }
        msleep(500);
        tries++;
    }
}

int main(int argc, char **argv)
{
    char line[96];
    const char *want = 0;
    int op = LIST;
    int found = 0;
    int rc = 0;
    int f;
    Service sv;
    if (argc == 3) {
        want = argv[1];
        if (strcmp(argv[2], "status") == 0)
            op = STATUS;
        else if (strcmp(argv[2], "start") == 0)
            op = START;
        else if (strcmp(argv[2], "stop") == 0)
            op = STOP;
        else if (strcmp(argv[2], "restart") == 0)
            op = RESTART;
    }
    if (argc != 1 && op == LIST) {
        puts("usage: service [name start|stop|restart|status]");
        return 2;
    }
    if (op > STATUS && geteuid() != 0) {
        complain("service", EPERM);
        return 1;
    }
    f = open(g_table, O_RDONLY, 0);
    if (f >= 0)
        close(f);
    else {                              // there is none: the standard one, if we may write it
        f = open(g_table, O_WRONLY | O_CREAT | O_EXCL, 0x1A4);
        if (f >= 0) {
            write(f, g_standard, strlen(g_standard));
            close(f);
        }
    }
    Lines table(g_table);
    if (!table.ok()) {
        complain(g_table, errno);
        return 1;
    }
    while (table.next(line, 96)) {
        if (!sv.parse(line) || (want && strcmp(want, sv.name) != 0))
            continue;
        found++;
        switch (op) {
        case LIST:
            sv.state();
            break;
        case STATUS:
            if (!sv.state())
                rc = 3;
            break;
        case START:
            if (sv.start())
                rc = 1;
            break;
        case STOP:
            if (sv.stop())
                rc = 1;
            else
                sv.state();
            break;
        case RESTART:
            if (sv.stop() || sv.start())
                rc = 1;
            break;
        }
    }
    if (want && !found) {
        printf("service: %s: no such service in /etc/svctab\n", want);
        return 1;
    }
    return rc;
}
