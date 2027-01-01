// sbrun.cpp - what a compiled SuperBASIC program runs on (plan item 240; docs/SUPERBASIC.md, section 5)
//
//      on the PC:   tools/lcc.py sdk/sb/sbrun.cpp -o SBRUN --pages 96, then tools/mksbrt.py makes sbrt of it
//
// It is no program by itself: the compiler (sbc.cpp) copies it and adds the machine code behind native(), the program's data
// behind image(), each at the end of a part of its own, where nothing is in this file ("#pragma last").
//
// The machine code does whole numbers, bytes, fixed point, arrays, and where the program goes. For all else it calls n_svc
// (nrt.asm) with what is to be done: a statement, a value or a comparison out of the tokens, which the interpreter then does
// as it always has (sb.cpp, of which this is most); or a drawing statement whose numbers are worked out already.
#define RUN 1
#define NOMAIN 1
// (what runs the tokens is in the first part, all of it: calls between parts go through the kernel)
#pragma first one value param fixed
#pragma part rare gsprites native take
#include "sb.cpp"
#include "sbimage.h"

int desk_call(int address, int a, int b, int c, int d);
unsigned g_from;                        // where the machine code begins, from its room's beginning
unsigned g_where;                       // the place in the machine code that has something done, 0: ip says where it is

int line_at(unsigned at);
unsigned place_of(unsigned pos);

#pragma last native n_code
char n_code[CODE_ROOM];
#pragma last take n_image
char n_image[IMAGE_ROOM];

// ---- done by the interpreter: near it, in its part
void one(unsigned pos)                  // the statement there
{
    ip = g_prog + pos;
    g_one = 1;
    run(-1);
    if (g_one > 1)                      // (never: the library has sb_expr, which is wanted, together with it)
        sb_fast();
}

int value(unsigned pos, int all)        // the value there: a function's, or (all) a comparison of strings
{
    ip = g_prog + pos;
    if (all)
        bin(5);
    else
        primary();
    if (vt == TY_STR)
        fail(E_TYPE);
    return vi;
}

void param(int i, unsigned pos)         // a string for a procedure
{
    ip = g_prog + pos;
    expr();
    g_at = g_saddr[i];
    store(i);
}

int fixed(int c, int a, int b, int ta)  // fixed x fixed; a (ta its type) / fixed
{
    long q;
    if (c == '*') {
        q = (long)a * b;
        return (int)(q < 0 ? -((-q) >> 4) : q >> 4);
    }
    if (!b)
        fail(R_DIV0);
    q = (long)(ta == TY_FIX ? a : a << 4) * 16;
    return (int)(q / b);
}

int native(unsigned at);
void image();

int main(int argc, char **argv)
{
    g_wait = argc > 1 && !strcmp(argv[1], "-w");
    prec_init();
    g_tty = isatty(1);
    stackguard();
    if (setjmp(g_jmp)) {
        flush();
        gclose();
        keys_end();
        printf("%s%s in line %d\n", g_on ? "\n" : "", g_err >= 50 ? g_rmsg[g_err - 50] : g_cmsg[g_err],
               srcline(g_where ? line_at(g_where) : line_of(ip)));
        ended();
        return 1;
    }
    image();
    g_runs = 1;
    g_t0 = jiffies();
    ip = g_prog;
    g_pend = g_prog + g_ptop;
    for (int k = 0; k < g_nsym; k++)    // (the expressions that are left to the interpreter: sb_expr)
        g_fv[k] = g_skind[k] == S_VAR && g_stype[k] == TY_INT ? (unsigned)(g_prog + g_saddr[k]) : 0;
    g_fast = 1;
    if (!native(g_from)) {              // (one return more than there were gosubs)
        ip = g_prog + g_ptop - 1;
        fail(E_NOBLOCK);
    }
    flush();
    if (g_gm >= 0 && g_tty) {           // the picture stays until a key is pressed
        while (inkey())
            ;
        while (!inkey()) {
            if (g_snd)
                snd_poll();
            msleep(40);
        }
        g_wait = 0;
    }
    gclose();
    keys_end();
    ended();
    return 0;
}

// ---- the machine code, and what it wants done
int native(unsigned at)                 // from this place on, until it returns (0) or ends (1)
{
    char st[STACK_ROOM];
    unsigned keep = *(unsigned *)(n_code + N_SP);
    int w;
    *(int *)(st + STACK_ROOM - 2) = (int)n_code + N_EXIT;
    *(int *)(st + STACK_ROOM - 4) = (int)n_code + at;
    *(int *)(n_code + N_SP) = (int)st + STACK_ROOM - 4;
    for (;;) {
        *(unsigned *)(n_code + N_LOW) = -((int)st + 64);        // (64: what one line may put on it)
        *(unsigned *)(n_code + N_SEED) = g_seed;
        desk_call((int)n_code, 0, 0, 0, 0);
        g_seed = *(unsigned *)(n_code + N_SEED);
        w = *(int *)(n_code + N_WORD);
        g_where = n_code[N_REQ] <= S_BIN || n_code[N_REQ] == S_PARAM ? 0 : **(unsigned **)(n_code + N_SP) - (int)n_code;
        switch (n_code[N_REQ]) {
        case S_STMT:
            one(w);
            break;
        case S_PRIM:
            *(int *)(n_code + N_HL) = value(w, 0);
            break;
        case S_BIN:
            *(int *)(n_code + N_HL) = value(w, 1);
            break;
        case S_GSTMT:
            flush();
            memcpy((char *)g_a, n_code + N_ARGS, 16);
            gstmt(w & 255, w >> 8);
            break;
        case S_GFUNC:
            *(int *)(n_code + N_HL) = gfunc(w, *(int *)(n_code + N_TWO), *(int *)(n_code + N_TWO + 2));
            break;
        case S_FRAMES:
            frames(*(int *)(n_code + N_HL));
            break;
        case S_PARAM:
            param(*(int *)(n_code + N_HL), w);
            break;
        case S_FIXED:
            *(int *)(n_code + N_HL) = fixed(w & 255, *(int *)(n_code + N_TWO), *(int *)(n_code + N_TWO + 2), w >> 8);
            break;
        case S_POLL:
            snd_poll();
            break;
        case S_FAIL:                    // (the program says so itself)
            fail(w);
        case S_ERROR:                   // a routine of nrt.asm
            g_where = w - (int)n_code;
            fail(n_code[N_HL]);
        default:                        // S_END, S_BACK
            *(unsigned *)(n_code + N_SP) = keep;        // (a timer's, called out of the program's: that one's stack again)
            return n_code[N_REQ] == S_END;
        }
    }
}

void native_timer(unsigned pos)         // the subroutine of a timer, by its place in the tokens
{
    native(place_of(pos));
}

// ---- the program's data
void take(char *to, int n)
{
    memcpy(to, n_image + g_from, n);
    g_from += n;
}

unsigned g_places, g_lines;             // where the labels' places and the lines' are

void image()
{
    struct Image h;
    g_from = 0;
    take((char *)&h, sizeof h);
    g_ptop = h.ptop;
    g_mtop = h.mtop;
    g_dbase = h.dbase;
    g_nline = h.nline;
    g_nsym = h.nsym;
    g_nlab = h.nlab;
    g_ninc = h.ninc;
    take((char *)g_incat, g_ninc * 2);
    take((char *)g_incn, g_ninc * 2);
    take(g_skind, g_nsym);
    take(g_stype, g_nsym);
    take(g_scap, g_nsym);
    take((char *)g_saddr, g_nsym * 2);
    take((char *)g_sd1, g_nsym * 2);
    take((char *)g_sd2, g_nsym * 2);
    take((char *)g_lpos, g_nlab * 2);
    take((char *)g_laddr, g_nlab * 2);
    g_places = g_from;                  // (these stay here)
    g_lines = g_from += g_nlab * 2;
    g_from += g_nline * 2;
    take(g_prog, h.filled);
    g_from = h.start;
}

unsigned place_of(unsigned pos)         // where the machine code of a label is
{
    for (int l = 0; l < g_nlab; l++)
        if (g_lpos[l] == pos)
            return *(unsigned *)(n_image + g_places + 2 * l);
    fail(E_LABEL);
    return 0;
}

int line_at(unsigned at)                // the line whose machine code that is
{
    int l = 0;
    while (l + 1 < g_nline && *(unsigned *)(n_image + g_lines + 2 * l + 2) < at)
        l++;
    return l;
}
