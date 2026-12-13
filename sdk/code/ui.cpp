// ui.cpp - what the editor asks and shows besides the text: a question on
// the bottom line, the files of a directory, the commands, and what the
// last build said.
#include "code.h"

// ---- a question on the bottom line ----
// `msg` is the question; `buf` holds what stands there first and gets the
// answer. RETURN: 1, ESC: 0 (and buf may have been changed).
int ask(char *buf, int max)
{
    int n = strlen(buf), lab = strlen(msg), room = cols - lab - 4, k, r;
    for (;;) {
        at(rows - 1, 0);
        inverse(1);
        outc(' ');
        outn(msg, lab);
        inverse(0);
        outc(' ');
        if (n > room)
            outn(buf + n - room, room);
        else
            outn(buf, n);
        eol();
        k = key();
        if (k == 13 || k == 10) {
            r = 1;
            break;
        }
        if (k == K_ESC || k < 0) {
            r = 0;
            break;
        }
        if (k == 127 || k == 8) {
            if (n > 0)
                buf[--n] = 0;
        } else if (k >= 32 && k < 127 && n < max - 1) {
            buf[n++] = k;
            buf[n] = 0;
        }
    }
    msg[0] = 0;
    statdirty = 1;
    return r;
}

int yes()                               // `msg` is the question: 1 yes, 0 no, -1 ESC
{
    int k, r = -2;
    at(rows - 1, 0);
    inverse(1);
    outc(' ');
    outpad(msg, strlen(msg) < cols - 3 ? strlen(msg) : cols - 3);
    outc(' ');
    inverse(0);
    eol();
    while (r == -2) {
        k = key();
        if (k == 'y' || k == 'Y')
            r = 1;
        else if (k == 'n' || k == 'N')
            r = 0;
        else if (k == K_ESC || k < 0)
            r = -1;
    }
    msg[0] = 0;
    statdirty = 1;
    return r;
}

static void head(const char *t)         // the top line of a screen that is not the text
{
    cursor(0);
    clear();
    at(0, 0);
    inverse(1);
    outpad(t, cols);
    inverse(0);
}

// ---- the files of a directory ----
// The names are in `scratch`, 16 bytes each: the name, and in the last byte
// 1 for a directory. Directories come first, then the files, each by name.
char pick[PATHLEN];                     // the directory that is shown
int nnames, sel, first;

static char *entry(int i)
{
    return scratch + i * 16;
}

static int full(char *path, const char *name)   // pick/name; 0 if that is too long a path
{
    if (strlen(pick) + strlen(name) + 2 > PATHLEN) {
        strcpy(msg, "That path is too long");
        return 0;
    }
    strcpy(path, pick);
    if (pick[1])
        strcat(path, "/");
    strcat(path, name);
    return 1;
}

static void add_name(const char *name, int dir)
{
    int i = pick[1] ? 1 : 0;            // (.. stays the first)
    char *e;
    if (nnames == MAXNAMES)
        return;
    for (; i < nnames; i++) {
        e = entry(i);
        if (dir != e[15] ? dir : strcmp(name, e) < 0)
            break;
    }
    e = entry(i);
    memmove(e + 16, e, (nnames - i) * 16);
    strcpy(e, name);
    e[15] = dir;
    nnames++;
}

static void read_names()
{
    char path[PATHLEN + NAMELEN + 2], name[NAMELEN + 2];
    int d;
    nnames = 0;
    if (pick[1]) {
        strcpy(entry(0), "..");
        entry(0)[15] = 1;
        nnames = 1;
    }
    d = pf_opendir(pick);
    if (d < 0) {
        report(errno);
        return;
    }
    while (pf_readdir(d, name) > 0) {
        if (name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0)))
            continue;
        if (full(path, name))
            add_name(name, pf_isdir(path) == 1);
    }
    pf_closedir(d);
    msg[0] = 0;
}

static void draw_name(int i)
{
    int per = cols >= 40 ? 20 : cols - 1;       // the width of a column of names
    int across = cols / per;
    int k = i - first;
    char *e = entry(i);
    char t[NAMELEN + 2];
    if (k < 0 || k >= across * H)
        return;
    strcpy(t, e);
    if (e[15])
        strcat(t, "/");
    at(1 + k % H, (k / H) * per);
    if (i == sel)
        inverse(1);
    outc(' ');
    outpad(t, per - 2);
    if (i == sel)
        inverse(0);
}

static void draw_names()
{
    char t[PATHLEN + 12];
    int i;
    strcpy(t, " Files of ");
    strcat(t, pick);
    head(t);
    for (i = 0; i < nnames; i++)
        draw_name(i);
    at(rows - 1, 0);
    if (msg[0]) {
        inverse(1);
        outc(' ');
        outpad(msg, strlen(msg) < cols - 3 ? strlen(msg) : cols - 3);
        inverse(0);
        msg[0] = 0;
    } else if (cols >= 80)
        out(" RETURN open   N new file   M new directory   D delete   ESC back");
    else
        out(" RETURN N M D ESC");
}

static void relative(char *path)        // a path below the editor's directory is written from there
{
    int n = strlen(wd);
    if (wd[1] == 0)
        n = 0;                          // (the root: every path is below it)
    if (!memcmp(path, wd, n) && path[n] == '/')
        memmove(path, path + n + 1, strlen(path + n + 1) + 1);
}

int files()
{
    char path[PATHLEN + NAMELEN + 2], name[NAMELEN + 1];
    int k, was, page, a;
    char *e, *q;
    strcpy(pick, wd);
    read_names();
    sel = 0;
    first = 0;
    draw_names();
    for (;;) {
        page = (cols / (cols >= 40 ? 20 : cols - 1)) * H;
        k = key();
        was = sel;
        e = entry(sel);
        if (k == K_ESC || k < 0)
            return 0;
        if (k == K_UP && sel > 0)
            sel--;
        else if (k == K_DOWN && sel + 1 < nnames)
            sel++;
        else if (k == K_LEFT && sel >= H)
            sel -= H;
        else if (k == K_RIGHT && sel + H < nnames)
            sel += H;
        else if ((k == 13 || k == 10) && nnames) {
            if (e[15]) {                // a directory: into it, or up from here
                if (!strcmp(e, "..")) {
                    q = pick + strlen(pick);
                    while (*q != '/')
                        q--;
                    if (q == pick)
                        q++;
                    *q = 0;
                } else if (full(path, e))
                    strcpy(pick, path);
                read_names();
                sel = first = 0;
                draw_names();
                continue;
            }
            if (!full(path, e) || !leave_file()) {
                draw_names();
                continue;
            }
            relative(path);
            open_file(path);
            return 1;
        } else if (k == 'n' || k == 'N' || k == 'm' || k == 'M') {
            name[0] = 0;
            a = k == 'n' || k == 'N';
            strcpy(msg, a ? "New file: " : "New directory: ");
            if (ask(name, NAMELEN) && name[0] && full(path, name)) {
                if (!a) {
                    if (pf_mkdir(path) < 0)
                        report(errno);
                    read_names();
                } else if (leave_file()) {
                    relative(path);
                    open_file(path);    // (the file is made when it is saved)
                    return 1;
                }
            }
            draw_names();
            continue;
        } else if ((k == 'd' || k == 'D') && nnames && strcmp(e, "..")) {
            strcpy(msg, "Delete ");
            strcat(msg, e);
            strcat(msg, "? (Y/N)");
            if (yes() == 1 && full(path, e)) {
                if ((e[15] ? rmdir(path) : unlink(path)) < 0)
                    report(errno);
                read_names();
                if (sel >= nnames)
                    sel = nnames ? nnames - 1 : 0;
            }
            draw_names();
            continue;
        }
        if (sel != was) {
            if (sel < first || sel >= first + page) {
                first = sel - sel % page;
                draw_names();
            } else {
                draw_name(was);
                draw_name(sel);
            }
        }
    }
}

// ---- the commands ----
int menu()
{
    int k;
    head(" code: the commands");
    if (cols >= 80) {
        at(2, 0);
        out("  The file                               The project\r\n");
        out("   S  Save                    CTRL+S      B  Build                     CTRL+B\r\n");
        out("   W  Save as ...                         R  Run, after a build        CTRL+R\r\n");
        out("   O  Files: open, new, delete  CTRL+O    L  What the build said       CTRL+L\r\n");
        out("   Q  Quit                    CTRL+Q      K  The next place it names   CTRL+K\r\n");
        out("   D  Debug: run it under cdb             A  What Run gives the program\r\n");
        out("  The text                                N  New project\r\n");
        out("   F  Find                    CTRL+F      P  Open a project            CTRL+P\r\n");
        out("   G  Go to a line            CTRL+G      V  The PC that builds C#\r\n");
        out("\r\n");
        out("  Keys in the text\r\n");
        out("   CTRL+X  cut the line       CTRL+C  copy it       CTRL+V  put the lines in\r\n");
        out("   CTRL+N  find the next      CLR     delete        TAB     four columns\r\n");
        out("   CTRL+A  start of the line  CTRL+E  its end\r\n");
        out("   CTRL+U  a screen up        CTRL+D  a screen down\r\n");
        out("   CTRL+T  top of the text    CTRL+Z  its end\r\n");
    } else {
        at(1, 0);
        out(" S save  W save as  O files  Q quit\r\n");
        out(" F find  G line     B build  R run\r\n");
        out(" L build said  K next place  D debug\r\n");
        out(" A arguments  N new  P open project\r\n");
        out(" V the PC that builds\r\n");
        out(" ^X cut ^C copy ^V paste ^N next\r\n");
        out(" ^A ^E line  ^U ^D screen  ^T ^Z text");
    }
    at(rows - 1, 0);
    out(" A letter, or ESC");
    k = key();
    if (k >= 'a' && k <= 'z')
        k -= 32;
    if (k == 'S')
        return 19;
    if (k == 'W')
        return C_SAVEAS;
    if (k == 'O')
        return 15;
    if (k == 'Q')
        return 17;
    if (k == 'F')
        return 6;
    if (k == 'G')
        return 7;
    if (k == 'B')
        return 2;
    if (k == 'R')
        return 18;
    if (k == 'L')
        return 12;
    if (k == 'K')
        return 11;
    if (k == 'A')
        return C_ARGS;
    if (k == 'N')
        return C_NEW;
    if (k == 'P')
        return 16;
    if (k == 'V')
        return C_SERVER;
    if (k == 'D')
        return C_DEBUG;
    return 0;
}

// ---- what the last build said ----
// The first lines of the log, with a bar: RETURN goes to the place that the
// line under the bar names.
void messages()
{
    char file[PATHLEN];
    unsigned line, start[24];
    int fd, n = 0, count = 0, i, k, bar = 0, len;
    char *p, *q;
    fd = open(tmpname('l'), O_RDONLY, 0);
    if (fd >= 0) {
        n = read(fd, scratch, 767);
        close(fd);
    }
    if (n <= 0) {
        strcpy(msg, "Nothing was built yet");
        return;
    }
    scratch[n] = 0;
    for (p = scratch; *p && count < H && count < 24; p = q) {
        start[count++] = p - scratch;
        q = strchr(p, '\n');
        if (q)
            *q++ = 0;
        else
            q = p + strlen(p);
    }
    head(" What the build said");
    for (;;) {
        for (i = 0; i < count; i++) {
            p = scratch + start[i];
            len = strlen(p);
            at(1 + i, 0);
            if (i == bar)
                inverse(1);
            outc(' ');
            outn(p, len < cols - 2 ? len : cols - 2);
            if (i == bar)
                inverse(0);
        }
        at(rows - 1, 0);
        out(" RETURN: to the place   ESC: back");
        k = key();
        if (k == K_UP && bar > 0)
            bar--;
        else if (k == K_DOWN && bar + 1 < count)
            bar++;
        else if (k == 13 || k == 10) {
            if (place_of(scratch + start[bar], file, &line) && leave_file()) {
                if (strcmp(file, fname))
                    open_file(file);
                cy = line ? line - 1 : 0;
                cx = 0;
                return;
            }
        } else if (k == K_ESC || k < 0)
            return;
    }
}
