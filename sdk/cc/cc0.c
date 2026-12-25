/* cc - the C compiler of LinCPC, stage 1 of 3: source text to tokens.
 *
 *     cc file.c [-o program] [-m pages]
 *
 * Reads the source, obeys #include, #define NAME text, #ifdef, #ifndef,
 * #else and #endif, drops the comments and writes what is left as tokens
 * for cc1, which it then starts. Every name gets a number; the names
 * themselves go to a file of their own.
 */
#include "cc.h"

struct name {
    struct name *next;          /* the next one with the same hash */
    int id;
    char *body;                 /* the text #define gave it, or 0 */
    char len;
    char text[1];
};

enum { DEPTH = 4, NHASH = 32 };

int c;                          /* the character we are looking at */
int line, lastline;
char fname[24];
char lname[24];                 /* #line: the file's own name while its lines are given another, */
int ldelta, lmapped;            /* and how far their numbers are from its own */
int lev;                        /* files that wait for an include to end */
int sfd[DEPTH], sline[DEPTH];
unsigned spos[DEPTH];
char sname[DEPTH][24];
char *mp[DEPTH];                /* macro texts being read */
int msave[DEPTH];               /* and the character behind each macro's name */
int mlev;
int bol;                        /* nothing but blanks on this line yet */
int ifs, skipat;                /* #if depth; the depth at which skipping began */
char id[64];
int idlen;
struct name *heads[NHASH];
int nnames, nfd;

char *first[] = {"void", "char", "int", "short", "unsigned", "signed", "bool", "const",
                 "if", "else", "while", "do", "for", "switch", "case", "default", "break",
                 "continue", "return", "sizeof", "new", "delete", "true", "false", "extern",
                 "static", "enum", "using", "namespace", "struct", "class", "this",
                 "public", "private", "protected", "virtual",
                 "main", "cout", "cin", "endl", "std", "malloc", "free",
                 "_pstr", "_pint", "_puns", "_phex", "_putc", "_flush", "_cin_i", "_cin_s",
                 "memcpy", "exit", 0};

/* the operators: first character, the token alone, doubled, doubled with =, with = */
char ops[] = {
    '(', P_LPAR, 0, 0, 0,       ')', P_RPAR, 0, 0, 0,
    '{', P_LBRACE, 0, 0, 0,     '}', P_RBRACE, 0, 0, 0,
    '[', P_LBRACK, 0, 0, 0,     ']', P_RBRACK, 0, 0, 0,
    ';', P_SEMI, 0, 0, 0,       ',', P_COMMA, 0, 0, 0,
    '?', P_QUEST, 0, 0, 0,      '~', P_COM, 0, 0, 0,
    '.', P_DOT, 0, 0, 0,        ':', P_COLON, P_SCOPE, 0, 0,
    '=', P_ASSIGN, P_EQ, 0, 0,  '!', P_NOT, 0, 0, P_NE,
    '+', P_ADD, P_INC, 0, P_ADDA,
    '-', P_SUB, P_DEC, 0, P_SUBA,
    '*', P_MUL, 0, 0, P_MULA,   '%', P_MOD, 0, 0, P_MODA,
    '^', P_XOR, 0, 0, P_XORA,
    '&', P_AND, P_LAND, 0, P_ANDA,
    '|', P_OR, P_LOR, 0, P_ORA,
    '<', P_LT, P_SHL, P_SHLA, P_LE,
    '>', P_GT, P_SHR, P_SHRA, P_GE,
    0
};

void fail(char *msg, char *what)
{
    printf("%s:%d: %s%s\n", fname, line, msg, what);
    close(ofd);
    close(nfd);
    unlink(TOKFILE);
    unlink(NAMFILE);
    exit(1);
}

void nextch(void)
{
    if (mlev) {
        c = *mp[mlev - 1];
        if (c)
            mp[mlev - 1]++;
        else
            c = msave[--mlev];  /* the macro ends: on with what was behind its name */
        return;
    }
    if (c == '\n')
        line++;
    c = getb();
    if (c == '\r' || c == 0 || c == 26)
        c = ' ';
}

void tok(int t)
{
    if (line != lastline) {
        putb(T_LINE);
        put2(line);
        lastline = line;
    }
    putb(t);
}

void putstr(int kind, char *s)
{
    int n = strlen(s);
    putb(kind);
    putb(n);
    while (n--)
        putb(*s++);
}

int isid(int ch)
{
    return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == '_';
}

void word(void)                 /* a name to id[] */
{
    idlen = 0;
    while (isid(c)) {
        if (idlen < 63)
            id[idlen++] = c;
        nextch();
    }
    id[idlen] = 0;
}

struct name *intern(void)       /* the entry of the name in id[], made if it is new */
{
    struct name *p;
    int h = (id[0] * 2 + id[1] + idlen) & (NHASH - 1);
    for (p = heads[h]; p; p = p->next)
        if (p->len == idlen && strcmp(p->text, id) == 0)
            return p;
    p = (struct name *)malloc(sizeof(struct name) + idlen);
    if (!p)
        fail("out of memory: too many names", "");
    p->next = heads[h];
    heads[h] = p;
    p->id = nnames++;
    p->body = 0;
    p->len = idlen;
    strcpy(p->text, id);
    write(nfd, &p->len, idlen + 1);
    return p;
}

void blanks(void)
{
    while (c == ' ' || c == '\t')
        nextch();
}

void eol(void)
{
    while (c != '\n' && c >= 0)
        nextch();
}

void setname(char *name)        /* fname: the name, or its end; a whole path keeps its "/" in front */
{
    int n = strlen(name);
    if (n <= 23)
        strcpy(fname, name);
    else if (name[0] == '/') {
        fname[0] = '/';
        strcpy(fname + 1, name + n - 22);
    } else
        strcpy(fname, name + n - 23);
}

void include(void)
{
    char name[40];
    char path[60];
    int n = 0;
    int end, fd;
    blanks();
    end = c == '<' ? '>' : '"';
    if (c != '<' && c != '"')
        fail("bad #include", "");
    nextch();
    while (c != end && c != '\n' && c >= 0) {
        if (n < 39)
            name[n++] = c;
        nextch();
    }
    name[n] = 0;
    eol();
    fd = open(name, O_RDONLY, 0);
    if (fd < 0) {
        strcpy(path, INCDIR);
        strcat(path, name);
        fd = open(path, O_RDONLY, 0);
    }
    if (fd < 0)
        fail("cannot find ", name);
    if (lev == DEPTH)
        fail("includes nested too deep", "");
    sfd[lev] = ifd;
    spos[lev] = ibase + ipos;
    sline[lev] = line;
    strcpy(sname[lev], fname);
    lev++;
    reread(fd, 0);
    n = strlen(name);
    setname(name);
    line = 1;
    lastline = 0;
    putstr(T_FILE, fname);
    c = ' ';
    bol = 1;
}

int leave(void)                 /* the end of a file: back to the one that included it */
{
    if (lev == 0)
        return 0;
    close(ifd);
    lev--;
    reread(sfd[lev], spos[lev]);
    line = sline[lev];
    lastline = 0;
    strcpy(fname, sname[lev]);
    putstr(T_FILE, fname);
    c = '\n';                   /* the line of the #include ends here */
    return 1;
}

/* #line N "file": the lines after it are lines of that file (csc says so for the lines of C#
   it translates, and the map that cc2 writes then names those); #line 0: the file's own again */
void hashline(void)
{
    char name[40];
    int n = 0, v = 0;
    blanks();
    while (c >= '0' && c <= '9') {
        v = v * 10 + c - '0';
        nextch();
    }
    blanks();
    if (c == '"') {
        nextch();
        while (c != '"' && c != '\n' && c >= 0) {
            if (n < 39)
                name[n++] = c;
            nextch();
        }
    }
    name[n] = 0;
    eol();
    if (v == 0) {
        if (lmapped) {
            line = line - ldelta;
            strcpy(fname, lname);
            lmapped = 0;
        }
    } else {
        if (!lmapped) {
            strcpy(lname, fname);
            ldelta = 0;
            lmapped = 1;
        }
        n = line - ldelta;      /* the file's own number of this line */
        line = v - 1;           /* (the end of this line counts one) */
        ldelta = line - n;
        n = strlen(name);
        if (n)
            setname(name);
    }
    lastline = 0;
    putstr(T_FILE, fname);
}

void directive(void)
{
    char body[128];
    struct name *p;
    int n, last;
    nextch();
    blanks();
    word();
    if (strcmp(id, "ifdef") == 0 || strcmp(id, "ifndef") == 0) {
        n = id[2] == 'n';
        blanks();
        word();
        ifs++;
        if (!skipat && (intern()->body == 0) != n)
            skipat = ifs;
    } else if (strcmp(id, "else") == 0) {
        if (skipat == ifs)
            skipat = 0;
        else if (!skipat)
            skipat = ifs;
    } else if (strcmp(id, "endif") == 0) {
        if (ifs == 0)
            fail("#endif without #if", "");
        if (skipat == ifs)
            skipat = 0;
        ifs--;
    } else if (skipat) {
        ;
    } else if (strcmp(id, "include") == 0) {
        include();
        return;
    } else if (strcmp(id, "line") == 0) {
        hashline();
        return;
    } else if (strcmp(id, "define") == 0) {
        blanks();
        word();
        if (idlen == 0 || c == '(')
            fail("only #define NAME text is supported", "");
        p = intern();
        blanks();
        n = 0;
        last = 0;
        while (c != '\n' && c >= 0) {
            if (c == '/' && n && body[n - 1] == '/') {
                n--;            /* a comment behind the text */
                break;
            }
            if (n < 127)
                body[n++] = c;
            if (c != ' ' && c != '\t')
                last = n;
            nextch();
        }
        if (last > n)
            last = n;
        body[last] = 0;
        p->body = malloc(last + 1);
        if (!p->body)
            fail("out of memory: too many #define", "");
        strcpy(p->body, body);
    } else
        fail("unknown directive #", id);
    eol();
}

int digit(void)                 /* c as a hexadecimal digit, or -1 */
{
    if (c >= '0' && c <= '9')
        return c - '0';
    if ((c | 32) >= 'a' && (c | 32) <= 'f')
        return (c | 32) - 'a' + 10;
    return -1;
}

int escape(void)                /* the character behind a backslash */
{
    int v, n;
    nextch();
    v = c;
    if (c == 'n') v = 10;
    else if (c == 't') v = 9;
    else if (c == 'r') v = 13;
    else if (c >= '0' && c <= '7') {    /* octal, up to three digits: \0, \033 */
        n = 0;
        v = 0;
        while (n++ < 3 && c >= '0' && c <= '7') {
            v = v * 8 + c - '0';
            nextch();
        }
        return v & 255;         /* c is already behind the digits */
    }
    else if (c == 'a') v = 7;
    else if (c == 'b') v = 8;
    else if (c == 'e') v = 27;
    else if (c == 'x') {
        v = 0;
        nextch();
        while (digit() >= 0) {
            v = v * 16 + digit();
            nextch();
        }
        return v;               /* c is already behind the digits */
    }
    nextch();
    return v;
}

void number(void)
{
    int v = 0;
    int base = 10;
    if (c == '0') {
        base = 8;
        nextch();
        if (c == 'x' || c == 'X') {
            base = 16;
            nextch();
        }
    }
    while (digit() >= 0 && digit() < base) {
        v = v * base + digit();
        nextch();
    }
    while (c == 'u' || c == 'U' || c == 'l' || c == 'L')
        nextch();
    tok(T_NUM);
    put2(v);
}

void string(void)
{
    char s[256];
    int n = 0;
    int i;
    while (c != '"') {
        if (c == '\n' || c < 0)
            fail("the string does not end", "");
        if (n == 255)
            fail("the string is too long", "");
        if (c == '\\')
            s[n++] = escape();
        else {
            s[n++] = c;
            nextch();
        }
    }
    nextch();
    tok(T_STR);
    putb(n);
    for (i = 0; i < n; i++)
        putb(s[i]);
}

void lex(void)
{
    struct name *p;
    char *o;
    int v, ch;
    for (;;) {
        blanks();
        if (c == '\n') {
            nextch();
            bol = 1;
            continue;
        }
        if (c < 0) {
            if (!leave())
                return;
            continue;
        }
        if (c == '#' && bol && !mlev) {
            directive();
            continue;
        }
        if (skipat) {
            eol();
            continue;
        }
        bol = 0;
        if (c >= '0' && c <= '9') {
            number();
            continue;
        }
        if (isid(c)) {
            word();
            p = intern();
            if (p->body) {      /* a #define: read its text next */
                if (mlev == DEPTH)
                    fail("#define inside #define too deep: ", id);
                msave[mlev] = c;
                mp[mlev++] = p->body;
                nextch();
            } else if (p->id == N_STD) {
                blanks();       /* std:: says nothing here */
                while (c == ':')
                    nextch();
            } else if (p->id < NKW)
                tok(K_VOID + p->id);
            else {
                tok(T_ID);
                put2(p->id);
            }
            continue;
        }
        ch = c;
        nextch();
        if (ch == '"') {
            string();
            continue;
        }
        if (ch == 39) {
            if (c == '\\')
                v = escape();
            else {
                v = c;
                nextch();
            }
            if (c != 39)
                fail("a character constant holds one character", "");
            nextch();
            tok(T_CHR);
            put2(v);
            continue;
        }
        if (ch == '/') {
            if (c == '/')
                eol();
            else if (c == '*') {
                v = 0;
                for (;;) {
                    nextch();
                    if (c < 0)
                        fail("the comment does not end", "");
                    if (v == '*' && c == '/')
                        break;
                    v = c;
                }
                nextch();
            } else if (c == '=') {
                nextch();
                tok(P_DIVA);
            } else
                tok(P_DIV);
            continue;
        }
        for (o = ops; *o && *o != ch; o = o + 5)
            ;
        if (!*o) {
            id[0] = ch;
            id[1] = 0;
            fail("cannot read ", id);
        }
        if (ch == '-' && c == '>') {
            nextch();
            tok(P_ARROW);
        } else if (ch == '.' && c == '.') {
            nextch();
            nextch();
            tok(P_DOTS);
        } else if (o[2] && c == ch) {
            nextch();
            if (o[3] && c == '=') {
                nextch();
                tok(o[3]);
            } else
                tok(o[2]);
        } else if (o[4] && c == '=') {
            nextch();
            tok(o[4]);
        } else
            tok(o[1]);
    }
}

int main(int argc, char **argv)
{
    char out[130];              /* (an argument is at most as long as a command line) */
    char *src = 0;
    char *dot;
    int i;
    int pages = 4;
    out[0] = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-o") == 0 && i + 1 < argc)
            strcpy(out, argv[++i]);
        else if (strcmp(argv[i], "-m") == 0 && i + 1 < argc)
            pages = atoi(argv[++i]);
        else
            src = argv[i];
    }
    if (!src || pages < 2 || pages > 96) {
        puts("usage: cc file.c [-o program] [-m pages of memory, 2 to 96]");
        return 2;
    }
    ifd = open(src, O_RDONLY, 0);
    if (ifd < 0) {
        printf("cc: cannot read %s\n", src);
        return 1;
    }
    if (!out[0]) {              /* file.c -> file */
        strcpy(out, src);
        dot = 0;
        for (i = 0; out[i]; i++)
            if (out[i] == '.')
                dot = out + i;
            else if (out[i] == '/')
                dot = 0;
        if (!dot) {
            puts("cc: give the program a name with -o");
            return 2;
        }
        *dot = 0;
    }
    if (strlen(out) > 39) {
        puts("cc: the name of the program is too long");
        return 2;
    }
    ofd = open(TOKFILE, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    nfd = open(NAMFILE, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (ofd < 0 || nfd < 0) {
        puts("cc: cannot write to " TOKFILE);
        return 1;
    }
    setname(src);
    for (i = 0; first[i]; i++) {
        strcpy(id, first[i]);
        idlen = strlen(id);
        intern();
    }
    strcpy(id, "__LINCPC__");
    idlen = 10;
    intern()->body = "1";
    put2(0);                    /* the number of names: known at the end */
    putstr(T_OUT, out);
    putb(pages);
    putstr(T_FILE, fname);
    line = 1;
    bol = 1;
    c = ' ';
    lex();
    if (ifs)
        fail("#endif is missing", "");
    putb(T_EOF);
    oflush();
    seekto(ofd, 0);
    put2(nnames);
    oflush();
    close(ofd);
    close(nfd);
    close(ifd);                 /* (cc2 may need all eight files a process can have open) */
#ifdef __LINCPC__
    exec("/usr/bin/cc1", "");
    puts("cc: cannot start /usr/bin/cc1");
    return 1;
#else
    return 0;
#endif
}
