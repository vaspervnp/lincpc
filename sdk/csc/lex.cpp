// lex.cpp - names, and the tokens of the source files.
//
// The source is read once and goes into a file of tokens (TOKFILE), five
// bytes each: the kind, a word (a name, a number, where a string is), and
// the line and the file it is on. The two passes read that file through a
// window, and can go back: a C# statement sometimes has to be looked at
// twice before it is clear what it is. String constants go into a file of
// their own (STRFILE). Names go into the pool, each once.
#include "csc.h"

void copyn(char *to, const char *from, int size)
{
    int n = 0;
    while (n < size - 1 && from[n]) {
        to[n] = from[n];
        n++;
    }
    to[n] = 0;
}

// ---- names ----
enum { POOLSZ = 2300, NHASH = 64 };
char pool[POOLSZ];
int pooltop = 2;                        // (0 is no name)
short heads[NHASH];

int intern(const char *s, int n)        // the name s[0..n), entered if it is new: its offset
{
    int h = (s[0] * 3 + s[n - 1] + n) & (NHASH - 1);
    int p = heads[h];
    while (p) {
        if (pool[p + 2] == n && !memcmp(pool + p + 3, s, n))
            return p + 3;
        p = (pool[p] & 255) | (pool[p + 1] << 8);
    }
    if (pooltop + n + 4 > POOLSZ)
        fail("too many names: the program is too large for csc");
    p = pooltop;
    pool[p] = heads[h] & 255;
    pool[p + 1] = heads[h] >> 8;
    pool[p + 2] = n;
    memcpy(pool + p + 3, s, n);
    pool[p + 3 + n] = 0;
    heads[h] = p;
    pooltop += n + 4;
    return p + 3;
}

char *nm(int id)
{
    return pool + id;
}

int is_name(int id, const char *s)
{
    return id && !strcmp(pool + id, s);
}

// ---- keywords ----
// (A chain of strcmp and not a table: the texts stay in the code's bank, and
// the table would be in the private memory, which csc has little of.)
static int keyword(const char *w)       // K_..., or 0
{
    switch (w[0]) {
    case 'a':
        if (!strcmp(w, "abstract")) return K_ABSTRACT;
        if (!strcmp(w, "as")) return K_AS;
        break;
    case 'b':
        if (!strcmp(w, "base")) return K_BASE;
        if (!strcmp(w, "bool")) return K_BOOL;
        if (!strcmp(w, "break")) return K_BREAK;
        if (!strcmp(w, "byte")) return K_BYTE;
        break;
    case 'c':
        if (!strcmp(w, "case")) return K_CASE;
        if (!strcmp(w, "char")) return K_CHAR;
        if (!strcmp(w, "class")) return K_CLASS;
        if (!strcmp(w, "const")) return K_CONST;
        if (!strcmp(w, "continue")) return K_CONTINUE;
        if (!strcmp(w, "catch") || !strcmp(w, "checked")) return K_UNSUPPORTED;
        break;
    case 'd':
        if (!strcmp(w, "default")) return K_DEFAULT;
        if (!strcmp(w, "do")) return K_DO;
        if (!strcmp(w, "double") || !strcmp(w, "decimal") || !strcmp(w, "delegate")) return K_UNSUPPORTED;
        break;
    case 'e':
        if (!strcmp(w, "else")) return K_ELSE;
        if (!strcmp(w, "enum")) return K_ENUM;
        if (!strcmp(w, "event") || !strcmp(w, "explicit") || !strcmp(w, "extern")) return K_UNSUPPORTED;
        break;
    case 'f':
        if (!strcmp(w, "false")) return K_FALSE;
        if (!strcmp(w, "for")) return K_FOR;
        if (!strcmp(w, "foreach")) return K_FOREACH;
        if (!strcmp(w, "float") || !strcmp(w, "finally") || !strcmp(w, "fixed")) return K_UNSUPPORTED;
        break;
    case 'g':
        if (!strcmp(w, "goto")) return K_UNSUPPORTED;
        break;
    case 'i':
        if (!strcmp(w, "if")) return K_IF;
        if (!strcmp(w, "in")) return K_IN;
        if (!strcmp(w, "int")) return K_INT;
        if (!strcmp(w, "interface")) return K_INTERFACE;
        if (!strcmp(w, "internal")) return K_INTERNAL;
        if (!strcmp(w, "is")) return K_IS;
        if (!strcmp(w, "implicit")) return K_UNSUPPORTED;
        break;
    case 'l':
        if (!strcmp(w, "long") || !strcmp(w, "lock")) return K_UNSUPPORTED;
        break;
    case 'n':
        if (!strcmp(w, "namespace")) return K_NAMESPACE;
        if (!strcmp(w, "new")) return K_NEW;
        if (!strcmp(w, "null")) return K_NULL;
        if (!strcmp(w, "nameof")) return K_NAMEOF;
        break;
    case 'o':
        if (!strcmp(w, "out")) return K_OUT;
        if (!strcmp(w, "override")) return K_OVERRIDE;
        if (!strcmp(w, "object") || !strcmp(w, "operator")) return K_UNSUPPORTED;
        break;
    case 'p':
        if (!strcmp(w, "private")) return K_PRIVATE;
        if (!strcmp(w, "protected")) return K_PROTECTED;
        if (!strcmp(w, "public")) return K_PUBLIC;
        if (!strcmp(w, "partial")) return K_PARTIAL;
        if (!strcmp(w, "params")) return K_UNSUPPORTED;
        break;
    case 'r':
        if (!strcmp(w, "readonly")) return K_READONLY;
        if (!strcmp(w, "ref")) return K_REF;
        if (!strcmp(w, "return")) return K_RETURN;
        break;
    case 's':
        if (!strcmp(w, "sealed")) return K_SEALED;
        if (!strcmp(w, "short")) return K_SHORT;
        if (!strcmp(w, "static")) return K_STATIC;
        if (!strcmp(w, "string")) return K_STRING;
        if (!strcmp(w, "switch")) return K_SWITCH;
        if (!strcmp(w, "struct") || !strcmp(w, "sizeof") || !strcmp(w, "sbyte") || !strcmp(w, "stackalloc")) return K_UNSUPPORTED;
        break;
    case 't':
        if (!strcmp(w, "this")) return K_THIS;
        if (!strcmp(w, "true")) return K_TRUE;
        if (!strcmp(w, "throw")) return K_THROW;
        if (!strcmp(w, "try") || !strcmp(w, "typeof")) return K_UNSUPPORTED;
        break;
    case 'u':
        if (!strcmp(w, "using")) return K_USING;
        if (!strcmp(w, "uint") || !strcmp(w, "ulong") || !strcmp(w, "ushort") || !strcmp(w, "unsafe") || !strcmp(w, "unchecked"))
            return K_UNSUPPORTED;
        break;
    case 'v':
        if (!strcmp(w, "var")) return K_VAR;
        if (!strcmp(w, "virtual")) return K_VIRTUAL;
        if (!strcmp(w, "void")) return K_VOID;
        if (!strcmp(w, "volatile")) return K_UNSUPPORTED;
        break;
    case 'w':
        if (!strcmp(w, "while")) return K_WHILE;
        break;
    }
    return 0;
}

// ---- writing the tokens ----
#ifdef __LINCPC__
#define TOKFILE "/tmp/csc.t"
#define STRFILE "/tmp/csc.s"
#else
#define TOKFILE "csc.t"
#define STRFILE "csc.s"
#endif

enum { TOKSZ = 5, WIN = 48 };
char tbuf[WIN * TOKSZ];                 // writing: what is not in the file yet. reading: the window
int tfd = -1, sfd = -1;
int ntok;                               // tokens written
int tn;                                 // tokens in tbuf (writing)
unsigned soff;                          // where the next string goes in STRFILE

short files[8];
int nfiles;
int line, fileno_;

static void put_tok(int kind, int v)
{
    char *p;
    if (tn == WIN) {
        write(tfd, tbuf, WIN * TOKSZ);
        tn = 0;
    }
    p = tbuf + tn * TOKSZ;
    p[0] = kind;
    p[1] = v & 255;
    p[2] = (v >> 8) & 255;
    p[3] = line & 255;
    p[4] = ((line >> 8) & 31) | (fileno_ << 5);
    tn++;
    ntok++;
}

// ---- reading a source file ----
char iobuf[128];
#define ibuf iobuf
int ifd, ilen, ipos;
int c, c2;                              // the character being looked at (-1 at the end), and the one after it

static int readch()
{
    int ch;
    do {
        if (ipos == ilen) {
            ilen = read(ifd, ibuf, 128);
            ipos = 0;
            if (ilen <= 0) {
                ilen = 0;
                return -1;
            }
        }
        ch = ibuf[ipos++];
    } while (ch == '\r');
    return ch;
}

static void nextc()
{
    if (c == '\n')
        line++;
    c = c2;
    if (c >= 0)
        c2 = readch();
}

static int peekc()                      // the character after c
{
    return c2;
}

static int isid(int ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
}

char xbuf[260];
#define lit xbuf                         // a string being read
int litn;

static void lit_add(int ch)
{
    if (litn == 255)
        fail("a string of more than 255 characters: cut it in two with +");
    lit[litn++] = ch;
}

static void put_str(int kind)           // the string in lit[] to STRFILE, a token for it
{
    char head[2];
    if (soff + litn + 2 > 65000)
        fail("the strings of the program are too long together");
    head[0] = litn & 255;
    head[1] = litn >> 8;
    write(sfd, head, 2);
    write(sfd, lit, litn);
    put_tok(kind, soff);
    soff += litn + 2;
    litn = 0;
}

static int hexval(int ch)
{
    if (ch >= '0' && ch <= '9')
        return ch - '0';
    if (ch >= 'a' && ch <= 'f')
        return ch - 'a' + 10;
    if (ch >= 'A' && ch <= 'F')
        return ch - 'A' + 10;
    return -1;
}

static int escape()                     // after a backslash: the character it stands for
{
    int v = 0, n, d;
    nextc();
    switch (c) {
    case 'n': nextc(); return 10;
    case 't': nextc(); return 9;
    case 'r': nextc(); return 13;
    case '0': nextc(); return 0;
    case 'a': nextc(); return 7;
    case 'b': nextc(); return 8;
    case 'f': nextc(); return 12;
    case 'v': nextc(); return 11;
    case 'e': nextc(); return 27;
    case '\\': case '\'': case '"': v = c; nextc(); return v;
    case 'x': case 'u':
        n = c == 'u' ? 4 : 4;
        nextc();
        while (n-- > 0 && (d = hexval(c)) >= 0) {
            v = v * 16 + d;
            nextc();
        }
        if (v > 255)
            fail("a character above \\u00FF: LinCPC's strings have bytes");
        return v;
    }
    fail("an escape this does not know");
    return 0;
}

static void number()
{
    unsigned v = 0;
    int d, hex = 0;
    if (c == '0' && (peekc() == 'x' || peekc() == 'X')) {
        nextc();
        nextc();
        hex = 1;
    }
    for (;;) {
        if (c == '_') {
            nextc();
            continue;
        }
        d = hex ? hexval(c) : (c >= '0' && c <= '9' ? c - '0' : -1);
        if (d < 0)
            break;
        if ((hex && v > 0x0FFF) || (!hex && (v > 6553 || (v == 6553 && d > 5))))
            fail("a number too large: an int has 16 bits in csc (-32768 to 32767)");
        v = v * (hex ? 16 : 10) + d;
        nextc();
    }
    if (c == '.' && peekc() >= '0' && peekc() <= '9')
        unsupported("a number with a point (double, float, decimal)");
    if (c == 'L' || c == 'l' || c == 'U' || c == 'u' || c == 'f' || c == 'F' || c == 'd' || c == 'D' || c == 'm' || c == 'M')
        unsupported("a number with a suffix (long, uint, float, double, decimal)");
    if (!hex && v > 32768)
        fail("a number too large: an int has 16 bits in csc (-32768 to 32767)");
    put_tok(T_NUM, v);
}

static void string(int verbatim)        // after the opening "
{
    for (;;) {
        if (c < 0 || (c == '\n' && !verbatim))
            fail("a string without its end");
        if (c == '"') {
            nextc();
            if (verbatim && c == '"') {
                lit_add('"');
                nextc();
                continue;
            }
            break;
        }
        if (c == '\\' && !verbatim)
            lit_add(escape());
        else {
            lit_add(c);
            nextc();
        }
    }
    put_str(T_STR);
}

static void token();

// $"...{a,5}...{b:x}...": T_ISTR, then T_STR pieces and holes: T_HOLE, the
// tokens of the expression, perhaps T_HALIGN n and T_HFMT "x", T_HEND; T_IEND.
static void interpolated(int verbatim)  // after the opening "
{
    int deep, sign, v;
    put_tok(T_ISTR, 0);
    for (;;) {
        if (c < 0 || (c == '\n' && !verbatim))
            fail("a string without its end");
        if (c == '"') {
            nextc();
            if (verbatim && c == '"') {
                lit_add('"');
                nextc();
                continue;
            }
            break;
        }
        if ((c == '{' || c == '}') && peekc() == c) {
            lit_add(c);
            nextc();
            nextc();
            continue;
        }
        if (c == '{') {
            nextc();
            if (litn)
                put_str(T_STR);
            put_tok(T_HOLE, 0);
            deep = 0;
            for (;;) {
                while (c == ' ' || c == '\t')
                    nextc();
                if (c < 0)
                    fail("a string without its end");
                if (deep == 0 && c == '}')
                    break;
                if (deep == 0 && c == ',') {
                    nextc();
                    while (c == ' ')
                        nextc();
                    sign = 1;
                    if (c == '-') {
                        sign = -1;
                        nextc();
                    }
                    v = 0;
                    while (c >= '0' && c <= '9') {
                        v = v * 10 + c - '0';
                        nextc();
                    }
                    put_tok(T_HALIGN, v * sign);
                    continue;
                }
                if (deep == 0 && c == ':') {
                    nextc();
                    while (c >= 0 && c != '}')
                        {
                            lit_add(c);
                            nextc();
                        }
                    put_str(T_HFMT);
                    continue;
                }
                if (c == '(' || c == '[')
                    deep++;
                else if (c == ')' || c == ']')
                    deep--;
                token();
            }
            nextc();
            put_tok(T_HEND, 0);
            continue;
        }
        if (c == '\\' && !verbatim)
            lit_add(escape());
        else {
            lit_add(c);
            nextc();
        }
    }
    if (litn)
        put_str(T_STR);
    put_tok(T_IEND, 0);
}

static int two(int a, int ka, int kb)   // a one or two character operator: ka, or kb if the next is a
{
    nextc();
    if (c == a) {
        nextc();
        return kb;
    }
    return ka;
}

static void token()                     // one token (c is not a blank)
{
    char w[64];
    int n = 0, k, id, ch;
    if (isid(c) && !(c >= '0' && c <= '9')) {
        while (isid(c)) {
            if (n < 63)
                w[n++] = c;
            nextc();
        }
        w[n] = 0;
        k = keyword(w);
        if (k && k != K_UNSUPPORTED) {
            put_tok(k, 0);
            return;
        }
        id = intern(w, n);
        if (k) {
            put_tok(K_UNSUPPORTED, id);
            return;
        }
        put_tok(T_ID, id);
        return;
    }
    if (c >= '0' && c <= '9') {
        number();
        return;
    }
    switch (c) {
    case '"':
        nextc();
        string(0);
        return;
    case '@':
        nextc();
        if (c == '$') {
            nextc();
            nextc();
            interpolated(1);
            return;
        }
        if (c == '"') {
            nextc();
            string(1);
            return;
        }
        if (isid(c)) {                  // @name: a name that is also a keyword
            while (isid(c)) {
                if (n < 63)
                    w[n++] = c;
                nextc();
            }
            put_tok(T_ID, intern(w, n));
            return;
        }
        fail("@ where it makes no sense");
    case '$':
        nextc();
        if (c == '@') {
            nextc();
            nextc();
            interpolated(1);
            return;
        }
        if (c != '"')
            fail("$ where it makes no sense");
        nextc();
        if (c == '"' && peekc() == '"')
            unsupported("a raw string (\"\"\")");
        interpolated(0);
        return;
    case '\'':
        nextc();
        if (c == '\\')
            ch = escape();
        else {
            ch = c;
            nextc();
        }
        if (c != '\'')
            fail("a character constant without its end");
        nextc();
        put_tok(T_CHR, ch);
        return;
    case '(': nextc(); put_tok(P_LPAR, 0); return;
    case ')': nextc(); put_tok(P_RPAR, 0); return;
    case '{': nextc(); put_tok(P_LBRACE, 0); return;
    case '}': nextc(); put_tok(P_RBRACE, 0); return;
    case '[': nextc(); put_tok(P_LBRACK, 0); return;
    case ']': nextc(); put_tok(P_RBRACK, 0); return;
    case ';': nextc(); put_tok(P_SEMI, 0); return;
    case ',': nextc(); put_tok(P_COMMA, 0); return;
    case '.':
        nextc();
        if (c == '.')
            unsupported("a range (..)");
        put_tok(P_DOT, 0);
        return;
    case ':':
        nextc();
        if (c == ':')
            unsupported("::");
        put_tok(P_COLON, 0);
        return;
    case '~': nextc(); put_tok(P_COM, 0); return;
    case '?':
        nextc();
        if (c == '?') {
            put_tok(two('=', P_COAL, P_COALA), 0);
            return;
        }
        if (c == '.')
            unsupported("?. (null-conditional access)");
        put_tok(P_QUEST, 0);
        return;
    case '=':
        nextc();
        if (c == '=') {
            nextc();
            put_tok(P_EQ, 0);
        } else if (c == '>') {
            nextc();
            put_tok(P_ARROW, 0);
        } else
            put_tok(P_ASSIGN, 0);
        return;
    case '!': put_tok(two('=', P_NOT, P_NE), 0); return;
    case '*': put_tok(two('=', P_MUL, P_MULA), 0); return;
    case '/': put_tok(two('=', P_DIV, P_DIVA), 0); return;
    case '%': put_tok(two('=', P_MOD, P_MODA), 0); return;
    case '^': put_tok(two('=', P_XOR, P_XORA), 0); return;
    case '+':
        nextc();
        if (c == '+') {
            nextc();
            put_tok(P_INC, 0);
        } else if (c == '=') {
            nextc();
            put_tok(P_ADDA, 0);
        } else
            put_tok(P_ADD, 0);
        return;
    case '-':
        nextc();
        if (c == '-') {
            nextc();
            put_tok(P_DEC, 0);
        } else if (c == '=') {
            nextc();
            put_tok(P_SUBA, 0);
        } else if (c == '>')
            unsupported("->");
        else
            put_tok(P_SUB, 0);
        return;
    case '&':
        nextc();
        if (c == '&') {
            nextc();
            put_tok(P_LAND, 0);
        } else if (c == '=') {
            nextc();
            put_tok(P_ANDA, 0);
        } else
            put_tok(P_AND, 0);
        return;
    case '|':
        nextc();
        if (c == '|') {
            nextc();
            put_tok(P_LOR, 0);
        } else if (c == '=') {
            nextc();
            put_tok(P_ORA, 0);
        } else
            put_tok(P_OR, 0);
        return;
    case '<':
        nextc();
        if (c == '<') {
            put_tok(two('=', P_SHL, P_SHLA), 0);
        } else if (c == '=') {
            nextc();
            put_tok(P_LE, 0);
        } else
            put_tok(P_LT, 0);
        return;
    case '>':                           // >> is two tokens: List<List<int>> needs them so. The parser joins them.
        nextc();
        if (c == '=') {
            nextc();
            put_tok(P_GE, 0);
        } else
            put_tok(P_GT, 0);
        return;
    }
    fail("a character that is not C#");
}

void stage(const char *what);

void lex_file(const char *path)
{
    if (nfiles == 8)
        fail("more than 8 source files");
    if (tfd < 0) {
        tfd = open(TOKFILE, O_RDWR | O_CREAT | O_TRUNC, 0600);
        sfd = open(STRFILE, O_RDWR | O_CREAT | O_TRUNC, 0600);
        if (tfd < 0 || sfd < 0)
            fail("cannot write in /tmp");
    }
    files[nfiles] = intern(path, strlen(path));
    fileno_ = nfiles++;
    line = 1;
    ifd = open(path, O_RDONLY, 0);
    if (ifd < 0) {
        line = 0;
        fail("cannot read this file");
    }
    ilen = ipos = 0;
    c = 0;
    c2 = readch();
    nextc();
    for (;;) {
        if (c == ' ' || c == '\t' || c == '\n' || c == 12 || c == 0xEF || c == 0xBB || c == 0xBF) {
            nextc();                    // (EF BB BF: the mark some editors put at the start of a UTF-8 file)
            continue;
        }
        if (c == '/') {
            nextc();
            if (c == '/') {
                while (c >= 0 && c != '\n')
                    nextc();
                continue;
            }
            if (c == '*') {
                nextc();
                for (;;) {
                    if (c < 0)
                        fail("a comment without its end");
                    if (c == '*') {
                        nextc();
                        if (c == '/') {
                            nextc();
                            break;
                        }
                        continue;
                    }
                    nextc();
                }
                continue;
            }
            if (c == '=') {
                nextc();
                put_tok(P_DIVA, 0);
            } else
                put_tok(P_DIV, 0);
            continue;
        }
        if (c == '#') {                 // #region, #nullable, #pragma: nothing to do. #if: not here
            char w[8];
            int n = 0;
            nextc();
            while (c >= 'a' && c <= 'z' && n < 7) {
                w[n++] = c;
                nextc();
            }
            w[n] = 0;
            if (strcmp(w, "region") && strcmp(w, "endregi") && strcmp(w, "nullabl") && strcmp(w, "pragma"))
                unsupported("#if and #define");
            while (c >= 0 && c != '\n')
                nextc();
            continue;
        }
        if (c < 0)
            break;
        token();
    }
    close(ifd);
}

int ntok_all;

void lex_done()                         // the end of the tokens; the file is read from now on
{
    put_tok(T_EOF, 0);
    write(tfd, tbuf, tn * TOKSZ);
    tn = 0;
    ntok_all = ntok;
}

// ---- reading the tokens ----
int tk, tv, tpos;
int wfirst = -1;                        // the first token in the window

static char *tok_ptr(int pos)
{
    unsigned at;
    if (pos >= ntok_all)
        pos = ntok_all - 1;
    if (wfirst < 0 || pos < wfirst || pos >= wfirst + WIN) {
        wfirst = pos > 12 ? pos - 12 : 0;   // (a little behind: the parser goes back now and then)
        at = wfirst;
        at = at * TOKSZ;
        lseek_to(tfd, at);
        read(tfd, tbuf, WIN * TOKSZ);
    }
    return tbuf + (pos - wfirst) * TOKSZ;
}

void tok_at(int pos)
{
    char *p = tok_ptr(pos);
    tpos = pos;
    tk = p[0];
    tv = (p[1] & 255) | (p[2] << 8);
    if (tk == T_NUM || tk == T_HALIGN || tk == T_CHR)
        tv = (short)tv;
    line = (p[3] & 255) | ((p[4] & 31) << 8);
    fileno_ = (p[4] >> 5) & 7;
}

void next()
{
    if (tk != T_EOF)
        tok_at(tpos + 1);
}

int peek(int n)
{
    return tok_ptr(tpos + n)[0];
}

int peekv(int n)
{
    char *p = tok_ptr(tpos + n);
    return (p[1] & 255) | (p[2] << 8);
}

int take(int kind)
{
    if (tk != kind)
        return 0;
    next();
    return 1;
}

void need(int kind, const char *what)
{
    char m[48];
    if (tk != kind) {
        strcpy(m, what);
        strcat(m, " expected here");
        fail(m);
    }
    next();
}

#define sbuf xbuf

char *str_of(int v, int *len)
{
    char head[2];
    unsigned at = v;
    lseek_to(sfd, at);
    read(sfd, head, 2);
    *len = (head[0] & 255) | (head[1] << 8);
    read(sfd, sbuf, *len);
    sbuf[*len] = 0;
    return sbuf;
}

void lex_cleanup()
{
    if (tfd >= 0)
        close(tfd);
    if (sfd >= 0)
        close(sfd);
    unlink(TOKFILE);
    unlink(STRFILE);
}
