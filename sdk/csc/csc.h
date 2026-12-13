// csc.h - what the parts of csc, the C# compiler that runs in LinCPC, share.
//
// csc translates a C# program into the C++ that cc, the compiler on the CPC,
// knows, and hands it to cc. Every value of the program is one 16 bit word
// there: an int, a char, a bool, or the address of a string, an array, a
// list or an object. So the C++ it writes knows one type, int, and needs none
// of the classes of cc: an object is a row of words, the first of which says
// what class it is, and a virtual call is a switch on that word.
//
// The same source builds for LinCPC (tools/lcc.py) and for Linux (g++
// -funsigned-char), where it is tested: pf_lincpc.cpp and pf_linux.cpp hold
// what differs.
#ifndef CSC_H
#define CSC_H
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#ifdef __LINCPC__
// These functions are copied into every part of the program, so that the
// texts given to them can stay in the bank of the code that calls them.
// So they must not hand such a text to a function that is not in the list
// (or the C library's): that function may be in another part, which sees
// another bank. They copy it first.
#pragma everypart fail failn say outs af afz astr need unsupported use_rt ru is_name copyn want expr_to
#else
#include <fcntl.h>
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#endif

// ---- tokens: a kind, and a word with it (a name, a number, where a string is) ----
enum {
    T_EOF, T_ID, T_NUM, T_CHR, T_STR, T_LINE, T_FILE,
    T_ISTR,                             // $" : an interpolated string begins; T_STR pieces and holes follow
    T_HOLE, T_HEND,                     // { and } of a hole; T_HALIGN number, T_HFMT string: what may stand in it
    T_HALIGN, T_HFMT, T_IEND,           // T_IEND: the string ends
    // keywords
    K_ABSTRACT, K_AS, K_BASE, K_BOOL, K_BREAK, K_BYTE, K_CASE, K_CHAR, K_CLASS, K_CONST, K_CONTINUE,
    K_DEFAULT, K_DO, K_ELSE, K_ENUM, K_FALSE, K_FOR, K_FOREACH, K_IF, K_IN, K_INT, K_INTERFACE,
    K_INTERNAL, K_IS, K_NAMESPACE, K_NEW, K_NULL, K_OUT, K_OVERRIDE, K_PRIVATE, K_PROTECTED, K_PUBLIC,
    K_READONLY, K_REF, K_RETURN, K_SEALED, K_SHORT, K_STATIC, K_STRING, K_SWITCH, K_THIS, K_TRUE,
    K_USING, K_VAR, K_VIRTUAL, K_VOID, K_WHILE, K_THROW, K_NAMEOF, K_PARTIAL,
    K_UNSUPPORTED,                      // a keyword of C# that this compiler does not take (its name is the value)
    // punctuation
    P_LPAR, P_RPAR, P_LBRACE, P_RBRACE, P_LBRACK, P_RBRACK, P_SEMI, P_COMMA, P_DOT, P_COLON, P_QUEST,
    P_COAL, P_ARROW, P_ASSIGN,
    P_ADDA, P_SUBA, P_MULA, P_DIVA, P_MODA, P_ANDA, P_ORA, P_XORA, P_SHLA, P_SHRA, P_COALA,
    P_LOR, P_LAND, P_OR, P_XOR, P_AND, P_EQ, P_NE, P_LT, P_GT, P_LE, P_GE, P_SHL, P_SHR,
    P_ADD, P_SUB, P_MUL, P_DIV, P_MOD, P_NOT, P_COM, P_INC, P_DEC
};

// ---- types: a word. Below 256 what it is; from 256 on a composite type of the table ctype[] ----
enum {
    TY_VOID = 1, TY_INT, TY_CHAR, TY_BOOL, TY_BYTE, TY_STRING, TY_NULL, TY_VAR,
    TY_SB,                              // System.Text.StringBuilder
    TY_RANDOM,                          // System.Random
    TY_KVP,                             // the variable of a foreach over a dictionary
    TY_CLASS = 16                       // + the number of a class, an interface or an enum
};
enum { CT_ARRAY = 1, CT_LIST, CT_DICTS, CT_DICTI };     // T[], List<T>, Dictionary<string, T>, Dictionary<int, T>
enum { NCTYPE = 32 };
struct CType {
    char kind;
    short elem;
};
extern CType ctype[NCTYPE];
int mk_type(int kind, int elem);
int tkind(int t);                       // CT_*, or 0 for a type that is not composite
int telem(int t);
int is_ref(int t);                      // a reference: may be null
int is_class(int t);                    // a class or an interface (not an enum)
int is_enum(int t);
int is_intlike(int t);                  // int, char, byte, an enum

// ---- the tables ----
enum { NCLASS = 24, NMEM = 112, NPARAM = 120, NLOCAL = 40, NIFACE = 3 };

enum { CK_CLASS, CK_INTERFACE, CK_ENUM };
enum { CF_ABSTRACT = 1, CF_STATIC = 2, CF_PROGRAM = 4, CF_DONE = 8, CF_USED = 16 };

struct Class {
    short name;                         // a name (an offset into the pool)
    short base;                         // the class it extends, or -1
    short ifc[NIFACE];                  // the interfaces it names, -1 where none
    char kind, flags;
    short size;                         // words of an object, the class's own word included
    short file, line;                   // where it is declared
};

enum { MK_FIELD, MK_METHOD, MK_CTOR, MK_CONST, MK_GET, MK_SET };
enum { MF_STATIC = 1, MF_VIRTUAL = 2, MF_ABSTRACT = 4, MF_OVERRIDE = 8, MF_USED = 16, MF_ARROW = 32, MF_DISPATCH = 64 };

struct Mem {
    char cls;
    short name;
    char kind, flags;
    short type;
    char np, over;                      // parameters; the number of its name among those of its class (0: the only one)
    unsigned char p0;                   // its first parameter in par[]
    short pos;                          // the token where its body, initializer or value begins (-1: none)
    short slot;                         // a field: its word in the object. a constructor: where its base(...) is
};

enum { PF_REF = 1, PF_OUT = 2 };
struct Param {
    short name, type;
    short def;                          // the token of its default value, or -1
    char flags;
};

struct Local {
    short name, type;
    char depth;
    short aux;                          // a foreach over a dictionary: the number of the temporary that holds it
    char flags;                         // PF_REF / PF_OUT: a parameter that holds an address
};

extern Class cls[NCLASS];
extern Mem mem[NMEM];
extern Param par[NPARAM];
extern int ncls, nmem, npar;

// ---- names (lex.cpp) ----
extern char pool[];
int intern(const char *s, int n);
char *nm(int id);                       // the text of a name
int is_name(int id, const char *s);

// ---- tokens (lex.cpp) ----
extern int tk, tv, tpos, line, fileno_;
extern short files[8];                  // the source files (names in the pool)
extern int nfiles;
void lex_file(const char *path);
void lex_done();
void tok_at(int pos);                   // the token at pos becomes the current one
void next();
int peek(int n);                        // the kind of the n-th token from here (1: the next)
int peekv(int n);
void need(int kind, const char *what);
int take(int kind);
char *str_of(int v, int *len);          // a string constant, by its place (good until the next call)

void copyn(char *to, const char *from, int size);    // at most size - 1 characters, and a 0

// ---- what goes wrong ----
void fail(const char *msg);
void failn(const char *msg, int name);  // the message, then a name
void unsupported(const char *what);     // "... is not in this version of csc"

// ---- declarations (decl.cpp) ----
int find_class(int name);               // -1 if none
int parse_type(int need_it);            // 0 if what is here is not a type (and need_it is 0)
int is_type_start();
void declarations();
int find_member(int c, int name, int kind_mask, int with_bases);
int subclass_of(int c, int of);
int implements(int c, int i);
void layout();

// ---- output (gen.cpp) ----
void out_open(const char *path);
void out_close();
void outs(const char *s);
void outn(const char *s, int n);
void outi(int v);
void use_rt(const char *name);          // a function of the runtime that the program needs
void write_runtime(const char *path);
void gen_program();

// ---- expressions (expr.cpp) ----
struct E {
    int t;                              // the text of the C++ in the arena
    int type;
    int lv;                             // what can be assigned to it: LV_*
    int a, b;                           // its parts for LV_LIST, LV_DICT, LV_PROP: the collection or object, the index or key
    int m;                              // LV_PROP: the setter
    int cnst;                           // 1: a constant, value in val
    int val;
};
enum { LV_NONE, LV_VAR, LV_LIST, LV_DICT, LV_PROP, LV_STRIDX };
extern char arena[];
int afz(const char *pat, int a, int b, int c, int d, int floor);
extern char xbuf[];                     // for the lexer's strings, str_of, and the lines of the runtime
extern char iobuf[];                    // for reading a source, and the runtime
extern int atop;
int astr(const char *s);
int acat(const char *p, int a, const char *q, int b, const char *r);
char *at_(int off);
void expression(E &e);
void expr_to(E &e, int type, const char *what);    // an expression that can become `type`
int to_string(E &e);                    // its text as a string
int constant_int(int *value);           // a constant expression, value: 1 if it was one
void write_value(E &e, int line_end);   // Console.Write / WriteLine of the value
extern int ntemp;
int new_temp();
extern Local loc[NLOCAL];
extern int nloc, depth;
int find_local(int name);
int add_local(int name, int type, int flags);
extern int cur_class, cur_member;
extern int in_static;
int type_name(int type, char *buf);     // the .NET name of a type, for ToString of an array or a list
int assignable(int to, int from);

// ---- statements (stmt.cpp) ----
void block();
void statement();
void statement_();
void line_mark(int n);                  // #line n "file", or #line 0: for the map of the program
void method_body(int m);
void top_level_body(int from);
extern int temp_decl_pending;
void flush_temps();

// ---- the system (pf_*.cpp) ----
void pf_cleanup();
void lseek_to(int fd, unsigned pos);
void lex_cleanup();
int pf_run_cc(const char *src, const char *out, int pages);
#endif
