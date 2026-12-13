// where.cpp - the function and line of an address of a program, from its map.
//
//      where PROG 0:01a3 1:0057 ...    those addresses
//      where PROG -f FILE              the addresses of the "at" lines in FILE
//
// A program that stops with an error writes where it was, after the message:
//
//      Stack overflow.
//         at 0:0084 0:00b1 0:00b1
//
// (stacktrace() writes such a line too, and so does an exception of C# that
// nobody catches). Each pair is a part of the program and an offset in it.
// The compilers write PROG.map beside the program (tools/lcc.py, write_map,
// has its format), and this reads it:
//
//      t.cpp:8: in depth
//      t.cpp:11: in depth
//      in printf (0+0109)
//
// The first is where the program was, the others where the functions that
// called it go on. A line of a file that is not the program's own (the
// runtime of C#) is written "in rt_throw, /tmp/csc.cpp line 120", so that
// the editor `code`, which goes to the first "file:line:" it finds, goes to
// the program's line. tools/where.py does the same on the PC.
//
//      tools/lcc.py sdk/code/where.cpp -o WHERE
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#ifndef __LINCPC__
#include <fcntl.h>               // (on the PC, to try it)
#endif

#define NADDR 16
#define NFILE 16

int naddr;
int apart[NADDR];
unsigned aoff[NADDR];
// the best so far for each address: the function (its offset, name), the line (offset, file, number)
int fo[NADDR];                  // (-1: none yet)
int lo[NADDR];
char fn[NADDR][28];
int lfile[NADDR];
unsigned lline[NADDR];
char past[NADDR];               // past the end of the part
char files[NFILE][28];
char sdkf[NFILE];               // not a file of the program's own
int nfiles;
char buf[256];                  // the file being read, a piece at a time
int bfd, bpos, blen;

int hexval(char *s, int n, unsigned *v)        // n hexadecimal digits -> v; 0 if they are not
{
    int i, d;
    *v = 0;
    for (i = 0; i < n; i++) {
        d = s[i];
        if (d >= '0' && d <= '9')
            d = d - '0';
        else if (d >= 'A' && d <= 'F')
            d = d - 'A' + 10;
        else if (d >= 'a' && d <= 'f')
            d = d - 'a' + 10;
        else
            return 0;
        *v = *v * 16 + d;
    }
    return 1;
}

void copy(char *to, char *from)        // a name, cut to 27 characters
{
    int n = 0;
    while (from[n] && n < 27) {
        to[n] = from[n];
        n++;
    }
    to[n] = 0;
}

int readline(char *line, int max)       // the next line of bfd, without its end; -1 at the end
{
    int n = 0, c;
    for (;;) {
        if (bpos == blen) {
            blen = read(bfd, buf, 256);
            bpos = 0;
            if (blen <= 0) {
                blen = 0;
                if (n == 0)
                    return -1;
                break;
            }
        }
        c = buf[bpos++];
        if (c == '\n')
            break;
        if (c != '\r' && n < max - 1)
            line[n++] = c;
    }
    line[n] = 0;
    return n;
}

void add(char *s)               // "P:OOOO" -> one more address
{
    unsigned p, o;
    if (naddr == NADDR || !hexval(s, 1, &p) || s[1] != ':' || !hexval(s + 2, 4, &o))
        return;
    if (s[6] && s[6] != ' ' && s[6] != '\n')
        return;
    apart[naddr] = p;
    aoff[naddr] = o;
    naddr++;
}

void from_file(char *path)      // the addresses of the lines "   at P:OOOO ..." of a file
{
    char line[160];                     // ("   at" and 16 addresses: 117)
    char *p;
    bfd = path ? open(path, O_RDONLY, 0) : 0;
    if (bfd < 0) {
        printf("where: cannot read %s\n", path);
        exit(1);
    }
    bpos = blen = 0;
    while (readline(line, 160) >= 0) {
        p = line;
        while (*p == ' ')
            p++;
        if (p[0] != 'a' || p[1] != 't' || p[2] != ' ')
            continue;
        for (p = p + 3; *p; p++)
            if (p[0] != ' ' && (p == line || p[-1] == ' '))
                add(p);
    }
    if (path)
        close(bfd);
}

// One pass through the map for all the addresses, at the place `at` of each:
// the function that starts last at or before it, and the line likewise.
void scan(char *map, int second)
{
    char line[80];
    unsigned o, f, n;
    int part = -1, i, k;
    char *p;
    bfd = open(map, O_RDONLY, 0);
    bpos = blen = 0;
    if (readline(line, 80) < 0 || strcmp(line, "LXMAP 1")) {
        printf("where: %s is not the map of a program\n", map);
        exit(1);
    }
    while (readline(line, 80) >= 0) {
        if ((line[0] == 'F' || line[0] == 'S') && line[1] == ' ') {
            if (!second && nfiles < NFILE) {
                copy(files[nfiles], line + 2);
                sdkf[nfiles++] = line[0] == 'S';
            }
            continue;
        }
        if (line[0] == 'P' && line[1] == ' ') {
            part = atoi(line + 2);
            continue;
        }
        if (line[1] != ' ' || !hexval(line + 2, 4, &o))
            continue;
        for (i = 0; i < naddr; i++) {
            if (apart[i] != part)
                continue;
            k = aoff[i];                // a return address: the call is just before it (the second
            if (!second && k > 0)       // time: the address itself)
                k--;
            if (line[0] == 'e' && (unsigned)k >= o)
                past[i] = 1;
            if (o > (unsigned)k)
                continue;
            if (line[0] == 'f' && (int)o >= fo[i]) {
                fo[i] = o;
                copy(fn[i], line + 7);
            } else if (line[0] == 'l' && (int)o >= lo[i]) {
                p = line + 7;
                f = atoi(p);
                while (*p && *p != ' ')
                    p++;
                n = atoi(p);
                lo[i] = o;
                lfile[i] = f;
                lline[i] = n;
            }
        }
    }
    close(bfd);
}

char text[8];

void place(int i)               // text: "P+OOOO" (no colon: the editor would take it for file:line)
{
    int k;
    char *h = "0123456789ABCDEF";
    text[0] = h[apart[i] & 15];
    text[1] = '+';
    for (k = 0; k < 4; k++)
        text[2 + k] = h[(aoff[i] >> (12 - 4 * k)) & 15];
    text[6] = 0;
}

int found(int i)                // the line belongs to the function the address is in
{
    return !past[i] && fo[i] >= 0 && lo[i] >= fo[i];
}

void clear(int i)
{
    fo[i] = -1;
    lo[i] = -1;
    past[i] = 0;
}

int main(int argc, char **argv)
{
    char map[80];
    int i, again = 0;
    if (argc < 3) {
        puts("usage: where PROG P:OOOO ...   or   where PROG -f FILE");
        puts("the function and line of an address that a program wrote after an error (PROG.map)");
        return 1;
    }
    if (strlen(argv[1]) > 70) {
        puts("where: the name is too long");
        return 1;
    }
    strcpy(map, argv[1]);
    if (strlen(map) < 4 || strcmp(map + strlen(map) - 4, ".map"))
        strcat(map, ".map");
    i = open(map, O_RDONLY, 0);
    if (i < 0 && !strchr(argv[1], '/')) {
        strcpy(map, "/usr/bin/");
        strcat(map, argv[1]);
        strcat(map, ".map");
        i = open(map, O_RDONLY, 0);
    }
    if (i < 0) {
        printf("where: there is no map %s.map (the compiler writes it beside the program)\n", argv[1]);
        return 1;
    }
    close(i);
    if (!strcmp(argv[2], "-f"))
        from_file(argc > 3 && strcmp(argv[3], "-") ? argv[3] : 0);
    else
        for (i = 2; i < argc; i++)
            add(argv[i]);
    for (i = 0; i < naddr; i++)
        clear(i);
    scan(map, 0);
    for (i = 0; i < naddr; i++)         // no line of that function before the address: the address
        if (!found(i) && !past[i] && fo[i] >= 0) {      // itself, as for the first of "Stack overflow."
            clear(i);
            again = 1;
        } else
            apart[i] = apart[i] | 0x100;    // (settled: the second pass leaves it)
    if (again)
        scan(map, 1);
    for (i = 0; i < naddr; i++) {
        apart[i] = apart[i] & 0xFF;
        place(i);
        if (past[i] || fo[i] < 0)
            printf("%s is not in the map\n", text);
        else if (lo[i] < fo[i] || lfile[i] >= nfiles)
            printf("in %s (%s)\n", fn[i], text);
        else if (sdkf[lfile[i]])
            printf("in %s, %s line %u\n", fn[i], files[lfile[i]], lline[i]);
        else
            printf("%s:%u: in %s\n", files[lfile[i]], lline[i], fn[i]);
    }
    return 0;
}
