/* cc.h - what the three stages of the LinCPC C compiler share
 *
 *   cc    source text        -> tokens              (TOKFILE, the names in NAMFILE)
 *   cc1   tokens             -> intermediate code   (IRFILE)
 *   cc2   intermediate code  -> Z80 code, linked with the C library: an LX file
 *
 * Each stage is a program of its own, small enough to be loaded on a CPC,
 * and starts the next one when it is done. The same sources compile on a PC
 * (for testing), where the files are in the current directory.
 */
#ifdef __LINCPC__
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#define TOKFILE "/tmp/cc.t"
#define NAMFILE "/tmp/cc.n"
#define IRFILE "/tmp/cc.i"
#define TABFILE "/tmp/cc.r"
#define LIBFILE "/usr/lib/libc.lib"
#define LIBPARTS "/usr/lib/libcp.lib"
#define INCDIR "/usr/include/"
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#define TOKFILE "cc.t"
#define NAMFILE "cc.n"
#define IRFILE "cc.i"
#define TABFILE "cc.r"
#define LIBFILE "libc.lib"
#define LIBPARTS "libcp.lib"
#define INCDIR "include/"
#endif

/* ---- tokens: one byte, some with something behind it ----
 * The token file starts with a word, the number of names, and T_OUT. */
enum {
    T_EOF,
    T_NUM,                      /* 2 bytes: the value */
    T_STR,                      /* 1 byte length, then the characters */
    T_ID,                       /* 2 bytes: the number of the name */
    T_LINE,                     /* 2 bytes: the line the next tokens are on */
    T_FILE,                     /* 1 byte length, name: the file they are in */
    T_OUT,                      /* the same, and 1 byte: the program to write, its memory pages */
    T_CHR,                      /* 2 bytes: a character constant */
    /* the keywords, in the order of the first names */
    K_VOID = 10, K_CHAR, K_INT, K_SHORT, K_UNSIGNED, K_SIGNED, K_BOOL, K_CONST,
    K_IF, K_ELSE, K_WHILE, K_DO, K_FOR, K_SWITCH, K_CASE, K_DEFAULT, K_BREAK,
    K_CONTINUE, K_RETURN, K_SIZEOF, K_NEW, K_DELETE, K_TRUE, K_FALSE, K_EXTERN,
    K_STATIC, K_ENUM, K_USING, K_NAMESPACE, K_STRUCT, K_CLASS, K_THIS,
    K_PUBLIC, K_PRIVATE, K_PROTECTED, K_VIRTUAL,
    P_LPAR = 50, P_RPAR, P_LBRACE, P_RBRACE, P_LBRACK, P_RBRACK, P_SEMI, P_COMMA,
    P_COLON, P_QUEST, P_ASSIGN,
    /* op= in the order of the operators from P_OR on */
    P_ORA, P_XORA, P_ANDA, P_SHLA, P_SHRA, P_ADDA, P_SUBA, P_MULA, P_DIVA, P_MODA,
    /* the binary operators */
    P_LOR, P_LAND, P_EQ, P_NE, P_LT, P_GT, P_LE, P_GE,
    P_OR, P_XOR, P_AND, P_SHL, P_SHR, P_ADD, P_SUB, P_MUL, P_DIV, P_MOD,
    P_NOT, P_COM, P_INC, P_DEC, P_DOT, P_ARROW, P_SCOPE, P_DOTS
};

/* ---- names: cc gives every name a number; these come first ---- */
enum {
    NKW = 36,                   /* 0 to 35 are the keywords */
    N_MAIN = 36, N_COUT, N_CIN, N_ENDL, N_STD, N_MALLOC, N_FREE,
    N_PSTR, N_PINT, N_PUNS, N_PHEX, N_PUTC, N_FLUSH, N_CINI, N_CINS,
    N_MEMCPY, N_EXIT
};

/* ---- intermediate code: a stack machine whose top is the Z80's HL ----
 * The file starts with a word, the number of labels, and I_OUT.
 * W = a 16 bit number, L = a label number (16 bits), D = a byte */
enum {
    I_END,
    I_OUT,                      /* length, name, pages: the program to write */
    I_FUNC,                     /* L: a function starts */
    I_SET,                      /* L W: label L is the number W */
    I_BSS,                      /* L W: L is W bytes of zeroed memory */
    I_EXT,                      /* L, length, name: L is that name of the library */
    I_MAIN,                     /* L: main() */
    I_LABEL,                    /* L */
    I_DATA, I_CODE,             /* what follows belongs behind / in the code */
    I_DB,                       /* length, bytes */
    I_DW,                       /* W */
    I_DWL,                      /* L: the address of L as a word */
    I_DS,                       /* W: that many zero bytes */
    I_DROP,                     /* D: take that many words off the stack */
    I_ARGS,                     /* D: HL is the last of D arguments, the others are on
                                   the stack in the order they were written: turn them
                                   into the arguments of a call (the first on top) */
    I_ADDI,                     /* W: HL += W */
    I_LINE,                     /* W: the code of that line of the source starts here (for the map) */
    I_SRC,                      /* length, name: the lines from here on are of that file */
    I_FNAME,                    /* L, length, name: the function at label L is called that */
    /* from here on a table in cc2 holds the Z80 code */
    I_FRAME,                    /* L: room for the locals; minus the size is the value of L */
    I_RET,
    I_JP, I_JZ, I_JNZ,          /* L */
    I_CASE,                     /* W L: if HL = W go to L (HL stays) */
    I_LDI,                      /* W: HL = W */
    I_LDDE,                     /* W: DE = W */
    I_LDA,                      /* L: HL = address of L */
    I_LDG, I_LDGC, I_STG, I_STGC,       /* L: a global int / char */
    I_LDL, I_LDLC, I_STL, I_STLC,       /* D: a local at IX+D */
    I_LEAL,                     /* W: HL = IX + W */
    I_LDIND, I_LDINDC,          /* HL = (HL) */
    I_PUSH,
    I_STIND, I_STINDC,          /* pop an address, store HL there */
    I_POPL,                     /* DE = HL, pop HL: the left operand is back in HL */
    I_EX,                       /* swap HL and DE */
    I_NEG, I_NOT, I_COM,
    I_BOOL,                     /* HL = 1 if it was not 0 */
    I_DBL,                      /* HL += HL */
    I_ZEXT,                     /* H = 0 */
    I_AL,                       /* A = L */
    I_CALL,                     /* L */
    /* HL = HL op DE, in the order of the tokens from P_EQ on */
    I_EQ, I_NE, I_LT, I_GT, I_LE, I_GE,
    I_OR, I_XOR, I_AND, I_SHL, I_SAR, I_ADD, I_SUB, I_MUL, I_DIV, I_MOD,
    /* the same for unsigned numbers */
    I_ULT, I_UGT, I_ULE, I_UGE, I_SHR, I_UDIV, I_UMOD,
    I_CALLV,                    /* W W: call a virtual function of the object whose address is
                                   the first argument: where the object keeps the address of
                                   its class's table, and the place in that table */
    I_COUNT
};

/* ---- a file read and a file written through small buffers ---- */
unsigned char ibuf[128];
int ifd, ipos, ilen;
unsigned ibase;                 /* where ibuf starts in the file */
unsigned char obuf[128];
int ofd, opos;

int getb(void)
{
    if (ipos == ilen) {
        ibase = ibase + ilen;
        ilen = read(ifd, (char *)ibuf, 128);
        ipos = 0;
        if (ilen <= 0) {
            ilen = 0;
            return -1;
        }
    }
    return ibuf[ipos++];
}

int get2(void)
{
    int lo = getb();
    return lo | (getb() << 8);
}

void oflush(void)
{
    if (opos)
        write(ofd, (char *)obuf, opos);
    opos = 0;
}

void putb(int b)
{
    obuf[opos++] = b;
    if (opos == 128)
        oflush();
}

void put2(int w)
{
    putb(w);
    putb(w >> 8);
}

void seekto(int fd, unsigned pos)
{
#ifdef __LINCPC__
    lseek(fd, pos);
#else
    lseek(fd, pos & 0xFFFF, SEEK_SET);
#endif
}

void reread(int fd, unsigned pos)       /* read fd from pos on */
{
    ifd = fd;
    seekto(fd, pos);
    ibase = pos;
    ipos = 0;
    ilen = 0;
}
