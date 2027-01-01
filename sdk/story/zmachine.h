// zmachine.h - the Z-machine: its stack, variables, calls and branches (sdk/story/story.cpp)
//
// The stack (stk) has the words of the routines that run, a frame each: four words, the routine's variables, and what it has
// pushed. The four: the block it returns to; the place there, and the variable that the value goes to (high byte); how many
// variables, and with how many numbers it was called (high byte: 1 no value is wanted, 2 it was called from here, by now_call);
// the frame before, as bytes from stk.
enum { FR_VOID = 1, FR_NOW = 2 };
int g_stop, g_rv;                       // now_call's routine has returned, with this
u16 h_glob, h_obj, h_dict, h_abbr, h_alph, h_ends, h_rout, h_str;       // what the header says
u16 g_rnd = 1, g_seq;                   // the dice; not 0: random() counts up to this
int g_count;
u16 g_time, g_troutine;                 // a timed read: its routine

int header(int at) { return rw(at); }

int getv(int v)
{
    if (!v) {
        if (zsp <= zfp) {
            fatal("its stack is empty");
            return 0;
        }
        return *--zsp;
    }
    if (v < 16)
        return zfp[v - 1];
    return rw(h_glob + (v - 16) * 2);
}

void setv(int v, int val)
{
    if (!v) {
        if (zsp >= stk + g_nstk) {
            fatal("its stack is full");
            return;
        }
        *zsp++ = val;
    } else if (v < 16)
        zfp[v - 1] = val;
    else
        ww(h_glob + (v - 16) * 2, val);
}

int peekv(int v)                        // the same where the variable itself is meant: the stack's top stays there
{
    return v ? getv(v) : zsp > zfp ? zsp[-1] : 0;
}

void pokev(int v, int val)
{
    if (!v && zsp > zfp)
        zsp--;
    setv(v, val);
}

void store(int val) { setv(nb(), val); }

void unpack(u16 p, int text, u16 *b, int *off)  // a packed address: of a routine, or of a text
{
    if (g_ver < 4) {
        *b = p >> 7;
        *off = (p & 127) << 1;
    } else if (g_ver == 8) {
        *b = p >> 5;
        *off = (p & 31) << 3;
    } else {
        u16 more = g_ver == 7 ? text ? h_str : h_rout : 0;      // (in units of 8 bytes)
        *b = (p >> 6) + (more >> 5);
        *off = ((p & 63) << 2) + ((more & 31) << 3);
        if (*off > 255) {
            *off -= 256;
            ++*b;
        }
    }
}

void call(int var, int how)             // za[0] with the numbers after it
{
    u16 b, *f = zsp;
    int off, nl, k;
    if (!za[0]) {
        if (how & FR_NOW) {
            g_stop = 1;
            g_rv = 0;
        } else if (!(how & FR_VOID))
            setv(var, 0);
        return;
    }
    if (f + 20 >= stk + g_nstk) {
        fatal("its stack is full");
        return;
    }
    if (zn < 1)
        zn = 1;
    f[0] = zpcb;
    f[1] = pc_low() | var << 8;
    f[3] = (char *)zfp - (char *)stk;
    unpack(za[0], 0, &b, &off);
    setpc(b, off);
    nl = nb();
    if (nl > 15) {
        fatal("no routine is there");
        return;
    }
    f[2] = nl | (zn - 1) << 4 | how << 8;
    zfp = f + 4;
    for (k = 0; k < nl; k++) {
        int v = 0;
        if (g_ver < 5) {
            v = nb();
            v = v << 8 | nb();
        }
        zfp[k] = k < zn - 1 ? za[k + 1] : v;
    }
    zsp = zfp + nl;
}

void ret(int val)
{
    u16 *f = zfp - 4;
    int how = f[2] >> 8, var = f[1] >> 8;
    if (f == stk) {
        fatal("it returns from its main routine");
        return;
    }
    zsp = f;
    zfp = (u16 *)((char *)stk + f[3]);
    setpc(f[0], f[1] & 255);
    if (how & FR_NOW) {
        g_stop = 1;
        g_rv = val;
    } else if (!(how & FR_VOID))
        setv(var, val);
}

void jump(s16 d)                        // from here
{
    int o = pc_low() + d;
    setpc(zpcb + (o >> 8), o & 255);
}

void branch(int yes)
{
    int b = nb(), d = b & 63;
    if (!(b & 64)) {
        d = d << 8 | nb();
        if (d & 0x2000)
            d -= 0x4000;
    }
    if (!(b & 128) == !yes) {
        if (d == 0 || d == 1)
            ret(d);
        else
            jump(d - 2);
    }
}

// ---- an instruction's first bytes -----------------------------------------------------------------
void number_in(int kind)                // one more: 0 a word, 1 a byte, 2 a variable
{
    int v = nb();
    za[zn++] = kind == 1 ? v : kind == 2 ? getv(v) : v << 8 | nb();
}

void numbers_in(int types)
{
    for (int s = 6; s >= 0 && (types >> s & 3) != 3; s -= 2)
        number_in(types >> s & 3);
}

void decode(int b)                      // b: its first byte, which has been read
{
    int t;
    zn = 0;
    if (b < 128) {
        zop = b & 31;
        number_in(b & 64 ? 2 : 1);
        number_in(b & 32 ? 2 : 1);
    } else if (b < 176) {
        zop = b & 0x8F;
        number_in(b >> 4 & 3);
    } else if (b < 192) {
        zop = b;
        if (b == 190 && g_ver >= 5) {
            zop = 256 + nb();
            numbers_in(nb());
        }
    } else {
        zop = b < 224 ? b & 31 : b;
        t = nb();
        if (b == 236 || b == 250) {
            int u = nb();
            numbers_in(t);
            if (zn == 4)
                numbers_in(u);
        } else
            numbers_in(t);
    }
}

void run();

int now_call(u16 routine)               // a routine of the story's called from here (a timed read): its value
{
    u16 keep[8];
    int kn = zn, kop = zop, v;
    memcpy((char *)keep, (char *)za, sizeof ZS->a_);
    za[0] = routine;
    zn = 1;
    g_stop = 0;
    call(0, FR_NOW);
    if (!g_stop)
        run();
    g_stop = 0;
    v = g_rv;
    memcpy((char *)za, (char *)keep, sizeof ZS->a_);
    zn = kn;
    zop = kop;
    return v;
}

int timer() { return now_call(g_troutine) || g_over; }

// ---- the beginning --------------------------------------------------------------------------------
void tell_it()                          // what the story may ask about this machine, in its header
{
    int f = rb(1);
    if (g_ver == 3)
        f = (f & 0x8F) | 0x20;          // (it has a status line, and can split the screen)
    else {
        f = (f & 0x40) | 0x90;          // (letters all of one width; a read with a time; no colours, pictures, bold)
        wb_(0x1E, 6);                   // (the PC's interpreter's number, as most say)
        wb_(0x1F, 'L');
        wb_(0x20, plain ? 255 : rows);
        wb_(0x21, plain ? 80 : cols);
    }
    wb_(1, f);
    if (g_ver >= 5) {
        ww(0x22, plain ? 80 : cols);
        ww(0x24, plain ? 255 : rows);
        wb_(0x26, 1);
        wb_(0x27, 1);
        wb_(0x2C, 2);                   // (white on black)
        wb_(0x2D, 9);
        wb_(0x11, rb(0x11) & 0x57);     // (undo is there; no pictures, mouse, colours, sounds)
    }
    wb_(0x32, 1);                       // (the standard's number: 1.0)
    wb_(0x33, 0);
}

int story_open()
{
    if (!memory_open())
        return 0;
    dynamic_load();
    if (g_swap < 0)
        g_first = g_hand = g_ndyn;
    h_glob = rw(0x0C);
    h_obj = rw(0x0A);
    h_dict = rw(8);
    h_abbr = rw(0x18);
    h_alph = g_ver >= 5 ? rw(0x34) : 0;
    h_ends = g_ver >= 5 ? rw(0x2E) : 0;
    h_rout = rw(0x28);
    h_str = rw(0x2A);
    return !g_over;
}

void begin()                            // at its first instruction
{
    u16 at = rw(6);
    tell_it();
    memset((char *)stk, 0, 8);
    zfp = zsp = stk + 4;
    setpc(at >> 8, at & 255);
    win = 0;
    set_style(0);
    split(0);
    clear();
}

void machine_open(int seed)
{
#ifdef CORE
    char *h = (char *)zcore_code - 1;   // (its own addresses)
    for (int i = 0; i < zcore_nrel; i++) {
        h += zcore_gap[i];
        *(unsigned *)h += (unsigned)zcore_code;
    }
    ZS->map_ = map;
    ZS->glob_ = h_glob;
    ZS->obj_ = g_ver < 4 ? h_obj + 53 : h_obj + 112;
    ZS->ver_ = g_ver;
    ZS->shift_ = g_ver < 4 ? 1 : g_ver < 6 ? 2 : g_ver == 8 ? 3 : 0;
    ZS->lim_ = ((unsigned)(stk + g_nstk) >> 8) - 1;
    ZS->stk_ = stk;
    ZS->nblk_ = g_nblk;
    ZS->ndyn_ = g_ndyn - 1;
#endif
    if (seed)
        g_rnd = seed;
    else
        g_rnd = (u16)jiffies() * 31 + getpid() | 1;
    begin();
}
