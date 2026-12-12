// neofetch.cpp - the machine at a glance: a picture of it, and beside the
// picture what the system is
//
//      on the PC:   tools/lcc.py sdk/examples/neofetch.cpp -o NEOFETCH --pages 6
//      on the CPC:  cc neofetch.cpp -m 6
//
// The picture is made of the CPC's own line and block characters (128-159).
// Where those would not arrive - a file, a pipe, a login over the network -
// the same picture is written with + - | # instead; and in a terminal too
// narrow for both, a window, the facts come alone.
//
// Like fm.cpp it keeps to the C++ that cc, the compiler on the CPC, knows:
// classes with constructors and destructors, objects that travel as pointers.
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#ifndef SI_MEM                          // (the small headers of cc do not have the kernel's numbers)
#define SI_MEM 0
#define SI_TERM 2
#define SI_UNAME 3
#define SI_HW 6
#define TIOCGTTY 7
#endif

enum { ART_W = 28, ART_ROWS = 13, GAP = 3, WIDE = 76, FACTS = 17 };
enum { NVT = 6, T_W = 1, T_DESK = 28 };         // of a terminal, as sysinfo describes it

// what stands for the characters 128-159 where they do not arrive
const char *g_plain = " ##\"##%##%##_### |-+||++-+-+++++";

// ---- where it is written: in pieces, and with or without the CPC's characters ----
class Screen {
    char buf[128];
    int n;
    int plain;
public:
    int col;                            // characters on the line so far
    Screen() { n = 0; plain = 0; col = 0; }
    void ascii() { plain = 1; }
    void flush() {
        if (n)
            write(1, buf, n);
        n = 0;
    }
    void put(int c);
    void fill(int c, int count);
    void str(const char *s);
    void num(unsigned v);
    void unit(unsigned v, const char *word);    // "3 mins", "1 hour"
    void newline() { put(10); col = 0; }
};

void Screen::put(int c)
{
    if (c > 127 && plain)
        c = g_plain[c - 128];
    if (n == 128)
        flush();
    buf[n++] = c;
    col++;
}

void Screen::fill(int c, int count)
{
    while (count > 0) {
        put(c);
        count--;
    }
}

void Screen::str(const char *s)
{
    while (*s)
        put(*s++);
}

void Screen::num(unsigned v)
{
    char d[6];
    int i = 0;
    do {
        d[i++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (i)
        put(d[--i]);
}

void Screen::unit(unsigned v, const char *word)
{
    num(v);
    put(' ');
    str(word);
    if (v != 1)
        put('s');
}

// ---- a text file, a line at a time ----
class Lines {
    char buf[64];
    int fd, n, at;
public:
    Lines(const char *path) { fd = open(path, O_RDONLY, 0); n = 0; at = 0; }
    ~Lines() { if (fd >= 0) close(fd); }
    int next(char *line, int size);     // 1 and the line without its end, 0 when there is none left
};

int Lines::next(char *line, int size)
{
    int len = 0;
    int c;
    if (fd < 0)
        return 0;
    for (;;) {
        if (at == n) {
            n = read(fd, buf, 64);
            at = 0;
            if (n <= 0) {
                n = 0;
                break;
            }
        }
        c = buf[at++];
        if (c == 10) {
            line[len] = 0;
            return 1;
        }
        if (c != 13 && len < size - 1)
            line[len++] = c;
    }
    line[len] = 0;
    return len > 0;
}

// ---- what the system says about itself ----
class Machine {
public:
    char info[64];                      // an answer of the kernel
    int tty;                            // the terminal the output goes to, -1: none
    int width;                          // its columns
    int desk;                           // 1-4: a window on that desktop; 128 and more: a network login
    Machine();
    void ask(int what, int which) {
        memset(info, 0, 64);
        sysinfo(what, which, info);
    }
    unsigned word(int at) { return info[at] | (info[at + 1] << 8); }
    const char *text(int nth);          // the nth text of an answer made of texts
    void user(char *name);              // who is asking, by name
    void host(char *name);
    int count(const char *dir);         // the names in a directory
};

Machine::Machine()
{
    width = 80;
    desk = 0;
    tty = ioctl(1, TIOCGTTY, 0);
    if (tty >= 0) {
        ask(SI_TERM, tty);
        width = info[T_W];
        desk = info[T_DESK];
    }
}

const char *Machine::text(int nth)
{
    const char *p = info;
    while (nth > 0) {
        p = p + strlen(p) + 1;
        nth--;
    }
    return p;
}

// The line of /etc/passwd whose third field is the number of the user:
// name:x:1000:... If there is none, the number itself.
void Machine::user(char *name)
{
    char line[96];
    char *p;
    unsigned uid = getuid();
    unsigned v;
    int i = 0;
    Lines passwd("/etc/passwd");
    while (passwd.next(line, 96)) {
        p = strchr(line, ':');
        if (!p)
            continue;
        *p = 0;                         // the name ends here
        p = strchr(p + 1, ':');
        if (!p)
            continue;
        p++;
        v = 0;
        while (*p >= '0' && *p <= '9')
            v = v * 10 + (*p++ - '0');
        if (v == uid && *p == ':') {
            strcpy(name, line);
            return;
        }
    }
    do {                                // (16 characters hold a name and any number)
        line[i++] = '0' + uid % 10;
        uid = uid / 10;
    } while (uid);
    while (i)
        *name++ = line[--i];
    *name = 0;
}

void Machine::host(char *name)
{
    char line[32];
    char *p;
    Lines file("/etc/hostname");
    strcpy(name, "lincpc");
    if (!file.next(line, 32) || !line[0])
        return;
    p = strchr(line, ' ');
    if (p)
        *p = 0;
    line[16] = 0;
    strcpy(name, line);
}

int Machine::count(const char *dir)
{
    char name[16];
    int n = 0;
    int d = opendir(dir);
    if (d < 0)
        return 0;
    while (readdir(d, name) > 0)
        if (name[0] != '.')
            n++;
    close(d);
    return n;
}

// ---- the picture and the facts, side by side ----
class Neofetch {
    Screen *scr;
    Machine *m;
    int title;                          // characters of "user@host"
public:
    Neofetch(Screen *s, Machine *mm) { scr = s; m = mm; title = 0; }
    const char *picture(int row);
    void art(int row);
    void packages(const char *dir, int n);
    int fact(int nth);                  // writes the nth fact; 0: there is nothing to tell here
    void run();
};

// A CPC 6128, its monitor above it. A byte below 32 says how many of the
// next character follow. 225-236 octal are the lines (144 + up 1, right 2,
// down 4, left 8), 203, 214 and 217 the upper half, the lower half and the
// whole of a cell.
const char *Neofetch::picture(int row)
{
    switch (row) {
    case 0: return "\002 \226\026\232\234";
    case 1: return "\002 \225 \226\022\232\234 \225";
    case 2: return "\002 \225 \225\022 \225 \225";
    case 3: return "\002 \225 \225 LinCPC 0.9\007 \225 \225";
    case 4: return "\002 \225 \225 Ready\014 \225 \225";
    case 5: return "\002 \225 \225 \217\020 \225 \225";
    case 6: return "\002 \225 \223\022\232\231 \225";
    case 7: return "\002 \223\011\232\236\002\232\236\011\232\231";
    case 8: return " \226\012\232\233\002\232\233\012\232\234";
    case 9: return " \225 \214 \214 \214 \214 \214 \214 \214 \214 \226\004\232\234 \225";
    case 10: return " \225 \214 \214 \214 \214 \214 \214 \214 \214 \225 \203\203 \225 \225";
    case 11: return " \225 \214 \011\214 \214 \214 \223\004\232\231 \225";
    }
    return " \223\030\232\231";
}

void Neofetch::art(int row)
{
    const char *p;
    int c, k;
    if (m->width < WIDE)
        return;                         // no room for it: the facts alone
    if (row < ART_ROWS) {
        p = picture(row);
        for (;;) {
            c = *p++;
            if (!c)
                break;
            k = 1;
            if (c < 32) {
                k = c;
                c = *p++;
            }
            scr->fill(c, k);
        }
    }
    scr->fill(' ', ART_W + GAP - scr->col);
}

void Neofetch::packages(const char *dir, int n)
{
    scr->num(n);
    scr->str(" (");
    scr->str(dir);
    scr->put(')');
}

int Neofetch::fact(int nth)
{
    char name[20];
    unsigned minutes, total;
    int seconds, n, i;
    switch (nth) {
    case 0:                             // user@host
        m->user(name);
        title = strlen(name) + 1;
        scr->str(name);
        scr->put('@');
        m->host(name);
        title = title + strlen(name);
        scr->str(name);
        return 1;
    case 1:
        scr->fill('-', title);
        return 1;
    case 2:
        m->ask(SI_UNAME, 0);
        scr->str("OS: ");
        scr->str(m->text(0));
        scr->put(' ');
        scr->str(m->text(1));
        scr->put(' ');
        scr->str(m->text(3));
        return 1;
    case 3:
        m->ask(SI_MEM, 0);
        scr->str("Host: Amstrad CPC 6128, ");
        scr->num(m->word(0));
        scr->put('K');
        return 1;
    case 4:
        m->ask(SI_UNAME, 0);
        scr->str("Kernel: ");
        scr->str(m->text(1));
        scr->put(' ');
        scr->str(m->text(2));
        return 1;
    case 5:
        minutes = uptime(&seconds);
        scr->str("Uptime: ");
        if (minutes >= 60) {
            scr->unit(minutes / 60, "hour");
            scr->str(", ");
        }
        if (minutes)
            scr->unit(minutes % 60, "min");
        else
            scr->unit(seconds, "sec");
        return 1;
    case 6:                             // the programs there are
        scr->str("Packages: ");
        packages("/bin", m->count("/bin"));
        scr->str(", ");
        packages("/sbin", m->count("/sbin"));
        n = m->count("/usr/bin");
        if (n) {
            scr->str(", ");
            packages("/usr/bin", n);
        }
        return 1;
    case 7:
        scr->str("Shell: sh");
        return 1;
    case 8:
        scr->str("Resolution: 640x200, 80x25");
        return 1;
    case 9:
        if (m->tty < 0)
            return 0;                   // the output goes to no terminal
        scr->str("Terminal: ");
        if (m->tty < NVT) {
            scr->str("tty");
            scr->num(m->tty + 1);
        } else {
            scr->str("pts/");
            scr->num(m->tty - NVT);
            if (m->desk > 0 && m->desk < 128) {
                scr->str(", desktop ");
                scr->num(m->desk);
            }
        }
        return 1;
    case 10:
        scr->str("CPU: Zilog Z80A @ 4MHz");
        return 1;
    case 11:
        scr->str("GPU: Gate Array, CRTC 6845, Mode 2");
        return 1;
    case 12:                            // of the memory for files, as free has it
        m->ask(SI_MEM, 0);
        total = m->word(2);
        scr->str("Memory: ");
        scr->num((total - m->word(4)) >> 2);
        scr->str("K / ");
        scr->num(total >> 2);
        scr->put('K');
        return 1;
    case 13:
        m->ask(SI_HW, 0);
        if (!m->info[0] && !m->info[1])
            return 0;
        scr->str("Boards: ");
        if (m->info[0])
            scr->str("M4 Board");
        if (m->info[0] && m->info[1])
            scr->str(", ");
        if (m->info[1])
            scr->str("SYMBiFACE II");
        return 1;
    case 14:
        memset(m->info, 0, 64);
        netinfo(m->info);
        if ((m->info[0] & 3) != 3)
            return 0;                   // no board, or the network is down
        scr->str("Local IP: ");
        for (i = 1; i <= 4; i++) {
            scr->num(m->info[i]);
            if (i < 4)
                scr->put('.');
        }
        return 1;
    case 15:
        return 1;                       // an empty line
    }
    scr->fill(137, 3);                  // Mode 2 has two inks: half of each, and all ink
    scr->fill(143, 3);
    return 1;
}

// Row after row: the picture's row, then the next fact that has something to
// tell; until both are through.
void Neofetch::run()
{
    int row = 0;
    int next = 0;
    if (m->tty < 0 || m->desk > 127)
        scr->ascii();
    while (row < ART_ROWS || next < FACTS) {
        art(row);
        while (next < FACTS && !fact(next++))
            ;
        scr->newline();
        row++;
    }
    scr->flush();
}

int main()
{
    Screen scr;
    Machine m;
    Neofetch nf(&scr, &m);
    nf.run();
    return 0;
}
