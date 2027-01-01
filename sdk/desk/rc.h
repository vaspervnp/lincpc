// rc.h - a word of ~/.deskrc with its number, for who has nothing to do with the rest of the file (plan item 261)
//
// After util.h. rc_get("saver", 0): the number after that word at the beginning of a line, or what is given when there is none;
// rc_put("saver", 10): the same file with that line anew (desk_reload() then tells the desktop).
#ifndef DESK_RC_H
#define DESK_RC_H

int rc_read(char *path)                 // the file into u_buf: its length. path: its name
{
    int fd, n;
    u_home(path);
    strcat(path, "/.deskrc");
    fd = open(path, O_RDONLY, 0);
    n = fd < 0 ? 0 : read(fd, u_buf, 200);
    if (fd >= 0)
        close(fd);
    if (n < 0)
        n = 0;
    u_buf[n] = 0;
    return n;
}

char *rc_find(const char *word)         // where its line begins, 0: there is none
{
    int k = strlen(word);
    for (char *p = u_buf; *p; p++)
        if ((p == u_buf || p[-1] == '\n') && !memcmp(p, word, k) && p[k] == ' ')
            return p;
    return 0;
}

int rc_get(const char *word, int dflt)
{
    char path[70], *p;
    rc_read(path);
    p = rc_find(word);
    return p ? atoi(p + strlen(word) + 1) : dflt;
}

int rc_put(const char *word, int v)     // 0, or -1: it cannot be written
{
    char path[70], *p, *e;
    int fd, n = rc_read(path);
    p = rc_find(word);
    if (p) {
        e = strchr(p, '\n');
        if (e)
            memmove(p, e + 1, strlen(e + 1) + 1);
        else
            *p = 0;
    }
    n = strlen(u_buf);
    if (n && u_buf[n - 1] != '\n')
        strcat(u_buf, "\n");
    strcat(u_buf, word);
    strcat(u_buf, " ");
    u_num(u_buf, v);
    strcat(u_buf, "\n");
    n = strlen(u_buf);
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    v = write(fd, u_buf, n);
    return close(fd) < 0 || v != n ? -1 : 0;
}
#endif
