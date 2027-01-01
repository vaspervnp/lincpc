// opener.h - which program opens a file, by the end of its name (Files, Zip; plan item 203)
//
// After <desk.h> and util.h. A program that is not installed is passed over: Notepad has what is left.
#ifndef DESK_OPENER_H
#define DESK_OPENER_H
#include <string.h>
#include <unistd.h>

#ifndef OPEN_FROM                       // (the programs of o_tab from here on are large; -1: a program that is large itself)
#define OPEN_FROM 2
#endif

// The end of a name, the program; "=": it takes the whole screen. (Behind u_open's code, in its bank: 300 bytes that Files and
// Zip had in their own memory. Nothing but the library may be given a place in it)
#pragma behind u_open o_tab
const char o_tab[] = ".md\0/usr/bin/deskmd\0.xlsx\0/usr/bin/deskcalc\0.docx\0/usr/bin/deskdoc\0.scr\0/usr/bin/deskpaint\0"
                     ".mus\0/usr/bin/deskmusic\0.zip\0/usr/bin/deskzip\0.cal\0/usr/bin/deskcal\0.vcf\0/usr/bin/deskcont\0"
                     ".ym\0/usr/bin/deskplayer\0.pt3\0/usr/bin/deskplayer\0.box\0=/usr/bin/boxes\0.epub\0/usr/bin/deskbook\0"
                     ".z3\0=/usr/bin/story\0.z4\0=/usr/bin/story\0.z5\0=/usr/bin/story\0.z8\0=/usr/bin/story\0";

int ext(const char *f, const char *e)   // f ends with e (e in small letters)
{
    int n = strlen(f), k = strlen(e);
    if (n <= k)
        return 0;
    for (int i = 0; i < k; i++)
        if ((f[n - k + i] | (e[i] == '.' ? 0 : 32)) != e[i])
            return 0;
    return 1;
}

void u_open(const char *full)
{
    struct stat st;
    char cmd[100], e[8];
    const char *t = o_tab;
    int k = 0;
    for (; *t; k++) {
        strcpy(e, t);
        t += strlen(t) + 1;
        strcpy(cmd, t);
        if (ext(full, e) && stat(cmd + (cmd[0] == '='), &st) == 0)
            break;
        t += strlen(t) + 1;
    }
    if (!*t) {
        strcpy(cmd, "/usr/bin/desknote");
        k = 0;
    }
    if (k > OPEN_FROM && strlen(cmd) + strlen(full) < 61) {     // The large ones are started by the desktop: as this program's child
        strcat(cmd, " ");                               // they could not lie over this one's memory, and lay over the
        strcat(cmd, full);                              // desktop's, which changed places at each step of the pointer
        desk_run(cmd);
    } else
        spawn(cmd + (cmd[0] == '='), full);
}
#endif
