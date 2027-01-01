// cdb.cpp - a debugger for the programs of LinCPC, by the lines of their source.
//
//      cdb PROG [arguments]
//
// PROG runs under cdb's control (the kernel's ptrace, src/k1/trace.asm), and
// the map that the compiler wrote beside it (PROG.map: tools/lcc.py,
// write_map) says where its functions and lines are, and its variables:
//
//      break t.cpp:12   b work   b 12    a breakpoint at a line, a function, a line of this file
//      run   r                           start it (again), and go on to a breakpoint
//      cont  c                           go on
//      next  n                           the next line, over the functions it calls
//      step  s                           the next line, into the functions it calls
//      finish                            to the end of this function
//      stepi si                          one instruction
//      bt                                the functions that called this one
//      frame N   up   down               look at another of them
//      print EXPR   p                    a variable: name, name.field, p->field, a[3], *p
//      info locals   info break          the variables here; the breakpoints
//      delete N                          take a breakpoint out
//      list [N|function]   l             the source around a line
//      quit  q
//
// An empty line does the last of next, step, stepi, cont or list again.
// Programs of lcc and lcs, in one part or in several, have everything; those
// of cc and csc have lines and functions but no variables in their map.
// Breakpoints are RST #30 bytes, put into the program's code while it runs
// and taken out when it stops; a line steps by breakpoints at every line of
// the function and where it returns to (and at the first line of every
// function, for step), and one instruction by breakpoints where it may go on.
// CTRL+C ends the program, not cdb.
//
//      tools/lcc.py sdk/code/cdb.cpp -o CDB --pages 24
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>

enum { MAXBP = 16, MAXT = 200, MAXF = 160, MAXV = 16, NFILE = 16, LINE = 100, NFRAME = 16 };

struct Loc {                    // where an address is, by the map
    int part;
    unsigned fstart, fend;      // its function, from its start to the next
    int file, line;             // (line 0: none)
    char func[32];
};

struct Var {                    // a variable of a function (the map's v lines)
    int off;                    // from IX
    int line;                   // declared there
    char name[16];
    char type[24];
};

struct Bp {
    int num;                    // its number: they only grow, as in gdb
    int part;
    unsigned off;
    int file, line;
    char used;
};

struct T {                      // a byte of RST #30 while the program runs
    unsigned a;
    unsigned char bank, orig;
};

struct Frame {
    unsigned pc, ix;
    int bank;
};

char prog[48], mapname[56], dir[48], args[80];
char files[NFILE][28];
char sfile[NFILE];              // not a file of the program's own (S: the runtime, generated C++)
int nfiles;
int pid;                        // the program, 0 when it does not run
struct regs R;                  // its registers when it stopped
int nparts, roff = -1, partsok; // the map's parts, its R line; and are they known
unsigned char pbase[8], pbank[8];
unsigned callmain = 0xFFFF;     // where crt0 calls main (part 0)
struct Bp bp[MAXBP];
struct T t[MAXT];
int nt, nlines;                 // bytes to put in; of them the first nlines are lines of the function
int hitbp;                      // the number of the breakpoint it stopped at, 0 none
int nextbp = 1;
int sel;                        // the frame looked at
struct Frame fr[NFRAME];
int nfr;
char line[LINE], last[LINE], text[LINE], cmd[LINE];    // line: of the map; cmd: what was typed
int lfile = -1, lnext;          // what list showed last
int *ffirst;                    // the first line of every function, for step (part * 0x4000 + offset)
int nffirst = -1;

// ---- the map ---------------------------------------------------------------
int mfd, mn, mp;
char mbuf[128];

int mopen()
{
    mfd = open(mapname, O_RDONLY, 0);
    mn = mp = 0;
    return mfd >= 0;
}

int mline(char *l)              // the next line, 0 at the end
{
    int n = 0, c;
    for (;;) {
        if (mp == mn) {
            mn = read(mfd, mbuf, 128);
            mp = 0;
            if (mn <= 0) {
                mn = 0;
                if (n)
                    break;
                return 0;
            }
        }
        c = mbuf[mp++];
        if (c == '\n')
            break;
        if (n < LINE - 1)
            l[n++] = c;
    }
    l[n] = 0;
    return 1;
}

void mclose()
{
    close(mfd);
}

unsigned hexv(const char *s)
{
    unsigned v = 0;
    int c;
    for (;;) {
        c = *s++;
        if (c >= '0' && c <= '9')
            v = v * 16 + c - '0';
        else if (c >= 'A' && c <= 'F')
            v = v * 16 + c - 'A' + 10;
        else if (c >= 'a' && c <= 'f')
            v = v * 16 + c - 'a' + 10;
        else
            return v;
    }
}

int sval(const char *s)         // a number with its sign: +4, -2 (atoi takes no +)
{
    if (*s == '+')
        s++;
    return atoi(s);
}

char *field(char *s, int n)     // the n-th word of a line (from 0)
{
    while (n > 0 && *s) {
        if (*s++ == ' ')
            n--;
    }
    return s;
}

void copyw(char *to, const char *from, int max)        // a word, at most max - 1 characters
{
    int n = 0;
    while (from[n] && from[n] != ' ' && n < max - 1) {
        to[n] = from[n];
        n++;
    }
    to[n] = 0;
}

void copyn(char *to, const char *from, int max)        // the rest of the line
{
    int n = 0;
    while (from[n] && n < max - 1) {
        to[n] = from[n];
        n++;
    }
    to[n] = 0;
}

const char *base(const char *p)                // a name without its directories
{
    const char *b = p;
    while (*p)
        if (*p++ == '/')
            b = p;
    return b;
}

void read_head()                // the files, the parts, the records, where main is called
{
    int part = -1;
    if (!mopen())
        return;
    while (mline(line)) {
        if ((line[0] == 'F' || line[0] == 'S') && line[1] == ' ') {
            if (nfiles < NFILE) {
                sfile[nfiles] = line[0] == 'S';
                copyn(files[nfiles++], line + 2, 28);
            }
        } else if (line[0] == 'R')
            roff = hexv(line + 2);
        else if (line[0] == 'P') {
            part = atoi(line + 2);
            nparts = part + 1;
        } else if (line[0] == 'f' && part == 0 && !strcmp(line + 7, "__callmain"))
            callmain = hexv(line + 2);
    }
    mclose();
}

int file_index(const char *name)
{
    int i;
    for (i = 0; i < nfiles; i++)
        if (!strcmp(files[i], name) || !strcmp(base(files[i]), base(name)))
            return i;
    return -1;
}

// where (part, off) is: its function and line
int locate(int part, unsigned off, struct Loc *L)
{
    int cur = -1, lf = -1;
    unsigned o, lo = 0;
    L->part = part;
    L->fstart = 0xFFFF;
    L->fend = 0xFFFF;
    L->file = -1;
    L->line = 0;
    strcpy(L->func, "?");
    if (!mopen())
        return 0;
    while (mline(line)) {
        if (line[0] == 'P')
            cur = atoi(line + 2);
        if (cur != part || line[1] != ' ')
            continue;
        if (line[0] == 'f' || line[0] == 'e') {
            o = hexv(line + 2);
            if (o <= off && line[0] == 'f' && (L->fstart == 0xFFFF || o >= L->fstart)) {
                L->fstart = o;
                copyn(L->func, line + 7, 32);
            } else if (o > off && o < L->fend)
                L->fend = o;
        } else if (line[0] == 'l') {
            o = hexv(line + 2);
            if (o <= off && (lf < 0 || o >= lo)) {
                lo = o;
                lf = atoi(field(line, 2));
                L->line = atoi(field(line, 3));
            }
        }
    }
    mclose();
    if (lf < 0 || L->fstart == 0xFFFF || lo < L->fstart)
        L->line = 0;
    else
        L->file = lf;
    return L->fstart != 0xFFFF;
}

// the first line of function name: *part, *off; 0 if there is none
int func_line(const char *name, int *part, unsigned *off)
{
    int cur = -1, fp = -1;
    unsigned fs = 0, fe = 0xFFFF, o, best = 0xFFFF;
    if (!mopen())
        return 0;
    while (mline(line)) {
        if (line[0] == 'P')
            cur = atoi(line + 2);
        else if (line[0] == 'f' && fp < 0 && !strcmp(line + 7, name)) {
            fp = cur;
            fs = hexv(line + 2);
        }
    }
    mclose();
    if (fp < 0 || !mopen())
        return 0;
    cur = -1;
    while (mline(line)) {
        if (line[0] == 'P')
            cur = atoi(line + 2);
        if (cur != fp || line[1] != ' ')
            continue;
        o = hexv(line + 2);
        if ((line[0] == 'f' || line[0] == 'e') && o > fs && o < fe)
            fe = o;
        else if (line[0] == 'l' && o >= fs && o < best)
            best = o;
    }
    mclose();
    if (best >= fe)
        return 0;
    *part = fp;
    *off = best;
    return 1;
}

// the code of line `want` of file fi, or of the next line that has code: its line, 0 for none
int line_addr(int fi, int want, int *part, unsigned *off)
{
    int cur = -1, got = 0, n;
    unsigned o;
    if (!mopen())
        return 0;
    while (mline(line)) {
        if (line[0] == 'P')
            cur = atoi(line + 2);
        else if (line[0] == 'l' && atoi(field(line, 2)) == fi) {
            n = atoi(field(line, 3));
            o = hexv(line + 2);
            if (n >= want && (!got || n < got || (n == got && cur == *part && o < *off))) {
                got = n;
                *part = cur;
                *off = o;
            }
        }
    }
    mclose();
    return got;
}

// the variables of the function that starts at (part, fstart)
int load_vars(int part, unsigned fstart, struct Var *v)
{
    int cur = -1, in = 0, n = 0;
    if (!mopen())
        return 0;
    while (mline(line)) {
        if (line[0] == 'P')
            cur = atoi(line + 2);
        else if (line[0] == 'f')
            in = cur == part && hexv(line + 2) == fstart;
        else if (line[0] == 'v' && in && n < MAXV) {
            v[n].off = sval(line + 2);
            v[n].line = atoi(field(line, 2));
            copyw(v[n].name, field(line, 3), 16);
            copyn(v[n].type, field(line, 4), 24);
            n++;
        } else if (line[0] != 'v')
            in = 0;
    }
    mclose();
    return n;
}

// ---- the program's memory ----------------------------------------------------
int pk(unsigned a, int bank)
{
    return ptrace(PT_PEEK, pid, a, bank);
}

unsigned pw(unsigned a, int bank)
{
    return (pk(a, bank) & 255) | (pk(a + 1, bank) & 255) << 8;
}

int poke(unsigned a, int bank, int v)
{
    return ptrace(PT_POKE, pid, a, (v & 255) + 256 * bank);
}

int part_of(unsigned pc, int bank)              // the part that address is in (-1: none)
{
    int k, best = -1;
    if (pc < 0x4000 || pc >= 0x8000)
        return -1;
    if (nparts <= 1)
        return 0;
    for (k = 0; k < nparts; k++)
        if (pbank[k] == bank && pbase[k] <= (pc >> 8) && (best < 0 || pbase[k] >= pbase[best]))
            best = k;
    return best;
}

unsigned addr_of(int part, unsigned off)
{
    return pbase[part] * 256 + off;
}

int bank_for(unsigned a)        // the bank to read an address of data in: the frame's
{
    return a >= 0x8000 ? 0 : fr[sel].bank;
}

void plong(unsigned lo, unsigned hi, int sign)  // a number of 32 bits
{
    char d[12];
    int n = 0, neg = 0;
    long v = (long)hi * 65536L + lo;
    unsigned long u;
    if (sign && (hi & 0x8000)) {
        neg = 1;
        v = -v;
    }
    u = v;
    if (!sign)
        u = (unsigned long)hi * 65536L + lo;
    do {
        d[n++] = '0' + (int)(u % 10);
        u = u / 10;
    } while (u);
    if (neg)
        putchar('-');
    while (n)
        putchar(d[--n]);
}

// ---- types ---------------------------------------------------------------------
int struct_info(const char *name, const char *fname, int *off, char *type)
{                               // the size of struct name; with fname: that field's offset and type
    int in = 0, size = -1;
    char w[24];
    if (!mopen())
        return -1;
    while (mline(line)) {
        if (line[0] == 's' && line[1] == ' ') {
            copyw(w, line + 2, 24);
            in = !strcmp(w, name);
            if (in)
                size = atoi(field(line, 2));
        } else if (line[0] == 'm' && in && fname) {
            copyw(w, field(line, 2), 24);
            if (!strcmp(w, fname)) {
                *off = atoi(line + 2);
                copyn(type, field(line, 3), 24);
                mclose();
                return size;
            }
        } else if (line[0] != 'm')
            in = 0;
    }
    mclose();
    return fname ? -1 : size;
}

// the type before the last [n] or the * or & at the end; *count: n
void inner(const char *t, char *to, int *count)
{
    int n = strlen(t), i;
    *count = 1;
    if (t[n - 1] == ']') {
        for (i = n - 1; i > 0 && t[i] != '['; i--)
            ;
        *count = atoi(t + i + 1);
        n = i;
    } else
        n--;
    memcpy(to, t, n);
    to[n] = 0;
}

int tsize(const char *t)
{
    char in[24];
    int n = strlen(t), count;
    if (t[n - 1] == '*' || t[n - 1] == '&')
        return 2;
    if (t[n - 1] == ']') {
        inner(t, in, &count);
        return count * tsize(in);
    }
    if (!strcmp(t, "char") || !strcmp(t, "void"))
        return 1;
    if (!strcmp(t, "int") || !strcmp(t, "unsigned int"))
        return 2;
    if (!strcmp(t, "long") || !strcmp(t, "unsigned long") || !strcmp(t, "float"))
        return 4;
    n = struct_info(t, 0, 0, 0);
    return n < 0 ? 2 : n;
}

void pstr(unsigned a)           // the text at a, as C writes it
{
    int i, c, bank = bank_for(a);
    putchar('"');
    for (i = 0; i < 40; i++) {
        c = pk(a + i, bank);
        if (c <= 0)
            break;
        if (c == '"' || c == '\\')
            putchar('\\');
        if (c < 32 || c > 126)
            printf("\\x%x", c);
        else
            putchar(c);
    }
    if (i == 40)
        printf("...");
    putchar('"');
}

void show(const char *t, unsigned a, int bank, int depth)
{
    char in[24], ft[24], w[24];
    int n = strlen(t), i, count, es, off, size, mo;
    unsigned v;
    if (t[n - 1] == '&') {
        inner(t, in, &count);
        v = pw(a, bank);
        show(in, v, bank_for(v), depth);
        return;
    }
    if (t[n - 1] == '*') {
        v = pw(a, bank);
        printf("0x%x", v);
        inner(t, in, &count);
        if (!strcmp(in, "char") && v) {
            putchar(' ');
            pstr(v);
        }
        return;
    }
    if (t[n - 1] == ']') {
        inner(t, in, &count);
        es = tsize(in);
        putchar('{');
        for (i = 0; i < count && i < 8; i++) {
            if (i)
                printf(", ");
            show(in, a + i * es, bank, depth + 1);
        }
        if (count > 8)
            printf(", ...");
        putchar('}');
        return;
    }
    if (!strcmp(t, "char")) {
        v = pk(a, bank);
        printf("%d", v);
        if (v >= 32 && v < 127)
            printf(" '%c'", v);
        return;
    }
    if (!strcmp(t, "int")) {
        printf("%d", pw(a, bank));
        return;
    }
    if (!strcmp(t, "unsigned int")) {
        printf("%u", pw(a, bank));
        return;
    }
    if (!strcmp(t, "long") || !strcmp(t, "unsigned long")) {
        plong(pw(a, bank), pw(a + 2, bank), t[0] == 'l');
        return;
    }
    if (!strcmp(t, "float")) {
        printf("(float) 0x%x%x", pw(a + 2, bank), pw(a, bank));
        return;
    }
    size = struct_info(t, 0, 0, 0);
    if (size < 0) {
        printf("(%s)", t);
        return;
    }
    if (depth > 1) {
        printf("{...}");
        return;
    }
    putchar('{');                   // its fields, in order
    i = 0;
    if (!mopen())
        return;
    mo = 0;
    while (mline(line)) {
        if (line[0] == 's' && line[1] == ' ') {
            copyw(w, line + 2, 24);
            mo = !strcmp(w, t);
        } else if (line[0] == 'm' && mo) {
            off = atoi(line + 2);
            copyw(w, field(line, 2), 24);
            copyn(ft, field(line, 3), 24);
            mclose();
            printf("%s%s = ", i++ ? ", " : "", w);
            show(ft, a + off, bank, depth + 1);
            // (show read the map too: open it again and go on after this field)
            if (!mopen())
                break;
            n = 0;
            while (mline(line)) {
                if (line[0] == 's' && line[1] == ' ') {
                    copyw(w, line + 2, 24);
                    n = !strcmp(w, t);
                } else if (n && line[0] == 'm' && atoi(line + 2) == off)
                    break;
            }
        } else if (line[0] != 'm')
            mo = 0;
    }
    mclose();
    putchar('}');
}

// ---- frames ----------------------------------------------------------------------
void frames()                   // fr[]: where it is, and where each function that called it goes on
{
    unsigned ix = R.ix, ret, nix, fp = 0;
    int bank = R.bank;
    if (nparts > 1)
        fp = pw(R.iy, 0);       // the far stack: calls between parts
    fr[0].pc = R.pc;
    fr[0].ix = R.ix;
    fr[0].bank = R.bank;
    nfr = 1;
    while (nfr < NFRAME && ix) {
        ret = pw(ix + 2, 0);
        nix = pw(ix, 0);
        if (ret < 0x4000 && nparts > 1 && fp) {  // through ufar_ret: the far stack says where
            ret = pw(fp - 3, 0);
            bank = pk(fp - 1, 0);
            fp -= 3;
        }
        fr[nfr].pc = ret;
        fr[nfr].ix = nix;
        fr[nfr].bank = bank;
        nfr++;
        ix = nix;
    }
}

int frame_loc(int k, struct Loc *L)
{
    int part = part_of(fr[k].pc, fr[k].bank);
    if (part < 0)
        return 0;
    return locate(part, fr[k].pc - addr_of(part, 0) - (k > 0), L);
}

void show_args(int k, struct Loc *L)
{
    struct Var v[MAXV];
    int n = load_vars(L->part, L->fstart, v), i, any = 0;
    putchar('(');
    for (i = 0; i < n; i++)
        if (v[i].off > 0 && strcmp(v[i].name, "this")) {
            printf("%s%s=", any++ ? ", " : "", v[i].name);
            show(v[i].type, fr[k].ix + v[i].off, 0, 2);
        }
    putchar(')');
}

int source(int fi, int want, char *out)        // line want of file fi
{
    char path[80];
    int fd, n = 1, k = 0, c, got;
    char b[64];
    if (fi < 0 || fi >= nfiles)
        return 0;
    if (files[fi][0] == '/')
        strcpy(path, files[fi]);
    else {
        strcpy(path, dir);
        strcat(path, files[fi]);
    }
    fd = open(path, O_RDONLY, 0);
    if (fd < 0)
        return 0;
    while ((got = read(fd, b, 64)) > 0) {
        for (c = 0; c < got; c++) {
            if (b[c] == '\n') {
                if (n == want) {
                    out[k] = 0;
                    close(fd);
                    return 1;
                }
                n++;
                continue;
            }
            if (n == want && k < 74)
                out[k++] = b[c] == '\t' ? ' ' : b[c];
        }
    }
    close(fd);
    out[k] = 0;
    return n == want && k;
}

void show_line(struct Loc *L)
{
    if (L->line && source(L->file, L->line, text))
        printf("%d\t%s\n", L->line, text);
    else if (L->line)
        printf("%s:%d\n", files[L->file], L->line);
}

void describe(int k, int full)  // frame k: function (arguments) at file:line, and its line
{
    struct Loc L;
    if (!frame_loc(k, &L)) {
        printf("0x%x in ??\n", fr[k].pc);
        return;
    }
    if (full) {
        printf("%s ", L.func);
        show_args(k, &L);
        if (L.line)
            printf(" at %s:%d\n", files[L.file], L.line);
        else
            printf(" (0x%x, no line)\n", fr[k].pc);
    }
    show_line(&L);
}

// ---- running it -------------------------------------------------------------
void add_t(unsigned a, int bank)
{
    int i;
    if (a < 0x4000)
        return;
    if (a >= 0x8000)
        bank = 0;
    for (i = 0; i < nt; i++)
        if (t[i].a == a && t[i].bank == bank)
            return;
    if (nt < MAXT) {
        t[nt].a = a;
        t[nt].bank = bank;
        nt++;
    }
}

int in_t(unsigned a, int bank)
{
    int i;
    if (a >= 0x8000)
        bank = 0;
    for (i = 0; i < nt; i++)
        if (t[i].a == a && t[i].bank == bank)
            return i + 1;
    return 0;
}

void add_bps()
{
    int i;
    for (i = 0; i < MAXBP; i++)
        if (bp[i].used && (bp[i].part == 0 || partsok))
            add_t(addr_of(bp[i].part, bp[i].off), pbank[bp[i].part]);
}

void put_in(struct T *s, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        s[i].orig = pk(s[i].a, s[i].bank);
        poke(s[i].a, s[i].bank, 0xF7);
    }
}

void take_out(struct T *s, int n)
{
    int i;
    for (i = n - 1; i >= 0; i--)
        poke(s[i].a, s[i].bank, s[i].orig);
}

int stopped()                   // it goes on and stops again: 1, or it ended: 0
{
    int st, status;
    ptrace(PT_CONT, pid, 0, 0);
    st = ptrace(PT_WAIT, pid, 0, 0);
    if (st < 0) {
        wait(&status);
        if (status & 0x80)
            printf("[%s ended with signal %d]\n", prog, status & 0x7F);
        else
            printf("[%s ended with status %d]\n", prog, status);
        pid = 0;
        return 0;
    }
    ptrace(PT_GETREGS, pid, (unsigned)&R, 0);
    return 1;
}

// where the instruction at pc may go on: n addresses in nx[], nb[] (-1: it cannot be told)
int next_pcs(unsigned pc, int bank, int over, unsigned *nx, int *nb)
{
    int op = pk(pc, bank), x, y, z, len = 1, pre = 0, n = 0, q, d;
    unsigned a = pc, target = 0;
    int kind = 0;               // 0 on, 1 + target, 2 only target, 3 call, 4 ret, 5 to the far record
    if (op == 0xDD || op == 0xFD) {
        pre = op;
        a++;
        op = pk(a, bank);
    }
    x = op >> 6;
    y = (op >> 3) & 7;
    z = op & 7;
    q = y & 1;
    if (op == 0xCB)
        len = pre ? 3 : 2;
    else if (op == 0xED) {
        d = pk(a + 1, bank);
        len = ((d & 0xC7) == 0x43) ? 4 : 2;
        if (d == 0x45 || d == 0x4D)
            kind = 4;           // retn, reti
    } else if (x == 0) {
        if (z == 0) {
            if (y >= 2) {
                len = 2;
                d = pk(a + 1, bank);
                target = a + 2 + (d < 128 ? d : d - 256);
                kind = y == 3 ? 2 : 1;
            }
        } else if (z == 1)
            len = q ? 1 : 3;
        else if (z == 2)
            len = y >= 4 ? 3 : 1;
        else if (z == 6)
            len = 2;
        if (pre && (z == 4 || z == 5 || z == 6) && y == 6)
            len++;              // (ix+d)
    } else if (x == 1 || x == 2) {
        if (pre && (z == 6 || (x == 1 && y == 6)) && op != 0x76)
            len = 2;
    } else {
        if (z == 0)
            kind = 4 + 16;      // ret cc: on, or back
        else if (z == 1) {
            if (y == 1)
                kind = 4;
            else if (y == 5) {
                kind = 2;       // jp (hl) / (ix) / (iy)
                target = pre == 0xDD ? R.ix : pre == 0xFD ? R.iy : R.hl;
            }
        } else if (z == 2 || z == 4) {
            len = 3;
            target = pw(a + 1, bank);
            kind = z == 4 ? (over ? 0 : 3 + 16) : 1;
        } else if (z == 3) {
            if (y == 0) {
                len = 3;
                target = pw(a + 1, bank);
                kind = 2;
            } else if (y == 2 || y == 3)
                len = 2;
        } else if (z == 5 && y == 1) {
            len = 3;
            target = pw(a + 1, bank);
            kind = over ? 0 : 3;
        } else if (z == 6)
            len = 2;
        else if (z == 7) {
            if (y == 1)
                len = 2;        // a system call: its number follows
            else if (y == 3) {
                while (pk(a + len, bank) > 0)
                    len++;
                len++;          // a text follows
            } else if (y == 4)
                kind = 5;       // a call into another part
            else if (y == 5)
                return -1;      // longjmp
        }
    }
    len = len + (a - pc);
    if (kind == 5) {
        nx[0] = pw(pc + 1, bank);
        nb[0] = pk(pc + 3, bank);
        return 1;
    }
    if ((kind & 15) == 4) {
        nx[n] = pw(R.sp, 0);
        nb[n] = nx[n] >= 0x4000 && nx[n] < 0x8000 ? bank : -2;
        if (nb[n] == -2 && nparts > 1) {        // back into another part: ufar_ret, the far stack
            q = pw(R.iy, 0);
            nx[n] = pw(q - 3, 0);
            nb[n] = pk(q - 1, 0);
        }
        n++;
        if (kind & 16) {
            nx[n] = pc + len;
            nb[n++] = bank;
        }
        return n;
    }
    if (kind == 0 || kind == 1 || (kind & 16) || kind == 3) {
        nx[n] = pc + len;
        nb[n++] = bank;
    }
    if (kind == 1 || kind == 2 || (kind & 15) == 3) {
        nx[n] = target;
        nb[n++] = bank;
        if (target >= 0x8000 && pk(target, 0) == 0xE7) {        // a far call record: where it goes
            nx[n - 1] = pw(target + 1, 0);
            nb[n - 1] = pk(target + 3, 0);
        }
    }
    return n;
}

int stepi(int over)             // one instruction: 1, or it ended: 0 (2: it cannot be stepped)
{
    struct T s[3];
    unsigned nx[3];
    int nb[3], n, i, k = 0;
    n = next_pcs(R.pc, R.bank, over, nx, nb);
    if (n < 0)
        return 2;
    for (i = 0; i < n; i++)
        if (nx[i] >= 0x4000 && nb[i] != -2) {
            s[k].a = nx[i];
            s[k].bank = nx[i] >= 0x8000 ? 0 : nb[i];
            k++;
        }
    put_in(s, k);
    i = stopped();
    if (i)
        take_out(s, k);
    return i;
}

// go on with the bytes of t[] and the breakpoints in place: 1 when it stops, 0 when it ended
int resume()
{
    int r, i, go = 1;
    add_bps();
    hitbp = 0;
    if (in_t(R.pc, R.bank)) {   // the first instruction first, without its byte
        r = stepi(1);
        if (r == 0)
            return 0;
        if (r == 2) {           // (it cannot be stepped: leave that byte out this time)
            i = in_t(R.pc, R.bank) - 1;
            t[i].a = 0x0000;
        } else if (in_t(R.pc, R.bank))
            go = 0;             // it got to another of them: a stop there
    }
    if (go) {
        put_in(t, nt);
        if (!stopped())
            return 0;
        take_out(t, nt);
    }
    for (i = 0; i < MAXBP; i++)
        if (bp[i].used && (bp[i].part == 0 || partsok) && addr_of(bp[i].part, bp[i].off) == R.pc
            && pbank[bp[i].part] == R.bank)
            hitbp = bp[i].num;
    return 1;
}

int ret_of(unsigned ix, unsigned *ret, int *bank)      // where the function of frame ix returns to
{
    unsigned fp;
    *ret = pw(ix + 2, 0);
    *bank = R.bank;
    if (*ret < 0x4000 && nparts > 1) {
        fp = pw(R.iy, 0);
        *ret = pw(fp - 3, 0);
        *bank = pk(fp - 1, 0);
    }
    return *ret >= 0x4000;
}

void stop_here(int full)
{
    sel = 0;
    frames();
    if (hitbp)
        printf("Breakpoint %d, ", hitbp);
    describe(0, full || hitbp);
}

int own(char *l)                // a line of the map's l rows: of a file of the program's own?
{
    int fi = atoi(field(l, 2));
    return fi >= 0 && fi < NFILE && !sfile[fi];
}

int lines_of(struct Loc *L)     // the lines of L's function into t[] (of its own files)
{
    int cur = -1;
    unsigned o;
    if (!mopen())
        return 0;
    while (mline(line)) {
        if (line[0] == 'P')
            cur = atoi(line + 2);
        else if (line[0] == 'l' && cur == L->part && own(line)) {
            o = hexv(line + 2);
            if (o >= L->fstart && o < L->fend)
                add_t(addr_of(cur, o), pbank[cur]);
        }
    }
    mclose();
    return nt;
}

void load_first()               // the first line of every function: for step
{
    int cur = -1, i, j, n = 0;
    unsigned o, *fs;
    char *fp;
    fs = (unsigned *)malloc(MAXF * 2);
    fp = malloc(MAXF);
    ffirst = (int *)malloc(MAXF * 2);
    nffirst = 0;
    if (!fs || !fp || !ffirst || !mopen())
        return;
    while (mline(line)) {       // the functions, by part and offset, in order
        if (line[0] == 'P')
            cur = atoi(line + 2);
        else if (line[0] == 'f' && n < MAXF) {
            o = hexv(line + 2);
            for (i = n; i > 0 && (fp[i - 1] > cur || (fp[i - 1] == cur && fs[i - 1] > o)); i--) {
                fs[i] = fs[i - 1];
                fp[i] = fp[i - 1];
            }
            fs[i] = o;
            fp[i] = cur;
            n++;
        }
    }
    mclose();
    for (i = 0; i < n; i++)
        ffirst[i] = -1;
    if (!mopen())
        return;
    cur = -1;
    while (mline(line)) {       // the lowest line of each
        if (line[0] == 'P')
            cur = atoi(line + 2);
        else if (line[0] == 'l' && own(line)) {
            o = hexv(line + 2);
            for (j = -1, i = 0; i < n; i++)
                if (fp[i] == cur && fs[i] <= o)
                    j = i;
            if (j >= 0 && (ffirst[j] < 0 || (unsigned)(ffirst[j] & 0x3FFF) > o))
                ffirst[j] = cur * 0x4000 + o;
        }
    }
    mclose();
    nffirst = n;
    free((char *)fs);
    free(fp);
}

void go_line(int into)          // next and step
{
    struct Loc L;
    unsigned oix = R.ix, cix, ret;
    int rbank, i, part = part_of(R.pc, R.bank), haveret;
    if (part < 0 || !locate(part, R.pc - addr_of(part, 0), &L) || !L.line) {
        printf("(no line here: to the end of the function)\n");
        into = -1;
    }
    haveret = ret_of(oix, &ret, &rbank);
    cix = pw(oix, 0);
    if (into > 0 && nffirst < 0)
        load_first();
    for (;;) {
        nt = 0;
        if (into >= 0)
            lines_of(&L);
        nlines = nt;
        if (haveret)
            add_t(ret, rbank);
        if (into > 0)
            for (i = 0; i < nffirst; i++)
                if (ffirst[i] >= 0)
                    add_t(addr_of(ffirst[i] / 0x4000, ffirst[i] & 0x3FFF), pbank[ffirst[i] / 0x4000]);
        if (!resume())
            return;
        i = in_t(R.pc, R.bank);
        if (hitbp || !i) {      // a breakpoint, or something else stopped it
            stop_here(1);
            return;
        }
        if (i <= nlines && R.ix == oix) {
            stop_here(0);       // the next line of this function
            return;
        }
        if (haveret && R.pc == ret && R.ix == cix) {
            stop_here(1);       // back where it was called
            return;
        }
        if (into > 0 && i > nlines + haveret) {
            stop_here(1);       // the first line of a function
            return;
        }
    }
}

void finish()
{
    go_line(-1);
}

int launch(int quiet)            // start it, stopped before main: 1
{
    char fds[4];
    int k;
    unsigned rec;
    if (pid) {
        kill(pid, SIGKILL);
        wait(&k);
        pid = 0;
    }
    fds[0] = 0;
    fds[1] = 1;
    fds[2] = 2;
    fds[3] = 2;                 // traced by cdb, stopped before it starts
    pid = spawnfd(prog, args, fds);
    if (pid < 0) {
        strerror_r(errno, text, 40);
        printf("cdb: %s: %s\n", prog, text);
        pid = 0;
        return 0;
    }
    ptrace(PT_GETREGS, pid, (unsigned)&R, 0);
    unsigned char h[8];         // where it begins in part 0: with crt0 at 0; a program of `asm` anywhere
    rec = 0;
    k = open(prog, O_RDONLY, 0);
    if (k >= 0) {
        if (read(k, (char *)h, 8) == 8)
            rec = h[6] | h[7] << 8;
        close(k);
    }
    pbase[0] = (R.pc - rec) >> 8;
    pbank[0] = R.bank;
    partsok = nparts <= 1;
    if (!partsok && callmain != 0xFFFF && roff >= 0) {
        nt = 1;                 // the other parts: their records, once crt0 has copied the data
        t[0].a = addr_of(0, callmain);
        t[0].bank = pbank[0];
        put_in(t, 1);
        if (!stopped())
            return 0;
        take_out(t, 1);
        nt = 0;
        for (k = 1; k < nparts; k++) {
            rec = R.iy + roff + 4 * k;
            pbase[k] = pk(rec + 2, 0);
            pbank[k] = pk(rec + 3, 0);
        }
        partsok = 1;
    }
    if (!quiet)
        printf("Starting %s\n", prog);
    return 1;
}

// ---- breakpoints ----------------------------------------------------------------
int cur_file()
{
    struct Loc L;
    int part;
    unsigned off;
    if (pid && frame_loc(sel, &L) && L.line && !sfile[L.file])
        return L.file;
    if (func_line("main", &part, &off) && locate(part, off, &L) && L.line && !sfile[L.file])
        return L.file;
    for (part = 0; part < nfiles; part++)      // (C#: main is the C++ that lcs wrote) the first of its own
        if (!sfile[part])
            return part;
    return 0;
}

void set_break(char *where)
{
    int i, part = 0, ln = 0, fi;
    unsigned off;
    char *c = strchr(where, ':');
    struct Loc L;
    for (i = 0; i < MAXBP && bp[i].used; i++)
        ;
    if (i == MAXBP) {
        printf("cdb: %d breakpoints are the most\n", MAXBP);
        return;
    }
    if (c && c[1] != ':') {
        *c = 0;
        fi = file_index(where);
        if (fi < 0) {
            printf("cdb: no file %s in the map\n", where);
            return;
        }
        ln = line_addr(fi, atoi(c + 1), &part, &off);
    } else if (where[0] >= '0' && where[0] <= '9') {
        fi = cur_file();
        ln = line_addr(fi, atoi(where), &part, &off);
    } else if (func_line(where, &part, &off) && locate(part, off, &L) && L.line) {
        fi = L.file;
        ln = L.line;
    } else {
        printf("cdb: no function %s with lines\n", where);
        return;
    }
    if (!ln) {
        printf("cdb: no code at that line or after it\n");
        return;
    }
    bp[i].used = 1;
    bp[i].num = nextbp++;
    bp[i].part = part;
    bp[i].off = off;
    bp[i].file = fi;
    bp[i].line = ln;
    printf("Breakpoint %d at %s:%d\n", bp[i].num, files[fi], ln);
}

// ---- print ------------------------------------------------------------------------
int is_name(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

// the variable called name in frame sel, or a global: its type, address and bank
int find_var(const char *name, char *type, unsigned *a, int *bank)
{
    struct Loc L;
    struct Var v[MAXV];
    int n, i, best = -1, part;
    char w[24];
    if (frame_loc(sel, &L)) {
        n = load_vars(L.part, L.fstart, v);
        for (i = 0; i < n; i++)
            if (!strcmp(v[i].name, name) && (v[i].off > 0 || !L.line || v[i].line <= L.line)
                && (best < 0 || v[i].line >= v[best].line))
                best = i;
        if (best >= 0) {
            strcpy(type, v[best].type);
            *a = fr[sel].ix + v[best].off;
            *bank = 0;
            return 1;
        }
    }
    if (!mopen())
        return 0;
    while (mline(line))
        if (line[0] == 'g' && line[1] == ' ') {
            copyw(w, field(line, 2), 24);
            if (strcmp(w, name))
                continue;
            copyn(type, field(line, 3), 24);
            if (line[2] == 'D') {
                *a = R.iy + hexv(line + 4);
                *bank = 0;
            } else {
                part = atoi(line + 2);
                *a = addr_of(part, hexv(strchr(line, ':') + 1));
                *bank = pbank[part];
            }
            mclose();
            return 1;
        }
    mclose();
    return 0;
}

void print_expr(char *e)
{
    char name[24], type[24], in[24], ft[24];
    unsigned a;
    int bank, stars = 0, n, count, off;
    while (*e == ' ')
        e++;
    while (*e == '*') {
        stars++;
        e++;
    }
    for (n = 0; is_name(*e) && n < 23; n++)
        name[n] = *e++;
    name[n] = 0;
    if (!n || !find_var(name, type, &a, &bank)) {
        printf("cdb: no variable %s here\n", name);
        return;
    }
    for (;;) {
        n = strlen(type);
        if (type[n - 1] == '&') {       // a reference: what it stands for
            inner(type, in, &count);
            a = pw(a, bank);
            bank = bank_for(a);
            strcpy(type, in);
            continue;
        }
        if (*e == '[') {
            count = atoi(e + 1);
            while (*e && *e != ']')
                e++;
            if (*e)
                e++;
            inner(type, in, &n);
            if (type[strlen(type) - 1] == '*') {
                a = pw(a, bank);
                bank = bank_for(a);
            } else if (type[strlen(type) - 1] != ']') {
                printf("cdb: %s is not an array\n", name);
                return;
            }
            a = a + count * tsize(in);
            strcpy(type, in);
        } else if (*e == '.' || (e[0] == '-' && e[1] == '>')) {
            if (*e == '-') {
                e++;
                if (type[strlen(type) - 1] != '*') {
                    printf("cdb: %s is not a pointer\n", name);
                    return;
                }
                inner(type, in, &count);
                a = pw(a, bank);
                bank = bank_for(a);
                strcpy(type, in);
            }
            e++;
            for (n = 0; is_name(*e) && n < 23; n++)
                name[n] = *e++;
            name[n] = 0;
            if (struct_info(type, name, &off, ft) < 0) {
                printf("cdb: %s has no field %s\n", type, name);
                return;
            }
            a = a + off;
            strcpy(type, ft);
        } else
            break;
    }
    while (stars--) {
        n = strlen(type);
        if (type[n - 1] != '*') {
            printf("cdb: that is not a pointer\n");
            return;
        }
        inner(type, in, &count);
        a = pw(a, bank);
        bank = bank_for(a);
        strcpy(type, in);
    }
    printf("(%s) ", type);
    show(type, a, bank, 0);
    putchar('\n');
}

void info_locals()
{
    struct Loc L;
    struct Var v[MAXV];
    int n, i;
    if (!frame_loc(sel, &L)) {
        printf("cdb: no function here\n");
        return;
    }
    n = load_vars(L.part, L.fstart, v);
    for (i = 0; i < n; i++)
        if (v[i].off > 0 || !L.line || v[i].line <= L.line) {
            printf("%s = ", v[i].name);
            show(v[i].type, fr[sel].ix + v[i].off, 0, 0);
            putchar('\n');
        }
    if (!n)
        printf("(no variables in the map)\n");
}

void list(char *arg)
{
    struct Loc L;
    int fi = 0, at = 0, i, part;
    unsigned off;
    if (*arg >= '0' && *arg <= '9') {
        fi = cur_file();
        at = atoi(arg);
    } else if (*arg) {
        if (!func_line(arg, &part, &off) || !locate(part, off, &L) || !L.line) {
            printf("cdb: no function %s with lines\n", arg);
            return;
        }
        fi = L.file;
        at = L.line;
    } else if (lfile >= 0) {
        fi = lfile;
        at = lnext + 5;
    } else if (pid && frame_loc(sel, &L) && L.line) {
        fi = L.file;
        at = L.line;
    } else {
        fi = cur_file();
        at = 6;
        if (func_line("main", &part, &off) && locate(part, off, &L) && L.line)
            at = L.line;
    }
    for (i = at - 5 < 1 ? 1 : at - 5; i < at + 5; i++)
        if (source(fi, i, text))
            printf("%d\t%s\n", i, text);
    lfile = fi;
    lnext = at + 5;
}

void help()
{
    puts("break FILE:LINE | LINE | FUNCTION    run    start    cont    next    step    finish    stepi");
    puts("bt    frame N    up    down    print EXPR    info locals | break | parts    delete N");
    puts("list [LINE | FUNCTION]    quit        (an empty line: the last next, step, cont, list)");
}

int running()
{
    if (!pid)
        printf("The program is not running: run starts it\n");
    return pid != 0;
}

int main(int argc, char **argv)
{
    char *c, *a;
    int i, n;
    unsigned off;
    struct Loc L;
    if (argc < 2) {
        puts("usage: cdb PROG [arguments]");
        return 1;
    }
    copyn(prog, argv[1], 48);
    for (i = 2; i < argc; i++) {
        if (i > 2)
            strcat(args, " ");
        strcat(args, argv[i]);
    }
    strcpy(mapname, prog);
    strcat(mapname, ".map");
    i = open(mapname, O_RDONLY, 0);
    if (i < 0 && !strchr(prog, '/')) {         // a program in /usr/bin: its map is there
        strcpy(mapname, "/usr/bin/");
        strcat(mapname, prog);
        strcat(mapname, ".map");
        i = open(mapname, O_RDONLY, 0);
        if (i >= 0) {
            strcpy(text, "/usr/bin/");
            strcat(text, prog);
            strcpy(prog, text);
        }
    }
    if (i < 0) {
        printf("cdb: no map %s.map: build the program again\n", prog);
        return 1;
    }
    close(i);
    strcpy(dir, mapname);
    *(char *)base(dir) = 0;
    read_head();
    signal(SIGINT, 1);          // CTRL+C is for the program
    printf("cdb: %s, %d part%s, %d file%s\n", prog, nparts, nparts == 1 ? "" : "s", nfiles,
           nfiles == 1 ? "" : "s");
    for (;;) {
        printf("(cdb) ");
        if (getline(cmd, LINE) < 0)
            break;
        c = cmd;
        while (*c == ' ')
            c++;
        if (!*c)
            strcpy(cmd, last);
        else
            strcpy(last, c);
        c = cmd;
        while (*c == ' ')
            c++;
        a = c;
        while (*a && *a != ' ')
            a++;
        if (*a)
            *a++ = 0;
        while (*a == ' ')
            a++;
        if (!strcmp(c, "break") || !strcmp(c, "b"))
            set_break(a);
        else if (!strcmp(c, "run") || !strcmp(c, "r")) {
            nt = 0;
            if (launch(0) && resume())
                stop_here(1);
        } else if (!strcmp(c, "start")) {
            if (launch(0) && func_line("main", &n, &off)) {
                nt = 0;
                add_t(addr_of(n, off), pbank[n]);
                if (addr_of(n, off) == R.pc || resume())        // (without crt0 it is there already)
                    stop_here(1);
            }
        } else if (!strcmp(c, "cont") || !strcmp(c, "c")) {
            if (running()) {
                nt = 0;
                if (resume())
                    stop_here(1);
            }
        } else if (!strcmp(c, "next") || !strcmp(c, "n")) {
            if (running())
                go_line(0);
        } else if (!strcmp(c, "step") || !strcmp(c, "s")) {
            if (running())
                go_line(1);
        } else if (!strcmp(c, "finish")) {
            if (running())
                finish();
        } else if (!strcmp(c, "stepi") || !strcmp(c, "si")) {
            if (running()) {
                nt = 0;
                hitbp = 0;
                n = stepi(0);
                if (n == 2)
                    printf("cdb: that instruction cannot be stepped\n");
                else if (n) {
                    sel = 0;
                    frames();
                    printf("0x%x  ", R.pc);
                    describe(0, 1);
                }
            }
        } else if (!strcmp(c, "bt") || !strcmp(c, "where")) {
            if (running())
                for (i = 0; i < nfr; i++) {
                    printf("#%d  ", i);
                    if (!frame_loc(i, &L))
                        printf("0x%x in ??\n", fr[i].pc);
                    else {
                        printf("%s ", L.func);
                        show_args(i, &L);
                        if (L.line)
                            printf(" at %s:%d\n", files[L.file], L.line);
                        else
                            putchar('\n');
                    }
                }
        } else if (!strcmp(c, "frame") || !strcmp(c, "f") || !strcmp(c, "up") || !strcmp(c, "down")) {
            if (running()) {
                n = c[0] == 'u' ? sel + 1 : c[0] == 'd' ? sel - 1 : atoi(a);
                if (n < 0 || n >= nfr)
                    printf("cdb: no frame %d\n", n);
                else {
                    sel = n;
                    printf("#%d  ", sel);
                    describe(sel, 1);
                }
            }
        } else if (!strcmp(c, "print") || !strcmp(c, "p")) {
            if (running())
                print_expr(a);
        } else if (!strcmp(c, "info") || !strcmp(c, "i")) {
            if (a[0] == 'l') {
                if (running())
                    info_locals();
            } else if (a[0] == 'b') {
                for (i = n = 0; i < MAXBP; i++)
                    if (bp[i].used) {
                        printf("%d  %s:%d\n", bp[i].num, files[bp[i].file], bp[i].line);
                        n++;
                    }
                if (!n)
                    printf("No breakpoints\n");
            } else if (a[0] == 'p') {
                printf("%d part%s, records at IY+%x, main called at 0+%x\n", nparts, nparts == 1 ? "" : "s",
                       roff, callmain);
                if (pid)
                    for (i = 0; i < nparts; i++)
                        if (i == 0 || partsok)
                            printf("part %d: 0x%x, bank 0x%x\n", i, addr_of(i, 0), pbank[i]);
            } else
                printf("info locals, info break, info parts\n");
        } else if (!strcmp(c, "delete") || !strcmp(c, "d")) {
            n = atoi(a);
            for (i = 0; i < MAXBP && !(bp[i].used && bp[i].num == n); i++)
                ;
            if (i == MAXBP)
                printf("cdb: no breakpoint %s\n", a);
            else
                bp[i].used = 0;
        } else if (!strcmp(c, "list") || !strcmp(c, "l"))
            list(a);
        else if (!strcmp(c, "quit") || !strcmp(c, "q"))
            break;
        else if (!strcmp(c, "help") || !strcmp(c, "h"))
            help();
        else {
            printf("cdb: what is %s? (help)\n", c);
            last[0] = 0;
        }
        if (strcmp(c, "next") && strcmp(c, "n") && strcmp(c, "step") && strcmp(c, "s") && strcmp(c, "si")
            && strcmp(c, "stepi") && strcmp(c, "cont") && strcmp(c, "c") && strcmp(c, "list") && strcmp(c, "l"))
            last[0] = 0;
    }
    if (pid) {
        kill(pid, SIGKILL);
        wait(&i);
    }
    return 0;
}
