// code.h - what the parts of `code`, the editor for projects, share.
//
// The same source builds for LinCPC (tools/lcc.py: a program in several parts)
// and for Linux (g++ -funsigned-char), where it runs in a terminal and is easy
// to test. Everything that the two systems do differently is behind the pf_
// functions: pf_lincpc.cpp and pf_linux.cpp.
#ifndef CODE_H
#define CODE_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#ifdef __LINCPC__
#include <unistd.h>
// Every part of the program gets its own copy of these, so the texts they are
// called with stay in the banks of the code and not in private memory, which
// all processes share. (They use the text at once and keep no pointer to it.)
#pragma everypart out ends_with add_to prop
#else
#include <unistd.h>
#include <fcntl.h>
#include <errno.h>
#include <sys/stat.h>
#endif

enum {
    BLOCK = 1024,                       // a block of the text: so many bytes at most
    FILL = 768,                         // a block is this full when a file is read, to leave room to type
    MAXB = 160,                         // blocks of one text
    NCACHE = 3,                         // blocks in memory at a time
    NSLOT = 63,                         // blocks the work file holds (a file has 64K at most)
    LINEMAX = 255,                      // characters of a line
    PATHLEN = 48,                       // a path, with the 0 that ends it
    NAMELEN = 15,                       // a name, with its 0
    MAXNAMES = 48                       // names a list shows
};

#define TEXTMAX 0xFDE8                  // 65000: the bytes a text may have (a file holds 65535)
#define E_TOOBIG (-2)                   // in Text::err, and not a number of the system: the text would pass that

enum {                                  // keys that are not characters
    K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_DEL, K_HOME, K_END, K_PGUP, K_PGDN, K_ESC, K_NONE
};

// ---- the system (pf_*.cpp) ----
int pf_seek(int fd, unsigned position);
void pf_tty(int raw);                   // 1: keys as they are pressed, no echo; 2: the same, and reading does not wait; 0: lines again
int pf_next(char *c);                   // after pf_tty(2), in an ESC sequence: its next byte if it comes within half a second (1), or 0
void pf_size(int *columns, int *rows);  // of the terminal
int pf_pid();
int pf_home(char *path);                // the user's home directory: 0, or -1
int pf_opendir(const char *path);       // a directory to read: a handle, or -1
int pf_readdir(int d, char *name);      // the next name (1) or the end (0)
void pf_closedir(int d);
int pf_isdir(const char *path);         // 1 a directory, 0 something else, -1 not there
long pf_filesize(const char *path);     // or -1
int pf_mkdir(const char *path);
int pf_job(const char *job);            // hand over to the program that runs a job file; comes back only if that fails
void pf_error(int err, char *text);     // the system's words for an error number (40 bytes)

// ---- the text (text.cpp) ----
struct Blk {                            // a block: whole lines, one after the other
    unsigned pos;                       // where it is: a place in the base file, or a slot of the work file
    unsigned len;
    unsigned lines;
    char work;                          // 0: in the base file, 1: in the work file, 2: nowhere yet, only in memory
};

struct Slot {                           // a block in memory
    int blk;                            // which one (-1: none)
    char dirty;                         // changed since it was read or written
    char data[BLOCK + 2];               // its bytes, and a 0 behind them
};

class Text {
    Blk blk[MAXB];
    Slot slot[NCACHE];
    char order[NCACHE];                 // the slots, the one used last first
    int nblk;
    int basefd, workfd;
    char which;                         // which of the two names the base file has
    char slotused[NSLOT];
    int nslots, freeslots;
    int cb;                             // what the last look found: block cb begins with line cl,
    unsigned cl;                        //   and in it line mn begins at mo
    unsigned mn, mo;

    void fresh();
    void forget();
    int count(const char *p);
    void touch(int i);
    int newslot();
    int putback(Slot *s);
    Slot *grab(Slot *keep);
    Slot *get2(int b, Slot *keep);
    Slot *get(int b);
    void kill(int b);
    int split(int b);
    void compact();
    int flushall();
    int room();
    int build(int in);
    void find(unsigned n);
    Slot *place(unsigned n, int need, unsigned *off);
public:
    unsigned lines;                     // of the text; never 0
    unsigned bytes;
    int err;                            // an error number of the system that could not be reported on the spot, or 0
    char broke;                         // lines of the file were too long, and were broken when it was read

    void init();
    void done();                        // the work files go away
    int load(const char *path);         // 0; -1 and err when it cannot be read. A file that is not there: one empty line
    int save(const char *path);
    char *line(unsigned n, int *len);   // line n, counted from 0, without its end; good until the next call
    int insert(unsigned n, int col, const char *s, int count);  // into line n; `s` may hold line ends
    int erase(unsigned n, int col, int count);                  // characters of line n
    int join(unsigned n);               // line n + 1 comes up behind line n
    int drop(unsigned n);               // line n goes
};

extern Text text;
char *tmpname(int c);                   // a file of this editor in /tmp: /tmp/code<process>.<c>

// ---- the terminal (screen.cpp) ----
extern int cols, rows;
void oflush();
void outc(int c);
void out(const char *s);
void outn(const char *p, int n);
void outnum(unsigned v);
void spaces(int n);
void outpad(const char *s, int width);
void at(int row, int col);
void inverse(int yes);
void eol();
void cursor(int yes);
void clear();
int key();

// ---- one file on the screen (edit.cpp) ----
enum { R_NONE, R_LINE, R_BELOW, R_ALL, R_FULL };    // how much of the screen a command has made wrong
enum { C_SAVEAS = 512, C_NEW, C_ARGS, C_SERVER, C_DEBUG };  // commands of the menu that have no key

extern char fname[PATHLEN];             // the file that is edited ("": it has no name yet)
extern unsigned cy, top;                // the line of the cursor, and the first one on the screen
extern int cx, left;                    // its column, and the first one on the screen
extern char changed;                    // the text is not what the file holds
extern char redraw, statdirty;
extern char msg[80];                    // what the bottom line says until the next key
extern char scratch[768];               // for whoever needs it at the moment: a list of names, a file's first bytes
extern int H;                           // lines of text on the screen
void open_file(const char *path);
int save_file();                        // 1: saved
int leave_file();                       // the text may be given up: 1 (it was saved, or the user does not want it)
void report(int err);                   // an error number becomes the message
void edit();

// ---- questions, lists and the menu (ui.cpp) ----
int ask(char *buf, int max);            // msg is the question, buf the answer and what stands there first: 1, or 0 for ESC
int yes();                              // msg is the question: 1 yes, 0 no, -1 ESC
int files();                            // the files of a directory, to open one: 1 if the text is another now
int menu();                             // the commands: the key of the one that was chosen, or 0
void messages();                        // what the last build said

// ---- projects (proj.cpp) ----
extern char wd[PATHLEN];                // the directory the editor is in: a project's, when there is one
extern char pfile[NAMELEN + 1];         // the project file ("": no project)
extern char pkind;                      // 'c': C++ (.cproj), 's': C# (.csproj, .proj), 0: none
extern char pout[NAMELEN + 1];          // the program a build makes
extern char pmain[PATHLEN];             // C++: the file the compiler is given
extern int ppages;                      // C++: the program's private memory
extern char pwhere;                     // 'c': compiled here by cc, 'p': on the PC
extern char stale;                      // a file was saved since the program was built
extern char pargs[40];                  // what Run gives the program
int ends_with(const char *name, const char *ext);
void add_to(int fd, const char *s);
int prop(const char *name, char *value, int max);
int find_project();
void read_project();
int open_project(const char *path);
void new_project();
int target();

// ---- building (build.cpp) ----
void build(int run);                    // 0: build, 1: build if something changed, then run; 3: the same
                                        // under the debugger, cdb
void resume(const char *how, int status);
void next_error(int step);
int place_of(char *l, char *file, unsigned *line);
void server();
#endif
