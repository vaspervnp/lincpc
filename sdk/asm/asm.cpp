// asm.cpp - an assembler for the Z80 that runs on the CPC (plan item 251)
//
//      asm prog.asm                a program of LinCPC: prog
//      asm -b game.asm             the bytes alone, as `org` says: game.bin; -a: with an AMSDOS header, for the CPC's own use
//      -o NAME  the file's name    -p N  pages of memory of its own (4)    -l  a listing, prog.lst    -s  its labels, prog.sym
//      -g  prog.map, for the debugger cdb and for `where` (docs/SDK.md, section 9)
//      -D NAME[=N]  a label        -I DIR  one more place for include files
//
// The source is RASM's, as far as it goes here (docs/SDK.md, section 5): labels with or without ':', local ones .so, two
// statements on a line with ':' between, org equ = db dw ds align include incbin if ifdef ifndef ifused else elseif endif
// macro mend repeat rend assert. What tools/mklx.py builds on the PC from "crt0.asm" and "libc.asm" builds here too: the C
// library is then put in front as cc puts it (/usr/lib/libc.lib, of the package cc).
//
// Two readings of the source: the first finds what the labels are, the second writes. An address of the program is marked as
// such all the way through a sum (rel), so the words to relocate are known as they are written.
//
//      tools/lcc.py sdk/asm/asm.cpp -o ASM --pages 96
#include "../utils/out.h"
#ifndef __LINCPC__
#include "../../tests/asm/pc.h"
#endif
#pragma everypart blanks emit cmpi hash look
// (what every line goes through, in one part: a call from one part into another is 0.2 ms)
#pragma first line_do word hash look whole define low number item sign sum value emit2 emitb reg closes operand operands
#pragma first instruction eight far_ pair ld sums one_more bits cond jumps ports line_in bytes words reading

enum { NAME = 64, LINE = 250, NSRC = 9, FBUF = 256, NIF = 12, MAXERR = 12 };
#ifdef __LINCPC__
enum { HEAP = 15000 };
#define INC "/usr/include/"
#define LIBFILE "/usr/lib/libc.lib"
#else
enum { HEAP = 400000 };
const char *INC = getenv("ASMINC") ? getenv("ASMINC") : "sdk/include/", *LIBFILE = getenv("ASMLIB") ? getenv("ASMLIB") : "build/cc/disc/LIBC.LIB";
#endif

// ---- what there is ---------------------------------------------------------------------------------
enum { S_KEY = 1, S_MAC = 2, S_DEF = 4, S_REL = 8, S_VAR = 16, S_USED = 32, S_LIB = 64, S_SEEN = 128 };     // a name's flags (SEEN: in this reading)
struct Sym {
    Sym *next;
    unsigned val;                       // its value; a word's number; a macro's text, as bytes from g_heap
    unsigned char fl;
    char name[1];                       // small letters, as long as it is
};
Sym *g_tab[128];
char *g_heap, *g_hp, *g_top;            // names and macros grow up, the bodies of repeats come down from the end

struct Src {                            // where lines come from: a file, a macro's text, a repeat's
    char kind;                          // 'f', 'm', 'r'
    int fd;
    char *p, *end, *start;
    int left;                           // (a repeat: how many times more)
    int line, n, at;                    // (a file's buffer: its bytes, and where)
    long pos;                           // (a file: how much of it has been read)
    int id;                             // (a macro or a repeat: its number, for the labels @so)
    int arg;                            // (a macro: where its arguments are in g_args; a repeat: how many bytes it holds)
    int no;                             // (a file: its number in the map)
    char sys;                           // (lincpc.inc: its names are the system's)
    char name[NAME];
};
Src g_src[NSRC];
int g_sys;                              // lincpc.inc has been read: once is enough, it has only names in it
char g_fb[4][FBUF];                     // (four files, one in the other)
int g_ns, g_nf;
char g_args[600];
int g_an;
char g_line[LINE + 2];

int g_pass, g_err;
unsigned g_pc, g_org, g_min;            // the place; the first one
int g_rel;                              // the program is relocated: its labels are addresses of it
int g_raw, g_ams;                       // -b, -a
int g_started;                          // a byte has been written (an org after it fills up)
char g_scope[40];                       // the last label that is not local
int g_if[NIF], g_ni;                    // 1 read, 0 passed over until an else, 2 passed over to the end
int g_id;                               // (macros and repeats so far)
const char *g_path;
char g_out[64];
int g_fd = -1;
char g_ob[256];
int g_on;
unsigned g_size;                        // bytes written by the program itself
int g_rfd = -1, g_rn;                   // the places to relocate, in a file of their own
unsigned short g_rb[64];
unsigned g_nrel;
int g_uses, g_libn;                     // the C library is used; the bytes of its code
unsigned g_lrel, g_lmain, g_lstart;     // its places to relocate, the call of main in it, where its code is in the file
int g_list = -1, g_syms;
int g_map = -1, g_files, g_mn;          // the map, the files named in it
int g_mline, g_mfile;                   // the last line that it has
char g_mb[100];
char g_lb[8];                           // (the listing: a line's first bytes)
int g_ln;
unsigned g_lpc;
char g_inc[3][40];
int g_ninc;
int g_pages = 4;
unsigned g_entry;                       // where it begins: the label start

// ---- words that it knows ---------------------------------------------------------------------------
enum {
    W_LD = 1, W_ADD, W_ADC, W_SUB, W_SBC, W_AND, W_XOR, W_OR, W_CP, W_INC, W_DEC,
    W_RLC, W_RRC, W_RL, W_RR, W_SLA, W_SRA, W_SLL, W_SRL, W_BIT, W_RES, W_SET,
    W_JP, W_JR, W_DJNZ, W_CALL, W_RET, W_RST, W_PUSH, W_POP, W_EX, W_IN, W_OUT, W_IM,
    W_ONE = 40,                         // (from here on a byte of no numbers, 40 + its place in g_one)
    W_ED = 64,                          // (and here ED and a byte, in g_ed)
    W_DIR = 90,
    W_ORG = 90, W_EQU, W_DB, W_DW, W_DS, W_ALIGN, W_INCLUDE, W_INCBIN, W_IF, W_IFDEF, W_IFNDEF, W_IFUSED, W_IFNUSED, W_ELSE, W_ELSEIF, W_ENDIF,
    W_MACRO, W_MEND, W_REPEAT, W_REND, W_ASSERT, W_END, W_STR, W_NOTHING, W_LET
};
const char g_words[] =
    "ld\0\1add\0\2adc\0\3sub\0\4sbc\0\5and\0\6xor\0\7or\0\10cp\0\11inc\0\12dec\0\13rlc\0\14rrc\0\15rl\0\16rr\0\17sla\0\20sra\0\21"
    "sll\0\22srl\0\23bit\0\24res\0\25set\0\26jp\0\27jr\0\30djnz\0\31call\0\32ret\0\33rst\0\34push\0\35pop\0\36ex\0\37in\0\40out\0\41im\0\42"
    "sl1\0\22"
    "nop\0\50halt\0\51di\0\52ei\0\53exx\0\54daa\0\55cpl\0\56scf\0\57ccf\0\60rla\0\61rra\0\62rlca\0\63rrca\0\64"
    "neg\0\100reti\0\101retn\0\102ldi\0\103ldir\0\104ldd\0\105lddr\0\106cpi\0\107cpir\0\110cpd\0\111cpdr\0\112ini\0\113inir\0\114ind\0\115"
    "indr\0\116outi\0\117otir\0\120outd\0\121otdr\0\122rrd\0\123rld\0\124"
    "org\0\132equ\0\133db\0\134defb\0\134dm\0\134defm\0\134dw\0\135defw\0\135ds\0\136defs\0\136rmem\0\136align\0\137"
    "include\0\140read\0\140incbin\0\141if\0\142ifdef\0\143ifndef\0\144ifused\0\145ifnused\0\146else\0\147elseif\0\150endif\0\151"
    "macro\0\152mend\0\153endm\0\153repeat\0\154rend\0\155assert\0\156end\0\157str\0\160nolist\0\161list\0\161limit\0\161"
    "let\0\162\0";
const char g_one[13] = {0x00, 0x76, 0xF3, 0xFB, 0xD9, 0x27, 0x2F, 0x37, 0x3F, 0x17, 0x1F, 0x07, 0x0F};
const char g_ed[21] = {0x44, 0x4D, 0x45, 0xA0, 0xB0, 0xA8, 0xB8, 0xA1, 0xB1, 0xA9, 0xB9, 0xA2, 0xB2, 0xAA, 0xBA, 0xA3, 0xB3, 0xAB, 0xBB, 0x67, 0x6F};

// ---- what is wrong ---------------------------------------------------------------------------------
void error(const char *why, const char *what)
{
    Src *s = g_src + g_ns - 1;
    int k = g_ns;
    if (g_err >= MAXERR)
        return;
    while (k > 1 && s->kind != 'f')     // (in a macro: the line of the file that it is used in)
        s--, k--;
    o_fd = 2;
    if (k > 0) {
        o_text(s->name);
        o_text(":");
        o_int(s->line);
        o_text(": ");
    } else
        o_text("asm: ");
    o_text(why);
    if (what) {
        o_text(" ");
        o_text(what);
    }
    o_text("\n");
    o_flush();
    o_fd = 1;
    if (++g_err == MAXERR) {
        o_fd = 2;
        o_text("asm: too many mistakes: it stops here\n");
        o_flush();
    }
}

// ---- names -----------------------------------------------------------------------------------------
int low(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

const char g_kind[128] = {              // 1 begins a name, 2 a digit: both go on in one
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 0, 0, 0, 0,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 1,
    0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0
};
char g_w[44];                           // the word just read, in small letters
int g_wn;
char *g_p;                              // where the line is read

void blanks()
{
    while (*g_p == ' ' || *g_p == '\t')
        g_p++;
}

#ifdef __LINCPC__
#include "wordb.h"
#pragma behind word word_code
int desk_call(int address, ...);
int word()                              // a name at g_p, into g_w: its length, 0: none
{
    int n = desk_call((int)word_code, g_p, g_w);
    g_p += n;
    return g_wn = n > 40 ? 40 : n;
}
#else
int word()
{
    char *p = g_p, *w = g_w;
    int c = *p & 255, n = 0;
    if (c > 127 || g_kind[c] != 1)
        return g_wn = 0;
    while (c < 128 && g_kind[c]) {
        if (n < 40) {
            if (c >= 'A' && c <= 'Z')
                c += 32;
            *w++ = c;
            n++;
        }
        c = *++p & 255;
    }
    *w = 0;
    g_p = p;
    return g_wn = n;
}
#endif

int hash(const char *s, int n) { return (memsum(s, n) ^ n) & 127; }

Sym *look(const char *s, int n)
{
    Sym *y = g_tab[hash(s, n)];
    for (; y; y = y->next)
        if (y->name[0] == *s && !memcmp(y->name, s, n + 1))
            return y;
    return 0;
}

Sym *add(const char *s, int n)
{
    int h = hash(s, n), size = sizeof(Sym) + n;
#ifndef __LINCPC__
    size = (size + 7) & ~7;
#endif
    Sym *y = (Sym *)g_hp;
    if (g_hp + size > g_top) {
        if (g_err < MAXERR) {
            error("no memory for more names", 0);
            g_err = MAXERR;
        }
        return 0;
    }
    g_hp += size;
    y->next = g_tab[h];
    g_tab[h] = y;
    y->val = 0;
    y->fl = 0;
    memcpy(y->name, s, n + 1);
    return y;
}

char g_full[84];                        // a local label with what it belongs to: ".so" is "main.so", "@so" in a macro "@12so"

int whole()                             // of g_w into g_full: its length
{
    int n = 0;
    if (g_w[0] == '.') {
        strcpy(g_full, g_scope);
        n = strlen(g_full);
    } else if (g_w[0] == '@') {
        int k = g_ns - 1;
        while (k > 0 && g_src[k].kind == 'f')
            k--;
        g_full[0] = '@';
        itoa(g_src[k].id, g_full + 1);
        n = strlen(g_full);
        strcpy(g_full + n, g_w + 1);
        return n + g_wn - 1;
    }
    strcpy(g_full + n, g_w);
    return n + g_wn;
}

void define(unsigned v, int rel, int var)       // the label g_w
{
    int n = whole();
    Sym *y = look(g_full, n);
    if (!y)
        y = add(g_full, n);
    if (!y)
        return;
    if (y->fl & (S_KEY | S_MAC))
        error("this is a word of the assembler's:", g_full);
    else if (y->fl & S_DEF && !var && !(y->fl & S_VAR)) {
        if (g_pass == 1 || y->fl & S_LIB)
            error("this label is there twice:", g_full);
        else if (y->val != v)
            error("a label that is somewhere else the second time:", g_full);
    }
    y->val = v;
    y->fl = y->fl & (S_USED | S_LIB) | S_DEF | S_SEEN | (rel ? S_REL : 0) | (var ? S_VAR : 0) | (g_ns && g_src[g_ns - 1].sys ? S_LIB : 0);
}

// ---- sums ------------------------------------------------------------------------------------------
int x_rel;                              // how many addresses of the program the value has in it: 0 a number, 1 an address
int x_open;                             // something in it is not known (yet)

int cmpi(const char *p, const char *q)  // the word q (small letters) stands at p
{
    while (*q)
        if (low(*p++) != *q++)
            return 0;
    return (*p & 255) > 127 || !g_kind[*p & 127];
}

unsigned number(int base)               // digits at g_p
{
    unsigned v = 0;
    int n = 0, d;
    for (;; g_p++, n++) {
        d = low(*g_p);
        d = d >= '0' && d <= '9' ? d - '0' : d >= 'a' && d <= 'f' ? d - 87 : 99;
        if (d >= base)
            break;
        v = v * base + d;
    }
    if (!n)
        error("a number is missing", 0);
    return v;
}

unsigned sum(int level);

unsigned item()
{
    unsigned v;
    int c, n;
    blanks();
    c = *g_p & 255;
    x_rel = 0;
    if (stackroom() < 200) {            // (a bracket in a bracket in a bracket)
        error("the sum goes too deep", 0);
        while (*g_p)
            g_p++;
        return 0;
    }
    if (c >= '0' && c <= '9') {
        if (c == '0' && low(g_p[1]) == 'x') {
            g_p += 2;
            return number(16);
        }
        char *q = g_p;
        while ((low(*q) >= 'a' && low(*q) <= 'f') || (*q >= '0' && *q <= '9'))
            q++;
        if (low(*q) == 'h') {           // (0FFh)
            v = number(16);
            g_p++;
            return v;
        }
        return number(10);
    }
    if (c == '#' || c == '&') {
        g_p++;
        return number(16);
    }
    if (c == '%') {
        g_p++;
        return number(2);
    }
    if (c == '$') {
        g_p++;
        if ((*g_p >= '0' && *g_p <= '9') || (low(*g_p) >= 'a' && low(*g_p) <= 'f'))
            return number(16);
        x_rel = g_rel;
        return g_lpc;
    }
    if (c == '\'' || c == '"') {
        v = g_p[1] & 255;
        if (!v || g_p[2] != c)
            error("one letter is meant here", 0);
        g_p += v ? g_p[2] ? 3 : 2 : 1;
        return v;
    }
    if (c == '(' || c == '[') {
        g_p++;
        v = sum(0);
        blanks();
        if (*g_p == (c == '(' ? ')' : ']'))
            g_p++;
        else
            error("a bracket is not closed", 0);
        return v;
    }
    if (c == '-' || c == '+' || c == '~' || c == '!') {
        g_p++;
        v = item();
        if (c == '-') {
            x_rel = -x_rel;
            return -v;
        }
        if (c != '+' && x_rel)
            x_rel = 9;
        return c == '~' ? ~v : c == '!' ? !v : v;
    }
    if (word()) {
        if (g_wn == 2 && *g_p == '(' && (g_w[0] == 'h' && g_w[1] == 'i' || g_w[0] == 'l' && g_w[1] == 'o')) {
            n = g_w[0] == 'h';          // hi(x), lo(x)
            v = item();
            if (x_rel)
                x_rel = 9;              // (half an address cannot be relocated)
            return n ? v >> 8 : v & 255;
        }
        n = whole();
        Sym *y = look(g_full, n);
        if (!y)
            y = add(g_full, n);
        if (!y)
            return 0;
        if (y->fl & (S_KEY | S_MAC)) {
            error("not a value:", g_full);
            return 0;
        }
        y->fl |= S_USED;
        if (!(y->fl & S_DEF)) {
            x_open = 1;
            if (g_pass == 2)
                error("no such label:", g_full);
            return 0;
        }
        x_rel = y->fl & S_REL ? 1 : 0;
        return y->val;
    }
    error("a value is missing", 0);
    if (*g_p)
        g_p++;
    return 0;
}

// The signs by how they bind, as in C and in RASM: 1 ||, 2 &&, 3 |, 4 ^, 5 &, 7 == != < >, 8 << >>, 9 + -, 10 * / %.
// What is at g_p, 0: none
int sign(int *long_)
{
    int c = *g_p, d;
    if (!c || c == ')' || c == ',')
        return 0;
    d = g_p[1];
    *long_ = 1;
    switch (c) {
    case '+': case '-':
        return 9;
    case '*': case '/': case '%':
        return 10;
    case '<': case '>':
        if (d == c) {
            *long_ = 2;
            return 8;
        }
        if (d == '=' || d == '>')
            *long_ = 2;
        return 7;
    case '=': case '!':
        if (d == '=')
            *long_ = 2;
        else if (c == '!')
            return 0;
        return 7;
    case '|': case '&':
        if (d == c) {
            *long_ = 2;
            return c == '|' ? 1 : 2;
        }
        return c == '|' ? 3 : 5;
    case '^':
        return 4;
    }
    return 0;
}

unsigned sum(int level)                 // all that binds as tightly as `level`
{
    unsigned a = item(), b;
    int r, k, n, c, d;
    for (;;) {
        blanks();
        k = sign(&n);
        if (!k || k < level)
            return a;
        c = *g_p;
        d = n > 1 ? g_p[1] : 0;
        g_p += n;
        r = x_rel;
        b = sum(k + 1);
        if (c == '+') {
            a += b;
            x_rel += r;
            continue;
        }
        if (c == '-') {
            a -= b;
            x_rel = r - x_rel;
            continue;
        }
        if (k == 7 && r == x_rel)       // (two addresses may be held against each other)
            r = x_rel = 0;
        if (r || x_rel)
            r = 9;
        if (c == '*')
            a *= b;
        else if (c == '/' || c == '%') {
            if (!b) {
                if (!x_open)
                    error("a division by 0", 0);
                b = 1;
            }
            a = c == '/' ? a / b : a % b;
        } else if (c == '|')
            a = d ? a || b : a | b;
        else if (c == '&')
            a = d ? a && b : a & b;
        else if (c == '^')
            a ^= b;
        else if (c == '=')
            a = a == b;
        else if (c == '!')
            a = a != b;
        else if (c == '<')
            a = d == '<' ? b > 15 ? 0 : a << b : d == '>' ? a != b : d == '=' ? a <= b : a < b;
        else
            a = d == '>' ? b > 15 ? 0 : a >> b : d == '=' ? a >= b : a > b;
#ifndef __LINCPC__
        a &= 0xFFFF;
#endif
        x_rel = r;
    }
}

unsigned value()
{
    x_open = 0;
    return sum(0) & 0xFFFF;
}

unsigned plain(const char *what)        // a number that has to be known in the first reading too
{
    unsigned v = value();
    if (x_open && g_pass == 1)
        error("it has to be known before it is used:", what);
    return v;
}

// ---- bytes out -------------------------------------------------------------------------------------
void o_out()
{
    if (g_on && write(g_fd, g_ob, g_on) != g_on && g_err < MAXERR) {
        error("cannot write", g_out);
        g_err = MAXERR;
    }
    g_on = 0;
}

void emit(int b)
{
    if (g_pass == 2) {
        if (g_ln < 8)
            g_lb[g_ln] = b;
        g_ln++;
        g_ob[g_on++] = b;
        if (g_on == 256)
            o_out();
    }
    g_pc++;
    g_started = 1;
}

void emit2(unsigned v, int rel)         // a word, which may be an address
{
    if (g_pass == 2 && rel) {
        if (rel != 1)
            error("not a sum that can be relocated", 0);
        else {
            g_rb[g_rn++] = g_pc;
            g_nrel++;
            if (g_rn == 64) {
                write(g_rfd, (char *)g_rb, 128);
                g_rn = 0;
            }
        }
    }
    emit(v);
    emit(v >> 8);
}

void emitb(unsigned v, int rel)         // a number of one byte: -128 to 255
{
    if (g_pass == 2) {
        if (rel)
            error("half an address cannot be relocated", 0);
        else if (v > 255 && v < 0xFF80)
            error("a number that does not fit in a byte", 0);
    }
    emit(v);
}

// ---- the map for cdb ------------------------------------------------------------------------------
void map_row(int kind, int at, const char *a, int n)    // "l 0084 0 7", "f 007F name", "F name": at -1, n -1: not there
{
    int k;
    if (g_mn > 46) {
        write(g_map, g_mb, g_mn);
        g_mn = 0;
    }
    g_mb[g_mn++] = kind;
    if (kind != 'F') {
        g_mb[g_mn++] = ' ';
        for (k = 12; k >= 0; k -= 4)
            g_mb[g_mn++] = "0123456789ABCDEF"[(unsigned)at >> k & 15];
    }
    if (a) {
        g_mb[g_mn++] = ' ';
        for (k = 0; a[k] && k < 40; k++)
            g_mb[g_mn++] = a[k];
    }
    if (n >= 0) {
        g_mb[g_mn++] = ' ';
        itoa(n, g_mb + g_mn);
        g_mn += strlen(g_mb + g_mn);
    }
    g_mb[g_mn++] = '\n';
}

void map_line(unsigned at)              // bytes came out of this line of a file (a macro's: of the line that used it)
{
    Src *s = g_src + g_ns - 1;
    char t[6];
    while (s > g_src && s->kind != 'f')
        s--;
    if (g_ns && (s->line != g_mline || s->no != g_mfile)) {
        g_mline = s->line;
        g_mfile = s->no;
        itoa(s->no, t);
        map_row('l', at, t, s->line);
    }
}

void map_end()
{
    if (!g_uses)                        // (where cdb stops first)
        map_row('f', g_entry, "main", -1);
    for (int h = 0; h < 128; h++)
        for (Sym *y = g_tab[h]; y; y = y->next)
            if (y->fl & S_DEF && y->fl & S_REL && !strchr(y->name, '.') && y->name[0] != '@')
                map_row('f', y->val, y->name + (y->name[0] == '_'), -1);
    map_row('e', g_pc, 0, -1);
    write(g_map, g_mb, g_mn);
    close(g_map);
}

// ---- lines in --------------------------------------------------------------------------------------
// A process has eight files open at the most, so a file is closed while another one that it includes is read.
void file_back(Src *s)
{
    s->fd = open(s->name, O_RDONLY, 0);
    if (s->fd >= 0)
        lseekl(s->fd, s->pos);
}

int file_in(const char *name)           // one more file: 1
{
    char p[100];
    int fd = -1;
    Src *was = 0;
    for (int k = g_ns - 1; k >= 0 && !was; k--)
        if (g_src[k].kind == 'f')
            was = g_src + k;
    Src *s = g_src + g_ns;
    if (g_ns == NSRC || g_nf == 4) {
        error("too many files, one in the other", 0);
        return 0;
    }
    if (was)
        close(was->fd);
    if (was && name[0] != '/') {        // beside the file that names it
        strcpy(p, was->name);
        int n = strlen(p);
        while (n && p[n - 1] != '/')
            n--;
        strcpy(p + n, name);
        fd = open(p, O_RDONLY, 0);
    }
    for (int k = 0; k < g_ninc && fd < 0; k++) {
        strcpy(p, g_inc[k]);
        strcat(p, "/");
        strcat(p, name);
        fd = open(p, O_RDONLY, 0);
    }
    if (fd < 0) {
        strcpy(p, name);
        fd = open(p, O_RDONLY, 0);
    }
    if (fd < 0 && g_ns) {
        strcpy(p, INC);
        strcat(p, name);
        fd = open(p, O_RDONLY, 0);
    }
    if (fd < 0 || strlen(p) >= NAME) {
        error(fd < 0 ? "cannot read" : "too long a name:", fd < 0 ? name : p);
        if (fd >= 0)
            close(fd);
        if (was)
            file_back(was);
        return 0;
    }
    memset((char *)s, 0, sizeof(Src));
    s->kind = 'f';
    s->fd = fd;
    strcpy(s->name, p);
    if (g_map >= 0 && g_pass == 2 && !g_err) {
        s->no = g_files++;
        map_row('F', 0, p, -1);
    }
    g_ns++;
    g_nf++;
    return 1;
}

int line_in()                           // the next line into g_line: 0, there is none
{
    for (;;) {
        Src *s = g_src + g_ns - 1;
        char *q = g_line, *e = g_line + LINE;
        int c;
        if (!g_ns)
            return 0;
        s->line++;
        if (s->kind == 'f') {
            char *b = g_fb[g_nf - 1];
            int any = 0;
            for (;;) {
                if (s->at == s->n) {
                    s->n = read(s->fd, b, FBUF);
                    s->at = 0;
                    s->pos += s->n;
                    if (s->n <= 0) {
                        s->n = 0;
                        break;
                    }
                }
                any = 1;
                char *f = b + s->at, *z = memchr(f, '\n', s->n - s->at);
                int k = z ? z - f : s->n - s->at;
                if (q + k > e) {
                    error("the line is too long", 0);
                    q = g_line;
                }
                memcpy(q, f, k);
                q += k;
                s->at += k;
                if (z) {
                    s->at++;
                    break;
                }
            }
            if (q > g_line && q[-1] == '\r')
                q--;
            if (*g_line == 0x1A && any)         // (the end of a text of CP/M)
                q = g_line;
            *q = 0;
            if (any)
                return 1;
            close(s->fd);
            g_ns--;
            g_nf--;
            while (--s >= g_src)
                if (s->kind == 'f') {
                    file_back(s);
                    break;
                }
            continue;
        }
        if (s->p >= s->end) {           // a text in memory has ended
            if (s->kind == 'r' && --s->left > 0) {
                s->p = s->start;
                s->id = ++g_id;
                continue;
            }
            if (s->kind == 'r')
                g_top = s->start + s->arg;      // (its room back)
            else
                g_an = s->arg;
            g_ns--;
            continue;
        }
        while (s->p < s->end && (c = *s->p++) != '\n') {
            if (c == '{' && s->kind == 'm') {   // a macro's argument: the k-th
                int k = *s->p - 1;
                char *a = g_args + s->arg;
                s->p += 2;
                while (k-- > 0)
                    a += strlen(a) + 1;
                while (*a && q < e)
                    *q++ = *a++;
            } else if (q < e)
                *q++ = c;
        }
        *q = 0;
        return 1;
    }
}

// ---- an instruction's parts ------------------------------------------------------------------------
enum { O_NONE, O_R8, O_HLI, O_IXD, O_X8, O_R16, O_IND, O_CI, O_IMM, O_MEM, O_CC, O_AFP, O_IR };
struct Op {
    int k;                              // which of these
    int r;                              // R8: 0-7 (b c d e h l - a); R16, IND: 0-3 bc de hl sp, 4 af, 5 ix, 6 iy; IXD: 5, 6; X8: 4 high, 5 low
    int x;                              // X8, IXD: 0xDD or 0xFD
    unsigned v;
    int rel;
};
Op g_o[3];
int g_no;

int reg(const char *w, int n, Op *o)    // a register's name: what it is as an operand
{
    int a = w[0], b = n > 1 ? w[1] : 0;
    o->x = 0;
    if (n == 1) {
        const char *q = "bcdehl.a", *f = strchr(q, a);
        if (f && a != '.') {
            o->k = O_R8;
            o->r = f - q;
            return 1;
        }
        if (a == 'i' || a == 'r') {
            o->k = O_IR;
            o->r = a == 'r';
            return 1;
        }
        if (a == 'z' || a == 'p' || a == 'm') {
            o->k = O_CC;
            o->r = a == 'z' ? 1 : a == 'p' ? 6 : 7;
            return 1;
        }
        return 0;
    }
    if (n == 2) {
        int r = a == 'b' && b == 'c' ? 0 : a == 'd' && b == 'e' ? 1 : a == 'h' && b == 'l' ? 2 : a == 's' && b == 'p' ? 3 : a == 'a' && b == 'f' ? 4
                : a == 'i' && b == 'x' ? 5 : a == 'i' && b == 'y' ? 6 : -1;
        if (r >= 0) {
            o->k = O_R16;
            o->r = r;
            if (r == 4 && *g_p == '\'') {
                g_p++;
                o->k = O_AFP;
            }
            return 1;
        }
        r = a == 'n' && b == 'z' ? 0 : a == 'n' && b == 'c' ? 2 : a == 'p' && b == 'o' ? 4 : a == 'p' && b == 'e' ? 5 : -1;
        if (r >= 0) {
            o->k = O_CC;
            o->r = r;
            return 1;
        }
    }
    if ((n == 3 && a == 'i' && (b == 'x' || b == 'y') && (w[2] == 'h' || w[2] == 'l')) || (n == 2 && (a == 'x' || a == 'y') && (b == 'h' || b == 'l'))) {
        o->k = O_X8;                    // ixh, ixl (and xh, xl, as Maxam has them)
        o->x = (n == 3 ? b : a) == 'x' ? 0xDD : 0xFD;
        o->r = w[n - 1] == 'h' ? 4 : 5;
        return 1;
    }
    return 0;
}

int closes(char *p)                     // the bracket at p is closed at the operand's end: it means "what is at"
{
    int deep = 0, c;
    for (; (c = *p); p++) {
        if (c == '(')
            deep++;
        else if (c == ')' && !--deep)
            break;
        else if ((c == '"' || c == '\'') && p[1] && p[2] == c)
            p += 2;
    }
    if (!c)
        return 0;
    p++;
    while (*p == ' ' || *p == '\t')
        p++;
    return !*p || *p == ',' || *p == ':' || *p == ';';
}

int operand(Op *o)                      // 1, 0: there is none
{
    blanks();
    o->k = O_NONE;
    o->rel = 0;
    int c = *g_p;
    if (!c || c == ';' || c == ':')
        return 0;
    if (c == '(' && closes(g_p)) {
        char *q = g_p++;
        blanks();
        char *w = g_p;
        if (word()) {
            int n = reg(g_w, g_wn, o);
            blanks();
            if (n && o->k == O_R16 && o->r > 4) {       // (ix), (ix+5), (iy-2)
                o->k = O_IXD;
                o->x = o->r == 5 ? 0xDD : 0xFD;
                o->v = 0;
                if (*g_p == '+' || *g_p == '-') {
                    o->v = value();
                    if (g_pass == 2 && (x_rel || o->v > 127 && o->v < 0xFF80))
                        error("-128 to 127 is meant here", 0);
                }
                blanks();
                g_p++;
                return 1;
            }
            if (n && *g_p == ')') {
                g_p++;
                if (o->k == O_R16 && o->r < 4) {
                    o->k = o->r == 2 ? O_HLI : O_IND;
                    o->r = o->r == 2 ? 6 : o->r;
                    return 1;
                }
                if (o->k == O_R8 && o->r == 1) {
                    o->k = O_CI;
                    return 1;
                }
                error("not a place in memory", 0);
                return 1;
            }
            g_p = w;
        }
        g_p = q + 1;
        o->v = value();
        o->rel = x_rel;
        o->k = O_MEM;
        blanks();
        if (*g_p == ')')
            g_p++;
        return 1;
    }
    if (c < 128 && g_kind[c] == 1) {
        char *w = g_p;
        if (word() && g_wn < 4 && reg(g_w, g_wn, o))
            return 1;
        g_p = w;
    }
    o->k = O_IMM;
    o->v = value();
    o->rel = x_rel;
    return 1;
}

void operands()
{
    g_no = 0;
    g_o[0].k = g_o[1].k = g_o[2].k = O_NONE;
    if (!operand(g_o))
        return;
    g_no = 1;
    for (;;) {
        blanks();
        if (*g_p != ',')
            return;
        g_p++;
        if (g_no == 3 || !operand(g_o + g_no)) {
            error("something is missing behind the comma", 0);
            return;
        }
        g_no++;
    }
}

int g_bad;

int eight(Op *o)                        // an operand of eight bits that goes into an instruction as 0-7: that, -1. Its prefix goes out
{
    if (o->k == O_R8)
        return o->r;
    if (o->k == O_HLI)
        return 6;
    if (o->k == O_X8) {
        emit(o->x);
        return o->r;
    }
    if (o->k == O_IXD) {
        emit(o->x);
        return 6;
    }
    return -1;
}

void far_(Op *o)                        // the d of (ix+d), behind the instruction
{
    if (o->k == O_IXD)
        emit(o->v);
}

int pair(Op *o, int top)                // bc de hl sp (or af, for push): 0-3, -1. ix and iy are hl with a prefix
{
    if (o->k != O_R16)
        return -1;
    if (o->r > 4) {
        emit(o->r == 5 ? 0xDD : 0xFD);
        return 2;
    }
    if (o->r == top)
        return 3;
    return o->r < 3 ? o->r : -1;
}

void ld()
{
    Op *d = g_o, *s = g_o + 1;
    int a, b;
    if (g_no != 2) {
        g_bad = 1;
        return;
    }
    if (d->k == O_R8 || d->k == O_HLI || d->k == O_X8 || d->k == O_IXD) {
        if (s->k == O_IMM) {
            a = eight(d);
            emit(6 | a << 3);
            far_(d);
            emitb(s->v, s->rel);
            return;
        }
        if (s->k == O_R8 || s->k == O_HLI || s->k == O_X8 || s->k == O_IXD) {
            int m = (d->k == O_HLI || d->k == O_IXD) + (s->k == O_HLI || s->k == O_IXD);
            // (not two places of memory, not ixh with (hl) or h or iyl)
            if (m == 2 || d->k == O_X8 && (m || s->k == O_X8 && s->x != d->x || s->k == O_R8 && (s->r == 4 || s->r == 5))
                || s->k == O_X8 && (m || d->k == O_R8 && (d->r == 4 || d->r == 5))) {
                g_bad = 1;
                return;
            }
            a = eight(d);
            b = d->k == O_X8 && s->k == O_X8 ? s->r : eight(s);
            emit(0x40 | a << 3 | b);
            far_(d);
            far_(s);
            return;
        }
        if (d->k == O_R8 && d->r == 7) {        // ld a,
            if (s->k == O_IND && s->r < 2)
                emit(0x0A | s->r << 4);
            else if (s->k == O_MEM) {
                emit(0x3A);
                emit2(s->v, s->rel);
            } else if (s->k == O_IR) {
                emit(0xED);
                emit(s->r ? 0x5F : 0x57);
            } else
                g_bad = 1;
            return;
        }
        g_bad = 1;
        return;
    }
    if (s->k == O_R8 && s->r == 7) {            // ,a
        if (d->k == O_IND && d->r < 2) {
            emit(2 | d->r << 4);
            return;
        }
        if (d->k == O_MEM) {
            emit(0x32);
            emit2(d->v, d->rel);
            return;
        }
        if (d->k == O_IR) {
            emit(0xED);
            emit(d->r ? 0x4F : 0x47);
            return;
        }
    }
    if (d->k == O_R16 && d->r != 4) {
        if (d->r == 3 && s->k == O_R16 && (s->r == 2 || s->r > 4)) {    // ld sp,hl
            pair(s, 3);
            emit(0xF9);
            return;
        }
        if (s->k == O_IMM) {
            a = pair(d, 3);
            emit(1 | a << 4);
            emit2(s->v, s->rel);
            return;
        }
        if (s->k == O_MEM) {
            if (d->r == 2 || d->r > 4) {
                pair(d, 3);
                emit(0x2A);
            } else {
                emit(0xED);
                emit(0x4B | d->r << 4);
            }
            emit2(s->v, s->rel);
            return;
        }
    }
    if (d->k == O_MEM && s->k == O_R16 && s->r != 4) {
        if (s->r == 2 || s->r > 4) {
            pair(s, 3);
            emit(0x22);
        } else {
            emit(0xED);
            emit(0x43 | s->r << 4);
        }
        emit2(d->v, d->rel);
        return;
    }
    g_bad = 1;
}

void sums(int w)                        // add adc sub sbc and xor or cp
{
    Op *d = g_o, *s = g_o + 1;
    int a;
    const char *order = "\0\1\2\3\4\5\6\7";     // (add adc sub sbc and xor or cp, as the chip has them)
    if (g_no == 2 && d->k == O_R16 && w != W_SUB && w < W_AND) {        // add hl,bc
        if (w == W_ADD) {
            if (d->r != 2 && d->r < 5 || s->k != O_R16 || s->r == 4 || (s->r == 2 || s->r > 4) && s->r != d->r) {
                g_bad = 1;
                return;
            }
            pair(d, 3);
            emit(9 | (s->r == d->r ? 2 : s->r) << 4);
            return;
        }
        if (d->r != 2 || s->k != O_R16 || s->r > 3) {
            g_bad = 1;
            return;
        }
        emit(0xED);
        emit((w == W_ADC ? 0x4A : 0x42) | s->r << 4);
        return;
    }
    if (g_no == 2 && d->k == O_R8 && d->r == 7)
        d = s;                          // (add a,b; sub a,b)
    else if (g_no != 1) {
        g_bad = 1;
        return;
    }
    w = order[w - W_ADD];
    if (d->k == O_IMM) {
        emit(0xC6 | w << 3);
        emitb(d->v, d->rel);
        return;
    }
    a = eight(d);
    if (a < 0) {
        g_bad = 1;
        return;
    }
    emit(0x80 | w << 3 | a);
    far_(d);
}

void one_more(int w)                    // inc, dec
{
    Op *d = g_o;
    int a;
    if (g_no != 1) {
        g_bad = 1;
        return;
    }
    if (d->k == O_R16) {
        a = pair(d, 3);
        if (a < 0)
            g_bad = 1;
        else
            emit((w == W_INC ? 3 : 0x0B) | a << 4);
        return;
    }
    a = eight(d);
    if (a < 0)
        g_bad = 1;
    else {
        emit((w == W_INC ? 4 : 5) | a << 3);
        far_(d);
    }
}

void bits(int w)                        // rlc to srl, bit, res, set
{
    Op *d = g_o;
    int code = (w - W_RLC) << 3, a, more = 0;
    if (w >= W_BIT) {
        if (d->k != O_IMM || g_pass == 2 && d->v > 7 || d->rel) {
            g_bad = 1;
            return;
        }
        code = (w - W_BIT + 1) << 6 | (d->v & 7) << 3;
        d++;
        more = 1;
    }
    if (d->k == O_IXD) {                // (the place comes before the code; "set 0,(ix+1),b" puts it in b as well)
        Op *t = d + 1;
        a = 6;
        if (g_no > more + 1) {
            if (t->k != O_R8 || w == W_BIT) {
                g_bad = 1;
                return;
            }
            a = t->r;
        }
        emit(d->x);
        emit(0xCB);
        emit(d->v);
        emit(code | a);
        return;
    }
    if (g_no != more + 1 || d->k != O_R8 && d->k != O_HLI) {
        g_bad = 1;
        return;
    }
    emit(0xCB);
    emit(code | (d->k == O_HLI ? 6 : d->r));
}

int cond(Op *o)                         // nz z nc c po pe p m: 0-7, -1
{
    if (o->k == O_CC)
        return o->r;
    return o->k == O_R8 && o->r == 1 ? 3 : -1;
}

void jumps(int w)
{
    Op *d = g_o;
    int c = -1;
    if (g_no == 2) {
        c = cond(d++);
        if (c < 0) {
            g_bad = 1;
            return;
        }
    } else if (g_no != 1) {
        g_bad = 1;
        return;
    }
    if (w == W_JP && g_no == 1 && (d->k == O_HLI || d->k == O_IXD && !d->v || d->k == O_R16 && (d->r == 2 || d->r > 4))) {
        if (d->k == O_IXD)              // jp (hl), jp (ix)
            emit(d->x);
        else if (d->k == O_R16)
            pair(d, 3);
        emit(0xE9);
        return;
    }
    if (d->k != O_IMM) {
        g_bad = 1;
        return;
    }
    if (w == W_JP || w == W_CALL) {
        emit(w == W_JP ? c < 0 ? 0xC3 : 0xC2 | c << 3 : c < 0 ? 0xCD : 0xC4 | c << 3);
        emit2(d->v, d->rel);
        return;
    }
    if (c > 3 || w == W_DJNZ && c >= 0) {
        g_bad = 1;
        return;
    }
    emit(w == W_DJNZ ? 0x10 : c < 0 ? 0x18 : 0x20 | c << 3);
    unsigned v = (d->v - g_pc - 1) & 0xFFFF;
    if (g_pass == 2) {
        if (d->rel != g_rel)
            error("it is no place of this program", 0);
        else if (v > 127 && v < 0xFF80)
            error("too far for a short jump", 0);
    }
    emit(v);
}

void ports(int w)
{
    Op *d = g_o, *s = g_o + 1;
    Op *r = w == W_IN ? d : s, *p = w == W_IN ? s : d;
    if (w == W_IN && g_no == 1 && d->k == O_CI) {       // in (c)
        emit(0xED);
        emit(0x70);
        return;
    }
    if (g_no != 2) {
        g_bad = 1;
        return;
    }
    if (p->k == O_MEM && r->k == O_R8 && r->r == 7) {
        emit(w == W_IN ? 0xDB : 0xD3);
        emitb(p->v, p->rel);
        return;
    }
    if (p->k == O_IND && p->r == 0)     // (in a,(bc): the same)
        p->k = O_CI;
    if (p->k != O_CI || r->k != O_R8 && !(w == W_OUT && r->k == O_IMM && !r->v)) {
        g_bad = 1;
        return;
    }
    emit(0xED);
    emit((w == W_IN ? 0x40 : 0x41) | (r->k == O_IMM ? 6 : r->r) << 3);
}

void instruction(int w)
{
    Op *d = g_o;
    int a;
    g_bad = 0;
    if (w >= W_ED) {
        emit(0xED);
        emit(g_ed[w - W_ED]);
        return;
    }
    if (w >= W_ONE) {
        emit(g_one[w - W_ONE]);
        return;
    }
    operands();
    if (w == W_LD)
        ld();
    else if (w <= W_CP)
        sums(w);
    else if (w <= W_DEC)
        one_more(w);
    else if (w <= W_SET)
        bits(w);
    else if (w <= W_CALL)
        jumps(w);
    else if (w == W_RET) {
        a = g_no ? cond(d) : -1;
        if (g_no > 1 || g_no && a < 0)
            g_bad = 1;
        else
            emit(g_no ? 0xC0 | a << 3 : 0xC9);
    } else if (w == W_RST) {
        if (g_no != 1 || d->k != O_IMM || g_pass == 2 && (d->v & 0xFFC7 || d->rel))
            g_bad = 1;
        else
            emit(0xC7 | d->v & 0x38);
    } else if (w == W_PUSH || w == W_POP) {
        a = g_no == 1 ? pair(d, 4) : -1;
        if (a < 0)
            g_bad = 1;
        else
            emit((w == W_PUSH ? 0xC5 : 0xC1) | a << 4);
    } else if (w == W_EX) {
        Op *s = d + 1;
        if (g_no == 2 && d->k == O_R16 && d->r == 1 && s->k == O_R16 && s->r == 2)
            emit(0xEB);
        else if (g_no == 2 && d->k == O_R16 && d->r == 4 && s->k == O_AFP)
            emit(8);
        else if (g_no == 2 && d->k == O_IND && d->r == 3 && s->k == O_R16 && (s->r == 2 || s->r > 4)) {
            pair(s, 3);
            emit(0xE3);
        } else
            g_bad = 1;
    } else if (w == W_IN || w == W_OUT)
        ports(w);
    else {                              // im
        if (g_no != 1 || d->k != O_IMM || d->v > 2)
            g_bad = 1;
        else {
            emit(0xED);
            emit(d->v == 0 ? 0x46 : d->v == 1 ? 0x56 : 0x5E);
        }
    }
    if (g_bad) {
        error("there is no such instruction", 0);
        g_bad = 0;
        while (*g_p)
            g_p++;
    }
}

// ---- the C library ---------------------------------------------------------------------------------
void library()                          // what stands in front of the program, and its names
{
    unsigned char h[16];
    char b[40];
    int fd, k, n, names;
    long at;
    if (g_uses)
        return;
    if (!g_rel) {
        error("the C library is for programs of LinCPC, not for -b or -a", 0);
        return;
    }
    if (g_started) {
        error("crt0.asm comes first", 0);
        return;
    }
    if (g_pass == 2) {                  // (all is known)
        g_uses = 1;
        g_pc = g_libn;
        return;
    }
    fd = open(LIBFILE, O_RDONLY, 0);
    if (fd < 0 || read(fd, (char *)h, 16) != 16 || h[0] != 'L' || h[1] != 'L' || h[2] != 1) {
        error("no C library (/usr/lib/libc.lib: cpk install cc)", 0);
        if (fd >= 0)
            close(fd);
        return;
    }
    g_uses = 1;
    g_libn = h[4] | h[5] << 8;
    g_lrel = h[6] | h[7] << 8;
    g_lmain = h[10] | h[11] << 8;
    g_lstart = 16 + h[3] * 2;
    names = h[8] | h[9] << 8;
    g_pc = g_libn;
    at = (long)g_lstart + g_libn + g_lrel * 2L;
    lseekl(fd, at);
    for (k = 0; k < names && g_err < MAXERR; k++) {
        unsigned char c[2];
        if (read(fd, b, 1) != 1)
            break;
        n = b[0];
        b[0] = '_';
        if (n > 36 || read(fd, b + 1, n) != n || read(fd, (char *)c, 2) != 2)
            break;
        n++;
        for (int i = 1; i < n; i++)
            b[i] = low(b[i]);
        b[n] = 0;
        Sym *y = look(b, n);
        if (!y)
            y = add(b, n);
        if (y) {
            y->val = c[0] | c[1] << 8;
            y->fl |= S_DEF | S_REL | S_LIB;
        }
    }
    close(fd);
}

// ---- what is not an instruction --------------------------------------------------------------------
int skipping()                          // the lines are passed over
{
    return g_ni && g_if[g_ni - 1] != 1;
}

int name_in(char *to, int room)         // "a name" in quotes: 1
{
    int q, n = 0;
    blanks();
    q = *g_p;
    if (q != '"' && q != '\'') {
        error("a name in quotes is meant here", 0);
        return 0;
    }
    g_p++;
    while (*g_p && *g_p != q && n < room - 1)
        to[n++] = *g_p++;
    to[n] = 0;
    if (*g_p == q)
        g_p++;
    return n > 0;
}

void bytes()                            // db
{
    int q;
    for (;;) {
        blanks();
        q = *g_p;
        if (q == '"' || q == '\'') {
            char *e = g_p + 1;
            while (*e && *e != q)
                e++;
            char *z = e + 1;
            if (*e)
                while (*z == ' ' || *z == '\t')
                    z++;
            if (!*e)
                error("a text that does not end", 0);
            if (!*e || e - g_p != 2 || !*z || *z == ',' || *z == ':' || *z == ';') {
                for (g_p++; g_p < e; g_p++)
                    emit(*g_p);
                g_p = *e ? e + 1 : e;
                blanks();
                if (*g_p != ',')
                    return;
                g_p++;
                continue;
            }
        }
        unsigned v = value();
        emitb(v, x_rel);
        blanks();
        if (*g_p != ',')
            return;
        g_p++;
    }
}

void words()
{
    for (;;) {
        unsigned v = value();
        emit2(v, x_rel);
        blanks();
        if (*g_p != ',')
            return;
        g_p++;
    }
}

void space(unsigned n)                  // ds, align: n bytes, of what may follow
{
    int f = 0;
    blanks();
    if (*g_p == ',') {
        g_p++;
        f = value();
    }
    if (g_pc + n > 65536L || n > 60000) {
        error("too many bytes", 0);
        return;
    }
    while (n--)
        emit(f);
}

void binary()                           // incbin "name"[,from[,how many]]
{
    char nm[50], b[64];
    unsigned from = 0, max = 65535, n;
    int fd, k;
    if (!name_in(nm, 50))
        return;
    blanks();
    if (*g_p == ',') {
        g_p++;
        from = plain("incbin");
        blanks();
        if (*g_p == ',') {
            g_p++;
            max = plain("incbin");
        }
    }
    fd = open(nm, O_RDONLY, 0);
    if (fd < 0) {
        error("cannot read", nm);
        return;
    }
    lseekl(fd, (long)from);
    for (n = 0; n < max; n += k) {
        k = read(fd, b, max - n < 64 ? max - n : 64);
        if (k <= 0)
            break;
        if (g_pass == 1)
            g_pc += k, g_started = 1;
        else
            for (int i = 0; i < k; i++)
                emit(b[i]);
    }
    close(fd);
}

int first_word()                        // the number of the word that a line (g_line) begins with, a macro's too: 0: another
{
    Sym *y;
    g_p = g_line;
    blanks();
    if (!word())
        return 0;
    y = look(g_w, g_wn);
    return y && y->fl & S_KEY ? y->val : 0;
}

// The lines up to the one that ends a macro or a repeat, kept in the free memory from g_hp on: how many bytes, -1: no room.
// names: a macro's arguments, "a\0b\0\0": {a} is kept as '{', its number, '}'.
int gather(int begins, int ends, const char *names, int keep)
{
    char *q = g_hp;
    int deep = 0, w;
    while (line_in()) {
        w = first_word();
        if (w == begins)
            deep++;
        else if (w == ends && !deep--)
            return keep ? q - g_hp : 0;
        if (!keep)
            continue;
        for (char *p = g_line; *p; p++) {
            if (q + 4 > g_top)
                return -1;
            if (*p == '{' && names) {
                const char *a = names;
                int k = 1;
                char *e = p + 1;
                g_p = e;
                int n = word();
                while (*a && (strlen(a) != n || memcmp(a, g_w, n)))
                    a += strlen(a) + 1, k++;
                if (n && *a && *g_p == '}') {
                    *q++ = '{';
                    *q++ = k;
                    *q++ = '}';
                    p = g_p;
                    continue;
                }
            }
            *q++ = *p;
        }
        *q++ = '\n';
    }
    error("it has no end:", begins == W_MACRO ? "macro" : "repeat");
    return 0;
}

void macro_in()                         // macro NAME a,b ... mend
{
    char names[80], nm[44];
    int n = 0, k;
    blanks();
    if (!word()) {
        error("a name is missing", 0);
        return;
    }
    strcpy(nm, g_w);
    k = g_wn;
    for (;;) {
        blanks();
        if (*g_p == ',')
            g_p++;
        blanks();
        if (!word())
            break;
        if (n + g_wn + 2 < 80) {
            strcpy(names + n, g_w);
            n += g_wn + 1;
        }
    }
    names[n] = 0;
    while (*g_p)
        g_p++;
    if (g_pass == 2) {
        gather(W_MACRO, W_MEND, 0, 0);
        g_p = g_line + strlen(g_line);
        return;
    }
    Sym *y = look(nm, k);
    if (y && y->fl & (S_KEY | S_DEF)) {
        error("this name is taken:", nm);
        y = 0;
    } else if (!y)
        y = add(nm, k);
    n = gather(W_MACRO, W_MEND, names, 1);
    if (n < 0) {
        error("no memory for the macro", nm);
        g_err = MAXERR;
    } else if (y) {
        y->fl |= S_MAC;
        y->val = g_hp - g_heap;
        g_hp[n] = 0;
        g_hp += n + 1;
#ifndef __LINCPC__
        g_hp = g_heap + ((g_hp - g_heap + 7) & ~7L);
#endif
    }
    g_p = g_line + strlen(g_line);
}

void expand(Sym *y)                     // a macro is used: its text is read next
{
    Src *s = g_src + g_ns;
    int a = g_an, n = g_an, q;
    if (g_ns == NSRC) {
        error("too many macros, one in the other", 0);
        return;
    }
    for (;;) {
        blanks();
        if (!*g_p || *g_p == ';' || *g_p == ':')
            break;
        char *e;
        q = 0;
        for (char *p = g_p; ; p++) {    // an argument goes to the comma; what is in quotes or brackets is not looked at
            int c = *p;
            if (!c || !q && (c == ',' || c == ';' || c == ':')) {
                e = p;
                break;
            }
            if (q == '(' ? c == ')' : c == q)
                q = 0;
            else if (!q && (c == '"' || c == '\'' || c == '('))
                q = c;
        }
        char *f = e;
        while (f > g_p && (f[-1] == ' ' || f[-1] == '\t'))
            f--;
        if (n + (f - g_p) + 3 > sizeof g_args) {
            error("its arguments are too long", 0);
            break;
        }
        memcpy(g_args + n, g_p, f - g_p);
        n += f - g_p;
        g_args[n++] = 0;
        g_p = e;
        if (*g_p != ',')
            break;
        g_p++;
    }
    memset(g_args + n, 0, n + 10 < sizeof g_args ? 10 : sizeof g_args - n);     // (the ones that were not given)
    g_an = n + 10 < sizeof g_args ? n + 10 : sizeof g_args;
    s->kind = 'm';
    s->line = 0;
    s->arg = a;
    s->id = ++g_id;
    s->p = s->start = g_heap + y->val;
    s->end = s->p + strlen(s->p);
    g_ns++;
}

void repeat_in()
{
    unsigned times = plain("repeat");
    Src *s;
    int n;
    while (*g_p)
        g_p++;
    n = gather(W_REPEAT, W_REND, 0, 1);
    g_p = g_line + strlen(g_line);
    if (n < 0) {
        error("no memory for the repeat", 0);
        g_err = MAXERR;
        return;
    }
    if (!times || !n)
        return;
    if (g_ns == NSRC) {
        error("too many repeats, one in the other", 0);
        return;
    }
    g_top -= n;
    memmove(g_top, g_hp, n);
    s = g_src + g_ns;
    s->kind = 'r';
    s->line = 0;
    s->arg = n;
    s->left = times;
    s->id = ++g_id;
    s->p = s->start = g_top;
    s->end = g_top + n;
    g_ns++;
}

void condition(int w)                   // if and its like, read or not
{
    int v;
    if (w == W_ELSE || w == W_ELSEIF || w == W_ENDIF) {
        if (!g_ni) {
            error("there is no if", 0);
            return;
        }
        if (w == W_ENDIF)
            g_ni--;
        else if (g_if[g_ni - 1] == 1)
            g_if[g_ni - 1] = 2;
        else if (!g_if[g_ni - 1]) {
            if (w == W_ELSE)
                g_if[g_ni - 1] = 1;
            else {
                v = plain("elseif");
                g_if[g_ni - 1] = v != 0;
            }
        }
        if (w == W_ENDIF || skipping())
            while (*g_p && w != W_ENDIF)
                g_p++;
        return;
    }
    if (g_ni == NIF) {
        error("too many ifs, one in the other", 0);
        return;
    }
    if (skipping()) {
        g_if[g_ni++] = 2;
        while (*g_p)
            g_p++;
        return;
    }
    if (w == W_IF)
        v = plain("if") != 0;
    else {
        blanks();
        v = 0;
        if (word()) {
            Sym *y = look(g_full, whole());
            int f = y ? y->fl : 0;
            v = (f & (w == W_IFDEF || w == W_IFNDEF ? S_SEEN | S_LIB | S_MAC : S_USED)) != 0;
        }
        if (w == W_IFNDEF || w == W_IFNUSED)
            v = !v;
    }
    g_if[g_ni++] = v;
}

int g_end;

void directive(int w)
{
    unsigned v;
    char nm[50];
    if (w == W_DB)
        bytes();
    else if (w == W_DW)
        words();
    else if (w == W_DS) {
        v = plain("ds");
        space(v);
    } else if (w == W_ALIGN) {
        v = plain("align");
        if (g_rel)
            error("align: where a program of LinCPC comes to lie is not known", 0);
        else if (v)
            space((v - g_pc % v) % v);
    } else if (w == W_ORG) {
        blanks();
        if (cmpi(g_p, "lx_org")) {      // (what crt0.asm says)
            g_p += 6;
            return;
        }
        v = plain("org");
        if (g_rel)
            error("org is for -b and -a: a program of LinCPC lies where the system puts it", 0);
        else if (!g_started) {
            g_pc = v;
            g_org = v;
        } else if (v < g_pc)
            error("org goes back", 0);
        else
            while (g_pc < v)
                emit(0);
    } else if (w == W_INCLUDE) {
        if (!name_in(nm, 50))
            return;
        char *b = nm;
        for (char *p = nm; *p; p++)
            if (*p == '/')
                b = p + 1;
        if (!strcmp(b, "crt0.asm")) {
            library();
            strcpy(nm, "lincpc.inc");
            b = nm;
        } else if (!strcmp(b, "libc.asm") || !strcmp(b, "libm.asm") || !strcmp(b, "libx.asm"))
            return;
        int sys = !strcmp(b, "lincpc.inc");
        if (sys && g_sys || !file_in(nm))
            return;
        if (sys)
            g_sys = g_src[g_ns - 1].sys = 1;
    } else if (w == W_INCBIN)
        binary();
    else if (w == W_MACRO)
        macro_in();
    else if (w == W_REPEAT)
        repeat_in();
    else if (w == W_MEND || w == W_REND)
        error("nothing that it could end", 0);
    else if (w == W_ASSERT) {
        v = value();
        if (g_pass == 2 && !v)
            error("assert: it is not so", 0);
        while (*g_p)
            g_p++;
    } else if (w == W_END)
        g_end = 1;
    else if (w == W_STR) {              // (a text whose last letter has bit 7)
        if (name_in(nm, 50)) {
            for (char *p = nm; *p; p++)
                emit(p[1] ? *p : *p | 128);
        }
    } else                              // (nolist and its like)
        while (*g_p)
            g_p++;
}

void line_do()                          // the line in g_line
{
    Sym *y;
    int w, first = 1, at0;
    g_p = g_line;
    if (*g_p == ';')
        return;
    for (;;) {
        at0 = g_p == g_line && *g_p != ' ' && *g_p != '\t';
        blanks();
        if (*g_p == ':' && !first) {
            g_p++;
            continue;
        }
        if (!*g_p || *g_p == ';')
            return;
        g_lpc = g_pc;                   // ($ is where the statement begins)
        if (!word()) {
            if (!skipping())
                error("what is this?", g_p);
            return;
        }
        first = 0;
        y = look(g_w, g_wn);
        w = y && y->fl & S_KEY ? y->val : 0;
        if (w >= W_IF && w <= W_ENDIF) {
            condition(w);
            continue;
        }
        if (skipping())
            return;
        if (w && *g_p != '=') {
            if (w >= W_DIR)
                directive(w);
            else
                instruction(w);
            blanks();
            if (*g_p && *g_p != ':' && *g_p != ';') {
                error("more than there should be:", g_p);
                return;
            }
            if (g_end)
                return;
            continue;
        }
        if (y && y->fl & S_MAC) {
            expand(y);
            blanks();
            if (*g_p && *g_p != ';')
                error("more than there should be:", g_p);
            return;
        }
        // a label, or a name that gets a value
        char nm[44];
        int n = g_wn, was = 0;
        strcpy(nm, g_w);
        char *q = g_p;
        if (*g_p == ':') {
            g_p++;
            was = 1;
        }
        blanks();
        if (*g_p == '=' && g_p[1] != '=' || cmpi(g_p, "equ") || cmpi(g_p, "defl")) {
            int var = *g_p == '=' || low(*g_p) == 'd';
            if (g_pass == 2 && !var && y && y->fl & S_DEF && nm[0] != '.' && nm[0] != '@') {
                y->fl |= S_SEEN;        // (it is known since the first reading)
                while (*g_p && *g_p != ';')
                    g_p++;
                return;
            }
            g_p += *g_p == '=' ? 1 : var ? 4 : 3;
            unsigned v = value();
            int r = x_rel, open_ = x_open;
            if (r != 0 && r != 1)
                error("not a sum that can be relocated", 0);
            strcpy(g_w, nm);
            g_wn = n;
            if (!open_ || g_pass == 2)
                define(v, r == 1, var);
            continue;
        }
        if (!was && !at0) {
            error("no such instruction:", nm);
            return;
        }
        g_p = was ? q + 1 : q;
        strcpy(g_w, nm);
        g_wn = n;
        define(g_pc, g_rel, 0);
        if (nm[0] != '.' && nm[0] != '@')
            strcpy(g_scope, nm);
    }
}

// ---- the listing -----------------------------------------------------------------------------------
char g_hx[6];

void hex(unsigned v, int n)             // into the output
{
    char t[6];
    for (int k = n - 1; k >= 0; k--) {
        t[k] = "0123456789ABCDEF"[v & 15];
        v >>= 4;
    }
    o_put(t, n);
}

void list_line(unsigned at)
{
    int k;
    o_fd = g_list;
    hex(at, 4);
    for (k = 0; k < 4; k++)
        if (k < g_ln) {
            o_text(" ");
            hex(g_lb[k] & 255, 2);
        } else
            o_text("   ");
    o_text(g_ln > 4 ? "+ " : "  ");
    o_text(g_line);
    o_text("\n");
    o_flush();
    o_fd = 1;
}

int beside(const char *ext);
void symbols_out()
{
    o_fd = beside(".sym");
    for (int h = 0; h < 128; h++)
        for (Sym *y = g_tab[h]; y; y = y->next)
            if (y->fl & S_DEF && (!(y->fl & S_LIB) || y->fl & S_USED)) {
                hex(y->val, 4);
                o_text(y->fl & S_REL ? "  " : " =");
                o_text(y->name);
                o_text("\n");
            }
    o_flush();
    if (o_fd >= 0)
        close(o_fd);
    o_fd = 1;
}

// ---- the whole -------------------------------------------------------------------------------------
void reading(int pass)
{
    g_pass = pass;
    g_pc = g_org = 0;
    g_started = g_ni = g_id = g_an = g_uses = g_end = 0;
    g_scope[0] = 0;
    for (int h = 0; h < 128; h++)       // (what is used is known again as it is read: ifused)
        for (Sym *y = g_tab[h]; y; y = y->next) {
            y->fl &= ~(S_USED | S_SEEN);
            if (pass == 2 && y->fl & S_VAR)
                y->fl &= ~S_DEF;
        }
    if (!file_in(g_path))
        return;
    while (g_err < MAXERR && !g_end && line_in()) {
        unsigned at = g_pc;
        g_ln = 0;
        line_do();
        if (pass == 2) {
            if (g_list >= 0)
                list_line(at);
            if (g_map >= 0 && g_ln)
                map_line(at);
        }
    }
    if (g_ni && !g_err)
        error("an if has no endif", 0);
    while (g_ns)                        // (only the innermost one is open)
        if (g_src[--g_ns].kind == 'f') {
            close(g_src[g_ns].fd);
            g_ns = 0;
        }
    g_nf = 0;
    g_top = g_heap + HEAP;
}

void put_word(unsigned v)
{
    g_ob[g_on++] = v;
    g_ob[g_on++] = v >> 8;
    if (g_on >= 254)
        o_out();
}

unsigned char g_h[128];                 // the file's header

int head()                              // what is in front of the program in its file: how many bytes
{
    memset((char *)g_h, 0, 128);
    if (g_raw && !g_ams)
        return 0;
    if (g_ams) {                        // AMSDOS's: the name, the kind, where it goes, how long it is, where it begins, a sum
        unsigned s = 0, e = g_entry;
        const char *b = g_out, *p;
        int n = 0;
        for (p = g_out; *p; p++)
            if (*p == '/')
                b = p + 1;
        memset((char *)g_h + 1, ' ', 11);
        for (p = b; *p && *p != '.' && n < 8; p++)
            g_h[1 + n++] = low(*p) != *p || *p < 'a' ? *p : *p - 32;
        if (*p == '.')
            for (n = 0, p++; *p && n < 3; p++)
                g_h[9 + n++] = *p >= 'a' && *p <= 'z' ? *p - 32 : *p;
        g_h[18] = 2;
        g_h[21] = g_org;
        g_h[22] = g_org >> 8;
        g_h[24] = g_h[64] = g_size;
        g_h[25] = g_h[65] = g_size >> 8;
        g_h[26] = e;
        g_h[27] = e >> 8;
        for (n = 0; n < 67; n++)
            s += g_h[n];
        g_h[67] = s;
        g_h[68] = s >> 8;
        return 128;
    }
    unsigned e = g_uses ? 0 : g_entry, r = g_nrel + (g_uses ? g_lrel + 1 : 0);
    g_h[0] = 'L';                       // LinCPC's, of the first kind (docs/SDK.md, section 6)
    g_h[1] = 'X';
    g_h[2] = 1;
    g_h[3] = g_pages;
    g_h[4] = g_size;
    g_h[5] = g_size >> 8;
    g_h[6] = e;
    g_h[7] = e >> 8;
    g_h[8] = r;
    g_h[9] = r >> 8;
    return 16;
}

int second()                            // the second reading, and the file: 1
{
    char rel[20], b[64];
    unsigned i, main_ = 0;
    int lib = -1, k;
    strcpy(rel, "/tmp/.asm");
    itoa(getpid(), rel + 9);
    Sym *y;
    if (g_uses) {
        y = look("_main", 5);
        if (!y || !(y->fl & S_DEF)) {
            o_fd = 2;
            o_text("asm: there is no _main, which the C library calls\n");
            o_flush();
            return 0;
        }
        main_ = y->val;
        lib = open(LIBFILE, O_RDONLY, 0);
    }
    g_fd = open(g_out, O_RDWR | O_CREAT | O_TRUNC, g_raw ? 0644 : 0755);
    if (g_rel)
        g_rfd = open(rel, O_RDWR | O_CREAT | O_TRUNC, 0600);
    if (g_fd < 0 || g_rel && g_rfd < 0) {
        complain("asm", g_fd < 0 ? g_out : rel, 0);
        return 0;
    }
    memcpy(g_ob, (char *)g_h, k = head());      // (written again at the end, when all is known)
    g_on = k;
    int front = k;
    o_out();
    if (lib >= 0) {
        lseekl(lib, (long)g_lstart);
        for (i = 0; i < g_libn; i += k) {
            k = read(lib, b, g_libn - i < 64 ? g_libn - i : 64);
            if (k <= 0)
                break;
            for (int j = 0; j < k; j++) {       // (the address of main goes into the call of it)
                if (i + j == g_lmain)
                    b[j] = main_;
                else if (i + j == g_lmain + 1)
                    b[j] = main_ >> 8;
            }
            write(g_fd, b, k);
        }
        close(lib);                     // (a process has eight files: the source and what it includes need them)
    }
    if (g_syms)
        symbols_out();
    unsigned first = g_pc;
    reading(2);
    if (g_pc != first && !g_err) {
        o_fd = 2;
        o_text("asm: the second reading came to another length: an if, a ds or a macro that looks at a label behind it\n");
        o_flush();
        g_err++;
    }
    g_size = g_pc - g_org;
    if (g_rel) {
        if (g_rn)
            write(g_rfd, (char *)g_rb, g_rn * 2);
        if (g_uses && (lib = open(LIBFILE, O_RDONLY, 0)) >= 0) {
            lseekl(lib, (long)g_lstart + g_libn);
            for (i = 0; i < g_lrel; i++) {
                read(lib, b, 2);
                put_word((b[0] & 255) | (b[1] & 255) << 8);
            }
            put_word(g_lmain);
            close(lib);
        }
        o_out();
        lseekl(g_rfd, 0L);
        while ((k = read(g_rfd, b, 64)) > 0)
            write(g_fd, b, k);
        close(g_rfd);
        unlink(rel);
        if (g_size > 15872 && !g_err) {
            o_fd = 2;
            o_text("asm: more than 15872 bytes: a program has to fit in a bank\n");
            o_flush();
            g_err++;
        }
    }
    o_out();
    y = look("start", 5);
    g_entry = y && y->fl & S_DEF ? y->val : g_org;
    y = look("lx_pages", 8);            // (the program says itself how much memory it wants)
    if (y && y->fl & S_DEF)
        g_pages = y->val;
    if (g_pages < 2 || g_pages > 96) {
        o_fd = 2;
        o_text("asm: a program has 2 to 96 pages\n");
        o_flush();
        g_err++;
    }
    head();
    if (front) {
        lseekl(g_fd, 0L);
        if (write(g_fd, (char *)g_h, front) != front)
            g_err++;
    }
    close(g_fd);
    if (g_err)
        unlink(g_out);
    else if (!g_raw)
        chmod(g_out, 0755);
    return !g_err;
}

int beside(const char *ext)             // a file beside the program's: the listing, the labels, the map
{
    char p[70];
    strcpy(p, g_out);
    int n = strlen(p);
    if (n > 4 && !strcmp(p + n - 4, ".bin"))
        p[n - 4] = 0;
    strcat(p, ext);
    return open(p, O_WRONLY | O_CREAT | O_TRUNC, 0644);
}

int main(int argc, char **argv)
{
    const char *w = g_words, *out = 0;
    int k, list = 0, map = 0;
    g_heap = malloc(HEAP);
#ifdef __LINCPC__
    close(0);                           // (it asks nothing)
#endif
    if (!g_heap) {
        complain("asm", "no memory", "96 pages are needed");
        return 1;
    }
    g_hp = g_heap;
    g_top = g_heap + HEAP;
    while (*w) {
        int n = strlen(w);
        strcpy(g_w, w);
        Sym *y = add(g_w, n);
        y->fl = S_KEY;
        y->val = w[n + 1] & 255;
        w += n + 2;
    }
    for (k = 1; k < argc; k++) {
        char *a = argv[k];
        if (a[0] != '-' || !a[1]) {
            g_path = a;
            continue;
        }
        int c = a[1];
        if (c == 'b' || c == 'a') {
            g_raw = 1;
            g_ams |= c == 'a';
        } else if (c == 'l')
            list = 1;
        else if (c == 's')
            g_syms = 1;
        else if (c == 'g')
            map = 1;
        else if ((c == 'o' || c == 'p' || c == 'I' || c == 'D') && (a[2] || k + 1 < argc)) {
            char *v = a[2] ? a + 2 : argv[++k];
            if (c == 'o')
                out = v;
            else if (c == 'p')
                g_pages = atoi(v);
            else if (c == 'I') {
                if (g_ninc < 3 && strlen(v) < 39)
                    strcpy(g_inc[g_ninc++], v);
            } else {
                char *e = strchr(v, '=');
                g_p = v;
                if (word()) {
                    Sym *y = look(g_w, g_wn);
                    if (!y)
                        y = add(g_w, g_wn);
                    if (y && !(y->fl & S_KEY)) {
                        y->val = e ? atoi(e + 1) : 1;
                        y->fl = S_DEF | S_LIB;
                    }
                }
            }
        } else
            g_path = 0, k = argc;
    }
    if (!g_path) {
        o_fd = 2;
        o_text("use: asm [-b | -a] [-o NAME] [-p PAGES] [-l] [-s] [-g] [-I DIR] [-D NAME=N] FILE.asm\n");
        o_flush();
        return 1;
    }
    g_rel = !g_raw;
    if (out && strlen(out) < 50)
        strcpy(g_out, out);
    else {
        int n = strlen(g_path), dot = n;
        for (k = 0; k < n; k++)
            if (g_path[k] == '/')
                dot = n;
            else if (g_path[k] == '.')
                dot = k;
        if (dot > 50)
            dot = 50;
        memcpy(g_out, g_path, dot);
        g_out[dot] = 0;
        if (g_raw)
            strcat(g_out, ".bin");
    }
    if (!strcmp(g_out, g_path)) {
        complain("asm", g_path, "give a name for the program with -o");
        return 1;
    }
    reading(1);
    if (!g_err && list)
        g_list = beside(".lst");
    if (!g_err && map && g_rel) {
        g_map = beside(".map");
        if (g_map >= 0)
            write(g_map, "LXMAP 1\nP 0\n", 12);
    }
    if (g_err || !second())
        return 1;
    if (g_map >= 0)
        map_end();
    if (g_list >= 0)
        close(g_list);
    o_text(g_out);
    o_text(": ");
    o_int(g_size);
    o_text(g_raw ? " bytes at #" : " bytes of program, ");
    if (g_raw)
        hex(g_org, 4);
    else {
        o_int(g_nrel + (g_uses ? g_lrel + 1 : 0));
        o_text(" addresses in it");
    }
    o_text("\n");
    o_flush();
    return 0;
}
