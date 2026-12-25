/* cc1 - the C compiler of LinCPC, stage 2 of 3: tokens to intermediate code.
 *
 * One pass, no tree: every part of an expression leaves behind where its
 * value is (ek, et, ev) and code is written as late as possible, so that
 * constants and plain variables cost nothing until they are needed.
 * The intermediate code is a stack machine whose top is the Z80's HL;
 * cc2, which is started at the end, turns it into the program.
 *
 * Classes. An object is its fields one after the other, those of the class
 * it extends first. A member function is a function whose first argument is
 * the address of the object ("this", at IX+4); inside it a name is looked
 * for among the locals, then the members, then everything else. A class
 * with virtual functions has a table of their addresses, and each of its
 * objects a pointer to that table, set where the object is made. The one
 * thing that is not done in one pass: a function written inside a class may
 * use members that are declared further down, so its code is skipped and
 * read when the class is complete (the token file is read again from there).
 *
 * References. One is a pointer in memory (a local, an argument, a field,
 * what a function gives back) with TY_REF in its type; whatever names it
 * reads the pointer and goes on with what is there (deref). What a function
 * takes is kept in pt[], so that an argument for a reference goes there as
 * its address; a value for a const reference is put into a nameless local.
 *
 * Several functions of one name. The second one and those after it have
 * numbers behind those of the names, and oname[] says which name each has.
 * Which of them a call means shows only when its arguments are read, so they
 * are read twice: once without code, for their types (dry), and then from
 * the "(" again.
 *
 * This stage is larger than a RAM bank: tools/lcc.py makes a program in two
 * parts of it (see tools/mklx.py), with the functions in the order they have
 * here. What is called most is at the top.
 */
#include "cc.h"

enum { E_VAL, E_CON, E_GLOB, E_LOC, E_IND };    /* the value is: in HL, the constant ev,
                                                   the global with label ev, the local at
                                                   IX+ev, at the address in HL */
enum { G_NONE, G_VAR, G_FUNC, G_CONST, G_CLASS };       /* what a name is */
enum { TY_VOID, TY_CHAR, TY_INT, TY_BOOL, TY_UNS = 4, TY_PTR = 8, TY_PMASK = 56, TY_ARR = 64,
       TY_OBJ = 128,            /* (bool: a char that prints as a number; TY_OBJ: an object
                                   of the class whose number is in bits 8 to 11) */
       TY_REF = 4096, TY_CREF = 8192 };         /* a reference to that, a const one (REF too) */
enum { AR_LVAL = 4096, AR_NULL = 8192 };        /* an argument's type: a variable, the constant 0 */
enum { PR_MORE = 256, PR_ANY = 512 };           /* how many parameters: and more (...), nobody said */
enum { DEFINED = 1, USED = 2, OVER = 8 };      /* (OVER: there are others of its name) */
enum { NLOC = 48, NCASE = 64, NCLS = 16, NMEM = 112, NVT = 48, NDEF = 20, NINIT = 8,
       NPT = 320, NOVL = 40, NSIG = 12, NAST = 40 };
enum { M_FUNC = 1, M_DEF = 2, M_VIRT = 4 };     /* a member: a function, with its code, virtual */
enum { CTOR = -2, DTOR = -3 };  /* a class's constructor and destructor, as names of members */

int tk, tv;                     /* the token, and its value */
unsigned tpos;                  /* where it is in the file of tokens */
int ct;                         /* the type of a constant token */
int line;
char fname[24];
int fseq, lfseq, lline;         /* for the map: files read, and the file and line marked last */
int ek, et, ev, es;             /* the expression just read (es: bytes of an array) */
int pd, pdv;                    /* an operation that is held back */
int noemit;                     /* inside sizeof: no code */
int nlab;                       /* labels given out */
int nnames;
char *gk, *gf;                  /* by name: what it is, DEFINED and USED */
int *gt, *gv, *gs;              /* its type, its label or value, bytes of an array (a function: its place in pt) */
int lid[NLOC], lty[NLOC], lof[NLOC], lsz[NLOC];  /* the locals in sight */
int nloc, frame;
int brkl, contl, retlab, defl;    /* where break, continue, return and default go */
int brkn, contn;                /* the locals in sight where break and continue go to */
int fl;                         /* the label that stands for the frame of the function */
int cval[NCASE], clab[NCASE];   /* the cases of the switches being read */
int ncase;
int isconst;                    /* the type just read said const */
int slen;                       /* bytes of the string strlit() wrote */
char nbuf[66];
/* ---- classes ---- */
int cur = -1;                   /* the class whose member function is being read */
int ncls, nmem, nvt, ninit;
int cm0[NCLS], cm1[NCLS];       /* a class: its own members (the first, behind the last), */
int csz[NCLS], cbase[NCLS];     /* the bytes of an object, the class it extends or -1, */
int cvp[NCLS], cvt[NCLS];       /* where an object keeps the address of the class's table of
                                   virtual functions (-1: there is none), that table's label */
int cv0[NCLS], cvn[NCLS];       /* and the table: its first entry in vt[], how many */
int cname[NCLS], cfn[NCLS];     /* its name; the label of a function of the same name, as
                                   stat() beside struct stat, or 0 */
int vt[NVT];                    /* labels of functions */
int mid[NMEM], mty[NMEM];       /* a member: its name and type, */
int mof[NMEM], msz[NMEM];       /* its place in the object and its bytes (a function: its
                                   label and, if virtual, its place in the table) */
char mk[NMEM];
int mpr[NMEM];                  /* a function: its place in pt */
/* ---- what functions take ---- */
int pt[NPT];                    /* how many parameters, then their types; the same for all that take the same */
int npt = 1;                    /* (0: nothing is known) */
int sig[NSIG], nsig;            /* the types of the parameters that params() has read, how many */
int oname[NOVL], novl;          /* the functions behind the names: which name they have */
int ast[NAST], nast;            /* the types of the arguments that dry() has read */
int rett;                       /* the type of the function being read */
int cfile;                      /* the program is a .c file: f() says nothing about f's parameters */
int dpos[NDEF], dline[NDEF], dm[NDEF];  /* functions written inside a class: read afterwards */
int ginit[NINIT];               /* code that makes the objects outside functions */
char prec[] = {1, 2, 6, 6, 7, 7, 7, 7, 3, 4, 5, 8, 8, 9, 9, 10, 10, 10};   /* from P_LOR on */

void expr(void);
void assign(void);
void unary(void);
void statement(void);
int findmem(int c, int id);
void callm(int m, int c, int direct, int args);
void scoped(int c);
void call(int id);
void construct(int c);
int needs(int c);
void newlocal(int id, int t, int sz);

/* ---- errors ---- */
void quit(void)
{
    close(ofd);
    unlink(IRFILE);
    unlink(TOKFILE);
    unlink(NAMFILE);
    exit(1);
}

void fail(char *msg)
{
    printf("%s:%d: %s\n", fname, line, msg);
    quit();
}

void rdname(int fd)             /* the next name of the names file to nbuf: length, text */
{
    int n;
    read(fd, nbuf, 1);
    n = nbuf[0];
    read(fd, nbuf + 1, n);
    nbuf[n + 1] = 0;
}

void failn(char *msg, int id)
{
    int fd = open(NAMFILE, O_RDONLY, 0);
    if (id >= nnames)
        id = oname[id - nnames];
    do
        rdname(fd);
    while (id--);
    printf("%s:%d: %s%s\n", fname, line, msg, nbuf + 1);
    quit();
}

/* ---- tokens ---- */
void next(void)
{
    int n;
    char *p;
    for (;;) {
        tpos = ibase + ipos;
        tk = getb();
        if (tk == T_LINE)
            line = get2();
        else if (tk == T_FILE) {
            p = fname;
            for (n = getb(); n; n--)
                *p++ = getb();
            *p = 0;
            fseq++;
        } else
            break;
    }
    ct = TY_INT;
    if (tk == T_CHR) {          /* 'a': a number of type char */
        tk = T_NUM;
        ct = TY_CHAR;
    }
    if (tk == T_NUM || tk == T_ID)
        tv = (short)get2();
    else if (tk == T_STR)
        tv = getb();            /* its characters are read by strlit() */
}

void need(int t)
{
    if (tk != t)
        fail(t == P_SEMI ? "; expected" : t == P_RPAR ? ") expected" : "this is not expected here");
    next();
}

void skip(void)                 /* past the token and what belongs to it */
{
    int n;
    if (tk == T_STR)
        for (n = tv; n; n--)
            getb();
    next();
}

void skipto(int open, int close)        /* the token is an opening bracket: behind its partner */
{
    int d = 0;
    do {
        if (tk == open)
            d++;
        else if (tk == close)
            d--;
        else if (tk == T_EOF)
            fail("a bracket is not closed");
        skip();
    } while (d);
}

/* ---- writing code ---- */
void ob(int b)
{
    if (!noemit)
        putb(b);
}

void ow(int w)
{
    ob(w);
    ob(w >> 8);
}

void flush(void)                /* write the operation that was held back */
{
    if (pd) {
        ob(pd);
        if (pd == I_ADDI)
            ow(pdv);
    }
    pd = 0;
}

void hold(int op)               /* op is needed, unless what comes next makes it useless */
{
    flush();
    pd = op;
}

void emit(int op)
{
    if (op == I_JZ || op == I_JNZ) {
        if (pd == I_NOT) {      /* "not" and a jump: the other jump */
            op = I_JZ + I_JNZ - op;
            pd = 0;
        } else if (pd == I_BOOL)
            pd = 0;             /* a jump does not need 0 or 1 */
    }
    flush();
    ob(op);
}

void emitw(int op, int w)
{
    emit(op);
    ow(w);
}

void emitb(int op, int b)
{
    emit(op);
    ob(b);
}

/* ---- types ---- */
int isobj(int t)                /* an object itself: no pointer to one, no array of them */
{
    return (t & (TY_OBJ | TY_PMASK | TY_ARR)) == TY_OBJ;
}

int cls(int t)                  /* the class of an object type */
{
    return (t >> 8) & 15;
}

int tsize(int t)
{
    if (t & (TY_PMASK | TY_REF))
        return 2;
    if (t & TY_OBJ)
        return csz[cls(t)];
    return (t & 3) == TY_INT ? 2 : 1;
}

int byte(int t)                 /* kept in one byte */
{
    return t == TY_CHAR || t == TY_BOOL;
}

int psize(int t)                /* the size of what t points at; 0: not a pointer */
{
    return t & TY_PMASK ? tsize(t - TY_PTR) : 0;
}

int istype(void)
{
    return (tk >= K_VOID && tk <= K_CONST) || tk == K_STRUCT || tk == K_CLASS
           || (tk == T_ID && gk[tv] == G_CLASS);
}

int basetype(void)
{
    int t = TY_INT;
    int u = 0;
    int seen = 0;
    isconst = 0;
    while (istype()) {
        if (tk == T_ID) {       /* the name of a class is a whole type */
            if (!seen) {
                t = TY_OBJ + (gv[tv] << 8);
                next();
            }
            break;
        }
        if (tk != K_CONST && tk != K_STRUCT && tk != K_CLASS)
            seen = 1;
        if (tk == K_VOID)
            t = TY_VOID;
        else if (tk == K_CHAR)
            t = TY_CHAR;
        else if (tk == K_BOOL)
            t = TY_BOOL;
        else if (tk == K_UNSIGNED)
            u = TY_UNS;
        else if (tk == K_CONST)
            isconst = 1;
        next();
    }
    return t == TY_INT ? t + u : t;
}

int stars(int t)                /* the stars behind a type, and the & of a reference */
{
    while (tk == P_MUL) {
        next();
        t = t + TY_PTR;
    }
    if (tk == P_AND) {
        next();
        t = t | TY_REF | (isconst ? TY_CREF : 0);
    }
    return t;
}

int typespec(void)              /* a type with its stars */
{
    int t = stars(basetype());
    if (t & TY_REF)
        fail("a reference cannot be used here");
    return t;
}

/* ---- values ---- */
int func(int id)                /* the label of a function that is called */
{
    if (gk[id] == G_CLASS) {    /* a function with the name of a class: one of the library */
        if (!cfn[gv[id]])
            cfn[gv[id]] = nlab++;
        return cfn[gv[id]];
    }
    if (!gk[id]) {              /* not declared: it returns an int */
        gk[id] = G_FUNC;
        gt[id] = TY_INT;
        gv[id] = nlab++;
    }
    if (gk[id] != G_FUNC)
        failn("not a function: ", id);
    gf[id] = gf[id] | USED;
    return gv[id];
}

void scale(int n)               /* HL = HL * n, the size of what a pointer points at */
{
    if (n == 2)
        emit(I_DBL);
    else if (n > 2) {
        emitw(I_LDDE, n);
        emit(I_MUL);
    }
}

void addr(void)                 /* the address of the variable or object just read to HL */
{
    if (ek == E_GLOB)
        emitw(I_LDA, ev);
    else if (ek == E_LOC)
        emitw(I_LEAL, ev);
    else if (ek != E_IND)
        fail("a variable is needed here");
    ek = E_VAL;
}

void rval(void)                 /* the value to HL */
{
    if (ek != E_CON && isobj(et))
        fail("an object cannot be used as a value: pass a pointer to it");
    if (ek == E_CON)
        emitw(I_LDI, ev);
    else if (et & TY_ARR) {     /* an array is its address */
        if (ek == E_GLOB)
            emitw(I_LDA, ev);
        else if (ek == E_LOC)
            emitw(I_LEAL, ev);
        et = et - TY_ARR + TY_PTR;
    } else if (ek == E_GLOB)
        emitw(byte(et) ? I_LDGC : I_LDG, ev);
    else if (ek == E_LOC)
        emitb(byte(et) ? I_LDLC : I_LDL, ev);
    else if (ek == E_IND)
        emit(byte(et) ? I_LDINDC : I_LDIND);
    ek = E_VAL;
}

void deref(void)                /* what was read is a reference: on to what it stands for */
{
    int t = et;
    if (t & TY_REF) {
        et = TY_INT;
        rval();
        ek = E_IND;
        et = t & ~(TY_REF | TY_CREF);
    }
}

void lvalue(void)
{
    if (ek < E_GLOB || (et & TY_ARR))
        fail("this cannot be given a value");
}

void store(int k, int t, int v) /* HL to the place (k, t, v); for E_IND its address is on the stack */
{
    if (k == E_GLOB)
        emitw(byte(t) ? I_STGC : I_STG, v);
    else if (k == E_LOC)
        emitb(byte(t) ? I_STLC : I_STL, v);
    else
        emit(byte(t) ? I_STINDC : I_STIND);
    ek = E_VAL;
    et = t;
}

int fold(int op, int a, int b)  /* a op b, both constants */
{
    switch (op) {
    case P_ADD: a = a + b; break;
    case P_SUB: a = a - b; break;
    case P_MUL: a = a * b; break;
    case P_DIV:
    case P_MOD:
        if (!b)
            fail("division by zero");
        a = op == P_DIV ? a / b : a % b;
        break;
    case P_AND: a = a & b; break;
    case P_OR: a = a | b; break;
    case P_XOR: a = a ^ b; break;
    case P_SHL: a = a << b; break;
    case P_SHR: a = a >> b; break;
    case P_EQ: a = a == b; break;
    case P_NE: a = a != b; break;
    case P_LT: a = a < b; break;
    case P_GT: a = a > b; break;
    case P_LE: a = a <= b; break;
    case P_GE: a = a >= b; break;
    }
    return (short)a;
}

/* The right operand of op has just been read. The left one, of type lt, is
   the constant lv (lc), or it is in HL with its push held back, or it is on
   the stack. Write  left op right. */
void apply(int op, int lt, int lc, int lv)
{
    int rt, ls, rs, io;
    rt = et;
    if (lc && ek == E_CON) {
        ev = fold(op, lv, ev);
        et = TY_INT;
        return;
    }
    ls = psize(lt);
    rs = psize(rt);
    if (lc) {                   /* constant op value */
        rval();
        rs = psize(et);
        rt = et;
        if (op == P_ADD && rs > 1)
            lv = lv * rs;
        emitw(I_LDDE, lv);
        if (op != P_ADD && op != P_MUL && op != P_EQ && op != P_NE && (op < P_OR || op > P_AND))
            emit(I_EX);         /* the order matters: left to HL */
    } else if (ek == E_CON && pd == I_PUSH) {   /* value op constant: no push at all */
        pd = 0;
        if (op == P_ADD || op == P_SUB) {
            if (ls > 1)
                ev = ev * ls;
            emitw(I_ADDI, op == P_ADD ? ev : -ev);
            ek = E_VAL;
            et = lt;
            return;
        }
        emitw(I_LDDE, ev);
    } else {
        rval();
        rs = psize(et);
        rt = et;
        if ((op == P_ADD || op == P_SUB) && ls && !rs)
            scale(ls);
        emit(I_POPL);
        if (op == P_ADD && rs && !ls) {
            if (rs > 2)
                fail("write pointer + number, not number + pointer");
            scale(rs);
        }
    }
    io = I_EQ + op - P_EQ;
    if ((lt | rt) & (TY_UNS | TY_PMASK)) {      /* unsigned */
        if (op >= P_LT && op <= P_GE)
            io = I_ULT + op - P_LT;
        else if (op == P_DIV)
            io = I_UDIV;
        else if (op == P_MOD)
            io = I_UMOD;
        et = TY_INT + TY_UNS;
    } else
        et = TY_INT;
    if (op == P_SHR && (lt & TY_UNS))
        io = I_SHR;
    emit(io);
    ek = E_VAL;
    if (op <= P_GE)
        et = TY_BOOL;
    else if (op == P_ADD || op == P_SUB) {
        if (ls && rs) {         /* pointer - pointer: how many elements */
            et = TY_INT;
            if (ls == 2) {
                emitw(I_LDDE, 1);
                emit(I_SAR);
            } else if (ls > 2) {
                emitw(I_LDDE, ls);
                emit(I_DIV);
            }
        } else if (ls)
            et = lt;
        else if (rs)
            et = rt;
    }
}

int strlit(int l)               /* the string(s) at the token as data with label l (0: a new one) */
{
    int n;
    if (!l)
        l = nlab++;
    ob(I_DATA);
    ob(I_LABEL);
    ow(l);
    slen = 1;
    while (tk == T_STR) {
        ob(I_DB);
        ob(tv);
        slen = slen + tv;
        for (n = tv; n; n--)
            ob(getb());
        next();
    }
    ob(I_DB);
    ob(1);
    ob(0);
    ob(I_CODE);
    return l;
}

/* ---- arguments: references, and which function is meant ---- */
int related(int a, int p)       /* is class a the class p, or one that extends it? */
{
    a = cls(a);
    p = cls(p);
    while (a >= 0 && a != p)
        a = cbase[a];
    return a >= 0;
}

int fits(int a, int p)          /* an argument of type a (with AR_) for a parameter of type p: how badly, -1: not */
{
    int ref = p & TY_REF;
    int more = p & TY_CREF ? 1 : 0;     /* (a const reference: after one that is not) */
    int t = a & ~(AR_LVAL | AR_NULL);
    p = p & ~(TY_REF | TY_CREF);
    if (t & TY_ARR) {
        t = t - TY_ARR + TY_PTR;
        a = t;
    }
    if (ref && !more && !(a & AR_LVAL))
        return -1;
    if (t == p)
        return more;
    if (isobj(t) || isobj(p))
        return isobj(t) && isobj(p) && related(t, p) ? 8 : -1;
    if (ref && !more)
        return -1;
    if (p & TY_PMASK) {
        if (!(t & TY_PMASK))
            return a & AR_NULL ? 8 : -1;
        if (p == TY_VOID + TY_PTR)
            return 9;
        return (t & p & TY_OBJ) && (t & TY_PMASK) == TY_PTR && (p & TY_PMASK) == TY_PTR && related(t, p) ? 8 : -1;
    }
    if (t & TY_PMASK)
        return p == TY_BOOL ? 12 : -1;
    return more + (byte(t) && p == TY_INT ? 4 : 8);
}

int suits(int pr, int n)        /* the last n types of ast[] for the function at pr: how badly, -1: they do not */
{
    int i, k, s;
    int want = pt[pr] & 255;
    if (!pr || pt[pr] & PR_ANY)
        return 100;
    if (n < want || (n > want && !(pt[pr] & PR_MORE)))
        return -1;
    s = pt[pr] & PR_MORE ? 50 : 0;
    for (i = 0; i < want; i++) {
        k = fits(ast[nast - n + i], pt[pr + 1 + i]);
        if (k < 0)
            return -1;
        s = s + k;
    }
    return s;
}

int dry(void)                   /* the arguments in brackets, only for their types (ast): how many. The "(" is
                                   the token before and after */
{
    unsigned at = tpos;
    int ln = line;
    int held = pd;
    int n = 0;
    int t;
    noemit++;
    next();
    if (tk != P_RPAR)
        for (;;) {
            assign();
            t = et;
            if (ek >= E_GLOB)
                t = t | AR_LVAL;
            else if (ek == E_CON && !ev)
                t = t | AR_NULL;
            if (nast == NAST)
                fail("too many arguments");
            ast[nast++] = t;
            n++;
            if (tk != P_COMMA)
                break;
            next();
        }
    noemit--;
    pd = held;
    reread(ifd, at);
    next();
    line = ln;
    return n;
}

int tmpl;                       /* label of a place that a value goes through on its way (refto), 0: none yet */
int best, bests, best2;         /* the function that fits best, how badly, and is there another as good? */

void weigh(int f, int pr, int n)
{
    int s = suits(pr, n);
    if (s < 0)
        return;
    if (best >= 0 && s == bests)
        best2 = 1;
    if (best < 0 || s < bests) {
        best = f;
        bests = s;
        best2 = 0;
    }
}

void chosen(int id, int n)      /* all have been weighed */
{
    nast = nast - n;
    if (best < 0)
        failn("no function of this name takes these arguments: ", id);
    if (best2)
        failn("more than one function takes these arguments: ", id);
}

int other(int id, int f)        /* the function called id that comes after f, or 0 */
{
    for (f = f < nnames ? 0 : f - nnames + 1; f < novl; f++)
        if (oname[f] == id)
            return nnames + f;
    return 0;
}

int which(int id)               /* function id is called, the token is "(": which of those of its name */
{
    int n, f;
    if (gk[id] != G_FUNC || !(gf[id] & OVER))
        return id;
    n = dry();
    best = -1;
    for (f = id; f; f = other(id, f))
        weigh(f, gs[f], n);
    chosen(id, n);
    return best;
}

int whichm(int m, int args)     /* the same for member m; args: there are some in brackets */
{
    int c, n, k;
    for (c = 0; m < cm0[c] || m >= cm1[c]; c++)
        ;
    for (k = cm0[c]; k < cm1[c] && (k == m || mid[k] != mid[m]); k++)
        ;
    if (k == cm1[c])
        return m;
    n = args && tk == P_LPAR ? dry() : 0;
    best = -1;
    for (k = cm0[c]; k < cm1[c]; k++)
        if (mid[k] == mid[m])
            weigh(k, mpr[k], n);
    if (mid[m] < 0 && (best < 0 || best2))
        fail("no constructor, or more than one, takes these arguments");
    chosen(mid[m], n);
    return best;
}

void refto(int t)               /* the address of what was read, for a reference of type t, to HL */
{
    int a = et;
    int p = t & ~(TY_REF | TY_CREF);
    if (ek >= E_GLOB && (a == p || (isobj(a) && isobj(p) && related(a, p)))) {
        addr();
        return;
    }
    if (!(t & TY_CREF) || isobj(p) || isobj(a))
        fail(isobj(p) ? "a reference needs an object of its class" : "a reference needs a variable of its type");
    rval();                     /* a value: into a nameless local, and the address of that */
    if (byte(p))
        emit(I_ZEXT);
    frame = frame + 2;
    a = -frame;
    if (a >= -128)
        emitb(I_STL, a);
    else {                      /* (too far from IX) */
        if (!tmpl && !noemit) {
            tmpl = nlab++;
            ob(I_BSS);
            ow(tmpl);
            ow(2);
        }
        emitw(I_STG, tmpl);
        emitw(I_LEAL, a);
        emit(I_PUSH);
        emitw(I_LDG, tmpl);
        emit(I_STIND);
    }
    emitw(I_LEAL, a);
    ek = E_VAL;
}

void arg(int pr, int i)         /* an argument, number i of the function at pr in pt: its value or address to HL */
{
    int p = 0;
    assign();
    if (pr && i < (pt[pr] & 255))
        p = pt[pr + 1 + i];
    if (p & TY_REF)
        refto(p);
    else
        rval();
}

void call(int id)               /* function id is called: the token is "(" */
{
    int n = 0;
    int l, pr;
    id = which(id);
    l = func(id);
    pr = gk[id] == G_FUNC ? gs[id] : 0;
    next();
    if (tk != P_RPAR)
        for (;;) {
            arg(pr, n);
            n++;
            if (tk != P_COMMA)
                break;
            emit(I_PUSH);
            next();
        }
    need(P_RPAR);
    if (n)
        emitb(I_ARGS, n);
    emitw(I_CALL, l);
    if (n)
        emitb(I_DROP, n);
    ek = E_VAL;
    et = gk[id] == G_CLASS ? TY_INT : gt[id];
    deref();
}

void primary(void)
{
    int id, n, l;
    if (tk == T_NUM || tk == K_TRUE || tk == K_FALSE) {
        ek = E_CON;
        ev = tk == T_NUM ? tv : tk == K_TRUE;
        et = tk == T_NUM ? ct : TY_BOOL;
        next();
        return;
    }
    if (tk == T_STR) {
        emitw(I_LDA, strlit(0));
        ek = E_VAL;
        et = TY_CHAR + TY_PTR;
        return;
    }
    if (tk == P_LPAR) {
        next();
        if (istype()) {         /* a cast */
            l = typespec();
            need(P_RPAR);
            unary();
            if (ek == E_CON) {
                if (byte(l))
                    ev = ev & 255;
            } else {
                rval();
                if (byte(l))
                    emit(I_ZEXT);
            }
            et = l;
            return;
        }
        expr();
        need(P_RPAR);
        return;
    }
    if (tk == K_THIS && cur >= 0) {
        next();
        ek = E_LOC;
        et = TY_OBJ + TY_PTR + (cur << 8);
        ev = 4;
        return;
    }
    if (tk != T_ID)
        fail("an expression is expected here");
    id = tv;
    next();
    for (n = nloc; n--;)
        if (lid[n] == id) {
            ek = E_LOC;
            et = lty[n];
            ev = lof[n];
            es = lsz[n];
            if ((ev < -128 || ev > 126) && !(et & TY_ARR)) {
                emitw(I_LEAL, ev);      /* too far from IX: through its address */
                ek = E_IND;
            }
            deref();
            return;
        }
    if (gk[id] == G_CLASS && tk == P_SCOPE) {
        scoped(gv[id]);
        return;
    }
    if (cur >= 0 && (n = findmem(cur, id)) >= 0) {      /* a member of this object */
        emitb(I_LDL, 4);
        if (mk[n] & M_FUNC)
            callm(n, cur, 0, 1);
        else {
            if (mof[n])
                emitw(I_ADDI, mof[n]);
            ek = E_IND;
            et = mty[n];
            es = msz[n];
            deref();
        }
        return;
    }
    if (tk == P_LPAR) {
        call(id);
        return;
    }
    if (gk[id] == G_CONST) {
        ek = E_CON;
        ev = gv[id];
        et = TY_INT;
    } else if (gk[id] == G_VAR) {
        gf[id] = gf[id] | USED;
        ek = E_GLOB;
        et = gt[id];
        ev = gv[id];
        es = gs[id];
    } else
        failn("not declared: ", id);
}

void incdec(int step, int post) /* ++ and --, before or behind */
{
    int k = ek;
    int t = et;
    int v = ev;
    lvalue();
    if (psize(t) > 1)
        step = step * psize(t);
    if (k == E_IND)
        emit(I_PUSH);
    rval();
    emitw(I_ADDI, step);
    store(k, t, v);
    if (post) {                 /* the value is the old one, if anybody wants it */
        hold(I_ADDI);
        pdv = -step;
    } else if (byte(t))
        emit(I_ZEXT);
}

void postfix(void)
{
    int lt, m;
    primary();
    for (;;) {
        if (tk == P_DOT || tk == P_ARROW) {
            if (tk == P_ARROW) {
                rval();
                if (!(et & TY_PMASK))
                    fail("-> needs a pointer to an object");
                et = et - TY_PTR;
                ek = E_IND;
            }
            if (!isobj(et))
                fail(". and -> need an object");
            lt = cls(et);
            next();
            if (tk != T_ID || (m = findmem(lt, tv)) < 0)
                fail("the class has no such member");
            next();
            if (mk[m] & M_FUNC) {
                addr();
                callm(m, lt, 0, 1);
            } else if (ek == E_LOC && ev + mof[m] < 127) {
                ev = ev + mof[m];       /* a field of a local object is a local */
                et = mty[m];
                es = msz[m];
                deref();
            } else {
                addr();
                if (mof[m])
                    emitw(I_ADDI, mof[m]);
                ek = E_IND;
                et = mty[m];
                es = msz[m];
                deref();
            }
        } else if (tk == P_LBRACK) {
            rval();
            lt = et;
            if (!(lt & TY_PMASK))
                fail("[ ] needs an array or a pointer");
            next();
            hold(I_PUSH);
            expr();
            need(P_RBRACK);
            apply(P_ADD, lt, 0, 0);
            ek = E_IND;
            et = lt - TY_PTR;
        } else if (tk == P_INC || tk == P_DEC) {
            incdec(tk == P_INC ? 1 : -1, 1);
            next();
        } else
            return;
    }
}

void unary(void)
{
    int op = tk;
    int t;
    if (op == P_SUB || op == P_NOT || op == P_COM || op == P_ADD) {
        next();
        unary();
        if (ek == E_CON) {
            ev = (short)(op == P_SUB ? -ev : op == P_NOT ? !ev : op == P_COM ? ~ev : ev);
            et = op == P_NOT ? TY_BOOL : TY_INT;
        }
        else if (op != P_ADD) {
            rval();
            if (op == P_NOT)
                hold(I_NOT);
            else
                emit(op == P_SUB ? I_NEG : I_COM);
            et = op == P_NOT ? TY_BOOL : TY_INT;
        }
    } else if (op == P_MUL) {
        next();
        unary();
        rval();
        if (!(et & TY_PMASK))
            fail("* needs a pointer");
        et = et - TY_PTR;
        ek = E_IND;
    } else if (op == P_AND) {
        next();
        unary();
        if (ek == E_GLOB)
            emitw(I_LDA, ev);
        else if (ek == E_LOC)
            emitw(I_LEAL, ev);
        else if (ek != E_IND)
            fail("& needs a variable");
        if (et & TY_ARR)
            et = et - TY_ARR;
        et = et + TY_PTR;
        ek = E_VAL;
    } else if (op == P_INC || op == P_DEC) {
        next();
        unary();
        incdec(op == P_INC ? 1 : -1, 0);
    } else if (op == K_SIZEOF) {
        next();
        t = pd;
        noemit++;
        if (tk == P_LPAR) {
            next();
            if (istype()) {
                et = typespec();
                if (tk == P_LBRACK)
                    fail("sizeof(type[n]) is not supported");
            } else
                expr();
            need(P_RPAR);
        } else
            unary();
        noemit--;
        pd = t;
        ev = et & TY_ARR ? es : tsize(et);
        ek = E_CON;
        et = TY_INT;
    } else if (op == K_NEW) {
        next();
        t = typespec();
        if (tk == P_LBRACK) {
            if (isobj(t) && needs(cls(t)))
                fail("an array of objects with a constructor is not supported");
            next();
            expr();
            need(P_RBRACK);
            rval();
            scale(tsize(t));
            op = 0;
        } else
            emitw(I_LDI, tsize(t));
        emitb(I_ARGS, 1);
        emitw(I_CALL, func(N_MALLOC));
        emitb(I_DROP, 1);
        if (op && isobj(t)) {   /* new Class(arguments) */
            if (needs(cls(t))) {
                emit(I_PUSH);
                construct(cls(t));
                emit(I_POPL);
            } else
                construct(cls(t));
        }
        ek = E_VAL;
        et = t + TY_PTR;
    } else
        postfix();
}

void binary(int minp)           /* operators of precedence minp and up */
{
    int op, p, lt, lc, lv;
    unary();
    while (tk >= P_LOR && tk <= P_MOD && prec[tk - P_LOR] >= minp) {
        op = tk;
        p = prec[op - P_LOR];
        next();
        if (op <= P_LAND) {     /* && and ||: the rest may not be run at all */
            lt = nlab++;
            for (;;) {
                rval();
                if (pd == I_NOT)    /* the jump takes the value along: it must be the "not" one */
                    flush();
                emitw(op == P_LAND ? I_JZ : I_JNZ, lt);
                binary(p + 1);
                if (tk != op)
                    break;
                next();
            }
            rval();
            emitw(I_LABEL, lt);
            hold(I_BOOL);
            et = TY_BOOL;
            continue;
        }
        lc = ek == E_CON;
        lv = ev;
        if (!lc) {
            rval();
            hold(I_PUSH);
        }
        lt = et;
        binary(p + 1);
        apply(op, lt, lc, lv);
    }
}

void assign(void)
{
    int k, t, v, op;
    binary(1);
    if (tk == P_QUEST) {        /* a ? b : c */
        next();
        v = nlab;
        nlab = nlab + 2;
        rval();
        emitw(I_JZ, v);
        expr();
        rval();
        t = et;
        need(P_COLON);
        emitw(I_JP, v + 1);
        emitw(I_LABEL, v);
        assign();
        rval();
        emitw(I_LABEL, v + 1);
        et = t;
    } else if (tk == P_ASSIGN && isobj(et)) {   /* object = object: its bytes */
        t = et;
        addr();
        emit(I_PUSH);
        next();
        assign();
        if (et != t)
            fail("the two sides are not objects of the same class");
        addr();
        emit(I_PUSH);
        emitw(I_LDI, tsize(t));
        emitb(I_ARGS, 3);
        emitw(I_CALL, func(N_MEMCPY));
        emitb(I_DROP, 3);
        et = TY_VOID;
    } else if (tk == P_ASSIGN || (tk >= P_ORA && tk <= P_MODA)) {
        lvalue();
        k = ek;
        t = et;
        v = ev;
        op = tk;
        next();
        if (k == E_IND)
            emit(I_PUSH);       /* the address, for the store */
        if (op == P_ASSIGN) {
            assign();
            rval();
        } else {
            rval();
            hold(I_PUSH);
            assign();
            apply(op - P_ORA + P_OR, t, 0, 0);
        }
        store(k, t, v);
        if (byte(t))            /* the value is the char stored: 250 + 10 is 4 */
            emit(I_ZEXT);
    }
}

void expr(void)
{
    assign();
    while (tk == P_COMMA) {
        next();
        if (pd != I_PUSH)
            pd = 0;             /* nobody wants the value before the comma */
        assign();
    }
}

int constant(void)
{
    binary(1);
    if (ek != E_CON)
        fail("a constant is needed here");
    return ev;
}

/* ---- objects ---- */
int findmem(int c, int id)      /* member id of class c or of a class it extends; -1: none */
{
    int m;
    while (c >= 0) {
        for (m = cm1[c]; m-- > cm0[c];)
            if (mid[m] == id)
                return m;
        c = cbase[c];
    }
    return -1;
}

int needs(int c)                /* making an object of class c takes code */
{
    return cvp[c] >= 0 || findmem(c, CTOR) >= 0;
}

/* Call member function m for the object of class c whose address is in HL.
   args: the arguments follow in brackets, if there are any. direct: the
   function itself, even if it is virtual. */
void callm(int m, int c, int direct, int args)
{
    int n = 1;
    m = whichm(m, args);
    if (args && tk == P_LPAR) {
        next();
        if (tk != P_RPAR)
            for (;;) {
                emit(I_PUSH);
                arg(mpr[m], n - 1);
                n++;
                if (tk != P_COMMA)
                    break;
                next();
            }
        need(P_RPAR);
    }
    emitb(I_ARGS, n);
    if ((mk[m] & M_VIRT) && !direct) {
        emitw(I_CALLV, cvp[c]);
        ow(msz[m] * 2);
    } else
        emitw(I_CALL, mof[m]);
    emitb(I_DROP, n);
    ek = E_VAL;
    et = mty[m];
    deref();
}

void scoped(int c)              /* ::function(...) of class c for this object; the token is "::" */
{
    int m;
    next();
    if (cur < 0 || tk != T_ID || (m = findmem(c, tv)) < 0 || !(mk[m] & M_FUNC))
        fail("a member function of this object is expected here");
    next();
    emitb(I_LDL, 4);
    callm(m, c, 1, 1);
}

/* The memory at the address in HL becomes an object of class c: it gets the
   address of the class's table of virtual functions, and the constructor
   runs, with the arguments in brackets if there are any. */
void construct(int c)
{
    int m = findmem(c, CTOR);
    if (cvp[c] >= 0) {
        emit(I_PUSH);
        if (cvp[c])
            emitw(I_ADDI, cvp[c]);
        emit(I_PUSH);
        emitw(I_LDA, cvt[c]);
        emit(I_STIND);
        emit(I_POPL);
    }
    if (m >= 0)
        callm(m, c, 1, 1);
    else if (tk == P_LPAR) {
        next();
        need(P_RPAR);
    }
}

int unwind(int to, int run)     /* the locals from number `to` on that have a destructor:
                                   how many there are; run: call the destructors */
{
    int i, m;
    int n = 0;
    for (i = nloc; i-- > to;)
        if (isobj(lty[i]) && (m = findmem(cls(lty[i]), DTOR)) >= 0) {
            n++;
            if (run) {
                emitw(I_LEAL, lof[i]);
                callm(m, cls(lty[i]), 1, 0);
                pd = 0;
            }
        }
    return n;
}

/* ---- statements ---- */
void test(int l)                /* ( condition ): go to l when it is false */
{
    need(P_LPAR);
    expr();
    need(P_RPAR);
    if (ek == E_CON) {
        if (!ev)
            emitw(I_JP, l);
    } else {
        rval();
        emitw(I_JZ, l);
    }
}

void newlocal(int id, int t, int sz)
{
    if (nloc == NLOC)
        fail("too many local variables");
    frame = frame + sz;
    lid[nloc] = id;
    lty[nloc] = t;
    lof[nloc] = -frame;
    lsz[nloc] = sz;
    nloc++;
}

void localdecl(void)
{
    int base, t, id, sz, k;
    base = basetype();
    if (tk == P_SCOPE) {        /* Class::function(...); for this object */
        scoped(cls(base));
        pd = 0;
        need(P_SEMI);
        return;
    }
    if (tk == P_LPAR && isobj(base)) {  /* stat(...); the function, not the struct */
        call(cname[cls(base)]);
        pd = 0;
        need(P_SEMI);
        return;
    }
    for (;;) {
        t = stars(base);
        if (tk != T_ID)
            fail("a name is expected here");
        id = tv;
        next();
        sz = tsize(t);
        if (t & TY_REF) {       /* a reference: a pointer to what is behind the = */
            newlocal(-1, TY_INT, 2);    /* (its name counts from the next statement on) */
            k = frame;
            need(P_ASSIGN);
            if (k > 128) {
                emitw(I_LEAL, -k);
                emit(I_PUSH);
            }
            assign();
            refto(t);
            store(k > 128 ? E_IND : E_LOC, TY_INT, -k);
            pd = 0;
            lid[nloc - 1] = id;
            lty[nloc - 1] = t;
            if (tk != P_COMMA)
                break;
            next();
            continue;
        }
        if (tk == P_LBRACK) {
            next();
            sz = sz * constant();
            need(P_RBRACK);
            t = t | TY_ARR;
        }
        newlocal(id, t, sz);
        if ((t & TY_OBJ) && !(t & TY_PMASK)) {
            if (needs(cls(t))) {
                if (t & TY_ARR)
                    fail("an array of objects with a constructor is not supported");
                emitw(I_LEAL, -frame);
            }
            if (!(t & TY_ARR)) {
                construct(cls(t));
                pd = 0;
            }
        }
        if (tk == P_ASSIGN) {
            if ((t & TY_ARR) || isobj(t))
                fail("give a local array or object its values with code");
            next();
            k = E_LOC;
            sz = -frame;        /* (the value may need nameless locals: frame grows) */
            if (frame > 128) {
                emitw(I_LEAL, -frame);
                emit(I_PUSH);
                k = E_IND;
            }
            assign();
            rval();
            store(k, t, sz);
            pd = 0;
        }
        if (tk != P_COMMA)
            break;
        next();
    }
    need(P_SEMI);
}

void stream(int out)            /* cout << a << b;   cin >> a >> b; */
{
    int t, id, k, v;
    next();
    if (!out)
        emitw(I_CALL, func(N_FLUSH));
    while (tk == (out ? P_SHL : P_SHR)) {
        next();
        if (out) {
            if (tk == T_ID && tv == N_ENDL) {
                next();
                emitw(I_LDI, 10);
                t = TY_CHAR;
            } else {
                binary(9);
                rval();
                t = et;
            }
            id = N_PINT;
            if (t == TY_CHAR) {
                emit(I_AL);
                id = N_PUTC;
            } else if (t == TY_CHAR + TY_PTR)
                id = N_PSTR;
            else if (t & TY_PMASK)
                id = N_PHEX;
            else if (t & TY_UNS)
                id = N_PUNS;
            emitw(I_CALL, func(id));
        } else {
            unary();
            if ((et & TY_ARR) || et == TY_CHAR + TY_PTR) {
                rval();
                emitw(I_CALL, func(N_CINS));
            } else {
                lvalue();
                k = ek;
                t = et;
                v = ev;
                if (k == E_IND)
                    emit(I_PUSH);
                emitw(I_CALL, func(N_CINI));
                store(k, t, v);
            }
        }
    }
    need(P_SEMI);
    if (out)
        emitw(I_CALL, func(N_FLUSH));
}

void mark(void)                 /* for the map: the code of this line starts here */
{
    int n;
    if (line == lline && fseq == lfseq)
        return;
    flush();
    if (fseq != lfseq) {
        ob(I_SRC);
        n = strlen(fname);
        ob(n);
        for (n = 0; fname[n]; n++)
            ob(fname[n]);
        lfseq = fseq;
    }
    ob(I_LINE);
    ow(line);
    lline = line;
}

void statement(void)
{
    int l, b, c, n, d, i, bn, cn;
    mark();
    if (istype()) {
        localdecl();
        return;
    }
    l = nlab;
    b = brkl;
    c = contl;
    n = nloc;
    bn = brkn;
    cn = contn;
    switch (tk) {
    case P_LBRACE:
        next();
        while (tk != P_RBRACE) {
            if (tk == T_EOF)
                fail("} is missing");
            statement();
        }
        next();
        unwind(n, 1);           /* the objects of this block end here */
        nloc = n;
        break;
    case P_SEMI:
        next();
        break;
    case K_IF:
        next();
        nlab = nlab + 2;
        test(l);
        statement();
        if (tk == K_ELSE) {
            next();
            emitw(I_JP, l + 1);
            emitw(I_LABEL, l);
            statement();
            emitw(I_LABEL, l + 1);
        } else
            emitw(I_LABEL, l);
        break;
    case K_WHILE:
        next();
        nlab = nlab + 2;
        emitw(I_LABEL, l);
        test(l + 1);
        brkl = l + 1;
        contl = l;
        brkn = contn = n;
        statement();
        emitw(I_JP, l);
        emitw(I_LABEL, l + 1);
        break;
    case K_DO:
        next();
        nlab = nlab + 3;
        emitw(I_LABEL, l);
        brkl = l + 2;
        contl = l + 1;
        brkn = contn = n;
        statement();
        if (tk != K_WHILE)
            fail("while expected");
        next();
        emitw(I_LABEL, l + 1);
        need(P_LPAR);
        expr();
        need(P_RPAR);
        rval();
        emitw(I_JNZ, l);
        need(P_SEMI);
        emitw(I_LABEL, l + 2);
        break;
    case K_FOR:                 /* l: the test, l+1: the end, l+2: the body, l+3: the step */
        next();
        need(P_LPAR);
        nlab = nlab + 4;
        if (istype())
            localdecl();
        else {
            if (tk != P_SEMI)
                expr();
            pd = 0;
            need(P_SEMI);
        }
        emitw(I_LABEL, l);
        if (tk != P_SEMI) {
            expr();
            rval();
            emitw(I_JZ, l + 1);
        }
        need(P_SEMI);
        contl = l;
        if (tk != P_RPAR) {
            emitw(I_JP, l + 2);
            emitw(I_LABEL, l + 3);
            expr();
            pd = 0;
            emitw(I_JP, l);
            emitw(I_LABEL, l + 2);
            contl = l + 3;
        }
        need(P_RPAR);
        brkl = l + 1;
        brkn = contn = nloc;
        statement();
        emitw(I_JP, contl);
        emitw(I_LABEL, l + 1);
        unwind(n, 1);
        nloc = n;
        break;
    case K_SWITCH:              /* l: the comparisons, l+1: the end */
        next();
        nlab = nlab + 2;
        need(P_LPAR);
        expr();
        need(P_RPAR);
        rval();
        emitw(I_JP, l);
        brkl = l + 1;
        brkn = n;
        n = ncase;
        d = defl;
        defl = 0;
        statement();
        emitw(I_JP, l + 1);
        emitw(I_LABEL, l);
        for (i = n; i < ncase; i++) {
            emit(I_CASE);
            ow(cval[i]);
            ow(clab[i]);
        }
        if (defl)
            emitw(I_JP, defl);
        emitw(I_LABEL, l + 1);
        ncase = n;
        defl = d;
        break;
    case K_CASE:
        next();
        if (ncase == NCASE)
            fail("too many cases");
        cval[ncase] = constant();
        clab[ncase++] = nlab;
        emitw(I_LABEL, nlab++);
        need(P_COLON);
        return;
    case K_DEFAULT:
        next();
        need(P_COLON);
        defl = nlab++;
        emitw(I_LABEL, defl);
        return;
    case K_BREAK:
    case K_CONTINUE:
        l = tk == K_BREAK ? brkl : contl;
        if (!l)
            fail("break or continue outside a loop");
        unwind(tk == K_BREAK ? brkn : contn, 1);
        next();
        need(P_SEMI);
        emitw(I_JP, l);
        return;
    case K_RETURN:
        next();
        i = unwind(0, 0);       /* objects whose destructors run first */
        d = 0;
        if (tk != P_SEMI) {
            expr();
            if (rett & TY_REF)
                refto(rett);
            else
                rval();
            if (i) {
                emit(I_PUSH);   /* (the value waits on the stack) */
                d = 1;
            }
        }
        unwind(0, 1);
        if (d)
            emit(I_POPL);
        need(P_SEMI);
        emitw(I_JP, retlab);
        return;
    case K_DELETE:
        next();
        if (tk == P_LBRACK) {
            next();
            need(P_RBRACK);
        }
        expr();
        rval();
        if ((et & (TY_OBJ | TY_PMASK)) == TY_OBJ + TY_PTR && (i = findmem(cls(et), DTOR)) >= 0) {
            l = nlab++;
            emitw(I_JZ, l);     /* its destructor first, unless there is no object */
            emit(I_PUSH);
            callm(i, cls(et), 0, 0);
            emit(I_POPL);
            emitw(I_LABEL, l);
        }
        emitb(I_ARGS, 1);
        emitw(I_CALL, func(N_FREE));
        emitb(I_DROP, 1);
        need(P_SEMI);
        return;
    default:
        if (tk == T_ID && (tv == N_COUT || tv == N_CIN)) {
            stream(tv == N_COUT);
            return;
        }
        expr();
        pd = 0;
        need(P_SEMI);
        return;
    }
    brkl = b;
    contl = c;
    brkn = bn;
    contn = cn;
}

/* ---- functions ---- */
void params(int off)            /* the parameters, from "(" to ")": locals from IX+off on */
{
    int ty, pid;
    next();
    nloc = 0;
    nsig = tk == P_RPAR && cfile ? PR_ANY : 0;
    while (tk != P_RPAR) {
        if (tk == P_DOTS) {
            next();
            nsig = nsig | PR_MORE;
            break;
        }
        if (!istype())
            fail("the type of a parameter is expected");
        ty = stars(basetype());
        pid = -1;
        if (tk == T_ID) {
            pid = tv;
            next();
        }
        if (tk == P_LBRACK) {
            next();
            if (tk != P_RBRACK)
                constant();
            need(P_RBRACK);
            ty = ty + TY_PTR;
        }
        if (isobj(ty) && !(ty & TY_REF))
            fail("an object cannot be an argument: pass a reference or a pointer to it");
        if (ty != TY_VOID) {    /* (void) is no parameter */
            if (nsig == NSIG)
                fail("too many parameters");
            sig[nsig++] = ty;
            newlocal(pid, ty, 0);
            lof[nloc - 1] = off;
            off = off + 2;
        }
        if (tk != P_COMMA)
            break;
        next();
    }
    need(P_RPAR);
    if (tk == K_CONST)          /* int get() const */
        next();
}

void fbegin(int l)              /* the function with label l starts */
{
    retlab = nlab++;
    fl = nlab++;
    frame = 0;
    lline = -1;
    ob(I_FUNC);
    ow(l);
    ob(I_FRAME);
    ow(fl);
}

void fend(void)
{
    emitw(I_LABEL, retlab);
    emit(I_RET);
    ob(I_SET);
    ow(fl);
    ow(-frame);
    nloc = 0;
}

int keepsig(void)               /* what params() has read goes to pt: where it is there */
{
    int i, p;
    int n = nsig & 255;
    for (p = 1; p < npt; p = p + 1 + (pt[p] & 255)) {   /* (another function takes the same?) */
        if (pt[p] != nsig)
            continue;
        for (i = 0; i < n && pt[p + 1 + i] == sig[i]; i++)
            ;
        if (i == n)
            return p;
    }
    if (npt + n + 1 > NPT)
        fail("too many functions with different parameters");
    pt[npt++] = nsig;
    for (i = 0; i < n; i++)
        pt[npt++] = sig[i];
    return p;
}

int overload(int id)            /* a function called id that takes what params() has read: that one, or a new one */
{
    int s = keepsig();
    int f;
    for (f = id; f; f = other(id, f)) {
        if (!gs[f] || (pt[gs[f]] & PR_ANY))     /* (nobody has said yet what it takes) */
            gs[f] = s;
        if (gs[f] == s || (nsig & PR_ANY))
            return f;
    }
    if (novl == NOVL)
        fail("too many functions with the name of another");
    oname[novl] = id;
    gf[id] = gf[id] | OVER;
    id = nnames + novl++;
    gk[id] = G_FUNC;
    gv[id] = nlab++;
    gs[id] = s;
    return id;
}

void function(int id, int t)
{
    int l, i;
    if (!gk[id]) {
        gk[id] = G_FUNC;
        gv[id] = nlab++;
    } else if (gk[id] != G_FUNC)
        failn("declared twice: ", id);
    params(4);
    if (id != N_MAIN)
        id = overload(id);
    gt[id] = t;
    l = gv[id];
    rett = t;
    if (tk == P_SEMI) {         /* only announced */
        next();
        nloc = 0;
        return;
    }
    if (gf[id] & DEFINED)
        failn("defined twice: ", id);
    gf[id] = gf[id] | DEFINED;
    if (tk != P_LBRACE)
        fail("{ expected");
    if (id == N_MAIN) {
        ob(I_MAIN);
        ow(l);
    }
    fbegin(l);
    if (id == N_MAIN)           /* first the objects outside functions */
        for (i = 0; i < ninit; i++)
            emitw(I_CALL, ginit[i]);
    statement();
    if (id == N_MAIN)
        emitw(I_LDI, 0);        /* main() that ends without return: 0 */
    fend();
}

/* The code of member function m of class c; the token is "(". The object
   it works for is its first argument, "this", at IX+4. */
void method(int m, int c)
{
    int b, f, id;
    if (mk[m] & M_DEF)
        fail("a member function is defined twice");
    mk[m] = mk[m] | M_DEF;
    cur = c;
    params(6);
    rett = mty[m];
    fbegin(mof[m]);
    b = cbase[c] >= 0 ? findmem(cbase[c], mid[m]) : -1;         /* the same of the class it extends */
    if (mid[m] == CTOR) {       /* : Base(arguments), field(value), ... */
        id = -1;
        if (tk == P_COLON) {
            next();
            if (tk != T_ID)
                fail("a name is expected here");
            id = tv;
            next();
        }
        if (b >= 0) {           /* first the constructor of the class it extends */
            emitb(I_LDL, 4);
            if (id >= 0 && gk[id] == G_CLASS) {
                callm(b, cbase[c], 1, 1);
                id = -1;
                if (tk == P_COMMA) {
                    next();
                    if (tk != T_ID)
                        fail("a name is expected here");
                    id = tv;
                    next();
                }
            } else
                callm(b, cbase[c], 1, 0);
            pd = 0;
        }
        while (id >= 0) {
            f = findmem(c, id);
            if (f < 0 || (mk[f] & M_FUNC) || (mty[f] & TY_ARR) || (isobj(mty[f]) && !(mty[f] & TY_REF)))
                failn("not a field that can be given a value: ", id);
            emitb(I_LDL, 4);
            if (mof[f])
                emitw(I_ADDI, mof[f]);
            emit(I_PUSH);
            need(P_LPAR);
            expr();
            if (mty[f] & TY_REF) {
                refto(mty[f]);
                emit(I_STIND);
            } else {
                rval();
                store(E_IND, mty[f], 0);
            }
            need(P_RPAR);
            pd = 0;
            id = -1;
            if (tk == P_COMMA) {
                next();
                if (tk != T_ID)
                    fail("a name is expected here");
                id = tv;
                next();
            }
        }
    }
    if (tk != P_LBRACE)
        fail("{ expected");
    statement();
    if (mid[m] == DTOR && b >= 0) {     /* then the destructor of the class it extends */
        emitw(I_LABEL, retlab);
        retlab = nlab++;
        emitb(I_LDL, 4);
        callm(b, cbase[c], 1, 0);
    }
    fend();
    cur = -1;
}

int addmem(int c, int id, int t, int kind)
{
    int m;
    int sg = kind & M_FUNC ? keepsig() : 0;
    for (m = cm0[c]; m < cm1[c]; m++)
        if (mid[m] == id && (!(kind & mk[m] & M_FUNC) || mpr[m] == sg))
            fail("a member is declared twice");
    if (nmem == NMEM)
        fail("too many members");
    m = nmem++;
    cm1[c] = nmem;
    mid[m] = id;
    mty[m] = t;
    mk[m] = kind;
    mof[m] = 0;
    msz[m] = 0;
    mpr[m] = sg;
    return m;
}

int findsig(int c, int id)      /* the member function of class c itself that is called id and takes what params() */
{                               /* has read, or -1 */
    int m;
    int s = keepsig();
    for (m = cm0[c]; m < cm1[c]; m++)
        if (mid[m] == id && (mk[m] & M_FUNC) && mpr[m] == s)
            return m;
    return -1;
}

/* class Name [: public Base] { members };   The token is ":" or "{".
   A function whose code is inside the class may use members that come
   later, so its code is skipped and read when the class is complete. */
void classdef(int c)
{
    int b, base, t, id, m, m2, virt, sz, i, nd;
    unsigned endpos;
    if (cvt[c])
        fail("the class is defined twice");
    cvt[c] = nlab++;
    cm0[c] = nmem;
    cm1[c] = nmem;
    cv0[c] = nvt;
    if (tk == P_COLON) {
        next();
        if (tk >= K_PUBLIC && tk <= K_PROTECTED)
            next();
        if (tk != T_ID || gk[tv] != G_CLASS || !cvt[gv[tv]] || gv[tv] == c)
            fail("the name of a class is expected here");
        b = gv[tv];
        next();
        cbase[c] = b;
        csz[c] = csz[b];
        cvp[c] = cvp[b];
        cvn[c] = cvn[b];
        if (nvt + cvn[b] > NVT)
            fail("too many virtual functions");
        for (i = 0; i < cvn[b]; i++)
            vt[nvt++] = vt[cv0[b] + i];
    }
    need(P_LBRACE);
    nd = 0;
    while (tk != P_RBRACE) {
        if (tk >= K_PUBLIC && tk <= K_PROTECTED) {      /* public: and the like: not checked */
            next();
            need(P_COLON);
            continue;
        }
        virt = 0;
        if (tk == K_VIRTUAL) {
            virt = 1;
            next();
        }
        id = 0;
        base = TY_VOID;
        if (tk == P_COM) {      /* ~Name() */
            next();
            if (tk != T_ID || gk[tv] != G_CLASS || gv[tv] != c)
                fail("the name of the class is expected here");
            next();
            id = DTOR;
        } else if (tk == T_ID && gk[tv] == G_CLASS && gv[tv] == c) {
            next();
            if (tk == P_LPAR)
                id = CTOR;      /* Name(...) */
            else
                base = TY_OBJ + (c << 8);
        } else if (istype())
            base = basetype();
        else
            fail("a member is expected here");
        for (;;) {
            t = base;
            if (!id) {
                t = stars(t);
                if (tk != T_ID)
                    fail("a name is expected here");
                id = tv;
                next();
            }
            if (tk == P_LPAR) { /* a member function */
                dpos[nd] = tpos;
                dline[nd] = line;
                params(6);
                nloc = 0;
                m = addmem(c, id, t, M_FUNC);
                mof[m] = nlab++;
                m2 = -1;        /* the same function of a class it extends */
                for (i = cbase[c]; i >= 0 && m2 < 0; i = cbase[i])
                    m2 = findsig(i, id);
                if (m2 >= 0 && (mk[m2] & M_VIRT)) {     /* in place of the one it extends */
                    mk[m] = mk[m] | M_VIRT;
                    msz[m] = msz[m2];
                } else if (virt) {
                    if (cvp[c] < 0) {
                        cvp[c] = csz[c];
                        csz[c] = csz[c] + 2;
                    }
                    if (nvt == NVT)
                        fail("too many virtual functions");
                    mk[m] = mk[m] | M_VIRT;
                    msz[m] = cvn[c]++;
                    nvt++;
                }
                if (mk[m] & M_VIRT)
                    vt[cv0[c] + msz[m]] = mof[m];
                dm[nd] = m;
                if (tk == P_ASSIGN) {   /* = 0: a class that extends this one has the code */
                    next();
                    need(T_NUM);
                    if (!(mk[m] & M_VIRT))
                        fail("= 0 is for virtual functions");
                    mk[m] = mk[m] | M_DEF;
                    vt[cv0[c] + msz[m]] = func(N_EXIT);
                }
                if (tk == P_SEMI)
                    next();
                else {
                    if (nd == NDEF)
                        fail("too many functions with their code inside the class");
                    nd++;
                    while (tk != P_LBRACE) {
                        if (tk == P_SEMI || tk == T_EOF)
                            fail("{ expected");
                        skip();
                    }
                    skipto(P_LBRACE, P_RBRACE);
                }
                break;
            }
            if (virt)
                fail("virtual is for functions");
            sz = tsize(t);
            if (isobj(t) && !(t & TY_REF) && (cls(t) == c || needs(cls(t))))
                fail("an object with a constructor cannot be a member");
            if (tk == P_LBRACK) {
                next();
                sz = sz * constant();
                need(P_RBRACK);
                t = t | TY_ARR;
            }
            m = addmem(c, id, t, 0);
            mof[m] = csz[c];
            msz[m] = sz;
            csz[c] = csz[c] + sz;
            id = 0;
            if (tk != P_COMMA) {
                need(P_SEMI);
                break;
            }
            next();
        }
    }
    next();
    if (!csz[c])
        csz[c] = 1;
    if (cvn[c]) {               /* the table of its virtual functions */
        ob(I_DATA);
        ob(I_LABEL);
        ow(cvt[c]);
        for (i = 0; i < cvn[c]; i++) {
            ob(I_DWL);
            ow(vt[cv0[c] + i]);
        }
        ob(I_CODE);
    }
    if (tk != P_SEMI)
        fail("; expected");
    if (nd) {                   /* now the code that was skipped */
        endpos = tpos;
        b = line;
        for (i = 0; i < nd; i++) {
            reread(ifd, dpos[i]);
            line = dline[i];
            next();
            method(dm[i], c);
        }
        reread(ifd, endpos);
        line = b;
        next();
    }
    next();
}

void defmember(int c, int id)   /* the code of member id of class c, written outside the
                                   class; the token is "(" */
{
    int m = -1;
    int ln = line;
    unsigned at = tpos;
    if (tk == P_LPAR) {         /* which of that name: by its parameters, and those are read again */
        params(6);
        nloc = 0;
        m = findsig(c, id);
        reread(ifd, at);
        next();
        line = ln;
    }
    if (m < 0)
        fail("the class has no such member function");
    method(m, c);
}

/* ---- declarations outside functions ---- */
void globalobj(int id, int c)   /* object id of class c: what it needs runs when main() starts */
{
    int l;
    if (!needs(c)) {
        construct(c);           /* (takes an empty pair of brackets) */
        return;
    }
    if (gt[id] & TY_ARR)
        fail("an array of objects with a constructor is not supported");
    if (gf[N_MAIN] & DEFINED)
        fail("an object with a constructor must be declared before main()");
    if (ninit == NINIT)
        fail("too many objects outside functions");
    l = nlab++;
    ginit[ninit++] = l;
    fbegin(l);
    emitw(I_LDA, gv[id]);
    construct(c);
    pd = 0;
    fend();
}

void globalvar(int id, int t, int how)      /* how: 1 extern, 2 const */
{
    int n = -1;
    int sz, l, cnt, direct, i;
    if (tk == P_LBRACK) {
        next();
        if (tk != P_RBRACK)
            n = constant();
        need(P_RBRACK);
        t = t | TY_ARR;
    }
    sz = tsize(t & ~TY_ARR);
    if (!gk[id]) {
        gk[id] = G_VAR;
        gv[id] = nlab++;
    } else if (gk[id] != G_VAR || ((gf[id] & DEFINED) && !(how & 1)))
        failn("declared twice: ", id);
    gt[id] = t;
    l = gv[id];
    if (how & 1)
        return;
    gf[id] = gf[id] | DEFINED;
    if (tk != P_ASSIGN) {
        if (t & TY_ARR) {
            if (n < 0)
                fail("the array needs a size");
            sz = sz * n;
        }
        gs[id] = sz;
        ob(I_BSS);
        ow(l);
        ow(sz);
        return;
    }
    next();
    if ((how & 2) && !(t & (TY_ARR | TY_PMASK))) {      /* const int N = 5: a constant */
        gk[id] = G_CONST;
        gv[id] = constant();
        return;
    }
    if (t == TY_CHAR + TY_ARR && tk == T_STR) {         /* char s[] = "text" */
        strlit(l);
        cnt = slen;
    } else {
        direct = !(t & TY_PMASK);       /* pointers may need strings: these go first */
        if (direct) {
            ob(I_DATA);
            ob(I_LABEL);
            ow(l);
        }
        cnt = 0;
        if (t & TY_ARR)
            need(P_LBRACE);
        for (;;) {
            if (direct) {
                i = constant();
                if (sz == 1) {
                    ob(I_DB);
                    ob(1);
                    ob(i);
                } else {
                    ob(I_DW);
                    ow(i);
                }
            } else {
                if (cnt == NCASE)
                    fail("too many values");
                clab[cnt] = 1;
                if (tk == T_STR)
                    cval[cnt] = strlit(0);
                else {
                    if (tk == P_AND)    /* &variable, or the name of an array */
                        next();
                    if (tk == T_ID && gk[tv] == G_VAR) {
                        gf[tv] = gf[tv] | USED;
                        cval[cnt] = gv[tv];
                        next();
                    } else {
                        cval[cnt] = constant();
                        clab[cnt] = 0;
                    }
                }
            }
            cnt++;
            if (!(t & TY_ARR))
                break;
            if (tk == P_COMMA)
                next();
            if (tk == P_RBRACE) {
                next();
                break;
            }
        }
        if (!direct) {
            ob(I_DATA);
            ob(I_LABEL);
            ow(l);
            for (i = 0; i < cnt; i++) {
                ob(clab[i] ? I_DWL : I_DW);
                ow(cval[i]);
            }
        }
        ob(I_CODE);
        cnt = cnt * sz;
    }
    if (n < 0)
        n = cnt / sz;
    n = n * sz;
    if (cnt > n)
        fail("too many values");
    if (n > cnt) {
        ob(I_DATA);
        ob(I_DS);
        ow(n - cnt);
        ob(I_CODE);
    }
    gs[id] = n;
}

void toplevel(void)
{
    int base, t, id, ext, c;
    if (tk == P_SEMI) {
        next();
        return;
    }
    if (tk == K_USING) {        /* using namespace std; */
        while (tk != P_SEMI && tk != T_EOF)
            next();
        return;
    }
    base = -1;
    if (tk == K_STRUCT || tk == K_CLASS) {
        next();
        if (tk != T_ID)
            fail("the name of a class is expected here");
        id = tv;
        if (!gk[id]) {
            if (ncls == NCLS)
                fail("too many classes");
            gk[id] = G_CLASS;
            gv[id] = ncls;
            cname[ncls] = id;
            cbase[ncls] = -1;
            cvp[ncls] = -1;
            ncls++;
        } else if (gk[id] != G_CLASS)
            failn("declared twice: ", id);
        c = gv[id];
        next();
        if (tk == P_SEMI) {     /* only announced */
            next();
            return;
        }
        if (tk == P_LBRACE || tk == P_COLON) {
            classdef(c);
            return;
        }
        base = TY_OBJ + (c << 8);       /* struct Name variable; */
    }
    if (tk == K_ENUM) {
        next();
        if (tk == T_ID)
            next();
        need(P_LBRACE);
        t = 0;
        while (tk == T_ID) {
            id = tv;
            next();
            if (tk == P_ASSIGN) {
                next();
                t = constant();
            }
            if (gk[id])
                failn("declared twice: ", id);
            gk[id] = G_CONST;
            gv[id] = t++;
            if (tk == P_COMMA)
                next();
        }
        need(P_RBRACE);
        need(P_SEMI);
        return;
    }
    ext = 0;
    while (tk == K_EXTERN || tk == K_STATIC) {
        ext = tk == K_EXTERN;
        next();
    }
    if (base < 0) {
        base = TY_INT;
        if (istype()) {
            base = basetype();
            ext = ext + isconst * 2;
        }
    }
    if (tk == P_SCOPE && isobj(base)) { /* Name::Name(...) { }  and  Name::~Name() { } */
        next();
        id = CTOR;
        if (tk == P_COM) {
            next();
            id = DTOR;
        }
        if (tk != T_ID || gk[tv] != G_CLASS || gv[tv] != cls(base))
            fail("the name of the class is expected here");
        next();
        defmember(cls(base), id);
        return;
    }
    for (;;) {
        t = stars(base);
        if (tk != T_ID)
            fail("a declaration is expected here");
        id = tv;
        next();
        if (tk == P_SCOPE && gk[id] == G_CLASS) {       /* type Name::function(...) { } */
            c = gv[id];
            next();
            if (tk != T_ID)
                fail("the name of a member function is expected here");
            id = tv;
            next();
            defmember(c, id);
            return;
        }
        if (tk == P_LPAR && (!isobj(t) || (t & TY_REF))) {
            function(id, t);
            return;
        }
        if (t & TY_REF)
            fail("a reference outside functions is not supported");
        globalvar(id, t, ext);
        if ((t & TY_OBJ) && !(t & TY_PMASK) && !(ext & 1))
            globalobj(id, cls(t));
        if (tk != P_COMMA)
            break;
        next();
    }
    need(P_SEMI);
}

void fname_(int l, char *s, int n)      /* I_FNAME: label l is the function s */
{
    putb(I_FNAME);
    put2(l);
    putb(n);
    while (n--)
        putb(*s++);
}

void extern_(int l)             /* I_EXT: label l is what the library calls by the name in nbuf */
{
    int n;
    putb(I_EXT);
    put2(l);
    for (n = 0; n <= nbuf[0]; n++)
        putb(nbuf[n]);
}

int main(void)
{
    int n, id;
    ifd = open(TOKFILE, O_RDONLY, 0);
    ofd = open(IRFILE, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (ifd < 0 || ofd < 0) {
        puts("cc1: run cc, which starts cc1 itself");
        return 1;
    }
    nnames = get2();
    n = nnames + NOVL;
    gk = malloc(n);
    gf = malloc(n);
    gt = (int *)malloc(n * sizeof(int));
    gv = (int *)malloc(n * sizeof(int));
    gs = (int *)malloc(n * sizeof(int));
    if (!gk || !gf || !gt || !gv || !gs || !malloc(1600)) {   /* (the last: room for the stack) */
        puts("cc: out of memory: too many names");
        quit();
    }
    memset(gk, 0, n);
    memset(gf, 0, n);
    memset(gs, 0, n * sizeof(int));
    put2(0);                    /* the number of labels: known at the end */
    getb();                     /* T_OUT: the name of the program and its memory */
    putb(I_OUT);
    n = getb();
    putb(n);
    for (n++; n; n--)
        putb(getb());
    nlab = 1;
    next();
    n = strlen(fname);
    cfile = n > 2 && fname[n - 2] == '.' && (fname[n - 1] | 32) == 'c';
    while (tk != T_EOF)
        toplevel();
    if (!(gf[N_MAIN] & DEFINED))
        fail("the program has no main()");
    for (n = 0; n < nmem; n++)
        if ((mk[n] & (M_FUNC | M_DEF)) == M_FUNC) {
            if (mid[n] < 0)
                fail("a constructor or destructor is declared but has no code");
            failn("a member function is declared but has no code: ", mid[n]);
        }
    close(ifd);
    /* what is used but not here must come from the library: cc2 wants the names; and
       those of the functions that are here, for the map */
    for (n = 0; n < nmem; n++)
        if (mid[n] >= 0)
            gf[mid[n]] = gf[mid[n]] | 4;        /* (the name of a member function) */
        else if (mk[n] & M_DEF)
            fname_(mof[n], mid[n] == CTOR ? "(constructor)" : "(destructor)", 13 - (mid[n] == CTOR));
    ifd = open(NAMFILE, O_RDONLY, 0);
    for (id = 0; id < nnames; id++) {
        rdname(ifd);
        for (n = id; gk[id] == G_FUNC && n; n = other(id, n)) {        /* (and the others of its name) */
            if (gf[n] & DEFINED)
                fname_(gv[n], nbuf + 1, nbuf[0]);
            else if (n != id && (gf[n] & USED))
                extern_(gv[n]);
        }
        if (gf[id] & 4)
            for (n = 0; n < nmem; n++)
                if (mid[n] == id && (mk[n] & M_DEF))
                    fname_(mof[n], nbuf + 1, nbuf[0]);
        n = 0;
        if ((gk[id] == G_VAR || gk[id] == G_FUNC) && (gf[id] & 3) == USED)
            n = gv[id];
        else if (gk[id] == G_CLASS)
            n = cfn[gv[id]];
        if (n)
            extern_(n);
    }
    close(ifd);
    putb(I_END);
    oflush();
    seekto(ofd, 0);
    put2(nlab);
    oflush();
    close(ofd);
    unlink(TOKFILE);
    unlink(NAMFILE);
#ifdef __LINCPC__
    exec("/usr/bin/cc2", "");
    puts("cc1: cannot start /usr/bin/cc2");
    return 1;
#else
    return 0;
#endif
}
