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

enum { S_NONE, S_CODE, S_DATA, S_BSS, S_NUM, S_LIB };  /* what a label is */

int tix[I_COUNT - I_FRAME];     /* where each template starts */
int pass;                       /* 0 sizes, 1 code, 2 data, 3 and 4 the addresses in them */
int sect;                       /* 0: in the code, 1: in the data */
unsigned pc[2], base[2];        /* bytes written of each, and where each starts */
unsigned bss, nrel;
unsigned *lab;                  /* the labels: address or value */
char *lsec;
unsigned nlab, mainlab;
int irfd, lfd;
unsigned hlp[NHELP];
unsigned lsize, lrel, mainop, xsize, lstart;    /* of the library file */
char *xt;                       /* its table of names */
char outname[44];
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

void reloc(void)                /* the word that follows is an address */
{
    if (!pass)
        nrel++;
    else if (pass == 3 + sect)
        put2(base[sect] + pc[sect]);
}

void oaddr(int l)               /* the address of label l */
{
    unsigned a = lab[l];
    if (pass && !lsec[l])
        fail("internal error: a label is missing", "");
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
                define(l, S_LIB, (q[n] & 255) | (q[n + 1] & 255) << 8);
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

void mname(unsigned a)          /* the map: "f addr name", the name from the intermediate code */
{
    int n;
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

void gen(void)                  /* once through the intermediate code */
{
    int op, n, b, w;
    unsigned char *p;
    reread(irfd, 2);
    sect = 0;
    pc[0] = 0;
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
                    oaddr(a1);
                else if (b == XD)
                    ob(a1);
                else if (b == XE)
                    ob(a1 + 1);
                else if (b == XV) {
                    ob(lab[a1]);
                    ob(lab[a1] >> 8);
                } else if (b == XM)
                    oaddr(a2);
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
            pages = getb();
            break;
        case I_FUNC:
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
            oaddr(get2());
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
            w = get2();
            if (pass == 5)
                mname(lab[w]);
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

int main(void)
{
    unsigned i, total;
    int n, b;
    irfd = open(IRFILE, O_RDONLY, 0);
    lfd = open(LIBFILE, O_RDONLY, 0);
    if (irfd < 0) {
        puts("cc2: run cc, which starts cc2 itself");
        return 1;
    }
    if (lfd < 0)
        fail("cannot read ", LIBFILE);
    /* the library: "LL", version, routines, size, addresses to adjust, names,
       where main is called, bytes of the names table; then the routines' addresses */
    reread(lfd, 0);
    if (get2() != 0x4C4C || getb() != 1 || getb() != NHELP)
        fail("not the right library: ", LIBFILE);
    lsize = get2();
    lrel = get2();
    get2();
    mainop = get2();
    xsize = get2();
    get2();
    for (n = 0; n < NHELP; n++)
        hlp[n] = get2();
    lstart = 16 + 2 * NHELP;
    xt = malloc(xsize);
    reread(irfd, 0);
    nlab = get2();
    lab = (unsigned *)malloc(nlab * sizeof(unsigned));
    lsec = malloc(nlab);
    if (!xt || !lab || !lsec)
        fail("out of memory", "");
    memset(lsec, 0, nlab);
    seekto(lfd, lstart + lsize + 2 * lrel);
    read(lfd, xt, xsize);
    n = 0;
    for (b = 0; b < I_COUNT - I_FRAME; b++) {
        tix[b] = n;
        n = n + (tp[n] & 31) + 1;
    }

    gen();                      /* pass 0: the sizes, the labels */
    if (!mainlab)
        fail("no main()", "");
    base[0] = lsize;
    base[1] = lsize + pc[0];
    total = base[1] + pc[1];
    for (i = 0; i < nlab; i++) {
        if (lsec[i] == S_CODE)
            lab[i] = lab[i] + base[0];
        else if (lsec[i] == S_DATA)
            lab[i] = lab[i] + base[1];
        else if (lsec[i] == S_BSS)
            lab[i] = lab[i] + total;
    }
    if (total + bss > 15872 || total + bss < total)
        fail("the program is larger than 15872 bytes", "");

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
    gen();                      /* pass 1: the code */
    pass = 2;
    gen();                      /* pass 2: the data */
    reread(lfd, lstart + lsize);
    for (i = 0; i < lrel; i++)
        put2(get2());
    put2(mainop);
    pass = 3;
    gen();
    pass = 4;
    gen();
    oflush();
    close(ofd);
    strcat(outname, ".map");    /* pass 5: the map, with the functions of the library first */
    ofd = open(outname, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (ofd >= 0) {
        mstr("LXMAP 1\nP 0\n");
        for (i = 0; i < xsize; i = i + (xt[i] & 255) + 3) {
            putb('f');
            mhex((xt[i + 1 + (xt[i] & 255)] & 255) | (xt[i + 2 + (xt[i] & 255)] & 255) << 8);
            putb(' ');
            for (b = 0; b < (xt[i] & 255); b++)
                putb(xt[i + 1 + b]);
            putb('\n');
        }
        pass = 5;
        gen();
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
