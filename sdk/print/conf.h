// conf.h - which printer (plan item 233): /etc/lp.conf, and over it the user's own ~/.lprc
//
//      printer port                    the CPC's printer port, or an address of the network: 192.168.1.50,
//      printer 192.168.1.50:9100       laser, a name; 9100 is where printers listen
//      type epson                      what it understands: epson (ESC/P), pcl, pdf, text
//      paper a4                        a4 or letter
#ifndef PRINT_CONF_H
#define PRINT_CONF_H

enum { T_EPSON, T_PCL, T_PDF, T_TEXT, NTYPES };
const char *t_name[NTYPES] = {"epson", "pcl", "pdf", "text"};
char p_to[40] = "port";
int p_type = T_EPSON, p_letter;

int type_of(const char *s)
{
    int i;
    for (i = 0; i < NTYPES; i++)
        if (!strcmp(s, t_name[i]))
            return i;
    return -1;
}

void conf_read(const char *path)
{
    char b[260];
    char *p, *e, *v;
    int n, fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return;
    n = read(fd, b, 256);
    close(fd);
    b[n > 0 ? n : 0] = 0;
    for (p = b; *p; p = e) {
        e = strchr(p, '\n');
        if (e)
            *e++ = 0;
        else
            e = p + strlen(p);
        v = strchr(p, ' ');
        if (!v || *p == '#')
            continue;
        *v++ = 0;
        while (*v == ' ')
            v++;
        n = strlen(v);
        while (n && (v[n - 1] == ' ' || v[n - 1] == '\r'))
            v[--n] = 0;
        if (!strcmp(p, "printer") && n && n < (int)sizeof p_to)
            strcpy(p_to, v);
        else if (!strcmp(p, "type") && type_of(v) >= 0)
            p_type = type_of(v);
        else if (!strcmp(p, "paper"))
            p_letter = !strcmp(v, "letter");
    }
}

// ~/.lprc: home from u_home (sdk/desk/util.h) or, on the PC, HOME
void conf_own(char *to)
{
#ifdef __LINCPC__
    u_home(to);
#else
    strcpy(to, getenv("HOME"));
#endif
    strcat(to, "/.lprc");
}

void conf_all()
{
    char p[64];
    conf_read("/etc/lp.conf");
    conf_own(p);
    conf_read(p);
}
#endif
