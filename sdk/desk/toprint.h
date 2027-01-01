// toprint.h - File, Print of the desktop's editors (plan item 233): the text in a file of /tmp, and desklp
// (printwin.cpp, the package print), which asks where to and how often and gives it to lpr. After <desk.h> and util.h.
#ifndef DESK_TOPRINT_H
#define DESK_TOPRINT_H

char *u_prn(char *to, const char *ext)  // the file for it, the user's own: /tmp/.pr1000.md
{
    strcpy(to, "/tmp/.pr");
    u_num(to, getuid());
    return strcat(to, ext);
}

// file, by the name of path (its last part; "" none): 0, or -1: printing is not installed
int u_print(const char *file, const char *path)
{
    char cmd[62];
    struct stat st;
    const char *p, *b = path;
    int n;
    strcpy(cmd, "/usr/bin/desklp");
    if (stat(cmd, &st) < 0)
        return -1;
    strcat(cmd, " ");
    strcat(cmd, file);
    for (p = path; *p; p++)
        if (*p == '/')
            b = p + 1;
    n = strlen(cmd);
    cmd[n++] = ' ';
    while (*b && n < 60) {
        cmd[n++] = *b == ' ' || *b == '"' || *b == '\'' ? '_' : *b;
        b++;
    }
    cmd[n] = 0;
    desk_run(cmd);
    return 0;
}
#endif
