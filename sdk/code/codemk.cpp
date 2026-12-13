// codemk.cpp - runs what the editor `code` wants done while it is out of the way.
//
//      codemk jobfile
//
// The editor cannot be in memory together with the compiler (cc needs 44 of
// the 64 pages that all processes share), so for a build it writes a job
// file and becomes this program, which is small. The job file:
//
//      /tmp/code7.l                        the log: what the build steps print
//      b /usr/bin/cc main.cpp -o hello     a build step: runs with its output in the log;
//                                          if one fails, the rest of the job is left out
//      r ./hello one two                   a program to run on the terminal, and a key to end it
//      e /usr/bin/code -r b                the last line: this program becomes that one, with
//                                          the status of the build as one more argument
//
// What the program writes to its error output is kept (/tmp/code7.r) and shown
// when it has ended. If that holds the line "   at 0:01a3 ..." of a program that
// failed (Stack overflow, an exception nobody caught), `where` turns it into
// files and lines (PROG.map) in the log, and the editor is told "-r t": it
// goes to the line where the program was.
//
// CTRL+C stops the compiler or the program that is running, not this one:
// the way back to the editor stays.
//
//      tools/lcc.py sdk/code/codemk.cpp -o CODEMK
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

char job[512];
char text[64];

void say(int fd, const char *a, const char *b)     // "codemk: a: b" and a new line
{
    write(fd, "codemk: ", 8);
    write(fd, a, strlen(a));
    write(fd, ": ", 2);
    write(fd, b, strlen(b));
    write(fd, "\n", 1);
}

int run(char *line, int out, int err)   // a program and its arguments; out: where its output goes (-1: the
{                                       // terminal), err: its error output (-1: the same)
    char fds[4];
    char *args = strchr(line, ' ');
    int pid, status = 0;
    if (args)
        *args++ = 0;
    fds[0] = out < 0 ? 0 : 255;         // a build step has no input
    fds[1] = out < 0 ? 1 : out;
    fds[2] = err >= 0 ? err : out < 0 ? 2 : out;
    fds[3] = 0;
    pid = spawnfd(line, args ? args : "", fds);
    if (pid < 0) {
        strerror_r(errno, text, 40);
        say(fds[2], line, text);
        return 127;
    }
    while (wait(&status) != pid)
        ;
    return status;
}

void copyn(char *to, const char *from, int max)     // at most max characters, and a 0
{
    int n = 0;
    while (from[n] && n < max) {
        to[n] = from[n];
        n++;
    }
    to[n] = 0;
}

// The error output of the program, kept in errs: to the terminal now. 1 if it holds an "at" line.
int show_errors(char *errs)
{
    char *b = text;                     // (the stack of this program is small)
    int fd = open(errs, O_RDONLY, 0), n, i, at = 0, sp = 0;
    if (fd < 0)
        return 0;
    while ((n = read(fd, b, 64)) > 0) {
        write(2, b, n);
        for (i = 0; i < n; i++)         // "at" after spaces at the start of a line
            if (b[i] == '\n')
                sp = 0;                 // sp: the spaces the line starts with, -1 once it has
            else if (b[i] == ' ') {     // something else
                if (sp >= 0)
                    sp++;
            } else {
                if (sp > 0 && b[i] == 'a' && i + 1 < n && b[i + 1] == 't')
                    at = 1;
                sp = -1;
            }
    }
    close(fd);
    return at;
}

int main(int argc, char **argv)
{
    char num[8];
    char errs[24], wline[80];
    char *p, *q;
    int fd, n, log = -1, status = 0, built = 0, traced = 0;
    if (argc < 2) {
        puts("codemk: this is the helper of the editor code, which runs builds for it");
        return 1;
    }
    fd = open(argv[1], O_RDONLY, 0);
    n = fd < 0 ? -1 : read(fd, job, 511);
    if (n <= 0) {
        say(2, argv[1], "no such job");
        return 1;
    }
    close(fd);
    job[n] = 0;
    signal(SIGINT, 1);
    p = strchr(job, '\n');
    if (p) {
        *p++ = 0;
        log = open(job, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    }
    for (; p && *p; p = q) {
        q = strchr(p, '\n');
        if (q)
            *q++ = 0;
        if (p[0] == 'b' && status == 0) {
            status = run(p + 2, log, -1);
            built = 1;
        } else if (p[0] == 'r' && status == 0) {
            if (built)
                puts("");
            copyn(errs, job, 23);       // the log's name, with .r for .l
            errs[strlen(errs) - 1] = 'r';
            fd = open(errs, O_WRONLY | O_CREAT | O_TRUNC, 0600);
            n = run(p + 2, -1, fd);     // (and p + 2 is the program's name now: run cut the line)
            if (fd >= 0)
                close(fd);
            ttymode(0, COOKED);         // (whatever the program left)
            if (fd >= 0 && show_errors(errs) && n && log >= 0) {
                close(log);             // the log: where it was, for the editor
                log = open(job, O_WRONLY | O_CREAT | O_TRUNC, 0600);
                strcpy(wline, "/usr/bin/where ");
                copyn(wline + 15, p + 2, 40);
                strcat(wline, " -f ");
                strcat(wline, errs);
                traced = run(wline, log, -1) == 0;
            }
            unlink(errs);
            printf("\n[the program ended with status %d: RETURN goes back to the editor]", n);
            getline(text, 64);
        } else if (p[0] == 'e') {
            if (log >= 0)
                close(log);
            n = strlen(p);
            if (traced && n > 4 && p[n - 2] == ' ' && p[n - 4] == '-')
                p[n - 1] = 't';         // "-r b" or "-r r": "-r t", the editor goes to the place
            strcat(p, " ");
            itoa(status, num);
            strcat(p, num);
            n = strlen(p + 2);
            q = strchr(p + 2, ' ');
            if (q)
                *q++ = 0;
            exec(p + 2, q ? q : "");
            strerror_r(errno, text, 40);
            say(2, p + 2, text);
            return 1;
        }
    }
    return status;
}
