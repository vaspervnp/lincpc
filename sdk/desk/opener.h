// opener.h - which program opens a file, by the end of its name (Files, Zip; plan item 203)
//
// After <desk.h> and util.h. A program that is not installed is passed over: Notepad has what is left.
#ifndef DESK_OPENER_H
#define DESK_OPENER_H
#include <string.h>
#include <unistd.h>

enum { NOPEN = 7 };
const char *o_ext[NOPEN] = {".md", ".xlsx", ".docx", ".scr", ".mus", ".zip", ".cal"};
const char *o_prog[NOPEN] = {"/usr/bin/deskmd", "/usr/bin/deskcalc", "/usr/bin/deskdoc", "/usr/bin/deskpaint",
                             "/usr/bin/deskmusic", "/usr/bin/deskzip", "/usr/bin/deskcal"};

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
    const char *p = "/usr/bin/desknote";
    int k = 0;
    while (k < NOPEN && !(ext(full, o_ext[k]) && stat(o_prog[k], &st) == 0))
        k++;
    if (k < NOPEN)
        p = o_prog[k];
    char cmd[100];                      // The large ones are started by the desktop: as this program's child
    strcpy(cmd, p);                     // they could not lie over this one's memory, and lay over the
    strcat(cmd, " ");                   // desktop's, which changed places at each step of the pointer
    strcat(cmd, full);
    if (k > 2 && k < NOPEN && strlen(cmd) < 62)
        desk_run(cmd);
    else
        spawn(p, full);
}
#endif
