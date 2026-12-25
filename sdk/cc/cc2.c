/* cc2 - the C compiler of LinCPC, stage 3 of 3: intermediate code to a program.
 *
 * Every operation of the intermediate code has its Z80 code in a table.
 * The program is the C library as it comes (start-up code and all its
 * functions, linked once on the PC: LIBFILE), then the code, then the data.
 * The intermediate code is read five times: for the sizes and the labels,
 * for the code, for the data, and twice more for the list of the addresses
 * that the loader has to adjust. A sixth time writes the map beside the
 * program, PROG.map: where its functions and the code of its lines are (the
 * format is in tools/lcc.py, write_map; here the lines come in the order of
 * the code and the functions after them).
 *
 * A program that is larger than a bank becomes one in several parts (the format
 * is in src/k1/exec.asm, how they work together in tools/mklx.py): the functions
 * in their order, each part filled to the brim behind a library of its own
 * (LIBPARTS, whose variables are not in the code). The data goes to the private
 * memory, where all parts see it, and in front of it a far call record for every
 * function: a call of a function in another part, and the address of any function,
 * is that of its record. The intermediate code is read once for the sizes, once
 * for the parts together, once for the data and once for the map.
 */
#include "cc.h"

/* library routines the code calls; tools/mklib.py writes their addresses in this order */
enum { H_ENTER, H_REV, H_NEG, H_NOT, H_EQ, H_NE, H_LT, H_GT, H_LE, H_GE, H_SHL, H_SAR,
       H_MUL, H_SDIV, H_ULT, H_UGT, H_ULE, H_UGE, H_SHR, H_DIV, H_JPHL, NHELP };

enum { X = 0x76,                /* in a template: what follows is not code but */
       XW = 0,                  /* the operand as a number */
       XL,                      /* the address of the label that is the operand */
       XD,                      /* the operand, a byte */
       XE,                      /* that byte + 1 */
       XV,                      /* the number that the label stands for */
       XM,                      /* the address of the second operand's label */
       XN,                      /* the second operand as a number */
       XH = 128 };              /* + n: the address of library routine n */
enum { O_W = 32, O_D = 64, O_WW = 96 };         /* the operands: a word, a byte, two words */

/* from I_FRAME on: operands + length, then the code */
unsigned char tp[] = {
    O_W + 5, 0xCD, X, XH + H_ENTER, X, XV,              /* FRAME  call __enter / dw -size */
    5, 0xDD, 0xF9, 0xDD, 0xE1, 0xC9,                    /* RET    ld sp,ix / pop ix / ret */
    O_W + 3, 0xC3, X, XL,                               /* JP */
    O_W + 5, 0x7C, 0xB5, 0xCA, X, XL,                   /* JZ     ld a,h / or l / jp z */
    O_W + 5, 0x7C, 0xB5, 0xC2, X, XL,                   /* JNZ */
    O_WW + 10, 0x11, X, XW, 0xB7, 0xED, 0x52, 0x19, 0xCA, X, XM,    /* CASE  ld de,n / or a /
                                                           sbc hl,de / add hl,de / jp z */
    O_W + 3, 0x21, X, XW,                               /* LDI    ld hl,n */
    O_W + 3, 0x11, X, XW,                               /* LDDE   ld de,n */
    O_W + 3, 0x21, X, XL,                               /* LDA    ld hl,label */
    O_W + 3, 0x2A, X, XL,                               /* LDG    ld hl,(label) */
    O_W + 6, 0x3A, X, XL, 0x6F, 0x26, 0,                /* LDGC   ld a,(label) / ld l,a / ld h,0 */
    O_W + 3, 0x22, X, XL,                               /* STG    ld (label),hl */
    O_W + 4, 0x7D, 0x32, X, XL,                         /* STGC   ld a,l / ld (label),a */
    O_D + 8, 0xDD, 0x6E, X, XD, 0xDD, 0x66, X, XE,      /* LDL    ld l,(ix+d) / ld h,(ix+d+1) */
    O_D + 6, 0xDD, 0x6E, X, XD, 0x26, 0,                /* LDLC   ld l,(ix+d) / ld h,0 */
    O_D + 8, 0xDD, 0x75, X, XD, 0xDD, 0x74, X, XE,      /* STL */
    O_D + 4, 0xDD, 0x75, X, XD,                         /* STLC */
    O_W + 7, 0xDD, 0xE5, 0xE1, 0x11, X, XW, 0x19,       /* LEAL   push ix / pop hl / ld de,n / add hl,de */
    4, 0x7E, 0x23, 0x66, 0x6F,                          /* LDIND  ld a,(hl) / inc hl / ld h,(hl) / ld l,a */
    3, 0x6E, 0x26, 0,                                   /* LDINDC ld l,(hl) / ld h,0 */
    1, 0xE5,                                            /* PUSH */
    6, 0xD1, 0xEB, 0x73, 0x23, 0x72, 0xEB,              /* STIND  pop de / ex de,hl / ld (hl),e /
                                                           inc hl / ld (hl),d / ex de,hl */
    3, 0xD1, 0x7D, 0x12,                                /* STINDC pop de / ld a,l / ld (de),a */
    2, 0xEB, 0xE1,                                      /* POPL   ex de,hl / pop hl */
    1, 0xEB,                                            /* EX */
    3, 0xCD, X, XH + H_NEG,                             /* NEG */
    3, 0xCD, X, XH + H_NOT,                             /* NOT */
    6, 0x7C, 0x2F, 0x67, 0x7D, 0x2F, 0x6F,              /* COM */
    8, 0x7C, 0xB5, 0x21, 0, 0, 0x28, 1, 0x23,           /* BOOL   ld a,h / or l / ld hl,0 / jr z,+1 / inc hl */
    1, 0x29,                                            /* DBL    add hl,hl */
    2, 0x26, 0,                                         /* ZEXT   ld h,0 */
    1, 0x7D,                                            /* AL     ld a,l */
    O_W + 3, 0xCD, X, XL,                               /* CALL */
    3, 0xCD, X, XH + H_EQ,
    3, 0xCD, X, XH + H_NE,
    3, 0xCD, X, XH + H_LT,
    3, 0xCD, X, XH + H_GT,
    3, 0xCD, X, XH + H_LE,
    3, 0xCD, X, XH + H_GE,
    6, 0x7C, 0xB2, 0x67, 0x7D, 0xB3, 0x6F,              /* OR     ld a,h / or d / ld h,a / ld a,l / or e / ld l,a */
    6, 0x7C, 0xAA, 0x67, 0x7D, 0xAB, 0x6F,              /* XOR */
    6, 0x7C, 0xA2, 0x67, 0x7D, 0xA3, 0x6F,              /* AND */
    3, 0xCD, X, XH + H_SHL,
    3, 0xCD, X, XH + H_SAR,
    1, 0x19,                                            /* ADD    add hl,de */
    3, 0xB7, 0xED, 0x52,                                /* SUB    or a / sbc hl,de */
    3, 0xCD, X, XH + H_MUL,
    3, 0xCD, X, XH + H_SDIV,                            /* DIV */
    4, 0xCD, X, XH + H_SDIV, 0xEB,                      /* MOD    ... / ex de,hl */
    3, 0xCD, X, XH + H_ULT,
    3, 0xCD, X, XH + H_UGT,
    3, 0xCD, X, XH + H_ULE,
    3, 0xCD, X, XH + H_UGE,
    3, 0xCD, X, XH + H_SHR,
    3, 0xCD, X, XH + H_DIV,                             /* UDIV */
    4, 0xCD, X, XH + H_DIV, 0xEB,                       /* UMOD */
    O_WW + 21, 0xE1, 0xE5, 0x11, X, XW, 0x19,           /* CALLV  pop hl / push hl / ld de,n / add hl,de */
    0x7E, 0x23, 0x66, 0x6F, 0x11, X, XN, 0x19,          /*        hl = (hl) / ld de,m / add hl,de */
    0x7E, 0x23, 0x66, 0x6F, 0xCD, X, XH + H_JPHL        /*        hl = (hl) / call __jphl */
};

/* what a label is; S_PRIV: a variable of the library in private memory (errno; in LIBPARTS its address is
   PRIV and more) */
enum { S_NONE, S_CODE, S_DATA, S_BSS, S_NUM, S_LIB, S_PRIV, PRIV = 0x8000 };

int tix[I_COUNT - I_FRAME];     /* where each template starts */
int pass;                       /* 0 sizes, 1 code, 2 data, 3 and 4 the addresses in them */
int sect;                       /* 0: in the code, 1: in the data */
unsigned pc[2], base[2];        /* bytes written of each, and where each starts */
unsigned bss, nrel, dsize;
unsigned *lab;                  /* the labels: address or value */
char *lsec;
unsigned nlab, mainlab;
int irfd, lfd;
unsigned hlp[NHELP];
unsigned lsize, lrel, ldrel, mainop, xsize, lstart, partop, partsop;    /* of the library file */
char *xt;                       /* its table of names */
char outname[44];

/* several parts */
enum { PARTMAX = 15872, MAXPARTS = 8, MAXF = 600, FARSTACK = 192, FILEMAX = 65408 };
int np;                         /* how many (0: it is a program in one part) */
int cur;                        /* the one being written */
unsigned pst[MAXPARTS + 2];     /* where each starts in the code, as pass 0 counted it */
int *fl;                        /* the functions as they follow each other: their labels, */
int nf;                         /* and how many */
unsigned tail;                  /* where the names begin in the intermediate code, */
unsigned irpos;                 /* and the next part's functions */
unsigned dlen, recs, dhead;     /* the private memory: the library's part of it, the far call records, the program's */
/* the part's two tables: words that are addresses in the part, and in the data. They are made while the
   code is written, which they follow, and wait in two files: TABFILE and the same with "2" behind it */
int rfd[2];
char rbuf[2][64];
unsigned rn[2], rend[2];        /* bytes of them, and where the last word ended */
unsigned fpos;                  /* bytes in the file so far */
char srcs[8][24];               /* the map: the files named so far, */
int nsrc, cursrc;               /* how many, and the one the lines are of */
int pages;
int a1, a2;                     /* the operands */
int last;                       /* the flags say whether HL is 0 */

void fail(char *msg, char *what)
{
    printf("cc: %s%s\n", msg, what);
    close(ofd);
    unlink(IRFILE);
    if (np) {
        unlink(TABFILE);
        unlink(TABFILE "2");
    }
    if (pass)
        unlink(outname);
    exit(1);
}

void ob(int b)                  /* a byte of the program */
{
    if (pass == 1 + sect)
        putb(b);
    pc[sect]++;
}

void tabb(int t, int b)         /* a byte of a table */
{
    rbuf[t][rn[t]++ & 63] = b;
    if (!(rn[t] & 63))
        write(rfd[t], rbuf[t], 64);
}

void addrel(int t, unsigned at) /* the word at that place of the part is an address */
{
    unsigned d = at - rend[t];
    while (d >= 255) {          /* the distance from the end of the one before; 255: further */
        tabb(t, 255);
        d = d - 255;
    }
    tabb(t, d);
    rend[t] = at + 2;
}

void reloc(void)                /* the word that follows is an address */
{
    if (np) {
        if (pass == 1 + sect)
            addrel(0, base[sect] + pc[sect]);
    } else if (!pass)
        nrel++;
    else if (pass == 3 + sect)
        put2(base[sect] + pc[sect]);
}

unsigned record(int l)          /* where the far call record of a function is */
{
    int a = 0, b = nf, m;
    while (b - a > 1) {
        m = (a + b) / 2;
        if (lab[fl[m]] > lab[l])
            b = m;
        else
            a = m;
    }
    return recs + 4 * (MAXPARTS + a);
}

int here(int l)                 /* is this place in the code in the part that is being written? */
{
    return lab[l] >= pst[cur] && lab[l] < pst[cur + 1];
}

void paddr(int l, int taken)    /* oaddr in a program of several parts */
{
    unsigned a = lab[l];
    int k = lsec[l], t = 1;
    if (k == S_NUM)
        t = -1;
    else if (k == S_PRIV)
        ;
    else if (k == S_DATA)
        a = a + dhead;
    else if (k == S_BSS)
        a = a + dhead + dsize;
    else if (k == S_CODE && (taken || !here(l)))
        a = record(l);
    else {
        t = 0;
        if (k == S_CODE)
            a = a + base[0];
    }
    if (t >= 0 && pass == 1 + sect)
        addrel(t, base[sect] + pc[sect]);
    ob(a);
    ob(a >> 8);
}

void oaddr(int l, int taken)    /* the address of label l; taken: it is not called here, but kept */
{
    unsigned a = lab[l];
    if (pass && !lsec[l])
        fail("internal error: a label is missing", "");
    if (np) {
        paddr(l, taken);
        return;
    }
    if (lsec[l] != S_NUM)
        reloc();
    ob(a);
    ob(a >> 8);
}

void define(int l, int kind, unsigned value)
{
    if (pass)
        return;
    if ((unsigned)l >= nlab || lsec[l])
        fail("internal error: bad label", "");
    lab[l] = value;
    lsec[l] = kind;
}

void external(void)             /* I_EXT: a name that the library must have */
{
    char name[66];
    char *p, *q;
    int n, l, i;
    unsigned a;
    l = get2();
    n = getb();
    for (i = 0; i < n; i++)
        name[i] = getb();
    name[n] = 0;
    if (pass)
        return;
    p = xt;
    while (p < xt + xsize) {    /* entries: length, name, address */
        q = p + 1;
        if (*p == n) {
            for (i = 0; i < n && q[i] == name[i]; i++)
                ;
            if (i == n) {
                a = (q[n] & 255) | (q[n + 1] & 255) << 8;
                define(l, a >= PRIV ? S_PRIV : S_LIB, a & 0x7FFF);
                return;
            }
        }
        p = q + *p + 2;
    }
    fail("not defined in the program or in the library: ", name);
}

void mstr(char *s)              /* the map: text */
{
    while (*s)
        putb(*s++);
}

void mhex(unsigned v)           /* the map: " " and 4 hexadecimal digits */
{
    int i, d;
    putb(' ');
    for (i = 12; i >= 0; i = i - 4) {
        d = (v >> i) & 15;
        putb(d < 10 ? '0' + d : 'A' - 10 + d);
    }
}

void mdec(unsigned v)           /* the map: " " and the number */
{
    char num[8];
    int n = 0;
    putb(' ');
    do {
        num[n++] = '0' + v % 10;
        v = v / 10;
    } while (v);
    while (n)
        putb(num[--n]);
}

void mname(int l)               /* the map: "f addr name", the name from the intermediate code */
{
    int n;
    unsigned a = lab[l];
    if (np) {
        if (!here(l)) {
            for (n = getb(); n; n--)
                getb();
            return;
        }
        a = a + base[0];
    }
    putb('f');
    mhex(a);
    putb(' ');
    for (n = getb(); n; n--)
        putb(getb());
    putb('\n');
}

void msrc(void)                 /* I_SRC in the map: a file named before, or "F name" (S: by a whole
                                   path, which is no file of the program's own: /tmp/csc.cpp of csc,
                                   the headers in /usr/include) */
{
    char name[24];
    int n = getb(), i;
    for (i = 0; i < n; i++)
        name[i < 23 ? i : 23] = getb();
    name[n < 23 ? n : 23] = 0;
    for (cursrc = 0; cursrc < nsrc; cursrc++)
        if (!strcmp(srcs[cursrc], name))
            return;
    if (nsrc == 8) {
        cursrc = 7;             /* (more files than that: the lines are given to the last) */
        return;
    }
    strcpy(srcs[nsrc++], name);
    putb(name[0] == '/' ? 'S' : 'F');
    putb(' ');
    mstr(name);
    putb('\n');
}

void gen(unsigned from)         /* through the intermediate code; of several parts: through one of them */
{
    int op, n, b, w;
    unsigned char *p;
    reread(irfd, from);
    sect = 0;
    pc[0] = 0;
    if (np && pass != 2)
        pc[0] = pst[cur];
    pc[1] = 0;
    for (;;) {
        op = getb();
        if (op >= I_FRAME && op < I_COUNT) {
            p = tp + tix[op - I_FRAME];
            n = *p & 31;
            b = *p++ & 224;
            if (b == O_D)
                a1 = getb();
            else if (b)
                a1 = get2();
            if (b == O_WW)
                a2 = get2();
            if ((op == I_JZ || op == I_JNZ) && last) {
                p = p + 2;      /* straight after a comparison: the flags are right */
                n = n - 2;
            }
            last = (op >= I_EQ && op <= I_GE) || (op >= I_ULT && op <= I_UGE) || op == I_NOT;
            while (n--) {
                b = *p++;
                if (b != X) {
                    ob(b);
                    continue;
                }
                b = *p++;
                n--;
                if (b == XW) {
                    ob(a1);
                    ob(a1 >> 8);
                } else if (b == XL)
                    oaddr(a1, op == I_LDA);
                else if (b == XD)
                    ob(a1);
                else if (b == XE)
                    ob(a1 + 1);
                else if (b == XV) {
                    ob(lab[a1]);
                    ob(lab[a1] >> 8);
                } else if (b == XM)
                    oaddr(a2, 0);
                else if (b == XN) {
                    ob(a2);
                    ob(a2 >> 8);
                }
                else {
                    reloc();
                    ob(hlp[b - XH]);
                    ob(hlp[b - XH] >> 8);
                }
            }
            continue;
        }
        last = 0;
        switch (op) {
        case I_END:
            return;
        case I_OUT:
            n = getb();
            for (b = 0; b < n; b++)
                outname[b] = getb();
            outname[n] = 0;
            n = getb();
            if (!pass)
                pages = n;      /* (several() makes them more) */
            break;
        case I_FUNC:
            w = get2();
            if (!pass) {
                if (nf < MAXF)
                    fl[nf] = w;
                nf++;
            } else if (np && pass != 2 && !here(w)) {
                irpos = ibase + ipos - 3;       /* the next part begins here */
                return;
            }
            define(w, S_CODE, pc[0]);
            break;
        case I_LABEL:
            define(get2(), S_CODE + sect, pc[sect]);
            break;
        case I_SET:
            n = get2();
            define(n, S_NUM, get2());
            break;
        case I_BSS:
            n = get2();
            define(n, S_BSS, bss);
            w = get2();
            if (!pass)
                bss = bss + w;
            break;
        case I_EXT:
            external();
            break;
        case I_MAIN:
            mainlab = get2();
            break;
        case I_DATA:
            sect = 1;
            break;
        case I_CODE:
            sect = 0;
            break;
        case I_DB:
            for (n = getb(); n; n--)
                ob(getb());
            break;
        case I_DW:
            w = get2();
            ob(w);
            ob(w >> 8);
            break;
        case I_DWL:
            oaddr(get2(), 1);
            break;
        case I_DS:
            for (w = get2(); w; w--)
                ob(0);
            break;
        case I_DROP:
            n = getb();
            if (n < 8)
                while (n--)
                    ob(0xC1);   /* pop bc */
            else {
                ob(0xEB);       /* ex de,hl / ld hl,2n / add hl,sp / ld sp,hl / ex de,hl */
                ob(0x21);
                ob(n * 2);
                ob(0);
                ob(0x39);
                ob(0xF9);
                ob(0xEB);
            }
            break;
        case I_ARGS:
            n = getb();
            if (n == 2 || n == 3)
                ob(0xD1);       /* pop de */
            if (n == 3)
                ob(0xC1);       /* pop bc */
            ob(0xE5);           /* push hl */
            if (n == 2 || n == 3)
                ob(0xD5);       /* push de */
            if (n == 3)
                ob(0xC5);       /* push bc */
            if (n > 3) {
                ob(0x06);       /* ld b,n / call __rev */
                ob(n);
                ob(0xCD);
                reloc();
                ob(hlp[H_REV]);
                ob(hlp[H_REV] >> 8);
            }
            break;
        case I_LINE:
            w = get2();
            if (pass == 5 && sect == 0) {
                putb('l');
                mhex(base[0] + pc[0]);
                mdec(cursrc);
                mdec(w);
                putb('\n');
            }
            break;
        case I_SRC:
            if (pass == 5)
                msrc();
            else
                for (n = getb(); n; n--)
                    getb();
            break;
        case I_FNAME:
            if (!tail)
                tail = ibase + ipos - 1;
            w = get2();
            if (np && pass == 1)
                return;                 /* (behind the last function) */
            if (pass == 5)
                mname(w);
            else
                for (n = getb(); n; n--)
                    getb();
            break;
        case I_ADDI:
            w = (short)get2();
            if (w > 0 && w < 4)
                while (w--)
                    ob(0x23);   /* inc hl */
            else if (w < 0 && w > -4)
                while (w++)
                    ob(0x2B);   /* dec hl */
            else if (w) {
                ob(0x11);       /* ld de,n / add hl,de */
                ob(w);
                ob(w >> 8);
                ob(0x19);
            }
            break;
        default:
            fail("internal error: bad intermediate code", "");
        }
    }
}

void library(char *name, int kind)      /* its header and its names */
{
    int n;
    unsigned was = xsize;
    lfd = open(name, O_RDONLY, 0);
    if (lfd < 0)
        fail("cannot read ", name);
    /* "LL", 1 (2: for programs in several parts), routines, size, addresses to adjust, names,
       where main is called, bytes of the names table, addresses in the data; then the routines' addresses */
    reread(lfd, 0);
    if (get2() != 0x4C4C || getb() != kind || getb() != NHELP)
        fail("not the right library: ", name);
    lsize = get2();
    lrel = get2();
    get2();
    mainop = get2();
    xsize = get2();
    ldrel = get2();
    for (n = 0; n < NHELP; n++)
        hlp[n] = get2();
    lstart = 16 + 2 * NHELP;
    if (kind == 2) {            /* then where the part's number and how many there are go, and the size of its data */
        partop = get2();
        partsop = get2();
        dlen = get2();
        lstart = lstart + 6;
    }
    if (xsize > was)
        xt = malloc(xsize);
    if (!xt)
        fail("out of memory", "");
    seekto(lfd, lstart + lsize + 2 * (lrel + ldrel) + dlen);
    read(lfd, xt, xsize);
}

void libnames(void)             /* the map: the functions of the library */
{
    unsigned i, a;
    int b;
    for (i = 0; i < xsize; i = i + (xt[i] & 255) + 3) {
        a = (xt[i + 1 + (xt[i] & 255)] & 255) | (xt[i + 2 + (xt[i] & 255)] & 255) << 8;
        if (a >= PRIV)
            continue;
        putb('f');
        mhex(a);
        putb(' ');
        for (b = 0; b < (xt[i] & 255); b++)
            putb(xt[i + 1 + b]);
        putb('\n');
    }
}

void divide(void)               /* which functions go to which part */
{
    int i;
    unsigned room, end, a;
    if (nf > MAXF)
        fail("the program is larger than a bank, and has more than 600 functions", "");
    if (dhead + dsize > PARTMAX - lsize || dhead + dsize < dsize)
        fail("the program has too much data that starts with values", "");
    room = PARTMAX - lsize - dhead - dsize;     /* part 0 carries the data as well */
    np = 1;
    for (i = 0; i < nf; i++) {
        a = lab[fl[i]];
        end = i + 1 < nf ? lab[fl[i + 1]] : pc[0];
        if (end - pst[np - 1] > room) {
            room = PARTMAX - lsize;
            if (end - a > room)
                fail("a function is larger than a bank", "");
            if (np == MAXPARTS)
                fail("the program is larger than 8 banks", "");
            pst[np++] = a;
        }
    }
    pst[np] = pc[0];
}

void tables(unsigned head)      /* the part's two tables behind it, and their sizes into its header */
{
    int t, n;
    oflush();
    for (t = 0; t < 2; t++) {
        write(rfd[t], rbuf[t], rn[t] & 63);
        seekto(rfd[t], 0);
        while ((n = read(rfd[t], (char *)obuf, 128)) > 0)
            write(ofd, (char *)obuf, n);
        close(rfd[t]);
    }
    if (fpos > (unsigned)FILEMAX - rn[0] - rn[1])
        fail("the program is larger than a file can be", "");
    fpos = fpos + rn[0] + rn[1];
    seekto(ofd, head + 4);
    put2(rn[0]);
    put2(rn[1]);
    oflush();
    seekto(ofd, fpos);
}

void record_out(unsigned at, int part)          /* a far call record: rst #20, the place, the part */
{
    putb(0xE7);
    put2(at);
    putb(part);
}

void several(void)              /* the program in parts */
{
    unsigned i, at, size, end, head;
    int n, b, k;
    unsigned pat[12];           /* what cc2 fills in in the library: the places, and the bytes */
    int val[12];
    close(lfd);
    close(0);                   /* (a process has eight files: with those cc was started with there may be none left) */
    library(LIBPARTS, 2);
    recs = 4 + dlen;
    for (i = 0; i < nlab; i++)
        if (lsec[i] == S_LIB)
            lsec[i] = 0;
    dsize = pc[1];
    size = pc[0];
    gen(tail);                  /* pass 0 still: where the functions are in this library */
    pc[0] = size;
    dhead = recs + 4 * (MAXPARTS + nf);
    divide();
    end = dhead + dsize + bss + FARSTACK;       /* the private memory: then the heap, and the stack from its end */
    if (end < bss || end > 95 * 256 - 1024)
        fail("the data does not fit in the memory of a program", "");
    pages = pages + (end + 255) / 256;
    if (pages > 96)
        pages = 96;

    ofd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (ofd < 0)
        fail("cannot write ", outname);
    putb('L');                  /* the header of an LX 2 file */
    putb('X');
    putb(2);
    putb(pages);
    putb(np);
    putb(0);
    put2(0);
    put2(lsize + pst[1] + recs);
    put2(MAXPARTS + nf);
    put2(0);
    put2(0);
    fpos = 16;
    irpos = 2;
    for (cur = 0; cur < np; cur++) {
        base[0] = lsize - pst[cur];
        base[1] = lsize + pst[1] + dhead;
        size = lsize + pst[cur + 1] - pst[cur];
        for (n = 0; n < 2; n++) {
            rn[n] = 0;
            rend[n] = 0;
            rfd[n] = open(n ? TABFILE "2" : TABFILE, O_RDWR | O_CREAT | O_TRUNC, 0600);
            if (rfd[n] < 0)
                fail("cannot write ", TABFILE);
        }
        head = fpos;
        put2(cur ? size : size + dhead + dsize);
        put2(0);
        put2(0);
        put2(0);
        fpos = fpos + 8 + size;
        /* the library. Its start-up code (part 0; sdk/lib/crt0.asm): ld hl,__dimg / ld de,__data /
           ld bc,what the data starts as / ldir / ... / ld bc,the zeroes behind it - 1 / ldir / ld hl,its end */
        for (n = 0; n < 5; n++) {
            i = n == 0 ? size : n == 1 ? dhead + dsize : n == 2 ? bss + FARSTACK - 1 : n == 3 ? end : record(mainlab);
            at = n == 0 ? 2 : n == 1 ? 8 : n == 2 ? 18 : n == 3 ? 23 : mainop;
            pat[2 * n] = at;
            pat[2 * n + 1] = at + 1;
            val[2 * n] = i;
            val[2 * n + 1] = i >> 8;
        }
        pat[10] = partop;
        val[10] = cur;
        pat[11] = partsop;
        val[11] = np;
        reread(lfd, lstart);
        k = 0;
        for (i = 0; i < lsize; i++) {
            b = getb();
            if (k < 12 && i == pat[k])
                b = val[k++];
            putb(b);
        }
        for (i = 0; i < lrel; i++)
            addrel(0, get2());
        for (i = 0; i < ldrel; i++)
            addrel(1, get2());
        pass = 1;
        gen(irpos);
        if (!cur) {             /* what the private memory starts as: the far stack's pointer and limit, */
            addrel(1, size);
            addrel(1, size + 2);
            put2(end - FARSTACK);
            put2(end);
            reread(lfd, lstart + lsize + 2 * (lrel + ldrel));
            for (i = 0; i < dlen; i++)          /* the library's, */
                putb(getb());
            for (n = 0; n < MAXPARTS; n++)      /* the records of the parts and of the functions, */
                record_out(0, n < np ? n : 0);
            k = 0;
            for (n = 0; n < nf; n++) {
                while (lab[fl[n]] >= pst[k + 1])
                    k++;
                record_out(lab[fl[n]] - pst[k] + lsize, k);
            }
            at = irpos;
            pass = 2;
            gen(2);                             /* and the program's own */
            irpos = at;
            fpos = fpos + dhead + dsize;
        }
        tables(head);
    }
    close(ofd);
    strcat(outname, ".map");
    ofd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (ofd >= 0) {
        mstr("LXMAP 1\nR");
        mhex(recs);
        putb('\n');
        pass = 5;
        irpos = 2;
        for (cur = 0; cur < np; cur++) {
            base[0] = lsize - pst[cur];
            putb('P');
            mdec(cur);
            putb('\n');
            libnames();
            gen(irpos);
            if (cur + 1 < np) {         /* (the last one went on through the names) */
                at = irpos;
                gen(tail);
                irpos = at;
            }
            putb('e');
            mhex(lsize + pst[cur + 1] - pst[cur]);
            putb('\n');
        }
        oflush();
        close(ofd);
    }
    outname[strlen(outname) - 4] = 0;
    unlink(IRFILE);
    unlink(TABFILE);
    unlink(TABFILE "2");
    printf("%s: %u bytes in %d parts, ", outname, fpos, np);
    printf("%u of data, %d pages of memory\n", end, pages);
}

int main(void)
{
    unsigned i, total;
    int n, b;
    irfd = open(IRFILE, O_RDONLY, 0);
    if (irfd < 0) {
        puts("cc2: run cc, which starts cc2 itself");
        return 1;
    }
    library(LIBFILE, 1);
    reread(irfd, 0);
    nlab = get2();
    lab = (unsigned *)malloc(nlab * sizeof(unsigned));
    lsec = malloc(nlab);
    fl = (int *)malloc(MAXF * sizeof(int));
    if (!lab || !lsec || !fl)
        fail("out of memory", "");
    memset(lsec, 0, nlab);
    n = 0;
    for (b = 0; b < I_COUNT - I_FRAME; b++) {
        tix[b] = n;
        n = n + (tp[n] & 31) + 1;
    }

    gen(2);                     /* pass 0: the sizes, the labels */
    if (!mainlab)
        fail("no main()", "");
    base[0] = lsize;
    base[1] = lsize + pc[0];
    total = base[1] + pc[1];
    if (total + bss > PARTMAX || total + bss < total || total < base[1] || base[1] < lsize) {
        several();
        return 0;
    }
    for (i = 0; i < nlab; i++) {
        if (lsec[i] == S_CODE)
            lab[i] = lab[i] + base[0];
        else if (lsec[i] == S_DATA)
            lab[i] = lab[i] + base[1];
        else if (lsec[i] == S_BSS)
            lab[i] = lab[i] + total;
    }

    ofd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0755);
    if (ofd < 0)
        fail("cannot write ", outname);
    pass = 1;
    putb('L');                  /* the header of an LX file */
    putb('X');
    putb(1);
    putb(pages);
    put2(total);
    put2(0);
    put2(lrel + 1 + nrel);
    put2(bss);
    put2(0);
    put2(0);
    reread(lfd, lstart);        /* the library, with the call of main filled in */
    for (i = 0; i < lsize; i++) {
        b = getb();
        if (i == mainop)
            b = lab[mainlab];
        else if (i == mainop + 1)
            b = lab[mainlab] >> 8;
        putb(b);
    }
    gen(2);                     /* pass 1: the code */
    pass = 2;
    gen(2);                     /* pass 2: the data */
    reread(lfd, lstart + lsize);
    for (i = 0; i < lrel; i++)
        put2(get2());
    put2(mainop);
    pass = 3;
    gen(2);
    pass = 4;
    gen(2);
    oflush();
    close(ofd);
    strcat(outname, ".map");    /* pass 5: the map, with the functions of the library first */
    ofd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (ofd >= 0) {
        mstr("LXMAP 1\nP 0\n");
        libnames();
        pass = 5;
        gen(2);
        putb('e');
        mhex(total);
        putb('\n');
        oflush();
        close(ofd);
    }
    outname[strlen(outname) - 4] = 0;
    unlink(IRFILE);
    printf("%s: %u bytes of program, %u of zeroed memory\n", outname, total, bss);
    return 0;
}
