// csnum.cpp - the numbers of C# that a Z80 and its C++ compiler do not have
//
// long and ulong have 64 bits and double is an IEEE 754 double: eight bytes
// each, a cs_Q. Such a value does not fit in the registers, so it lives in
// memory, and what stands for it in the C++ that lcs.py writes is its
// address: a + b is cs_qadd(&place, a, b), which puts the sum at place and
// gives place back. Every routine here may be handed the same address for
// its result and for an operand.
//
// (Included by csrt.cpp; each routine between #ifdef CS_name and #endif, as
// there.)

// ---- long, ulong ------------------------------------------------------------------

//@ cs_qmov:
#ifdef CS_cs_qmov
cs_Q *cs_qmov(cs_Q *d, cs_Q *s)         // d = s
{
    d->lo = s->lo;
    d->hi = s->hi;
    return d;
}
#endif

//@ cs_qfi:
#ifdef CS_cs_qfi
cs_Q *cs_qfi(cs_Q *d, long v)           // an int as a long
{
    d->lo = (unsigned long)v;
    d->hi = v < 0 ? 0xFFFFFFFF : 0;
    return d;
}
#endif

//@ cs_qfu:
#ifdef CS_cs_qfu
cs_Q *cs_qfu(cs_Q *d, unsigned long v)  // a uint as a long
{
    d->lo = v;
    d->hi = 0;
    return d;
}
#endif

//@ cs_qadd:
#ifdef CS_cs_qadd
cs_Q *cs_qadd(cs_Q *d, cs_Q *a, cs_Q *b)
{
    unsigned long lo = a->lo + b->lo;
    unsigned long hi = a->hi + b->hi;
    if (lo < b->lo)
        hi++;
    d->lo = lo;
    d->hi = hi;
    return d;
}
#endif

//@ cs_qsub:
#ifdef CS_cs_qsub
cs_Q *cs_qsub(cs_Q *d, cs_Q *a, cs_Q *b)
{
    unsigned long lo = a->lo - b->lo;
    unsigned long hi = a->hi - b->hi;
    if (a->lo < b->lo)
        hi--;
    d->lo = lo;
    d->hi = hi;
    return d;
}
#endif

//@ cs_qinc:
#ifdef CS_cs_qinc
cs_Q *cs_qinc(cs_Q *d, int by)          // d += by (a small number: ++ and --)
{
    unsigned long lo = d->lo;
    if (by < 0) {
        d->lo = lo - (unsigned long)(0 - by);
        if (d->lo > lo)
            d->hi--;
    } else {
        d->lo = lo + (unsigned long)by;
        if (d->lo < lo)
            d->hi++;
    }
    return d;
}
#endif

//@ cs_qneg:
#ifdef CS_cs_qneg
cs_Q *cs_qneg(cs_Q *d, cs_Q *a)
{
    unsigned long lo = 0 - a->lo;
    d->hi = ~a->hi + (lo ? 0 : 1);
    d->lo = lo;
    return d;
}
#endif

//@ cs_qnot:
#ifdef CS_cs_qnot
cs_Q *cs_qnot(cs_Q *d, cs_Q *a)
{
    d->lo = ~a->lo;
    d->hi = ~a->hi;
    return d;
}
#endif

//@ cs_qbit:
#ifdef CS_cs_qbit
cs_Q *cs_qbit(cs_Q *d, cs_Q *a, cs_Q *b, char op)       // a & b, a | b, a ^ b
{
    if (op == '&') {
        d->lo = a->lo & b->lo;
        d->hi = a->hi & b->hi;
    } else if (op == '|') {
        d->lo = a->lo | b->lo;
        d->hi = a->hi | b->hi;
    } else {
        d->lo = a->lo ^ b->lo;
        d->hi = a->hi ^ b->hi;
    }
    return d;
}
#endif

//@ cs_qshl:
#ifdef CS_cs_qshl
cs_Q *cs_qshl(cs_Q *d, cs_Q *a, int n)  // a << n
{
    unsigned long lo = a->lo;
    unsigned long hi = a->hi;
    n = n & 63;
    if (n >= 32) {
        hi = lo << (n - 32);
        lo = 0;
    } else if (n) {
        hi = (hi << n) | (lo >> (32 - n));
        lo = lo << n;
    }
    d->lo = lo;
    d->hi = hi;
    return d;
}
#endif

//@ cs_qshr:
#ifdef CS_cs_qshr
cs_Q *cs_qshr(cs_Q *d, cs_Q *a, int n, char sign)       // a >> n; sign: of a long (the sign bit comes in)
{
    unsigned long lo = a->lo;
    unsigned long hi = a->hi;
    unsigned long fill = (sign && (hi & 0x80000000)) ? 0xFFFFFFFF : 0;
    n = n & 63;
    if (n >= 32) {
        lo = hi >> (n - 32);
        if (fill && n > 32)
            lo = lo | (fill << (64 - n));
        hi = fill;
    } else if (n) {
        lo = (lo >> n) | (hi << (32 - n));
        hi = (hi >> n) | (fill << (32 - n));
    }
    d->lo = lo;
    d->hi = hi;
    return d;
}
#endif

//@ cs_qcmp:
#ifdef CS_cs_qcmp
int cs_qcmp(cs_Q *a, cs_Q *b)           // two longs: -1, 0, 1
{
    if (a->hi != b->hi)
        return (long)a->hi < (long)b->hi ? -1 : 1;
    if (a->lo != b->lo)
        return a->lo < b->lo ? -1 : 1;
    return 0;
}
#endif

//@ cs_qcmpu:
#ifdef CS_cs_qcmpu
int cs_qcmpu(cs_Q *a, cs_Q *b)          // two ulongs
{
    if (a->hi != b->hi)
        return a->hi < b->hi ? -1 : 1;
    if (a->lo != b->lo)
        return a->lo < b->lo ? -1 : 1;
    return 0;
}
#endif

//@ cs_qeq:
#ifdef CS_cs_qeq
char cs_qeq(cs_Q *a, cs_Q *b)
{
    return a->lo == b->lo && a->hi == b->hi;
}
#endif

//@ cs_qnz: cs_xzero
#ifdef CS_cs_qnz
cs_Q *cs_qnz(cs_Q *a)                   // a, to divide by: not zero
{
    if (!a->lo && !a->hi)
        cs_xzero();
    return a;
}
#endif

//@ cs_qmul:
#ifdef CS_cs_qmul
cs_Q *cs_qmul(cs_Q *d, cs_Q *a, cs_Q *b)        // the low 64 bits of a * b (the same for long and ulong)
{
    unsigned long a0 = a->lo & 0xFFFF;
    unsigned long a1 = a->lo >> 16;
    unsigned long b0 = b->lo & 0xFFFF;
    unsigned long b1 = b->lo >> 16;
    unsigned long p0 = a0 * b0;         // (16 bits times 16: the quick way through the library)
    unsigned long p1 = a0 * b1;
    unsigned long p2 = a1 * b0;
    unsigned long mid = p1 + p2;
    unsigned long hi = a1 * b1 + (mid >> 16);
    unsigned long lo = p0 + (mid << 16);
    if (mid < p1)
        hi += 0x10000;
    if (lo < p0)
        hi++;
    if (a->hi)
        hi += a->hi * b->lo;
    if (b->hi)
        hi += a->lo * b->hi;
    d->lo = lo;
    d->hi = hi;
    return d;
}
#endif

//@ cs_qdm:
#ifdef CS_cs_qdm
void cs_qdm(cs_Q *q, cs_Q *r, cs_Q *a, cs_Q *b) // q = a / b and r = a % b for ulongs; b is not 0
{
    unsigned long al = a->lo;
    unsigned long ah = a->hi;
    unsigned long bl = b->lo;
    unsigned long bh = b->hi;
    unsigned long ql = 0;
    unsigned long qh = 0;
    unsigned long rl = 0;
    unsigned long rh = 0;
    unsigned long cur;
    cs_Q x, y, z;
    if (!ah && !bh) {                   // both fit in 32 bits
        ql = al / bl;
        rl = al % bl;
    } else if (!bh && bl < 0x10000) {   // a short divisor: four digits of 16 bits, one after the other
        cur = ah >> 16;
        qh = (cur / bl) << 16;
        cur = ((cur % bl) << 16) | (ah & 0xFFFF);
        qh = qh | (cur / bl);
        cur = ((cur % bl) << 16) | (al >> 16);
        ql = (cur / bl) << 16;
        cur = ((cur % bl) << 16) | (al & 0xFFFF);
        ql = ql | (cur / bl);
        rl = cur % bl;
    } else if (ah < bh || (ah == bh && al < bl)) {     // a < b
        rl = al;
        rh = ah;
    } else {                            // bit by bit: the library does that, in assembler
        x.lo = al;
        x.hi = ah;
        y.lo = bl;
        y.hi = bh;
        div64((unsigned *)&x, (unsigned *)&y, (unsigned *)&z);
        ql = x.lo;
        qh = x.hi;
        rl = z.lo;
        rh = z.hi;
    }
    q->lo = ql;
    q->hi = qh;
    r->lo = rl;
    r->hi = rh;
}
#endif

//@ cs_qdiv: cs_qdm
#ifdef CS_cs_qdiv
cs_Q *cs_qdiv(cs_Q *d, cs_Q *a, cs_Q *b, char how)      // how: 0 a / b, 1 a % b, and 2 more for ulong
{
    cs_Q x, y, q, r;
    char na = 0;
    char nb = 0;
    x.lo = a->lo;
    x.hi = a->hi;
    y.lo = b->lo;
    y.hi = b->hi;
    if (how < 2) {                      // signed: the sizes are divided, the signs put back
        if (x.hi & 0x80000000) {
            na = 1;
            x.lo = 0 - x.lo;
            x.hi = ~x.hi + (x.lo ? 0 : 1);
        }
        if (y.hi & 0x80000000) {
            nb = 1;
            y.lo = 0 - y.lo;
            y.hi = ~y.hi + (y.lo ? 0 : 1);
        }
    }
    cs_qdm(&q, &r, &x, &y);
    if (how & 1) {                      // the remainder has the sign of a
        q.lo = r.lo;
        q.hi = r.hi;
        nb = 0;
    }
    if (na != nb) {
        q.lo = 0 - q.lo;
        q.hi = ~q.hi + (q.lo ? 0 : 1);
    }
    d->lo = q.lo;
    d->hi = q.hi;
    return d;
}
#endif

//@ cs_fmtqu: cs_fmtu cs_qdm
#ifdef CS_cs_fmtqu
unsigned cs_fmtqu(cs_Q *v, char *t)     // a ulong in decimal at t: how many characters (20 at most)
{
    cs_Q x, ten, r;
    unsigned parts[5];
    char np = 0;
    unsigned n, k, w;
    char d[4];
    if (!v->hi)
        return cs_fmtu(v->lo, t);
    x.lo = v->lo;
    x.hi = v->hi;
    ten.lo = 10000;
    ten.hi = 0;
    while (x.hi || x.lo > 9999) {       // four digits at a time
        cs_qdm(&x, &r, &x, &ten);
        parts[np++] = (unsigned)r.lo;
    }
    n = cs_fmtu(x.lo, t);
    while (np) {
        w = parts[--np];
        for (k = 4; k; k--) {
            d[k - 1] = '0' + (char)(w % 10);
            w = w / 10;
        }
        for (k = 0; k < 4; k++)
            t[n++] = d[k];
    }
    return n;
}
#endif

//@ cs_fmtq: cs_fmtqu
#ifdef CS_cs_fmtq
unsigned cs_fmtq(cs_Q *v, char *t)      // a long
{
    cs_Q x;
    if (!(v->hi & 0x80000000))
        return cs_fmtqu(v, t);
    x.lo = 0 - v->lo;
    x.hi = ~v->hi + (x.lo ? 0 : 1);
    t[0] = '-';
    return cs_fmtqu(&x, t + 1) + 1;
}
#endif

//@ cs_bq: cs_broom cs_fmtq cs_fmtqu
#ifdef CS_cs_bq
void cs_bq(cs_Q *v, char sign)          // a long (sign) or a ulong joins the string being put together
{
    cs_broom(21);
    cs_bn += sign ? cs_fmtq(v, cs_bb + cs_bn) : cs_fmtqu(v, cs_bb + cs_bn);
}
#endif

//@ cs_bqx: cs_broom cs_fmtx
#ifdef CS_cs_bqx
void cs_bqx(cs_Q *v, int width, char upper)     // {v:X8}
{
    unsigned n;
    cs_broom(width > 16 ? width : 16);
    if (v->hi) {
        cs_bn += cs_fmtx(v->hi, cs_bb + cs_bn, width - 8, upper);
        n = cs_fmtx(v->lo, cs_bb + cs_bn, 8, upper);
    } else
        n = cs_fmtx(v->lo, cs_bb + cs_bn, width > 8 ? 8 : width, upper);
    if (!v->hi && width > 8) {          // (more than eight digits asked of a small number: zeroes in front)
        memmove(cs_bb + cs_bn + width - 8, cs_bb + cs_bn, n);
        memset(cs_bb + cs_bn, '0', width - 8);
        n += width - 8;
    }
    cs_bn += n;
}
#endif

//@ cs_bqd: cs_broom cs_fmtq cs_fmtqu
#ifdef CS_cs_bqd
void cs_bqd(cs_Q *v, int width, char sign)      // {v:D8}: at least width digits
{
    char t[21];
    unsigned n = sign ? cs_fmtq(v, t) : cs_fmtqu(v, t);
    unsigned neg = t[0] == '-';
    unsigned digits = n - neg;
    cs_broom(n + (width > 0 ? width : 0));
    if (neg)
        cs_bb[cs_bn++] = '-';
    while ((int)digits < width) {
        cs_bb[cs_bn++] = '0';
        digits++;
    }
    memcpy(cs_bb + cs_bn, t + neg, n - neg);
    cs_bn += n - neg;
}
#endif

//@ cs_qtos: cs_fmtq cs_fmtqu
#ifdef CS_cs_qtos
char *cs_qtos(cs_Q *v, char sign)       // ToString() of a long or a ulong
{
    char t[21];
    unsigned n = sign ? cs_fmtq(v, t) : cs_fmtqu(v, t);
    char *s = cs_newstr(n);
    memcpy(s, t, n);
    return s;
}
#endif

//@ cs_qparse: cs_qmul
#ifdef CS_cs_qparse
char cs_qparse(char *s, cs_Q *out, char sign)   // long.TryParse, ulong.TryParse: blanks, a sign, digits, blanks
{
    unsigned n, i = 0;
    char neg = 0;
    char any = 0;
    cs_Q v, ten, dg;
    v.lo = 0;
    v.hi = 0;
    ten.lo = 10;
    ten.hi = 0;
    dg.hi = 0;
    out->lo = 0;
    out->hi = 0;
    if (!s)
        return 0;
    n = ((unsigned *)s)[-1];
    while (i < n && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    if (i < n && (s[i] == '-' || s[i] == '+')) {
        neg = s[i] == '-';
        i++;
    }
    while (i < n && s[i] >= '0' && s[i] <= '9') {
        if (v.hi > 0x19999999)          // times ten would not fit
            return 0;
        cs_qmul(&v, &v, &ten);
        dg.lo = s[i] - '0';
        v.lo += dg.lo;
        if (v.lo < dg.lo) {
            if (v.hi == 0xFFFFFFFF)
                return 0;
            v.hi++;
        }
        any = 1;
        i++;
    }
    while (i < n && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    if (!any || i < n)
        return 0;
    if (sign) {                         // a long: up to 2^63 - 1, and down to -2^63
        if (v.hi & 0x80000000) {
            if (!(neg && v.hi == 0x80000000 && !v.lo))
                return 0;
        }
        if (neg) {
            v.lo = 0 - v.lo;
            v.hi = ~v.hi + (v.lo ? 0 : 1);
        }
    } else if (neg && (v.lo || v.hi))
        return 0;
    out->lo = v.lo;
    out->hi = v.hi;
    return 1;
}
#endif

//@ cs_toq: cs_qparse X_ARGNULL X_FORMAT X_OVERFLOW
#ifdef CS_cs_toq
cs_Q *cs_toq(cs_Q *d, char *s, char sign)       // long.Parse, ulong.Parse
{
    if (!s)
        cs_err(CS_K_ARGNULL, "ArgumentNull", "Value cannot be null. (Parameter 's')");
    if (!cs_qparse(s, d, sign))
        cs_err(CS_K_FORMAT, "Format", "The input string was not in a correct format.");
    return d;
}
#endif

//@ cs_qabs: cs_qneg
#ifdef CS_cs_qabs
cs_Q *cs_qabs(cs_Q *d, cs_Q *a)         // Math.Abs
{
    if (a->hi & 0x80000000)
        return cs_qneg(d, a);
    d->lo = a->lo;
    d->hi = a->hi;
    return d;
}
#endif

//@ cs_lfindq: cs_List
#ifdef CS_cs_lfindq
long cs_lfindq(cs_List *l, cs_Q *v)     // IndexOf in a List of eight byte values
{
    unsigned i;
    cs_Q *p = (cs_Q *)l->items;
    for (i = 0; i < l->count; i++) {
        if (p[i].lo == v->lo && p[i].hi == v->hi)
            return (long)i;
    }
    return -1;
}
#endif

// ---- the small ones ---------------------------------------------------------------

//@ cs_s8:
#ifdef CS_cs_s8
int cs_s8(int v)                        // a number as an sbyte: its low eight bits, the eighth is the sign
{
    v = v & 255;
    return v > 127 ? v - 256 : v;
}
#endif

//@ cs_tosmall: cs_toint X_OVERFLOW
#ifdef CS_cs_tosmall
long cs_tosmall(char *s, long lo, long hi)      // byte.Parse, short.Parse ...: an int that must be in range
{
    long v = cs_toint(s);
    if (v < lo || v > hi)
        cs_err(CS_K_OVERFLOW, "Overflow", "Value was either too large or too small for the type asked for.");
    return v;
}
#endif

//@ cs_utof:
#ifdef CS_cs_utof
float cs_utof(unsigned long v)          // a uint as a float (the C++ compiler knows signed ones only)
{
    if (v & 0x80000000)
        return (float)(long)((v >> 1) | (v & 1)) * 2.0;
    return (float)(long)v;
}
#endif

//@ cs_ftou:
#ifdef CS_cs_ftou
unsigned long cs_ftou(float f)
{
    if (f >= 2147483648.0)
        return (unsigned long)(long)(f - 2147483648.0) + 0x80000000;
    return (unsigned long)(long)f;
}
#endif

// ---- double ------------------------------------------------------------------------
// An IEEE 754 double in a cs_Q: lo its low 32 bits, hi the sign, 11 bits of exponent
// and the top 20 bits of the 52 that are stored. The arithmetic takes a number apart
// (cs_dopen), works on its 53 bits as a whole number of 64, and puts the result
// together again with the rounding IEEE asks for (cs_dclose): to the nearest value,
// and of two equally near ones the even one. So the results are, bit for bit, what a
// PC gives.

//@ cs_dcore: cs_qshl
#ifdef CS_cs_dcore
struct cs_D { char sign; char kind; int e; cs_Q m; };   // kind: 0 zero, 1 a number, 2 infinite, 3 not a number
                                                        // a number: m * 2^(e - 52), m with its bit 52 set

void cs_dopen(cs_D *u, cs_Q *v)         // take a double apart
{
    unsigned long hi = v->hi;
    int e = (int)((hi >> 20) & 0x7FF);
    u->sign = (hi & 0x80000000) ? 1 : 0;
    u->m.lo = v->lo;
    u->m.hi = hi & 0xFFFFF;
    u->e = 0;
    if (e == 0x7FF) {
        u->kind = (u->m.lo || u->m.hi) ? 3 : 2;
        return;
    }
    if (e == 0) {
        if (!u->m.lo && !u->m.hi) {
            u->kind = 0;
            return;
        }
        e = 1;                          // below the smallest ordinary number: no hidden bit in front
        while (!(u->m.hi & 0x100000)) {
            u->m.hi = (u->m.hi << 1) | (u->m.lo >> 31);
            u->m.lo = u->m.lo << 1;
            e--;
        }
    } else
        u->m.hi |= 0x100000;
    u->kind = 1;
    u->e = e - 1023;
}

char cs_dshr(cs_Q *m, int n)            // m >>= n. What fell out: 2 if its first bit was set, 1 if another one was
{
    unsigned long hi = m->hi;
    unsigned long lo = m->lo;
    char out = 0;
    if (n <= 0)
        return 0;
    if (n > 64) {
        out = (hi || lo) ? 1 : 0;
        hi = 0;
        lo = 0;
    } else if (n == 64) {
        out = ((hi & 0x80000000) ? 2 : 0) | (((hi & 0x7FFFFFFF) || lo) ? 1 : 0);
        hi = 0;
        lo = 0;
    } else if (n >= 32) {
        n -= 32;
        if (n == 0)
            out = ((lo & 0x80000000) ? 2 : 0) | ((lo & 0x7FFFFFFF) ? 1 : 0);
        else
            out = (((hi >> (n - 1)) & 1) ? 2 : 0) | (((hi & ((1UL << (n - 1)) - 1)) || lo) ? 1 : 0);
        lo = hi >> n;
        hi = 0;
    } else {
        out = (((lo >> (n - 1)) & 1) ? 2 : 0) | ((lo & ((1UL << (n - 1)) - 1)) ? 1 : 0);
        lo = (lo >> n) | (hi << (32 - n));
        hi = hi >> n;
    }
    m->hi = hi;
    m->lo = lo;
    return out;
}

int cs_dnorm(cs_Q *m, int e)            // the first bit of m goes to the top: the exponent that goes with it
{
    unsigned long hi = m->hi;
    unsigned long lo = m->lo;
    if (!hi) {
        hi = lo;
        lo = 0;
        e -= 32;
    }
    while (!(hi & 0xFF000000)) {
        hi = (hi << 8) | (lo >> 24);
        lo = lo << 8;
        e -= 8;
    }
    while (!(hi & 0x80000000)) {
        hi = (hi << 1) | (lo >> 31);
        lo = lo << 1;
        e--;
    }
    m->hi = hi;
    m->lo = lo;
    return e;
}

cs_Q *cs_dclose(cs_Q *d, char sign, int e, cs_Q *m, char sticky)       // the double nearest to m * 2^(e - 63);
{                                                                       // sticky: there was more below m
    unsigned long sgn = sign ? 0x80000000 : 0;
    int be;
    int sh = 11;
    char out;
    if (!m->hi && !m->lo) {
        d->lo = 0;
        d->hi = sgn;
        return d;
    }
    e = cs_dnorm(m, e);
    be = e + 1023;                      // the exponent as it is stored
    if (be <= 0) {                      // a number below the smallest ordinary one keeps fewer bits
        sh = 12 - be;
        be = 0;
    }
    out = cs_dshr(m, sh);
    if ((out & 2) && ((out & 1) || sticky || (m->lo & 1))) {
        m->lo++;
        if (!m->lo)
            m->hi++;
    }
    if (m->hi & 0x200000) {             // (rounded up to the next power of two)
        m->lo = (m->lo >> 1) | (m->hi << 31);
        m->hi = m->hi >> 1;
        be++;
    }
    if (be == 0 && (m->hi & 0x100000))
        be = 1;
    if (be >= 2047) {
        d->lo = 0;
        d->hi = sgn | 0x7FF00000;
        return d;
    }
    d->lo = m->lo;
    d->hi = sgn | ((unsigned long)be << 20) | (m->hi & 0xFFFFF);
    return d;
}

cs_Q *cs_dspecial(cs_Q *d, char which, char sign)       // 0: zero, 2: infinite, 3: not a number
{
    d->lo = 0;
    d->hi = (which == 3 ? 0xFFF80000 : which == 2 ? 0x7FF00000 : 0) | ((sign && which != 3) ? 0x80000000 : 0);
    return d;
}
#endif

//@ cs_dsum: cs_dcore cs_qshl cs_qadd cs_qsub cs_qcmpu
#ifdef CS_cs_dsum
cs_Q *cs_dsum(cs_Q *d, cs_Q *a, cs_Q *b, char flip)     // a + b, and a - b when flip
{
    cs_D x, y;
    cs_D *p = &x;
    cs_D *q = &y;
    cs_Q t;
    cs_dopen(&x, a);
    cs_dopen(&y, b);
    if (flip)
        y.sign = !y.sign;
    if (x.kind == 3 || y.kind == 3)
        return cs_dspecial(d, 3, 0);
    if (x.kind == 2) {
        if (y.kind == 2 && x.sign != y.sign)
            return cs_dspecial(d, 3, 0);
        return cs_dspecial(d, 2, x.sign);
    }
    if (y.kind == 2)
        return cs_dspecial(d, 2, y.sign);
    if (y.kind == 0) {
        if (x.kind == 0)
            return cs_dspecial(d, 0, x.sign && y.sign);
        t.lo = a->lo;
        t.hi = a->hi;
        d->lo = t.lo;
        d->hi = t.hi;
        return d;
    }
    if (x.kind == 0) {
        t.lo = b->lo;
        t.hi = flip ? b->hi ^ 0x80000000 : b->hi;
        d->lo = t.lo;
        d->hi = t.hi;
        return d;
    }
    cs_qshl(&x.m, &x.m, 10);            // room below for what falls off the smaller one, one bit above for a carry
    cs_qshl(&y.m, &y.m, 10);
    if (x.e < y.e || (x.e == y.e && cs_qcmpu(&x.m, &y.m) < 0)) {
        p = &y;
        q = &x;
    }
    if (cs_dshr(&q->m, p->e - q->e))
        q->m.lo |= 1;
    if (p->sign == q->sign)
        cs_qadd(&t, &p->m, &q->m);
    else
        cs_qsub(&t, &p->m, &q->m);
    if (!t.lo && !t.hi)
        return cs_dspecial(d, 0, 0);
    return cs_dclose(d, p->sign, p->e + 1, &t, 0);
}
#endif

//@ cs_dadd: cs_dsum
#ifdef CS_cs_dadd
cs_Q *cs_dadd(cs_Q *d, cs_Q *a, cs_Q *b) { return cs_dsum(d, a, b, 0); }
#endif

//@ cs_dsub: cs_dsum
#ifdef CS_cs_dsub
cs_Q *cs_dsub(cs_Q *d, cs_Q *a, cs_Q *b) { return cs_dsum(d, a, b, 1); }
#endif

//@ cs_dneg:
#ifdef CS_cs_dneg
cs_Q *cs_dneg(cs_Q *d, cs_Q *a)
{
    d->lo = a->lo;
    d->hi = a->hi ^ 0x80000000;
    return d;
}
#endif

//@ cs_dabs:
#ifdef CS_cs_dabs
cs_Q *cs_dabs(cs_Q *d, cs_Q *a)
{
    d->lo = a->lo;
    d->hi = a->hi & 0x7FFFFFFF;
    return d;
}
#endif

//@ cs_dmul: cs_dcore cs_qshl
#ifdef CS_cs_dmul
cs_Q *cs_dmul(cs_Q *d, cs_Q *a, cs_Q *b)
{
    cs_D x, y;
    unsigned al[4];
    unsigned bl[4];
    unsigned r[8];
    unsigned long t, carry;
    char i, j, sign;
    cs_Q m;
    cs_dopen(&x, a);
    cs_dopen(&y, b);
    sign = x.sign != y.sign;
    if (x.kind == 3 || y.kind == 3 || (x.kind == 2 && y.kind == 0) || (x.kind == 0 && y.kind == 2))
        return cs_dspecial(d, 3, 0);
    if (x.kind == 2 || y.kind == 2)
        return cs_dspecial(d, 2, sign);
    if (x.kind == 0 || y.kind == 0)
        return cs_dspecial(d, 0, sign);
    cs_qshl(&x.m, &x.m, 11);            // 64 bits times 64, in pieces of 16: the upper 64 of the 128 are kept
    cs_qshl(&y.m, &y.m, 11);
    al[0] = (unsigned)x.m.lo;
    al[1] = (unsigned)(x.m.lo >> 16);
    al[2] = (unsigned)x.m.hi;
    al[3] = (unsigned)(x.m.hi >> 16);
    bl[0] = (unsigned)y.m.lo;
    bl[1] = (unsigned)(y.m.lo >> 16);
    bl[2] = (unsigned)y.m.hi;
    bl[3] = (unsigned)(y.m.hi >> 16);
    for (i = 0; i < 8; i++)
        r[i] = 0;
    for (i = 0; i < 4; i++) {
        if (!al[i])
            continue;
        carry = 0;
        for (j = 0; j < 4; j++) {
            t = (unsigned long)al[i] * (unsigned long)bl[j] + r[i + j] + carry;
            r[i + j] = (unsigned)t;
            carry = t >> 16;
        }
        r[i + 4] = (unsigned)carry;
    }
    m.lo = (unsigned long)r[4] | ((unsigned long)r[5] << 16);
    m.hi = (unsigned long)r[6] | ((unsigned long)r[7] << 16);
    return cs_dclose(d, sign, x.e + y.e + 1, &m, r[0] || r[1] || r[2] || r[3]);
}
#endif

//@ cs_ddiv: cs_dcore
#ifdef CS_cs_ddiv
cs_Q *cs_ddiv(cs_Q *d, cs_Q *a, cs_Q *b)
{
    cs_D x, y;
    unsigned long rh, rl, bh, bl;
    cs_Q q;
    char i, sign;
    cs_dopen(&x, a);
    cs_dopen(&y, b);
    sign = x.sign != y.sign;
    if (x.kind == 3 || y.kind == 3 || (x.kind == 2 && y.kind == 2) || (x.kind == 0 && y.kind == 0))
        return cs_dspecial(d, 3, 0);
    if (x.kind == 2 || y.kind == 0)
        return cs_dspecial(d, 2, sign);
    if (x.kind == 0 || y.kind == 2)
        return cs_dspecial(d, 0, sign);
    rh = x.m.hi;
    rl = x.m.lo;
    bh = y.m.hi;
    bl = y.m.lo;
    q.lo = 0;
    q.hi = 0;
    for (i = 0; i < 56; i++) {          // 56 bits of the quotient, one at a time
        q.hi = (q.hi << 1) | (q.lo >> 31);
        q.lo = q.lo << 1;
        if (rh > bh || (rh == bh && rl >= bl)) {
            if (rl < bl)
                rh--;
            rl -= bl;
            rh -= bh;
            q.lo |= 1;
        }
        rh = (rh << 1) | (rl >> 31);
        rl = rl << 1;
    }
    return cs_dclose(d, sign, x.e - y.e + 8, &q, rh || rl);
}
#endif

//@ cs_dtest:
#ifdef CS_cs_dtest
char cs_dtest(cs_Q *a, cs_Q *b, char mask)      // how a stands to b: 1 less, 2 equal, 4 greater, 8 neither (one is
{                                               // not a number). Is that one of the answers mask allows?
    unsigned long ah = a->hi & 0x7FFFFFFF;
    unsigned long bh = b->hi & 0x7FFFFFFF;
    char an = (a->hi & 0x80000000) ? 1 : 0;
    char bn = (b->hi & 0x80000000) ? 1 : 0;
    char rel;
    if ((ah > 0x7FF00000 || (ah == 0x7FF00000 && a->lo)) || (bh > 0x7FF00000 || (bh == 0x7FF00000 && b->lo)))
        rel = 8;
    else if (!ah && !a->lo && !bh && !b->lo)
        rel = 2;                        // 0 and -0 are equal
    else if (an != bn)
        rel = an ? 1 : 4;
    else if (ah == bh && a->lo == b->lo)
        rel = 2;
    else if ((ah < bh || (ah == bh && a->lo < b->lo)) != an)
        rel = 1;
    else
        rel = 4;
    return (mask & rel) != 0;
}
#endif

//@ cs_dclass:
#ifdef CS_cs_dclass
char cs_dclass(cs_Q *a, char which)     // 1: not a number? 2: +infinite? 4: -infinite? 6: infinite? 8: finite?
{
    unsigned long ah = a->hi & 0x7FFFFFFF;
    char k;
    if (ah > 0x7FF00000 || (ah == 0x7FF00000 && a->lo))
        k = 1;
    else if (ah == 0x7FF00000)
        k = (a->hi & 0x80000000) ? 4 : 2;
    else
        k = 8;
    return (k & which) != 0;
}
#endif

//@ cs_dfi: cs_dcore
#ifdef CS_cs_dfi
cs_Q *cs_dfi(cs_Q *d, long v)           // an int as a double
{
    cs_Q m;
    m.lo = v < 0 ? (unsigned long)(0 - v) : (unsigned long)v;
    m.hi = 0;
    return cs_dclose(d, v < 0, 63, &m, 0);
}
#endif

//@ cs_dfu: cs_dcore
#ifdef CS_cs_dfu
cs_Q *cs_dfu(cs_Q *d, unsigned long v)  // a uint as a double
{
    cs_Q m;
    m.lo = v;
    m.hi = 0;
    return cs_dclose(d, 0, 63, &m, 0);
}
#endif

//@ cs_dfq: cs_dcore
#ifdef CS_cs_dfq
cs_Q *cs_dfq(cs_Q *d, cs_Q *v, char sign)       // a long (sign) or a ulong as a double
{
    cs_Q m;
    char neg = sign && (v->hi & 0x80000000);
    m.lo = v->lo;
    m.hi = v->hi;
    if (neg) {
        m.lo = 0 - m.lo;
        m.hi = ~m.hi + (m.lo ? 0 : 1);
    }
    return cs_dclose(d, neg, 63, &m, 0);
}
#endif

//@ cs_dtq: cs_dcore cs_qshl
#ifdef CS_cs_dtq
cs_Q *cs_dtq(cs_Q *d, cs_Q *v, char kind)       // a double as a whole number: what is behind the point is cut off,
{                                               // what does not fit becomes the largest or smallest there is.
    cs_D x;                                     // kind: 0 ulong, 1 long, 2 uint, 3 int
    char bits = kind == 0 ? 64 : kind == 1 ? 63 : kind == 2 ? 32 : 31;
    char sign = kind & 1;
    cs_dopen(&x, v);
    d->lo = 0;
    d->hi = 0;
    if (x.kind == 0 || x.kind == 3 || (x.kind == 1 && x.e < 0))
        return d;
    if (x.kind == 2 || x.e >= bits) {
        if (x.sign) {
            if (kind == 1)
                d->hi = 0x80000000;
            else if (kind == 3) {
                d->lo = 0x80000000;
                d->hi = 0xFFFFFFFF;
            }
        } else {
            d->lo = kind == 3 ? 0x7FFFFFFF : 0xFFFFFFFF;
            d->hi = kind == 0 ? 0xFFFFFFFF : kind == 1 ? 0x7FFFFFFF : 0;
        }
        return d;
    }
    if (x.sign && !sign)
        return d;
    if (x.e <= 52)
        cs_dshr(&x.m, 52 - x.e);
    else
        cs_qshl(&x.m, &x.m, x.e - 52);
    if (x.sign) {
        x.m.lo = 0 - x.m.lo;
        x.m.hi = ~x.m.hi + (x.m.lo ? 0 : 1);
    }
    d->lo = x.m.lo;
    d->hi = x.m.hi;
    return d;
}
#endif

//@ cs_dff: cs_dcore
#ifdef CS_cs_dff
cs_Q *cs_dff(cs_Q *d, float f)          // a float as a double: the same number
{
    unsigned long b = *(unsigned long *)&f;
    unsigned long e = (b >> 23) & 255;
    unsigned long m = b & 0x7FFFFF;
    unsigned long s = b & 0x80000000;
    cs_Q t;
    d->lo = 0;
    if (e == 255)
        d->hi = m ? 0xFFF80000 : (s | 0x7FF00000);
    else if (!e) {
        d->hi = s;
        if (m) {
            t.lo = m;
            t.hi = 0;
            return cs_dclose(d, s != 0, -86, &t, 0);
        }
    } else {
        d->hi = s | ((e + 896) << 20) | (m >> 3);
        d->lo = m << 29;
    }
    return d;
}
#endif

//@ cs_fclose: cs_dcore
#ifdef CS_cs_fclose
float cs_fclose(char sign, int e, cs_Q *m, char sticky) // the float nearest to m * 2^(e - 63)
{
    unsigned long b = sign ? 0x80000000 : 0;
    unsigned long mant;
    int be;
    char out;
    if (m->hi || m->lo) {
        e = cs_dnorm(m, e);
        be = e + 127;
        if (be > 0) {                   // (what is below the smallest ordinary float is 0 here)
            out = cs_dshr(m, 40);
            mant = m->lo;
            if ((out & 2) && ((out & 1) || sticky || (mant & 1)))
                mant++;
            if (mant & 0x1000000) {
                mant = mant >> 1;
                be++;
            }
            if (be >= 255)
                b |= 0x7F800000;
            else
                b |= ((unsigned long)be << 23) | (mant & 0x7FFFFF);
        }
    }
    return *(float *)&b;
}
#endif

//@ cs_dtf: cs_dcore cs_fclose cs_qshl
#ifdef CS_cs_dtf
float cs_dtf(cs_Q *v)                   // a double as a float: the nearest one
{
    cs_D x;
    unsigned long b;
    cs_dopen(&x, v);
    if (x.kind == 1) {
        cs_qshl(&x.m, &x.m, 11);
        return cs_fclose(x.sign, x.e, &x.m, 0);
    }
    b = (x.sign ? 0x80000000 : 0) | (x.kind == 2 ? 0x7F800000 : x.kind == 3 ? 0x7FC00000 : 0);
    return *(float *)&b;
}
#endif

// ---- numbers of any length: for the digits of a double ---------------------------------
// A number as a row of 16 bit pieces, the lowest first, and how many of them count.

//@ cs_big:
#ifdef CS_cs_big
unsigned cs_bgmul(unsigned *a, unsigned n, unsigned m)  // a *= m: how long it is now
{
    unsigned long t;
    unsigned long c = 0;
    unsigned i;
    for (i = 0; i < n; i++) {
        t = (unsigned long)a[i] * (unsigned long)m + c;
        a[i] = (unsigned)t;
        c = t >> 16;
    }
    if (c)
        a[n++] = (unsigned)c;
    return n;
}

unsigned cs_bgpow10(unsigned *a, unsigned n, int k)     // a *= 10^k
{
    while (k >= 4) {
        n = cs_bgmul(a, n, 10000);
        k -= 4;
    }
    while (k > 0) {
        n = cs_bgmul(a, n, 10);
        k--;
    }
    return n;
}

unsigned cs_bgshl(unsigned *a, unsigned n, unsigned bits)       // a <<= bits
{
    unsigned words = bits >> 4;
    unsigned k = bits & 15;
    unsigned i;
    unsigned long t;
    unsigned long c = 0;
    if (!n)
        return 0;
    if (k) {
        for (i = 0; i < n; i++) {
            t = ((unsigned long)a[i] << k) | c;
            a[i] = (unsigned)t;
            c = t >> 16;
        }
        if (c)
            a[n++] = (unsigned)c;
    }
    if (words) {
        for (i = n; i > 0; i--)
            a[i - 1 + words] = a[i - 1];
        for (i = 0; i < words; i++)
            a[i] = 0;
        n += words;
    }
    return n;
}

unsigned cs_bgshr(unsigned *a, unsigned n, unsigned bits)       // a >>= bits
{
    unsigned words = bits >> 4;
    unsigned k = bits & 15;
    unsigned i;
    if (words >= n)
        return 0;
    if (words) {
        for (i = 0; i + words < n; i++)
            a[i] = a[i + words];
        n -= words;
    }
    if (k) {
        for (i = 0; i < n; i++)
            a[i] = (a[i] >> k) | (i + 1 < n ? a[i + 1] << (16 - k) : 0);
    }
    while (n && !a[n - 1])
        n--;
    return n;
}

int cs_bgcmp(unsigned *a, unsigned na, unsigned *b, unsigned nb)        // -1, 0, 1
{
    if (na != nb)
        return na < nb ? -1 : 1;
    while (na) {
        na--;
        if (a[na] != b[na])
            return a[na] < b[na] ? -1 : 1;
    }
    return 0;
}

unsigned cs_bgadd(unsigned *a, unsigned na, unsigned *b, unsigned nb)   // a += b
{
    unsigned long t;
    unsigned long c = 0;
    unsigned i;
    for (i = 0; i < nb || c; i++) {
        t = (i < na ? (unsigned long)a[i] : 0) + (i < nb ? (unsigned long)b[i] : 0) + c;
        a[i] = (unsigned)t;
        c = t >> 16;
    }
    return i > na ? i : na;
}

unsigned cs_bgsub(unsigned *a, unsigned na, unsigned *b, unsigned nb)   // a -= b, for a >= b
{
    unsigned long t;
    unsigned borrow = 0;
    unsigned i;
    for (i = 0; i < na; i++) {
        t = (unsigned long)a[i] - (i < nb ? (unsigned long)b[i] : 0) - borrow;
        a[i] = (unsigned)t;
        borrow = (t >> 16) ? 1 : 0;
    }
    while (na && !a[na - 1])
        na--;
    return na;
}

unsigned cs_bgdiv(unsigned *a, unsigned n, unsigned by, unsigned *rest) // a /= by; what is left over
{
    unsigned long t;
    unsigned long r = 0;
    unsigned i = n;
    while (i) {
        i--;
        t = (r << 16) | a[i];
        a[i] = (unsigned)(t / by);
        r = t % by;
    }
    *rest = (unsigned)r;
    while (n && !a[n - 1])
        n--;
    return n;
}

unsigned cs_bgset(unsigned *a, cs_Q *v)         // a = v: how long it is
{
    unsigned n = 4;
    a[0] = (unsigned)v->lo;
    a[1] = (unsigned)(v->lo >> 16);
    a[2] = (unsigned)v->hi;
    a[3] = (unsigned)(v->hi >> 16);
    while (n && !a[n - 1])
        n--;
    return n;
}

unsigned cs_bgbits(unsigned *a, unsigned n)     // how many bits it has
{
    unsigned bits;
    unsigned top;
    if (!n)
        return 0;
    bits = (n - 1) << 4;
    top = a[n - 1];
    while (top) {
        bits++;
        top = top >> 1;
    }
    return bits;
}
#endif

//@ cs_shortest: cs_big cs_drop
#ifdef CS_cs_shortest
// The fewest digits that tell f * 2^e from the numbers on either side of it: what ToString() of a
// double shows (Steele and White; Burger and Dybvig). lowclose: the number below is half as far away
// as the one above (f is a power of two). -> the digits at t, how many; *scale: the number is
// 0.d1d2d3... * 10^scale.
unsigned cs_shortest(cs_Q *f, int e, char lowclose, char *t, int *scale)
{
    unsigned *r, *s, *m, *w;            // r / s: what is left of the number; m: half the way to the one below
    unsigned nr, ns, nm, nw, room;
    char even = !(f->lo & 1);
    char d, low, high;
    int k, x, c;
    long lx;
    unsigned n = 0;
    room = ((unsigned)(e < 0 ? 0 - e : e) + 112) >> 4;
    r = (unsigned *)cs_get(room * 8, CS_VALS, room * 8);
    s = r + room;
    m = s + room;
    w = m + room;
    nr = cs_bgset(r, f);
    x = e + (int)cs_bgbits(r, nr) - 1;  // the first bit of the number is 2^x
    s[0] = 1;
    ns = 1;
    m[0] = 1;
    nm = 1;
    if (e >= 0) {
        nr = cs_bgshl(r, nr, e + 1 + lowclose);
        ns = cs_bgshl(s, ns, 1 + lowclose);
        nm = cs_bgshl(m, nm, e);
    } else {
        nr = cs_bgshl(r, nr, 1 + lowclose);
        ns = cs_bgshl(s, ns, 1 - e + lowclose);
    }
    lx = x;                             // k: a power of ten that is not above the number (log 2 = 0.30103)
    if (x >= 0)
        k = (int)((lx * 78913) >> 18);
    else
        k = 0 - (int)(((0 - lx) * 78914 + 262143) >> 18);
    if (k >= 0)
        ns = cs_bgpow10(s, ns, k);
    else {
        nr = cs_bgpow10(r, nr, 0 - k);
        nm = cs_bgpow10(m, nm, 0 - k);
    }
    while (1) {                         // s up to the power of ten above the number (and its upper neighbour)
        memcpy(w, r, nr * 2);
        nw = cs_bgadd(w, nr, m, nm);
        if (lowclose)
            nw = cs_bgadd(w, nw, m, nm);
        c = cs_bgcmp(w, nw, s, ns);
        if (!(even ? c >= 0 : c > 0))
            break;
        ns = cs_bgmul(s, ns, 10);
        k++;
    }
    while (1) {
        nr = cs_bgmul(r, nr, 10);
        nm = cs_bgmul(m, nm, 10);
        d = 0;
        while (cs_bgcmp(r, nr, s, ns) >= 0) {
            nr = cs_bgsub(r, nr, s, ns);
            d++;
        }
        c = cs_bgcmp(r, nr, m, nm);     // near enough to the number itself to stop?
        low = even ? c <= 0 : c < 0;
        memcpy(w, r, nr * 2);
        nw = cs_bgadd(w, nr, m, nm);
        if (lowclose)
            nw = cs_bgadd(w, nw, m, nm);
        c = cs_bgcmp(w, nw, s, ns);
        high = even ? c >= 0 : c > 0;
        if (low || high)
            break;
        t[n++] = '0' + d;
    }
    if (low && high) {                  // both: the nearer digit
        nr = cs_bgshl(r, nr, 1);
        if (cs_bgcmp(r, nr, s, ns) >= 0)
            d++;
    } else if (high)
        d++;
    t[n++] = '0' + d;
    *scale = k;
    cs_drop((char *)r);
    return n;
}
#endif

//@ cs_fmtreal: cs_shortest
#ifdef CS_cs_fmtreal
// ToString() of a double or a float, as .NET writes it. which: 0 zero, 1 a number f * 2^e, 2 infinite,
// 3 not a number. most: 17 for a double, 9 for a float: past so many digits in front of the point
// (and below 0.0001) it is written with E. -> the characters at t (32 are enough), how many
unsigned cs_fmtreal(char which, char sign, cs_Q *f, int e, char lowclose, char most, char *t)
{
    char dg[20];
    unsigned n = 0;
    unsigned nd, i;
    int scale, x;
    if (which == 3) {
        memcpy(t, "NaN", 3);
        return 3;
    }
    if (sign)
        t[n++] = '-';
    if (which == 2) {
        memcpy(t + n, "Infinity", 8);
        return n + 8;
    }
    if (which == 0) {
        t[n++] = '0';
        return n;
    }
    nd = cs_shortest(f, e, lowclose, dg, &scale);
    if ((int)nd > most)
        most = nd;
    if (scale > most || scale < -3) {   // d.dddE+XX
        t[n++] = dg[0];
        if (nd > 1) {
            t[n++] = '.';
            memcpy(t + n, dg + 1, nd - 1);
            n += nd - 1;
        }
        t[n++] = 'E';
        x = scale - 1;
        t[n++] = x < 0 ? '-' : '+';
        if (x < 0)
            x = 0 - x;
        if (x >= 100) {
            t[n++] = '0' + x / 100;
            x = x % 100;
        }
        t[n++] = '0' + x / 10;
        t[n++] = '0' + x % 10;
        return n;
    }
    if (scale <= 0) {                   // 0.000ddd
        t[n++] = '0';
        t[n++] = '.';
        for (x = scale; x < 0; x++)
            t[n++] = '0';
        memcpy(t + n, dg, nd);
        return n + nd;
    }
    for (i = 0; i < nd; i++) {          // ddd.ddd, ddd000
        if ((int)i == scale)
            t[n++] = '.';
        t[n++] = dg[i];
    }
    for (x = nd; x < scale; x++)
        t[n++] = '0';
    return n;
}
#endif

//@ cs_fmtd: cs_fmtreal cs_dcore
#ifdef CS_cs_fmtd
unsigned cs_fmtd(cs_Q *v, char *t)      // a double as text
{
    cs_D x;
    cs_dopen(&x, v);
    if (x.kind == 1 && !(v->hi & 0x7FF00000)) { // below the smallest ordinary number: its bits as they are stored
        x.m.lo = v->lo;
        x.m.hi = v->hi & 0xFFFFF;
        return cs_fmtreal(1, x.sign, &x.m, -1074, 0, 17, t);
    }
    return cs_fmtreal(x.kind, x.sign, &x.m, x.e - 52,
                      !(x.m.hi & 0xFFFFF) && !x.m.lo && (v->hi & 0x7FE00000) != 0, 17, t);
}
#endif

//@ cs_fmtf: cs_fmtreal
#ifdef CS_cs_fmtf
unsigned cs_fmtf(float f, char *t)      // a float as text
{
    unsigned long b = *(unsigned long *)&f;
    int e = (int)((b >> 23) & 255);
    cs_Q m;
    char which = 1;
    m.lo = b & 0x7FFFFF;
    m.hi = 0;
    if (e == 255)
        which = m.lo ? 3 : 2;
    else if (e == 0) {
        if (!m.lo)
            which = 0;
        e = 1;
    } else
        m.lo |= 0x800000;
    return cs_fmtreal(which, (b & 0x80000000) != 0, &m, e - 150, m.lo == 0x800000 && e > 1, 9, t);
}
#endif

//@ cs_br: cs_broom cs_fmtd
#ifdef CS_cs_br
void cs_br(cs_Q *v)                     // a double joins the string being put together
{
    cs_broom(32);
    cs_bn += cs_fmtd(v, cs_bb + cs_bn);
}
#endif

//@ cs_bf: cs_broom cs_fmtf
#ifdef CS_cs_bf
void cs_bf(float f)
{
    cs_broom(32);
    cs_bn += cs_fmtf(f, cs_bb + cs_bn);
}
#endif

//@ cs_dtos: cs_fmtd
#ifdef CS_cs_dtos
char *cs_dtos(cs_Q *v)                  // ToString() of a double
{
    char t[32];
    unsigned n = cs_fmtd(v, t);
    char *s = cs_newstr(n);
    memcpy(s, t, n);
    return s;
}
#endif

//@ cs_ftos: cs_fmtf
#ifdef CS_cs_ftos
char *cs_ftos(float f)
{
    char t[32];
    unsigned n = cs_fmtf(f, t);
    char *s = cs_newstr(n);
    memcpy(s, t, n);
    return s;
}
#endif

//@ cs_bfix: cs_broom cs_big cs_dcore cs_fmtq cs_fmtqu cs_drop
#ifdef CS_cs_bfix
// {v:F2} and {v:N2}: so many digits behind the point, the last one rounded on what the double really
// holds (exactly a half: to the even digit); N puts commas between the thousands.
// how: 0 a double, 1 a long, 2 a ulong; +4 for N
void cs_bfix(cs_Q *v, int places, char how)
{
    cs_D x;
    unsigned *a = 0;
    unsigned na, room, rest, nd, i, whole, k;
    char *dg;
    char sign = 0;
    char kind = how & 3;
    if (places < 0)
        places = 0;
    if (kind) {                         // a whole number: its digits, and zeroes behind the point
        dg = cs_get(24 + places, CS_VALS, 24 + places);
        nd = kind == 1 ? cs_fmtq(v, dg) : cs_fmtqu(v, dg);
        if (dg[0] == '-') {
            sign = 1;
            memmove(dg, dg + 1, --nd);
        }
        memset(dg + nd, '0', places);
        nd += places;
    } else {
        cs_dopen(&x, v);
        if (x.kind >= 2) {
            cs_broom(10);
            if (x.kind == 3) {
                memcpy(cs_bb + cs_bn, "NaN", 3);
                cs_bn += 3;
            } else {
                if (x.sign)
                    cs_bb[cs_bn++] = '-';
                memcpy(cs_bb + cs_bn, "Infinity", 8);
                cs_bn += 8;
            }
            return;
        }
        sign = x.sign;
        k = x.e > 52 ? x.e - 52 : 0;
        room = (64 + k + 4 * (unsigned)places + 32) >> 4;
        a = (unsigned *)cs_get(room * 2, CS_VALS, room * 2);
        na = x.kind ? cs_bgset(a, &x.m) : 0;
        na = cs_bgpow10(a, na, places); // the number times 10^places, as a whole number, rounded
        if (x.e > 52)
            na = cs_bgshl(a, na, x.e - 52);
        else if (x.e < 52 && na) {
            k = 51 - x.e;               // the bits behind the point go; the first of them decides, the rest and
            rest = 0;                   // the last digit break a tie
            for (i = 0; i < (k >> 4) && i < na; i++) {
                if (a[i])
                    rest = 1;
            }
            if ((k & 15) && (k >> 4) < na && (a[k >> 4] & ((1 << (k & 15)) - 1)))
                rest = 1;
            na = cs_bgshr(a, na, k);
            whole = na ? (a[0] & 1) : 0;
            na = cs_bgshr(a, na, 1);
            if (whole && (rest || (na && (a[0] & 1)))) {
                rest = 1;
                na = cs_bgadd(a, na, &rest, 1);
            }
        }
        dg = cs_get(room * 5 + places + 8, CS_VALS, room * 5 + places + 8);
        nd = 0;
        while (na) {                    // its digits, the last first
            na = cs_bgdiv(a, na, 10, &rest);
            dg[nd++] = '0' + rest;
        }
        while ((int)nd <= places)
            dg[nd++] = '0';
        for (i = 0; i < nd / 2; i++) {
            rest = dg[i];
            dg[i] = dg[nd - 1 - i];
            dg[nd - 1 - i] = rest;
        }
    }
    whole = nd - places;
    cs_broom(nd + whole / 3 + 3);
    if (sign)
        cs_bb[cs_bn++] = '-';
    for (i = 0; i < whole; i++) {
        if ((how & 4) && i && (whole - i) % 3 == 0)
            cs_bb[cs_bn++] = ',';
        cs_bb[cs_bn++] = dg[i];
    }
    if (places) {
        cs_bb[cs_bn++] = '.';
        memcpy(cs_bb + cs_bn, dg + whole, places);
        cs_bn += places;
    }
    cs_drop(dg);
    cs_drop((char *)a);
}
#endif

//@ cs_realparse: cs_big cs_drop
#ifdef CS_cs_realparse
// A number written out, "-12.5e3": its sign in *neg and the 64 bits m and exponent *ex of
// m * 2^(*ex - 63), *sticky when there was more below m; to be rounded by cs_dclose or cs_fclose.
// -> 0: not a number as .NET reads one, 1: a number, 2: zero, 3: infinite, 4: NaN
char cs_realparse(char *s, cs_Q *m, int *ex, char *neg, char *sticky)
{
    unsigned n, i = 0, na = 1, nt, nr, room, digits = 0, shift, bits, j;
    unsigned small[12];
    unsigned *a, *t, *r;
    unsigned dg;
    int e10 = 0, x = 0, sh, bit;
    char any = 0, dot = 0, eneg = 0, c;
    *neg = 0;
    *sticky = 0;
    if (!s)
        return 0;
    n = ((unsigned *)s)[-1];
    while (i < n && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    if (i < n && (s[i] == '-' || s[i] == '+')) {
        *neg = s[i] == '-';
        i++;
    }
    if (n - i == 3 && memcmp(s + i, "NaN", 3) == 0)
        return 4;
    if (n - i == 8 && memcmp(s + i, "Infinity", 8) == 0)
        return 3;
    for (j = 0; j < 12; j++)
        small[j] = 0;
    while (i < n) {                     // the digits: up to 40 are kept, the rest only say "there was more"
        c = s[i];
        if (c >= '0' && c <= '9') {
            any = 1;
            if (digits < 40) {
                na = cs_bgmul(small, na, 10);
                dg = c - '0';
                na = cs_bgadd(small, na, &dg, 1);
                if (digits || c != '0')
                    digits++;
                if (dot)
                    e10--;
            } else {
                if (c != '0')
                    *sticky = 1;
                if (!dot)
                    e10++;
            }
        } else if (c == '.' && !dot)
            dot = 1;
        else if (!(c == ',' && !dot))
            break;
        i++;
    }
    if (any && i < n && (s[i] == 'e' || s[i] == 'E')) {
        i++;
        if (i < n && (s[i] == '-' || s[i] == '+')) {
            eneg = s[i] == '-';
            i++;
        }
        if (i >= n || s[i] < '0' || s[i] > '9')
            return 0;
        while (i < n && s[i] >= '0' && s[i] <= '9') {
            if (x < 2000)
                x = x * 10 + (s[i] - '0');
            i++;
        }
        e10 += eneg ? 0 - x : x;
    }
    while (i < n && (s[i] == ' ' || (s[i] >= 9 && s[i] <= 13)))
        i++;
    if (!any || i < n)
        return 0;
    while (na && !small[na - 1])
        na--;
    if (!na || e10 < -400)
        return 2;
    if (e10 > 400)
        return 3;
    x = e10 < 0 ? 0 - e10 : e10;
    room = 12 + ((unsigned)x * 7) / 32 + 8;
    a = (unsigned *)cs_get(room * 4, CS_VALS, room * 4);
    t = a + room;
    memcpy(a, small, na * 2);
    if (e10 >= 0) {                     // digits * 10^e10: a whole number; its upper 64 bits are m
        na = cs_bgpow10(a, na, e10);
        bits = cs_bgbits(a, na);
        shift = bits > 64 ? bits - 64 : 0;
        for (j = 0; j < (shift >> 4); j++) {
            if (a[j])
                *sticky = 1;
        }
        if ((shift & 15) && (a[shift >> 4] & ((1 << (shift & 15)) - 1)))
            *sticky = 1;
        na = cs_bgshr(a, na, shift);
        *ex = 63 + (int)shift;
    } else {                            // digits / 10^-e10: 64 bits of the quotient, a bit at a time
        t[0] = 1;
        nt = cs_bgpow10(t, 1, x);
        sh = 63 + (int)cs_bgbits(t, nt) - (int)cs_bgbits(a, na);
        if (sh >= 0)
            na = cs_bgshl(a, na, sh);
        else
            nt = cs_bgshl(t, nt, 0 - sh);
        r = a + 4;                      // what is above the lowest 64 bits is less than the divisor
        nr = na > 4 ? na - 4 : 0;
        m->lo = 0;
        m->hi = 0;
        for (bit = 63; bit >= 0; bit--) {
            nr = cs_bgshl(r, nr, 1);
            if ((a[bit >> 4] >> (bit & 15)) & 1) {
                if (!nr) {
                    r[0] = 1;
                    nr = 1;
                } else
                    r[0] |= 1;
            }
            m->hi = (m->hi << 1) | (m->lo >> 31);
            m->lo = m->lo << 1;
            if (cs_bgcmp(r, nr, t, nt) >= 0) {
                nr = cs_bgsub(r, nr, t, nt);
                m->lo |= 1;
            }
        }
        if (nr)
            *sticky = 1;
        *ex = 63 - sh;
        cs_drop((char *)a);
        return 1;
    }
    m->lo = (unsigned long)a[0] | ((unsigned long)a[1] << 16);
    m->hi = (unsigned long)a[2] | ((unsigned long)a[3] << 16);
    cs_drop((char *)a);
    return 1;
}
#endif

//@ cs_dparse: cs_realparse cs_dcore
#ifdef CS_cs_dparse
char cs_dparse(char *s, cs_Q *out)      // double.TryParse
{
    cs_Q m;
    int ex;
    char neg, sticky;
    char k = cs_realparse(s, &m, &ex, &neg, &sticky);
    if (k == 1)
        cs_dclose(out, neg, ex, &m, sticky);
    else
        cs_dspecial(out, k == 3 ? 2 : k == 4 ? 3 : 0, neg);
    return k != 0;
}
#endif

//@ cs_tod: cs_dparse X_ARGNULL X_FORMAT
#ifdef CS_cs_tod
cs_Q *cs_tod(cs_Q *d, char *s)          // double.Parse
{
    if (!s)
        cs_err(CS_K_ARGNULL, "ArgumentNull", "Value cannot be null. (Parameter 's')");
    if (!cs_dparse(s, d))
        cs_err(CS_K_FORMAT, "Format", "The input string was not in a correct format.");
    return d;
}
#endif

//@ cs_fparse: cs_realparse cs_fclose
#ifdef CS_cs_fparse
char cs_fparse(char *s, float *out)     // float.TryParse
{
    cs_Q m;
    int ex;
    char neg, sticky;
    unsigned long b;
    char k = cs_realparse(s, &m, &ex, &neg, &sticky);
    if (k == 1)
        *out = cs_fclose(neg, ex, &m, sticky);
    else {
        b = (neg && k != 4 ? 0x80000000 : 0) | (k == 3 ? 0x7F800000 : k == 4 ? 0x7FC00000 : 0);
        *out = *(float *)&b;
    }
    return k != 0;
}
#endif

//@ cs_tof: cs_fparse X_ARGNULL X_FORMAT
#ifdef CS_cs_tof
float cs_tof(char *s)                   // float.Parse
{
    float f;
    if (!s)
        cs_err(CS_K_ARGNULL, "ArgumentNull", "Value cannot be null. (Parameter 's')");
    if (!cs_fparse(s, &f))
        cs_err(CS_K_FORMAT, "Format", "The input string was not in a correct format.");
    return f;
}
#endif

//@ cs_dmod: cs_dcore
#ifdef CS_cs_dmod
cs_Q *cs_dmod(cs_Q *d, cs_Q *a, cs_Q *b)        // a % b: what is left of a when b is taken away as often as it goes
{
    cs_D x, y;
    unsigned long rh, rl, bh, bl;
    int n;
    cs_Q r;
    cs_dopen(&x, a);
    cs_dopen(&y, b);
    if (x.kind >= 2 || y.kind == 3 || y.kind == 0)
        return cs_dspecial(d, 3, 0);
    r.lo = a->lo;
    r.hi = a->hi;
    if (x.kind == 0 || y.kind == 2 || x.e < y.e) {
        d->lo = r.lo;
        d->hi = r.hi;
        return d;
    }
    rh = x.m.hi;
    rl = x.m.lo;
    bh = y.m.hi;
    bl = y.m.lo;
    for (n = x.e - y.e; n >= 0; n--) {
        if (rh > bh || (rh == bh && rl >= bl)) {
            if (rl < bl)
                rh--;
            rl -= bl;
            rh -= bh;
        }
        if (n) {
            rh = (rh << 1) | (rl >> 31);
            rl = rl << 1;
        }
    }
    r.lo = rl;
    r.hi = rh;
    if (!rl && !rh)
        return cs_dspecial(d, 0, x.sign);
    return cs_dclose(d, x.sign, y.e + 11, &r, 0);
}
#endif

//@ cs_fmodf: cs_dmod cs_dff cs_dtf
#ifdef CS_cs_fmodf
float cs_fmodf(float a, float b)
{
    cs_Q x, y;
    cs_dff(&x, a);
    cs_dff(&y, b);
    return cs_dtf(cs_dmod(&x, &x, &y));
}
#endif

//@ cs_dsqrt: cs_dcore
#ifdef CS_cs_dsqrt
cs_Q *cs_dsqrt(cs_Q *d, cs_Q *v)        // the square root, a bit at a time: the nearest double there is
{
    cs_D x;
    unsigned long nh, nl, rh = 0, rl = 0, qh = 0, ql = 0, th, tl;
    cs_Q q;
    int e;
    char i;
    cs_dopen(&x, v);
    if (x.kind == 3 || (x.sign && x.kind != 0))
        return cs_dspecial(d, 3, 0);
    if (x.kind != 1) {
        q.lo = v->lo;
        q.hi = v->hi;
        d->lo = q.lo;
        d->hi = q.hi;
        return d;
    }
    e = x.e;
    nh = x.m.hi;                        // the number as 54 bits with an even exponent, at the top of 64
    nl = x.m.lo;
    if (e & 1) {
        nh = (nh << 1) | (nl >> 31);
        nl = nl << 1;
        e--;
    }
    nh = (nh << 10) | (nl >> 22);
    nl = nl << 10;
    for (i = 0; i < 56; i++) {          // two bits of the number give one bit of the root
        rh = (rh << 2) | (rl >> 30);
        rl = (rl << 2) | (nh >> 30);
        nh = (nh << 2) | (nl >> 30);
        nl = nl << 2;
        th = (qh << 2) | (ql >> 30);
        tl = (ql << 2) | 1;
        qh = (qh << 1) | (ql >> 31);
        ql = ql << 1;
        if (rh > th || (rh == th && rl >= tl)) {
            if (rl < tl)
                rh--;
            rl -= tl;
            rh -= th;
            ql |= 1;
        }
    }
    q.lo = ql;
    q.hi = qh;
    return cs_dclose(d, 0, 8 + e / 2, &q, rh || rl);
}
#endif

//@ cs_dint: cs_dcore
#ifdef CS_cs_dint
cs_Q *cs_dint(cs_Q *d, cs_Q *v, char mode)      // v without what is behind the point. mode: 0 towards zero,
{                                               // 1 down, 2 up, 3 to the nearest (a half: to the even one)
    cs_D x;
    char out, up = 0;
    cs_Q t;
    t.lo = v->lo;
    t.hi = v->hi;
    d->lo = t.lo;
    d->hi = t.hi;
    cs_dopen(&x, v);
    if (x.kind != 1 || x.e >= 52)
        return d;
    out = cs_dshr(&x.m, 52 - x.e);
    if (out) {
        if (mode == 1)
            up = x.sign;
        else if (mode == 2)
            up = !x.sign;
        else if (mode == 3)
            up = (out & 2) && ((out & 1) || (x.m.lo & 1));
    }
    if (up) {
        x.m.lo++;
        if (!x.m.lo)
            x.m.hi++;
    }
    if (!x.m.lo && !x.m.hi)
        return cs_dspecial(d, 0, x.sign);
    return cs_dclose(d, x.sign, 63, &x.m, 0);
}
#endif

//@ cs_dfloor: cs_dint
#ifdef CS_cs_dfloor
cs_Q *cs_dfloor(cs_Q *d, cs_Q *v) { return cs_dint(d, v, 1); }
#endif

//@ cs_dceil: cs_dint
#ifdef CS_cs_dceil
cs_Q *cs_dceil(cs_Q *d, cs_Q *v) { return cs_dint(d, v, 2); }
#endif

//@ cs_dtrunc: cs_dint
#ifdef CS_cs_dtrunc
cs_Q *cs_dtrunc(cs_Q *d, cs_Q *v) { return cs_dint(d, v, 0); }
#endif

//@ cs_dround: cs_dint cs_dmul cs_ddiv cs_dfq cs_qmul
#ifdef CS_cs_dround
cs_Q *cs_dround(cs_Q *d, cs_Q *v, int digits)   // Math.Round(v, digits), as .NET does it: times 10^digits,
{                                               // to the nearest whole number, divided again
    cs_Q p, ten, t;
    if (digits <= 0 || digits > 15 || (v->hi & 0x7FFFFFFF) >= 0x43500000)      // (from 2^54 on: nothing to round)
        return cs_dint(d, v, 3);
    p.lo = 1;
    p.hi = 0;
    ten.lo = 10;
    ten.hi = 0;
    while (digits--)
        cs_qmul(&p, &p, &ten);
    cs_dfq(&p, &p, 0);
    cs_dmul(&t, v, &p);
    cs_dint(&t, &t, 3);
    return cs_ddiv(d, &t, &p);
}
#endif

// ---- Math: what is worked out with series --------------------------------------------
// These are right to about 15 digits; the last digit .NET shows of them can differ.

//@ cs_dmath: cs_dmul cs_dadd cs_dcore cs_qshl
#ifdef CS_cs_dmath
const unsigned long cs_c_exp[] = { 0x00000000, 0x3FF00000, 0x00000000, 0x3FF00000, 0x00000000, 0x3FE00000, 0x55555555, 0x3FC55555, 0x55555555, 0x3FA55555, 0x11111111, 0x3F811111, 0x16C16C17, 0x3F56C16C, 0x1A01A01A, 0x3F2A01A0, 0x1A01A01A, 0x3EFA01A0, 0xA556C734, 0x3EC71DE3, 0xB7789F5C, 0x3E927E4F, 0x67F544E4, 0x3E5AE645, 0xEFF8D898, 0x3E21EED8, 0x13A86D09, 0x3DE61246 };
const unsigned long cs_c_log[] = { 0x00000000, 0x3FF00000, 0x55555555, 0x3FD55555, 0x9999999A, 0x3FC99999, 0x92492492, 0x3FC24924, 0x1C71C71C, 0x3FBC71C7, 0x745D1746, 0x3FB745D1, 0x13B13B14, 0x3FB3B13B, 0x11111111, 0x3FB11111, 0x1E1E1E1E, 0x3FAE1E1E, 0xBCA1AF28, 0x3FAAF286, 0x18618618, 0x3FA86186 };
const unsigned long cs_c_sin[] = { 0x00000000, 0x3FF00000, 0x55555555, 0xBFC55555, 0x11111111, 0x3F811111, 0x1A01A01A, 0xBF2A01A0, 0xA556C734, 0x3EC71DE3, 0x67F544E4, 0xBE5AE645, 0x13A86D09, 0x3DE61246, 0xE733B81F, 0xBD6AE7F3, 0x7030AD4A, 0x3CE952C7, 0x46814157, 0xBC62F49B };
const unsigned long cs_c_cos[] = { 0x00000000, 0x3FF00000, 0x00000000, 0xBFE00000, 0x55555555, 0x3FA55555, 0x16C16C17, 0xBF56C16C, 0x1A01A01A, 0x3EFA01A0, 0xB7789F5C, 0xBE927E4F, 0xEFF8D898, 0x3E21EED8, 0xA8C07C9D, 0xBDA93974, 0xE733B81F, 0x3D2AE7F3, 0x63B97D97, 0xBCA68278 };
const unsigned long cs_c_atan[] = { 0x00000000, 0x3FF00000, 0x55555555, 0xBFD55555, 0x9999999A, 0x3FC99999, 0x92492492, 0xBFC24924, 0x1C71C71C, 0x3FBC71C7, 0x745D1746, 0xBFB745D1, 0x13B13B14, 0x3FB3B13B, 0x11111111, 0xBFB11111, 0x1E1E1E1E, 0x3FAE1E1E, 0xBCA1AF28, 0xBFAAF286, 0x18618618, 0x3FA86186, 0x590B2164, 0xBFA642C8, 0x47AE147B, 0x3FA47AE1, 0xBDA12F68, 0xBFA2F684, 0x611A7B96, 0x3FA1A7B9 };
const unsigned long cs_c_d[] = { 0x00000000, 0x3FF00000, 0xFEE00000, 0x3FE62E42, 0x35793C76, 0x3DEA39EF, 0x652B82FE, 0x3FF71547, 0x54400000, 0x3FF921FB, 0x1A626331, 0x3DD0B461, 0x6DC9C883, 0x3FE45F30, 0x667F3BCD, 0x3FF6A09E, 0xE8584CAA, 0x3FFBB67A, 0x5E9ECD56, 0x3FD12614, 0x54442D18, 0x400921FB, 0x54442D18, 0x3FF921FB, 0x382D7365, 0x3FE0C152, 0xBBB55516, 0x40026BB1, 0xFEFA39EF, 0x3FE62E42, 0xFEFA39EF, 0x40862E42, 0x9999999A, 0xC0874999, 0x55555555, 0x3FD55555, 0x00000000, 0x40080000 };
enum { CS_D_ONE, CS_D_LN2HI, CS_D_LN2LO, CS_D_INVLN2, CS_D_PIO2A, CS_D_PIO2B, CS_D_TWOOPI, CS_D_SQRT2, CS_D_SQRT3, CS_D_TAN15, CS_D_PI, CS_D_PIO2, CS_D_PIO6, CS_D_LN10, CS_D_LN2, CS_D_EXPMAX, CS_D_EXPMIN, CS_D_THIRD, CS_D_THREE };

cs_Q *cs_dk(char which)                 // one of the constants above
{
    return (cs_Q *)(cs_c_d + 2 * which);
}

cs_Q *cs_dpoly(cs_Q *d, cs_Q *x, unsigned long *c, char n)      // c[0] + c[1] x + ... + c[n-1] x^(n-1)
{
    cs_Q r;
    char i;
    r.lo = c[2 * (n - 1)];
    r.hi = c[2 * (n - 1) + 1];
    for (i = n - 1; i > 0; i--) {
        cs_dmul(&r, &r, x);
        cs_dadd(&r, &r, (cs_Q *)(c + 2 * (i - 1)));
    }
    d->lo = r.lo;
    d->hi = r.hi;
    return d;
}

cs_Q *cs_dscale(cs_Q *d, cs_Q *v, int k)        // v * 2^k
{
    cs_D x;
    cs_dopen(&x, v);
    if (x.kind != 1) {
        x.m.lo = v->lo;
        x.m.hi = v->hi;
        d->lo = x.m.lo;
        d->hi = x.m.hi;
        return d;
    }
    cs_qshl(&x.m, &x.m, 11);
    return cs_dclose(d, x.sign, x.e + k, &x.m, 0);
}
#endif

//@ cs_dexp: cs_dmath cs_dsub cs_dint cs_dtq cs_dtest
#ifdef CS_cs_dexp
cs_Q *cs_dexp(cs_Q *d, cs_Q *v)         // e^v = 2^k * e^r, with r small
{
    cs_Q x, k, r, t;
    int kk;
    x.lo = v->lo;
    x.hi = v->hi;
    if (cs_dtest(&x, &x, 8))
        return cs_dspecial(d, 3, 0);
    if (cs_dtest(&x, cs_dk(CS_D_EXPMAX), 4))
        return cs_dspecial(d, 2, 0);
    if (cs_dtest(&x, cs_dk(CS_D_EXPMIN), 1))
        return cs_dspecial(d, 0, 0);
    cs_dmul(&k, &x, cs_dk(CS_D_INVLN2));
    cs_dint(&k, &k, 3);
    kk = (int)cs_dtq(&t, &k, 3)->lo;
    cs_dmul(&t, &k, cs_dk(CS_D_LN2HI));
    cs_dsub(&r, &x, &t);
    cs_dmul(&t, &k, cs_dk(CS_D_LN2LO));
    cs_dsub(&r, &r, &t);
    cs_dpoly(&r, &r, (unsigned long *)cs_c_exp, 14);
    return cs_dscale(d, &r, kk);
}
#endif

//@ cs_dlog: cs_dmath cs_dsub cs_ddiv cs_dfi
#ifdef CS_cs_dlog
cs_Q *cs_dlog(cs_Q *d, cs_Q *v)         // ln(m * 2^e) = e ln 2 + ln m, m near 1
{
    cs_D x;
    cs_Q m, s, s2, p, t;
    int e;
    cs_dopen(&x, v);
    if (x.kind == 3 || (x.sign && x.kind != 0))
        return cs_dspecial(d, 3, 0);
    if (x.kind == 0)
        return cs_dspecial(d, 2, 1);
    if (x.kind == 2)
        return cs_dspecial(d, 2, 0);
    e = x.e;
    m.hi = 0x3FF00000 | (x.m.hi & 0xFFFFF);
    m.lo = x.m.lo;
    if (m.hi > 0x3FF6A09E || (m.hi == 0x3FF6A09E && m.lo > 0x667F3BCD)) {       // above the root of 2: halved
        m.hi -= 0x100000;
        e++;
    }
    cs_dsub(&s, &m, cs_dk(CS_D_ONE));
    cs_dadd(&t, &m, cs_dk(CS_D_ONE));
    cs_ddiv(&s, &s, &t);
    cs_dmul(&s2, &s, &s);
    cs_dpoly(&p, &s2, (unsigned long *)cs_c_log, 11);
    cs_dmul(&p, &p, &s);
    cs_dadd(&p, &p, &p);
    cs_dfi(&t, (long)e);
    cs_dmul(&s, &t, cs_dk(CS_D_LN2LO));
    cs_dadd(&p, &p, &s);
    cs_dmul(&s, &t, cs_dk(CS_D_LN2HI));
    return cs_dadd(d, &s, &p);
}
#endif

//@ cs_dlog10: cs_dlog cs_ddiv
#ifdef CS_cs_dlog10
cs_Q *cs_dlog10(cs_Q *d, cs_Q *v)
{
    cs_Q t;
    cs_dlog(&t, v);
    return cs_ddiv(d, &t, cs_dk(CS_D_LN10));
}
#endif

//@ cs_dlog2: cs_dlog cs_ddiv
#ifdef CS_cs_dlog2
cs_Q *cs_dlog2(cs_Q *d, cs_Q *v)
{
    cs_Q t;
    cs_dlog(&t, v);
    return cs_ddiv(d, &t, cs_dk(CS_D_LN2));
}
#endif

//@ cs_dtrig: cs_dmath cs_dsub cs_dint cs_dtq cs_dclass
#ifdef CS_cs_dtrig
cs_Q *cs_dtrig(cs_Q *d, cs_Q *v, char which)    // 0: sin v, 1: cos v
{
    cs_Q x, k, r, r2, t;
    char q;
    x.lo = v->lo;
    x.hi = v->hi;
    if (!cs_dclass(&x, 8))
        return cs_dspecial(d, 3, 0);
    cs_dmul(&k, &x, cs_dk(CS_D_TWOOPI));        // v = k quarter turns + r
    cs_dint(&k, &k, 3);
    q = ((char)cs_dtq(&t, &k, 1)->lo + which) & 3;
    cs_dmul(&t, &k, cs_dk(CS_D_PIO2A));
    cs_dsub(&r, &x, &t);
    cs_dmul(&t, &k, cs_dk(CS_D_PIO2B));
    cs_dsub(&r, &r, &t);
    cs_dmul(&r2, &r, &r);
    if (q & 1)
        cs_dpoly(&t, &r2, (unsigned long *)cs_c_cos, 10);
    else {
        cs_dpoly(&t, &r2, (unsigned long *)cs_c_sin, 10);
        cs_dmul(&t, &t, &r);
    }
    if (q & 2)
        t.hi ^= 0x80000000;
    d->lo = t.lo;
    d->hi = t.hi;
    return d;
}
#endif

//@ cs_dsin: cs_dtrig
#ifdef CS_cs_dsin
cs_Q *cs_dsin(cs_Q *d, cs_Q *v) { return cs_dtrig(d, v, 0); }
#endif

//@ cs_dcos: cs_dtrig
#ifdef CS_cs_dcos
cs_Q *cs_dcos(cs_Q *d, cs_Q *v) { return cs_dtrig(d, v, 1); }
#endif

//@ cs_dtan: cs_dtrig cs_ddiv
#ifdef CS_cs_dtan
cs_Q *cs_dtan(cs_Q *d, cs_Q *v)
{
    cs_Q s, c;
    cs_dtrig(&s, v, 0);
    cs_dtrig(&c, v, 1);
    return cs_ddiv(d, &s, &c);
}
#endif

//@ cs_datan: cs_dmath cs_dsub cs_ddiv cs_dtest
#ifdef CS_cs_datan
cs_Q *cs_datan(cs_Q *d, cs_Q *v)
{
    cs_Q x, x2, p, t;
    char neg = (v->hi & 0x80000000) != 0;
    char inv, shift;
    x.lo = v->lo;
    x.hi = v->hi & 0x7FFFFFFF;
    if (cs_dtest(&x, &x, 8))
        return cs_dspecial(d, 3, 0);
    inv = cs_dtest(&x, cs_dk(CS_D_ONE), 4);     // above 1: a quarter turn less the arc of 1/x
    if (inv)
        cs_ddiv(&x, cs_dk(CS_D_ONE), &x);
    shift = cs_dtest(&x, cs_dk(CS_D_TAN15), 4); // above tan 15 degrees: 30 degrees and a small arc
    if (shift) {
        cs_dmul(&t, &x, cs_dk(CS_D_SQRT3));
        cs_dsub(&t, &t, cs_dk(CS_D_ONE));
        cs_dadd(&x, &x, cs_dk(CS_D_SQRT3));
        cs_ddiv(&x, &t, &x);
    }
    cs_dmul(&x2, &x, &x);
    cs_dpoly(&p, &x2, (unsigned long *)cs_c_atan, 15);
    cs_dmul(&p, &p, &x);
    if (shift)
        cs_dadd(&p, &p, cs_dk(CS_D_PIO6));
    if (inv)
        cs_dsub(&p, cs_dk(CS_D_PIO2), &p);
    if (neg)
        p.hi ^= 0x80000000;
    d->lo = p.lo;
    d->hi = p.hi;
    return d;
}
#endif

//@ cs_datan2: cs_datan cs_ddiv cs_dadd cs_dsub
#ifdef CS_cs_datan2
cs_Q *cs_datan2(cs_Q *d, cs_Q *y, cs_Q *x)      // the angle of the point (x, y)
{
    cs_Q t;
    char yneg = (y->hi & 0x80000000) != 0;
    char xzero = !(x->hi & 0x7FFFFFFF) && !x->lo;
    char yzero = !(y->hi & 0x7FFFFFFF) && !y->lo;
    if (xzero) {
        if (yzero)
            return cs_dspecial(d, 0, 0);
        t.lo = cs_dk(CS_D_PIO2)->lo;
        t.hi = cs_dk(CS_D_PIO2)->hi | (yneg ? 0x80000000 : 0);
        d->lo = t.lo;
        d->hi = t.hi;
        return d;
    }
    cs_ddiv(&t, y, x);
    cs_datan(&t, &t);
    if (x->hi & 0x80000000) {
        if (yneg)
            return cs_dsub(d, &t, cs_dk(CS_D_PI));
        return cs_dadd(d, &t, cs_dk(CS_D_PI));
    }
    d->lo = t.lo;
    d->hi = t.hi;
    return d;
}
#endif

//@ cs_dasin: cs_datan2 cs_dsqrt cs_dmul cs_dsub
#ifdef CS_cs_dasin
cs_Q *cs_dasin(cs_Q *d, cs_Q *v)
{
    cs_Q t;
    cs_dmul(&t, v, v);
    cs_dsub(&t, cs_dk(CS_D_ONE), &t);
    cs_dsqrt(&t, &t);
    return cs_datan2(d, v, &t);
}
#endif

//@ cs_dacos: cs_datan2 cs_dsqrt cs_dmul cs_dsub
#ifdef CS_cs_dacos
cs_Q *cs_dacos(cs_Q *d, cs_Q *v)
{
    cs_Q t;
    cs_dmul(&t, v, v);
    cs_dsub(&t, cs_dk(CS_D_ONE), &t);
    cs_dsqrt(&t, &t);
    return cs_datan2(d, &t, v);
}
#endif

//@ cs_dpow: cs_dexp cs_dlog cs_dint cs_dtq cs_dtest cs_ddiv cs_dmul
#ifdef CS_cs_dpow
void cs_dipow(cs_Q *r, cs_Q *base, unsigned long n)     // r = base to the power n, by squaring (base is used up)
{
    r->lo = cs_dk(CS_D_ONE)->lo;
    r->hi = cs_dk(CS_D_ONE)->hi;
    while (n) {
        if (n & 1)
            cs_dmul(r, r, base);
        n = n >> 1;
        if (n)
            cs_dmul(base, base, base);
    }
}

cs_Q *cs_dpow(cs_Q *d, cs_Q *a, cs_Q *b)        // a to the power b
{
    cs_Q r, base, t;
    unsigned long n;
    char neg = (b->hi & 0x80000000) != 0;
    base.lo = a->lo;
    base.hi = a->hi;
    r.lo = cs_dk(CS_D_ONE)->lo;
    r.hi = cs_dk(CS_D_ONE)->hi;
    if ((!(b->hi & 0x7FFFFFFF) && !b->lo) || cs_dtest(&base, &r, 2)) {
        d->lo = r.lo;
        d->hi = r.hi;
        return d;
    }
    if (cs_dtest(a, b, 8))
        return cs_dspecial(d, 3, 0);
    cs_dint(&t, b, 0);
    if (cs_dtest(&t, b, 2) && (b->hi & 0x7FFFFFFF) < 0x41D00000) {     // a whole number below 2^30: by squaring
        t.hi &= 0x7FFFFFFF;
        n = cs_dtq(&t, &t, 2)->lo;
        cs_dipow(&r, &base, n);
        if (neg) {
            if ((r.hi & 0x7FFFFFFF) < 0x7FF00000)
                return cs_ddiv(d, cs_dk(CS_D_ONE), &r);
            cs_ddiv(&base, cs_dk(CS_D_ONE), a); // (too large to turn over: the powers of 1/a instead)
            cs_dipow(&r, &base, n);
        }
        d->lo = r.lo;
        d->hi = r.hi;
        return d;
    }
    if (a->hi & 0x80000000)
        return cs_dspecial(d, 3, 0);
    if (!(a->hi & 0x7FFFFFFF) && !a->lo)
        return cs_dspecial(d, neg ? 2 : 0, 0);
    cs_dlog(&t, a);
    cs_dmul(&t, &t, b);
    return cs_dexp(d, &t);
}
#endif

//@ cs_dcbrt: cs_dexp cs_dlog cs_dmul cs_ddiv cs_dsub
#ifdef CS_cs_dcbrt
cs_Q *cs_dcbrt(cs_Q *d, cs_Q *v)        // the cube root: by logarithm, then one step of Newton to settle it
{
    cs_Q x, r, t, u;
    x.lo = v->lo;
    x.hi = v->hi & 0x7FFFFFFF;
    if ((!x.hi && !x.lo) || x.hi >= 0x7FF00000) {
        x.hi = v->hi;
        d->lo = x.lo;
        d->hi = x.hi;
        return d;
    }
    cs_dlog(&r, &x);
    cs_dmul(&r, &r, cs_dk(CS_D_THIRD));
    cs_dexp(&r, &r);
    cs_dmul(&t, &r, &r);                // r -= (r^3 - x) / (3 r^2)
    cs_dmul(&u, &t, &r);
    cs_dsub(&u, &u, &x);
    cs_dmul(&t, &t, cs_dk(CS_D_THREE));
    cs_ddiv(&u, &u, &t);
    cs_dsub(&r, &r, &u);
    r.hi |= v->hi & 0x80000000;
    d->lo = r.lo;
    d->hi = r.hi;
    return d;
}
#endif
