// sb.cpp - SuperBASIC for LinCPC (plan item 155): the language of SuperBasic CPC, a BASIC for
// games with labels instead of line numbers, run here by an interpreter.
//
//      sb FILE.SB              runs the program (on a console, in a terminal or a window of one)
//      sb -c FILE.SB           reads it and says whether it is in order, without running it
//
//      on the PC:   tools/lcc.py sdk/sb/sb.cpp -o SB --pages 96
//                   g++ -DPC -fpermissive -w -o sb sdk/sb/sb.cpp      (the same, for the tests)
//
// The compiler (sbc.cpp, plan item 240) and what its programs run on (sbrun.cpp) are made of this file too: SBC is
// defined for the one, which reads and does not run, and RUN for the other, which has no source to read.
//
// The program is read a line at a time and kept as tokens (a byte a keyword, a number as its two
// bytes, a name as the number of its symbol), with the places a block's words lead to written
// behind them once it is all there (link). The interpreter then walks the tokens.
//
// Numbers are 16-bit integers, bytes, and fixed point (name!): a 16-bit count of sixteenths.
// Strings (name$) have a length byte and a capacity, 40 unless dim says otherwise.
//
// The tokens and everything the program has (variables, arrays, bytes, pictures) share one pool,
// POOL bytes: the tokens first, the data behind them (a program of LinCPC has 96 pages of memory,
// and the interpreter's own tables take ten thousand bytes of them). So a short program has
// nearly all of it for its data. An address in the language (@label, peek, poke) is a place in
// the pool, behind the tokens.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <setjmp.h>
#ifdef PC
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#define w16 short
int W16(long x) { return (int)(short)x; }  // (an int is 16 bits on the CPC: the same here)
long jiffies() { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec * 50L + t.tv_nsec / 20000000L; }
int msleep(int ms) { usleep(ms * 1000); return 0; }
int lseekl(int fd, long at) { return lseek(fd, at, SEEK_SET) < 0 ? -1 : 0; }
int memrun(const char *s, int n, int lo, int hi)        // (the SDK's: how many bytes from s are lo to hi)
{
    int i = 0;
    while (i < n && (s[i] & 255) >= lo && (s[i] & 255) <= hi)
        i++;
    return i;
}
#ifdef SBC                              // (the compiler on the PC makes what it makes on the CPC)
enum { POOL = 12840, NSYM = 160, NLAB = 100, NAMES = 1500 };
#else
enum { POOL = 60000, NSYM = 400, NLAB = 300, NAMES = 6000 };
#endif
#else
#include <unistd.h>
#include <fcntl.h>
#include <lincpc.h>
// The program is in parts, and a call from one into another goes through the kernel (0.2 ms):
// what makes tokens of the lines is in the first; the expressions and run() must be together in
// the second (with the expression's routines in one part and run() in the other, a loop of 16000
// turns took minutes: `make test-sb` looks at SB.map); what ties the blocks together, reads the
// file and draws is behind them in the source, and so in the parts after. The small routines all
// of them use are in each part.
#ifndef RUN
#pragma first tokenise declare konst sym_new sym_find label_get name_add
#pragma first load_file stmt_end cnum data_here
#pragma first cstr emit is_alpha lower hexval
#endif
#pragma everypart tnext tmp rdw peekw pokew need num inum inum_of str getw putw at_end is_digit fail alloc
#define W16
#define w16 int
#ifdef RUN
enum { POOL = 12840, NSYM = 160, NLAB = 100, NAMES = 2 };
#else
enum { POOL = 12840, NSYM = 160, NLAB = 100, NAMES = 1500 };  // (13300 before the desktop's words, item 186)
#endif
#endif

// ---------------------------------------------------------------- tokens
enum { T_EOL = 0, T_INT, T_FIX, T_STR, T_VAR, T_LABEL, T_LABDEF, T_LE, T_GE, T_NE, T_SHL, T_SHR };
enum { K_FIRST = 128,
    K_LET = 128, K_GOTO, K_GOSUB, K_RETURN, K_END, K_ON, K_IF, K_THEN, K_ELSE, K_ELSEIF, K_ENDIF,
    K_WHILE, K_WEND, K_REPEAT, K_UNTIL, K_FOR, K_TO, K_STEP, K_NEXT, K_EXIT, K_DATA, K_READ,
    K_RESTORE, K_REM, K_INCLUDE, K_PRINT, K_LOCATE, K_CLS, K_PEN, K_PAPER, K_MODE, K_INK, K_BORDER,
    K_PLOT, K_LINE, K_FILL, K_BLIT, K_BLITX, K_BLITM, K_SPRITE, K_SPRITEOFF, K_SPRITES, K_TILESET,
    K_TILE, K_DRAWMAP, K_SCROLL, K_FLIP, K_PRESHIFT, K_SOUND, K_ENV, K_SFX, K_MUSIC, K_FRAME,
    K_PAUSE, K_EVERY, K_AFTER, K_POKE, K_DPOKE, K_CALL, K_INLINE, K_BYTES, K_WORDS, K_INCBIN,
    K_BANK, K_LOAD, K_SAVE, K_RANDOMIZE, K_CONST, K_BYTE, K_DIM, K_LOCAL, K_PROC, K_ENDPROC,
    K_PIXELS, K_PIXELSM,
    K_SETTEXT, K_ADDITEM, K_CLEARLIST, K_GRIDPUT, K_CLOSEWIN, K_MENU,   // (the desktop: sbdesk.h. Its words
                                        // start with w, but window and event: label, list, grid, menu are names
                                        // that programs have for their own things)
    F_LEN, F_ASC, F_CHR, F_STR, F_HEX, F_VAL, F_LEFT, F_RIGHT, F_MID, F_ABS, F_SGN, F_MIN, F_MAX,
    F_INT, F_RND, F_SIN, F_COS, F_TIME, F_INKEY, F_PEEK, F_DPEEK, F_KEY, F_JOY, F_COLLIDE, F_MAPGET,
    F_POINT,
    F_WINDOW, F_LABEL, F_BUTTON, F_FIELD, F_LIST, F_GRID, F_EVENT, F_EVWIN, F_EVCTL, F_EVKEY, F_EVCOL, F_EVTEXT,
    O_MOD, O_AND, O_OR, O_XOR, O_NOT, K_LAST };
#ifndef RUN
const char *g_kw[K_LAST - K_FIRST] = {
    "let", "goto", "gosub", "return", "end", "on", "if", "then", "else", "elseif", "endif",
    "while", "wend", "repeat", "until", "for", "to", "step", "next", "exit", "data", "read",
    "restore", "rem", "include", "print", "locate", "cls", "pen", "paper", "mode", "ink", "border",
    "plot", "line", "fill", "blit", "blitx", "blitm", "sprite", "spriteoff", "sprites", "tileset",
    "tile", "drawmap", "scroll", "flip", "preshift", "sound", "env", "sfx", "music", "frame",
    "pause", "every", "after", "poke", "dpoke", "call", "inline", "bytes", "words", "incbin",
    "bank", "load", "save", "randomize", "const", "byte", "dim", "local", "proc", "endproc",
    "pixels", "pixelsm",
    "wtext", "wadd", "wclear", "wput", "wclose", "wmenu",
    "len", "asc", "chr$", "str$", "hex$", "val", "left$", "right$", "mid$", "abs", "sgn", "min", "max",
    "int", "rnd", "sin", "cos", "time", "inkey$", "peek", "dpeek", "key", "joy", "collide", "mapget",
    "point",
    "window", "wlabel", "wbutton", "wfield", "wlist", "wgrid", "event", "evwin", "evctl", "evkey", "evcol", "evtext$",
    "mod", "and", "or", "xor", "not" };

const char *g_evn[7] = { "click", "close", "key", "enter", "select", "menu", "grid" };
#endif

// ---------------------------------------------------------------- errors
enum { E_SYNTAX = 1, E_CHAR, E_LONG, E_NAME, E_LABEL, E_LABEL2, E_TYPE, E_BIG, E_CONST, E_TWICE,
       E_NOARR, E_SUBS, E_ARGS, E_NOBLOCK, E_OPEN, E_EXIT, E_NEST, E_ASSIGN, E_DIV0C, E_STEP0,
       E_NOFILE, E_LARGE, E_NAMES, E_STRX, E_NOTYET, E_ROW, E_EXPR, E_PROC, E_READ,
       R_SUBS = 50, R_DIV0, R_DATA, R_STACK, R_STOP, R_FILE, R_ADDR, R_NODESK, R_NOROOM };
const char *g_cmsg[30] = { "", "Syntax error", "Bad character", "Line too long", "Name too long",
    "Unknown label", "Label defined twice", "Type mismatch", "Number too large", "Not a constant",
    "Defined twice", "Not an array", "Wrong number of subscripts", "Wrong number of arguments",
    "No block to end here", "Block not closed", "Exit outside a loop", "Too many nested blocks",
    "Cannot assign", "Division by zero", "Step is zero", "File not found", "Program too large",
    "Too many names", "String expression too complex", "Not in this version yet", "Bad picture row",
    "Expression too complex", "Procedure in the wrong place", "Cannot read the file" };
const char *g_rmsg[9] = { "Subscript out of range", "Division by zero", "Out of data", "Stack full",
    "Stopped", "Cannot read or write the file", "Address outside the program's memory",
    "No desktop here (startx)", "The desktop has no room for it" };

jmp_buf g_jmp;
int g_err, g_errline, g_depth;
int g_line;                             // the line being read or run (0 first)

void fail(int e)
{
    g_depth = 0;
    g_err = e;
    g_errline = g_line;
    longjmp(g_jmp, 1);
}

// ---------------------------------------------------------------- the program and its names
char g_prog[POOL];                      // the lines as tokens, each ended by T_EOL; the data behind them
unsigned g_ptop;
int g_nline;
unsigned g_incat[8], g_incn[8];         // lines that came from an included file: the first, how many
int g_ninc;

enum { TY_INT, TY_BYTE, TY_FIX, TY_STR };
enum { S_VAR, S_ARR, S_CONST, S_PROC };
char g_names[NAMES];                    // the names, each with its 0
unsigned g_ntop;
unsigned g_sname[NSYM];
char g_skind[NSYM], g_stype[NSYM], g_sscope[NSYM], g_scap[NSYM];
unsigned g_saddr[NSYM];                 // a variable's place in g_prog; a constant's value; a procedure's line
unsigned g_sd1[NSYM], g_sd2[NSYM];      // an array's sizes (0: no second); a procedure's first parameter, and how many
int g_nsym;

unsigned g_lname[NLAB];
char g_lscope[NLAB];
char g_ldef[NLAB];                      // it is defined
unsigned g_lpos[NLAB];                  // where it is in g_prog (link)
unsigned g_laddr[NLAB];                 // the data after it, 0: none
int g_nlab;
char g_lwait[NLAB];                     // labels that wait for the data after them
int g_nwait;

unsigned g_mtop, g_dbase;                // the data's end, and its start (behind the tokens)

int g_proc, g_nproc, g_psym;            // the procedure being read (0: none), how many there are, its symbol

unsigned alloc(unsigned n)
{
    unsigned at = g_mtop;
    if (n > POOL - g_mtop)
        fail(E_LARGE);
    g_mtop += n;
    return at;
}

unsigned name_add(const char *s)
{
    unsigned at = g_ntop, n = strlen(s) + 1;
    if (g_ntop + n > NAMES)
        fail(E_NAMES);
    memcpy(g_names + at, s, n);
    g_ntop += n;
    return at;
}

// A name is looked for among those that share a sum of its first two letters and its last, not among all
// (plan item 196: with every symbol compared, the keys' constants first, a game of 209 lines took
// 13 s to be made tokens of, a sixteenth of a second a line). Each symbol and each label names
// the next of its sum (g_syx, g_lbx); the first of each sum is in g_syh, g_lbh. On the CPC these are
// bytes in g_fv, which is filled only when the program is about to run (main), after the last
// name was looked for: the stack is what the data leaves, and they cost none.
unsigned g_fv[NSYM];                    // where a plain whole variable is in memory (0: the symbol is none)
#ifdef PC
unsigned short g_syh[32], g_syx[NSYM], g_lbh[16], g_lbx[NLAB];     // (more names than a byte counts)
enum { NONE = 0xFFFF };
#else
#define g_syh ((char *)g_fv)
#define g_syx ((char *)g_fv + 32)
#define g_lbh ((char *)g_fv + 32 + NSYM)
#define g_lbx ((char *)g_fv + 48 + NSYM)
enum { NONE = 255 };                    // (32 + NSYM + 16 + NLAB bytes of g_fv's 2 * NSYM: tests/sb.py counts)
#endif

int sym_find(const char *s, int scope)
{
    int i = g_syh[(s[0] + s[1] + s[strlen(s) - 1]) & 31];
    while (i != NONE) {
        if (g_sscope[i] == scope && !strcmp(g_names + g_sname[i], s))
            return i;
        i = g_syx[i];
    }
    return -1;
}

int sym_new(const char *s, int scope)
{
    if (g_nsym >= NSYM)
        fail(E_NAMES);
    int i = g_nsym++, n = strlen(s);
    g_sname[i] = name_add(s);
    g_skind[i] = S_VAR;
    g_stype[i] = s[n - 1] == '$' ? TY_STR : s[n - 1] == '!' ? TY_FIX : TY_INT;
    g_sscope[i] = scope;
    g_scap[i] = 40;
    g_saddr[i] = 0;
    g_sd1[i] = g_sd2[i] = 0;
    n = (s[0] + s[1] + s[n - 1]) & 31;  // (the first of its sum from now on)
    g_syx[i] = g_syh[n];
    g_syh[n] = i;
    return i;
}

int label_get(const char *s, int scope)
{
    int h = (s[0] + s[1] + s[strlen(s) - 1]) & 15, i = g_lbh[h];
    while (i != NONE) {
        if (g_lscope[i] == scope && !strcmp(g_names + g_lname[i], s))
            return i;
        i = g_lbx[i];
    }
    if (g_nlab >= NLAB)
        fail(E_NAMES);
    g_lname[g_nlab] = name_add(s);
    g_lscope[g_nlab] = scope;
    g_ldef[g_nlab] = 0;
    g_laddr[g_nlab] = 0;
    g_lbx[g_nlab] = g_lbh[h];
    g_lbh[h] = g_nlab;
    return g_nlab++;
}

void konst(const char *s, int v)
{
    int i = sym_new(s, 0);
    g_skind[i] = S_CONST;
    g_saddr[i] = v;
}

// ---------------------------------------------------------------- reading a line into tokens
char g_tmp[4][256];                     // strings on their way, when the program runs. While it is
#define g_tok ((char *)g_tmp)           // read: the tokens of the line being read (600 bytes), the
#define g_kh ((char *)g_tmp + 600)      // language's words by a sum of their letters (the first of
#define g_kx ((char *)g_tmp + 632)      // each of 32 sums, and for each word the next: kw_index),
#define g_rb ((char *)g_tmp + 768)      // and what was read of the file. (The stack is what the data
                                        // leaves of 96 pages: every byte here is one of its.)
int g_tn;

void emit(int c)
{
    if (g_tn >= 590)
        fail(E_LONG);
    g_tok[g_tn++] = c;
}

int is_alpha(int c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
int is_digit(int c) { return c >= '0' && c <= '9'; }
int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }
int hexval(int c)
{
    c = lower(c);
    return is_digit(c) ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

#ifndef RUN
// one line of source -> g_tok. What kind of name a word is depends on where it stands: after goto,
// gosub and restore and behind @ it is a label; in a proc's brackets and after local a name of
// the procedure's own.
void tokenise(const char *s)
{
    char name[40];
    int labels = 0, at = 0, mine = 0, procname = 0;
    g_tn = 0;
    while (*s == ' ' || *s == '\t')
        s++;
    if (*s == ':') {                    // :name, :.name
        int n = 0, scope = 0;
        s++;
        if (*s == '.') {
            scope = g_proc + 1;         // (1: the lines outside every procedure)
            s++;
        }
        while (is_alpha(*s) || is_digit(*s) || *s == '_') {
            if (n >= 31)
                fail(E_NAME);
            name[n++] = lower(*s++);
        }
        name[n] = 0;
        if (!n)
            fail(E_SYNTAX);
        int l = label_get(name, scope);
        if (g_ldef[l])
            fail(E_LABEL2);
        g_ldef[l] = 1;
        g_lpos[l] = g_ptop;             // (the line's start)
        emit(T_LABDEF);
        emit(l);
    }
    for (;;) {
        int c = *s & 255;
        if (!c || c == '\'')
            break;
        if (c == ' ' || c == '\t') {
            s++;
            continue;
        }
        // (No call for a letter, a digit or a token's byte since plan item 196: is_alpha, is_digit,
        // lower and emit for each were half the time a line took. A turn of this loop writes 8
        // bytes at most, a string apart: the room is looked at here, once.)
        if (g_tn >= 580)
            fail(E_LONG);
        if (c == '"') {
            const char *e = s + 1;
            while (*e && *e != '"')
                e++;
            int n = e - s - 1;
            if (g_tn + n >= 588)
                fail(E_LONG);
            g_tok[g_tn] = T_STR;
            g_tok[g_tn + 1] = n;
            memcpy(g_tok + g_tn + 2, s + 1, n);
            g_tn += n + 2;
            s = *e ? e + 1 : e;
            continue;
        }
        if (c < 32 || c > 126)
            fail(E_CHAR);
        if ((c >= '0' && c <= '9') || (c == '.' && is_digit(s[1]))) {
            long v;
            unsigned u = 0, d;          // (16 bits and additions: a long multiplied for every digit
            while (*s >= '0' && *s <= '9') {    //  was a tenth of a second in a game's lines)
                d = *s++ - '0';
                if (u > 6553 || (u == 6553 && d > 5))
                    fail(E_BIG);
                u += u;                 // ten times u, and d
                d += u;
                u += u;
                u += u;
                u += d;
            }
            v = u;
            if (*s == '.' && is_digit(s[1])) {      // fixed point: the nearest sixteenth, half up
                long f = 0, d = 1;
                s++;
                while (is_digit(*s)) {
                    if (d < 100000L) {
                        f = f * 10 + (*s - '0');
                        d *= 10;
                    }
                    s++;
                }
                long x = v * 16 + (f * 32 + d) / (2 * d);
                if (x > 32767L)
                    fail(E_BIG);
                emit(T_FIX);
                emit((int)x & 255);
                emit((int)(x >> 8) & 255);
            } else {
                emit(T_INT);
                emit((int)v & 255);
                emit((int)(v >> 8) & 255);
            }
            continue;
        }
        if (c == '&') {                 // &FF, &HFF, &X1010
            long v = 0;
            int base = 16, any = 0;
            s++;
            if (lower(*s) == 'x') {
                base = 2;
                s++;
            } else if (lower(*s) == 'h' && hexval(s[1]) >= 0)
                s++;
            for (;;) {
                int d = hexval(*s);
                if (d < 0 || d >= base)
                    break;
                v = v * base + d;
                if (v > 65535L)
                    fail(E_BIG);
                any = 1;
                s++;
            }
            if (!any)
                fail(E_SYNTAX);
            emit(T_INT);
            emit((int)v & 255);
            emit((int)(v >> 8) & 255);
            continue;
        }
        if (((c | 32) >= 'a' && (c | 32) <= 'z') || (c == '.' && (labels || at) && is_alpha(s[1]))) {
            int n = 0, local = 0;
            if (c == '.') {
                local = 1;
                s++;
            }
            for (;;) {                  // the name: its small letters at once (the library's memrun),
                int k = memrun(s, 32, 'a', 'z');        // a capital, a digit or _ by itself
                if (n + k > 31)
                    fail(E_NAME);
                memcpy(name + n, s, k);
                n += k;
                s += k;
                c = *s;
                if (c >= 'A' && c <= 'Z')
                    c += 32;
                else if ((c < '0' || c > '9') && c != '_')
                    break;
                if (n >= 31)
                    fail(E_NAME);
                name[n++] = c;
                s++;
            }
            if (*s == '$' || *s == '!')
                name[n++] = *s++;
            else if (*s == '%')
                s++;
            name[n] = 0;
            // a word of the language? Compared with those that share a sum of its first two
            // letters and its last, and of those with the ones whose second letter is its
            // (with all 124, 20 ms a name)
            int k = g_kh[(name[0] + name[1] + name[n - 1]) & 31];
            while (k != 255 && (g_kw[k][1] != name[1] || strcmp(name, g_kw[k])))
                k = g_kx[k];
            if (k == 255)
                k = K_LAST - K_FIRST;
            if (k == K_LAST - K_FIRST && !local && name[0] == 'e' && name[1] == 'v' && name[2] == '_') {
                // the desktop's events by name (sbdesk.h): numbers, and none of the program's symbols
                for (k = 0; k < 7 && strcmp(name + 3, g_evn[k]); k++)
                    ;
                if (k < 7) {
                    emit(T_INT);
                    emit(k + (k > 2) + 1);      // click 1, close 2, key 3, enter 5, select 6, menu 7, grid 8
                    emit(0);
                    continue;
                }
                k = K_LAST - K_FIRST;
            }
            if (k < K_LAST - K_FIRST && !local) {
                k += K_FIRST;
                if (k == K_REM)
                    break;
                g_tok[g_tn++] = k;
                if ((k > K_RESTORE && k < K_LOCAL) || k > K_ENDPROC)    // (print, the drawing words,
                    continue;                                           //  the functions: nothing more)
                // (the places a block's words lead to, written by link())
                if (k == K_IF || k == K_ELSE || k == K_WHILE || k == K_WEND || k == K_UNTIL
                    || k == K_NEXT || k == K_EXIT || k == K_PROC)
                    for (int i = 0; i < 3; i++)
                        emit(0);
                if (k == K_ELSEIF) {    // (where the block ends, then an if of its own)
                    for (int i = 0; i < 3; i++)
                        emit(0);
                    emit(K_IF);
                    for (int i = 0; i < 3; i++)
                        emit(0);
                }
                if (k == K_FOR)
                    for (int i = 0; i < 5; i++)
                        emit(0);
                if (k == K_GOTO || k == K_GOSUB || k == K_RESTORE)
                    labels = 1;
                if (k == K_ELSE || k == K_THEN)
                    labels = 0;
                if (k == K_LOCAL)
                    mine = 1;
                if (k == K_PROC) {
                    if (g_proc)
                        fail(E_PROC);
                    procname = 1;
                }
                if (k == K_ENDPROC)
                    g_proc = 0;
                continue;
            }
            const char *p = s;
            while (*p == ' ')
                p++;
            if (labels || (at && *p != '(')) {
                emit(T_LABEL);
                emit(label_get(name, local ? g_proc + 1 : 0));
                at = 0;
                continue;
            }
            at = 0;
            int i;
            if (procname) {             // proc name(parameters)
                i = sym_find(name, 0);
                if (i < 0)
                    i = sym_new(name, 0);
                else if (g_skind[i] != S_VAR || g_saddr[i])
                    fail(E_TWICE);
                g_skind[i] = S_PROC;
                g_saddr[i] = g_nline;
                g_sd1[i] = g_nsym;
                g_sd2[i] = 0;
                g_psym = i;
                if (g_nproc >= 120)
                    fail(E_NAMES);
                g_proc = ++g_nproc + 1; // (scopes: 0 global, 1 the labels outside, 2... procedures)
                procname = 0;
                mine = 2;
                emit(T_VAR);
                emit(i);
                continue;
            }
            i = g_proc ? sym_find(name, g_proc) : -1;
            if (i < 0 && mine) {
                i = sym_new(name, g_proc);
                if (mine == 2)          // a parameter: they follow the procedure's symbol
                    g_sd2[g_psym]++;
            }
            if (i < 0)
                i = sym_find(name, 0);
            if (i < 0)
                i = sym_new(name, 0);
            g_tok[g_tn] = T_VAR;
            g_tok[g_tn + 1] = i;
            g_tn += 2;
            continue;
        }
        s++;
        if (c == ':') {
            labels = 0;
            if (mine == 1)
                mine = 0;
        }
        if (c == ')' && mine == 2)
            mine = 0;
        if (c == '@')
            at = 1;
        if (c == '<' && *s == '=') {
            s++;
            c = T_LE;
        } else if (c == '>' && *s == '=') {
            s++;
            c = T_GE;
        } else if (c == '<' && *s == '>') {
            s++;
            c = T_NE;
        } else if (c == '<' && *s == '<') {
            s++;
            c = T_SHL;
        } else if (c == '>' && *s == '>') {
            s++;
            c = T_SHR;
        }
        g_tok[g_tn++] = c;
    }
    emit(T_EOL);
}
#endif

// the token after the one at p
char *tnext(char *p)                    // (in the order of how often: a word of the language went
{                                       //  through fifteen comparisons to be found a byte long)
    int c = *p & 255;
    if (c > K_EXIT)                     // most of the language's words; proc has a place behind it
        return c == K_PROC ? p + 4 : p + 1;
    if (c <= T_LABDEF) {                // a number, a string, a name, a label
        if (c == T_STR)
            return p + 2 + (p[1] & 255);
        return c >= T_VAR ? p + 2 : c ? p + 3 : p + 1;
    }
    if (c < K_IF)                       // a sign; let, goto, gosub, return, end, on
        return p + 1;
    if (c == K_FOR)
        return p + 6;
    if (c == K_IF || c == K_ELSE || c == K_WHILE || c == K_WEND || c == K_UNTIL || c == K_NEXT
        || c == K_EXIT || c == K_ELSEIF)
        return p + 4;
    return p + 1;
}

// ---------------------------------------------------------------- values
int vt, vi;                             // the value of the expression just worked out: its type,
char *vs;                               // a number (fixed: sixteenths), or a string and
int vn;                                 // its length
char *ip;                               // where the interpreter is in the tokens
int g_constonly;                        // a declaration is being read: no variables
int g_ti;

char *tmp()
{
    g_ti = (g_ti + 1) & 3;
    return g_tmp[g_ti];
}

int rdw(const char *q)                  // the word at q
{
#ifdef PC
    return (int)(short)((q[0] & 255) | (q[1] & 255) << 8);
#else
    return *(const int *)q;             // (a shift by 8 is a loop of eight steps in lcc's code)
#endif
}

int peekw(unsigned a) { return rdw(g_prog + a); }

void pokew(unsigned a, int v)
{
#ifdef PC
    g_prog[a] = v;
    g_prog[a + 1] = v >> 8;
#else
    *(int *)(g_prog + a) = v;
#endif
}

void expr();
void bin(int min);
extern int g_depth;
void need(int c)
{
    if ((*ip & 255) != c)
        fail(E_SYNTAX);
    ip++;
}

void num()                              // an expression that must be a number
{
    expr();
    if (vt == TY_STR)
        fail(E_TYPE);
}

int inum()                              // ... as an integer (a fixed one: its floor)
{
    num();
    return vt == TY_FIX ? vi >> 4 : vi;
}

int inum_of()                           // what bin() left, as inum() gives it
{
    if (vt == TY_STR)
        fail(E_TYPE);
    return vt == TY_FIX ? vi >> 4 : vi;
}

void str()
{
    expr();
    if (vt != TY_STR)
        fail(E_TYPE);
}

int numtext(int v, int fixed, char *out);
unsigned g_at;
int g_runs;
int place();
void fetch(int i);
void store(int i);
void args2(int *a, int *ta);
// (primary() is the first of the routines that run a program and the largest: the part before
// them has no room left for it, so they all go to one part together. numtext, place, fetch and
// store are behind it for that.)
long g_t0;
int inkey();
int now();
int sine(int a);
int rnd16();
void frames(int n);
void data_item();
void rare(int c);
void gosub(unsigned pos);
void jump(unsigned pos);
int gfunc(int c, int a, int b);
int dfunc(int c);                       // (the desktop's words: sbdesk.h, at the end)
int dtext(char *t);
void dstmt(int c);
void dclose();

void primary()
{
    int c = *ip & 255, a, ta, n;
    char *t;
    if (c == T_INT || c == T_FIX) {
        vt = c == T_INT ? TY_INT : TY_FIX;
        vi = rdw(ip + 1);
        ip += 3;
        return;
    }
    if (c == T_STR) {
        vt = TY_STR;
        vn = ip[1] & 255;
        vs = ip + 2;
        ip += 2 + vn;
        return;
    }
    if (c == '(') {
        ip++;
        expr();
        need(')');
        return;
    }
    if (c == T_VAR) {
        int i = ip[1] & 255;
        if (g_skind[i] == S_CONST) {
            ip += 2;
            vt = g_stype[i];
            vi = W16(g_saddr[i]);
            return;
        }
        if (g_constonly)
            fail(E_CONST);
        i = place();
        fetch(i);
        return;
    }
    if (c == '@') {                     // the address of a label's data, or of an array's element
        ip++;
        if (*ip == T_LABEL) {
            vi = g_laddr[ip[1] & 255];
            ip += 2;
        } else if (*ip == T_VAR) {
            place();
            vi = g_at;
        } else
            fail(E_SYNTAX);
        vt = TY_INT;
        return;
    }
    if (g_constonly && c >= K_FIRST)
        fail(E_CONST);
    if (c < K_FIRST)                    // (the line's end, a sign: nothing that has a value)
        fail(E_SYNTAX);
    ip++;
    switch (c) {
    case F_LEN:
        need('(');
        str();
        need(')');
        vi = vn;
        break;
    case F_ASC:
        need('(');
        str();
        need(')');
        vi = vn ? vs[0] & 255 : 0;
        break;
    case F_VAL:
        need('(');
        str();
        need(')');
        {
            int neg = 0, k = 0;
            long v = 0;
            while (k < vn && vs[k] == ' ')
                k++;
            if (k < vn && vs[k] == '-') {
                neg = 1;
                k++;
            }
            while (k < vn && is_digit(vs[k]))
                v = (v * 10 + (vs[k++] - '0')) & 0xFFFFL;
            vi = W16(neg ? -v : v);
        }
        break;
    case F_CHR:
        need('(');
        n = inum();
        need(')');
        vs = tmp();
        vs[0] = n;
        vn = 1;
        vt = TY_STR;
        return;
    case F_STR:
        need('(');
        num();
        need(')');
        t = tmp();
        vn = numtext(vi, vt == TY_FIX, t);
        vs = t;
        vt = TY_STR;
        return;
    case F_HEX:
        need('(');
        a = inum();
        n = 1;
        if (*ip == ',') {
            ip++;
            n = inum();
        }
        need(')');
        {
            char b[4];
            int k = 0;
            unsigned u = a & 0xFFFF;
            do {
                b[k++] = "0123456789ABCDEF"[u & 15];
                u >>= 4;
            } while (u);
            t = tmp();
            vn = 0;
            while (n > k && vn < 16) {
                t[vn++] = '0';
                n--;
            }
            while (k)
                t[vn++] = b[--k];
            vs = t;
            vt = TY_STR;
        }
        return;
    case F_LEFT:
    case F_RIGHT:
    case F_MID:
        need('(');
        str();
        {
            char *s0 = vs;
            int l = vn, p = 1, cnt = 255;
            need(',');
            if (c == F_MID) {
                p = inum();
                if (*ip == ',') {
                    ip++;
                    cnt = inum();
                }
            } else
                cnt = inum();
            need(')');
            if (p < 1)
                p = 1;
            if (cnt < 0)
                cnt = 0;
            if (c == F_RIGHT)
                p = cnt >= l ? 1 : l - cnt + 1;
            if (p > l)
                cnt = 0;
            else if (cnt > l - p + 1)
                cnt = l - p + 1;
            t = tmp();
            memmove(t, s0 + p - 1, cnt);
            vs = t;
            vn = cnt;
            vt = TY_STR;
        }
        return;
    case F_ABS:
        need('(');
        num();
        need(')');
        if (vi < 0)
            vi = W16(-vi);
        return;
    case F_SGN:
        need('(');
        num();
        need(')');
        vi = vi > 0 ? 1 : vi < 0 ? -1 : 0;
        break;
    case F_INT:
        need('(');
        vi = inum();
        need(')');
        break;
    case F_MIN:
    case F_MAX:
        args2(&a, &ta);
        if (ta != vt) {                 // fixed if either is
            if (ta == TY_FIX)
                vi = W16(vi << 4);
            else
                a = W16(a << 4);
            vt = TY_FIX;
        }
        if (c == F_MIN ? a < vi : a > vi)
            vi = a;
        return;
    case F_RND:
        need('(');
        n = inum();
        need(')');
        vi = (int)(((long)(rnd16() & 0xFFFFL) * (n & 0xFFFFL)) >> 16);
        break;
    case F_SIN:
    case F_COS:
        need('(');
        a = inum();
        if (c == F_COS)
            a += 64;
        if (*ip == ',') {               // sin(a, r): r times the sine, cut towards zero
            ip++;
            num();
            need(')');
            long p = (long)vi * sine(a);
            vi = (int)(p < 0 ? -((-p) >> 8) : p >> 8);
            return;
        }
        need(')');
        vi = sine(a) >> 4;
        vt = TY_FIX;
        return;
    case F_TIME:
        vi = now();
        break;
    case F_INKEY:
        t = tmp();
        n = inkey();
        t[0] = n;
        vs = t;
        vn = n > 0;
        vt = TY_STR;
        return;
    case F_PEEK:
    case F_DPEEK:
        need('(');
        a = inum();
        need(')');
        if ((unsigned)a < g_dbase || (unsigned)a >= POOL - 1)
            fail(R_SUBS);
        vi = c == F_PEEK ? g_prog[a] & 255 : peekw(a);
        break;
    case F_KEY:
    case F_JOY:
        need('(');
        a = inum();
        need(')');
        vi = gfunc(c, a, 0);
        break;
    case F_COLLIDE:
    case F_MAPGET:
    case F_POINT:
        need('(');
        a = inum();
        need(',');
        n = inum();
        need(')');
        vi = gfunc(c, a, n);
        break;
    case F_EVTEXT:
        t = tmp();
        vn = dtext(t);
        vs = t;
        vt = TY_STR;
        return;
    default:
        if (c < F_WINDOW || c > F_EVCOL)
            fail(E_SYNTAX);
        vi = dfunc(c);                  // (it reads what is in its brackets itself)
    }
    vt = TY_INT;
}

int numtext(int v, int fixed, char *out)    // as print writes it; the length
{
    char b[8];
    int n = 0, k = 0;
    unsigned u, f = 0;
    if (v < 0) {
        out[n++] = '-';
        u = (unsigned)(-(long)v) & 0xFFFF;
    } else
        u = v;
    if (fixed) {
        f = (u & 15) * 625;
        u >>= 4;
    }
    do {
        b[k++] = '0' + u % 10;
        u /= 10;
    } while (u);
    while (k)
        out[n++] = b[--k];
    if (f) {
        out[n++] = '.';
        out[n++] = '0' + f / 1000;
        out[n++] = '0' + f / 100 % 10;
        out[n++] = '0' + f / 10 % 10;
        out[n++] = '0' + f % 10;
        while (out[n - 1] == '0')
            n--;
    }
    out[n] = 0;
    return n;
}

// where a variable's value is: ip at T_VAR. -> the symbol; g_at its place (an element's, with
// its subscripts read)

int place()
{
    int i = ip[1] & 255;
    ip += 2;
    if (g_skind[i] == S_ARR) {
        if (*ip != '(')
            fail(E_SYNTAX);
        ip++;
        if (++g_depth > 10)
            fail(E_EXPR);
        bin(1);
        g_depth--;
        int a = vt == TY_INT ? vi : inum_of(), b = 0;
        if (*ip == ',') {
            ip++;
            if (!g_sd2[i])
                fail(E_SUBS);
            b = inum();
        } else if (g_sd2[i])
            fail(E_SUBS);
        need(')');
        if (a < 0 || (unsigned)a >= g_sd1[i] || b < 0 || (g_sd2[i] && (unsigned)b >= g_sd2[i]))
            fail(R_SUBS);
        if (b)
            a += b * g_sd1[i];
        if (g_stype[i] == TY_STR)
            a *= g_scap[i] + 1;
        else if (g_stype[i] != TY_BYTE)
            a += a;
        g_at = g_saddr[i] + a;
    } else {
        if (g_skind[i] != S_VAR)
            fail(g_skind[i] == S_CONST ? E_ASSIGN : E_SYNTAX);
        if (*ip == '(')
            fail(E_NOARR);
        g_at = g_saddr[i];
    }
    return i;
}

void fetch(int i)                       // the value at g_at, of symbol i's type
{
    vt = g_stype[i];
    if (vt == TY_STR) {
        vs = g_prog + g_at + 1;
        vn = g_prog[g_at] & 255;
    } else if (vt == TY_BYTE) {
        vi = g_prog[g_at] & 255;
        vt = TY_INT;
    } else
        vi = peekw(g_at);
}

void store(int i)                       // the value into g_at
{
    int t = g_stype[i];
    if (t == TY_STR) {
        if (vt != TY_STR)
            fail(E_TYPE);
        int cap = g_scap[i] & 255;
        if (vn > cap)
            vn = cap;
        memmove(g_prog + g_at + 1, vs, vn);
        g_prog[g_at] = vn;
        return;
    }
    if (vt == TY_STR)
        fail(E_TYPE);
    if (t == TY_FIX)
        pokew(g_at, vt == TY_FIX ? vi : W16(vi << 4));
    else {
        if (vt == TY_FIX)
            vi >>= 4;
        if (t == TY_BYTE)
            g_prog[g_at] = vi;
        else
            pokew(g_at, vi);
    }
}

void args2(int *a, int *ta)             // "(a, b)" of numbers: a kept, b in vi/vt
{
    need('(');
    num();
    *a = vi;
    *ta = vt;
    need(',');
    num();
    need(')');
}

void unary()
{
    if (*ip == '-') {
        ip++;
        if (++g_depth > 10)             // (no stack guard, which every call would pay for: what
            fail(E_EXPR);               // calls itself is counted)
        unary();
        g_depth--;
        if (vt == TY_STR)
            fail(E_TYPE);
        vi = W16(-vi);
        return;
    }
    primary();
}

// The operators, tightest last: xor, or, and, (not), the comparisons, << >>, + -, mod, * /. One
// function climbs them (a function a level, as the grammar is written, was twelve calls for every
// number in an expression).
char g_prec[256];                       // an operator's level, 0 for what is none (the levels from 1)

void prec_init()
{
    g_prec[O_XOR] = 1;
    g_prec[O_OR] = 2;
    g_prec[O_AND] = 3;
    g_prec['='] = g_prec['<'] = g_prec['>'] = g_prec[T_LE] = g_prec[T_GE] = g_prec[T_NE] = 5;
    g_prec[T_SHL] = g_prec[T_SHR] = 6;
    g_prec['+'] = g_prec['-'] = 7;
    g_prec[O_MOD] = 8;
    g_prec['*'] = g_prec['/'] = 9;
}

void bin(int min)                       // (min: the lowest level taken, from 1)
{
    int c = *ip, p, r;
    if (c == T_INT) {                   // (a number, a plain variable: without primary's detour)
        vt = TY_INT;
        vi = *(w16 *)(ip + 1);
        ip += 3;
    } else if (c == T_VAR && g_skind[r = ip[1]] == S_VAR && g_stype[r] == TY_INT && !g_constonly) {
        vt = TY_INT;
        vi = *(w16 *)(g_prog + g_saddr[r]);
        ip += 2;
        if (*ip == '(')
            fail(E_NOARR);
    } else if (min <= 4 && c == O_NOT) {
        ip++;
        bin(4);
        if (vt != TY_INT)
            fail(E_TYPE);
        vi = W16(~vi);
    } else
        unary();
    for (;;) {
        c = *ip;
        p = g_prec[c];
        if (p < min)
            return;
        ip++;
        if (vt == TY_STR) {             // strings: joined, or compared
            char *s0 = vs;
            int n0 = vn;
            if (c != '+' && p != 5)
                fail(E_TYPE);
            bin(p + 1);
            if (vt != TY_STR)
                fail(E_TYPE);
            if (c == '+') {             // (at most 255 characters)
                char *t = tmp();
                if (n0 + vn > 255)
                    vn = 255 - n0;
                memmove(t, s0, n0);
                memmove(t + n0, vs, vn);
                vs = t;
                vn += n0;
                continue;
            }
            r = memcmp(s0, vs, n0 < vn ? n0 : vn);
            if (!r)
                r = n0 - vn;
        } else {
            int a = vi, ta = vt;
            // (a number or a plain variable with nothing tighter after it: no call for it)
            if (*ip == T_INT && g_prec[ip[3]] <= p) {
                vt = TY_INT;
                vi = *(w16 *)(ip + 1);
                ip += 3;
            } else if (*ip == T_VAR && g_prec[ip[2]] <= p && ip[2] != '(' && g_skind[r = ip[1]] == S_VAR
                       && g_stype[r] == TY_INT && !g_constonly) {
                vt = TY_INT;
                vi = *(w16 *)(g_prog + g_saddr[r]);
                ip += 2;
            } else {
                bin(p + 1);
                if (vt == TY_STR)
                    fail(E_TYPE);
            }
            if (p == 7 || p == 5) {     // + - and the comparisons: an integer with a fixed is made fixed
                if (ta != vt) {
                    if (ta == TY_FIX)
                        vi = W16(vi << 4);
                    else
                        a = W16(a << 4);
                    vt = TY_FIX;
                }
                if (p == 7) {
                    vi = W16(c == '+' ? a + vi : a - vi);
                    continue;
                }
                r = a < vi ? -1 : a > vi;
            } else if (c == '*') {
                if (ta == TY_FIX && vt == TY_FIX) {
                    long q = (long)a * vi;
                    vi = W16((int)(q < 0 ? -((-q) >> 4) : q >> 4));
                } else {
                    vi = W16(a * vi);
                    if (ta == TY_FIX)
                        vt = TY_FIX;
                }
                continue;
            } else if (c == '/') {
                if (!vi)
                    fail(g_runs ? R_DIV0 : E_DIV0C);
                if (vt == TY_FIX) {     // x / fixed: to a sixteenth, cut towards zero
                    long q = (long)(ta == TY_FIX ? a : a << 4) * 16;
                    vi = W16((int)(q / vi));
                } else {
                    vi = W16(a / vi);
                    vt = ta;
                }
                continue;
            } else {                    // mod, the shifts, and or xor: integers
                if (ta != TY_INT || vt != TY_INT)
                    fail(E_TYPE);
                if (c == O_MOD) {
                    if (!vi)
                        fail(g_runs ? R_DIV0 : E_DIV0C);
                    vi = W16(a % vi);
                } else if (c == T_SHL)
                    vi = W16(a << (vi & 15));
                else if (c == T_SHR)
                    vi = W16(a >> (vi & 15));
                else
                    vi = c == O_XOR ? a ^ vi : c == O_OR ? a | vi : a & vi;
                continue;
            }
        }
        vi = c == '=' ? r == 0 : c == '<' ? r < 0 : c == '>' ? r > 0 : c == T_LE ? r <= 0
             : c == T_GE ? r >= 0 : r != 0;
        vi = -vi;
        vt = TY_INT;
    }
}

int g_a[8];                             // a statement's numbers
int at_end();

int args(int min, int max)              // "a, b, ...": from min to max numbers into g_a; how many
{
    int n = 0;
    while (!at_end()) {
        if (n)
            need(',');
        if (n >= max)
            fail(E_ARGS);
        g_a[n++] = inum();
    }
    if (n < min)
        fail(E_ARGS);
    return n;
}

int sb_expr();                          // (assembly, with sb_fast: sdk/lib/libx.asm)
extern int g_fast;

void expr()
{
#ifndef SBC
#ifndef PC
    if (g_fast && sb_expr())            // whole numbers and plain variables: done
        return;
#endif
#endif
    if (++g_depth > 10)                 // (brackets and functions inside each other: the stack is small)
        fail(E_EXPR);
    bin(1);
    g_depth--;
}

// ---------------------------------------------------------------- declarations, as a line is read
unsigned getw(char *p) { return (unsigned)rdw(p) & 0xFFFF; }
void putw(char *p, unsigned v)
{
    p[0] = v;
    p[1] = v >> 8;
}

int at_end()                            // the statement ends here
{
    int c = *ip & 255;
    return c == T_EOL || c == ':' || c == K_ELSE;
}

void skip_stmt()
{
    while (!at_end())
        ip = tnext(ip);
}

int cnum()                              // a constant expression, as an integer
{
    g_constonly = 1;
    int v = inum();
    g_constonly = 0;
    return v;
}

unsigned g_fixat[40];                   // words that wait for a label's address: where, which label
char g_fixlab[40];
int g_nfix;

void data_here()                        // data follows: the labels before it are its address
{
    for (int i = 0; i < g_nwait; i++)
        g_laddr[g_lwait[i] & 255] = g_mtop;
    g_nwait = 0;
}

void rows(int masked);                  // (behind the rest, with what reads the program: plan item 196)

int load_file(const char *name, unsigned at, unsigned room)     // into g_prog: its length, -1
{
    int fd = open(name, O_RDONLY, 0);
    if (fd < 0)
        return -1;
    long total = 0;
    for (;;) {
        int n = read(fd, g_prog + at + total, room - total > 512 ? 512 : (int)(room - total));
        if (n <= 0)
            break;
        total += n;
        if ((unsigned)total >= room)
            break;
    }
    close(fd);
    return (int)total;
}

void cstr(char *to)                     // the string in hand as a C string (63 characters)
{
    int n = vn > 63 ? 63 : vn;
    memcpy(to, vs, n);
    to[n] = 0;
}

char *declare(char *line)               // -> the line's end
{
    int code = 0;                       // something that runs stands on the line
    char *p;
    for (p = line; *p; p = tnext(p)) {
        int c = *p & 255, ty = -1;
        ip = p + 1;
        // (nearly every token is none of the words below: let go at once, not after twenty comparisons)
        if (c != T_LABDEF && c != K_DATA && (c < K_BYTES || c > K_PIXELSM)) {
            code = 1;
            continue;
        }
        if (c == T_LABDEF && g_nwait < NLAB)
            g_lwait[g_nwait++] = p[1];
        if (c == K_CONST) {
            if (*ip != T_VAR)
                fail(E_SYNTAX);
            int i = ip[1] & 255;
            ip += 2;
            if (g_skind[i] != S_VAR || g_saddr[i])
                fail(E_TWICE);
            need('=');
            g_constonly = 1;
            num();
            g_constonly = 0;
            g_skind[i] = S_CONST;
            g_stype[i] = vt;
            g_saddr[i] = vi;
        } else if (c == K_BYTE && *ip == T_VAR) {
            int list = p == line || (p[-1] & 255) == K_LOCAL || p[-1] == ':' || p[-2] == T_LABDEF;
            for (;;) {
                if (*ip != T_VAR)
                    fail(E_SYNTAX);
                int i = ip[1] & 255;
                ip += 2;
                if (g_stype[i] != TY_INT)
                    fail(E_TYPE);
                g_stype[i] = TY_BYTE;
                if (!list || *ip != ',')
                    break;
                ip++;
            }
        } else if (c == K_DIM) {
            for (;;) {
                ty = -1;
                if ((*ip & 255) == K_BYTE) {
                    ty = TY_BYTE;
                    ip++;
                }
                if (*ip != T_VAR)
                    fail(E_SYNTAX);
                int i = ip[1] & 255;
                ip += 2;
                if (g_skind[i] != S_VAR || g_saddr[i])
                    fail(E_TWICE);
                if (ty >= 0) {
                    if (g_stype[i] != TY_INT)
                        fail(E_TYPE);
                    g_stype[i] = ty;
                }
                long cells = 0;
                if (*ip == '(') {
                    ip++;
                    int a = cnum(), b = -1;
                    if (*ip == ',') {
                        ip++;
                        b = cnum();
                        if (g_stype[i] == TY_STR)
                            fail(E_SUBS);
                    }
                    need(')');
                    if (a < 0 || b < -1)
                        fail(E_BIG);
                    g_skind[i] = S_ARR;
                    g_sd1[i] = a + 1;
                    g_sd2[i] = b < 0 ? 0 : b + 1;
                    cells = (long)(a + 1) * (b < 0 ? 1 : b + 1);
                }
                if (*ip == '*') {
                    ip++;
                    int cap = cnum();
                    if (g_stype[i] != TY_STR)
                        fail(E_TYPE);
                    if (cap < 1 || cap > 255)
                        fail(E_BIG);
                    g_scap[i] = cap;
                }
                if (g_skind[i] == S_ARR) {
                    long size = cells * (g_stype[i] == TY_BYTE ? 1 : g_stype[i] == TY_STR ? (g_scap[i] & 255) + 1 : 2);
                    if (size > POOL)
                        fail(E_LARGE);
                    g_saddr[i] = alloc((unsigned)size);
                    memset(g_prog + g_saddr[i], 0, (unsigned)size);
                }
                if (*ip != ',')
                    break;
                ip++;
            }
        } else if (c == K_BYTES || c == K_WORDS) {
            data_here();
            for (;;) {
                // (a label further down: its address is written when it is known)
                if (c == K_WORDS && *ip == '@' && ip[1] == T_LABEL && !g_laddr[ip[2] & 255]
                    && (ip[3] == ',' || !ip[3] || ip[3] == ':')) {
                    if (g_nfix >= 40)
                        fail(E_NAMES);
                    g_fixlab[g_nfix] = ip[2];
                    g_fixat[g_nfix++] = alloc(2);
                    ip += 3;
                } else {
                    int v = cnum();
                    if (c == K_BYTES)
                        g_prog[alloc(1)] = v;
                    else
                        pokew(alloc(2), v);
                }
                if (*ip != ',')
                    break;
                ip++;
            }
        } else if (c == K_PIXELS || c == K_PIXELSM)
            rows(c == K_PIXELSM);
        else if (c == K_INCBIN) {
            char name[64];
            if (*ip != T_STR)
                fail(E_SYNTAX);
            vn = ip[1] & 255;
            vs = ip + 2;
            cstr(name);
            data_here();
            int n = load_file(name, g_mtop, POOL - g_mtop);
            if (n < 0)
                fail(E_NOFILE);
            alloc(n);
        } else if (c != T_LABDEF && c != K_DATA)
            code = 1;
        if (c == K_CONST || c == K_DIM || c == K_BYTES || c == K_WORDS || c == K_PIXELS
            || c == K_PIXELSM || c == K_INCBIN || c == K_DATA) {
            if (c == K_DATA)
                ip = p + 1;
            skip_stmt();                // (and what follows on the line is looked at from there)
            p = ip;
            if (!*p)
                break;
            code = code;
        }
    }
    if (code)
        g_nwait = 0;
    return p;
}

// ---------------------------------------------------------------- the screen and the keys
#ifdef SBC
char g_out[2];
#else
char g_out[160];
#endif
int g_on;
int g_raw;                              // the keys come as they are pressed (after the first inkey$)
char g_keys[16];                        // keys read while looking for CTRL+C
int g_kn;

int g_tty;                              // the text goes to a terminal
extern int g_gm, g_cx, g_cy, g_snd;      // (sbgfx.h, at the end: the screen taken with `mode`, and sound)
void gtext(const char *s, int n);
void gmode(int m);
void gcls();
void gclose();
void gstmt(int c, int n);
void snd_poll();

void flush()
{
    int n = g_on;
    g_on = 0;
    if (!n)
        return;
#ifndef PC
    if (g_gm >= 0 && g_tty)             // (text sent to a file goes there, whatever the screen is)
        gtext(g_out, n);
    else
#endif
        write(1, g_out, n);
}

void out(int c)
{
    if (g_on >= 160)
        flush();
    g_out[g_on++] = c;
}

void outs(const char *s)
{
    while (*s)
        out(*s++);
}

void outn(int v)
{
    char b[8];
    numtext(v, 0, b);
    outs(b);
}

#ifdef PC
int inkey() { return 0; }
void keys_end() {}
#else
enum { NDELAY = 20 };                   // (ttymode: keys as they are pressed, reading does not wait, CTRL+C ends the
                                        // program: until plan item 240 only where it waited for a frame or a key)

void keys_poll()                        // what was typed, into g_keys
{
    char c;
    while (g_kn < 16 && read(0, &c, 1) > 0) {
        g_keys[g_kn++] = c;
    }
}

int inkey()
{
    flush();
    if (!g_raw) {
        ttymode(0, NDELAY);
        g_raw = 1;
    }
    keys_poll();
    if (!g_kn)
        return 0;
    int c = g_keys[0] & 255;
    memmove(g_keys, g_keys + 1, --g_kn);
    return c;
}

void keys_end()
{
    if (g_raw)
        ttymode(0, COOKED);
    g_raw = 0;
}
#endif

// ---------------------------------------------------------------- running
enum { STACK = 48 };
unsigned g_stack[STACK];
int g_sp;
char *g_dp;                             // where read is in the data (0: before the first)
int g_pen = 1, g_paper;

unsigned g_tlab[8];                     // timers: the subroutine (0: free),
int g_tper[8], g_tleft[8];              // every so many frames (0: once), the time it is due
int g_intimer;

// how many numbers a statement of the screen and of sound takes, from ink to music
char g_amin[21] = { 2, 1, 3, 5, 5, 3, 3, 3, 4, 1, 0, 3, 3, 3, 2, 0, 2, 3, 5, 2, 1 };
char g_amax[21] = { 3, 2, 3, 5, 5, 3, 3, 3, 4, 1, 0, 3, 3, 3, 2, 0, 2, 4, 5, 2, 1 };
int g_scnt;

void run(int until);

void jump(unsigned pos) { ip = g_prog + pos; }

void gosub(unsigned pos)
{
    if (g_sp >= STACK)
        fail(R_STACK);
    g_stack[g_sp++] = ip - g_prog;
    jump(pos);
}

void assign()                           // variable = expression
{
    int i = place();
    unsigned at = g_at;
    need('=');
    expr();
    g_at = at;
    store(i);
}

void call(int i)                        // a procedure with its arguments
{
    int n = g_sd2[i], p = g_sd1[i];
    ip += 2;
    for (int k = 0; k < n; k++) {
        if (at_end())
            fail(E_ARGS);
        expr();
        g_at = g_saddr[p + k];
        store(p + k);
        if (k < n - 1)
            need(',');
    }
    if (!at_end())
        fail(E_ARGS);
    gosub(g_saddr[i]);
}

void skip_then()                        // a one-line if that is false: to its else, or the line's end
{
    int depth = 0;
    for (;;) {
        int c = *ip & 255;
        if (!c)
            return;
        if (c == K_IF)
            depth++;
        if (c == K_ELSE) {
            if (!depth) {
                ip += 4;
                return;
            }
            depth--;
        }
        ip = tnext(ip);
    }
}

// The statements of a loop are run by sb_fast(), in assembly (sdk/lib/libx.asm): whole numbers,
// plain variables and arrays of one dimension, next, if, while, goto, gosub. What it does not
// know it leaves, ip at the statement, and run() does that one as before (and all of them on the PC).
void sb_fast();
unsigned sbf_sp, sbf_at;                // its own: the stack where it began, the statement it is at
char *g_pend;                           // the program's end
int g_until = -1;                       // the depth of calls at which the run() that is running ends
int g_fast;                             // the tokens are what sb_fast() thinks they are

int hc, ha, hb, hi;                     // run()'s own, for the statements of a loop: not on the stack,
char *hf, *hq, *hr;                     // where every use costs twice the time

#ifdef RUN
int g_one;
void native_timer(unsigned pos);        // (sbrun.cpp)
#endif

void run(int until)                     // to the program's end, or until the stack is back at `until`
{
    char name[64];
    g_until = until;
    for (;;) {
        int c, a, b, i;
#ifdef RUN
        if (g_one-- <= 0)               // (a compiled program has single statements done here)
            return;
#else
#ifndef PC
        if (g_fast)
            sb_fast();
#endif
#endif
        hc = *ip;
        if (hc == T_VAR) {
            hi = ip[1];
            if (g_skind[hi] == S_VAR && g_stype[hi] == TY_INT && ip[2] == '=') {
                ip += 3;                // (an integer variable = ...: without place() and store())
                bin(1);
                if (vt == TY_STR)
                    fail(E_TYPE);
                if (vt == TY_FIX)
                    vi >>= 4;
                *(w16 *)(g_prog + g_saddr[hi]) = vi;
            } else if (g_skind[hi] == S_PROC)
                call(hi);
            else
                assign();
            continue;
        }
#ifndef RUN                             // (where a compiled program goes is its machine code's: all of these words)
        if (hc == K_NEXT) {
            hf = g_prog + *(unsigned w16 *)(ip + 1);
            ip += 4;
            hi = hf[7];
            if (*ip == T_VAR) {
                if (ip[1] != hi)
                    fail(E_NOBLOCK);
                ip += 2;
            }
            hq = g_prog + g_saddr[hi];
            hr = g_prog + *(unsigned w16 *)(hf + 3);    // its last value, its step, where its body starts
            hb = *(w16 *)(hr + 2);
            if (g_stype[hi] == TY_BYTE) {
                ha = *hq + hb;
                if (ha > 255 || ha < 0)
                    continue;           // (a byte at its end)
                *hq = ha;
            } else {
                ha = W16(*(w16 *)hq + hb);
                *(w16 *)hq = ha;
            }
            if (hb > 0 ? ha <= *(w16 *)hr : ha >= *(w16 *)hr)
                ip = g_prog + *(unsigned w16 *)(hr + 4);
            continue;
        }
#endif
        c = hc;
        if (c == T_EOL) {
            if (++ip >= g_prog + g_ptop)
                return;
            if (g_snd && --g_scnt < 0) {    // a tune plays: its next notes, now and then
                g_scnt = 40;
                snd_poll();
            }
            continue;
        }
        if (c == ':') {
            ip++;
            continue;
        }
        if (c == T_LABDEF) {
            ip += 2;
            continue;
        }
        ip++;
#ifndef RUN
        // (the words a loop is made of first: the switch below looks at its cases one by one)
        if (c == K_IF) {
            hq = ip;
            ip += 3;
            bin(1);
            if (vt != TY_INT)
                vi = inum_of();
            if (*ip != K_THEN)
                fail(E_SYNTAX);
            ip++;
            if (!vi) {                  // to the block's next branch; in a one-line if to its else or
                ha = *(unsigned w16 *)hq;   // the line's end, which is looked for once and kept
                if (!ha) {
                    skip_then();
                    *(unsigned w16 *)hq = ip - g_prog;
                } else
                    ip = g_prog + ha;
            }
            continue;
        }
        if (c == K_WHILE || c == K_UNTIL) {
            ha = *(unsigned w16 *)ip;
            ip += 3;
            bin(1);
            if (vt != TY_INT)
                vi = inum_of();
            if (!vi)
                ip = g_prog + ha;
            continue;
        }
        if (c == K_WEND) {
            ip = g_prog + *(unsigned w16 *)ip;
            continue;
        }
        if (c == K_GOTO) {
            if (*ip != T_LABEL)
                fail(E_SYNTAX);
            ip = g_prog + g_lpos[ip[1]];
            continue;
        }
        if (c == K_GOSUB) {
            if (*ip != T_LABEL)
                fail(E_SYNTAX);
            if (g_sp >= STACK)
                fail(R_STACK);
            g_stack[g_sp++] = ip + 2 - g_prog;
            ip = g_prog + g_lpos[ip[1]];
            continue;
        }
        if (c == K_RETURN || c == K_ENDPROC) {
            if (!g_sp)
                fail(E_NOBLOCK);
            ip = g_prog + g_stack[--g_sp];
            if (g_sp == until)
                return;
            continue;
        }
#endif
        if (c >= K_INK && c <= K_MUSIC) {     // the screen and sound, and frame: a game's loop has them,
            a = c - K_INK;                    // and the switch below looks at its cases one by one
            a = args(g_amin[a], g_amax[a]);
            flush();
            gstmt(c, a);
            continue;
        }
        if (c == K_FRAME) {
            rare(c);
            continue;
        }
        switch (c) {
        case K_LET:
            assign();
            break;
        case K_PRINT:
            a = 1;                      // a new line after it
            while (!at_end()) {
                expr();
                if (vt == TY_STR)
                    for (i = 0; i < vn; i++)
                        out(vs[i]);
                else {
                    numtext(vi, vt == TY_FIX, name);
                    outs(name);
                }
                a = 1;
                if (*ip == ';') {
                    ip++;
                    a = 0;
                } else if (!at_end())
                    fail(E_SYNTAX);
            }
            if (a) {
                out('\n');
                flush();
            }
            break;
#ifndef RUN
        case K_END:
            ip = g_prog + g_ptop;
            return;
        case K_ELSE:                    // come to from the branch before it: past the block, or the line
            a = getw(ip);
            if (a)
                jump(a);
            else {                      // (a one-line if's: the line's end, looked for once)
                hq = ip;                // (behind the three bytes that are the place's: until plan item 240
                ip += 3;                // it began with them, and what was behind else was done as well)
                while (*ip)
                    ip = tnext(ip);
                putw(hq, ip - g_prog);
            }
            break;
        case K_ELSEIF:
            jump(getw(ip));
            break;
        case K_ENDIF:
        case K_REPEAT:
            break;
        case K_EXIT:
        case K_PROC:
            jump(getw(ip));
            break;
        case K_FOR: {
            unsigned after = getw(ip), rec = getw(ip + 2);
            ip += 5;
            if (*ip != T_VAR)
                fail(E_SYNTAX);
            i = ip[1] & 255;
            int fx = g_stype[i] == TY_FIX;
            if (g_skind[i] != S_VAR || g_stype[i] == TY_STR)
                fail(E_TYPE);
            assign();
            need(K_TO);
            num();
            a = fx ? (vt == TY_FIX ? vi : W16(vi << 4)) : (vt == TY_FIX ? vi >> 4 : vi);
            b = fx ? 16 : 1;
            if ((*ip & 255) == K_STEP) {
                ip++;
                num();
                b = fx ? (vt == TY_FIX ? vi : W16(vi << 4)) : vi;
                if (!fx && vt == TY_FIX)
                    fail(E_TYPE);
                if (!b)
                    fail(E_STEP0);
            }
            pokew(rec, a);
            pokew(rec + 2, b);
            pokew(rec + 4, ip - g_prog);
            g_at = g_saddr[i];
            fetch(i);
            if (b > 0 ? vi > a : vi < a)
                jump(after);
            break;
        }
#endif
        case K_LOCATE: case K_CLS: case K_MODE: case K_PEN: case K_PAPER:
        case K_FRAME: case K_PAUSE: case K_EVERY: case K_AFTER: case K_POKE: case K_DPOKE:
        case K_RANDOMIZE: case K_LOAD: case K_SAVE: case K_READ: case K_RESTORE: case K_ON:
            rare(c);
            break;
        case K_CONST:
        case K_BYTE:
        case K_DIM:
        case K_LOCAL:
        case K_DATA:
        case K_BYTES:
        case K_WORDS:
        case K_PIXELS:
        case K_PIXELSM:
        case K_INCBIN:
        case K_INCLUDE:
            skip_stmt();
            break;
        case K_INK: case K_BORDER:
        case K_PLOT: case K_LINE: case K_FILL: case K_BLIT: case K_BLITX: case K_BLITM: case K_SPRITE:
        case K_SPRITEOFF: case K_SPRITES: case K_TILESET: case K_TILE: case K_DRAWMAP: case K_SCROLL:
        case K_FLIP: case K_PRESHIFT: case K_SOUND: case K_ENV: case K_SFX: case K_MUSIC:
            a = c - K_INK;              // (the screen of its own, and sound: sbgfx.h)
            a = args(g_amin[a], g_amax[a]);
            flush();
            gstmt(c, a);
            break;
        case K_CALL: case K_INLINE: case K_BANK:
            fail(E_NOTYET);
        default:
            if ((c < K_SETTEXT || c > K_MENU) && (c < F_WINDOW || c > F_EVENT))
                fail(E_SYNTAX);
            flush();                    // the desktop's statements, and its functions as statements
            dstmt(c);
        }
    }
}

// ---------------------------------------------------------------- what runs now and then
#ifdef SBC                              // (the compiler has no use for it)
int sine(int a) { return 0; }
#else
int g_stab[64] = { 0, 6, 13, 19, 25, 31, 38, 44, 50, 56, 62, 68, 74, 80, 86, 92, 98, 104, 109, 115, 121,
    126, 132, 137, 142, 147, 152, 157, 162, 167, 172, 177, 181, 185, 190, 194, 198, 202, 206, 209, 213,
    216, 220, 223, 226, 229, 231, 234, 237, 239, 241, 243, 245, 247, 248, 250, 251, 252, 253, 254, 255,
    255, 255, 255 };

int sine(int a)                         // times 256; a full turn is 256
{
    int q = a & 127, v;
    if (q > 64)
        q = 128 - q;
    v = q == 64 ? 256 : g_stab[q];
    return a & 128 ? -v : v;
}
#endif

unsigned g_seed = 1;
int rnd16()
{
    unsigned x = g_seed & 0xFFFF;
    x ^= (x << 7) & 0xFFFF;
    x ^= x >> 9;
    x ^= (x << 8) & 0xFFFF;
    g_seed = x & 0xFFFF;
    return x;
}

// The time is in frames, fiftieths of a second, since the program started. A timer is due at a
// time; one that was missed for long is called once, not once for every period that went by.
int g_now;
int now()
{
#ifdef PC
    return g_now;                       // (the tests: a frame is a frame, however long it took)
#else
    return (int)(jiffies() - g_t0);
#endif
}

// the statements a program does not run all the time: in a part of their own (see the top)
void rare(int c)
{
    char name[64];
    int a, b, i;
    switch (c) {
        case K_ON:
            a = inum();
            c = *ip++ & 255;
            if (c != K_GOTO && c != K_GOSUB)
                fail(E_SYNTAX);
            b = -1;
            for (i = 1; *ip == T_LABEL; i++) {
                if (i == a)
                    b = ip[1] & 255;
                ip += 2;
                if (*ip == ',')
                    ip++;
            }
            if (b >= 0) {
                if (c == K_GOSUB)
                    gosub(g_lpos[b]);
                else
                    jump(g_lpos[b]);
            }
            break;
        case K_LOCATE:
            a = inum();
            need(',');
            b = inum();
            if (g_gm >= 0) {            // (on the screen of its own: the cursor is the interpreter's)
                flush();
                g_cx = a < 1 ? 0 : a > 80 ? 79 : a - 1;
                g_cy = b < 1 ? 0 : b > 25 ? 24 : b - 1;
                break;
            }
            outs("\033[");
            outn(b);
            out(';');
            outn(a);
            out('H');
            break;
        case K_CLS:
            if (g_gm >= 0) {
                flush();
                gcls();
            } else
                outs("\033[2J\033[H");
            break;
        case K_MODE:
            gmode(inum());
            break;
        case K_PEN:
        case K_PAPER:
            a = inum();
            flush();
            if (c == K_PEN)
                g_pen = a;
            else
                g_paper = a;
            if (g_gm < 0)
                outs(g_paper && !g_pen ? "\033[7m" : "\033[0m");
            break;
        case K_FRAME:
            frames(1);
            break;
        case K_PAUSE:
            frames(inum());
            break;
        case K_EVERY:
        case K_AFTER:
            a = inum();
            need(K_GOSUB);
            if (*ip != T_LABEL)
                fail(E_SYNTAX);
            b = g_lpos[ip[1] & 255];
            ip += 2;
            for (i = 0; i < 8 && g_tlab[i] != (unsigned)b; i++)
                ;
            if (i == 8)
                for (i = 0; i < 8 && g_tlab[i]; i++)
                    ;
            if (i == 8)
                fail(E_NEST);
            g_tlab[i] = a > 0 ? b : 0;
            g_tper[i] = c == K_EVERY ? a : 0;
            g_tleft[i] = now() + a;
            break;
        case K_POKE:
        case K_DPOKE:
            a = inum();
            need(',');
            b = inum();
            if ((unsigned)a < g_dbase || (unsigned)a >= POOL - 1)
                fail(R_SUBS);
            if (c == K_POKE)
                g_prog[a] = b;
            else
                pokew(a, b);
            break;
        case K_RANDOMIZE:
            g_seed = at_end() ? (unsigned)jiffies() : (unsigned)inum();
            if (!(g_seed & 0xFFFF))
                g_seed = 1;
            break;
        case K_LOAD:
        case K_SAVE:
            str();
            cstr(name);
            need(',');
            a = inum();
            if ((unsigned)a < g_dbase || (unsigned)a >= POOL)
                fail(R_SUBS);
            if (c == K_LOAD) {
                if (load_file(name, a, POOL - a) < 0)
                    fail(R_FILE);
            } else {
                need(',');
                b = inum();
                if (b < 0 || (unsigned)b > POOL - (unsigned)a)
                    fail(R_SUBS);
                i = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644);
                if (i < 0 || write(i, g_prog + a, b) != b)
                    fail(R_FILE);
                close(i);
            }
            break;
        case K_READ:
            for (;;) {
                if (*ip != T_VAR)
                    fail(E_SYNTAX);
                i = place();
                unsigned at = g_at;
                data_item();
                if (vt != TY_STR)       // (as it is: a number is not made the variable's kind)
                    vt = g_stype[i] == TY_FIX ? TY_FIX : TY_INT;
                g_at = at;
                store(i);
                if (*ip != ',')
                    break;
                ip++;
            }
            break;
        case K_RESTORE:
            g_dp = 0;
            if (*ip == T_LABEL) {
                g_dp = g_prog + g_lpos[ip[1] & 255];
                ip += 2;
            }
            break;
    }
}

// (behind rare(), which calls them and which the part of run() has no room for: so the three
// are in one part, as before plan item 196 made room in that of run())
void frames(int n)                      // n frames go by: the wait, then the timers that are due
{
    flush();
    while (n-- > 0) {
#ifdef PC
        g_now++;
#else
        int was = now();
        if (g_raw)
            keys_poll();
        while (now() == was)            // (to the frame's very start, as the CPC's frame flyback is
            ;                           // waited for: a sleep would come back a frame late)
#endif
        int t0 = now();
        if (g_snd)
            snd_poll();
        if (!g_intimer)
            for (int t = 0; t < 8; t++)
                if (g_tlab[t] && t0 - g_tleft[t] >= 0) {
                    unsigned pos = g_tlab[t];
                    if (g_tper[t]) {
                        g_tleft[t] += g_tper[t];
                        if (t0 - g_tleft[t] >= 0)
                            g_tleft[t] = t0 + g_tper[t];
                    } else
                        g_tlab[t] = 0;
                    g_intimer = 1;
#ifdef RUN
                    native_timer(pos);
#else
                    int depth = g_sp;
                    gosub(pos);
                    int keep = g_until;
                    run(depth);
                    g_until = keep;
#endif
                    g_intimer = 0;
                }
        flush();
    }
}

void data_item()                        // the next item of the data, worked out
{
    char *save = ip;
    if (!g_dp)
        g_dp = g_prog;
    if (g_dp == g_prog || *g_dp != ',') {
        char *end = g_prog + g_ptop;
        while (g_dp < end && (*g_dp & 255) != K_DATA)
            g_dp = tnext(g_dp);
        if (g_dp >= end)
            fail(R_DATA);
    }
    ip = g_dp + 1;
    expr();
    g_dp = ip;
    if (*g_dp != ',')                   // (the statement is done: the next read looks further)
        while (*g_dp && (*g_dp & 255) != K_DATA)
            g_dp = tnext(g_dp);
    ip = save;
}

#ifndef RUN
// ---------------------------------------------------------------- the blocks' words tied together
enum { B_IF, B_WHILE, B_REPEAT, B_FOR, B_PROC };
char g_bkind[16];
unsigned g_bpos[16];                    // where the block began (the keyword)
unsigned g_bpatch[16];                  // if: the place to write where the next branch starts (0: none)
unsigned g_bchain[16];                  // places that wait for the block's end, each naming the one before
int g_bline[16];
int g_nb;

void chain(int b, char *hidden)         // this place waits for block b's end
{
    putw(hidden, g_bchain[b]);
    g_bchain[b] = hidden - g_prog;
}

void chain_end(int b, unsigned target)
{
    unsigned at = g_bchain[b];
    while (at) {
        unsigned next = getw(g_prog + at);
        putw(g_prog + at, target);
        at = next;
    }
}

void push(int kind, unsigned pos)
{
    if (g_nb >= 16)
        fail(E_NEST);
    g_bkind[g_nb] = kind;
    g_bpos[g_nb] = pos;
    g_bpatch[g_nb] = g_bchain[g_nb] = 0;
    g_bline[g_nb++] = g_line;
}

int top(int kind)                       // the innermost block, which must be of this kind
{
    if (!g_nb || g_bkind[g_nb - 1] != kind)
        fail(E_NOBLOCK);
    return g_nb - 1;
}

unsigned stmt_end(char *p)              // where the statement that p is in ends
{
    while (*p && *p != ':' && (*p & 255) != K_ELSE)
        p = tnext(p);
    return p - g_prog;
}

void link()
{
    char *p = g_prog, *lstart;
    g_nb = 0;
    for (g_line = 0; g_line < g_nline; g_line++, p++) {
        lstart = p;
        unsigned pend = 0;              // an if's place, until its then is seen
        int more = 0;                   // an elseif: its if goes on with the block
        int first = 1;                  // a statement starts here
        for (; *p; p = tnext(p)) {
            int c = *p & 255, b;
            unsigned here = p - g_prog;
            // a name where a statement starts is a procedure called, or something is put in it:
            // anything else is a word that is not one (a statement's name misspelt, most often)
            if (first && c == T_VAR && g_skind[p[1] & 255] != S_PROC && p[2] != '=' && p[2] != '(')
                fail(E_SYNTAX);
            first = c == T_LABDEF || c == ':' || c == K_THEN || c == K_ELSE;
            if (c < K_IF || (c > K_EXIT && c != K_PROC && c != K_ENDPROC))
                continue;               // (not a block's word: most tokens)
            switch (c) {
            case K_IF:
                pend = here + 1;
                break;
            case K_THEN:
                if (!pend)
                    fail(E_SYNTAX);
                if (!p[1]) {            // nothing after then: a block
                    if (more)
                        g_bpatch[g_nb - 1] = pend;
                    else {
                        push(B_IF, here);
                        g_bpatch[g_nb - 1] = pend;
                    }
                } else if (more)
                    fail(E_SYNTAX);
                pend = 0;
                more = 0;
                break;
            case K_ELSEIF:
                b = top(B_IF);
                if (!g_bpatch[b])
                    fail(E_NOBLOCK);
                putw(g_prog + g_bpatch[b], here + 4);       // (its own if)
                g_bpatch[b] = 0;
                chain(b, p + 1);
                more = 1;
                break;
            case K_ELSE:
                // a block's else is the first word of its line
                if (g_nb && g_bkind[g_nb - 1] == B_IF && g_bpatch[g_nb - 1]
                    && (p == lstart || (*lstart == T_LABDEF && p == lstart + 2))) {
                    b = g_nb - 1;
                    putw(g_prog + g_bpatch[b], here + 4);
                    g_bpatch[b] = 0;
                    chain(b, p + 1);
                }
                break;
            case K_ENDIF:
                b = top(B_IF);
                if (g_bpatch[b])
                    putw(g_prog + g_bpatch[b], here + 1);
                chain_end(b, here + 1);
                g_nb--;
                break;
            case K_WHILE:
                push(B_WHILE, here);
                break;
            case K_WEND:
                b = top(B_WHILE);
                putw(p + 1, g_bpos[b]);
                putw(g_prog + g_bpos[b] + 1, here + 4);
                chain_end(b, here + 4);
                g_nb--;
                break;
            case K_REPEAT:
                push(B_REPEAT, here + 1);
                break;
            case K_UNTIL:
                b = top(B_REPEAT);
                putw(p + 1, g_bpos[b]);
                chain_end(b, stmt_end(p + 4));
                g_nb--;
                break;
            case K_FOR:
                push(B_FOR, here);
                putw(p + 3, alloc(6));  // its last value, its step, where its body starts
                break;
            case K_NEXT:
                b = top(B_FOR);
                putw(p + 1, g_bpos[b]);
                putw(g_prog + g_bpos[b] + 1, stmt_end(p + 4));
                chain_end(b, stmt_end(p + 4));
                g_nb--;
                break;
            case K_EXIT: {
                int k = p[4] & 255, kind = k == K_FOR ? B_FOR : k == K_WHILE ? B_WHILE : k == K_REPEAT ? B_REPEAT : -1;
                if (kind < 0)
                    fail(E_SYNTAX);
                for (b = g_nb - 1; b >= 0 && g_bkind[b] != kind; b--)
                    ;
                if (b < 0)
                    fail(E_EXIT);
                chain(b, p + 1);
                p = tnext(p);           // (the loop's word after exit opens nothing)
                break;
            }
            case K_PROC:
                if (g_nb)
                    fail(E_PROC);
                push(B_PROC, here);
                if (p[4] == T_VAR) {    // where its body starts: behind its name and brackets
                    char *q = p + 6;
                    if (*q == '(') {
                        while (*q && *q != ')')
                            q = tnext(q);
                        if (*q)
                            q++;
                    }
                    g_saddr[p[5] & 255] = q - g_prog;
                }
                break;
            case K_ENDPROC:
                b = top(B_PROC);
                putw(g_prog + g_bpos[b] + 1, here + 1);
                g_nb--;
                break;
            }
        }
    }
    if (g_nb) {
        g_line = g_bline[g_nb - 1];
        fail(E_OPEN);
    }
    // the labels' places; a procedure's name is a label too
    for (int l = 0; l < g_nlab; l++) {
        if (!g_ldef[l]) {
            int i = g_lscope[l] ? -1 : sym_find(g_names + g_lname[l], 0);
            if (i < 0 || g_skind[i] != S_PROC) {
                g_line = 0;             // (said with the label's name)
                printf("Unknown label: %s\n", g_names + g_lname[l]);
                fail(E_LABEL);
            }
            g_lpos[l] = g_saddr[i];
        }
    }
    for (int k = 0; k < g_nfix; k++)
        pokew(g_fixat[k], g_laddr[g_fixlab[k] & 255]);
    // the variables that no dim gave a place
    for (int i = 0; i < g_nsym; i++)
        if (g_skind[i] == S_VAR && !g_saddr[i]) {
            int size = g_stype[i] == TY_BYTE ? 1 : g_stype[i] == TY_STR ? (g_scap[i] & 255) + 1 : 2;
            g_saddr[i] = alloc(size);
            memset(g_prog + g_saddr[i], 0, size);
        }
}

#endif

#ifdef SBC                              // (nothing runs in the compiler: what names these is left out)
int g_gm, g_cx, g_cy, g_snd;
void gtext(const char *s, int n) {}
void gmode(int m) {}
void gcls() {}
void gclose() {}
void gstmt(int c, int n) {}
void snd_poll() {}
int gfunc(int c, int a, int b) { return 0; }
int dfunc(int c) { return 0; }
int dtext(char *t) { return 0; }
void dstmt(int c) {}
void dclose() {}
#else
#include "sbgfx.h"
#include "sbdesk.h"
#endif

#ifndef RUN
// ---------------------------------------------------------------- the pictures' rows
// pixels mode, "row", ...: screen bytes (masked: a mask before each). A byte's pixels come one
// after the other, each with the bits of the byte's last pixel in its pen (pat), the byte so far
// moved one pixel up before it: no shift by a count and no call for a pixel (with bits_of() and
// hexval() for each, 0.34 ms a pixel: a game's sprites took a second to be read).
// (The pixel's loop keeps its numbers in run()'s own, hc ha hb hi, which are not on the stack:
// nothing runs yet.)
void rows(int masked)
{
    char pat[16];
    int mode = cnum(), per, all, n, k;
    if (mode < 0 || mode > 2)
        fail(E_ROW);
    per = mode == 0 ? 2 : mode == 1 ? 4 : 8;
    for (k = 0; k < 16; k++)
        pat[k] = mode == 2 ? k & 1 : mode == 1 ? (k & 1 ? 16 : 0) | (k & 2 ? 1 : 0)
                 : (k & 1 ? 64 : 0) | (k & 2 ? 4 : 0) | (k & 4 ? 16 : 0) | (k & 8 ? 1 : 0);
    all = pat[15];
    data_here();
    while (*ip == ',') {
        ip++;
        if (*ip != T_STR)
            fail(E_ROW);
        n = ip[1] & 255;
        char *r = ip + 2;
        ip += 2 + n;
        if (!n || (n & (per - 1)))
            fail(E_ROW);
        k = mode == 0 ? n >> 1 : mode == 1 ? n >> 2 : n >> 3;    // the row's bytes: room for all at once
        char *to = g_prog + alloc(masked ? k + k : k);
        while (n) {
            ha = hb = 0;                // the byte, its mask
            hi = per;
            do {
                hc = *r++;
                ha += ha;
                hb += hb;
                if (hc == '.' || hc == ' ')
                    hb |= all;
                else {
                    if (hc >= '0' && hc <= '9')
                        hc -= '0';
                    else {
                        hc = (hc | 32) - 'a' + 10;
                        if (hc < 10 || hc > 15)
                            fail(E_ROW);
                    }
                    ha |= pat[hc];
                }
            } while (--hi);
            n -= per;
            if (masked)
                *to++ = hb;
            *to++ = ha;
        }
    }
}

// ---------------------------------------------------------------- reading the program
// (Behind everything else in the source, and so in the last part, since plan item 196: the first
// part, which also carries the data's first values, had no room for what made the reading fast,
// and these are called once a line, a call into another part each: 0.2 ms.)
int g_rn, g_rp, g_rfd, g_reof;
long g_rgot;                            // bytes of the file read so far
#endif

int line_of(char *at)                   // the line that place is in
{
    char *p = g_prog;
    int l = 0;
    while (l + 1 < g_nline) {
        char *q = p;
        while (*q)
            q = tnext(q);
        if (q >= at)
            break;
        p = q + 1;
        l++;
    }
    return l;
}

int srcline(int l)                      // its number in its file
{
    int n = l + 1;
    for (int k = 0; k < g_ninc; k++) {
        if ((unsigned)l >= g_incat[k] + g_incn[k])
            n -= g_incn[k] - 1;         // (the included lines stood for one line, the include's)
        else if ((unsigned)l >= g_incat[k])
            return l - g_incat[k] + 1;  // (a line of the included file)
    }
    return n;
}

#ifndef RUN
int getline(char *to);                  // (behind load(): the two in one part)

void load(const char *file, int depth)
{
    char line[260];
    int fd = open(file, O_RDONLY, 0), src = 0;
    if (fd < 0)
        fail(depth ? E_NOFILE : E_READ);
    g_rfd = fd;
    g_rn = g_rp = g_reof = 0;
    g_rgot = 0;
    while (getline(line) >= 0) {
        g_line = g_nline;
        tokenise(line);
        if ((g_tok[0] & 255) == K_INCLUDE) {    // include "FILE": its lines here
            char name[64];
            if (depth || g_tok[1] != T_STR)
                fail(E_SYNTAX);
            vn = g_tok[2] & 255;
            vs = g_tok + 3;
            cstr(name);
            long at = g_rgot - (g_rn - g_rp);
            int eof = g_reof;
            if (g_ninc >= 8)
                fail(E_NEST);
            g_incat[g_ninc] = g_nline;
            load(name, 1);
            g_incn[g_ninc] = g_nline - g_incat[g_ninc];
            g_ninc++;
            g_rfd = fd;
            lseekl(fd, at);
            g_rgot = at;
            g_rn = g_rp = 0;
            g_reof = eof;
            continue;
        }
        if (g_tn > POOL - g_ptop)
            fail(E_LARGE);
        memcpy(g_prog + g_ptop, g_tok, g_tn);
        g_nline++;
        g_ptop += g_tn;
    }
    close(fd);
}

int getline(char *to)                   // a line of the file (255 characters), -1 at its end
{
    int n = 0, any = 0, k;
    for (;;) {
        if (g_rp >= g_rn) {
            g_rn = g_reof ? 0 : read(g_rfd, g_rb, 256);
            g_rp = 0;
            if (g_rn <= 0)
                break;
            g_rgot += g_rn;
        }
        any = 1;
        k = memrun(g_rb + g_rp, g_rn - g_rp, 32, 255);  // plain text: all there is of it at once
        if (k) {                                        // (a character at a time: 0.26 ms each)
            if (n + k > 255)
                fail(E_LONG);
            memcpy(to + n, g_rb + g_rp, k);
            n += k;
            g_rp += k;
            continue;
        }
        int c = g_rb[g_rp++] & 255;
        if (c == 26) {                  // (the end of a text, as the CPC marks it)
            g_rp = g_rn = 0;
            g_reof = 1;
            break;
        }
        if (c == '\n')
            break;
        if (c == '\r')
            continue;
        if (n >= 255)
            fail(E_LONG);
        to[n++] = c == '\t' ? ' ' : c;
    }
    to[n] = 0;
    return any ? n : -1;
}

#endif
int g_wait;                             // sb -w: the window it runs in closes with it, so it waits

#ifndef RUN
void kw_index()                         // before anything is read: no name yet, and the language's
{                                       // words by the sum of their first two letters and their last
    int k;                              // (g_kh, g_kx: 32 + 124 bytes of the 168 between g_tok and g_rb)
    for (k = 0; k < 32; k++)
        g_syh[k] = NONE;
    for (k = 0; k < 16; k++)
        g_lbh[k] = NONE;
    memset(g_kh, 255, 32);
    for (k = K_LAST - K_FIRST - 1; k >= 0; k--) {
        const char *w = g_kw[k];
        int c = (w[0] + w[1] + w[strlen(w) - 1]) & 31;
        g_kx[k] = g_kh[c];
        g_kh[c] = k;
    }
}

#endif

void ended()
{
    dclose();
#ifndef PC
    char c;
    if (!g_wait)
        return;
    outs("\n-- the program has ended: press a key --");
    flush();
    ttymode(0, 4);                      // (a key as it is pressed, not echoed; CTRL+C still ends)
    read(0, &c, 1);
    ttymode(0, COOKED);
    outs("\n");
    flush();
#endif
}

#ifndef RUN
void konsts()                           // the names that the language brings with it
{
    konst("true", -1);
    konst("false", 0);
    konst("key_up", 0); konst("key_right", 1); konst("key_down", 2); konst("key_left", 8);
    konst("key_copy", 9); konst("key_return", 18); konst("key_shift", 21); konst("key_ctrl", 23);
    konst("key_p", 27); konst("key_o", 34); konst("key_space", 47); konst("key_x", 63);
    konst("key_esc", 66); konst("key_q", 67); konst("key_a", 69); konst("key_z", 71);
    konst("joy_up", 1); konst("joy_down", 2); konst("joy_left", 4); konst("joy_right", 8);
    konst("joy_fire2", 16); konst("joy_fire", 32);
}
#endif

#ifndef NOMAIN
int main(int argc, char **argv)
{
    int check = argc > 2 && !strcmp(argv[1], "-c");
    g_wait = argc > 2 && !strcmp(argv[1], "-w");
    const char *file = argc > 1 ? argv[argc - 1] : 0;
    if (!file || (argc > 2 && !check && !g_wait)) {
        printf("usage: sb [-c | -w] FILE.SB   (runs a SuperBASIC program; -c: only says if it is in order;\n"
               "                               -w: waits for a key at its end)\n");
        return 2;
    }
    prec_init();
    kw_index();
#ifndef PC
    g_tty = isatty(1);
    stackguard();                       // (a stack that runs out ends the program, and says so)
#endif
    konsts();
    if (setjmp(g_jmp)) {
        flush();
        gclose();
        keys_end();
        if (g_runs)
            g_errline = line_of(ip);
        int n = srcline(g_errline);
        printf("%s%s in line %d\n", g_on ? "\n" : "", g_err >= 50 ? g_rmsg[g_err - 50] : g_cmsg[g_err], n);
        ended();
        return 1;
    }
    load(file, 0);
    g_mtop = g_dbase = g_ptop < 16 ? 16 : g_ptop;       // the data: behind the tokens
    char *p = g_prog;
    for (g_line = 0; g_line < g_nline; g_line++)        // what the declarations say, the bytes and
        p = declare(p) + 1;                             // the pictures: in the program's order
    link();
    if (check) {
        printf("%s: in order, %d lines, %u bytes as tokens, %u of data, %u free\n", file, g_nline, g_ptop,
               g_mtop - g_dbase, POOL - g_mtop);
        return 0;
    }
    g_runs = 1;
    g_t0 = jiffies();
    ip = g_prog;
    g_pend = g_prog + g_ptop;
    for (int k = 0; k < g_nsym; k++)
        g_fv[k] = g_skind[k] == S_VAR && g_stype[k] == TY_INT ? (unsigned)(g_prog + g_saddr[k]) : 0;
    g_fast = T_INT == 1 && T_VAR == 4 && T_LABEL == 5 && T_LABDEF == 6 && T_LE == 7 && T_GE == 8 && T_NE == 9
             && K_GOTO == 129 && K_GOSUB == 130 && K_RETURN == 131 && K_IF == 134 && K_THEN == 135 && K_ELSE == 136
             && K_WHILE == 139 && K_WEND == 140 && K_UNTIL == 142 && K_NEXT == 146 && K_ENDPROC == 200
             && S_ARR == 1 && S_CONST == 2 && TY_BYTE == 1 && TY_FIX == 2 && STACK == 48
             && g_prec[O_AND] == 3 && g_prec[O_OR] == 2 && g_prec['+'] == 7 && g_prec['*'] == 9 && g_prec['='] == 5;
    if (g_ptop)
        run(-1);
    flush();
#ifndef PC
    if (g_gm >= 0 && g_tty) {           // the picture stays until a key is pressed
        while (inkey())
            ;
        while (!inkey()) {
            if (g_snd)
                snd_poll();
            msleep(40);
        }
        g_wait = 0;                     // (and that was the key sb -w waits for: plan item 195)
    }
#endif
    gclose();
    keys_end();
    ended();
    return 0;
}
#endif
