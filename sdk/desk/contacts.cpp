// contacts.cpp - Contacts: people, their addresses, telephones and birthdays (plan item 236)
//
//      deskcont [file.vcf]         a .vcf file: its people are put to the others
//
//      on the PC:   tools/lcc.py sdk/desk/contacts.cpp -o DESKCONT --pages 41
//
// On the left the people, in the order of their names; on the right who is chosen. A click on a line there, or RETURN,
// writes it anew: RETURN keeps it and goes to the next. Letters typed otherwise go to the first name that begins with
// them. The file is ~/.contacts (people.h): Mail takes addresses from it, Calendar the birthdays.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <desk.h>
#define U_BUF 512
#include "util.h"
#include "people.h"
#include "vcf.h"
#define FD_NOFILE
#include "filedlg.h"
#include "keys.h"
#include "syncer.h"

enum { NMAX = 160, POOL = 5400, ROWS = 15, LW = 21, CARD = 23, CW = 36, CAP = 7 };     // (CARD: its column)
char *g_pool;                           // their lines, each with its 0
int g_len;
int g_at[NMAX];                         // where each begins, in the order of the names
int g_n, g_cho = -1, g_top;             // so many; who is chosen; the first that shows
int g_row = -1;                         // the part being written, -1: none
int g_new;                              // the person was made a moment ago: ESC takes it back
char g_line[64];                        // what is being written, or looked for
int g_del;                              // Delete was pressed: once more
int g_full;                             // the file has more than there is room for: it is let alone
char g_path[64], g_file[64];
int g_win, g_grid, g_bar, g_say, g_b[3];
char g_st[CARD + CW];                   // the styles of a row

const char *g_cap[PE_PARTS] = {"Name", "Mail", "Phone", "Born", "Note"};
const int g_max[PE_PARTS] = {40, 48, 24, 10, 58};

char *who(int k) { return g_pool + g_at[k]; }

int before(const char *a, const char *b)        // does a's name come before b's?
{
    for (;; a++, b++) {
        int x = pe_low(*a & 255), y = pe_low(*b & 255);
        if (x == 9) x = 0;
        if (y == 9) y = 0;
        if (x != y || !x)
            return x < y;
    }
}

int add(const char *line)               // a person more: the place in the order, -1: no room
{
    int n = strlen(line) + 1, k = g_n;
    if (g_n == NMAX || g_len + n > POOL)
        return -1;
    memcpy(g_pool + g_len, line, n);
    while (k > 0 && before(line, who(k - 1))) {
        g_at[k] = g_at[k - 1];
        k--;
    }
    g_at[k] = g_len;
    g_len += n;
    g_n++;
    return k;
}

void drop(int k)
{
    int at = g_at[k], n = strlen(g_pool + at) + 1, i;
    memmove(g_pool + at, g_pool + at + n, g_len - at - n);
    g_len -= n;
    g_n--;
    for (i = k; i < g_n; i++)
        g_at[i] = g_at[i + 1];
    for (i = 0; i < g_n; i++)
        if (g_at[i] > at)
            g_at[i] -= n;
}

int change(int k, int part, const char *v)      // a part of person k is v now: where that person is then, -1: no room
{
    char l[PE_LINE + 64], t[64];
    int i;
    l[0] = 0;
    for (i = 0; i < PE_PARTS; i++) {
        strcat(l, i == part ? v : pe_part(who(k), i, t, sizeof t));
        if (i < PE_PARTS - 1)
            strcat(l, "\t");
    }
    for (i = strlen(l); i && l[i - 1] == '\t'; )
        l[--i] = 0;
    if (i >= PE_LINE || g_len + i - (int)strlen(who(k)) > POOL)
        return -1;
    drop(k);
    return add(l);
}

void say(const char *s) { ctl_text(g_win, g_say, s); }

// ---- the file ----------------------------------------------------------------------------------------------------
void load()
{
    char l[PE_LINE];
    sy_other(g_path);
    if (pe_open(g_path) < 0)
        return;
    while (pe_line(l))
        if (add(l) < 0)
            g_full = 1;
}

int g_out, g_bad;

void put(const char *s)
{
    int n = strlen(s);
    if (write(g_out, s, n) != n)
        g_bad = 1;
}

void store()                            // the lines with a # first, then the people
{
    char tmp[68], l[PE_LINE];
    int c, k = 0;
    if (g_full) {
        say("Too many people here: not kept");
        return;
    }
    strcpy(tmp, g_path);
    strcat(tmp, "~");
    g_bad = 0;
    g_out = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (g_out < 0)
        g_bad = 1;
    else {
        if (pe_open(g_path) >= 0)
            do {
                c = pe_get();
                if (c >= 0 && k < PE_LINE - 2)
                    l[k++] = c;
                if (c == '\n') {
                    l[k] = 0;
                    if (l[0] == '#')
                        put(l);
                    k = 0;
                }
            } while (c >= 0);
        for (k = 0; k < g_n; k++) {
            put(who(k));
            put("\n");
        }
        if (close(g_out) < 0)
            g_bad = 1;
    }
    if (g_bad) {
        unlink(tmp);
        say("Cannot write ~/.contacts");
    } else {
        unlink(g_path);
        rename(tmp, g_path);
    }
    sy_other(g_path);
}

// ---- what shows --------------------------------------------------------------------------------------------------
int cells(const char *s)
{
    int n = 0;
    for (; *s; s++)
        n += (*s & 0xC0) != 0x80;
    return n;
}

void row(int r, int at, int w, const char *s, int cap, int style, int rest)
{                                       // a piece of a row: s, blanks after it; its first cap cells in a style, the others in another
    char t[56];                         // (a message holds 56 bytes)
    int from = at;
    w += at;
    while (at < w) {
        int n = 0, c = 0;
        while (n < 50 && at + c < w) {
            if (*s) {
                do
                    t[n++] = *s++;
                while ((*s & 0xC0) == 0x80);
            } else
                t[n++] = ' ';
            c++;
        }
        t[n] = 0;
        grid_put(g_win, g_grid, r, at, t);
        at += c;
    }
    memset(g_st, style, cap);
    memset(g_st + cap, rest, w - from - cap);
    grid_style(g_win, g_grid, r, from, g_st, w - from);
}

void draw_list()
{
    char t[64];
    for (int r = 0; r < ROWS; r++) {
        t[0] = 0;
        if (g_top + r < g_n) {
            pe_part(who(g_top + r), PE_NAME, t, sizeof t);
            if (!t[0])
                strcpy(t, "(new)");
        }
        int st = g_top + r == g_cho ? GA_CODE : GA_PLAIN;
        row(r, 0, LW, t, 0, st, st);
    }
    scroll_set(g_win, g_bar, g_top, g_n, ROWS);
}

void shown_date(char *t)                // 1980-05-17 as 17/5/1980, 05-17 as 17/5
{
    int y, m, d = pe_born(t, &y, &m);
    if (!d)
        return;
    itoa(d, t);
    strcat(t, "/");
    u_num(t, m);
    if (y) {
        strcat(t, "/");
        u_num(t, y);
    }
}

void draw_part(int k)
{
    char l[CAP + 68];
    const char *v = g_line;
    strcpy(l, "       ");
    memcpy(l, g_cap[k], strlen(g_cap[k]));
    if (k == g_row) {                   // (of what is being written the end shows)
        int n = cells(v) - (CW - CAP - 1);
        while (n > 0)
            if ((*++v & 0xC0) != 0x80)
                n--;
        strcat(l, v);
        grid_cursor(g_win, g_grid, 1 + k * 2, CARD + cells(l));
    } else if (g_cho >= 0) {
        pe_part(who(g_cho), k, l + CAP, 64);
        if (k == PE_BORN)
            shown_date(l + CAP);
    }
    row(1 + k * 2, CARD, CW, l, CAP, k == g_row ? GA_EM : GA_STRONG, k ? GA_PLAIN : GA_EM);
}

void draw_card()
{
    for (int k = 0; k < PE_PARTS; k++)
        draw_part(k);
    if (g_row < 0)
        grid_cursor(g_win, g_grid, -1, 0);
    if (g_del) {
        g_del = 0;
        ctl_text(g_win, g_b[2], "Delete");
    }
}

void choose(int k)                      // person k, and in sight
{
    if (k >= g_n)
        k = g_n - 1;
    if (k < 0 && g_n)
        k = 0;
    g_cho = k;
    if (k < g_top)
        g_top = k < 0 ? 0 : k;
    if (k >= g_top + ROWS)
        g_top = k - ROWS + 1;
    draw_list();
    draw_card();
}

void go_to(int k)                       // another person: if the list stays where it is, only the two rows change
{
    int was = g_cho;
    if (k < g_top || k >= g_top + ROWS || was < g_top || was >= g_top + ROWS) {
        choose(k);
        return;
    }
    g_cho = k;
    memset(g_st, GA_PLAIN, LW);
    grid_restyle(g_win, g_grid, was - g_top, 0, g_st, LW);
    memset(g_st, GA_CODE, LW);
    grid_restyle(g_win, g_grid, k - g_top, 0, g_st, LW);
    draw_card();
}

void hint()
{
    char t[40];
    if (g_row >= 0) {
        say(g_row == PE_BORN ? "17/5/1980, or 17/5" : "RETURN: next line  ESC: done");
        return;
    }
    t[0] = 0;
    u_num(t, g_n);
    strcat(t, g_n == 1 ? " person" : " people");
    say(t);
}

int still()                             // somebody else has written the file (davsync): it is read again. 0: who was chosen is not in it
{
    char l[PE_LINE];
    int k;
    if (!sy_other(g_path))
        return 1;
    l[0] = 0;
    if (g_cho >= 0)
        strcpy(l, who(g_cho));
    g_n = g_len = g_full = 0;
    load();
    if (g_new || g_cho < 0) {
        if (g_new)
            g_cho = add(l);
        return 1;
    }
    for (k = 0; k < g_n; k++)
        if (!strcmp(who(k), l)) {
            g_cho = k;
            return 1;
        }
    g_row = -1;
    g_line[0] = 0;
    choose(0);
    say("Changed meanwhile: once more");
    return 0;
}

// ---- writing a line ----------------------------------------------------------------------------------------------
int keep()                              // what is being written goes to the person: 0 it cannot
{
    char *v = g_line, t[12];
    int n, y = 0, m;
    while (*v == ' ')
        v++;
    for (n = strlen(v); n && v[n - 1] == ' '; )
        v[--n] = 0;
    if (g_row == PE_NAME && (!*v || *v == '#')) {
        say("A name is needed");
        return 0;
    }
    if (g_row == PE_BORN && *v) {       // 17/5/1980, 17.5.80, 17/5, 1980-05-17
        if (!pe_born(v, &y, &m)) {
            int a[3], k = 0;
            const char *p = v;
            a[2] = 0;
            while (k < 3 && *p >= '0' && *p <= '9') {
                a[k++] = atoi(p);
                while (*p >= '0' && *p <= '9')
                    p++;
                if (*p == '/' || *p == '.' || *p == '-')
                    p++;
            }
            if (*p || k < 2 || a[0] < 1 || a[0] > 31 || a[1] < 1 || a[1] > 12 || (k == 3 && (a[2] < 1800 || a[2] > 2099))) {
                say("Like 17/5/1980, or 17/5");
                return 0;
            }
            t[0] = 0;
            if (k == 3) {
                u_num(t, a[2]);
                strcat(t, "-");
            }
            n = strlen(t);
            t[n] = '0' + a[1] / 10;
            t[n + 1] = '0' + a[1] % 10;
            t[n + 2] = '-';
            t[n + 3] = '0' + a[0] / 10;
            t[n + 4] = '0' + a[0] % 10;
            t[n + 5] = 0;
            v = t;
        }
    }
    if (v != t) {                       // (reading the file wants g_line)
        memmove(g_line, v, strlen(v) + 1);
        v = g_line;
    }
    if (!still())
        return 0;
    n = change(g_cho, g_row, v);
    if (n < 0) {
        say("It is full");
        return 0;
    }
    g_cho = n;
    g_new = 0;
    store();
    return 1;
}

void done()
{
    g_row = -1;
    g_line[0] = 0;
    choose(g_cho);
    hint();
}

void give_up()                          // ESC: the line as it was; who has no name yet is gone
{
    if (g_new && g_cho >= 0)
        drop(g_cho);
    g_new = 0;
    done();
}

void edit(int k)                        // line k of who is chosen
{
    if (g_cho < 0)
        return;
    g_row = k;
    pe_part(who(g_cho), k, g_line, sizeof g_line);
    if (k == PE_BORN)
        shown_date(g_line);
    draw_card();
    hint();
}

int leave()                             // before something else is done: what is being written is kept. 0: it cannot be
{
    if (g_row >= 0) {
        if (g_new && !g_line[0])
            give_up();
        else if (!keep())
            return 0;
        else
            done();
    }
    g_line[0] = 0;
    return 1;
}

void typing(int c)
{
    int n = strlen(g_line), max = g_row < 0 ? 20 : g_max[g_row];
    if (c == 127 || c == 8) {
        while (n > 1 && (g_line[n - 1] & 0xC0) == 0x80)
            n--;
        if (n)
            g_line[n - 1] = 0;
    } else if (c >= 32 && n < max && (c < 0xC0 || n < max - 1)) {
        g_line[n] = c;
        g_line[n + 1] = 0;
    }
}

void find()                             // the first whose name has a word that begins with g_line
{
    char t[64];
    int k;
    for (int pass = 0; pass < 2; pass++)
        for (k = 0; k < g_n; k++) {
            pe_part(who(k), PE_NAME, t, sizeof t);
            int i = 0;
            while (g_line[i] && pe_low(t[i] & 255) == pe_low(g_line[i] & 255))
                i++;
            if (!g_line[i] || (pass && pe_starts(t, g_line))) {
                choose(k);
                say(g_line);
                return;
            }
        }
    typing(127);                        // (nobody: the letter is not taken)
}

// ---- the buttons and the menu ------------------------------------------------------------------------------------
void fresh()
{
    still();
    int k = add("");
    if (k < 0 || g_full) {
        if (k >= 0)
            drop(k);
        say("It is full");
        return;
    }
    g_new = 1;
    choose(k);
    edit(0);
}

void deleted()
{
    if (g_cho < 0)
        return;
    if (!g_del) {
        g_del = 1;
        ctl_text(g_win, g_b[2], "Sure?");
        return;
    }
    if (!still())
        return;
    drop(g_cho);
    store();
    choose(g_cho);
    hint();
}

void write_to()                         // a message in Mail
{
    char c[90];
    struct stat st;
    strcpy(c, "/usr/bin/deskmail");
    if (stat(c, &st) < 0) {
        say("Mail is not installed");
        return;
    }
    strcat(c, " -t ");
    if (g_cho < 0 || !pe_part(who(g_cho), PE_MAIL, c + 21, 50)[0]) {
        say("No mail address");
        return;
    }
    desk_run(c);
}

void import(const char *path)
{
    char l[PE_LINE], t[64], *old;
    int k, i, more = 0, same = 0, over = 0;
    if (pe_open(path) < 0) {
        say("Cannot read it");
        return;
    }
    if (sy_other(g_path)) {             // (davsync has written it meanwhile)
        g_n = g_len = g_full = 0;
        g_cho = -1;
        load();
        pe_open(path);
    }
    vc_peek = -2;
    say("...");
    while (vc_card(l)) {
        for (k = 0; k < g_n && (before(l, who(k)) || before(who(k), l)); k++)
            ;
        if (k == g_n) {
            if (add(l) < 0)
                over = 1;
            else
                more++;
            continue;
        }
        same++;                         // (somebody of that name is there: what was empty is filled)
        for (i = 1; i < PE_PARTS && k >= 0; i++)
            if (!pe_part(who(k), i, t, sizeof t)[0] && pe_part(l, i, t, sizeof t)[0])
                k = change(k, i, t);
    }
    store();
    choose(g_cho < 0 ? 0 : g_cho);
    if (g_bad || g_full)
        return;
    t[0] = 0;
    u_num(t, more);
    strcat(t, " new");
    if (same) {
        strcat(t, ", ");
        u_num(t, same);
        strcat(t, " were here");
    }
    say(over ? "Not all: it is full" : t);
}

void export_(const char *path)
{
    char t[140], *p;
    g_bad = 0;
    g_out = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (g_out < 0) {
        say("Cannot write it");
        return;
    }
    for (int k = 0; k < g_n; k++) {
        const char *l = who(k);
        put("BEGIN:VCARD\r\nVERSION:3.0\r\n");
        vc_put(t, "FN:", l, PE_NAME);
        put(t);
        vc_put(t, "", l, PE_NAME);      // N: the family's name, the last word, first
        p = t + strlen(t) - 2;
        *p = 0;
        while (p > t && p[-1] != ' ')
            p--;
        put("N:");
        put(p);
        put(";");
        if (p > t) {
            p[-1] = 0;
            put(t);
        }
        put(";;;\r\n");
        vc_put(t, "EMAIL:", l, PE_MAIL);
        put(t);
        vc_put(t, "TEL:", l, PE_PHONE);
        put(t);
        vc_put(t, "BDAY:", l, PE_BORN);
        put(t);
        vc_put(t, "NOTE:", l, PE_NOTE);
        put(t);
        put("END:VCARD\r\n");
    }
    if (close(g_out) < 0)
        g_bad = 1;
    say(g_bad ? "Cannot write it" : "Written");
}

void menu(int k)
{
    if (k == 0 || k == 1) {
        u_home(g_file);
        int r = u_dialog(k, "vcf", g_file);
        if (r < 0)
            say("No dialog (cpk upgrade)");
        else if (r) {
            if (k)
                export_(g_file);
            else
                import(g_file);
        }
    } else {                            // with a server's, by the bridge
        char t[82];
        say("The server is asked ...");
        if (sy_run("contacts", t, 80)) {
            g_n = g_len = g_full = g_top = 0;
            load();
            choose(g_n ? 0 : -1);
        }
        t[31] = 0;
        say(t);
    }
}

void scrolled(int by)
{
    int top = g_top + by;
    if (top > g_n - ROWS) top = g_n - ROWS;
    if (top < 0) top = 0;
    if (top != g_top) {
        g_top = top;
        draw_list();
    }
}

void key(int c)
{
    if (c >= 256) {
        int by = c == K_UP ? -1 : c == K_DOWN;
        if (!by)
            return;
        if (g_row < 0) {
            if (g_cho + by >= 0 && g_cho + by < g_n)
                go_to(g_cho + by);
            g_line[0] = 0;
        } else if (g_row + by >= 0 && g_row + by < PE_PARTS && keep()) {
            by += g_row;
            g_row = -1;
            choose(g_cho);
            edit(by);
        }
    } else if (c == 27) {
        if (g_row >= 0)
            give_up();
        else {
            g_line[0] = 0;
            choose(g_cho);
            hint();
        }
    } else if (c == 13 || c == 9) {
        if (g_row < 0) {
            g_line[0] = 0;
            edit(0);
        } else if (keep()) {
            int k = g_row + 1;
            if (k == PE_PARTS)
                done();
            else {
                g_row = -1;
                choose(g_cho);
                edit(k);
            }
        }
    } else {
        typing(c);
        if (g_row >= 0)
            draw_part(g_row);
        else if (g_line[0] && (c & 0xC0) != 0xC0)
            find();
        else
            hint();
    }
}

int main(int argc, char **argv)
{
    if (desk_open() < 0) {
        printf("deskcont: no desktop runs (startx)\n");
        return 1;
    }
    g_pool = (char *)malloc(POOL);
    u_home(g_path);
    if (strcmp(g_path, "/"))
        strcat(g_path, "/");
    strcat(g_path, ".contacts");
    load();
    g_win = win_new("Contacts", 8, 14, CARD + CW + 5, 18 + ROWS * 7);
    if (g_win < 0)
        return 1;
    win_menu(g_win, "File|Import .vcf...|Export .vcf...|Synchronize|Quit");
    g_bar = ctl_scroll(g_win, 1, 3, ROWS * 7);
    g_grid = ctl_sgrid(g_win, 4, 3, CARD + CW, ROWS);
    g_say = ctl_label(g_win, 1, 8 + ROWS * 7, "");
    g_b[0] = ctl_button(g_win, 34, 5 + ROWS * 7, 7, "New");
    g_b[1] = ctl_button(g_win, 42, 5 + ROWS * 7, 11, "Write to");
    g_b[2] = ctl_button(g_win, 54, 5 + ROWS * 7, 9, "Delete");
    choose(-1);
    hint();
    if (argc > 1)
        import(argv[1]);
    win_show(g_win);
    struct DeskEvent e;
    for (;;) {
        int got = desk_event(&e, k_wait());
        if (got < 0)
            break;
        if (!got) {
            k_alone();
            continue;
        }
        if (e.kind == EV_CLOSE || (e.kind == EV_MENU && e.key == 3)) {
            leave();
            break;
        }
        if (e.kind == EV_MENU) {
            if (leave())
                menu(e.key);
        } else if (e.kind == EV_CLICK) {
            if (!leave())
                continue;
            if (e.ctl == g_b[0])
                fresh();
            else if (e.ctl == g_b[1])
                write_to();
            else if (e.ctl == g_b[2])
                deleted();
        } else if (e.kind == EV_SCROLL)
            scrolled(e.key == SCROLL_UP ? -1 : e.key == SCROLL_DOWN ? 1 : e.key == SCROLL_PAGEUP ? 1 - ROWS : ROWS - 1);
        else if (e.kind == EV_GRID) {
            if (!leave())
                continue;
            if (e.col < CARD) {
                if (g_top + e.key < g_n) {
                    go_to(g_top + e.key);
                    hint();
                }
            } else if (e.key & 1 && e.key < 11)
                edit(e.key >> 1);
        } else if (e.kind == EV_KEY)
            k_text(e.text);
    }
    win_close(g_win);
    desk_close();
    return 0;
}
