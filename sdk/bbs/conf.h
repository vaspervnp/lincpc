// conf.h - the settings of the BBS, /etc/bbs.conf (plan item 259): for bbs and bbsd
#ifndef BBS_CONF_H
#define BBS_CONF_H

#ifdef __LINCPC__
const char *CONF = "/etc/bbs.conf";
#else
const char *CONF = getenv("BBS_CONF");
#endif
enum { DOORS = 8, CONFIG = 1400 };
char g_conf[CONFIG];                    // the settings, each line with its 0
char g_dir[40], g_f[72];                 // where all of it is; a file there (in_dir)
const char *g_name, *g_who;
const char *g_board[9];
char *g_door[DOORS];
int g_boards, g_doors, g_port = 6400, g_lines = 2, g_new = 1, g_minutes = 60, g_up = 1;

int begins(const char *s, const char *with)
{
    while (*with)
        if (*s++ != *with++)
            return 0;
    return 1;
}

void settings()
{
    int fd = open(CONF, O_RDONLY, 0), n = fd < 0 ? 0 : read(fd, g_conf, CONFIG - 1), i = 0;
    char *p;
    if (fd >= 0)
        close(fd);
    g_conf[n > 0 ? n : 0] = 0;
    g_name = "A BBS on LinCPC";
    g_who = "bbs";
    strcpy(g_dir, "/var/bbs");
    g_board[0] = "Private mail";
    g_boards = 1;
    while (g_conf[i]) {
        p = g_conf + i;
        while (g_conf[i] && g_conf[i] != '\n')
            i++;
        if (g_conf[i])
            g_conf[i++] = 0;
        if (begins(p, "name "))
            g_name = p + 5;
        else if (begins(p, "user "))
            g_who = p + 5;
        else if (begins(p, "port "))
            g_port = atoi(p + 5);
        else if (begins(p, "lines "))
            g_lines = atoi(p + 6);
        else if (begins(p, "minutes "))
            g_minutes = atoi(p + 8);
        else if (begins(p, "dir ") && strlen(p) < 40)
            strcpy(g_dir, p + 4);
        else if (!strcmp(p, "new no"))
            g_new = 0;
        else if (!strcmp(p, "uploads no"))
            g_up = 0;
        else if (begins(p, "board ") && g_boards < 9)
            g_board[g_boards++] = p + 6;
        else if (begins(p, "door ") && g_doors < DOORS && strchr(p, '|'))
            g_door[g_doors++] = p + 5;
    }
    if (!g_boards || g_boards == 1)
        g_board[g_boards++] = "General";
    if (g_lines < 1 || g_lines > 3)
        g_lines = 2;
}

char *in_dir(const char *name)          // a file of ours
{
    strcpy(g_f, g_dir);
    strcat(g_f, "/");
    return strcat(g_f, name);
}

#ifdef __LINCPC__
int uid_of(const char *name, int *gid)  // of /etc/passwd, -1: nobody
{
    char line[128], *f[7];
    if (!pw_line("/etc/passwd", 0, name, line, sizeof line, f))
        return -1;
    *gid = atoi(f[3]);
    return atoi(f[2]);
}

void become()                           // the user of the settings, and no more root
{
    int gid = 0, uid = uid_of(g_who, &gid);
    if (getuid() || uid < 0)
        return;
    setgid(gid);
    setuid(uid);
}
#endif
#endif
