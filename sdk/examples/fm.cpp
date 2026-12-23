// fm.cpp - a file manager with two panels, in the style of Midnight Commander
//
//      on the PC:   tools/lcc.py sdk/examples/fm.cpp -o FM --pages 24
//      on the CPC:  cc fm.cpp -m 24
//
// The keys: cursor up and down, left and right for a page, TAB for the other
// panel, ENTER to go into a directory or to run a program, and the digits of
// the bar at the bottom, which the f keys of the keypad type as well.
// "fm -a" draws the frames with + - | for a terminal without line characters
// (a telnet session).
//
// It is written in the C++ that cc, the compiler on the CPC, knows: classes
// with constructors, a class that extends another, virtual functions, new.
// No references, no two functions of one name; objects travel as pointers.
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { ROWS = 19, MAXFILES = 96, PATHLEN = 48, NAMELEN = 15 };
enum { K_UP = 256, K_DOWN, K_RIGHT, K_LEFT, K_ESC };     // (as ESC [ A B C D: Screen::key)
enum { RAW = 0, NDELAY = 16 };          // for ttymode: no line editing, no waiting
enum { TTYNO = 7 };                     // for ioctl: the terminal's number (lincpc.h's TIOCGTTY, which cc has not)

// ---- the terminal: where to write, how, and the keys ----
class Screen {
    char buf[128];                      // what is written goes out in pieces
    int n;
    int ascii;
public:
    Screen() { n = 0; ascii = 0; }
    void plain() { ascii = 1; }
    void flush() {
        if (n)
            write(1, buf, n);
        n = 0;
    }
    void room(int count) {              // make sure that `count` more characters fit
        if (n + count > 128)
            flush();
    }
    void put(int c) {
        if (n == 128)
            flush();
        buf[n++] = c;
    }
    void str(const char *s);
    void fill(int c, int count);        // `count` times the same character
    void num(unsigned v, int width);    // a number, to the right of `width` places
    void size(unsigned low, unsigned high, int width);
    void two(int v);                    // two digits
    void pad(const char *s, int width); // text, cut or filled with blanks to `width`
    void at(int row, int col) {         // the cursor goes there: ESC [ row ; column H
        str("\033[");
        two(row);
        put(';');
        two(col);
        put('H');
    }
    void inverse(int on) { str(on ? "\033[7m" : "\033[0m"); }
    void cursor(int on) { str(on ? "\033[?25h" : "\033[?25l"); }
    void clear() { str("\033[0m\033[2J"); }
    int edge(int ways);                 // the line character: 1 up + 2 right + 4 down + 8 left
    void line(int ways) { put(edge(ways)); }
    void raw(int on) { ttymode(0, on ? RAW : COOKED); }
    int key();
};

// A character at a time is slow on a Z80: whole pieces go to the buffer with
// the library's memcpy and memset. (Nothing here is longer than the buffer.)
void Screen::str(const char *s)
{
    int len = strlen(s);
    room(len);
    memcpy(buf + n, s, len);
    n = n + len;
}

void Screen::fill(int c, int count)
{
    if (count <= 0)
        return;
    room(count);
    memset(buf + n, c, count);
    n = n + count;
}

void Screen::two(int v)                 // (v < 100. No division: a Z80 has none, and this is used a lot)
{
    int tens = '0';
    while (v >= 10) {
        v = v - 10;
        tens++;
    }
    put(tens);
    put('0' + v);
}

void Screen::num(unsigned v, int width)
{
    char d[6];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    fill(' ', width - i);
    while (i)
        put(d[--i]);
}

// The size of a file is 32 bits in two halves, and an int has 16: what is
// 64K or more (on an SD card) is shown in K.
void Screen::size(unsigned low, unsigned high, int width)
{
    if (high) {
        num((high << 6) | (low >> 10), width - 1);
        put('K');
    } else
        num(low, width);
}

void Screen::pad(const char *s, int width)
{
    int len = strlen(s);
    if (len > width)
        len = width;
    room(width);
    memcpy(buf + n, s, len);
    memset(buf + n + len, ' ', width - len);
    n = n + width;
}

int Screen::edge(int ways)
{
    if (ascii)
        return ways == 5 ? '|' : ways == 10 ? '-' : '+';
    return 144 + ways;                  // the CPC's own line characters
}

// In an ESC sequence: its next byte, if it comes within half a second. On a console the bytes of a
// cursor key are there at once; in a Terminal window of the desktop, over telnet and over ssh they
// are typed into the terminal one at a time by another program, which sleeping here lets run: looked
// for at once they were not there, and the key was ESC alone, which leaves fm (plan item 194).
int next_byte(char *c)                  // (on a console, terminals 0 to 5, it is there or does not come)
{
    int tries = ioctl(0, TTYNO, 0) < 6 ? 1 : 25;
    for (int i = 0; i < tries; i++) {
        if (read(0, c, 1) > 0)
            return 1;
        if (tries > 1)
            msleep(20);
    }
    return 0;
}

int Screen::key()                       // the next key; cursor keys come as ESC [ letter
{
    char c;
    flush();
    if (read(0, &c, 1) <= 0)
        return '0';                     // nobody is typing any more: leave
    if (c != 27)
        return c;
    ttymode(0, NDELAY);                 // what follows comes at once or a moment later, or it was ESC itself
    if (!next_byte(&c) || c != '[' || !next_byte(&c))
        c = 0;
    ttymode(0, RAW);
    if (c >= 'A' && c <= 'D')           // (the keys are in the order of these letters)
        return K_UP + (c - 'A');
    return K_ESC;
}

Screen scr;

// ---- a rectangle with a border and a title: what a panel and the viewer are ----
class Frame {
protected:
    int col, top, width, height;
public:
    Frame(int c, int t, int w, int h) : col(c), top(t), width(w), height(h) {}
    virtual void title(char *out) = 0;  // what stands in the top border
    virtual void inside() = 0;          // and what is in it
    void head();
    void draw();
};

void Frame::head()                      // the top border with the title
{
    char name[PATHLEN + NAMELEN + 2];   // (the longest: the path of a file)
    int used;
    title(name);
    used = strlen(name);
    if (used > width - 6)
        used = width - 6;
    scr.at(top, col);
    scr.line(6);
    scr.line(10);
    scr.put(' ');
    scr.pad(name, used);
    scr.put(' ');
    scr.fill(scr.edge(10), width - 5 - used);
    scr.line(12);
}

void Frame::draw()                      // all of it
{
    int i;
    head();
    for (i = 1; i < height - 1; i++) {
        scr.at(top + i, col);
        scr.line(5);
        scr.at(top + i, col + width - 1);
        scr.line(5);
    }
    scr.at(top + height - 1, col);
    scr.line(3);
    scr.fill(scr.edge(10), width - 2);
    scr.line(9);
    inside();
}

// ---- one directory ----
struct Entry {
    char name[NAMELEN];
    char dir;                           // 1: a directory
    unsigned size, sizehi;              // (the high half: 0 for all but large files on an SD card)
};

class Panel : public Frame {
    Entry *list;                        // in order: directories first, then by name
    int count, cur, first;              // how many, the one under the bar, the first one shown
public:
    char path[PATHLEN];
    int active;
    int error;                          // why the directory could not be read (an errno), or 0
    Panel(int c);
    void title(char *out) { strcpy(out, path); }
    void inside();
    void row(int i);
    void bar() { row(cur - first); }    // the row under the bar, as it looks now
    void add(const char *name, int dir, unsigned size, unsigned sizehi);
    void scan();
    void move(int by);
    void find(const char *name);
    void full(char *out, const char *name);
    int enter();
    Entry *sel() { return count ? &list[cur] : 0; }
};

Panel::Panel(int c) : Frame(c, 1, 40, ROWS + 2)
{
    list = new Entry[MAXFILES];
    count = 0;
    cur = 0;
    first = 0;
    active = 0;
}

void Panel::full(char *out, const char *name)   // the whole path of a name in this directory
{
    strcpy(out, path);
    if (out[1])
        strcat(out, "/");
    strcat(out, name);
}

void Panel::add(const char *name, int dir, unsigned size, unsigned sizehi)
{
    Entry *e = list + count;            // (by a pointer: an index is a multiplication each time)
    Entry *p;
    while (e > list) {
        p = e - 1;
        if (!(dir != p->dir ? dir : strcmp(name, p->name) < 0))
            break;
        *e = *p;                        // make room where it belongs
        e = p;
    }
    strcpy(e->name, name);
    e->dir = dir;
    e->size = size;
    e->sizehi = sizehi;
    count++;
}

void Panel::scan()                      // read the directory again
{
    char name[NAMELEN + 1];
    char file[PATHLEN + NAMELEN + 2];
    struct stat st;
    int fd;
    count = 0;
    error = 0;
    if (path[1])
        add("..", 1, 0, 0);
    fd = opendir(path);
    if (fd < 0)
        error = errno;
    else {
        while (count < MAXFILES && readdir(fd, name) > 0) {
            if (name[0] == '.' && (name[1] == 0 || (name[1] == '.' && name[2] == 0)))
                continue;
            full(file, name);
            if (stat(file, &st) < 0) {
                st.st_mode = 0;
                st.st_size = 0;
                st.st_sizehi = 0;
            }
            add(name, (st.st_mode & S_IFMT) == S_IFDIR, st.st_size, st.st_sizehi);
        }
        close(fd);
    }
    if (cur >= count)
        cur = count ? count - 1 : 0;
    if (first > cur)
        first = cur;
}

void Panel::row(int i)                  // row i of the list as it is now
{
    Entry *e;
    int k = first + i;
    scr.at(top + 1 + i, col + 1);
    if (k >= count) {
        scr.fill(' ', 38);
        return;
    }
    e = &list[k];
    k = k == cur && active;             // under the bar of the active panel
    if (k)
        scr.inverse(1);
    scr.put(e->dir ? '/' : ' ');
    scr.pad(e->name, 27);
    if (e->dir)
        scr.str("     <DIR>");
    else
        scr.size(e->size, e->sizehi, 10);
    if (k)
        scr.inverse(0);
}

void Panel::inside()
{
    int i;
    for (i = 0; i < ROWS; i++)
        row(i);
}

void Panel::move(int by)                // the bar goes `by` entries on
{
    int old = cur;
    cur = cur + by;
    if (cur >= count)
        cur = count - 1;
    if (cur < 0)
        cur = 0;
    if (cur < first || cur >= first + ROWS) {   // out of sight: another page
        first = cur - (by > 0 ? ROWS - 1 : 0);
        if (first < 0)
            first = 0;
        inside();
    } else {
        row(old - first);
        bar();
    }
}

void Panel::find(const char *name)      // put the bar on that name
{
    int i;
    for (i = 0; i < count; i++)
        if (strcmp(list[i].name, name) == 0) {
            cur = i;
            first = i >= ROWS ? i - ROWS / 2 : 0;
        }
}

int Panel::enter()                      // into the directory under the bar: 1 if it is one
{
    char from[NAMELEN];
    char *p, *last;
    Entry *e = sel();
    if (!e || !e->dir)
        return 0;
    from[0] = 0;
    if (strcmp(e->name, "..") == 0) {   // up: cut the last name off, and put the bar on it
        last = path;
        for (p = path; *p; p++)
            if (*p == '/')
                last = p;
        strcpy(from, last + 1);
        last[last == path ? 1 : 0] = 0;
    } else if (strlen(path) + strlen(e->name) + 2 > PATHLEN)
        return 1;                       // (too deep for a path)
    else
        full(path, e->name);
    cur = 0;
    first = 0;
    scan();
    if (from[0])
        find(from);
    return 1;
}

// ---- a file, page by page ----
class Viewer : public Frame {
    char *name;
    char block[128];                    // the file comes in pieces
    int fd, have, pos, more;
    int next();
public:
    Viewer(char *file) : Frame(1, 1, 80, 23) { name = file; }
    void title(char *out) { strcpy(out, name); }
    void inside();
    int show();
};

int Viewer::next()                      // the next character of the file, -1 at its end
{
    if (pos == have) {
        have = read(fd, block, 128);
        pos = 0;
        if (have <= 0) {
            have = 0;
            more = 0;
            return -1;
        }
    }
    return block[pos++] & 255;
}

void Viewer::inside()                   // the next page of the file
{
    int r, x, c;
    for (r = 0; r < height - 2; r++) {
        scr.at(top + 1 + r, col + 1);
        for (x = 0; more; ) {
            c = next();
            if (c < 0 || c == 10)
                break;
            if (c == 9)
                c = ' ';
            if (c < ' ' || c > 126)
                continue;
            if (x == width - 2) {       // the row is full: this one starts the next row
                pos--;
                break;
            }
            scr.put(c);
            x++;
        }
        scr.str("\033[K");              // blank to the end of the row, then the border again
        scr.at(top + 1 + r, col + width - 1);
        scr.line(5);
    }
}

int Viewer::show()                      // -1 with errno: the file does not open
{
    int k;
    fd = open(name, O_RDONLY, 0);
    if (fd < 0)
        return -1;
    more = 1;
    have = 0;
    pos = 0;
    scr.clear();
    draw();
    for (;;) {
        scr.at(24, 1);
        scr.inverse(1);
        scr.str(more ? " SPACE: the next page   0: back " : " the end   0: back ");
        scr.inverse(0);
        scr.str("\033[K");
        k = scr.key();
        if (k == '0' || k == 'q' || k == 'Q' || k == K_ESC || k == K_LEFT)
            break;
        if (more)
            inside();
    }
    close(fd);
    return 0;
}

// ---- the program ----
class App {
    Panel *left, *right, *act;
public:
    App();
    Panel *other() { return act == left ? right : left; }
    int same() { return strcmp(act->path, other()->path) == 0; }       // both panels show one directory
    void all();
    void info();
    void say(const char *text, const char *what);
    void failed(const char *what);
    int ask(const char *question, char *answer, int size);
    int sure(const char *doing, const char *name);
    void outside(const char *prog, const char *args);
    void enter();
    void view();
    void edit();
    int copyfile(const char *from, const char *to);
    void copy(int moving);
    void makedir();
    void remove();
    void run();
};

App::App()
{
    left = new Panel(1);
    right = new Panel(41);
    getcwd(left->path, PATHLEN);
    strcpy(right->path, "/");
    left->active = 1;
    act = left;
    left->scan();
    right->scan();
}

void App::all()                         // the whole screen
{
    char *keys = "2Reread 3View 4Edit 5Copy 6Move 7Mkdir 8Delete 0Quit ";
    char *p;
    scr.clear();
    scr.cursor(0);
    left->draw();
    right->draw();
    scr.at(24, 1);
    for (p = keys; *p; p++) {           // digits as they are, the words in inverse
        if (*p >= '0' && *p <= '9') {
            scr.put(' ');
            scr.put(*p);
            scr.inverse(1);
        } else if (*p == ' ')
            scr.inverse(0);
        else
            scr.put(*p);
    }
    info();
}

void App::info()                        // the line about the entry under the bar
{
    char file[PATHLEN + NAMELEN + 2];
    char *bits = "rwxrwxrwx";
    struct stat st;
    int i;
    Entry *e = act->sel();
    scr.at(22, 1);
    if (!e) {
        scr.fill(' ', 79);
        return;
    }
    act->full(file, e->name);
    if (stat(file, &st) < 0) {
        scr.pad(e->name, 79);
        return;
    }
    scr.put(' ');
    scr.pad(e->name, 16);
    scr.put(e->dir ? 'd' : '-');
    for (i = 0; i < 9; i++)
        scr.put(st.st_mode & (256 >> i) ? bits[i] : '-');
    scr.str("  uid ");
    scr.num(st.st_uid, 0);
    scr.str("  ");
    scr.size(st.st_size, st.st_sizehi, 0);
    if (!st.st_sizehi)
        scr.str(" bytes");
    if (st.st_date) {                   // (a floppy keeps no dates)
        scr.str("  ");
        scr.two(st.st_date & 31);
        scr.put('/');
        scr.two((st.st_date >> 5) & 15);
        scr.put('/');
        scr.num((st.st_date >> 9) + 1980, 0);
        scr.put(' ');
        scr.two(st.st_time >> 11);
        scr.put(':');
        scr.two((st.st_time >> 5) & 63);
    }
    scr.str("\033[K");
}

void App::say(const char *text, const char *what)      // a message in the line below
{
    scr.at(23, 1);
    scr.put(' ');
    scr.str(text);
    scr.str(what);
    scr.str("\033[K");
}

void App::failed(const char *what)      // ... and why the system refused
{
    char why[40];
    say(what, ": ");
    scr.str(strerror_r(errno, why, 40));
}

int App::ask(const char *question, char *answer, int size)      // a line typed at the bottom: its length
{
    char line[128];                     // all of it: what stayed behind would be taken for keys
    int n;
    say(question, " ");
    scr.cursor(1);
    scr.flush();
    scr.raw(0);                         // the system's own line editing
    n = read(0, line, 128);
    scr.raw(1);
    scr.cursor(0);
    if (n < 0)
        n = 0;
    if (n && line[n - 1] == 10)
        n--;
    line[n] = 0;
    say("", "");
    if (n >= size) {
        line[30] = 0;
        say("too long a name: ", line);
        return 0;
    }
    strcpy(answer, line);
    return n;
}

int App::sure(const char *doing, const char *name)
{
    int k;
    say(doing, name);
    scr.str("? (y/n)");
    k = scr.key();
    say("", "");
    return k == 'y' || k == 'Y';
}

void App::outside(const char *prog, const char *args)   // another program has the screen
{
    int status;
    scr.clear();
    scr.at(1, 1);
    scr.cursor(1);
    scr.flush();
    scr.raw(0);
    if (spawn(prog, args) < 0)
        printf("fm: cannot start %s\n", prog);
    else
        wait(&status);
    scr.raw(1);
}

void App::enter()                       // ENTER: into a directory, or run the program
{
    char file[PATHLEN + NAMELEN + 2];
    struct stat st;
    Entry *e = act->sel();
    if (!e)
        return;
    if (act->enter()) {
        act->head();
        act->inside();
        if (act->error) {               // (somebody else's directory)
            errno = act->error;
            failed(act->path);
        }
        return;
    }
    act->full(file, e->name);
    if (stat(file, &st) < 0 || !(st.st_mode & 73))
        return;                         // (no x among its permissions)
    outside(file, "");
    scr.str("\r\n-- a key to go back --");
    scr.key();
    left->scan();
    right->scan();
    all();
}

void App::view()
{
    char file[PATHLEN + NAMELEN + 2];
    Entry *e = act->sel();
    if (!e || e->dir)
        return;
    act->full(file, e->name);
    Viewer v(file);
    if (v.show() < 0) {
        failed(e->name);
        return;
    }
    all();
}

void App::edit()
{
    char file[PATHLEN + NAMELEN + 2];
    Entry *e = act->sel();
    if (!e || e->dir)
        return;
    act->full(file, e->name);
    outside("/bin/edit", file);
    act->scan();
    other()->scan();
    all();
}

int App::copyfile(const char *from, const char *to)     // 0, or -1 with errno
{
    char block[256];
    struct stat st;
    int in, out, n;
    if (stat(from, &st) < 0)
        return -1;
    in = open(from, O_RDONLY, 0);
    if (in < 0)
        return -1;
    out = open(to, O_WRONLY | O_CREAT | O_TRUNC, st.st_mode & 511);
    if (out < 0) {
        close(in);
        return -1;
    }
    while ((n = read(in, block, 256)) > 0)
        if (write(out, block, n) != n) {
            n = -1;
            break;
        }
    close(in);
    close(out);
    return n;
}

void App::copy(int moving)              // to the directory of the other panel
{
    char from[PATHLEN + NAMELEN + 2];
    char to[PATHLEN + NAMELEN + 2];
    struct stat st;
    const char *what = moving ? "move " : "copy ";
    Entry *e = act->sel();
    if (!e || strcmp(e->name, "..") == 0)
        return;
    if (e->dir && !moving) {
        say("a directory is not copied: ", e->name);
        return;
    }
    if (same()) {
        say("both panels show the same directory", "");
        return;
    }
    act->full(from, e->name);
    other()->full(to, e->name);
    if (stat(to, &st) == 0)             // one of that name is there already
        what = moving ? "move over the one that is there: " : "copy over the one that is there: ";
    if (!sure(what, e->name))
        return;
    say(moving ? "moving " : "copying ", e->name);
    scr.flush();
    if (moving && rename(from, to) == 0)
        ;                               // (the same file system: only the name moved)
    else if (e->dir || copyfile(from, to) < 0 || (moving && unlink(from) < 0)) {
        failed(e->name);
        return;
    }
    say("", "");
    act->scan();
    other()->scan();
    other()->find(e->name);
    act->draw();
    other()->draw();
    info();
}

void App::makedir()
{
    char name[NAMELEN];
    char file[PATHLEN + NAMELEN + 2];
    if (!ask("new directory:", name, NAMELEN))
        return;
    act->full(file, name);
    if (mkdir(file, 493) < 0) {         // 493: rwxr-xr-x
        failed(name);
        return;
    }
    act->scan();
    act->find(name);
    act->draw();
    info();
}

void App::remove()
{
    char file[PATHLEN + NAMELEN + 2];
    Entry *e = act->sel();
    if (!e || strcmp(e->name, "..") == 0 || !sure("delete ", e->name))
        return;
    act->full(file, e->name);
    if ((e->dir ? rmdir(file) : unlink(file)) < 0) {
        failed(e->name);
        return;
    }
    act->scan();
    if (same()) {
        other()->scan();
        other()->draw();
    }
    act->draw();
    info();
}

void App::run()
{
    int k;
    scr.raw(1);
    all();
    for (;;) {
        k = scr.key();
        say("", "");
        switch (k) {
        case K_UP: act->move(-1); break;
        case K_DOWN: act->move(1); break;
        case K_LEFT: act->move(-ROWS); break;
        case K_RIGHT: act->move(ROWS); break;
        case 9:                         // TAB: the other panel
            act->active = 0;
            act->bar();
            act = other();
            act->active = 1;
            act->bar();
            break;
        case 13:
        case 10: enter(); break;
        case '2':
            left->scan();
            right->scan();
            all();
            break;
        case '3': view(); break;
        case '4': edit(); break;
        case '5': copy(0); break;
        case '6': copy(1); break;
        case '7': makedir(); break;
        case '8': remove(); break;
        case '0':
        case 'q':
        case 'Q':
            scr.clear();
            scr.at(1, 1);
            scr.cursor(1);
            scr.flush();
            scr.raw(0);
            return;
        }
        info();
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && strcmp(argv[1], "-a") == 0)
        scr.plain();
    if (!isatty(0) || !isatty(1)) {
        puts("fm: this needs a terminal");
        return 1;
    }
    signal(SIGINT, 1);                  // CTRL+C is for the program that fm started, not for fm
    App app;
    app.run();
    return 0;
}
