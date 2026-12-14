// edit.cpp - one file on the screen: the cursor, the keys, and what is drawn.
//
// The screen: a line at the top with the file's name and where the cursor
// is, the text, and a line at the bottom for a message, a question, or the
// most used keys. LinCPC's terminal writes some 4000 characters a second and
// can neither insert nor delete a line, so a key draws as little as it can:
// the rest of a line when a character is typed, the lines from the cursor
// down when one is added or goes. When the cursor leaves the screen at the
// bottom the terminal itself moves everything up a line (a line feed on its
// last line does that) and three lines are drawn again; at the top there is
// no such thing, so the text jumps half a screen.
#include "code.h"

char fname[PATHLEN];
unsigned cy, top;
int cx, left;
char changed, redraw, statdirty;
char msg[80];
char scratch[768];
int H;

int want;                               // the column the cursor keeps to when it goes up and down
int fromcol;                            // R_LINE: the line is wrong from this column on
unsigned fromline;                      // R_BELOW: the screen is wrong from this line on
char shown;                             // what the top line says about `changed`
char cutting;                           // the last command cut or copied a line: the next one adds to it
char pattern[40];                       // what Find looked for

static char *utoa(unsigned v, char *p)  // the digits of v at p: where they end
{
    char d[6];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (i)
        *p++ = d[--i];
    *p = 0;
    return p;
}

void report(int err)
{
    if (err == E_TOOBIG)
        strcpy(msg, "A text has 64K at most, and 255 characters in a line");
    else
        pf_error(err, msg);
}

// ---- drawing ----
static void title()
{
    char t[PATHLEN + NAMELEN + 16];
    int wide = cols >= 60;
    t[0] = 0;
    if (wide)
        strcpy(t, " code  ");
    if (pfile[0] && wide) {
        strcat(t, pfile);
        strcat(t, ": ");
    }
    strcat(t, fname[0] ? fname : "(no name yet)");
    if (changed)
        strcat(t, " *");
    at(0, 0);
    inverse(1);
    outpad(t, cols - (wide ? 18 : 10));
    inverse(0);
    shown = changed;
}

// ---- characters of several bytes (UTF-8): cx is a byte of the line, the screen counts characters ----
static int cont(const char *p, int i)   // byte i continues a character
{
    return (p[i] & 0xC0) == 0x80;
}

static int col_of(const char *p, int len, int x)    // the column of byte x: the characters in front of it
{
    int c = 0;
    for (int i = 0; i < x && i < len; i++)
        if (!cont(p, i))
            c++;
    return c;
}

static int byte_of(const char *p, int len, int col) // the byte where column col is (or the end)
{
    int i = 0;
    while (i < len && col > 0) {
        i++;
        while (i < len && cont(p, i))
            i++;
        col--;
    }
    return i;
}

static int next_ch(const char *p, int len, int x)
{
    x++;
    while (x < len && cont(p, x))
        x++;
    return x;
}

static int prev_ch(const char *p, int x)
{
    x--;
    while (x > 0 && cont(p, x))
        x--;
    return x;
}

static int curcol()                     // the cursor's column on the line
{
    int len;
    char *p = text.line(cy, &len);
    return col_of(p, len, cx);
}

static void position()                  // where the cursor is, at the right of the top line
{
    char t[24], *p;
    int wide = cols >= 60;
    if (wide) {
        strcpy(t, "Ln ");
        p = utoa(cy + 1, t + 3);
        strcpy(p, " Col ");
        utoa(curcol() + 1, p + 5);
    } else {
        p = utoa(cy + 1, t);
        *p++ = ':';
        utoa(curcol() + 1, p);
    }
    at(0, cols - (wide ? 18 : 10));
    inverse(1);
    outpad(t, wide ? 18 : 10);
    inverse(0);
}

static void status()
{
    at(rows - 1, 0);
    if (msg[0]) {
        inverse(1);
        outc(' ');
        outpad(msg, strlen(msg) < cols - 3 ? strlen(msg) : cols - 3);
        outc(' ');
        inverse(0);
    } else if (cols >= 80)
        out(" ^S save  ^O files  ^B build  ^R run  ^F find  ^G line  ^X^C^V lines  ESC menu");
    else
        out(" ESC: the menu");
    eol();
    statdirty = 0;
}

static void draw_line(int row, unsigned n, int from)    // line n on that row, from its byte `from` on
{
    int len = 0, col = 0, w, e;
    char *p = 0;
    if (n < text.lines) {
        p = text.line(n, &len);
        col = col_of(p, len, from);
    }
    if (col < left) {
        col = left;
        if (p)
            from = byte_of(p, len, left);
    }
    at(row, col - left);
    w = cols - (col - left);            // the columns there are room for
    if (p) {
        e = from;
        while (e < len && w > 0) {
            e = next_ch(p, len, e);
            w--;
        }
        if (e > from)
            outn(p + from, e - from);
    }
    if (w > 0)
        eol();
}

// Everything the last command has made wrong is drawn, and the cursor goes
// to its place.
static void show()
{
    int len, r, dcx, step = cols >= 60 ? 20 : 10;
    char *p;
    if (cy >= text.lines)
        cy = text.lines - 1;
    p = text.line(cy, &len);
    if (cx > len)
        cx = len;
    while (cx > 0 && cx < len && cont(p, cx))  // (the first byte of a character)
        cx--;
    dcx = col_of(p, len, cx);
    if (cy < top) {                     // above the screen: half a screen up
        top = cy > H / 2 ? cy - H / 2 : 0;
        redraw = R_ALL;
    } else if (cy - top >= H) {
        if (cy - top == H && redraw <= R_LINE && dcx >= left && dcx < left + cols) {
            // a line below the screen: the terminal moves up, and three lines are drawn
            cursor(0);
            at(rows - 1, 0);
            outc('\n');
            top++;
            title();
            draw_line(H, cy, 0);
            statdirty = 1;
            redraw = R_NONE;
        } else {
            top = cy - top == H ? top + 1 : cy - H / 2;
            if (top + H > text.lines)   // (the end of the text stands at the bottom of the screen)
                top = text.lines > H ? text.lines - H : 0;
            redraw = R_ALL;
        }
    }
    while (dcx < left) {
        left -= step;
        redraw = R_ALL;
    }
    while (dcx >= left + cols) {
        left += step;
        redraw = R_ALL;
    }
    if (redraw >= R_BELOW)
        cursor(0);
    if (redraw == R_FULL || changed != shown)
        title();
    if (redraw == R_LINE)
        draw_line(1 + cy - top, cy, fromcol);
    else if (redraw >= R_BELOW) {
        r = 0;
        if (redraw == R_BELOW && fromline > top)
            r = fromline - top;
        for (; r < H; r++)
            draw_line(1 + r, top + r, 0);
    }
    position();
    if (redraw == R_FULL || statdirty || msg[0])
        status();
    at(1 + cy - top, dcx - left);
    cursor(1);
    redraw = R_NONE;
    fromcol = 0;
}

static void wrong(int how)              // a command says how much it has changed
{
    if (how > redraw)
        redraw = how;
}

// ---- files ----
void open_file(const char *path)
{
    char keep[PATHLEN];
    strcpy(keep, path);                 // (`path` may be fname itself)
    text.load(keep);
    strcpy(fname, keep);
    if (text.err) {
        report(text.err);
        text.err = 0;
        fname[0] = 0;                   // (so that the empty text is not saved over the file)
    } else if (text.broke)
        strcpy(msg, "Lines of more than 255 characters were broken");
    cy = top = 0;
    cx = left = want = 0;
    changed = 0;
    redraw = R_FULL;
}

int save_file()
{
    char *p;
    if (!fname[0]) {
        strcpy(msg, "Save as: ");
        if (!ask(fname, PATHLEN) || !fname[0]) {
            fname[0] = 0;
            return 0;
        }
        shown = !changed;               // (the top line has a name to show now)
    }
    if (text.save(fname) < 0) {
        report(text.err);
        text.err = 0;
        return 0;
    }
    changed = 0;
    stale = 1;
    strcpy(msg, "Saved: ");
    p = utoa(text.lines, msg + 7);
    strcpy(p, " lines");
    if (ends_with(fname, "proj"))       // (the project file itself: what it says counts from now on)
        read_project();
    return 1;
}

int leave_file()
{
    int a;
    if (!changed)
        return 1;
    strcpy(msg, "Save the changes? (Y/N, ESC: stay)");
    a = yes();
    if (a < 0)
        return 0;
    if (a == 0)
        return 1;
    return save_file();
}

// ---- typing ----
static int blank(const char *p, int n)  // nothing but blanks in front of column n
{
    while (n > 0)
        if (p[--n] != ' ')
            return 0;
    return 1;
}

static void type(int c)
{
    int len, n = 1;
    char ch[4];
    char *p = text.line(cy, &len);
    ch[0] = c;
    if (c >= 0x80) {                    // UTF-8: the bytes of the character come together
        if (c < 0xC0)
            return;
        while (n < 4 && c << n & 0x80) {
            if (read(0, ch + n, 1) <= 0)
                return;
            n++;
        }
    }
    if (len + n > LINEMAX) {
        report(E_TOOBIG);
        return;
    }
    if (c == '}' && cx >= 4 && cx == len && blank(p, cx)) {    // the brace that closes a block stands four columns back
        if (text.erase(cy, cx - 4, 4) < 0)
            return;
        cx -= 4;
    }
    if (text.insert(cy, cx, ch, n) < 0)
        return;
    fromcol = cx;
    cx += n;
    changed = 1;
    wrong(R_LINE);
}

static void tab()                       // blanks up to the next column that 4 divides
{
    int len, n = 4 - (cx & 3);
    text.line(cy, &len);
    if (len + n > LINEMAX) {
        report(E_TOOBIG);
        return;
    }
    if (text.insert(cy, cx, "    ", n) < 0)
        return;
    fromcol = cx;
    cx += n;
    changed = 1;
    wrong(R_LINE);
}

static void enter()                     // a new line, as far in as this one, and four columns more behind a {
{
    char buf[80];
    int len, ind = 0, n;
    char *p = text.line(cy, &len);
    while (ind < cx && p[ind] == ' ')
        ind++;
    n = ind;
    if (cx > 0 && p[cx - 1] == '{')
        n += 4;
    if (n > 76 || n + (len - cx) > LINEMAX)
        n = 0;
    buf[0] = '\n';
    memset(buf + 1, ' ', n);
    if (text.insert(cy, cx, buf, n + 1) < 0)
        return;
    fromline = cy;
    cy++;
    cx = n;
    changed = 1;
    wrong(R_BELOW);
}

static void join_with_next(unsigned n)  // line n + 1 comes up, if the two fit in one
{
    int len, len2;
    text.line(n + 1, &len2);
    text.line(n, &len);
    if (len + len2 > LINEMAX) {
        report(E_TOOBIG);
        return;
    }
    if (text.join(n) < 0)
        return;
    cy = n;
    cx = len;
    fromline = n;
    changed = 1;
    wrong(R_BELOW);
}

static void backspace()
{
    int len, n = 1;
    char *p = text.line(cy, &len);
    if (cx == 0) {
        if (cy > 0)
            join_with_next(cy - 1);
        return;
    }
    if (cx >= 4 && (cx & 3) == 0 && blank(p, cx))      // in front of the text: back a step of four
        n = 4;
    else
        n = cx - prev_ch(p, cx);
    if (text.erase(cy, cx - n, n) < 0)
        return;
    cx -= n;
    fromcol = cx;
    changed = 1;
    wrong(R_LINE);
}

static void del()
{
    int len;
    char *p = text.line(cy, &len);
    if (cx < len) {
        if (text.erase(cy, cx, next_ch(p, len, cx) - cx) < 0)
            return;
        fromcol = cx;
        changed = 1;
        wrong(R_LINE);
    } else if (cy + 1 < text.lines) {
        len = cx;
        join_with_next(cy);
        cx = len;
    }
}

// ---- whole lines: cut, copy, paste ----
// The lines are kept in a file of their own in /tmp, so there may be as many
// as one likes, and they are still there after a build.
static void take(int cut, int more)
{
    int len;
    char *p;
    int fd = open(tmpname('c'), O_WRONLY | O_CREAT | (more ? O_APPEND : O_TRUNC), 0600);
    if (fd < 0) {
        report(errno);
        return;
    }
    p = text.line(cy, &len);
    if (write(fd, p, len + 1) != len + 1)
        report(errno);
    close(fd);
    cutting = 1;
    if (cut) {
        if (text.drop(cy) < 0)
            return;
        cx = 0;
        fromline = cy;
        changed = 1;
        wrong(R_BELOW);
    } else if (cy + 1 < text.lines)
        cy++;                           // (the next copy takes the next line)
}

static void paste()                     // the lines come in above the cursor's line
{
    char buf[258];
    int fd, n, used, i;
    unsigned pos = 0, line = cy;
    fd = open(tmpname('c'), O_RDONLY, 0);
    if (fd < 0) {
        strcpy(msg, "Nothing was cut or copied yet");
        return;
    }
    for (;;) {
        pf_seek(fd, pos);
        n = read(fd, buf, 256);
        if (n <= 0)
            break;
        used = n;
        while (used > 0 && buf[used - 1] != '\n')
            used--;
        if (used == 0 || text.insert(line, 0, buf, used) < 0)
            break;
        for (i = 0; i < used; i++)
            if (buf[i] == '\n')
                line++;
        pos += used;
    }
    close(fd);
    if (line != cy) {
        fromline = cy;
        cy = line;
        cx = 0;
        changed = 1;
        wrong(R_BELOW);
    }
}

// ---- find, and go to a line ----
// The pattern at or behind a place, going round at the end of the text.
// (The search of a line must end with the line: for the time of the search
// a 0 stands where its end is.)
static int find_from(unsigned n, int col)
{
    unsigned k;
    int len, plen = strlen(pattern);
    char *p, *q, *end;
    for (k = 0; k <= text.lines; k++) {
        p = text.line(n, &len);
        if (len - col >= plen) {
            end = p + len - plen;
            q = p + col;
            p[len] = 0;
            while ((q = strchr(q, pattern[0])) != NULL && q <= end && memcmp(q, pattern, plen))
                q++;
            p[len] = '\n';
            if (q && q <= end) {
                cy = n;
                cx = q - p;
                return 1;
            }
        }
        col = 0;
        n++;
        if (n == text.lines)
            n = 0;
    }
    return 0;
}

static void find(int again)
{
    if (!again || !pattern[0]) {
        strcpy(msg, "Find: ");
        if (!ask(pattern, 40) || !pattern[0])
            return;
    }
    if (!find_from(cy, cx + 1))
        strcpy(msg, "Not found");
}

static void go_line()
{
    char num[8];
    unsigned n;
    num[0] = 0;
    strcpy(msg, "Line: ");
    if (!ask(num, 7) || !num[0])
        return;
    n = atoi(num);
    cy = n ? n - 1 : 0;
    cx = 0;
}

// ---- the keys ----
void edit()
{
    int k, len, more, vertical;
    char *p;
    for (;;) {
        show();
        k = key();
        if (msg[0]) {
            msg[0] = 0;
            statdirty = 1;
        }
        if (k == K_ESC) {
            k = menu();
            redraw = R_FULL;
        }
        more = cutting;
        cutting = 0;
        vertical = 0;
        p = text.line(cy, &len);
        if (k < 0)
            return;                     // the terminal is gone
        if (k == 17) {                  // CTRL+Q
            if (leave_file())
                return;
        } else if (k == K_UP || k == K_DOWN) {
            if (k == K_UP && cy > 0)
                cy--;
            if (k == K_DOWN && cy + 1 < text.lines)
                cy++;
            vertical = 1;
        } else if (k == K_LEFT) {
            if (cx > 0)
                cx = prev_ch(p, cx);
            else if (cy > 0) {
                cy--;
                cx = LINEMAX;
            }
        } else if (k == K_RIGHT) {
            if (cx < len)
                cx = next_ch(p, len, cx);
            else if (cy + 1 < text.lines) {
                cy++;
                cx = 0;
            }
        } else if (k == 1 || k == K_HOME)       // CTRL+A
            cx = 0;
        else if (k == 5 || k == K_END)          // CTRL+E
            cx = len;
        else if (k == 21 || k == K_PGUP) {      // CTRL+U: a screen up
            top = top > H - 1 ? top - (H - 1) : 0;
            cy = cy > H - 1 ? cy - (H - 1) : 0;
            vertical = 1;
            wrong(R_ALL);
        } else if (k == 4 || k == K_PGDN) {     // CTRL+D: a screen down
            if (top + H < text.lines) {
                top += H - 1;
                cy += H - 1;
                wrong(R_ALL);
            } else
                cy = text.lines - 1;
            vertical = 1;
        } else if (k == 20) {                   // CTRL+T: the top
            cy = 0;
            cx = 0;
        } else if (k == 26) {                   // CTRL+Z: the end
            cy = text.lines - 1;
            cx = LINEMAX;
        } else if (k == 13 || k == 10)
            enter();
        else if (k == 127 || k == 8)
            backspace();
        else if (k == K_DEL)
            del();
        else if (k == 9)
            tab();
        else if (k == 24)                       // CTRL+X
            take(1, more);
        else if (k == 3)                        // CTRL+C
            take(0, more);
        else if (k == 22)                       // CTRL+V
            paste();
        else if (k == 6)                        // CTRL+F
            find(0);
        else if (k == 14)                       // CTRL+N
            find(1);
        else if (k == 7)                        // CTRL+G
            go_line();
        else if (k == 19)                       // CTRL+S
            save_file();
        else if (k == C_SAVEAS) {
            char path[PATHLEN];
            strcpy(path, fname);
            strcpy(msg, "Save as: ");
            if (ask(path, PATHLEN) && path[0]) {
                strcpy(fname, path);
                shown = !changed;
                save_file();
            }
        } else if (k == 15) {                   // CTRL+O
            files();
            redraw = R_FULL;
        } else if (k == 16) {                   // CTRL+P: another project
            char path[PATHLEN];
            path[0] = 0;
            strcpy(msg, "Project (a directory or a project file): ");
            if (ask(path, PATHLEN) && path[0] && leave_file())
                open_project(path);
            redraw = R_FULL;
        } else if (k == C_NEW) {
            new_project();
            redraw = R_FULL;
        } else if (k == C_ARGS) {
            strcpy(msg, "Run the program with: ");
            ask(pargs, 40);
        } else if (k == C_SERVER)
            server();
        else if (k == 2)                        // CTRL+B
            build(0);
        else if (k == 18)                       // CTRL+R
            build(1);
        else if (k == C_DEBUG)
            build(3);
        else if (k == 12) {                     // CTRL+L
            messages();
            redraw = R_FULL;
        } else if (k == 11)                     // CTRL+K
            next_error(1);
        else if (k >= 32 && k < 256 && k != 127)
            type(k);
        p = text.line(cy, &len);
        if (vertical)                   // (the column it had, or the end of a shorter line)
            cx = byte_of(p, len, want);
        else
            want = col_of(p, len, cx);
        if (text.err) {
            report(text.err);
            text.err = 0;
        }
    }
}
