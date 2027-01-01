// sbc.cpp - the SuperBASIC compiler (plan item 240; docs/SUPERBASIC.md, section 4)
//
//      sbc FILE.SB [NAME]      makes the program NAME (FILE without .sb): machine code, with all that it needs in it
//
//      on the PC:   tools/lcc.py sdk/sb/sbc.cpp -o SBC -I build/sb --pages 96
//                   g++ -DPC -fpermissive -w -I build/sb -o sbc sdk/sb/sbc.cpp     (it makes the same bytes)
//
// The program is read by the interpreter's own source (sb.cpp): lines made tokens of, declarations laid out, blocks tied
// together. Then the tokens are gone through once, and Z80 code is written for whole numbers, bytes, fixed point, arrays, and
// all words that say where the program goes. What else there is (strings, print, the desktop) becomes a call that has the
// interpreter do that one statement, or value, from the tokens, which are in the compiled program too: so everything that sb
// can do a compiled program can. The runtime (sbrun.cpp) is copied from /usr/share/sb/sbrt.
//
// The code goes to a file of /tmp as it comes, and beside it a note for every word that is an address: of the code itself,
// of a place in the tokens whose code is not known yet, or of the pool. At the end they are put together (write_program).
#define SBC 1
#ifndef PC                              // (reading in two parts; what writes code in one; the places, and the program's end)
#pragma part primary full mark
#endif
#define NOMAIN 1
#include "sb.cpp"
#include "sbimage.h"
#ifndef PC
#pragma behind compile nrt_code
#pragma behind compile nrt_rel
#endif
#include "nrtb.h"
#ifdef PC
char *itoa(int v, char *s) { sprintf(s, "%d", v); return s; }
#endif

enum { TY_COND = 9 };                   // a comparison whose answer is in the flags: g_jp jumps when it is false
enum { TARGETS = 640, LOOPS = 16 };

char g_tf[20];                          // the files of /tmp: their name
int g_fc, g_fn;                         // the code, the notes
char g_cb[128], g_nb_[128];             // what goes into them next
int g_cn, g_nn;
unsigned co;                            // so much code there is
unsigned g_notes;
unsigned g_rend[2], g_rlen[2];          // the two relocation tables: where the last word ended, how long they are
unsigned g_base;                        // where the code begins, in its part of the program
char g_word[2];

// The places that something jumps to: 4K that lie behind mark(), in its bank, for the three functions there
#ifndef PC
#pragma behind mark g_mark
#pragma behind mark g_tpos
#pragma behind mark g_tadr
#endif
char g_mark[POOL / 8 + 1];              // a bit for each place of the tokens
unsigned g_tpos[TARGETS], g_tadr[TARGETS];      // those that have one, and where their code is
int g_nt;
void mark(unsigned pos);
void marked(unsigned pos);
unsigned code_of(unsigned pos);
int g_want, g_jp;                       // a condition is wanted; the jump that is taken when it is false
int g_tune;                             // the program has sound: its loops look after it

struct Loop {
    unsigned at, body;                  // the for, in the tokens; its body, in the code
    int known, last, stepknown, step;   // the last value, the step, if they are numbers
};
struct Loop g_loop[LOOPS];
int g_nloop;

// ---- what is written
void full()                             // the buffers into their files
{
    if (write(g_fc, g_cb, g_cn) != g_cn || write(g_fn, g_nb_, g_nn) != g_nn)
        fail(R_FILE);
    g_cn = g_nn = 0;
}

void b1(int v)
{
    if (g_cn > 120 || g_nn > 120)
        full();
    g_cb[g_cn++] = v;
    if (++co > CODE_ROOM)
        fail(E_LARGE);
}

void b2(int a, int b) { b1(a); b1(b); }
void w2(int v) { b1(v); b1(v >> 8); }
void op2(int op, int v) { b1(op); w2(v); }

// The next word is an address: kind 0 of the code (from its beginning), 1 of a place in the tokens, 2 of the pool
void note(int kind)
{
    int t = kind == 2;
    unsigned d = (g_base + co - g_rend[t]) & 0xFFFF;
    putw(g_nb_ + g_nn, co | (unsigned)kind << 14);
    g_nn += 2;
    g_notes++;
    while (d >= 255) {
        d -= 255;
        g_rlen[t]++;
    }
    g_rlen[t]++;
    g_rend[t] = g_base + co + 2;
}

void pool(int op, unsigned at) { b1(op); note(2); w2(at); }
void code(int op, unsigned at) { b1(op); note(0); w2(at); }
void jump_to(int op, unsigned pos) { b1(op); note(1); w2(pos); }        // jp, jp nz, call ...
void routine(int n) { code(0xCD, n); }
void service(int s, int w)
{
    routine(N_SVC);
    b1(s);
    w2(w);
}
void ld_hl(int v) { op2(0x21, v); }
void ld_de(int v) { op2(0x11, v); }
void ld_hl_at(unsigned at) { pool(0x2A, at); }
void ld_at_hl(unsigned at) { pool(0x22, at); }
void ld_de_at(unsigned at) { b1(0xED); pool(0x5B, at); }
void ex() { b1(0xEB); }

// ---- looking at the tokens
int ends_here(int c)                    // nothing of an expression
{
    return !c || c == ':' || c == ',' || c == ';' || c == ')' || c == K_THEN || c == K_ELSE || c == K_TO || c == K_STEP
        || c == K_GOTO || c == K_GOSUB;
}

char *skip_level(char *p, int min)      // to the end of what the operators of level min and tighter hold together
{
    int deep = 0, c;
    for (;; p = tnext(p)) {
        c = *p & 255;
        if (!deep && (ends_here(c) || (g_prec[c] && g_prec[c] < min)))
            return p;
        if (c == '(')
            deep++;
        if (c == ')')
            deep--;
        if (!c)
            fail(E_SYNTAX);
    }
}

int compared(char *p)                   // is there a comparison before the end, outside brackets?
{
    int deep = 0, c;
    for (;; p = tnext(p)) {
        c = *p & 255;
        if (!c || (!deep && ends_here(c)) || (!deep && g_prec[c] && g_prec[c] < 5))
            return 0;
        if (!deep && g_prec[c] == 5)
            return 1;
        if (c == '(')
            deep++;
        if (c == ')')
            deep--;
    }
}

int is_text(char *p)                    // a string begins there
{
    int c = *p & 255;
    if (c == '(')
        return is_text(p + 1) && !compared(p + 1);
    if (c == T_VAR)
        return g_stype[p[1] & 255] == TY_STR;
    return c == T_STR || c == F_CHR || c == F_STR || c == F_HEX || c == F_LEFT || c == F_RIGHT || c == F_MID || c == F_INKEY || c == F_EVTEXT;
}

int number_here(char *p, int *v)        // a number, or a name for one, and its type: its length in tokens, 0: neither
{
    int c = *p, i;
    if (c == T_INT) {
        *v = rdw(p + 1);
        return 3;
    }
    if (c == T_VAR && g_skind[i = p[1] & 255] == S_CONST && g_stype[i] == TY_INT) {
        *v = W16(g_saddr[i]);
        return 2;
    }
    return 0;
}

// ---- values: into HL
int gen(int min);
int kind(char *p);
int at_end_(char *p);

int whole()                             // a value as a whole number
{
    int t = gen(1);
    if (t == TY_STR)
        fail(E_TYPE);
    if (t == TY_FIX)
        routine(N_INT);
    return TY_INT;
}

void as(int have, int want)             // what is in HL as a value of the kind of a variable
{
    if (have == TY_STR || want == TY_STR)
        fail(E_TYPE);
    if (want == TY_FIX && have != TY_FIX)
        routine(N_FIX);
    if (want != TY_FIX && have == TY_FIX)
        routine(N_INT);
}

// Where a variable is; ip at it. -> the symbol. g_at its place in the pool and g_known 1, or it is worked out into HL: as an
// address of the machine (raw 0), or of the language (raw 1)
int g_known;
int where(int raw)
{
    int i = ip[1] & 255, n, v, size;
    ip += 2;
    g_at = g_saddr[i];
    g_known = 1;
    if (g_skind[i] != S_ARR) {
        if (g_skind[i] != S_VAR)
            fail(g_skind[i] == S_CONST ? E_ASSIGN : E_SYNTAX);
        if (*ip == '(')
            fail(E_NOARR);
        return i;
    }
    unsigned base = g_at;
    need('(');
    size = g_stype[i] == TY_BYTE ? 1 : g_stype[i] == TY_STR ? (g_scap[i] & 255) + 1 : 2;
    n = number_here(ip, &v);
    if (n && ip[n] == ')') {            // a known element
        if (g_sd2[i])
            fail(E_SUBS);
        if ((unsigned)v >= g_sd1[i])
            fail(R_SUBS);
        ip += n + 1;
        g_at = base + v * size;
        return i;
    }
    whole();
    ld_de(g_sd1[i]);
    routine(N_IDX);
    if (*ip == ',') {
        ip++;
        if (!g_sd2[i])
            fail(E_SUBS);
        b1(0xE5);
        whole();
        ld_de(g_sd2[i]);
        routine(N_IDX);
        ld_de(g_sd1[i]);
        routine(N_MUL);
        b2(0xD1, 0x19);                 // pop de / add hl,de
    } else if (g_sd2[i])
        fail(E_SUBS);
    need(')');
    if (size == 2)
        b1(0x29);
    else if (size > 2) {
        ld_de(size);
        routine(N_MUL);
    }
    if (raw)
        ld_de(base);
    else
        pool(0x11, base);
    b1(0x19);
    g_known = 0;                        // (after the subscripts, which may have elements in them)
    return i;
}

void load(int i)                        // what where() found, into HL: its type
{
    int byte = g_stype[i] == TY_BYTE;
    if (g_known) {
        if (byte) {
            pool(0x3A, g_at);           // ld a,(at) / ld l,a / ld h,0
            b1(0x6F);
            b2(0x26, 0);
        } else
            ld_hl_at(g_at);
    } else if (byte) {
        b1(0x6E);                       // ld l,(hl) / ld h,0
        b2(0x26, 0);
    } else {
        b2(0x7E, 0x23);                 // ld a,(hl) / inc hl / ld h,(hl) / ld l,a
        b2(0x66, 0x6F);
    }
}

void two(int a)                         // HL (and DE) into the numbers of a function
{
    code(0x22, N_TWO);
    if (a) {
        b1(0xED);
        code(0x53, N_TWO + 2);
    }
}

void in_pool()                          // HL, an address of the language: is it in the program's memory? That of the machine
{
    ld_de(g_dbase);
    op2(0x01, POOL - 1);
    routine(N_PEEK);
    pool(0x11, 0);
    b1(0x19);
}

int function(int c)                     // ip behind its word: its type
{
    char *at = ip - 1;
    int t, u;
    switch (c) {
    case F_ABS:
    case F_SGN:
    case F_INT:
        need('(');
        t = gen(1);
        if (t == TY_STR)
            fail(E_TYPE);
        need(')');
        if (c == F_ABS) {
            routine(N_ABS);
            return t;
        }
        if (c == F_SGN)
            routine(N_SGN);
        else if (t == TY_FIX)
            routine(N_INT);
        return TY_INT;
    case F_MIN:
    case F_MAX:
        need('(');
        t = gen(1);
        b1(0xE5);
        need(',');
        u = gen(1);
        need(')');
        if (t == TY_STR || u == TY_STR)
            fail(E_TYPE);
        if (t == TY_FIX && u != TY_FIX)
            routine(N_FIX);
        b1(0xD1);                       // DE the first, HL the second
        if (u == TY_FIX && t != TY_FIX) {
            ex();
            routine(N_FIX);
        }
        routine(c == F_MIN ? N_MIN : N_MAX);
        return t == TY_FIX || u == TY_FIX ? TY_FIX : TY_INT;
    case F_PEEK:
    case F_DPEEK:
        need('(');
        whole();
        need(')');
        in_pool();
        if (c == F_PEEK) {
            b1(0x6E);
            b2(0x26, 0);
        } else {
            b2(0x7E, 0x23);
            b2(0x66, 0x6F);
        }
        return TY_INT;
    case F_RND:
        need('(');
        whole();
        need(')');
        routine(N_RND);
        return TY_INT;
    case F_KEY:
    case F_JOY:
        need('(');
        whole();
        need(')');
        two(0);
        service(S_GFUNC, c);
        return TY_INT;
    case F_COLLIDE:
    case F_MAPGET:
    case F_POINT:
        need('(');
        whole();
        b1(0xE5);
        need(',');
        whole();
        need(')');
        b2(0xD1, 0xEB);
        two(1);
        service(S_GFUNC, c);
        return TY_INT;
    }
    // the interpreter works it out
    if (c < F_LEN || c > F_EVTEXT)
        fail(E_SYNTAX);
    t = TY_INT;
    if (*ip == '(') {
        int deep = 0, commas = 0;
        char *second = 0;
        do {
            if (*ip == '(')
                deep++;
            if (*ip == ')')
                deep--;
            if (deep == 1 && *ip == ',' && !commas++)
                second = ip + 1;
            if (!*ip)
                fail(E_SYNTAX);
            ip = tnext(ip);
        } while (deep);
        if (c == F_SIN || c == F_COS)
            t = second ? kind(second) : TY_FIX;
    }
    service(S_PRIM, at - g_prog);
    return t;
}

int kind(char *p)                       // the type of the expression there
{
    int deep = 0, t = TY_INT, c, d;
    char *q;
    if (compared(p))
        return TY_INT;
    if (is_text(p))
        return TY_STR;
    for (;; p = tnext(p)) {             // fixed if anything in it is, but for what is in the brackets of what gives whole numbers
        c = *p & 255;
        if (!c || (!deep && ends_here(c)))
            return t;
        if (c == '(')
            deep++;
        if (c == ')')
            deep--;
        if (c == T_FIX || (c == T_VAR && g_stype[p[1] & 255] == TY_FIX))
            t = TY_FIX;
        if ((c == T_VAR && g_skind[p[1] & 255] == S_ARR) || (c >= F_LEN && c <= F_POINT && c != F_ABS && c != F_MIN && c != F_MAX)) {
            q = tnext(p);
            if (*q != '(')
                continue;
            for (d = 0;; q = tnext(q)) {
                if (*q == '(')
                    d++;
                if (d == 1 && *q == ',' && (c == F_SIN || c == F_COS)) {
                    if (kind(q + 1) == TY_FIX)
                        t = TY_FIX;
                    c = 0;
                }
                if (!*q || (*q == ')' && !--d))
                    break;
                p = q;
            }
            if (c == F_SIN || c == F_COS)       // (of one number: a fixed one)
                t = TY_FIX;
            if (!*q)
                return t;
            p = q;
        }
    }
}

int primary_();

int one_value()                         // (nothing in it is the condition that is wanted)
{
    int v = g_want, t;
    g_want = 0;
    t = primary_();
    g_want = v;
    return t;
}

int primary_()                          // one value: its type
{
    int c = *ip & 255, i, v;
    if (c == T_INT || c == T_FIX) {
        ld_hl(rdw(ip + 1));
        ip += 3;
        return c == T_INT ? TY_INT : TY_FIX;
    }
    if (c == T_VAR) {
        i = ip[1] & 255;
        if (g_skind[i] == S_CONST) {
            ip += 2;
            ld_hl(W16(g_saddr[i]));
            return g_stype[i];
        }
        i = where(0);
        load(i);
        return g_stype[i] == TY_FIX ? TY_FIX : TY_INT;
    }
    if (c == '(') {
        ip++;
        i = gen(1);
        need(')');
        return i;
    }
    if (c == '-') {
        ip++;
        if (number_here(ip, &v) == 3) {
            ld_hl(-v);
            ip += 3;
            return TY_INT;
        }
        i = one_value();
        if (i == TY_STR)
            fail(E_TYPE);
        routine(N_NEG);
        return i;
    }
    if (c == '@') {
        ip++;
        if (*ip == T_LABEL) {
            ld_hl(g_laddr[ip[1] & 255]);
            ip += 2;
        } else if (*ip == T_VAR) {
            where(1);
            if (g_known)
                ld_hl(g_at);
        } else
            fail(E_SYNTAX);
        return TY_INT;
    }
    if (c < K_FIRST)
        fail(E_SYNTAX);
    ip++;
    return function(c);
}

void condition(int c)                   // HL and DE compared: the flags for g_jp, if a condition is wanted; else HL -1 or 0
{
    if (c == '=' || c == T_NE) {
        if (!g_want) {
            routine(c == '=' ? N_EQ : N_NE);
            return;
        }
        b1(0xB7);                       // or a / sbc hl,de
        b2(0xED, 0x52);
        g_jp = c == '=' ? 0xC2 : 0xCA;  // jp nz, jp z
        return;
    }
    if (c == '>' || c == T_LE)
        ex();
    routine(N_LT);
    if (g_want)
        g_jp = c == '<' || c == '>' ? 0xD2 : 0xDA;      // jp nc, jp c
    else {
        if (c == T_LE || c == T_GE)
            b1(0x3F);
        b2(0xED, 0x62);                 // sbc hl,hl
    }
}

// An expression of the operators of level min and tighter: into HL, its type. (TY_COND: into the flags, when g_want is set
// and the whole of it is one comparison)
int gen(int min)
{
    int t, u, c, p, v, n;
    if (++g_depth > 12)
        fail(E_EXPR);
    if (is_text(ip)) {
        char *at = ip;
        n = compared(ip);
        ip = skip_level(ip, 5);
        if (!n) {
            g_depth--;
            return TY_STR;
        }
        if (min > 5)
            fail(E_TYPE);
        service(S_BIN, at - g_prog);
        t = TY_INT;
    } else if (min <= 4 && (*ip & 255) == O_NOT) {
        ip++;
        v = g_want;
        g_want = 0;
        t = gen(4);
        g_want = v;
        if (t != TY_INT)
            fail(E_TYPE);
        b2(0x7C, 0x2F);                 // ld a,h / cpl / ld h,a / ld a,l / cpl / ld l,a
        b2(0x67, 0x7D);
        b2(0x2F, 0x6F);
    } else
        t = one_value();
    for (;;) {
        c = *ip & 255;
        p = g_prec[c];
        if (p < min || !p)
            break;
        if (t == TY_STR)
            fail(E_TYPE);
        ip++;
        n = number_here(ip, &v);
        if (n && g_prec[ip[n] & 255] <= p) {            // a number on the right, and nothing tighter behind it
            ip += n;
            u = TY_INT;
            if ((p == 7 || p == 5) && t == TY_FIX) {
                v = W16(v << 4);
                u = TY_FIX;
            }
            if (p == 7) {
                if (c == '-')
                    v = W16(-v);
                if (v > 0 && v < 4)
                    while (v--)
                        b1(0x23);
                else if (v < 0 && v > -4)
                    while (v++)
                        b1(0x2B);
                else if (v) {
                    ld_de(v);
                    b1(0x19);
                }
                continue;
            }
            if (p == 9 || p == 6) {
                for (n = 0; n < 15 && 1 << n != v; n++)
                    ;
                if (c == T_SHL) {
                    if (t != TY_INT)
                        fail(E_TYPE);
                    n = v & 15;
                }
                if (n < 9 && (c == '*' || c == T_SHL)) {
                    while (n--)
                        b1(0x29);
                    continue;
                }
            }
            if (p == 5 && !v && (c == '=' || c == T_NE) && g_want && min == 1 && !g_prec[*ip & 255]) {
                b2(0x7C, 0xB5);         // ld a,h / or l
                g_jp = c == '=' ? 0xC2 : 0xCA;
                g_depth--;
                return TY_COND;
            }
            if (c == O_AND && t == TY_INT) {
                if (v & 0xFF00) {
                    b2(0x7C, 0xE6);
                    b2(v >> 8, 0x67);
                } else
                    b2(0x26, 0);
                b2(0x7D, 0xE6);
                b2(v, 0x6F);
                continue;
            }
            ld_de(v);
        } else if (*ip == T_VAR && g_skind[n = ip[1] & 255] == S_VAR && g_stype[n] != TY_STR
                   && g_prec[ip[2] & 255] <= p && ip[2] != '(') {
            u = g_stype[n] == TY_FIX ? TY_FIX : TY_INT;
            if (g_stype[n] == TY_BYTE) {
                pool(0x3A, g_saddr[n]); // ld a,(at) / ld e,a / ld d,0
                b1(0x5F);
                b2(0x16, 0);
            } else
                ld_de_at(g_saddr[n]);
            ip += 2;
        } else {
            b1(0xE5);
            v = g_want;
            g_want = 0;
            u = gen(p + 1);
            g_want = v;
            if (u == TY_STR)
                fail(E_TYPE);
            b2(0xD1, 0xEB);             // pop de / ex de,hl
        }
        if (p == 7 || p == 5) {
            if (t != u) {               // the whole number made fixed
                if (t == TY_FIX)
                    ex();
                routine(N_FIX);
                if (t == TY_FIX)
                    ex();
                t = TY_FIX;
            }
            if (c == '+')
                b1(0x19);
            else if (c == '-') {
                b1(0xB7);
                b2(0xED, 0x52);
            } else {
                n = g_want;
                g_want = n && min == 1 && !g_prec[*ip & 255];
                condition(c);
                v = g_want;
                g_want = n;
                if (v) {
                    g_depth--;
                    return TY_COND;
                }
                t = TY_INT;
            }
        } else if (c == '*' && !(t == TY_FIX && u == TY_FIX)) {
            routine(N_MUL);
            if (u == TY_FIX)
                t = TY_FIX;
        } else if (c == '/' && u != TY_FIX)
            routine(N_DIV);
        else if (p == 9) {
            two(1);
            service(S_FIXED, c | t << 8);
            t = TY_FIX;
        } else {
            if (t != TY_INT || u != TY_INT)
                fail(E_TYPE);
            if (c == O_MOD)
                routine(N_MOD);
            else if (c == T_SHL)
                routine(N_SHL);
            else if (c == T_SHR)
                routine(N_SHR);
            else {
                n = c == O_AND ? 0xA2 : c == O_OR ? 0xB2 : 0xAA;        // ld a,h / op d / ld h,a / ld a,l / op e / ld l,a
                b2(0x7C, n);
                b2(0x67, 0x7D);
                b2(n + 1, 0x6F);
            }
        }
    }
    g_depth--;
    return t;
}

void unless(unsigned pos)               // a condition; there if it is false
{
    int t;
    g_want = 1;
    t = gen(1);
    g_want = 0;
    if (t == TY_COND) {
        jump_to(g_jp, pos);
        return;
    }
    if (t == TY_STR)
        fail(E_TYPE);
    if (t == TY_FIX)
        routine(N_INT);
    b2(0x7C, 0xB5);
    jump_to(0xCA, pos);
}

// ---- statements
void put(int i, unsigned at)            // HL into a variable, at its place in the pool
{
    if (g_stype[i] == TY_BYTE) {
        b1(0x7D);
        pool(0x32, at);
    } else
        ld_at_hl(at);
}

void let()                              // ip at the variable
{
    char *begins = ip;
    int i = ip[1] & 255, t;
    if (g_stype[i] == TY_STR) {
        service(S_STMT, begins - g_prog);
        skip_stmt();
        return;
    }
    i = where(0);
    unsigned at = g_at;
    int known = g_known;
    need('=');
    if (!known)
        b1(0xE5);
    t = gen(1);
    as(t, g_stype[i]);
    if (known)
        put(i, at);
    else {
        b2(0xD1, 0xEB);                 // pop de / ex de,hl / ld (hl),e
        b1(0x73);
        if (g_stype[i] != TY_BYTE)
            b2(0x23, 0x72);
    }
}

void call_()                            // a procedure
{
    int i = ip[1] & 255, n = g_sd2[i], p = g_sd1[i], t;
    ip += 2;
    for (int k = 0; k < n; k++) {
        if (at_end())
            fail(E_ARGS);
        if (g_stype[p + k] == TY_STR) {
            ld_hl(p + k);
            service(S_PARAM, ip - g_prog);
            if (!is_text(ip))
                fail(E_TYPE);
            ip = skip_level(ip, 1);
        } else {
            t = gen(1);
            as(t, g_stype[p + k]);
            put(p + k, g_saddr[p + k]);
        }
        if (k < n - 1)
            need(',');
    }
    if (!at_end())
        fail(E_ARGS);
    routine(N_DEEP);
    jump_to(0xCD, g_saddr[i]);
}

// HL, the counter, against the last value: how to jump to go round once more; n if not
int last_jump(struct Loop *l, unsigned rec, int once)
{
    int down = l->step < 0;
    if (!l->known)
        ld_de_at(rec);
    if (!l->stepknown) {                // (which way it goes is known when it runs)
        if (l->known)
            ld_de(l->last);
        pool(0x3A, rec + 3);
        b1(0x47);
        routine(N_NEXT);
        return once ? 0xDA : 0xD2;      // jp c, jp nc
    }
    if (l->known && !down) {            // last - counter, or counter - last: not below 0
        b2(0x3E, l->last);
        b1(0x95);
        b2(0x3E, l->last >> 8);
        b1(0x9C);
    } else if (l->known) {
        b2(0x7D, 0xD6);
        b2(l->last, 0x7C);
        b2(0xDE, l->last >> 8);
    } else if (!down) {
        b2(0x7B, 0x95);                 // ld a,e / sub l / ld a,d / sbc a,h
        b2(0x7A, 0x9C);
    } else {
        b2(0x7D, 0x93);
        b2(0x7C, 0x9A);
    }
    code(0xE2, co + 5);                 // jp po,behind the xor / xor 128
    b2(0xEE, 0x80);
    return once ? 0xF2 : 0xFA;          // jp p, jp m
}

void for_()                             // ip behind its word
{
    unsigned at = ip - 1 - g_prog, after = getw(ip), rec = getw(ip + 2);
    int i, fx, n, v, t, first, start = 0;
    struct Loop *l = &g_loop[g_nloop];
    if (g_nloop >= LOOPS)
        fail(E_NEST);
    ip += 5;
    if (*ip != T_VAR)
        fail(E_SYNTAX);
    i = ip[1] & 255;
    if (g_skind[i] != S_VAR || g_stype[i] == TY_STR)
        fail(E_TYPE);
    fx = g_stype[i] == TY_FIX;
    first = ip[2] == '=' && !fx && (n = number_here(ip + 3, &start)) && (ip[3 + n] & 255) == K_TO;
    let();
    need(K_TO);
    n = number_here(ip, &v);
    l->known = n && (at_end_(ip + n) || (ip[n] & 255) == K_STEP);
    if (l->known) {
        l->last = fx ? W16(v << 4) : v;
        ip += n;
    } else {
        t = gen(1);
        as(t, fx ? TY_FIX : TY_INT);
        ld_at_hl(rec);
    }
    l->stepknown = 1;
    l->step = fx ? 16 : 1;
    if ((*ip & 255) == K_STEP) {
        ip++;
        t = *ip == '-';
        n = number_here(ip + t, &v);
        if (n && at_end_(ip + t + n)) {
            ip += t + n;
            l->step = t ? W16(-v) : v;
            if (fx)
                l->step = W16(l->step << 4);
            if (!v)
                fail(E_STEP0);
        } else {
            l->stepknown = 0;
            t = gen(1);
            if (t == TY_STR || (t == TY_FIX && !fx))
                fail(E_TYPE);
            as(t, fx ? TY_FIX : TY_INT);
            ld_at_hl(rec + 2);
            b2(0x7C, 0xB5);             // ld a,h / or l / jr nz,+6
            b2(0x20, 6);
            service(S_FAIL, E_STEP0);
        }
    }
    if (!(first && l->known && l->stepknown && (l->step > 0 ? start <= l->last : start >= l->last)
          && (g_stype[i] != TY_BYTE || (start >= 0 && start < 256)))) {
        g_at = g_saddr[i];
        g_known = 1;
        load(i);
        t = last_jump(l, rec, 0);
        jump_to(t, after);
    }
    l->at = at;
    l->body = co;
    g_nloop++;
}

void next_()                            // ip behind its word
{
    unsigned f = getw(ip), rec;
    int i;
    struct Loop *l;
    ip += 3;
    if (!g_nloop || g_loop[g_nloop - 1].at != f)
        fail(E_NOBLOCK);
    l = &g_loop[--g_nloop];
    rec = getw(g_prog + f + 3);
    i = g_prog[f + 7] & 255;
    if (*ip == T_VAR) {
        if ((ip[1] & 255) != i)
            fail(E_NOBLOCK);
        ip += 2;
    }
    if (g_tune)
        routine(N_POLL);
    g_at = g_saddr[i];
    g_known = 1;
    load(i);
    if (l->stepknown && l->step == 1)
        b1(0x23);
    else if (l->stepknown && l->step == -1)
        b1(0x2B);
    else {
        if (l->stepknown)
            ld_de(l->step);
        else
            ld_de_at(rec + 2);
        b1(0x19);
    }
    if (g_stype[i] == TY_BYTE) {        // a byte at its end: the loop is over, and it stays as it is
        b2(0x7C, 0xB7);
        b2(0x20, 4 + (l->known ? l->stepknown ? 6 : 3 : l->stepknown ? 8 : 4) + (l->stepknown ? 5 : 4 + 3) + 3);
    }
    put(i, g_saddr[i]);
    i = last_jump(l, rec, 1);
    code(i, l->body);
}

void on_()                              // on ... goto, on ... gosub
{
    int c, n = 0;
    char *p;
    for (p = ip; (*p & 255) != K_GOTO && (*p & 255) != K_GOSUB; p = tnext(p))
        if (!*p)
            fail(E_SYNTAX);
    if ((*p & 255) == K_GOSUB)
        routine(N_DEEP);
    whole();
    c = *ip++ & 255;
    if (c != K_GOTO && c != K_GOSUB)
        fail(E_SYNTAX);
    for (p = ip; *p == T_LABEL; n++) {
        p += 2;
        if (*p == ',')
            p++;
    }
    if (c == K_GOSUB) {                 // (the subroutine comes back behind all this)
        code(0x11, co + 4 + 6 * n + 1);
        b1(0xD5);
    }
    while (n--) {
        b1(0x2B);                       // dec hl / ld a,h / or l / jp z,label
        b2(0x7C, 0xB5);
        jump_to(0xCA, g_lpos[ip[1] & 255]);
        ip += 2;
        if (*ip == ',')
            ip++;
    }
    if (c == K_GOSUB)
        b1(0xD1);
}

void drawing(int c)                     // a statement of the screen or of sound: its numbers, then the runtime's
{
    int n = 0, k = c - K_INK;
    while (!at_end()) {
        if (n)
            need(',');
        if (n >= g_amax[k])
            fail(E_ARGS);
        whole();
        code(0x22, N_ARGS + 2 * n++);
    }
    if (n < g_amin[k])
        fail(E_ARGS);
    service(S_GSTMT, c | n << 8);
}

int at_end_(char *p)
{
    int c = *p & 255;
    return c == T_EOL || c == ':' || c == K_ELSE;
}

void statement()                        // the one at ip
{
    int c = *ip & 255;
    char *at = ip;
    unsigned w;
    if (c == T_VAR) {
        if (g_skind[ip[1] & 255] == S_PROC)
            call_();
        else
            let();
        return;
    }
    ip++;
    w = getw(ip);
    switch (c) {
    case K_LET:
        let();
        return;
    case K_IF:
        ip += 3;
        unless(w);
        need(K_THEN);
        return;
    case K_ELSE:
    case K_ELSEIF:
        ip += 3;
        jump_to(0xC3, w);
        return;
    case K_ENDIF:
    case K_REPEAT:
        return;
    case K_WHILE:
        ip += 3;
        unless(w);
        return;
    case K_WEND:
    case K_UNTIL:
        ip += 3;
        if (g_tune)
            routine(N_POLL);
        if (c == K_WEND)
            jump_to(0xC3, w);
        else
            unless(w);
        return;
    case K_EXIT:
        jump_to(0xC3, w);
        ip = tnext(ip + 3);
        return;
    case K_FOR:
        for_();
        return;
    case K_NEXT:
        next_();
        return;
    case K_GOTO:
    case K_GOSUB:
        if (*ip != T_LABEL)
            fail(E_SYNTAX);
        if (c == K_GOSUB)
            routine(N_DEEP);
        jump_to(c == K_GOTO ? 0xC3 : 0xCD, g_lpos[ip[1] & 255]);
        ip += 2;
        return;
    case K_RETURN:
    case K_ENDPROC:
        b1(0xC9);
        return;
    case K_ON:
        on_();
        return;
    case K_END:
        service(S_END, 0);
        return;
    case K_PROC:                        // (nobody comes in here from above)
        jump_to(0xC3, w);
        if (ip[3] != T_VAR)
            fail(E_SYNTAX);
        ip = g_prog + g_saddr[ip[4] & 255];
        return;
    case K_FRAME:
        ld_hl(1);
        service(S_FRAMES, 0);
        return;
    case K_PAUSE:
        whole();
        service(S_FRAMES, 0);
        return;
    case K_POKE:
    case K_DPOKE:
        whole();
        b1(0xE5);
        need(',');
        whole();
        b1(0xE3);                       // ex (sp),hl: the value under the address
        in_pool();
        b2(0xD1, 0x73);                 // pop de / ld (hl),e
        if (c == K_DPOKE)
            b2(0x23, 0x72);
        return;
    case K_CONST: case K_BYTE: case K_DIM: case K_LOCAL: case K_DATA: case K_BYTES: case K_WORDS: case K_PIXELS:
    case K_PIXELSM: case K_INCBIN: case K_INCLUDE:
        skip_stmt();
        return;
    case K_CALL: case K_INLINE: case K_BANK:
        service(S_FAIL, E_NOTYET);      // (when the program comes to it, as sb says so)
        skip_stmt();
        return;
    }
    if (c >= K_INK && c <= K_MUSIC) {
        drawing(c);
        return;
    }
    if (c != K_PRINT && c != K_LOCATE && c != K_CLS && c != K_MODE && c != K_PEN && c != K_PAPER && c != K_EVERY && c != K_AFTER
        && c != K_RANDOMIZE && c != K_LOAD && c != K_SAVE && c != K_READ && c != K_RESTORE
        && (c < K_SETTEXT || c > K_MENU) && (c < F_WINDOW || c > F_EVENT))
        fail(E_SYNTAX);
    service(S_STMT, at - g_prog);       // as the interpreter does it
    skip_stmt();
}

void targets()                          // all places that something jumps to; and the ends of one-line ifs, which link() left
{
    char *p, *q;
    int c, i;
    for (p = g_prog; p < g_prog + g_ptop; p = tnext(p)) {
        c = *p & 255;
        if (c < K_IF)
            continue;
        if (c >= K_INK && c <= K_MUSIC && c >= K_SOUND)
            g_tune = 1;
        if (c == K_IF && !getw(p + 1)) {
            q = p + 4;
            while ((*q & 255) != K_THEN) {
                if (!*q)
                    fail(E_SYNTAX);
                q = tnext(q);
            }
            char *keep = ip;
            ip = q + 1;
            skip_then();
            putw(p + 1, ip - g_prog);
            ip = keep;
        }
        if (c == K_ELSE && !getw(p + 1)) {
            for (q = p; *q; q = tnext(q))
                ;
            putw(p + 1, q - g_prog);
        }
        if (c == K_IF || c == K_ELSE || c == K_ELSEIF || c == K_WHILE || c == K_WEND || c == K_UNTIL || c == K_EXIT || c == K_PROC || c == K_FOR)
            mark(getw(p + 1));
    }
    for (i = 0; i < g_nlab; i++)
        mark(g_lpos[i]);
    for (i = 0; i < g_nsym; i++)
        if (g_skind[i] == S_PROC)
            mark(g_saddr[i]);
}

int g_fl;                               // where the code of each line is

void compile()
{
    char *end = g_prog + g_ptop;
    unsigned pos;
    int k, r = 0;
    for (k = 0; k < nrt_size; k++) {    // what the code calls, in front of it
        if (r < nrt_nrel && k == nrt_rel[r] - 1) {
            r++;
            note(0);
        }
        b1(nrt_code[k]);
    }
    ip = g_prog;
    g_line = 0;
    putw(g_word, co);
    if (g_nline)
        write(g_fl, g_word, 2);
    while (ip < end) {
        pos = ip - g_prog;
        marked(pos);
        if (!*ip) {
            ip++;
            if (++g_line < g_nline) {
                putw(g_word, co);
                write(g_fl, g_word, 2);
            }
            continue;
        }
        if (*ip == ':')
            ip++;
        else if (*ip == T_LABDEF)
            ip += 2;
        else {
            g_depth = 0;
            statement();
        }
    }
    service(S_END, 0);
    full();
}

void mark(unsigned pos) { g_mark[pos >> 3] |= 1 << (pos & 7); }

void marked(unsigned pos)               // the code of what is there begins here
{
    if (g_mark[pos >> 3] & 1 << (pos & 7)) {
        if (g_nt >= TARGETS)
            fail(E_LARGE);
        g_tpos[g_nt] = pos;
        g_tadr[g_nt++] = co;
    }
}

unsigned code_of(unsigned pos)          // where the code of a place in the tokens is
{
    int a = 0, b = g_nt;
    while (a < b) {
        int m = (a + b) >> 1;
        if (g_tpos[m] < pos)
            a = m + 1;
        else
            b = m;
    }
    if (a == g_nt || g_tpos[a] != pos)
        return co - 6;                  // (the program's end)
    return g_tadr[a];
}
#include "sbwrite.h"
