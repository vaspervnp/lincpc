// community.cpp - the site of LinCPC from the console: works, scores, the login (plan item 209)
//
//      community login [CODE]              once, with a code from the site
//      community send FILE [TITLE [DESCRIPTION]]
//      community list [KIND] [WORDS]       KIND: programs, pictures, music, source, rooms
//      community show N                    a work's description
//      community get N [FILE]
//      community remove N                  one of one's own
//      community scores                    the games' best in this home to the site
//      community table [GAME]              who is best
//      community logout
//
//      on the PC:   make community         (net.h wants the CRC's blob, build/desk/crcb.h)
//
// docs/COMMUNITY.md: what the site is, and how the two speak with each other.
#include "net.h"
#include <lincpc.h>

int g_yes;                              // -y: nothing is asked
int g_dots;

void cm_step(long done, long all)       // a line of its own that changes: "sending 12K of 40K"
{
    if (!isatty(1))
        return;
    int k = done >> 10;
    if (g_dots == k + 1 && done != all)
        return;
    g_dots = k + 1;
    printf("\r%dK", k);
    if (all > 0)
        printf(" of %dK", (int)(all + 1023 >> 10));
    if (done == all) {
        printf("\r            \r");
        g_dots = 0;
    }
}

int bad()
{
    printf("community: %s\n", cm_say);
    return 1;
}

int ask(const char *what, char *to, int n)      // a line from the keyboard: its length, -1 at the end
{
    int k = 0;
    char c;
    printf("%s", what);
    while (read(0, &c, 1) == 1) {
        if (c == '\n') {
            to[k] = 0;
            return k;
        }
        if (k < n - 1 && c != '\r')
            to[k++] = c;
    }
    to[k] = 0;
    printf("\n");
    return k ? k : -1;
}

int sure(const char *what)
{
    char t[8];
    if (g_yes)
        return 1;
    return ask(what, t, 8) > 0 && (t[0] == 'y' || t[0] == 'Y');
}

int login(const char *code)
{
    char t[32];
    if (cm_user[0] && !sure("You are logged in already. Log in anew (y/n)? "))
        return 1;
    if (!code) {
        printf("The site gives you a code, in a browser on another machine:\n  %s/mine\n", cm_site);
        if (ask("Code: ", t, 32) < 0)
            return 1;
        code = t;
    }
    if (cm_login(code) < 0)
        return bad();
    printf("Logged in as %s.\n", cm_user);
    return 0;
}

int send(int argc, char **argv)
{
    char title[64], text[256];
    if (!cm_me())
        return bad();
    const char *path = argv[0];
    int kind = cm_kind(cm_base(path));
    if (cm_may(path) < 0)
        return bad();
    title[0] = text[0] = 0;
    if (argc > 1) {
        if (strlen(argv[1]) > 60 || (argc > 2 && strlen(argv[2]) > 250)) {
            printf("community: a title has at most 60 characters, a description here 250\n");
            return 1;
        }
        strcpy(title, argv[1]);
        if (argc > 2)
            strcpy(text, argv[2]);
    } else if (!g_yes) {
        if (ask("Title: ", title, 61) < 0 || ask("Description (one line, or nothing): ", text, 251) < 0)
            return 1;
    }
    printf("%s, a %s, goes to the site under the name %s.\n", cm_base(path), kind == 4 ? "file of rooms for boxes" : kind == 3 ? "source text" : kind == 2 ? "song" : cm_kinds[kind], cm_user);
    printf("What you send is PUBLIC: everybody can see it, download it and\npass it on. Nothing personal, nothing that is not yours.\n");
    if (!sure("Send it (y/n)? "))
        return 1;
    if (cm_send(path, kind, title, text) < 0)
        return bad();
    const char *n = cm_say;
    while (*n && *n != ' ')
        n++;
    printf("%s: %s/works/%s\n", cm_say[0] == 'c' ? "Changed" : "It is there", cm_site, *n ? n + 1 : n);
    return 0;
}

char g_row[200];

void column(const char *s, int n)       // s in n columns
{
    int k = 0;
    for (; s[k] && k < n; k++)
        ;
    write(1, s, k);
    for (; k <= n; k++)
        write(1, " ", 1);
}

void escaped(char *to, const char *s, int n)    // as an address has it
{
    int k = strlen(to);
    for (; *s && k < n - 4; s++)
        if ((*s >= '0' && *s <= '9') || (*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z'))
            to[k++] = *s;
        else {
            to[k++] = '%';
            cm_hex(to + k, (const unsigned char *)s, 1);
            k += 2;
        }
    to[k] = 0;
}

int list(int argc, char **argv)
{
    char p[96];
    int page = 1, kind = -1;
    if (argc)
        for (int k = 0; k < 5 && kind < 0; k++)
            if (!memcmp(argv[0], cm_kinds[k], strlen(cm_kinds[k])))
                kind = k;
    if (kind >= 0) {
        argc--;
        argv++;
    }
    for (;;) {
        strcpy(p, "/api/works?page=");
        cm_num(p + 16, page);
        if (kind >= 0) {
            strcat(p, "&kind=");
            strcat(p, cm_kinds[kind]);
        }
        if (argc) {
            strcat(p, "&q=");
            for (int k = 0; k < argc; k++) {
                if (k)
                    strcat(p, "+");
                escaped(p, argv[k], 90);
            }
        }
        if (cm_get(p) != 200)
            return bad();
        int more = 0, n = 0;
        while (cm_line(g_row, 200) >= 0) {
            if (!strcmp(g_row, "end") || (more = !strcmp(g_row, "more")))
                break;
            char f[200];
            if (!n++ && page == 1)
                printf("    N kind    file           by               title\n");
            strcpy(f, g_row);
            char *id = cm_field(f, 0);
            write(1, "     ", 5 - (strlen(id) > 5 ? 5 : strlen(id)));
            printf("%s ", id);
            strcpy(f, g_row);
            column(cm_field(f, 1), 7);
            strcpy(f, g_row);
            column(cm_field(f, 4), 14);
            strcpy(f, g_row);
            column(cm_field(f, 3), 16);
            strcpy(f, g_row);
            char *t = cm_field(f, 5);
            t[31] = 0;
            printf("%s\n", t);
        }
        http_close(&cm_h);
        if (!n && page == 1)
            printf("nothing was found\n");
        if (!more || !isatty(1))
            return 0;
        g_yes = 0;
        if (!sure("More (y/n)? "))
            return 0;
        page++;
    }
}

int show(const char *n, char *line)     // the first line of work n into line (200), its texts printed when line is 0
{
    char p[40];
    strcpy(p, "/api/works/");
    cm_num(p + 11, atoi(n));
    if (cm_get(p) != 200)
        return bad();
    if (line)
        cm_line(line, 200);
    else {
        char f[200];
        cm_line(g_row, 200);
        strcpy(f, g_row);
        printf("%s\n", cm_field(f, 5));
        strcpy(f, g_row);
        printf("%s", cm_field(f, 4));
        strcpy(f, g_row);
        printf(", %s", cm_field(f, 1));
        strcpy(f, g_row);
        printf(" of %s bytes", cm_field(f, 2));
        strcpy(f, g_row);
        printf(", by %s", cm_field(f, 3));
        cm_line(g_row, 200);
        strcpy(f, g_row);
        printf(", %s", cm_field(f, 0));
        printf(", fetched %s times\n\n", cm_field(g_row, 1));
        while (cm_line(g_row, 200) >= 0)
            printf("%s\n", g_row);
    }
    http_close(&cm_h);
    return 0;
}

int get(const char *n, const char *to)
{
    char f[200];
    if (show(n, g_row))
        return 1;
    strcpy(f, g_row);
    int program = !strcmp(cm_field(f, 1), "program");
    strcpy(f, g_row);
    char *name = cm_field(f, 4);
    if (!to && !cm_name(name)) {
        printf("community: the site gives no name this system knows: say one\n");
        return 1;
    }
    if (!to)
        to = name;
    struct stat st;
    if (stat(to, &st) == 0) {
        printf("%s is there already. ", to);
        if (!sure("Write over it (y/n)? "))
            return 1;
    }
    if (cm_fetch(atoi(n), to, program) < 0)
        return bad();
    printf("%s is here.%s\n", to, program ? " Nobody has looked at what it does: be careful with it." : "");
    return 0;
}

int remove_(const char *n)
{
    char p[48];
    if (!cm_me())
        return bad();
    if (!sure("Take it off the site (y/n)? "))
        return 1;
    strcpy(p, "/api/works/");
    strcpy(cm_num(p + 11, atoi(n)), "/remove");
    if (cm_post(p, "", 0, -1, 0, 1) != 200)
        return bad();
    http_close(&cm_h);
    printf("It is gone from the site.\n");
    return 0;
}

int scores()
{
    if (!cm_me())
        return bad();
    for (int g = 0; g < CM_GAMES; g++)
        if (cm_score(g))
            printf("%s %u\n", cm_game[g], cm_score(g));
    if (cm_score(0) + cm_score(1) + cm_score(2) + cm_score(3) == 0 && !cm_score(4) && !cm_score(5) && !cm_score(6) && !cm_score(7)) {
        printf("The games have kept no score here yet.\n");
        return 0;
    }
    if (!sure("Everybody sees them on the site, with your name. Send them (y/n)? "))
        return 1;
    if (cm_scores() < 0)
        return bad();
    while (cm_line(g_row, 200) > 0) {
        char f[200];
        strcpy(f, g_row);
        printf("%s: ", cm_field(f, 0));
        strcpy(f, g_row);
        printf("place %s", cm_field(f, 1));
        strcpy(f, g_row);
        printf(" of %s", cm_field(f, 2));
        printf(", with %s\n", cm_field(g_row, 3));
    }
    http_close(&cm_h);
    return 0;
}

int table(const char *game)
{
    char p[48], f[200];
    strcpy(p, "/api/scores");
    if (game) {
        strcat(p, "/");
        escaped(p, game, 44);
    }
    for (char *q = p + 11; game && *q; q++)     // (mines-9x9: the - may stay as it is)
        if (!memcmp(q, "%2d", 3)) {
            *q = '-';
            strcpy(q + 1, q + 3);
        }
    if (cm_get(p) != 200)
        return bad();
    int n = 0;
    while (cm_line(g_row, 200) > 0) {
        n++;
        if (game) {
            printf("%d. ", n);
            strcpy(f, g_row);
            column(cm_field(f, 1), 16);
            strcpy(f, g_row);
            column(cm_field(f, 0), 7);
            printf("%s\n", cm_field(g_row, 2));
            continue;
        }
        strcpy(f, g_row);
        column(cm_field(f, 0), 12);
        strcpy(f, g_row);
        char *best = cm_field(f, 3);
        if (!*best) {
            printf("-\n");
            continue;
        }
        printf("%s ", best);
        strcpy(f, g_row);
        printf("%s, ", cm_field(f, 2));
        printf("%s\n", cm_field(g_row, 4));
    }
    http_close(&cm_h);
    if (!n)
        printf("Nobody has sent a score yet.\n");
    return 0;
}

int logout()
{
    if (!cm_me())
        return bad();
    int r = cm_logout();
    printf(r == 200 ? "Logged out.\n" : "Logged out here. The site was not told: take this machine off there too.\n");
    return 0;
}

int help()
{
    if (cm_user[0])
        printf("%s, logged in as %s\n", cm_site, cm_user);
    else
        printf("%s, not logged in\n", cm_site);
    printf("community login [CODE]          once, with a code from the site\n"
           "          send FILE [TITLE [DESCRIPTION]]   what you send is public\n"
           "          list [programs|pictures|music|source] [WORDS]\n"
           "          show N, get N [FILE], remove N\n"
           "          scores                the games' best from here to the site\n"
           "          table [GAME]          who is best\n"
           "          logout\n"
           "-y in front: nothing is asked\n");
    return 0;
}

int main(int argc, char **argv)
{
    argc--;
    argv++;
    if (argc && !strcmp(argv[0], "-y")) {
        g_yes = 1;
        argc--;
        argv++;
    }
    cm_init();
    if (!argc)
        return help();
    const char *c = argv[0], *a = argc > 1 ? argv[1] : 0, *b = argc > 2 ? argv[2] : 0;
    if (!strcmp(c, "login"))
        return login(a);
    if (!strcmp(c, "logout"))
        return logout();
    if (!strcmp(c, "send") && a)
        return send(argc - 1, argv + 1);
    if (!strcmp(c, "list"))
        return list(argc - 1, argv + 1);
    if (!strcmp(c, "show") && a)
        return show(a, 0);
    if (!strcmp(c, "get") && a)
        return get(a, b);
    if (!strcmp(c, "remove") && a)
        return remove_(a);
    if (!strcmp(c, "scores"))
        return scores();
    if (!strcmp(c, "table"))
        return table(a);
    help();
    return 1;
}
